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

"""Assembler-independent image and record format tests."""

import binascii
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
spec = importlib.util.spec_from_file_location('z80diag_build', HERE / 'build.py')
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)


RESULT_OFFSET = 0x2b0 + 13 * (16 + 256) + 16  # track zero, R=14
IDENT_VECTOR = bytes.fromhex('5a 44 38 30 02 01 0a 00 01 34 12 12 34 56 00 00 02 01 76 1a')


def passing_disk():
    # Independent wire fixture: replace only the reserved sector payload.
    disk = bytearray(builder.make_disk())
    disk[RESULT_OFFSET:RESULT_OFFSET + 256] = IDENT_VECTOR.ljust(256, b'\0')
    return disk


class LayoutTest(unittest.TestCase):
    def test_layout_negatives(self):
        ipl = dict(monitor_sectors=12, ipl_origin=0xc000, monitor_origin=0xc100,
                   monitor_stack_top=0xbe00)
        monitor = dict(result_sector=14, monitor_origin=0xc100, program_origin=0x100,
                       program_stack_bottom=0xb800, program_stack_top=0xbc00,
                       monitor_stack_bottom=0xbd00, monitor_stack_top=0xbe00,
                       log_buf=0x8000, log_size=9216, log_cylinder=7, log_tracks=3, program_tracks=3,
                       track_sectors=12, read_buf=0xce00, text_origin=0xf3c8, address_probe=2,
                       address_sector=15,
                       zexall_cylinder=1, zexdoc_cylinder=4)
        fixture = (ipl, monitor, 256, 3072)
        for index, value, reason in (
            (0, {k: v for k, v in ipl.items() if k != 'monitor_sectors'},
             'missing monitor_sectors or result_sector symbol'),
            (0, dict(ipl, monitor_sectors=11), 'assembly sector layout differs from builder'),
            (1, dict(monitor, result_sector=15), 'assembly sector layout differs from builder'),
            (2, 257, 'IPL exceeds one sector'),
            (3, 3073, 'monitor exceeds reserved sectors'),
            (1, dict(monitor, result_sector=13), 'result sector overlaps monitor or lies outside track'),
            (1, dict(monitor, result_sector=17), 'result sector overlaps monitor or lies outside track'),
            (1, dict(monitor, log_buf=0x3000), 'assembly memory or track bindings differ'),
        ):
            with self.subTest(index=index, value=value):
                builder.check_layout(*fixture)
                mutated = list(fixture)
                mutated[index] = value
                with self.assertRaises(builder.FormatError) as err:
                    builder.check_layout(*mutated)
                self.assertEqual(err.exception.code, 'Z80DIAG_LAYOUT')
                self.assertEqual(str(err.exception), reason)


    def test_range_overlap(self):
        builder.check_ranges(((0x100, 0x3000), (0x8000, 0x2000)), 65536)
        with self.assertRaises(builder.FormatError) as err:
            builder.check_ranges(((0x100, 0x3000), (0x3000, 0x2000)), 65536)
        self.assertEqual(err.exception.code, 'Z80DIAG_LAYOUT')


