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

"""DOS carrier contracts, with a separate cached-image test."""

import argparse
import binascii
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
from test_format import HERE, builder
from check_exercisers import program_from_image


def record(version, kind, payload, size):
    data = struct.pack('<4sBBH', b'ZD80', version, kind, len(payload)) + payload
    return (data + struct.pack('<H', binascii.crc_hqx(data, 0xffff))).ljust(size, b'\x00')


def extract(path, kind='log', *, text=True):
    return subprocess.run([sys.executable, str(HERE / 'build.py'), 'extract',
                           str(path), '--record', kind], text=text, capture_output=True)


class DosTest(unittest.TestCase):
    def test_loader_stack(self):
        com = builder.dos_program(ARGS.assembler, ARGS.nasm)
        with tempfile.TemporaryDirectory(prefix='z80diag-disasm-') as tmp:
            path = Path(tmp) / 'diag.com'
            path.write_bytes(com[:48])
            disasm = subprocess.check_output([ARGS.ndisasm, '-b', '16', '-o', '0x100',
                                             str(path)], text=True)
        rows = [line.split(maxsplit=2) for line in disasm.splitlines()]
        instructions = [row[2] for row in rows]
        sp = next(i for i, op in enumerate(instructions) if op.startswith('mov sp,'))
        stack_top = int(instructions[sp].split(',')[1], 16)
        self.assertEqual(stack_top, 0x100 + len(com) + 9216 + 2048)
        self.assertEqual(stack_top % 16, 0)
        self.assertEqual(instructions[:6], [
            'cld', 'mov ax,[0x2]', 'mov dx,cs', 'sub ax,dx',
            f'mov bx,{(stack_top + 15) // 16:#x}', 'cmp ax,bx',
        ])
        branch = instructions[6:sp]
        if len(branch) == 2:  # 186 target: NASM expands a far conditional branch
            self.assertEqual(branch[0], f'jnc {int(rows[sp][0], 16):#x}')
            self.assertRegex(branch[1], r'^jmp 0x[0-9a-f]+$')
        else:
            self.assertEqual(len(branch), 1)
            self.assertRegex(branch[0], r'^jc 0x[0-9a-f]+$')
        target = int(branch[-1].split()[1], 16) - 0x100
        self.assertGreater(target, 0)
        self.assertIn(bytes.fromhex('b8014ccd21'), com[target:target + 12])

    def test_image_structure_and_shared_bytes(self):
        com = builder.dos_program(ARGS.assembler, ARGS.nasm)
        _, monitor, stock, symbols = builder.components(ARGS.assembler, with_symbols=True)
        for program in stock.values():
            self.assertNotIn(program, com)
            self.assertIn(struct.pack('<HH', len(program), binascii.crc_hqx(program, 0xffff)), com)
        # The compat image begins at page zero and ends before alignment padding.
        page_zero = bytes.fromhex('c326250000c3007e')
        self.assertEqual(com.count(page_zero), 1)
        base = com.index(page_zero)
        marker = b'\xed\xed\x75\xf1\xc9'
        end = com.index(marker, base) + len(marker)
        self.assertEqual(com[end:], bytes((-end) % 16))
        compat = com[base:end]
        self.assertEqual(compat[8:0x2500], bytes(0x2500 - 8))
        self.assertEqual(compat[0x2500:0x2503], bytes.fromhex('31007e'))
        self.assertEqual(compat[0x2510:0x2512], bytes.fromhex('edfd'))
        self.assertEqual(compat[0x2520:0x2529], bytes.fromhex('31007ec300010e00f5'))
        for first, end, offset in (('flags_probe_start', 'flags_probe_end', 0x2503),
                                   ('bdos_dispatch', 'bdos_zero', 0x2529)):
            common = monitor[symbols[first] - builder.MONITOR_ORIGIN:
                             symbols[end] - builder.MONITOR_ORIGIN]
            self.assertTrue(common)
            self.assertEqual(compat[offset:offset + len(common)], common)
        bridge = len(compat) - 5
        self.assertEqual(compat[bridge:], b'\xed\xed\x75\xf1\xc9')
        self.assertEqual(compat[bridge - 12:bridge], struct.pack('<BH', 0xc3, bridge) * 4)
        self.assertEqual(com.count(bytes.fromhex('0fff70')), 1)
        self.assertLess(0x100 + len(com) + 9216 + 2048, 65536)
        start = com.index(b'Z80DIAG V1  ') + len(b'Z80DIAG V1  ')
        digest = hashlib.sha256(com[:start] + b'00000000' + com[start + 8:]).hexdigest()
        self.assertEqual(com[start:start + 8], digest[:8].upper().encode())

    def test_file_round_trip(self):
        ident = record(3, 1, bytes.fromhex('d7feff1234567801'), 256)
        log = record(2, 2, b'\x02\x02ZEXDOC\r\n', 9216)
        with tempfile.TemporaryDirectory(prefix='z80diag-records-') as tmp:
            for name, data in (('ident', ident), ('log', log)):
                path = Path(tmp) / f'{name}.rec'
                path.write_bytes(data)
                run = extract(path, name)
                self.assertEqual(run.returncode, 0, run.stderr)
                self.assertEqual(json.loads(run.stdout), builder.decode_record(data))
            companion = Path(tmp) / 'ZEX.LOG'
            companion.write_bytes(b'ZEXDOC\r\n')
            passing = extract(path)
            self.assertEqual(passing.returncode, 0, passing.stderr)
            companion.write_bytes(b'ZEXDOc\r\n')
            run = extract(path)
            self.assertEqual((run.returncode, run.stderr.partition(':')[0]),
                             (1, 'Z80DIAG_TEXT_MISMATCH'))
            self.assertEqual(run.stdout, '')
            companion.write_bytes(b'ZEXDOC\r\n')
            path.write_bytes(log[:18])  # a short write stops before the CRC
            run = extract(path)
            self.assertEqual((run.returncode, run.stderr.partition(':')[0]),
                             (1, 'Z80DIAG_TRUNCATED'))
            path.write_bytes(log)
            companion.unlink()
            run = extract(path)
            self.assertEqual((run.returncode, run.stdout), (0, passing.stdout))
        self.assertEqual(builder.decode_record(ident)['entry'], 'BRKEM_V3')
        self.assertEqual(builder.decode_record(ident)['machine_word'], 0xfffe)
        self.assertEqual(builder.decode_record(log)['text'], 'ZEXDOC\r\n')
        # M203: IDENT v5 adds the memory switch record B1FC0h-B1FCAh.
        setup = bytes.fromhex('0000db02640701f9') + b'KZM'
        v5 = builder.decode_record(record(5, 1, ident[8:16] + setup, 256))
        self.assertEqual((v5['machine_word'], v5['setup'], v5['setup_signature'], v5['setup_v1'], v5['setup_high']),
                         (0xfffe, '0000DB02640701F9', True, True, True))
        unsigned = builder.decode_record(record(5, 1, ident[8:16] + setup[:8] + b'\0\0\0', 256))
        self.assertEqual((unsigned['setup_signature'], 'setup_v1' in unsigned), (False, False))
        for name, bad in (
            ('entry', record(3, 1, ident[8:15] + b'\x00', 256)),
            ('version', record(4, 1, ident[8:16], 256)),
            ('v5-size', record(5, 1, ident[8:16], 256)),
            ('padding', ident[:-1] + b'\x01'),
        ):
            with self.subTest(name=name):
                with self.assertRaises(builder.FormatError) as error:
                    builder.decode_record(bad)
                self.assertEqual(error.exception.code, 'Z80DIAG_SCHEMA')


