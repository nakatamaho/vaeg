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
import html
import importlib.util
import json
import lzma
from pathlib import Path
import re
import shutil
import struct
import sys
import subprocess
import tempfile
import urllib.error
import urllib.request
import zipfile

# The builder never emits Python bytecode into its source tree.
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from lsx_fat import Disk as LsxDisk, FatError

LSX_IMAGE_NAME = 'z80diag-lsx.d88'
WAIT_IMAGE_NAME = 'waitprb-lsx.d88'
LSX_RELEASE = 'https://github.com/tablacus/LSX-Dodgers/releases/tag/1.67a'
LSX_INPUTS = {
    'ldsys_167a.zip': ('https://github.com/tablacus/LSX-Dodgers/releases/download/1.67a/ldsys_167a.zip',
                       'deeb24ca441d8cbac71376169c4ad2f0305143551d40869b2cedb33d73933c97'),
    'LICENSE.TXT': ('https://raw.githubusercontent.com/tablacus/LSX-Dodgers/1.67a/LICENSE.TXT',
                    'e4d7b5b935fe03c91eb20b08cceabed49ec44c6f40da3049c9ef9a6cf9c0bd3b'),
}
LSX_BASE_HASH = '3b0a1856832c47de3df3857c5d444ae129a6f3602b8a439459a482ba1a650ccd'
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
# Preserve the historical notice byte-for-byte in the unchanged MS-DOS image.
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


def validate_assembler(assembler):
    # Only the build path needs the pinned tool and its adapter.
    adapter = str(HERE.parent / 'tools' / 'cpmva' / 'zex')
    if adapter not in sys.path:
        sys.path.insert(0, adapter)
    from zexbuild import BuildError, check_assembler

    assembler = assembler or shutil.which('z80asm')
    if assembler is None:
        raise FormatError('Z80DIAG_ASSEMBLER_MISSING', 'z80asm 1.8 is required')
    assembler = str(Path(shutil.which(assembler) or assembler).resolve())
    try:
        check_assembler(assembler)
    except BuildError as error:
        raise FormatError(f'Z80DIAG_{error.code}', str(error)) from error
    return assembler


def components(assembler=None, *, with_symbols=False):
    assembler = validate_assembler(assembler)
    from zexbuild import BuildError, assemble_with_symbols, build_stock

    def assemble(name):
        source = (HERE / 'src' / 'boot' / f'{name}.asm').read_text(encoding='ascii')
        for relative in ('boot/ppi.asm', 'ident/ident.asm', 'shim/shim.asm',
                         'ident/flags.asm', 'shim/dispatch.asm'):
            directive = f'    include "{Path(relative).name}"'
            if directive in source:
                source = source.replace(directive, (HERE / 'src' / relative).read_text(encoding='ascii'))
        return assemble_with_symbols(source, assembler, name)

    try:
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


def build(assembler=None, *, _parts=None):
    boot, monitor, programs = _parts or components(assembler)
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


DOS_AUTOEXEC = b'@ECHO OFF\r\nPATH A:\\\r\nPROMPT $P$G\r\nVER\r\nZ80DIAG\r\n'


def build_dos(assembler=None, nasm=None, *, cached_only=False, _parts=None):
    media = dos_builder()
    if cached_only and not media.DEFAULT_SOURCE.is_file():
        raise FormatError('Z80DIAG_CACHE_MISSING', 'pinned MS-DOS image is not cached')
    helper = media.load_module('z80diag_vanilla', media.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    module.fat_now = lambda: (media.FIXED_FAT_TIME, media.FIXED_FAT_DATE)
    parts = _parts or components(assembler, with_symbols=True)  # verifies stock SHA-256
    # M203: the system's AUTOEXEC.BAT plus a line that starts Z80DIAG.
    payload = {'AUTOEXEC.BAT': DOS_AUTOEXEC,
               'Z80DIAG.COM': dos_program(assembler, nasm, _parts=parts), 'ZEXGPL.TXT':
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
                   for name, digest in media.MSDOS4_FILES_SHA256.items() if name != 'AUTOEXEC.BAT')
            or stored != payload):
        raise FormatError('Z80DIAG_MSDOS4_CONTENT', 'unexpected boot sector or FAT files')
    return image


def lsx_input(name, *, cached_only):
    path = dos_builder().CACHE_ROOT / 'lsx-dodgers' / name
    url, digest = LSX_INPUTS[name]
    if path.is_file():
        data = path.read_bytes()
    elif cached_only:
        raise FormatError('Z80DIAG_CACHE_MISSING', f'pinned LSX input is not cached: {name}')
    else:
        try:
            with urllib.request.urlopen(url, timeout=30) as response:
                data = response.read(1024 * 1024 + 1)
        except (urllib.error.URLError, TimeoutError) as error:
            raise FormatError('Z80DIAG_CACHE_MISSING', f'cannot download LSX input {name}: {error}') from error
        if hashlib.sha256(data).hexdigest() == digest:
            path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as output:
                output.write(data)
            Path(output.name).replace(path)
    if hashlib.sha256(data).hexdigest() != digest:
        raise FormatError('Z80DIAG_LSX_HASH', f'LSX input hash mismatch: {name}')
    return data


def check_lsx_log_limit(resident, symbols):
    for name, expected in (('limit_high_compare', b'\xfe\xa3'), ('limit_low_compare', b'\xfe\xfe')):
        offset = symbols.get(name, 0) - 0xb000
        if offset < 0 or resident[offset:offset + 2] != expected:
            raise FormatError('Z80DIAG_LSX_LIMIT_COMPARE', f'{name} must use an immediate operand')


