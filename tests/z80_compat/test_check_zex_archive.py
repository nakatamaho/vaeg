#!/usr/bin/env python3
# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
# 1. Redistributions of source code must retain the above copyright notice,
#    this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
# WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
# EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
# EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
# OF THE POSSIBILITY OF SUCH DAMAGE.

"""Focused tests for the ADR-0015 source/release archive modes."""

import io
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))

import check_zex_archive as checker  # noqa: E402

ZEX_FILES = {
    path: (ROOT / path).read_bytes() for path in checker.SOURCE_ARCHIVE_ZEX_FILES
}
PLAIN = ("README.md", b"plain file\n")


def codes(violations):
    return sorted(violation.split(" ", 1)[0] for violation in violations)


def inspect(members, mode):
    violations = []
    for name, data in members:
        checker.inspect_member(name, data, violations, mode)
    return violations


class SourceModeTest(unittest.TestCase):
    def fixture(self):
        return [PLAIN, *ZEX_FILES.items()]

    def test_fixture_passes(self):
        self.assertEqual(inspect(self.fixture(), checker.MODE_SOURCE), [])

    def test_prefixed_archive_passes(self):
        members = [("vaeg-1/" + name, data) for name, data in self.fixture()]
        self.assertEqual(inspect(members, checker.MODE_SOURCE), [])

    def test_recorded_name_elsewhere(self):
        members = self.fixture()
        members.append(("tools/zexdoc.src", ZEX_FILES["external/zex/zexdoc.src"]))
        self.assertEqual(
            codes(inspect(members, checker.MODE_SOURCE)), ["ZEX_CONTENT", "ZEX_NAME"]
        )

    def test_modified_recorded_file(self):
        members = self.fixture()
        members[1] = (members[1][0], members[1][1] + b"; edited\n")
        self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), ["ZEX_NAME"])

    def test_stock_binary_rejected(self):
        members = self.fixture()
        members.append(("external/zex/zexdoc.cim", b"\x00"))
        self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), ["ZEX_NAME"])

    def test_neon3_external_root_is_recorded(self):
        members = self.fixture()
        members.append(("external/neon3-1.5/CONFIG3_286.INC", b"; data\n"))
        self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), [])

    def test_unrecorded_external_root(self):
        members = self.fixture()
        members.append(("external/other/file.c", b"int x;\n"))
        self.assertEqual(
            codes(inspect(members, checker.MODE_SOURCE)), ["EXTERNAL_ROOT"]
        )


class RecordedPatchTest(unittest.TestCase):
    def setUp(self):
        self.name = "docs/agents/reports/upd9002_instruction_fetch_flag.patch"
        self.data = (ROOT / self.name).read_bytes()
        self.fixture = [PLAIN, (self.name, self.data)]
        # Every negative starts from this independently passing content fixture.
        self.assertEqual(inspect(self.fixture, checker.MODE_SOURCE), [])

    def test_exact_recorded_patch(self):
        self.assertEqual(inspect(self.fixture, checker.MODE_SOURCE), [])

    def test_prefixed_recorded_patch(self):
        members = [("vaeg-source/" + name, data) for name, data in self.fixture]
        self.assertEqual(inspect(members, checker.MODE_SOURCE), [])

    def test_modified_patch_content(self):
        for name in checker.SOURCE_ARCHIVE_PATCHES:
            with self.subTest(name=name):
                data = (ROOT / name).read_bytes()
                self.assertEqual(inspect([PLAIN, (name, data)], checker.MODE_SOURCE), [])
                members = [PLAIN, (name, data + b"\n")]
                self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), ["PATCH_CONTENT"])

    def test_same_content_elsewhere(self):
        members = [PLAIN, ("docs/agents/reports/other.patch", self.data)]
        self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), ["PATCH_UNAPPROVED"])

    def test_reject_work_artifact(self):
        members = [PLAIN, (self.name + ".rej", self.data)]
        self.assertEqual(codes(inspect(members, checker.MODE_SOURCE)), ["PATCH_WORK"])

    def test_reject_recorded_patch_in_release(self):
        self.assertEqual(inspect([PLAIN], checker.MODE_RELEASE), [])
        for name in checker.SOURCE_ARCHIVE_PATCHES:
            with self.subTest(name=name):
                members = [PLAIN, (name, (ROOT / name).read_bytes())]
                self.assertEqual(codes(inspect(members, checker.MODE_RELEASE)), ["PATCH_UNAPPROVED"])


