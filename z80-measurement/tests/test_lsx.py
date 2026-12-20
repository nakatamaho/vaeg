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

"""LSX FAT and ZD80 contracts, plus assembled guest tests with synthetic BDOS."""

import argparse
import binascii
import re
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build


def record(head, size):
    return (head + binascii.crc_hqx(head, 0xffff).to_bytes(2, 'little')).ljust(size, b'\0')


class FatTest(unittest.TestCase):
    def setUp(self):
        self.base = (build.HERE / 'images' / build.LSX_IMAGE_NAME).read_bytes()
        self.disk = build.LsxDisk(self.base)
        self.files = self.disk.files()
        self.assertTrue(self.files['ZEXALL.COM'])

    def test_insert(self):
        added = {'TEST.BIN': b'test' * 544}
        result = self.disk.add(added)
        self.assertEqual(build.LsxDisk(result).files(), self.files | added)
        self.assertEqual(result[:self.disk.sectors[1][0]], self.base[:self.disk.sectors[1][0]])

    def test_mirror_mutation(self):
        pos, _ = self.disk.sectors[3]
        changed = bytearray(self.base)
        changed[pos + 3] ^= 1
        with self.assertRaises(build.FatError) as error:
            build.LsxDisk(changed)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_FAT')
        self.assertEqual(build.LsxDisk(changed, readback=True).files(), self.files)

    def test_returned_track_numbering(self):
        # A drive stepping 80 cylinders numbers track (c, h) as 2c, h.
        offsets = struct.unpack_from('<164I', self.base, 32)
        renumbered = [0] * 164
        for track in range(80):
            renumbered[4 * (track // 2) + track % 2] = offsets[track]
        changed = bytearray(self.base)
        struct.pack_into('<164I', changed, 32, *renumbered)
        changed[:17] = b'READER'.ljust(17, b'\0')
        self.assertEqual(build.LsxDisk(changed, readback=True).files(), self.files)
        with self.assertRaises(build.FatError) as error:
            build.LsxDisk(changed)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_GEOMETRY')
        stray = bytearray(changed)
        struct.pack_into('<I', stray, 32 + 4 * 3, renumbered[1])  # an empty cylinder points at data
        with self.assertRaises(build.FatError) as error:
            build.LsxDisk(stray, readback=True)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_GEOMETRY')

    def test_primary_chain_mutation(self):
        # As with an actual LSX write, the mirror is not authoritative.
        pos, _ = self.disk.sectors[1]
        changed = bytearray(self.base)
        changed[pos + 3] = 2  # first cluster of LD88.BIN points to itself
        with self.assertRaises(build.FatError) as error:
            build.LsxDisk(changed, readback=True)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_CHAIN')

    def test_duplicate_name(self):
        self.disk.add({'TEST.BIN': b'test'})
        with self.assertRaises(build.FatError) as error:
            self.disk.add({'TEST.BIN': b'test'})
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_NAME')

    def test_capacity(self):
        free = self.disk.LIMIT - 1 - max(c for c in range(2, self.disk.LIMIT) if self.disk.fat_get(c))
        self.disk.add({'TEST.BIN': bytes(free * 1024)})
        self.disk = build.LsxDisk(self.base)
        with self.assertRaises(build.FatError) as error:
            self.disk.add({'TEST.BIN': bytes(free * 1024 + 1)})
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_SPACE')

    def test_ident_entry(self):
        head = b'ZD80\x04\x01\x07\x00\x02\xff\x30\x31\x32\x40\x6e'
        self.assertEqual(build.decode_record(record(head, 256))['port_32'], 0x32)
        with self.assertRaises(build.FormatError) as error:
            build.decode_record(record(head[:8] + b'\x01' + head[9:], 256))
        self.assertEqual(error.exception.code, 'Z80DIAG_SCHEMA')

    def test_release_placement(self):
        try:
            base = build.lsx_base(cached_only=True)
        except build.FormatError as error:
            if error.code != 'Z80DIAG_CACHE_MISSING':
                raise
            self.skipTest('pinned release cache missing')
        old = base.files()
        system = old.pop('LD88.BIN')
        self.assertEqual({name: self.files[name] for name in old}, old)
        # M203: LD88.BIN differs only where the system patch places code,
        # hooks and relocated console-code addresses.
        allowed = set(range(build.LSX_PATCH_START, build.LSX_PATCH_END))
        for address, size in ((0xd11b, 6), (0xd121, 3), (0xd124, 3), (0xd13f, 3), (0xd14d, 4),
                              (0xd17b, 3), (0xd1a9, 4), (0xd267, 3), (0xdeda, 4)):
            allowed.update(range(address, address + size))
        for address in build.LSX_VRAM_WORDS:
            allowed.update((address, address + 1))
        changed = {build.LSX_SYSTEM_ORIGIN + i for i, (a, b) in
                   enumerate(zip(system, self.files['LD88.BIN'])) if a != b}
        self.assertEqual(len(system), len(self.files['LD88.BIN']))
        self.assertTrue(changed and changed <= allowed)
        high = max(c for c in range(2, base.LIMIT) if base.fat_get(c))
        prefix = max(p for p in range(0, len(base.root), 32) if base.root[p]) + 32
        self.assertEqual(self.disk.root[:prefix], base.root[:prefix])
        self.assertIn(0xe5, base.root[:prefix:32])
        self.assertEqual(self.disk.root[prefix:prefix + 11], b'AUTOEXECCOM')
        new = [c for c in range(2, base.LIMIT) if base.fat_get(c) != self.disk.fat_get(c)]
        cursor = high + 1
        for slot in range(prefix, len(base.root), 32):
            if not self.disk.root[slot]:
                break
            first, length = struct.unpack_from('<HI', self.disk.root, slot + 26)
            self.assertEqual(first, cursor)
            end = cursor + (length + 1023) // 1024
            for cluster in range(cursor, end):
                value = self.disk.fat_get(cluster)
                self.assertTrue(value >= 0xff8 if cluster + 1 == end else value == cluster + 1)
            cursor = end
        self.assertEqual(new, list(range(high + 1, cursor)))
        self.assertEqual(self.disk.root[slot:], base.root[slot:])
        for cluster in new:
            self.disk.fat_set(cluster, base.fat_get(cluster))
        self.assertEqual(self.disk.fat, base.fat)
        self.assertEqual(self.disk.mirror, self.disk.read(self.disk.FAT, 2))
        self.assertEqual(self.disk.second_bootstrap, base.second_bootstrap)
        ld88 = set()
        for slot in range(0, len(base.root), 32):
            if base.root[slot:slot + 11] == b'LD88    BIN':
                cluster = struct.unpack_from('<H', base.root, slot + 26)[0]
                while 2 <= cluster < base.LIMIT:
                    ld88.add(cluster)
                    cluster = base.fat_get(cluster)
        self.assertTrue(ld88)
        for sector in range(len(base.sectors)):
            if sector == 0 or sector >= base.DATA and (sector - 8) // 2 not in set(new) | ld88:
                self.assertEqual(self.disk.read(sector, 1), base.read(sector, 1), sector)

    def test_system_patch(self):
        try:
            system = build.lsx_base(cached_only=True).files()['LD88.BIN']
        except build.FormatError as error:
            if error.code != 'Z80DIAG_CACHE_MISSING':
                raise
            self.skipTest('pinned release cache missing')
        code = bytes(range(1, 75))
        symbols = {'detect': 0xd87f, 'scrtop': 0xd8a4, 'bdostop': 0xd8b0, 'newscr': 0xc158,
                   'newcode': 0xcd10, 'scrattr': 0xd8c0, 'mode30': 0xd8c9, 'crtcattr': 0xd8d5}
        patched = build.apply_lsx_patch(system, code, symbols)
        at = lambda data, address, n: bytes(data[address - 0xd0f9:address - 0xd0f9 + n])
        self.assertEqual(at(patched, 0xd87f, len(code)), code)
        self.assertEqual(at(patched, 0xd11b, 6), bytes.fromhex('cd7fd8000000'))
        # Both the screen clear and the DMA address/TVRAMTOP take scrtop.
        self.assertEqual(at(patched, 0xd121, 3), bytes.fromhex('cda4d8'))
        self.assertEqual(at(patched, 0xd17b, 3), bytes.fromhex('cda4d8'))
        self.assertEqual(at(patched, 0xd13f, 3), bytes.fromhex('1110cd'))
        self.assertEqual(at(patched, 0xd124, 3), bytes.fromhex('cdc0d8'))
        self.assertEqual(at(patched, 0xd14d, 4), bytes.fromhex('cdc9d800'))
        self.assertEqual(at(patched, 0xd1a9, 4), bytes.fromhex('cdd5d800'))
        self.assertEqual(at(patched, 0xd267, 3), bytes.fromhex('cdb0d8'))
        # GETL reads the command line back at LD B,H, not at H OR 30h.
        self.assertEqual(at(patched, 0xdeda, 4), bytes.fromhex('44000000'))
        # JP Z,CTRL1E (F0C1h) at the start of the console code, CTRLTB's first entry.
        self.assertEqual(at(patched, 0xd334, 2), (0xf0c1 - 0xf000 + 0xcd10).to_bytes(2, 'little'))
        self.assertEqual(at(patched, 0xef80, 2), (0xf09f - 0xf000 + 0xcd10).to_bytes(2, 'little'))
        for address, mutation in ((0xd335, 0x20), (0xd11c, 1), (0xd8c0, 1), (0xd14e, 1),
                                  (0xd125, 1), (0xd1aa, 1), (0xdedb, 1)):
            changed = bytearray(system)
            changed[address - 0xd0f9] ^= mutation
            with self.subTest(address=hex(address)), self.assertRaises(build.FormatError) as error:
                build.apply_lsx_patch(bytes(changed), code, symbols)
            self.assertEqual(error.exception.code, 'Z80DIAG_LSX_PATCH_SIGNATURE')
        for bad_code, bad_symbols in ((bytes(0x88), symbols), (code, symbols | {'detect': 0xd880})):
            with self.subTest(size=len(bad_code), detect=hex(bad_symbols['detect'])), \
                    self.assertRaises(build.FormatError) as error:
                build.apply_lsx_patch(system, bad_code, bad_symbols)
            self.assertEqual(error.exception.code, 'Z80DIAG_LAYOUT')

    def test_colour_signature(self):
        sig = bytes.fromhex('3e 03 d3 30 32 be ee')
        irq = bytes.fromhex('3a b8 ee f6 02 d3 e6 32 b8 ee')
        wk31 = bytes.fromhex('3e 22 d3 31 32 bf ee')
        build.check_lsx_colour({'LD88.BIN': sig + wk31 + irq})
        for binary, code in ((sig[1:] + wk31 + irq, 'COLOUR'), (sig * 2 + wk31 + irq, 'COLOUR'),
                             (sig + wk31 + irq[1:], 'KEYBOARD'), (sig + wk31[1:] + irq, 'WK31')):
            with self.subTest(binary=binary), self.assertRaises(build.FormatError) as error:
                build.check_lsx_colour({'LD88.BIN': binary})
            self.assertEqual(error.exception.code, f'Z80DIAG_LSX_{code}_SIGNATURE')

    def test_duplicate_number(self):
        added = {'ZD00.REC': run_record(b'A'), 'ZD00.LOG': b'A', 'ZD01.REC': run_record(b'B'),
                 'ZD01.LOG': b'B'}
        passing = build.LsxDisk(self.disk.add(added), readback=True)
        self.assertEqual(len(build.numbered_records(passing.files())), 2)
        changed = bytearray(passing.image)
        index = passing.root.index(b'ZD01    REC')
        root_sector, _ = passing.sectors[passing.ROOT + index // 512]
        changed[root_sector + index % 512 + 3] = ord('0')
        with self.assertRaises(build.FatError) as error:
            build.LsxDisk(changed, readback=True)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_DUPLICATE_NUMBER')


class LimitEncodingTest(unittest.TestCase):
    def test_index_compare(self):
        body = bytes.fromhex('fe a3 fe fe')
        symbols = {'limit_high_compare': 0xb000, 'limit_low_compare': 0xb002}
        build.check_lsx_log_limit(body, symbols)
        with self.assertRaises(build.FormatError) as error:
            build.check_lsx_log_limit(body[:2] + bytes.fromhex('dd bd'), symbols)
        self.assertEqual(error.exception.code, 'Z80DIAG_LSX_LIMIT_COMPARE')


MARKER = b'Tests complete\r\n'


def run_record(text, state=2, *, rom=None):
    version = 5 if rom is None else 6
    payload = bytes([1, state, 2, 0xff, 0x30, 0x31, 0x32, 0x40, 0x6e]) + (rom or b'') + text
    return record(b'ZD80' + bytes([version, 2]) + struct.pack('<H', len(payload)) + payload, 0)


class NumberedTest(unittest.TestCase):
    def setUp(self):
        self.text = b'<adc,sbc> hl,bc....  OK\r\nld <hl>,nn..  ERROR\r\nld a,b.....'
        self.files = {'ZD00.REC': run_record(self.text), 'ZD00.LOG': self.text}
        self.results = build.numbered_records(self.files)
        self.assertEqual(self.results[0]['port_32'], 0x32)
        self.assertEqual(self.results[0]['state'], 'aborted')

    def test_table(self):
        rows = self.results + [dict(self.results[0], number=1, flags=0, port_31=0xc0, port_6e=0x80),
                               dict(self.results[0], number=2, flags=8, port_31=0x40, port_6e=0x80)]
        self.assertEqual(build.result_table(rows).splitlines()[2:], [
            '| 00 | ZEXALL | aborted | Z80 family? [TO VERIFY] | V2 | S | 8 | '
            'FF | 30 | 31 | 32 | 40 | 6E | - | - | - | - | 1 / 3 | ld &lt;hl&gt;,nn, ld a,b | - |',
            '| 01 | ZEXALL | aborted | uPD9002 family? [TO VERIFY] | V1 | standard | - | '
            '00 | 30 | C0 | 32 | 40 | 80 | - | - | - | - | 1 / 3 | ld &lt;hl&gt;,nn, ld a,b | - |',
            '| 02 | ZEXALL | aborted | CPU unknown | V2 | H | 4 | '
            '08 | 30 | 40 | 32 | 40 | 80 | - | - | - | - | 1 / 3 | ld &lt;hl&gt;,nn, ld a,b | - |'])

    def test_versioned_rom_field(self):
        for rom, rendered in ((None, None), (b'9.87', '9.87'), (b'9.8\r', '9.8'),
                              (b'\r.87', '0x0D2E3837'), (b'\x01.87', '0x012E3837')):
            with self.subTest(rom=rom):
                entry = build.decode_record(run_record(MARKER, 1, rom=rom))
                self.assertEqual(entry['version'], 5 if rom is None else 6)
                self.assertEqual(entry.get('rom'), rendered)
                self.assertEqual(entry['text'].encode('ascii'), MARKER)
                self.assertIn(f'| {rendered or "-"} | - | - | - | 0 / 0 |', build.result_table([dict(entry, number=0)]))

    def test_version8_stop(self):
        extra = bytes([1, 0x34, 0x12, 26, 12, 15, 14, 22, 5, 0x19])
        for state, stop, shown in ((2, b'K\x1b\0\0\0\0', 'K 1B'),
                                   (2, b'T\x01\xf0\x7f\x34\x12', 'T 01 SP 7FF0 (1234)'),
                                   (2, b'F\0\0\0\0\0', 'F'), (1, bytes(6), '-')):
            with self.subTest(stop=stop):
                payload = bytes([1, state, 2, 0x28, 0x30, 0x31, 0x32, 0x40, 0x6e]) + b'1.9\r' + extra + stop + MARKER
                entry = build.decode_record(record(b'ZD80' + bytes([8, 2]) + struct.pack('<H', len(payload)) +
                                                   payload, 0))
                self.assertEqual((entry['version'], entry['loop'], entry['text'].encode('ascii')), (8, 0x1234, MARKER))
                self.assertTrue(build.result_table([dict(entry, number=0)]).endswith(f'| 0 / 0 | - | {shown} |'))
        for state, stop in ((2, bytes(6)), (1, b'K\0\0\0\0\0'), (2, b'X\0\0\0\0\0')):
            payload = bytes([1, state, 2, 0x28, 0x30, 0x31, 0x32, 0x40, 0x6e]) + b'1.9\r' + extra + stop + MARKER
            with self.subTest(bad=stop), self.assertRaises(build.FormatError) as error:
                build.decode_record(record(b'ZD80' + bytes([8, 2]) + struct.pack('<H', len(payload)) + payload, 0))
            self.assertEqual(error.exception.code, 'Z80DIAG_SCHEMA')

    def test_version7_fields(self):
        extra = bytes([1, 0x34, 0x12, 26, 12, 15, 14, 22, 5, 0x19])
        payload = bytes([1, 1, 2, 0x28, 0x30, 0x31, 0x32, 0x40, 0x6e]) + b'1.9\r' + extra + MARKER
        entry = build.decode_record(record(b'ZD80' + bytes([7, 2]) + struct.pack('<H', len(payload)) + payload, 0))
        self.assertEqual((entry['version'], entry['fast_ram'], entry['loop'], entry['clock'], entry['ext_7377']),
                         (7, True, 0x1234, (26, 12, 15, 14, 22, 5), 0x19))
        self.assertEqual(entry['text'].encode('ascii'), MARKER)
        self.assertIn('| 1.9 | yes | 4660 | 26-12-15 14:22:05 | 0 / 0 |',
                      build.result_table([dict(entry, number=0)]))
        # VA family: 6Eh bit 7 clear is high speed, set is standard, whatever
        # 31h bit 6 says; no MHz.
        for flags, p6e, ext, shown in ((0, 0x7f, 0x19, 'PC-88VA2 | V1 | high | - |'),
                                       (0, 0xff, 0x29, 'PC-88VA | V1 | standard | - |'),
                                       (0, 0xff, 0x00, 'VA model unknown | V1 | standard | - |'),
                                       (0x28, 0xff, 0x19, 'Z80 family? [TO VERIFY] | V1 | H | 4 |')):
            row = dict(entry, number=0, flags=flags, port_31=0xf9, port_6e=p6e, ext_7377=ext)
            self.assertIn(shown, build.result_table([row]))
        for fast, loop, shown in ((0, 0xffff, '| no | - |'), (0xff, 7, '| ? | 7 |')):
            changed = payload.replace(extra, bytes([fast]) + struct.pack('<H', loop) + extra[3:])
            entry = build.decode_record(record(b'ZD80' + bytes([7, 2]) + struct.pack('<H', len(changed)) + changed, 0))
            self.assertIn(shown, build.result_table([dict(entry, number=0)]))

    def expect_code(self, code, files):
        with self.assertRaises(build.FormatError) as error:
            build.numbered_records(files)
        self.assertEqual(error.exception.code, 'Z80DIAG_' + code)

    def test_bad_crc(self):
        good = self.files['ZD00.REC']
        self.expect_code('BAD_CRC', self.files | {'ZD00.REC': good[:-1] + bytes([good[-1] ^ 1])})

    def test_text_mismatch(self):
        self.expect_code('TEXT_MISMATCH', self.files | {'ZD00.LOG': self.text + b'!'})

    def test_number_gap(self):
        self.expect_code('NUMBER_GAP', {name.replace('ZD00', 'ZD01'): data for name, data in self.files.items()})

    def test_completion_marker(self):
        prefix = b'Banner\r\n'
        good = prefix + MARKER
        self.assertEqual(build.decode_record(run_record(good, 1))['state'], 'complete')
        for text in (prefix, good + b'Extra line\r\n', b'Inline ' + MARKER):
            with self.subTest(text=text):
                aborted = run_record(text)
                self.assertEqual(build.decode_record(aborted)['state'], 'aborted')
                with self.assertRaises(build.FormatError) as error:
                    build.decode_record(run_record(text, 1))
                self.assertEqual(error.exception.code, 'Z80DIAG_COMPLETION_MARKER')

    @staticmethod
    def image(files):
        base = (build.HERE / 'images' / build.LSX_IMAGE_NAME).read_bytes()
        return build.LsxDisk(base).add(files)

    @staticmethod
    def cli(image, *options):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'result.d88'
            path.write_bytes(image)
            return subprocess.run([sys.executable, str(build.HERE / 'build.py'),
                                   'extract', str(path), *options], capture_output=True, text=True)

    def test_cli(self):
        result = self.cli(self.image(self.files), '--table')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), build.result_table(self.results))

    def test_cli_false_complete(self):
        good = self.cli(self.image(self.files), '--table')
        self.assertEqual(good.returncode, 0, good.stderr)
        files = self.files | {'ZD00.REC': run_record(self.text, 1)}
        bad = self.cli(self.image(files), '--table')
        self.assertEqual(bad.returncode, 1)
        self.assertEqual(bad.stderr.split(':', 1)[0], 'Z80DIAG_COMPLETION_MARKER')
        self.assertEqual(bad.stdout, '')

    def test_cli_salvage(self):
        files = self.files | {'ZD01.REC': run_record(MARKER, 1), 'ZD01.LOG': MARKER}
        image = self.image(files)
        passing = self.cli(image, '--salvage')
        self.assertEqual(passing.returncode, 0, passing.stderr)
        header, divider, first, second = passing.stdout.splitlines()
        self.assertTrue(first.startswith('| 00 | ZEXALL | aborted |'))
        self.assertTrue(second.startswith('| 01 | ZEXALL | complete |'))
        fs = build.LsxDisk(image)
        slot = fs.root.index(b'ZD00    REC')
        cluster, = struct.unpack_from('<H', fs.root, slot + 26)
        fs.fat_set(cluster, 0)
        fs.write(fs.FAT, fs.fat)
        rec = files['ZD00.REC']
        for changed, code in (
            (self.image({k: v for k, v in files.items() if k != 'ZD00.REC'}), 'Z80DIAG_RESULT_MISSING'),
            (self.image(files | {'ZD00.LOG': b''}), 'Z80DIAG_LSX_ZERO_LENGTH'),
            (fs.image, 'Z80DIAG_LSX_CHAIN'),
            (self.image(files | {'ZD00.REC': rec[:-1] + bytes([rec[-1] ^ 1])}), 'Z80DIAG_BAD_CRC'),
            (self.image(files | {'ZD00.LOG': self.text + b'!'}), 'Z80DIAG_TEXT_MISMATCH'),
        ):
            with self.subTest(code=code):
                result = self.cli(changed, '--salvage')
                self.assertEqual(result.returncode, 3, result.stderr)
                self.assertEqual(result.stderr, '')
                self.assertEqual(result.stdout.splitlines(),
                                 [header, divider, f'| 00 | - | {code} |' + ' - |' * 17, second])
        gap = self.cli(self.image({k: v for k, v in files.items() if k.startswith('ZD01')}), '--salvage')
        self.assertEqual(gap.returncode, 0, gap.stderr)
        self.assertEqual(gap.stdout.splitlines(), [header, divider, second])

    def test_cli_salvage_crosslink(self):
        files = {f'ZD{i:02}.{ext}': data for i in range(3)
                 for ext, data in (('REC', run_record(MARKER, 1)), ('LOG', MARKER))}
        for reverse in (False, True):
            fs = build.LsxDisk(self.image(dict(reversed(files.items())) if reverse else files))
            passing = self.cli(fs.image, '--salvage')
            self.assertEqual(passing.returncode, 0, passing.stderr)
            strict_passing = self.cli(fs.image, '--table')
            self.assertEqual((strict_passing.returncode, strict_passing.stdout), (0, passing.stdout))
            clean = passing.stdout.splitlines()
            for source, target in ((0, 1), (1, 0)):
                for broken in (False, True):
                    with self.subTest(reverse=reverse, source=source, broken=broken):
                        changed = build.LsxDisk(fs.image)
                        src = changed.root.index(f'ZD{source:02}    REC'.encode()) + 26
                        dst = changed.root.index(f'ZD{target:02}    REC'.encode()) + 26
                        if broken:
                            # Overlong source chain still claims the target's cluster.
                            changed.fat_set(int.from_bytes(changed.root[src:src + 2], 'little'),
                                            int.from_bytes(changed.root[dst:dst + 2], 'little'))
                            changed.write(changed.FAT, changed.fat)
                        else:
                            changed.root[src:src + 2] = changed.root[dst:dst + 2]
                            changed.write(changed.ROOT, changed.root)
                        strict = self.cli(changed.image, '--table')
                        self.assertEqual((strict.returncode, strict.stdout, strict.stderr.split(':', 1)[0]),
                                         (1, '', 'Z80DIAG_LSX_CHAIN'))
                        salvage = self.cli(changed.image, '--salvage')
                        self.assertEqual((salvage.returncode, salvage.stderr), (3, ''))
                        errors = [f'| {i:02} | - | Z80DIAG_LSX_CHAIN |' + ' - |' * 17 for i in (0, 1)]
                        self.assertEqual(salvage.stdout.splitlines(), clean[:2] + errors + clean[4:])


def guest_contract(valid, code, case):
    if not valid:
        raise AssertionError(f'LSX_GUEST_{code}: {case}')


# M203: each run's transcript (screen and ZDnn.LOG) starts with the
# identification block; the guest's values give a fixed length.
IDENT_HEADER = re.compile(r'Z80DIAG LSX  [0-9A-F]{8}\r\nF  30 31 32 40 6E ROM\r\n'
                          r'FF 65 64 67 [02]5 3B 9\.87\r\nZ80 family\? \[TO VERIFY\]\r\n'
                          r'HS RAM FF  LOOP [0-9A-F]{4}  CLOCK 26-12-15 14:22:05\r\n'
                          r'MODE V2 8MHz\r\nEXT0 7377h=19\r\n')
IDENT_HEADER_SIZE = 171


def strip_header(text, case):
    match = IDENT_HEADER.match(text)
    guest_contract(match is not None and match.end() == IDENT_HEADER_SIZE, 'LOG_IDENT_HEADER', case)
    return text[match.end():]


def check_guest_results(records, programs, states, text, case):
    guest_contract([entry['program'] for entry in records] == programs, 'PROGRAM_SEQUENCE', case)
    guest_contract([entry['state'] for entry in records] == states, 'SAVED_STATE', case)
    guest_contract([entry['text'] for entry in records] == text, 'SAVED_TRANSCRIPT', case)


class GuestContractTest(unittest.TestCase):
    def test_saved_state_and_transcript_codes(self):
        passing = dict(program='ZEXALL', state='complete', text=MARKER.decode('ascii'))
        expected = (['ZEXALL'], ['complete'], [passing['text']])
        check_guest_results([passing], *expected, 'fixture')
        for change, code in ((dict(state='aborted'), 'SAVED_STATE'),
                             (dict(text=passing['text'] + 'X'), 'SAVED_TRANSCRIPT')):
            with self.subTest(code=code), self.assertRaises(AssertionError) as error:
                check_guest_results([passing | change], *expected, 'fixture')
            self.assertEqual(str(error.exception), f'LSX_GUEST_{code}: fixture')


def guest_tests(assembler, guest):
    programs = build.lsx_programs(assembler)
    extra = ('split', 'inline', 'auto-late-key', 'auto-no-second-marker', 'empty',
             *(f'limit-{kind}-{ixl}' for kind in ('exact', 'over2', 'over9') for ixl in ('0', 'ff')))
    cases = ('ident', 'ident-hex', 'ident-cr', 'write-error', 'ret', 'bdos0', 'jp0', 'abort', 'small', 'oversize',
             'auto-one', 'auto-two', 'auto-abort', 'auto-abort-both', 'auto-repeat', 'auto-flat',
             'auto-default', 'auto-exit', 'space', 'directory-full', 'numbers-full', 'half-pair',
             'complete', 'ret-complete', 'bdos0-complete', 'break-2', 'break-9', 'break-marker',
             'trailing', 'auto-break', *extra)
    for case in cases:
        with tempfile.TemporaryDirectory(prefix='z80diag-lsx-guest-') as tmp:
            directory = Path(tmp)
            name = ('ZDIDENT.COM' if case.startswith('ident') else
                    'AUTOEXEC.COM' if case.startswith('auto-') else 'ZDRUN.COM')
            binary = directory / name
            binary.write_bytes(programs[name])
            result = subprocess.run([guest, str(binary), tmp, case], capture_output=True)
            if result.returncode:
                raise AssertionError(f'{case}: {result.stderr!r}')
            files = {path.name: path.read_bytes() for path in directory.glob('ZD[0-9][0-9].*')}
            if case == 'half-pair':
                assert files['ZD00.LOG'] == b'x'
                result_table = NumberedTest.cli(NumberedTest.image(files), '--salvage')
                assert result_table.returncode == 3, result_table.stderr
                assert result_table.stdout.splitlines()[2].split(' | ')[2] == 'Z80DIAG_RESULT_MISSING'
                assert result_table.stdout.splitlines()[3].startswith('| 01 | ZEXALL | complete |')
            if case == 'numbers-full':
                assert len(files) == 100 and all(data == b'x' for data in files.values())
                assert b'no free result number' in result.stdout
                continue
            try:
                records = build.numbered_records(files, salvage=case == 'half-pair')
            except build.FormatError as error:
                code = {'Z80DIAG_COMPLETION_MARKER': 'SAVED_STATE',
                        'Z80DIAG_TEXT_MISMATCH': 'SAVED_TRANSCRIPT'}.get(error.code, 'SAVED_RECORD')
                raise AssertionError(f'LSX_GUEST_{code}: {case}: {error.code}') from error
            if case == 'half-pair':
                assert records[0] == dict(number=0, error='Z80DIAG_RESULT_MISSING')
                records = records[1:]
            if case.startswith(('ident', 'auto-')):
                title = programs[name].split(b'Z80DIAG LSX  ', 1)[1][:8]
                rom = {'ident-hex': b'0x012E3837', 'ident-cr': b'9.8'}.get(case, b'9.87')
                assert title in result.stdout and b'FF 65 64 67' in result.stdout, result.stdout
                guest_contract(b'HS RAM FF  LOOP ' in result.stdout and
                               b'  CLOCK 26-12-15 14:22:05\r\nMODE V2 8MHz\r\nEXT0 7377h=19\r\n' in result.stdout,
                               'M203_DISPLAY', case)
                guest_contract(b' ' + rom + b'\r\n' in result.stdout, 'ROM_DISPLAY', case)
                if case.startswith('auto-'):
                    assert b'A/default: both' in result.stdout
            if case in ('ret', 'bdos0', 'jp0', 'abort', 'auto-one', 'auto-two', 'auto-abort',
                        'auto-abort-both', 'auto-repeat', 'auto-flat', 'auto-default', 'half-pair',
                        'complete', 'ret-complete', 'bdos0-complete', 'break-2', 'break-9', 'break-marker',
                        'trailing', 'auto-break') or case in extra:
                expected = (['ZEXALL', 'ZEXDOC'] if case in ('auto-flat', 'auto-default', 'auto-no-second-marker') else
                            ['ZEXALL', 'ZEXALL'] if case == 'auto-repeat' else
                            ['ZEXDOC'] if case == 'auto-two' else ['ZEXALL'])
                assert all(entry['flags'] == 255 and entry['port_32'] == 0x67 for entry in records)
                guest_contract(all(entry['version'] == 8 and entry['rom'] == '9.87' for entry in records),
                               'ROM_RECORD', case)
                # The guest's TPA vector (D905h) is neither patched value;
                # its VRTC toggles every three reads unless flat.
                guest_contract(all(entry['fast_ram'] is None and entry['clock'] == (26, 12, 15, 14, 22, 5) and
                                   entry['ext_7377'] == 0x19 and
                                   ((entry['loop'] is None) == (case == 'auto-flat')) for entry in records),
                               'M203_FIELDS', case)
                full = 'AB\r\n' + MARKER.decode('ascii')
                aborted_text = dict.fromkeys(('abort', 'auto-abort', 'auto-abort-both', 'break-2', 'auto-break'), 'A')
                aborted_text.update(dict.fromkeys(('ret', 'bdos0', 'jp0', 'break-9'), 'AB\r\n'))
                aborted_text.update({'break-marker': full, 'trailing': full + 'X',
                                     'split': full, 'inline': full, 'empty': ''})
                if case.startswith('limit-'):
                    kind = case.split('-')[1]
                    prefix = 'P' * (8990 if kind == 'over9' else 8989) + '\n'
                    full = prefix + MARKER.decode('ascii')
                    if kind != 'exact':
                        aborted_text[case] = prefix if kind == 'over9' else full
                    visible = aborted_text.get(case, full).encode('ascii')
                    shown = strip_header(result.stdout.decode('latin-1'), case).encode('latin-1')
                    guest_contract(shown.split(b'\r\nSaved: ', 1)[0] == visible,
                                   'VISIBLE_TRANSCRIPT', case)
                states = ['aborted' if case in aborted_text else 'complete'] * len(expected)
                texts = [aborted_text.get(case, full)] * len(expected)
                if case == 'auto-no-second-marker':
                    states[1], texts[1] = 'aborted', 'AB\r\n'
                records = [dict(entry, text=strip_header(entry['text'], case)) for entry in records]
                check_guest_results(records, expected, states, texts, case)
                # M203 (record version 8): why each aborted run stopped.
                stop = {'ret': 'T 02', 'bdos0': 'T 01', 'abort': 'K 30', 'auto-abort': 'K 30',
                        'auto-abort-both': 'K 30', 'limit-over2-0': 'F', 'limit-over2-ff': 'F',
                        'limit-over9-0': 'F', 'limit-over9-ff': 'F'}.get(case, 'T 00')
                stops = [None if state == 'complete' else stop for state in states]
                guest_contract([None if entry['stop'] is None else build.stop_text(entry['stop'])[:4].rstrip()
                                for entry in records] == stops and
                               (stops[-1] is None or ('\r\nStop: ' + stops[-1]).encode() in result.stdout),
                               'STOP_REASON', case)
                if case == 'auto-late-key':
                    guest_contract(b'key: second program not started' in result.stdout, 'LATE_KEY_SUMMARY', case)
                if case == 'empty':
                    guest_contract(strip_header(files['ZD00.LOG'].decode('latin-1'), case) == '', 'EMPTY_LOG', case)
                assert b'ZD01.REC ZD01.LOG' in result.stdout if len(records) == 2 or case == 'half-pair' else (
                    b'ZD00.REC ZD00.LOG' in result.stdout)
            else:
                assert not records, (case, records)
                if case in ('space', 'directory-full'):
                    assert b'no disk space' in result.stdout and b'AB' not in result.stdout
    with tempfile.TemporaryDirectory(prefix='z80diag-lsx-guest-') as tmp:
        binary = Path(tmp) / 'no-rom.com'
        code = programs['ZDIDENT.COM']
        switch = bytes.fromhex('3a bf ee f5 e6 f9 d3 31')
        assert code.count(switch) == 1
        binary.write_bytes(code.replace(switch, switch[:-2] + b'\0\0'))
        bad = subprocess.run([guest, str(binary), tmp, 'ident'], capture_output=True)
        assert (bad.returncode, bad.stderr.strip()) == (1, b'LSX_GUEST_ROM_MAPPING'), bad.stderr
        for mode in ('open-retry', 'open-fail'):
            with tempfile.TemporaryDirectory(prefix='z80diag-lsx-guest-') as work:
                binary = Path(work) / 'run.com'
                binary.write_bytes(programs['ZDRUN.COM'])
                retry = subprocess.run([guest, str(binary), work, mode], capture_output=True)
                guest_contract(retry.returncode == 0 and (b'AB' in retry.stdout) == (mode == 'open-retry'),
                               'OPEN_RETRY', mode)
    print(f'{len(cases)} LSX guest cases passed; ROM mapping negative and open retry passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler')
    parser.add_argument('--guest')
    args = parser.parse_args()
    if args.guest:
        guest_tests(args.assembler, args.guest)
    else:
        unittest.main()