def lsx_programs(assembler, *, wait=False, clock_qa=False, r1=False, r2=False, sound=False, probe=None):
    r1 = r1 or r2  # shared hardware carrier
    assembler = validate_assembler(assembler)
    from zexbuild import BuildError, assemble_with_symbols, build_stock
    source = HERE / 'src' / 'lsx'

    def assemble(name, **includes):
        text = (source / (name + '.asm')).read_text(encoding='ascii')
        for include, body in includes.items():
            text = text.replace(f'    include "{include}.asm"', body)
        return assemble_with_symbols(text, assembler, name)

    def pack(resident):
        # The size symbol precedes the loader because z80asm EQU is not forward-resolved.
        packed = [f'resident_size: equ {len(resident)}']
        for i in range(0, len(resident), 16):
            packed.append('db ' + ','.join(str(b) for b in resident[i:i + 16]))
        return loader_source.replace('    include "resident.asm"', '\n'.join(packed))

    loader_source = (source / 'loader.asm').read_text(encoding='ascii')
    try:
        files = (source / 'files.asm').read_text(encoding='ascii')
        flags = (HERE / 'src' / 'ident' / 'flags.asm').read_text(encoding='ascii')
        if sound:
            resident, _ = assemble('sound', flags=flags)
            auto, _ = assemble('autoexec', loader=pack(resident))
            marker = b'M209 SOUND 00000000'
            if len(resident) > 0x1800 or auto.count(marker) != 1:
                raise FormatError('SOUND_LAYOUT', 'resident bounds or build ID')
            tag = hashlib.sha256(auto).hexdigest()[:8].upper().encode()
            return {'AUTOEXEC.COM': auto.replace(marker, marker[:-8] + tag)}
        if probe:
            # The library is replaced first: it holds the flags include.
            library = (source / 'probelib.asm').read_text(encoding='ascii')
            resident, _ = assemble(probe, probelib=library, flags=flags)
            auto, _ = assemble('autoexec', loader=pack(resident))
            if len(resident) > 0x1000:  # below the graphics planes at C000h
                raise FormatError('TEXT_PROBE_LAYOUT', 'resident bounds')
            return {'AUTOEXEC.COM': auto}
        snapshot = (source / 'snapshot.asm').read_text(encoding='ascii').replace(
            '    include "flags.asm"', flags)
        resident, resident_symbols = assemble('run', files=files, snapshot=snapshot, waitboot='')
        check_lsx_log_limit(resident, resident_symbols)
        loader = pack(resident)
        runner, _ = assemble_with_symbols('org 100h\nxor a\n' + loader, assembler, 'loader')
        auto, _ = assemble('autoexec', loader=loader)
        ident_resident, symbols = assemble('ident', snapshot=snapshot)
        ident, _ = assemble_with_symbols('org 100h\n' + pack(ident_resident), assembler, 'ident_loader')
        stock = {} if r1 else {f'{name.upper()}.COM': build_stock(name, assembler) for name in PROGRAM_CYLINDERS}
    except BuildError as error:
        raise FormatError(f'Z80DIAG_{error.code}', str(error)) from error
    offset = symbols['title_hash'] - 0xb000
    placeholder = b'Z80DIAG LSX  00000000'
    tag = hashlib.sha256(auto + ident + runner + b''.join(stock.values())).hexdigest()[:8].upper().encode('ascii')
    # LD8X has the smaller TPA. Leave at least 256 bytes below its
    # BDOS vector for the initial stack, as loader.asm does at runtime.
    if (ident_resident[offset:offset + 8] != b'00000000' or
            0xb100 + max(len(resident), len(ident_resident)) > 0xc906 or
            not 0xb000 <= resident_symbols['title_hash'] <= 0xb000 + len(resident) - 8 or
            any(0x100 + len(program) > 0x8000 for program in stock.values()) or
            any(p.count(placeholder) != 1 for p in (auto, ident, runner)) or
            not auto.startswith(bytes.fromhex('21 b8 e4 3a 07 00 fe c9 28 02 26 ee 7e f6 02 d3 e6 77'))):
        raise FormatError('Z80DIAG_LAYOUT', 'invalid LSX VRTC step, title or resident bounds')
    title = placeholder[:-8] + tag
    programs = {'AUTOEXEC.COM': auto.replace(placeholder, title), **stock,
                'ZDRUN.COM': runner.replace(placeholder, title),
                'ZDIDENT.COM': ident.replace(placeholder, title)}
    if wait:
        from waitplan import probe
        try:
            com, ticket = probe(assembler, assemble_with_symbols, files, flags, clock_qa=clock_qa, r1=r1, r2=r2)
            boot = f'r1: equ {int(r1)}\nwp_length: equ {len(com)}\n' + (source / 'waitboot.asm').read_text('ascii')
            resident, symbols = assemble('run', files=files, snapshot=snapshot, waitboot=boot)
            check_lsx_log_limit(resident, symbols)
            if len(resident) > 0xef0:
                raise FormatError('WAIT_LAYOUT', 'loader overlaps BFF0h stack reserve')
            auto, _ = assemble('autoexec', loader=pack(resident))
        except (BuildError, ValueError) as error:
            raise FormatError('WAIT_LAYOUT', str(error)) from error
        if r1:
            programs = {}
            ticket += b'MA-1'
        programs.update({'AUTOEXEC.COM': auto.replace(placeholder, title),
                         'WAITPRB.COM': com, 'WPMEDIA.ID': ticket})
    return programs