class FreeRomTest(unittest.TestCase):
    MODES = (checker.MODE_SOURCE, checker.MODE_RELEASE)

    def setUp(self):
        self.fixture = [PLAIN, *((name, (ROOT / name).read_bytes())
                                 for name in checker.FREE_ROMS)]
        for mode in self.MODES:
            self.assertEqual(inspect(self.fixture, mode), [])

    def test_prefixed_archive_passes(self):
        members = [("vaeg-1/" + name, data) for name, data in self.fixture]
        for mode in self.MODES:
            self.assertEqual(inspect(members, mode), [])

    def test_every_bundled_rom_is_listed(self):
        bundled = {path.relative_to(ROOT).as_posix()
                   for path in (ROOT / "extra/88Behavior").glob("*.rom")}
        self.assertEqual(bundled, set(checker.FREE_ROMS))

    def test_changed_rom(self):
        name, data = self.fixture[1]
        self.fixture[1] = (name, bytes([data[0] ^ 1]) + data[1:])
        for mode in self.MODES:
            self.assertEqual(codes(inspect(self.fixture, mode)), ["FREE_ROM_HASH"])

    def test_same_rom_elsewhere(self):
        members = self.fixture + [("extra/other/n88.rom", self.fixture[1][1])]
        for mode in self.MODES:
            self.assertEqual(codes(inspect(members, mode)), ["PRIVATE_MEDIA"])

    def test_unlisted_rom_in_the_directory(self):
        members = self.fixture + [("extra/88Behavior/other.rom", b"other")]
        for mode in self.MODES:
            self.assertEqual(codes(inspect(members, mode)), ["PRIVATE_MEDIA"])


class ReleaseModeTest(unittest.TestCase):
    def test_plain_package_passes(self):
        self.assertEqual(inspect([PLAIN], checker.MODE_RELEASE), [])

    def test_recorded_source_rejected(self):
        name = "external/zex/zexdoc.src"
        violations = inspect([PLAIN, (name, ZEX_FILES[name])], checker.MODE_RELEASE)
        self.assertEqual(codes(violations), ["ZEX_CONTENT", "ZEX_NAME"])

    def test_default_mode_is_release(self):
        name = "external/zex/LICENSE.txt"
        violations = []
        checker.inspect_member(name, ZEX_FILES[name], violations)
        self.assertEqual(codes(violations), ["ZEX_CONTENT"])


DIAG_FILES = [(checker.DIAG_DIR + name, (ROOT / checker.DIAG_DIR / name).read_bytes())
              for name in (*checker.DIAG_IMAGES, *checker.DIAG_MANIFESTS)]