def test_media():
    kwargs = dict(assembler=ARGS.assembler, nasm=ARGS.nasm, cached_only=True)
    try:
        first = builder.build_dos(**kwargs)
    except builder.FormatError as error:
        if error.code != 'Z80DIAG_CACHE_MISSING':
            raise
        print(f'{error.code}: {error}; MS-DOS disk test NOT_RUN')
        return 77
    if first != builder.build_dos(**kwargs):
        raise AssertionError('MS-DOS build is not deterministic')
    _, files = builder.dos_files(first)
    if (files['Z80DIAG.COM'] != builder.dos_program(ARGS.assembler, ARGS.nasm)
            or not {'LICENSE.TXT', 'ZEXGPL.TXT', 'ZEXSRC.TXT'} <= files.keys()):
        raise AssertionError('unexpected DOS program or licence file')
    notice = files['ZEXSRC.TXT']
    for command in (b'--assembler /path/to/z80asm --carrier v1v2 build',
                    b'--nasm /path/to/nasm --carrier msdos4 build',
                    b'4d8a5eb17c99fd23fd7e54feff8e9ec6da056332'):
        if command not in notice:
            raise AssertionError('missing ZEX source commit or build command')
    _, _, stock = builder.components(ARGS.assembler)
    standalone = builder.build(ARGS.assembler)
    for name, program in stock.items():
        if files[f'{name.upper()}.CIM'] != program_from_image(standalone, name, program):
            raise AssertionError(f'{name}: differing stock program between carriers')
    test_dos_extract(first)
    run = subprocess.run([sys.executable, str(HERE / 'build.py'), '--assembler', ARGS.assembler,
                          '--nasm', ARGS.nasm, '--carrier', 'msdos4', '--check'],
                         capture_output=True, text=True)
    reference = HERE / 'images' / builder.DOS_IMAGE_NAME
    if reference.is_file():
        if run.returncode:
            raise AssertionError(run.stderr)
    elif (run.returncode, run.stderr.partition(':')[0]) != (1, 'Z80DIAG_NOT_TRACKED'):
        raise AssertionError(f'unexpected --check verdict: {run.returncode} {run.stderr}')
    print('Z80DIAG MS-DOS disk determinism and content checks passed')
    return 0