def check_lsx_colour(files):
    # 88.LST / 8X.LST: MODE30, WK30/31, WBOOT1 and JP BDOS setup.
    for name, page, bdos, mode, colour in (
            ('LD88.BIN', 'ee', 'd9', 'ea d1', '3a b3 ee e6 01 3e 01 20 02 3e 03 d3 30 c9'),
            ('LD8X.BIN', 'e4', 'c9', 'b2 c2', '3e 03 d3 30 c9')):
        system = files.get(name, b'')
        for code, pattern in (('COLOUR', colour), ('COLOUR', f'cd {mode} 32 be {page}'),
                              ('SCREEN', f'21 c8 f3 22 b4 {page}'),
                              ('WK31', f'3e 22 d3 31 32 bf {page}'),
                              ('KEYBOARD', f'3a b8 {page} f6 02 d3 e6 32 b8 {page}'),
                              ('BDOS', f'21 06 {bdos} 32 05 00 22 06 00')):
            if system.count(bytes.fromhex(pattern)) != 1:
                raise FormatError(f'Z80DIAG_LSX_{code}_SIGNATURE', f'{name}: expected one {code} signature')


def lsx_base(*, cached_only):
    import io
    packed = lsx_input('ldsys_167a.zip', cached_only=cached_only)
    with zipfile.ZipFile(io.BytesIO(packed)) as archive:
        base = archive.read('ldsys.d88')
    if hashlib.sha256(base).hexdigest() != LSX_BASE_HASH:
        raise FormatError('Z80DIAG_LSX_HASH', 'LSX base image hash mismatch')
    return LsxDisk(base)


def build_lsx(assembler=None, *, cached_only=False, wait=False, clock_qa=False, r1=False, r2=False):
    r1 = r1 or r2
    base = lsx_base(cached_only=cached_only)
    check_lsx_colour(base.files())
    licence = lsx_input('LICENSE.TXT', cached_only=cached_only)
    payload = lsx_programs(assembler, wait=wait, clock_qa=clock_qa, r1=r1, r2=r2)
    readme = (HERE / 'src/lsx/readme.txt').read_bytes()
    if r1:
        readme = readme.split(b'Z80DIAG for')[0] + (
            (b'WAITPRB1-R2' if r2 else b'WAITPRB1-R1') + b' diagnostic only. Boot a writable copy in drive 1.\n'
            b'Stock LSX-Dodgers 1.67a: see LSXLIC.TXT.\n'
            b'Return the whole disk including WPMEDIA.ID and every WPnn pair.\n')
    else:
        payload['ZEXGPL.TXT'] = (HERE.parent / 'external/zex/LICENSE.txt').read_bytes()
        payload['ZEXSRC.TXT'] = NOTICE.replace(b'Build the self-booting disk', b'Build the LSX disk').replace(
            b'--carrier v1v2 build', b'--carrier lsx build')
    additions = {**payload, 'LSXLIC.TXT': licence, 'README.TXT': readme}
    if r1 and set(additions) != {'WAITPRB.COM', 'AUTOEXEC.COM', 'WPMEDIA.ID', 'README.TXT', 'LSXLIC.TXT'}:
        raise FormatError('WAIT_R2_PAYLOAD' if r2 else 'WAIT_R1_PAYLOAD',
                          'unexpected additions to the pinned LSX release')
    return base.add(additions)


def hardware_images(image, *, r2=False):
    from waitplan import R1_DISKS, R2_DISKS, r1_books, r2_books
    disks, books = (R2_DISKS, r2_books) if r2 else (R1_DISKS, r1_books)
    disk = LsxDisk(image)
    ticket = disk.files()['WPMEDIA.ID']
    free = sum(not disk.fat_get(c) for c in range(2, disk.LIMIT))
    slots = sum(b in (0, 0xe5) for b in disk.root[::32])
    for label, cells in disks.items():
        pairs = len(cells) * len(books(label == 'MKII'))
        # Six ordinary groups or one timer group, two sets of 5+2 attempts.
        if (512 + max(6 * 48, 96) * 14 > 6142 or pairs > 100 or
                pairs * 7 > free or pairs * 2 > slots):
            raise FormatError('WAIT_SPACE', label)
        print(f'{label}: {pairs} pairs, clusters {pairs*7}/{free}, entries {pairs*2}/{slots}')
        yield label, disk.replace('WPMEDIA.ID', ticket[:20] + label.encode('ascii').ljust(4))


SOUND_DIR = HERE.parent / 'tools/hardware/sound'
TEXT_PROBES = {'attrprb': 'm199-attrprb2.d88', 'crtcprb': 'm213-crtcprb.d88'}
SOUND_IMAGE = 'm209-sound.d88'


def sound_disk(assembler, *, cached_only=False):
    base = lsx_base(cached_only=cached_only)
    files = base.files()
    check_lsx_colour(files)
    for name, page in (('LD88.BIN', 'ee'), ('LD8X.BIN', 'e4')):
        if files[name].count(bytes.fromhex(f'3e 11 d3 40 32 b9 {page}')) != 1:
            raise FormatError('SOUND_WK40', name)
    return base.add({**lsx_programs(assembler, sound=True),
                     'LSXLIC.TXT': lsx_input('LICENSE.TXT', cached_only=cached_only)})


def text_probe_disk(assembler, probe):
    base = lsx_base(cached_only=False)
    check_lsx_colour(base.files())
    return base.add({**lsx_programs(assembler, probe=probe),
                     'LSXLIC.TXT': lsx_input('LICENSE.TXT', cached_only=False)})