class DiagnosticMediaTest(unittest.TestCase):
    def setUp(self):
        self.fixture = [PLAIN, *DIAG_FILES]
        self.assertEqual(self.audit(self.fixture), [])

    def audit(self, members, mode=checker.MODE_SOURCE):
        return codes(checker.inspect_members(((data, name) for name, data in members),
                                             lambda data: data, mode)[1])

    def test_common_archive_wrapper(self):
        self.assertEqual(self.audit([('vaeg-source/' + name, data)
                                    for name, data in self.fixture]), [])

    def test_copied_to_another_path(self):
        name, data = DIAG_FILES[0]
        self.assertEqual(self.audit(self.fixture + [('nested/' + name, data)]), ['DIAG_PATH'])

    def test_changed_byte(self):
        name, data = DIAG_FILES[0]
        self.fixture[1] = (name, bytes([data[0] ^ 1]) + data[1:])
        self.assertEqual(self.audit(self.fixture), ['DIAG_HASH'])

    def test_unlisted(self):
        self.assertEqual(self.audit(self.fixture + [(checker.DIAG_DIR + 'other.d88', b'other')]),
                         ['DIAG_UNLISTED'])

    def test_missing(self):
        del self.fixture[1]
        self.assertEqual(self.audit(self.fixture), ['DIAG_MISSING'])

    def test_generic_private_disk(self):
        self.assertEqual(self.audit(self.fixture + [('other.d88', b'other')]), ['PRIVATE_MEDIA'])

    def manifest_index(self, basename):
        return next(i for i, (name, _) in enumerate(self.fixture)
                    if name == checker.DIAG_DIR + basename)

    def test_modified_allowlist(self):
        i = self.manifest_index('ALLOWED')
        name, data = self.fixture[i]
        self.fixture[i] = (name, data + b'other.d88\n')
        self.assertEqual(self.audit(self.fixture), ['DIAG_ALLOWLIST'])

    def test_modified_manifest_hash(self):
        i = self.manifest_index('SHA256SUMS')
        name, data = self.fixture[i]
        # Flip a bit so that the first hex digit always changes.
        self.fixture[i] = (name, bytes([data[0] ^ 1]) + data[1:])
        self.assertEqual(self.audit(self.fixture), ['DIAG_SUMS'])

    def test_modified_payload_name(self):
        i = self.manifest_index('SHA256SUMS')
        name, data = self.fixture[i]
        old = b'  z80diag-lsx.d88/bootstrap\n'
        self.assertEqual(data.count(old), 1)
        self.fixture[i] = (name, data.replace(old, b'  z80diag-lsx.d88/other\n', 1))
        self.assertEqual(self.audit(self.fixture), ['DIAG_SUMS'])

    def test_replaced_listing(self):
        i = self.manifest_index('LISTING.md')
        self.fixture[i] = (self.fixture[i][0], b'# Replacement listing\n')
        self.assertEqual(self.audit(self.fixture), ['DIAG_LISTING'])

    def test_missing_listing(self):
        del self.fixture[self.manifest_index('LISTING.md')]
        self.assertEqual(self.audit(self.fixture), ['DIAG_LISTING'])

    def test_duplicate_listing(self):
        self.fixture.append(self.fixture[self.manifest_index('LISTING.md')])
        self.assertEqual(self.audit(self.fixture), ['DIAG_DUPLICATE'])

    def test_image_in_release(self):
        fixture = [PLAIN]
        self.assertEqual(self.audit(fixture, checker.MODE_RELEASE), [])
        name, data = DIAG_FILES[0]
        for image_name in (name, 'z80diag.bin'):
            with self.subTest(name=image_name):
                self.assertEqual(self.audit(fixture + [(image_name, data)], checker.MODE_RELEASE),
                                 ['DIAG_RELEASE'])


class IntegrationTest(unittest.TestCase):
    def run_checker(self, mode, archive):
        return subprocess.run(
            [sys.executable, str(HERE / "check_zex_archive.py"), "--mode", mode, str(archive)],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_modes_on_one_archive(self):
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "source.tar.gz"
            with tarfile.open(archive, "w:gz") as output:
                for name, data in [PLAIN, *ZEX_FILES.items(), *DIAG_FILES,
                                   *[(path, (ROOT / path).read_bytes())
                                     for path in checker.SOURCE_ARCHIVE_PATCHES]]:
                    info = tarfile.TarInfo(name)
                    info.size = len(data)
                    output.addfile(info, io.BytesIO(data))
            source = self.run_checker("source", archive)
            self.assertEqual(source.returncode, 0, source.stdout)
            release = self.run_checker("release", archive)
            self.assertEqual(release.returncode, 1, release.stdout)
            self.assertIn("ZEX_NAME", release.stdout)


if __name__ == "__main__":
    unittest.main()
