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
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
from test_format import CRC_VECTOR, HERE, RESULT_OFFSET, builder


class BuildTest(unittest.TestCase):
    def cli(self, *args):
        return subprocess.run([sys.executable, str(HERE / 'build.py'), *map(str, args)],
                              capture_output=True, text=True, check=False)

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
        self.assertIn(CRC_VECTOR, first[0x2b0 + 272:RESULT_OFFSET])

    def test_title_hash(self):
        boot, monitor = builder.binaries(ASSEMBLER)
        prefix = b'Z80DIAG V1  MONITOR '
        start = monitor.index(prefix) + len(prefix)
        zeroed = monitor[:start] + b'00000000' + monitor[start + 8:]
        expected = hashlib.sha256(boot.ljust(256, b'\0') + zeroed).hexdigest()[:8].upper()
        self.assertEqual(monitor[start:start + 8], expected.encode('ascii'))

    def test_reference_check(self):
        result = self.cli('--assembler', ASSEMBLER, '--check')
        if (HERE / 'images' / builder.IMAGE_NAME).is_file():
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stderr.partition(':')[0], 'Z80DIAG_NOT_TRACKED')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler', required=True)
    args = parser.parse_args()
    ASSEMBLER = args.assembler
    unittest.main(argv=[sys.argv[0]])
