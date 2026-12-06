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


RESULT_OFFSET = 0x2b0 + 9 * (16 + 256) + 16  # track zero, R=10
CRC_VECTOR = bytes.fromhex('5a 44 38 30 01 01 09 00 01 34 12 12 34 56 00 00 02 33 0b')


def passing_disk():
    # Independent wire fixture: replace only the reserved sector payload.
    disk = bytearray(builder.make_disk())
    disk[RESULT_OFFSET:RESULT_OFFSET + 256] = CRC_VECTOR.ljust(256, b'\0')
    return disk


class LayoutTest(unittest.TestCase):
    def test_layout_negatives(self):
        fixture = ({'monitor_sectors': 8}, {'result_sector': 10}, 256, 2048)
        for index, value, reason in (
            (0, {}, 'missing monitor_sectors or result_sector symbol'),
            (1, {}, 'missing monitor_sectors or result_sector symbol'),
            (0, {'monitor_sectors': 7}, 'assembly sector layout differs from builder'),
            (1, {'result_sector': 11}, 'assembly sector layout differs from builder'),
            (2, 257, 'IPL exceeds one sector'),
            (3, 2049, 'monitor exceeds reserved sectors'),
            (1, {'result_sector': 9}, 'result sector overlaps monitor or lies outside track'),
            (1, {'result_sector': 17}, 'result sector overlaps monitor or lies outside track'),
        ):
            with self.subTest(index=index, value=value):
                builder.check_layout(*fixture)
                mutated = list(fixture)
                mutated[index] = value
                with self.assertRaises(builder.FormatError) as err:
                    builder.check_layout(*mutated)
                self.assertEqual(err.exception.code, 'Z80DIAG_LAYOUT')
                self.assertEqual(str(err.exception), reason)


class ImageTest(unittest.TestCase):
    def cli(self, *args):
        return subprocess.run([sys.executable, str(HERE / 'build.py'), *map(str, args)],
                              capture_output=True, text=True, check=False)

    def test_crc_vector(self):
        self.assertEqual(binascii.crc_hqx(CRC_VECTOR[:-2], 0xffff), 0x0b33)
        self.assertEqual(CRC_VECTOR[-2:], b'\x33\x0b')

    def test_extract_round_trip(self):
        with tempfile.TemporaryDirectory(prefix='z80diag-') as temp:
            image = Path(temp) / 'returned.d88'
            output = Path(temp) / 'record.json'
            image.write_bytes(passing_disk())
            result = self.cli('extract', image, '--output', output)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(output.read_text(), result.stdout)
        self.assertEqual(json.loads(result.stdout), {
            'version': 1, 'type': 'IDENT', 'flags': 0x01, 'machine_word': 0x1234,
            'port_30': 0x12, 'port_31': 0x34, 'port_6e': 0x56, 'port_40': 2,
            'rom_window': None,
        })

    def test_extract_content_negatives(self):
        for offset, value, code in (
            (0, ord('!'), 'Z80DIAG_BAD_MAGIC'),
            (17, 1, 'Z80DIAG_BAD_CRC'),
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
        for offset, value in ((14, 1), (19, 1)):
            with self.subTest(offset=offset):
                record = bytearray(builder.result_sector(passing_disk()))
                builder.decode_record(record)
                record[offset] = value
                # Preserve the derived integrity field to isolate the schema violation.
                struct.pack_into('<H', record, 17, binascii.crc_hqx(record[:17], 0xffff))
                self.assert_rejected('Z80DIAG_SCHEMA', builder.decode_record, record)
        # A valid Z80 fixture must not carry a native machine word.
        record = bytearray(CRC_VECTOR.ljust(256, b'\0'))
        record[8:11] = bytes((0x29, 0, 0))
        struct.pack_into('<H', record, 17, binascii.crc_hqx(record[:17], 0xffff))
        builder.decode_record(record)
        record[9] = 1
        struct.pack_into('<H', record, 17, binascii.crc_hqx(record[:17], 0xffff))
        self.assert_rejected('Z80DIAG_SCHEMA', builder.decode_record, record)

    def test_d88_negatives(self):
        for code, mutate in (
            ('Z80DIAG_D88_TYPE', lambda disk: disk.__setitem__(0x1b, 0x20)),
            ('Z80DIAG_D88_DUPLICATE', lambda disk: disk.__setitem__(RESULT_OFFSET + 256 + 2, 10)),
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