def sound_distribution(raw):
    disk = LsxDisk(raw)
    files = disk.files()
    files['bootstrap (C0 H0 R1 and R10)'] = disk.read(0, 1) + disk.second_bootstrap
    header = (HERE / 'README.md').read_text(encoding='utf-8').split('-->', 1)[0] + '-->\n'
    listing = [header, '# M209 sound disk', '',
               f'[LSX-Dodgers 1.67a]({LSX_RELEASE}), base image SHA-256 `{LSX_BASE_HASH}`.',
               'Unallocated space and slack outside added files belong to that pinned release.', '',
               '| Payload | Bytes | SHA-256 | Source | Licence |', '| --- | ---: | --- | --- | --- |']
    for name, data in sorted(files.items()):
        source = ('z80-measurement/src/lsx/{autoexec,loader,sound}.asm and src/ident/flags.asm | BSD-2-Clause'
                  if name == 'AUTOEXEC.COM' else 'LSX | MIT')
        listing.append(f'| `{name}` | {len(data)} | `{hashlib.sha256(data).hexdigest()}` | {source} |')
    archive = SOUND_IMAGE + '.xz'
    packed = lzma.compress(raw, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64, preset=6)
    if lzma.decompress(packed) != raw:
        raise FormatError('SOUND_ROUNDTRIP', archive)
    sums = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
                   for data, name in ((raw, SOUND_IMAGE), (packed, archive)))
    return {archive: packed, 'ALLOWED': (archive + '\n').encode(), 'SHA256SUMS': sums.encode(),
            'LISTING.md': ('\n'.join(listing) + '\n').encode()}


R1_DIR = HERE.parent / 'tools/hardware/waitprb'
R1_PREFIX = 'm209-waitprb-r1'
R2_DIR = R1_DIR / 'r2'
R2_PREFIX = 'm209-waitprb-r2'


def hardware_distribution(images, *, r2=False):
    """Describe the common FAT contents once and each disk's unique ticket separately."""
    from waitplan import R1_DISKS, R2_BUILD, R2_DISKS
    disks = R2_DISKS if r2 else R1_DISKS
    version = 'R2' if r2 else 'R1'
    if images.keys() != disks.keys():
        raise FormatError(f'WAIT_{version}_SET', f'expected exactly the {version} labels')
    sources = {'AUTOEXEC.COM': 'src/lsx/, src/ident/flags.asm',
               'WAITPRB.COM': 'waitplan.py, src/lsx/, src/ident/flags.asm',
               'README.TXT': 'src/lsx/readme.txt, build.py'}
    header = (HERE / 'README.md').read_text(encoding='utf-8').split('-->', 1)[0] + '-->\n'
    build_id = R2_BUILD if r2 else '1176AEDD'
    listing = [header, f'# WAITPRB1-{version} {build_id}', '',
               f'Generated by `z80-measurement/build.py --carrier waitprb-{version.lower()} listing`.',
               'Source paths are relative to `z80-measurement/`. Only `WPMEDIA.ID` varies.', '',
               '| Disk | WPMEDIA.ID bytes | SHA-256 | Source | Licence |',
               '| --- | ---: | --- | --- | --- |']
    output, sums = {}, []
    common = None
    for label in disks:
        raw = images[label]
        disk = LsxDisk(raw)
        files = disk.files()
        ticket = files.pop('WPMEDIA.ID', None)
        expected = b'WPM2' + bytes.fromhex(build_id + ' 01000100') + bytes(8) + label.encode().ljust(4)
        if ticket != expected:
            raise FormatError(f'WAIT_{version}_TICKET', label)
        if hashlib.sha256(files.get('LSXLIC.TXT', b'')).hexdigest() != LSX_INPUTS['LICENSE.TXT'][1]:
            raise FormatError(f'WAIT_{version}_LICENCE', label)
        files['bootstrap (C0 H0 R1 and R10)'] = disk.read(0, 1) + disk.second_bootstrap
        if common is None:
            common = files
        elif common != files:
            raise FormatError(f'WAIT_{version}_PAYLOAD', label)
        name = f'{R2_PREFIX if r2 else R1_PREFIX}-{label}.d88'
        archive = name.lower() + '.xz'
        packed = lzma.compress(raw, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64, preset=6)
        output[archive] = packed
        sums.extend([f'{hashlib.sha256(raw).hexdigest()}  {name}',
                     f'{hashlib.sha256(packed).hexdigest()}  {archive}'])
        listing.append(f'| [{label}]({archive}) | {len(ticket)} | `{hashlib.sha256(ticket).hexdigest()}` '
                       '| waitplan.py, build.py | BSD-2-Clause |')
    listing.extend(['', '## Common bootstrap and FAT root files', '',
                    f'LSX: [LSX-Dodgers 1.67a]({LSX_RELEASE}), base image SHA-256 `{LSX_BASE_HASH}`.',
                    'Unallocated space and slack outside added files belong to that pinned release.', '',
                    '| Payload | Bytes | SHA-256 | Source | Licence |', '| --- | ---: | --- | --- | --- |'])
    for name, data in sorted(common.items()):
        licence = 'BSD-2-Clause' if name in sources else 'MIT'
        listing.append(f'| `{name}` | {len(data)} | `{hashlib.sha256(data).hexdigest()}` '
                       f'| {sources.get(name, "LSX")} | {licence} |')
    return {**output, 'ALLOWED': ''.join(f'{name}\n' for name in output).encode(),
            'SHA256SUMS': ('\n'.join(sums) + '\n').encode(),
            'LISTING.md': ('\n'.join(listing) + '\n').encode()}


# Preserve the R1 helpers used by existing build and inspection scripts.
r1_images = hardware_images
r1_distribution = hardware_distribution


