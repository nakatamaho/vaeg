# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
# INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
# STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
# IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.

"""Build the Z80DIAG carriers and extract their records (stdlib only)."""

import argparse
import binascii
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import struct
import sys
import subprocess
import tempfile

# The builder never emits Python bytecode into its source tree.
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
IMAGE_NAME = 'z80diag-v1v2.d88'
DOS_IMAGE_NAME = 'z80diag-msdos4.d88'
HEADER_SIZE = 0x2b0
SECTOR_SIZE = 256
SECTOR_HEADER = struct.Struct('<4BHBBB5xH')
TRACKS = 80
SECTORS = 16
MONITOR_ORIGIN = 0xc100
MONITOR_SECTORS = 12
RESULT_TRACK = 0
RESULT_SECTOR = 14
PROGRAM_CYLINDERS = {'zexall': 1, 'zexdoc': 4}
PROGRAM_TRACK_COUNT = 3
LOG_CYLINDER = 7
LOG_TRACKS = 3
ADDRESS_PROBE = 2
ADDRESS_SECTOR = 15
TRACK_ROLES = {cylinder + part: (role, part)
               for role, (cylinder, count) in enumerate(
                   [(c, PROGRAM_TRACK_COUNT) for c in PROGRAM_CYLINDERS.values()]
                   + [(LOG_CYLINDER, LOG_TRACKS)], 1)
               for part in range(count)}
LICENSE_TRACK = 20
NOTICE_TRACK = 30
TRACK_SIZE = SECTORS * SECTOR_SIZE
PAYLOAD_SECTORS = range(1, 13)  # end transfers before the physical end of track
PAYLOAD_SIZE = len(PAYLOAD_SECTORS) * SECTOR_SIZE
VERSION = 2
# This revision already contains the complete stock sources and assembler adapter.
ZEX_SOURCE_COMMIT = '4d8a5eb17c99fd23fd7e54feff8e9ec6da056332'
NOTICE = f'''ZEXALL and ZEXDOC are separate GPL programs.
Original Copyright (C) 1994 Frank D. Cringle
Changes at 03-Nov-2002 Copyright (C) 2002 J.G.Harston
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
The bundled licence text is GPL version 3.
Complete corresponding source: https://github.com/nakatamaho/vaeg
Commit: {ZEX_SOURCE_COMMIT} (external/zex/; no patches applied)
Build the self-booting disk with z80asm 1.8:
python3 z80-measurement/build.py --assembler /path/to/z80asm --carrier v1v2 build
Build the MS-DOS disk with z80asm 1.8 and NASM:
python3 z80-measurement/build.py --assembler /path/to/z80asm --nasm /path/to/nasm --carrier msdos4 build
'''.encode('ascii')