def test_dos_extract(image):
    media = builder.dos_builder()
    helper = media.load_module('z80diag_vanilla', media.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    with tempfile.TemporaryDirectory(prefix='z80diag-extract-') as tmp:
        root = Path(tmp)
        path = root / 'disk.d88'
        payload = root / 'payload' / 'root'
        payload.mkdir(parents=True)
        log = record(2, 2, b'\x02\x02ZEXDOC\r\n', 9216)

        def fixture(log_bytes, plain):
            disk = module.PcEngineDisk(image)
            rec = payload / 'LOG.REC'
            rec.write_bytes(log_bytes)
            module.add_file(disk, disk.root, rec)
            if plain is not None:
                text = payload / 'ZEX.LOG'
                text.write_bytes(plain)
                module.add_file(disk, disk.root, text)
            disk.flush()
            return bytes(disk.image)

        def check(before):
            path.write_bytes(before)
            result = extract(path, text=False)
            if path.read_bytes() != before:
                raise AssertionError('extract modified D88')
            return result.returncode, result.stdout, result.stderr.partition(b':')[0]

        plain = b'ZEXDOC\r\n'
        baseline = fixture(log, plain)
        passing = check(baseline)
        if passing[0] != 0 or json.loads(passing[1]) != builder.decode_record(log):
            raise AssertionError(f'passing D88 extraction failed: {passing}')

        # From the passing fixture, remove only the system directory entries.
        data_disk = module.PcEngineDisk(baseline)
        for name in ('IO.SYS', 'MSDOS.SYS'):
            offset, found = module.find_entry(data_disk.root, module.short_name(name))
            if not found:
                raise AssertionError(f'passing D88 is missing {name}')
            data_disk.root[offset] = 0xe5
        data_disk.write_lbas(module.ROOT_START_LBA, data_disk.root)

        # Independently corrupt one BPB byte of the same passing fixture.
        bad_bpb = bytearray(baseline)
        bad_bpb[data_disk.normal_sectors[0][0] + 11] ^= 1
        for name, candidate, expected in (
            ('write protection', baseline[:0x1a] + b'\x10' + baseline[0x1b:], passing),
            ('data disk', bytes(data_disk.image), passing),
            ('invalid BPB', bytes(bad_bpb), (1, b'', b'Z80DIAG_MSDOS4')),
            ('short record', fixture(log[:18], plain), (1, b'', b'Z80DIAG_TRUNCATED')),
            ('text mismatch', fixture(log, b'ZEXDOc\r\n'), (1, b'', b'Z80DIAG_TEXT_MISMATCH')),
            ('no plain text', fixture(log, None), passing),
        ):
            result = check(candidate)
            if result != expected:
                raise AssertionError(f'D88 extraction ({name}): {result} != {expected}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler', required=True)
    parser.add_argument('--nasm', required=True)
    parser.add_argument('--ndisasm', type=Path, required=True)
    parser.add_argument('--media', action='store_true')
    ARGS = parser.parse_args()
    if not ARGS.ndisasm.is_absolute():
        parser.error('--ndisasm requires an absolute path')
    if ARGS.media:
        sys.exit(test_media())
    unittest.main(argv=[sys.argv[0]])