def is_lsx(disk):
    return len(disk) >= HEADER_SIZE + 16 and disk[HEADER_SIZE + 4:HEADER_SIZE + 6] == b'\x0a\0'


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
    if kind == 2 and version in (5, 6, 7, 8):
        prefix_size = {5: 9, 6: 13, 7: 23, 8: 29}[version]
        if not prefix_size <= length <= LOG_TRACKS * PAYLOAD_SIZE - 10 or end + 2 != len(data):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid numbered record length')
        program, state, entry, flags, p30, p31, p32, p40, p6e = data[8:17]
        if program not in (1, 2) or state not in (1, 2) or entry != 2:
            raise FormatError('Z80DIAG_SCHEMA', 'unknown numbered record program, status or entry')
        rom = data[17:21] if version >= 6 else None
        extra = {}
        if version >= 7:
            # M203: high-speed RAM as INIT found it, loop count per VRTC
            # period, calendar clock (meaningless on the VA/VA2: no battery).
            fast, loop = data[21], struct.unpack_from('<H', data, 22)[0]
            ext = data[30]
            extra = dict(fast_ram={1: True, 0: False}.get(fast), loop=None if loop == 0xffff else loop,
                         clock=tuple(data[24:30]), ext_7377=ext)
        if version == 8:
            # M203: why an aborted run stopped: K key (code), B another
            # BDOS call (function), T the child ended early (0 JP 0, 1 BDOS 0,
            # 2 RET), F transcript full; with SP and the word there for B/T.
            kind_byte, code = data[31:33]
            sp, top = struct.unpack_from('<HH', data, 33)
            if kind_byte not in (0, *b'KBTF') or (kind_byte == 0) != (state == 1):
                raise FormatError('Z80DIAG_SCHEMA', 'invalid numbered record stop reason')
            extra['stop'] = (None if kind_byte == 0 else
                             dict(kind=chr(kind_byte), code=code, sp=sp, top=top))
        text = data[8 + prefix_size:end]
        marker = b'Tests complete\r\n'
        if state == 1 and text != marker and not text.endswith(b'\n' + marker):
            raise FormatError('Z80DIAG_COMPLETION_MARKER', 'complete record lacks the final completion line')
        return dict(version=version, type='LOG', program=('ZEXALL', 'ZEXDOC')[program - 1],
                    state=('complete', 'aborted')[state - 1], entry='LSX', flags=flags,
                    port_30=p30, port_31=p31, port_32=p32, port_40=p40, port_6e=p6e,
                    length=length - prefix_size, text=text.decode('latin-1'),
                    **({'rom': rom_text(rom)} if rom is not None else {}), **extra)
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
    if kind == 1 and version in (3, 5):
        if (length != (8 if version == 3 else 19) or len(data) != SECTOR_SIZE or data[15] != 1 or
                any(data[end + 2:])):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid BRKEM IDENT size, entry or padding')
        flags, word, p30, p31, p6e, p40, _ = struct.unpack_from('<BH5B', data, 8)
        extra = {}
        if version == 5:
            # M203: memory switch record B1FC0h-B1FC7h and its BIOS signature.
            setup = data[16:27]
            extra = dict(setup=setup[:8].hex().upper(), setup_signature=setup[8:] == b'KZM')
            if extra['setup_signature']:
                extra.update(setup_v1=bool(setup[5] & 1), setup_high=bool(setup[5] & 2))
        return dict(version=version, type='IDENT', entry='BRKEM_V3', flags=flags,
                    machine_word=word, port_30=p30, port_31=p31, port_6e=p6e, port_40=p40, **extra)
    if (version, kind) == (4, 1):
        if length != 7 or len(data) != SECTOR_SIZE or data[8] != 2 or any(data[end + 2:]):
            raise FormatError('Z80DIAG_SCHEMA', 'invalid LSX IDENT size, entry or padding')
        flags, p30, p31, p32, p40, p6e = data[9:15]
        return dict(version=version, type='IDENT', entry='LSX', flags=flags,
                    port_30=p30, port_31=p31, port_32=p32, port_40=p40, port_6e=p6e)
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


def numbered_records(files, *, salvage=False):
    pairs = {}
    for name, data in files.items():
        match = re.fullmatch(r'ZD([0-9]{2})\.(REC|LOG)', name)
        if match:
            number, ext = match.groups()
            pairs.setdefault(int(number), {})[ext] = data
    if not salvage and sorted(pairs) != list(range(len(pairs))):
        raise FormatError('Z80DIAG_NUMBER_GAP', 'numbered results must start at 00 and be consecutive')
    results = []
    for number, pair in sorted(pairs.items()):
        try:
            if salvage:
                for data in pair.values():
                    if isinstance(data, FatError) and data.code == 'Z80DIAG_LSX_CHAIN':
                        raise data
            if pair.keys() != {'REC', 'LOG'}:
                raise FormatError('Z80DIAG_RESULT_MISSING', f'ZD{number:02d} is missing a result or companion')
            for ext in ('REC', 'LOG'):
                if isinstance(pair[ext], FatError):
                    raise pair[ext]
            result = decode_record(pair['REC'])
            if result['version'] not in (5, 6, 7, 8) or result['type'] != 'LOG':
                raise FormatError('Z80DIAG_SCHEMA', f'ZD{number:02d} is not an LSX result')
            if result['text'].encode('latin-1') != pair['LOG']:
                raise FormatError('Z80DIAG_TEXT_MISMATCH', f'ZD{number:02d}.LOG differs from its record')
        except (FormatError, FatError) as error:
            if not salvage:
                raise
            result = dict(error=error.code)
        results.append(dict(number=number, **result))
    return results


def rom_text(rom):
    # As on the identification screen: the text ends at the first control
    # character; without a printable prefix the raw bytes are shown.
    end = next((i for i, byte in enumerate(rom) if byte < 0x20), len(rom))
    if end and all(byte < 0x7f for byte in rom[:end]):
        return rom[:end].decode('ascii')
    return '0x' + rom.hex().upper()


