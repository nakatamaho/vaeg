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
MONITOR_SECTORS = 8
RESULT_TRACK = 0
RESULT_SECTOR = 10
VERSION = 1


class FormatError(ValueError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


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


def binaries(assembler=None):
    # Only the build path needs the pinned tool and its adapter.
    sys.path.insert(0, str(HERE.parent / 'tools' / 'cpmva' / 'zex'))
    from zexbuild import BuildError, assemble_with_symbols, check_assembler

    assembler = assembler or shutil.which('z80asm')
    if assembler is None:
        raise FormatError('Z80DIAG_ASSEMBLER_MISSING', 'z80asm 1.8 is required')
    assembler = str(Path(shutil.which(assembler) or assembler).resolve())

    def assemble(name):
        source = (HERE / 'src' / 'boot' / f'{name}.asm').read_text(encoding='ascii')
        for relative in ('boot/ppi.asm', 'ident/ident.asm'):
            directive = f'    include "{Path(relative).name}"'
            if directive in source:
                source = source.replace(directive, (HERE / 'src' / relative).read_text(encoding='ascii'))
        return assemble_with_symbols(source, assembler, name)

    try:
        check_assembler(assembler)
        boot, ipl_symbols = assemble('ipl')
        image, symbols = assemble('monitor')
    except BuildError as error:
        raise FormatError(f'Z80DIAG_{error.code}', str(error)) from error
    check_layout(ipl_symbols, symbols, len(boot), len(image))
    offset = symbols['title_hash'] - MONITOR_ORIGIN
    if not 0 <= offset <= len(image) - 8 or image[offset:offset + 8] != b'00000000':
        raise ValueError('invalid title hash field')
    short_hash = hashlib.sha256(boot.ljust(SECTOR_SIZE, b'\0') + image)
    short_hash = short_hash.hexdigest()[:8].upper().encode('ascii')
    return boot, image[:offset] + short_hash + image[offset + 8:]


def build(assembler=None):
    boot, image = binaries(assembler)
    return make_disk(boot.ljust(SECTOR_SIZE, b'\0') + image)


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


def result_sector(disk):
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
    pos = table[RESULT_TRACK]
    if (not pos or any(not HEADER_SIZE <= offset < size for offset in offsets)
            or any(a >= b for a, b in zip(offsets, offsets[1:]))):
        raise FormatError('Z80DIAG_D88_BOUNDS', 'invalid D88 track offsets')
    end = next((offset for offset in table[RESULT_TRACK + 1:] if offset), size)
    if pos + SECTOR_HEADER.size > end:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'result track has no complete sector header')
    count, = struct.unpack_from('<H', disk, pos + 4)
    if not 0 < count <= (end - pos) // SECTOR_HEADER.size:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'invalid result track sector count')

    cylinder, head = divmod(RESULT_TRACK, 2)
    result = None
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
        if fields[:4] == (cylinder, head, RESULT_SECTOR, 1):
            if result is not None:
                raise FormatError('Z80DIAG_D88_DUPLICATE', 'duplicate result sector ID')
            if fields[5:8] != (0, 0, 0) or fields[-1] != SECTOR_SIZE:
                raise FormatError('Z80DIAG_D88', 'unexpected result sector geometry or status')
            result = disk[pos:data_end]
        pos = data_end
    if pos != end:
        raise FormatError('Z80DIAG_D88_BOUNDS', 'bytes left over in result track')
    if result is None:
        raise FormatError('Z80DIAG_D88', 'result sector is missing')
    return result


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
    if (version, kind, length) != (VERSION, 1, 9):
        raise FormatError('Z80DIAG_SCHEMA', 'unsupported version, type or payload size')
    flags, word, p30, p31, p6e, rom0, rom1, p40 = struct.unpack_from('<BH6B', data, 8)
    xy = flags & 0x28
    if (xy != 0 and word) or (xy != 0x28 and (rom0 or rom1)) or any(data[end + 2:]):
        raise FormatError('Z80DIAG_SCHEMA', 'nonzero inapplicable field or reserved padding')
    return dict(version=version, type='IDENT', flags=flags,
                machine_word=word if xy == 0 else None, port_30=p30, port_31=p31, port_6e=p6e,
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
    extract.add_argument('--output', type=Path, help='also write the JSON to this path')
    args = parser.parse_args(argv)
    try:
        if args.action == 'extract':
            if args.check:
                parser.error('--check is for builds only')
            text = json.dumps(decode_record(result_sector(args.image.read_bytes())), sort_keys=True)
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
