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

"""Build and extract the standalone Z80DIAG 2D disk (stdlib only)."""

import argparse
import binascii
import hashlib
import json
from pathlib import Path
import shutil
import struct
import sys

# The builder never emits Python bytecode into its source tree.
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
IMAGE_NAME = 'z80diag-v1v2.d88'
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
Build this aggregate from the Z80DIAG tree with z80asm 1.8:
python3 z80-measurement/build.py --assembler /path/to/z80asm build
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


def components(assembler=None):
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
        for relative in ('boot/ppi.asm', 'ident/ident.asm', 'shim/shim.asm'):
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
    return boot, image[:offset] + short_hash + image[offset + 8:], programs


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
    parser.add_argument('--check', action='store_true')
    subs = parser.add_subparsers(dest='action')
    subs.add_parser('build', help='build the D88 (default action)')
    extract = subs.add_parser('extract', help='verify and decode the result sector as JSON')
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
                sectors = log_sectors if args.record == 'log' else result_sector
                result = decode_record(sectors(disk))
                if result['type'].lower() != args.record:
                    raise FormatError('Z80DIAG_SCHEMA', 'unexpected result record type')
            text = json.dumps(result, sort_keys=True)
            if args.output:
                args.output.write_text(text + '\n', encoding='utf-8')
            print(text)
        else:
            disk = build(args.assembler)
            if args.check:
                tracked = HERE / 'images' / IMAGE_NAME
                if not tracked.is_file():
                    raise FormatError('Z80DIAG_NOT_TRACKED', f'no reference image: {tracked}')
                if disk != tracked.read_bytes():
                    raise FormatError('Z80DIAG_BUILD_MISMATCH', 'reference image differs')
                print(f'{tracked}: matches fresh build')
            else:
                args.output_dir.mkdir(parents=True, exist_ok=True)
                path = args.output_dir / IMAGE_NAME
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