class FormatError(ValueError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def head_zero_tracks(cylinder, count):
    return range(2 * cylinder, 2 * (cylinder + count), 2)


def check_layout(ipl_symbols, monitor_symbols, ipl_len, monitor_len):
    monitor_sectors = ipl_symbols.get('monitor_sectors')
    result = monitor_symbols.get('result_sector')
    if monitor_sectors is None or result is None:
        raise FormatError('Z80DIAG_LAYOUT', 'missing monitor_sectors or result_sector symbol')
    if not 2 + monitor_sectors <= result <= SECTORS:
        raise FormatError('Z80DIAG_LAYOUT', 'result sector overlaps monitor or lies outside track')
    if monitor_sectors != MONITOR_SECTORS or result != RESULT_SECTOR:
        raise FormatError('Z80DIAG_LAYOUT', 'assembly sector layout differs from builder')
    if ipl_len > SECTOR_SIZE:
        raise FormatError('Z80DIAG_LAYOUT', 'IPL exceeds one sector')
    if monitor_len > monitor_sectors * SECTOR_SIZE:
        raise FormatError('Z80DIAG_LAYOUT', 'monitor exceeds reserved sectors')
    s = monitor_symbols
    expected = dict(monitor_origin=MONITOR_ORIGIN, program_origin=0x100,
                    program_stack_bottom=0xb800, program_stack_top=0xbc00,
                    monitor_stack_bottom=0xbd00, monitor_stack_top=0xbe00,
                    log_buf=0x8000, log_size=LOG_TRACKS * PAYLOAD_SIZE, log_tracks=LOG_TRACKS,
                    log_cylinder=LOG_CYLINDER, program_tracks=PROGRAM_TRACK_COUNT,
                    track_sectors=len(PAYLOAD_SECTORS), read_buf=0xce00, text_origin=0xf3c8,
                    address_probe=ADDRESS_PROBE, address_sector=ADDRESS_SECTOR,
                    **{name + '_cylinder': cylinder for name, cylinder in PROGRAM_CYLINDERS.items()})
    if (any(s.get(key) != value for key, value in expected.items())
            or any(ipl_symbols.get(key) != value for key, value in
                   dict(ipl_origin=0xc000, monitor_origin=MONITOR_ORIGIN,
                        monitor_stack_top=0xbe00).items())):
        raise FormatError('Z80DIAG_LAYOUT', 'assembly memory or track bindings differ')
    check_ranges((
        (0, 0x100), (s['program_origin'], PROGRAM_TRACK_COUNT * PAYLOAD_SIZE),
        (s['log_buf'], s['log_size']),
        (s['program_stack_bottom'], s['program_stack_top'] - s['program_stack_bottom']),
        (s['program_stack_top'], 3),
        (s['monitor_stack_bottom'], s['monitor_stack_top'] - s['monitor_stack_bottom']),
        (s['monitor_stack_top'], 6), (ipl_symbols['ipl_origin'], SECTOR_SIZE),
        (s['monitor_origin'], monitor_sectors * SECTOR_SIZE), (s['read_buf'], SECTOR_SIZE),
        (s['text_origin'], 20 * 120),
    ), 65536)


def check_ranges(ranges, limit):
    end = 0
    for start, length in sorted(ranges):
        if not end <= start < start + length <= limit:
            raise FormatError('Z80DIAG_LAYOUT', 'overlapping or out-of-bounds regions')
        end = start + length


def components(assembler=None, *, with_symbols=False):
    # Only the build path needs the pinned tool and its adapter.
    sys.path.insert(0, str(HERE.parent / 'tools' / 'cpmva' / 'zex'))
    from zexbuild import (BuildError, assemble_with_symbols, build_stock,
                          check_assembler)

    assembler = assembler or shutil.which('z80asm')
    if assembler is None:
        raise FormatError('Z80DIAG_ASSEMBLER_MISSING', 'z80asm 1.8 is required')
    assembler = str(Path(shutil.which(assembler) or assembler).resolve())

    def assemble(name):
        source = (HERE / 'src' / 'boot' / f'{name}.asm').read_text(encoding='ascii')
        for relative in ('boot/ppi.asm', 'ident/ident.asm', 'shim/shim.asm',
                         'ident/flags.asm', 'shim/dispatch.asm'):
            directive = f'    include "{Path(relative).name}"'
            if directive in source:
                source = source.replace(directive, (HERE / 'src' / relative).read_text(encoding='ascii'))
        return assemble_with_symbols(source, assembler, name)

    try:
        check_assembler(assembler)
        boot, ipl_symbols = assemble('ipl')
        image, symbols = assemble('monitor')
        programs = {name: build_stock(name, assembler) for name in PROGRAM_CYLINDERS}
    except BuildError as error:
        raise FormatError(f'Z80DIAG_{error.code}', str(error)) from error
    check_layout(ipl_symbols, symbols, len(boot), len(image))
    offset = symbols['title_hash'] - MONITOR_ORIGIN
    if not 0 <= offset <= len(image) - 8 or image[offset:offset + 8] != b'00000000':
        raise ValueError('invalid title hash field')
    short_hash = hashlib.sha256(boot.ljust(SECTOR_SIZE, b'\0') + image
                                + b''.join(programs.values()))
    short_hash = short_hash.hexdigest()[:8].upper().encode('ascii')
    result = boot, image[:offset] + short_hash + image[offset + 8:], programs
    return (*result, symbols) if with_symbols else result


def binaries(assembler=None):
    boot, monitor, _ = components(assembler)
    return boot, monitor


def build(assembler=None):
    boot, monitor, programs = components(assembler)
    licence = (HERE.parent / 'external/zex/LICENSE.txt').read_bytes()
    if any(not 0 < len(program) <= PROGRAM_TRACK_COUNT * PAYLOAD_SIZE
           for program in programs.values()):
        raise FormatError('Z80DIAG_LAYOUT', 'exerciser exceeds its reserved tracks')
    parts = {0: boot.ljust(SECTOR_SIZE, b'\0') + monitor,
             LICENSE_TRACK * TRACK_SIZE: licence, NOTICE_TRACK * TRACK_SIZE: NOTICE}
    program_tracks = {name: head_zero_tracks(cylinder, PROGRAM_TRACK_COUNT)
                      for name, cylinder in PROGRAM_CYLINDERS.items()}
    check_ranges([
        (0, (1 + MONITOR_SECTORS) * SECTOR_SIZE),
        ((RESULT_SECTOR - 1) * SECTOR_SIZE, SECTOR_SIZE),
        *((track * TRACK_SIZE, PAYLOAD_SIZE)
          for tracks in program_tracks.values() for track in tracks),
        *((track * TRACK_SIZE, PAYLOAD_SIZE) for track in head_zero_tracks(LOG_CYLINDER, LOG_TRACKS)),
        *((track * TRACK_SIZE + (ADDRESS_SECTOR - 1) * SECTOR_SIZE, SECTOR_SIZE)
          for track in (2 * c for c in TRACK_ROLES)),
        (LICENSE_TRACK * TRACK_SIZE, len(licence)), (NOTICE_TRACK * TRACK_SIZE, len(NOTICE)),
    ], TRACKS * TRACK_SIZE)
    data = bytearray(TRACKS * TRACK_SIZE)
    for start, payload in parts.items():
        data[start:start + len(payload)] = payload
    program_crcs = {}
    for name, tracks in program_tracks.items():
        payload = programs[name].ljust(len(tracks) * PAYLOAD_SIZE, b'\0')
        program_crcs[PROGRAM_CYLINDERS[name]] = binascii.crc_hqx(payload, 0xffff)
        for i, track in enumerate(tracks):
            offset = track * TRACK_SIZE
            data[offset:offset + PAYLOAD_SIZE] = payload[i * PAYLOAD_SIZE:(i + 1) * PAYLOAD_SIZE]
    for cylinder, (role, part) in TRACK_ROLES.items():
        record = struct.pack('<4sBBHBBBBH', b'ZD80', VERSION, 3, 6,
                             cylinder, 0, role, part, program_crcs.get(cylinder, 0))
        record += struct.pack('<H', binascii.crc_hqx(record, 0xffff))
        offset = (2 * cylinder * SECTORS + ADDRESS_SECTOR - 1) * SECTOR_SIZE
        data[offset:offset + SECTOR_SIZE] = record.ljust(SECTOR_SIZE, b'\0')
    disk = make_disk(data)
    for cylinder in TRACK_ROLES:
        identification = decode_record(track_sectors(disk, 2 * cylinder, [ADDRESS_SECTOR]))
        if (identification['cylinder'], identification['program_crc']) != (
                cylinder, program_crcs.get(cylinder, 0)):
            raise FormatError('Z80DIAG_LAYOUT', 'TRACK identification disagrees with payload location or CRC')
    return disk


def dos_program(assembler=None, nasm=None, *, _parts=None):
    nasm = nasm or shutil.which('nasm')
    if nasm is None:
        raise FormatError('Z80DIAG_NASM_MISSING', 'NASM is required')
    _, monitor, programs, symbols = _parts or components(assembler, with_symbols=True)

    def shared(first, after):
        return monitor[symbols[first] - MONITOR_ORIGIN:symbols[after] - MONITOR_ORIGIN]

    source = HERE / 'src' / 'dos'
    nasm = Path(shutil.which(nasm) or nasm).resolve()
    with tempfile.TemporaryDirectory(prefix='z80diag-dos-') as temporary:
        work = Path(temporary)

        def assemble(name):
            output = work / f'{name}.bin'
            result = subprocess.run([str(nasm), '-f', 'bin', '-I', str(source) + '/',
                                     '-o', str(output), str(source / f'{name}.asm')],
                                    cwd=work, capture_output=True, text=True)
            if result.returncode:
                raise FormatError('Z80DIAG_NASM', result.stderr.strip())
            return output.read_bytes()

        (work / 'flags.bin').write_bytes(shared('flags_probe_start', 'flags_probe_end'))
        (work / 'dispatch.bin').write_bytes(shared('bdos_dispatch', 'bdos_zero'))
        for name, program in programs.items():
            if not 0 < len(program) <= 0x2400:
                raise FormatError('Z80DIAG_LAYOUT', 'exerciser would overwrite the DOS bridge')
            (work / f'{name}.meta').write_bytes(struct.pack(
                '<HH', len(program), binascii.crc_hqx(program, 0xffff)))
        assemble('compat')
        (work / 'hash.bin').write_bytes(b'00000000')
        image = assemble('diag')
        title = b'Z80DIAG V1  00000000  $'
        if image.count(title) != 1 or 0x100 + len(image) + 9216 + 2048 > 0xfffe:
            raise FormatError('Z80DIAG_LAYOUT', 'invalid DOS title or native segment size')
        return image.replace(title, title.replace(b'00000000',
                             hashlib.sha256(image).hexdigest()[:8].upper().encode('ascii')))


def dos_builder():
    path = HERE.parent / 'tools' / 'pc88va' / 'build-all-demos-msdos4-disk.py'
    spec = importlib.util.spec_from_file_location('z80diag_msdos4', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def dos_files(image, media=None, *, require_system=True):
    media = media or dos_builder()
    helper = media.load_module('z80diag_vanilla', media.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    try:
        disk = module.PcEngineDisk(image, require_system_files=require_system)
        is_msdos = (disk.system == 'MS-DOS' if require_system else
                    disk.boot_sector[11:11 + len(module.MSDOS_BPB)] == module.MSDOS_BPB)
        if not is_msdos:
            raise FormatError('Z80DIAG_MSDOS4', 'not an MS-DOS filesystem')
        return disk, media.disk_files(disk, module)
    except module.DiskError as error:
        raise FormatError('Z80DIAG_MSDOS4', str(error)) from error


def build_dos(assembler=None, nasm=None, *, cached_only=False):
    media = dos_builder()
    if cached_only and not media.DEFAULT_SOURCE.is_file():
        raise FormatError('Z80DIAG_CACHE_MISSING', 'pinned MS-DOS image is not cached')
    helper = media.load_module('z80diag_vanilla', media.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    module.fat_now = lambda: (media.FIXED_FAT_TIME, media.FIXED_FAT_DATE)
    parts = components(assembler, with_symbols=True)  # build_stock verifies stock SHA-256
    payload = {'Z80DIAG.COM': dos_program(assembler, nasm, _parts=parts), 'ZEXGPL.TXT':
               (HERE.parent / 'external/zex/LICENSE.txt').read_bytes(), 'ZEXSRC.TXT': NOTICE,
               **{f'{name.upper()}.CIM': data for name, data in parts[2].items()}}
    try:
        source = media.cached_source()
        if hashlib.sha256(source.read_bytes()).hexdigest() != media.MSDOS4_SHA256:
            raise FormatError('Z80DIAG_MSDOS4_HASH', 'system image does not match pinned SHA-256')
        with tempfile.TemporaryDirectory(prefix='z80diag-msdos4-') as temporary:
            root = Path(temporary)
            output = root / DOS_IMAGE_NAME
            files = root / 'payload' / 'root'
            files.mkdir(parents=True)
            for name, data in payload.items():
                (files / name).write_bytes(data)
            module.create_vanilla(str(source), str(output))
            module.install_payload(str(output), str(files.parent))
            image = output.read_bytes()
    except (media.BuildError, module.DiskError) as error:
        raise FormatError('Z80DIAG_MSDOS4', str(error)) from error
    disk, stored = dos_files(image, media)
    if (hashlib.sha256(disk.boot_sector).hexdigest() != media.MSDOS4_BOOT_SECTOR_SHA256
            or any(name not in stored or hashlib.sha256(stored.pop(name)).hexdigest() != digest
                   for name, digest in media.MSDOS4_FILES_SHA256.items())
            or stored != payload):
        raise FormatError('Z80DIAG_MSDOS4_CONTENT', 'unexpected boot sector or FAT files')
    return image


def make_disk(data=b''):
    header = bytearray(HEADER_SIZE)
    header[:7] = b'Z80DIAG'
    tracks = bytearray()
    for track in range(TRACKS):
        struct.pack_into('<I', header, 0x20 + track * 4, HEADER_SIZE + len(tracks))
        cylinder, head = divmod(track, 2)
        for sector in range(1, SECTORS + 1):
            offset = (track * SECTORS + sector - 1) * SECTOR_SIZE
            tracks.extend(SECTOR_HEADER.pack(cylinder, head, sector, 1, SECTORS,
                                             0, 0, 0, SECTOR_SIZE))
            tracks.extend(data[offset:offset + SECTOR_SIZE].ljust(SECTOR_SIZE, b'\0'))
    struct.pack_into('<I', header, 0x1c, HEADER_SIZE + len(tracks))
    return bytes(header + tracks)


def track_sectors(disk, track, requested):
    if len(disk) < HEADER_SIZE:
        raise FormatError('Z80DIAG_TRUNCATED', 'short D88 header')
    if disk[0x1b] != 0:
        raise FormatError('Z80DIAG_D88_TYPE', 'expected a 2D D88')
    size, = struct.unpack_from('<I', disk, 0x1c)
    if size > len(disk):
        raise FormatError('Z80DIAG_TRUNCATED', 'D88 is shorter than its declared size')
    if size != len(disk):
        raise FormatError('Z80DIAG_D88_SIZE', 'trailing bytes or concatenated D88 members')
    table = struct.unpack_from('<164I', disk, 0x20)
    offsets = [offset for offset in table if offset]
    pos = table[track]
    if (not pos or any(not HEADER_SIZE <= offset < size for offset in offsets)
            or any(a >= b for a, b in zip(offsets, offsets[1:]))):
        raise FormatError('Z80DIAG_D88_BOUNDS', 'invalid D88 track offsets')
    end = next((offset for offset in table[track + 1:] if offset), size)
    if pos + SECTOR_HEADER.size > end:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'result track has no complete sector header')
    count, = struct.unpack_from('<H', disk, pos + 4)
    if not 0 < count <= (end - pos) // SECTOR_HEADER.size:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'invalid result track sector count')

    cylinder, head = divmod(track, 2)
    result = {}
    for _ in range(count):
        if pos + SECTOR_HEADER.size > end:
            raise FormatError('Z80DIAG_D88_BOUNDS', 'sector header crosses result track boundary')
        fields = SECTOR_HEADER.unpack_from(disk, pos)
        pos += SECTOR_HEADER.size
        data_end = pos + fields[-1]
        if data_end > end:
            raise FormatError('Z80DIAG_D88_BOUNDS', 'sector payload crosses result track boundary')
        if fields[4] != count:
            raise FormatError('Z80DIAG_D88_BOUNDS', 'inconsistent sector counts in result track')
        if fields[:2] == (cylinder, head) and fields[2] in requested and fields[3] == 1:
            if fields[2] in result:
                raise FormatError('Z80DIAG_D88_DUPLICATE', 'duplicate result sector ID')
            if fields[5:8] != (0, 0, 0) or fields[-1] != SECTOR_SIZE:
                raise FormatError('Z80DIAG_D88', 'unexpected result sector geometry or status')
            result[fields[2]] = disk[pos:data_end]
        pos = data_end
    if pos != end:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'bytes left over in result track')
    if result.keys() != set(requested):
        raise FormatError('Z80DIAG_D88', 'requested sector is missing')
    return b''.join(result[sector] for sector in requested)


def result_sector(disk):
    return track_sectors(disk, RESULT_TRACK, [RESULT_SECTOR])


def log_sectors(disk):
    return b''.join(track_sectors(disk, track, PAYLOAD_SECTORS)
                    for track in head_zero_tracks(LOG_CYLINDER, LOG_TRACKS))


def decode_record(data):
    if len(data) < 10:
        raise FormatError('Z80DIAG_TRUNCATED', 'short record header or missing CRC')
    if data[:4] != b'ZD80':
        raise FormatError('Z80DIAG_BAD_MAGIC', 'missing ZD80 record magic')
    version, kind, length = struct.unpack_from('<BBH', data, 4)
    end = 8 + length
    if end + 2 > len(data):
        raise FormatError('Z80DIAG_TRUNCATED', 'record payload or CRC is incomplete')
    stored, = struct.unpack_from('<H', data, end)
    if binascii.crc_hqx(data[:end], 0xffff) != stored:
        raise FormatError('Z80DIAG_BAD_CRC', 'record CRC mismatch')
    if (version, kind) == (VERSION, 2):
        if length < 2 or len(data) != LOG_TRACKS * PAYLOAD_SIZE or any(data[end + 2:]):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid LOG size or padding')
        program, state = data[8:10]
        if program not in (1, 2) or state not in (1, 2):
            raise FormatError('Z80DIAG_SCHEMA', 'unknown LOG program or end state')
        return dict(version=version, type='LOG', program=('ZEXALL', 'ZEXDOC')[program - 1],
                    state=('complete', 'aborted')[state - 1], length=length - 2,
                    text=data[10:end].decode('latin-1'))
    if (version, kind) == (VERSION, 3):
        if length != 6 or len(data) != SECTOR_SIZE or any(data[end + 2:]):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid TRACK size or padding')
        cylinder, head, role, part, crc = struct.unpack_from('<BBBBH', data, 8)
        if head or TRACK_ROLES.get(cylinder) != (role, part) or ((role == 3 or part) and crc):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid TRACK location, role, part or program CRC')
        return dict(version=version, type='TRACK', cylinder=cylinder, head=head,
                    role=role, part=part, program_crc=crc)
    if (version, kind) == (3, 1):
        if length != 8 or len(data) != SECTOR_SIZE or data[15] != 1 or any(data[end + 2:]):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid BRKEM IDENT size, entry or padding')
        flags, word, p30, p31, p6e, p40, _ = struct.unpack_from('<BH5B', data, 8)
        return dict(version=version, type='IDENT', entry='BRKEM_V3', flags=flags,
                    machine_word=word, port_30=p30, port_31=p31, port_6e=p6e, port_40=p40)
    if (version, kind, length, len(data)) != (VERSION, 1, 10, SECTOR_SIZE):
        raise FormatError('Z80DIAG_SCHEMA', 'unsupported version, type or payload size')
    flags, word, p30, p31, p6e, rom0, rom1, p40, mapping = struct.unpack_from('<BH7B', data, 8)
    if mapping not in (0, 1, 2):
        raise FormatError('Z80DIAG_SCHEMA', 'unknown 2D track mapping')
    xy = flags & 0x28
    if (xy != 0 and word) or (xy != 0x28 and (rom0 or rom1)) or any(data[end + 2:]):
        raise FormatError('Z80DIAG_SCHEMA', 'nonzero inapplicable field or reserved padding')
    return dict(version=version, type='IDENT', flags=flags,
                machine_word=word if xy == 0 else None, port_30=p30, port_31=p31, port_6e=p6e,
                track_mapping=('undetermined', 'cylinder', 'linear')[mapping],
                port_40=p40, rom_window=[rom0, rom1] if xy == 0x28 else None)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, default=HERE.parent.parent / 'z80diag-build')
    parser.add_argument('--assembler', help='path to z80asm 1.8 (default: search PATH)')
    parser.add_argument('--nasm', help='path to NASM (default: search PATH)')
    parser.add_argument('--carrier', choices=('v1v2', 'msdos4', 'both'), default='v1v2')
    parser.add_argument('--check', action='store_true')
    subs = parser.add_subparsers(dest='action')
    subs.add_parser('build', help='build the D88 (default action)')
    extract = subs.add_parser('extract', help='verify and decode a record file or D88 result as JSON')
    extract.add_argument('image', type=Path)
    extract.add_argument('--record', choices=('ident', 'log', 'track'), default='ident')
    extract.add_argument('--cylinder', type=int, choices=TRACK_ROLES, help='physical cylinder for TRACK')
    extract.add_argument('--output', type=Path, help='also write the JSON to this path')
    args = parser.parse_args(argv)
    try:
        if args.action == 'extract':
            if args.check:
                parser.error('--check is for builds only')
            if (args.record == 'track') != (args.cylinder is not None):
                parser.error('--cylinder is required for TRACK and invalid for IDENT or LOG')
            disk = args.image.read_bytes()
            if args.record == 'track':
                result = decode_record(track_sectors(disk, 2 * args.cylinder, [ADDRESS_SECTOR]))
                if result.get('cylinder') != args.cylinder:
                    raise FormatError('Z80DIAG_SCHEMA', 'TRACK record does not identify its physical cylinder')
            else:
                is_disk = (args.image.suffix.lower() == '.d88' or
                           (len(disk) >= HEADER_SIZE and disk[:4] != b'ZD80' and
                            int.from_bytes(disk[0x1c:0x20], 'little') == len(disk)))
                plain = None
                if not is_disk:
                    data = disk
                    companion = args.image.with_name('ZEX.LOG')
                    if args.record == 'log' and companion != args.image:
                        try:
                            plain = companion.read_bytes()
                        except FileNotFoundError:
                            pass
                elif len(disk) >= HEADER_SIZE and disk[0x1b] == 0x20:
                    # Parse a read-only copy without relaxing the update tool's guard.
                    _, files = dos_files(disk[:0x1a] + b'\x00' + disk[0x1b:],
                                         require_system=False)
                    if args.record == 'log':
                        plain = files.get('ZEX.LOG')
                    name = {'ident': 'IDENT.REC', 'log': 'LOG.REC'}[args.record]
                    if name not in files:
                        raise FormatError('Z80DIAG_RESULT_MISSING', f'{name} is absent')
                    data = files[name]
                else:
                    sectors = log_sectors if args.record == 'log' else result_sector
                    data = sectors(disk)
                result = decode_record(data)
                if result['type'].lower() != args.record:
                    raise FormatError('Z80DIAG_SCHEMA', 'unexpected result record type')
                if plain is not None and result['text'].encode('latin-1') != plain:
                    raise FormatError('Z80DIAG_TEXT_MISMATCH', 'ZEX.LOG differs from LOG.REC')
            text = json.dumps(result, sort_keys=True)
            if args.output:
                args.output.write_text(text + '\n', encoding='utf-8')
            print(text)
        else:
            for carrier, name in (('v1v2', IMAGE_NAME), ('msdos4', DOS_IMAGE_NAME)):
                if args.carrier not in (carrier, 'both'):
                    continue
                disk = (build(args.assembler) if carrier == 'v1v2' else
                        build_dos(args.assembler, args.nasm))
                if args.check:
                    tracked = HERE / 'images' / name
                    if not tracked.is_file():
                        raise FormatError('Z80DIAG_NOT_TRACKED', f'no reference image: {tracked}')
                    if disk != tracked.read_bytes():
                        raise FormatError('Z80DIAG_BUILD_MISMATCH', 'reference image differs')
                    print(f'{tracked}: matches fresh build')
                else:
                    output = args.output_dir.resolve()
                    if output.is_relative_to(HERE.parent):
                        raise FormatError('Z80DIAG_LAYOUT', 'write generated D88 files out of tree')
                    output.mkdir(parents=True, exist_ok=True)
                    path = output / name
                    path.write_bytes(disk)
                    print(f'{path}  {hashlib.sha256(disk).hexdigest()}')
    except FormatError as error:
        print(f'{error.code}: {error}', file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f'Z80DIAG_ERROR: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