def stop_text(stop):
    if stop is None:
        return '-'
    if stop['kind'] in 'BT':
        return f"{stop['kind']} {stop['code']:02X} SP {stop['sp']:04X} ({stop['top']:04X})"
    return f"{stop['kind']} {stop['code']:02X}" if stop['kind'] == 'K' else stop['kind']


def result_table(results):
    lines = ['| No. | Program | Status | CPU family | Mode | Speed | MHz | F | 30h | 31h | '
             '32h | 40h | 6Eh | ROM | HS RAM | Loop | Clock | OK / tests | Not OK | Stop |',
             '| ' + '--- | ' * 19 + '--- |']
    for result in results:
        if 'error' in result:
            lines.append(f"| {result['number']:02d} | - | {result['error']} |" + ' - |' * 17)
            continue
        family = {0: 'uPD9002 family? [TO VERIFY]', 0x28: 'Z80 family? [TO VERIFY]'}.get(
            result['flags'] & 0x28, 'CPU unknown')
        # M203: extension ROM bank 0 at 7377h names the VA model.
        if result['flags'] & 0x28 == 0 and 'ext_7377' in result:
            family += {0x29: ' PC-88VA', 0x19: ' PC-88VA2'}.get(result['ext_7377'], ' VA model unknown')
        mode = 'V1' if result['port_31'] & 0x80 else 'V2'
        # S/H: IN 31h bit 6 on the PC-8801 (Z80); on the VA and VA2 IN 31h
        # does not show it and IN 6Eh bit 7 follows the setup's H/S instead.
        # M203: the VA setup names the speed standard or high speed and
        # gives no clock, so the VA family shows that and no MHz.
        if result['flags'] & 0x28 == 0:
            speed = 'standard' if result['port_6e'] & 0x80 else 'high'
            mhz = '-'
        else:
            speed = 'H' if result['port_31'] & 0x40 else 'S'
            mhz = 4 if result['port_6e'] & 0x80 else 8
        # Stock ZEX prints a padded label followed by dots before starting
        # each test. Include a partial last test when the run was aborted.
        tests = re.findall(r'^([^\r\n]+?) *\.{2,}([^\r\n]*)', result['text'], re.MULTILINE)
        failed = [html.escape(name.rstrip()).replace('|', '&#124;') for name, tail in tests
                  if not re.search(r'(?:^|\s)OK$', tail.rstrip())]
        values = ' | '.join(f'{result[field]:02X}' for field in
                            ('flags', 'port_30', 'port_31', 'port_32', 'port_40', 'port_6e'))
        rom = re.sub(r'[^A-Za-z0-9.]', lambda m: f'&#{ord(m[0])};', result['rom']) if 'rom' in result else '-'
        fast = {True: 'yes', False: 'no'}.get(result.get('fast_ram'), '-' if 'clock' not in result else '?')
        loop = str(result['loop']) if result.get('loop') is not None else '-'
        clock = ('{:02d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}'.format(*result['clock'])
                 if 'clock' in result else '-')
        lines.append(f"| {result['number']:02d} | {result['program']} | {result['state']} | "
                     f"{family} | {mode} | {speed} | {mhz} | {values} | {rom} | {fast} | {loop} | {clock} | "
                     f"{len(tests) - len(failed)} / {len(tests)} | {', '.join(failed) or '-'} | "
                     f"{stop_text(result.get('stop'))} |")
    return '\n'.join(lines)


def distribution(assembler, nasm, *, cached_only):
    parts = components(assembler, with_symbols=True)
    dos = build_dos(nasm=nasm, cached_only=cached_only, _parts=parts)
    disk, files = dos_files(dos)
    bsd = 'BSD-2-Clause'
    gpl = 'GPL-2.0-or-later'
    release = '[FreeDOS-88VA msdos4-va.2](https://github.com/FreeDOS-88VA/MS-DOS/releases/tag/msdos4-va.2)'

    origins = {
        'AUTOEXEC.BAT': (f'{release}, with a line added by `build.py`', f'MIT; addition {bsd}'),
        'Z80DIAG.COM': ('`src/dos/`, `src/ident/`, `src/shim/`', bsd),
        'ZEXALL.CIM': ('`external/zex/zexall.src`', gpl),
        'ZEXDOC.CIM': ('`external/zex/zexdoc.src`', gpl),
        'ZEXGPL.TXT': ('`external/zex/LICENSE.txt`', 'GPL v3 licence text'),
        'ZEXSRC.TXT': ('`build.py`', bsd),
    }
    fat = [('boot-sector', 'C0 H0 S1', disk.boot_sector, release, 'MIT')]
    for name, data in sorted(files.items()):
        source, licence = origins.get(name, (release, 'MIT'))
        fat.append((name, f'FAT root: `{name}`', data, source, licence))
    lsx = build_lsx(assembler, cached_only=cached_only)
    lsx_disk = LsxDisk(lsx)
    upstream = f'[LSX-Dodgers 1.67a]({LSX_RELEASE})'
    lsx_origins = {**origins, 'ZEXALL.COM': origins['ZEXALL.CIM'],
                   'ZEXDOC.COM': origins['ZEXDOC.CIM'],
                   'AUTOEXEC.COM': ('`src/lsx/`, `src/ident/flags.asm`', bsd),
                   'ZDRUN.COM': ('`src/lsx/`, `src/ident/flags.asm`', bsd),
                   'ZDIDENT.COM': ('`src/lsx/`, `src/ident/flags.asm`', bsd),
                   'README.TXT': ('`src/lsx/readme.txt`', bsd)}
    lsx_fat = [('bootstrap', 'C0 H0 R1 and R10', lsx_disk.read(0, 1) + lsx_disk.second_bootstrap, upstream, 'MIT')]
    for name, data in sorted(lsx_disk.files().items()):
        source, licence = lsx_origins.get(name, (upstream, 'MIT'))
        lsx_fat.append((name, f'FAT root: `{name}`', data, source, licence))
    wait = build_lsx(assembler, cached_only=cached_only, wait=True)
    wait_files = LsxDisk(wait).files()
    wait_fat = [lsx_fat[0]]
    for name, data in sorted(wait_files.items()):
        source, licence = lsx_origins.get(name, (upstream, 'MIT'))
        if name in ('WAITPRB.COM', 'WPMEDIA.ID'):
            source, licence = '`src/lsx/`, `src/ident/flags.asm`, `waitplan.py`', bsd
        wait_fat.append((name, f'FAT root: `{name}`', data, source, licence))
    return distribution_files([(LSX_IMAGE_NAME, lsx, lsx_fat), (DOS_IMAGE_NAME, dos, fat),
                               (WAIT_IMAGE_NAME, wait, wait_fat)])