class ImageTest(unittest.TestCase):
    def cli(self, *args):
        return subprocess.run([sys.executable, str(HERE / 'build.py'), *map(str, args)],
                              capture_output=True, text=True, check=False)

    def test_crc_vector(self):
        self.assertEqual(binascii.crc_hqx(IDENT_VECTOR[:-2], 0xffff), 0x1a76)
        self.assertEqual(IDENT_VECTOR[-2:], b'\x76\x1a')

    def test_extract_round_trip(self):
        with tempfile.TemporaryDirectory(prefix='z80diag-') as temp:
            image = Path(temp) / 'returned.d88'
            output = Path(temp) / 'record.json'
            image.write_bytes(passing_disk())
            result = self.cli('extract', image, '--output', output)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(output.read_text(), result.stdout)
        self.assertEqual(json.loads(result.stdout), {
            'version': 2, 'type': 'IDENT', 'flags': 0x01, 'machine_word': 0x1234,
            'port_30': 0x12, 'port_31': 0x34, 'port_6e': 0x56, 'port_40': 2,
            'rom_window': None, 'track_mapping': 'cylinder',
        })

    def test_log_content(self):
        text = b'X' * 257 + b'\r\n'
        data = b'ZD80\x02\x02' + struct.pack('<HBB', len(text) + 2, 2, 1) + text
        crc = struct.pack('<H', binascii.crc_hqx(data, 0xffff))
        wire = (data + crc).ljust(9216, b'\0')
        record = builder.decode_record(wire)
        self.assertEqual(record, dict(version=2, type='LOG', program='ZEXDOC', state='complete',
                                      length=len(text), text=text.decode('ascii')))
        for offset, code, repair in ((8, 'Z80DIAG_SCHEMA', True), (9, 'Z80DIAG_SCHEMA', True),
                                     (256, 'Z80DIAG_BAD_CRC', False), (9215, 'Z80DIAG_SCHEMA', False)):
            with self.subTest(offset=offset):
                self.assertEqual(builder.decode_record(wire), record)
                mutated = bytearray(wire)
                mutated[offset] ^= 4
                if repair:
                    struct.pack_into('<H', mutated, len(data),
                                     binascii.crc_hqx(mutated[:len(data)], 0xffff))
                self.assert_rejected(code, builder.decode_record, mutated)

    def test_track_content_and_extract(self):
        header = b'ZD80\x02\x03\x06\0\x07\0\x03\0\0\0'
        wire = (header + struct.pack('<H', binascii.crc_hqx(header, 0xffff))).ljust(256, b'\0')
        expected = dict(version=2, type='TRACK', cylinder=7, head=0, role=3, part=0, program_crc=0)
        self.assertEqual(builder.decode_record(wire), expected)
        for offset, repair, code in ((8, False, 'Z80DIAG_BAD_CRC'),
                                     *((i, True, 'Z80DIAG_SCHEMA') for i in (8, 9, 10, 11, 12, 255))):
            with self.subTest(offset=offset, repair=repair):
                mutated = bytearray(wire)
                mutated[offset] ^= 1
                if repair:
                    struct.pack_into('<H', mutated, 14, binascii.crc_hqx(mutated[:14], 0xffff))
                self.assert_rejected(code, builder.decode_record, mutated)
        offset = (14 * 16 + 14) * 256
        flat = bytearray(offset + 256)
        flat[offset:] = wire
        with tempfile.TemporaryDirectory(prefix='z80diag-') as temp:
            image = Path(temp) / 'track.d88'
            image.write_bytes(builder.make_disk(flat))
            result = self.cli('extract', image, '--record', 'track', '--cylinder', 7)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout), expected)
            # A valid record for part 1 must not be accepted in part 0's slot.
            flat[offset + 8] = 8
            flat[offset + 11] = 1
            struct.pack_into('<H', flat, offset + 14, binascii.crc_hqx(flat[offset:offset + 14], 0xffff))
            image.write_bytes(builder.make_disk(flat))
            result = self.cli('extract', image, '--record', 'track', '--cylinder', 7)
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stderr.partition(':')[0], 'Z80DIAG_SCHEMA')

    def test_extract_content_negatives(self):
        for offset, value, code in (
            (0, ord('!'), 'Z80DIAG_BAD_MAGIC'),
            (18, 1, 'Z80DIAG_BAD_CRC'),
            (7, 1, 'Z80DIAG_TRUNCATED'),
        ):
            with self.subTest(code=code):
                record = bytearray(builder.result_sector(passing_disk()))
                builder.decode_record(record)
                self.assertNotEqual(record[offset], value)
                record[offset] = value
                with self.assertRaises(builder.FormatError) as err:
                    builder.decode_record(record)
                self.assertEqual(err.exception.code, code)

    def assert_rejected(self, code, operation, data):
        with self.assertRaises(builder.FormatError) as err:
            operation(data)
        self.assertEqual(err.exception.code, code)

    def test_port_swap_preserves_sum_but_breaks_crc(self):
        record = bytearray(builder.result_sector(passing_disk()))
        builder.decode_record(record)
        record[11], record[12] = record[12], record[11]
        self.assert_rejected('Z80DIAG_BAD_CRC', builder.decode_record, record)

    def test_schema_negatives(self):
        for offset, value in ((4, 1), (14, 1), (17, 3), (20, 1)):
            with self.subTest(offset=offset, value=value):
                record = bytearray(builder.result_sector(passing_disk()))
                builder.decode_record(record)
                record[offset] = value
                # Preserve the derived integrity field to isolate the schema violation.
                struct.pack_into('<H', record, 18, binascii.crc_hqx(record[:18], 0xffff))
                self.assert_rejected('Z80DIAG_SCHEMA', builder.decode_record, record)
        # A valid Z80 fixture must not carry a native machine word.
        record = bytearray(IDENT_VECTOR.ljust(256, b'\0'))
        record[8:11] = bytes((0x29, 0, 0))
        struct.pack_into('<H', record, 18, binascii.crc_hqx(record[:18], 0xffff))
        builder.decode_record(record)
        record[9] = 1
        struct.pack_into('<H', record, 18, binascii.crc_hqx(record[:18], 0xffff))
        self.assert_rejected('Z80DIAG_SCHEMA', builder.decode_record, record)

    def test_d88_negatives(self):
        for code, mutate in (
            ('Z80DIAG_D88_TYPE', lambda disk: disk.__setitem__(0x1b, 0x20)),
            ('Z80DIAG_D88_DUPLICATE', lambda disk: disk.__setitem__(RESULT_OFFSET + 256 + 2, 14)),
            ('Z80DIAG_D88_BOUNDS', lambda disk: struct.pack_into('<I', disk, 0x24, RESULT_OFFSET - 16)),
            ('Z80DIAG_D88_SIZE', lambda disk: disk.append(0)),
        ):
            with self.subTest(code=code):
                disk = passing_disk()
                builder.decode_record(builder.result_sector(disk))
                mutate(disk)
                self.assert_rejected(code, builder.result_sector, disk)

    def test_extract_short_d88(self):
        disk = passing_disk()
        builder.decode_record(builder.result_sector(disk))
        with tempfile.TemporaryDirectory(prefix='z80diag-') as temp:
            image = Path(temp) / 'returned.d88'
            image.write_bytes(disk[:-1])
            result = self.cli('extract', image)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, '')
        self.assertEqual(result.stderr.partition(':')[0], 'Z80DIAG_TRUNCATED')


if __name__ == '__main__':
    unittest.main()
