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

"""Build-only tests requiring z80asm 1.8."""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
from test_format import IDENT_VECTOR, HERE, RESULT_OFFSET, builder
from check_exercisers import program_from_image


class BuildTest(unittest.TestCase):
    def cli(self, *args, env=None):
        return subprocess.run([sys.executable, str(HERE / 'build.py'), *map(str, args)],
                              capture_output=True, text=True, check=False, env=env)

    def test_determinism(self):
        with tempfile.TemporaryDirectory(prefix='z80diag-') as temp:
            root = Path(temp)
            for output in (root / 'first', root / 'second'):
                result = self.cli('--assembler', ASSEMBLER, '--output-dir', output, 'build')
                self.assertEqual(result.returncode, 0, result.stderr)
            first = (root / 'first' / builder.IMAGE_NAME).read_bytes()
            second = (root / 'second' / builder.IMAGE_NAME).read_bytes()
        self.assertEqual(first, second)
        self.assertEqual(len(first), 0x2b0 + 80 * 16 * (16 + 256))
        self.assertEqual(struct.unpack_from('<I', first, 0x1c)[0], len(first))
        self.assertEqual(first[RESULT_OFFSET:RESULT_OFFSET + 256], bytes(256))
        # Bind the guest's boot-time CRC self-test to the host's wire fixture.
        self.assertIn(IDENT_VECTOR, builder.track_sectors(first, 0, range(2, 14)))
        expected_tracks = ((1, 0), (1, 1), (1, 2), (2, 0), (2, 1), (2, 2),
                           (3, 0), (3, 1), (3, 2))
        for cylinder, (role, part) in enumerate(expected_tracks, 1):
            result = builder.decode_record(builder.track_sectors(first, 2 * cylinder, [15]))
            self.assertEqual((result['cylinder'], result['head'], result['role'], result['part']),
                             (cylinder, 0, role, part))

    def test_title_hash(self):
        boot, monitor, programs = builder.components(ASSEMBLER)
        prefix = b'Z80DIAG V1  MONITOR '
        start = monitor.index(prefix) + len(prefix)
        zeroed = monitor[:start] + b'00000000' + monitor[start + 8:]
        expected = hashlib.sha256(boot.ljust(256, b'\0') + zeroed +
                                  b''.join(programs.values())).hexdigest()[:8].upper()
        self.assertEqual(monitor[start:start + 8], expected.encode('ascii'))

    def test_runner_program_bytes(self):
        _, _, programs = builder.components(ASSEMBLER)
        disk = builder.build(ASSEMBLER)
        for name, stock in programs.items():
            self.assertEqual(program_from_image(disk, name, stock), stock)
        # Single byte mutation in the first program sector, with valid D88 geometry.
        mutated = bytearray(disk)
        track = 2 * builder.PROGRAM_CYLINDERS['zexall']
        start, = struct.unpack_from('<I', mutated, 0x20 + 4 * track)
        mutated[start + 16] ^= 1
        with self.assertRaisesRegex(ValueError, '^Z80DIAG_PROGRAM_BYTES:'):
            program_from_image(mutated, 'zexall', programs['zexall'])

    def test_gpl_aggregate(self):
        disk = builder.build(ASSEMBLER)
        licence = (HERE.parent / 'external/zex/LICENSE.txt').read_bytes()
        for start, content in ((builder.LICENSE_TRACK, licence), (builder.NOTICE_TRACK, builder.NOTICE)):
            tracks = (len(content) + builder.TRACK_SIZE - 1) // builder.TRACK_SIZE
            stored = b''.join(builder.track_sectors(disk, track, range(1, 17))
                              for track in range(start, start + tracks))
            self.assertEqual(stored, content.ljust(len(stored), b'\0'))

    def test_check_assembler_version_before_cache(self):
        with tempfile.TemporaryDirectory(prefix='z80diag-empty-cache-') as cache:
            env = dict(os.environ, VAEG_CACHE_DIR=cache)
            # The preflight only looks up these executables; neither should run.
            args = ('--check', '--nasm', sys.executable, '--ndisasm', sys.executable)
            baseline = self.cli(*args, '--assembler', ASSEMBLER, env=env)
            self.assertEqual(baseline.returncode, 77, baseline.stderr)
            self.assertEqual(baseline.stderr.strip(), 'NOT_RUN: pinned MS-DOS image is not cached')
            # Python is runnable and answers --version, but is not z80asm 1.8.
            result = self.cli(*args, '--assembler', sys.executable, env=env)
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertEqual(result.stderr.partition(':')[0], 'Z80DIAG_ASSEMBLER_VERSION')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler', required=True)
    args = parser.parse_args()
    ASSEMBLER = args.assembler
    unittest.main(argv=[sys.argv[0]])