def distribution_files(carriers):
    # Use the project's Markdown licence header for the generated document.
    header = (HERE / 'README.md').read_text(encoding='utf-8').split('-->', 1)[0] + '-->\n'
    listing = [header, '# Z80DIAG disk contents', '',
               'Generated by `../build.py listing`; do not edit.', '',
               'Sources are relative to the repository or to `z80-measurement/`.',
               'C/H/S or R denote the cylinder, head and sector ID.',
               'Byte counts and hashes exclude unused file padding. D88 framing and',
               'FAT filesystem metadata are covered by',
               'the whole-image hashes. MS-DOS system hashes are pinned by the M106 builder.']
    sums = []
    files = {}

    def add_sum(name, data):
        sums.append(f'{hashlib.sha256(data).hexdigest()}  {name}\n')

    for name, image, payloads in carriers:
        files[name] = image
        add_sum(name, image)
        listing.extend(['', f'## [{name}]({name})', '',
                        f'D88 image: {len(image):,} bytes.', '']
                       + (['The pinned LSX-Dodgers 1.67a release image is kept as published',
                           'outside the added files: its original directory entries, its',
                           'unallocated clusters and its file slack are carried unchanged',
                           '(maintainer decision, 2026-12-08). They belong to that release',
                           'image, which is pinned by hash, and are not listed as payloads.',
                           ''] if name in (LSX_IMAGE_NAME, WAIT_IMAGE_NAME) else [])
                       + ['| Payload | Location | Bytes | Source | Licence |',
                        '| --- | --- | ---: | --- | --- |'])
        for key, location, data, source, licence in payloads:
            add_sum(f'{name}/{key}', data)
            listing.append(f'| `{key}` | {location} | {len(data):,} | {source} | {licence} |')
    return {**files, 'ALLOWED': ''.join(f'{name}\n' for name in files).encode('ascii'),
            'SHA256SUMS': ''.join(sums).encode('ascii'),
            'LISTING.md': ('\n'.join(listing) + '\n').encode('utf-8')}


