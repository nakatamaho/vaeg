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

"""Focused listing and distribution comparison tests without build tools."""

from pathlib import Path
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build


class ListingTest(unittest.TestCase):
    def setUp(self):
        self.generated = build.distribution_files([
            (build.LSX_IMAGE_NAME, b'image one', [('ipl', 'T0 S1', b'abc', '`ipl.asm`', 'BSD-2-Clause')]),
            (build.DOS_IMAGE_NAME, b'image two', []),
        ])
        directory = tempfile.TemporaryDirectory(prefix='z80diag-listing-')
        self.addCleanup(directory.cleanup)
        self.reference = Path(directory.name) / 'images'
        self.reference.mkdir()
        for name, data in self.generated.items():
            (self.reference / name).write_bytes(data)
        build.check_distribution(self.reference, self.generated)

    def test_generated_payload_row_and_hash(self):
        self.assertIn(b'| `ipl` | T0 S1 | 3 | `ipl.asm` | BSD-2-Clause |',
                      self.generated['LISTING.md'])
        self.assertIn(b'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'
                      b'  z80diag-lsx.d88/ipl\n', self.generated['SHA256SUMS'])
        self.assertEqual(self.generated['ALLOWED'], b'z80diag-lsx.d88\nz80diag-msdos4.d88\n')

    def mutate(self, name, code):
        path = self.reference / name
        data = path.read_bytes()
        path.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
        with self.assertRaises(build.FormatError) as error:
            build.check_distribution(self.reference, self.generated)
        self.assertEqual(error.exception.code, code)

    def test_image(self):
        self.mutate(build.LSX_IMAGE_NAME, 'Z80DIAG_BUILD_MISMATCH')

    def test_dos_image(self):
        self.mutate(build.DOS_IMAGE_NAME, 'Z80DIAG_BUILD_MISMATCH')

    def test_allowlist(self):
        self.mutate('ALLOWED', 'Z80DIAG_ALLOWLIST_MISMATCH')

    def test_sums(self):
        self.mutate('SHA256SUMS', 'Z80DIAG_SUMS_MISMATCH')

    def test_listing(self):
        self.mutate('LISTING.md', 'Z80DIAG_LISTING_MISMATCH')

    def test_extra_image(self):
        (self.reference / 'other.d88').write_bytes(b'extra image')
        with self.assertRaises(build.FormatError) as error:
            build.check_distribution(self.reference, self.generated)
        self.assertEqual(error.exception.code, 'Z80DIAG_DISTRIBUTION_EXTRA')

    def test_listed_file_replaced_by_symlink(self):
        listed = self.reference / build.LSX_IMAGE_NAME
        target = self.reference.parent / listed.name
        target.write_bytes(listed.read_bytes())
        link = self.reference.parent / 'image-link'
        try:
            link.symlink_to(target)
        except (NotImplementedError, OSError) as error:
            self.skipTest(f'cannot create a symlink: {error}')
        link.replace(listed)
        with self.assertRaises(build.FormatError) as error:
            build.check_distribution(self.reference, self.generated)
        self.assertEqual(error.exception.code, 'Z80DIAG_DISTRIBUTION_EXTRA')


if __name__ == '__main__':
    unittest.main()