def check_distribution(reference, generated, *, readme=False):
    entries = {path.name: path for path in reference.iterdir()}
    # Only the independently validated R2 subtree shares the R1 directory.
    if reference == R1_DIR and R2_DIR.is_dir() and not R2_DIR.is_symlink():
        del entries['r2']
    for path in entries.values():
        if path.is_symlink() or not path.is_file():
            raise FormatError('Z80DIAG_DISTRIBUTION_EXTRA', f'{path.name} is not a regular file')
    if readme:
        if 'README.md' not in entries:
            raise FormatError('Z80DIAG_DISTRIBUTION_EXTRA', 'missing README.md')
        del entries['README.md']
    if entries.keys() != generated.keys():
        missing = sorted(generated.keys() - entries.keys())
        extra = sorted(entries.keys() - generated.keys())
        raise FormatError('Z80DIAG_DISTRIBUTION_EXTRA', f'missing entries: {missing}; extra entries: {extra}')
    codes = {'ALLOWED': 'Z80DIAG_ALLOWLIST_MISMATCH', 'SHA256SUMS': 'Z80DIAG_SUMS_MISMATCH',
             'LISTING.md': 'Z80DIAG_LISTING_MISMATCH'}
    for name, data in generated.items():
        if entries[name].read_bytes() != data:
            raise FormatError(codes.get(name, 'Z80DIAG_BUILD_MISMATCH'),
                              f'{name} differs from fresh build')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, default=HERE.parent.parent / 'z80diag-build')
    parser.add_argument('--assembler', help='path to z80asm 1.8 (default: search PATH)')
    parser.add_argument('--nasm', help='path to NASM (default: search PATH)')
    parser.add_argument('--carrier', default='lsx', choices=(
        'lsx', 'msdos4', 'waitprb', 'both', 'all', 'vaeg-clock-qa', 'waitprb-r1', 'waitprb-r2', 'sound', *TEXT_PROBES))
    parser.add_argument('--ndisasm', help='path to the DOS QA prerequisite ndisasm (default: PATH)')
    parser.add_argument('--check', action='store_true',
                        help='verify images offline (hardware: --carrier waitprb-r1, waitprb-r2 or sound)')
    subs = parser.add_subparsers(dest='action')
    subs.add_parser('build', help='build the D88 (default action)')
    subs.add_parser('listing', help='generate distributions out of tree (hardware: XZ and manifests)')
    extract = subs.add_parser('extract', help='verify and decode a record file or D88 result as JSON')
    extract.add_argument('image', type=Path)
    extract.add_argument('--record', choices=('ident', 'log', 'track'))
    extract.add_argument('--table', action='store_true', help='show LSX numbered results as Markdown')
    extract.add_argument('--salvage', action='store_true',
                         help='show an LSX table with per-number errors (exit 3 if any)')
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
            if is_lsx(disk) and args.record != 'track':
                if args.record is not None:
                    parser.error('LSX extraction lists all numbered records; omit --record')
                files = LsxDisk(disk, readback=True, salvage=args.salvage).files(
                    numbered=True, salvage=args.salvage)
                result = numbered_records(files, salvage=args.salvage)
                text = result_table(result) if args.table or args.salvage else json.dumps(result, sort_keys=True)
                if args.output:
                    args.output.write_text(text + '\n', encoding='utf-8')
                print(text)
                return 3 if any('error' in row for row in result) else 0
            if args.table or args.salvage:
                parser.error('--salvage requires an LSX D88' if args.salvage else '--table requires an LSX D88')
            args.record = args.record or 'ident'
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
                    raise FormatError('Z80DIAG_SCHEMA', 'unexpected result record type or entry')
                if plain is not None and result['text'].encode('latin-1') != plain:
                    raise FormatError('Z80DIAG_TEXT_MISMATCH', 'ZEX.LOG differs from LOG.REC')
            text = json.dumps(result, sort_keys=True)
            if args.output:
                args.output.write_text(text + '\n', encoding='utf-8')
            print(text)
        elif args.check or args.action == 'listing':
            r2 = args.carrier == 'waitprb-r2'
            r1 = r2 or args.carrier == 'waitprb-r1'
            if args.check:
                assembler = args.assembler or 'z80asm'
                if not shutil.which(assembler):
                    print(f'NOT_RUN: required tool unavailable: {assembler}', file=sys.stderr)
                    return 77
                if args.assembler is not None:
                    validate_assembler(args.assembler)
            sound = args.carrier == 'sound'
            if args.check and not (r1 or sound):
                for tool in (args.nasm or 'nasm', args.ndisasm or 'ndisasm'):
                    if not shutil.which(tool):
                        print(f'NOT_RUN: required tool unavailable: {tool}', file=sys.stderr)
                        return 77
                if not dos_builder().DEFAULT_SOURCE.is_file():
                    print('NOT_RUN: pinned MS-DOS image is not cached', file=sys.stderr)
                    return 77
            if sound:
                root, title = SOUND_DIR, 'M209 sound'
                generated = sound_distribution(sound_disk(args.assembler, cached_only=args.check))
            elif r1:
                root, title = (R2_DIR, 'WAITPRB1-R2') if r2 else (R1_DIR, 'WAITPRB1-R1')
                disk = build_lsx(args.assembler, cached_only=args.check, wait=True, r1=True, r2=r2)
                generated = hardware_distribution(dict(hardware_images(disk, r2=r2)), r2=r2)
            else:
                root, title = HERE / 'images', 'Z80DIAG and WAITPRB'
                generated = distribution(args.assembler, args.nasm, cached_only=args.check)
            if args.check:
                check_distribution(root, generated, readme=r1 or sound)
                print(f'{title} images and manifests match a fresh build')
            else:
                output = args.output_dir.resolve()
                if output.is_relative_to(HERE.parent):
                    raise FormatError('Z80DIAG_LAYOUT', 'write generated files out of tree')
                output.mkdir(parents=True, exist_ok=True)
                for name, data in generated.items():
                    path = output / name
                    if path.resolve().is_relative_to(HERE.parent):
                        raise FormatError('Z80DIAG_LAYOUT', 'write generated files out of tree')
                    path.write_bytes(data)
        else:
            for carrier, name in (('lsx', LSX_IMAGE_NAME), ('msdos4', DOS_IMAGE_NAME),
                                  ('waitprb', WAIT_IMAGE_NAME), ('waitprb-r1', R1_PREFIX),
                                  ('waitprb-r2', R2_PREFIX), ('sound', SOUND_IMAGE), *TEXT_PROBES.items(),
                                  ('vaeg-clock-qa', 'vaeg-clock-qa.d88')):
                r2 = carrier == 'waitprb-r2'
                r1 = r2 or carrier == 'waitprb-r1'
                qa = carrier == 'vaeg-clock-qa'
                if (r1 or qa or carrier == 'sound' or carrier in TEXT_PROBES) and args.carrier != carrier:
                    continue
                if args.carrier not in (carrier, 'all') and not (args.carrier == 'both' and carrier != 'waitprb'):
                    continue
                if carrier == 'sound':
                    disk = sound_disk(args.assembler)
                elif carrier in TEXT_PROBES:
                    disk = text_probe_disk(args.assembler, carrier)
                elif carrier == 'msdos4':
                    disk = build_dos(args.assembler, args.nasm)
                else:
                    disk = build_lsx(args.assembler, wait=qa or r1 or carrier == 'waitprb',
                                     clock_qa=qa, r1=r1, r2=r2)
                output = args.output_dir.resolve()
                if output.is_relative_to(HERE.parent):
                    raise FormatError('Z80DIAG_LAYOUT', 'write generated D88 files out of tree')
                output.mkdir(parents=True, exist_ok=True)
                images = hardware_images(disk, r2=r2) if r1 else [(None, disk)]
                for label, data in images:
                    path = output / (f'{name}-{label}.d88' if label else name)
                    path.write_bytes(data)
                    print(f'{path}  {hashlib.sha256(data).hexdigest()}')
    except (FormatError, FatError) as error:
        if error.code == 'Z80DIAG_CACHE_MISSING':
            print(f'NOT_RUN: {error}', file=sys.stderr)
            return 77
        print(f'{error.code}: {error}', file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f'Z80DIAG_ERROR: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
