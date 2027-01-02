#!/usr/bin/env python3
# Copyright (c) 2027 Nakata Maho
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
"""The bundled PC88Behavior ROM set and the checks of its build tool (M216)."""
import importlib.util
from pathlib import Path
import shutil
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "pc88behavior_build", ROOT / "tools/pc88behavior/build.py")
BUILD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILD)


class Roms(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.copy = Path(temp.name) / "set"
        shutil.copytree(BUILD.TRACKED, self.copy)
        BUILD.verify(self.copy)
        BUILD.compare(BUILD.TRACKED, self.copy)

    def fails(self, code, call, *args):
        with self.assertRaises(BUILD.CheckError) as caught:
            call(*args)
        self.assertEqual(caught.exception.code, code)

    def flip(self, name):
        data = bytearray((self.copy / name).read_bytes())
        data[100] ^= 1
        (self.copy / name).write_bytes(data)

    def test_tracked_set(self):
        BUILD.verify(BUILD.TRACKED)

    def test_changed_rom(self):
        self.flip("n88.rom")
        self.fails("PC88BEHAVIOR_HASH_MISMATCH", BUILD.verify, self.copy)

    def test_changed_rom_and_list(self):
        self.flip("n88.rom")
        (self.copy / "SHA256SUMS").write_text(BUILD.sums_text(self.copy), "utf-8")
        self.fails("PC88BEHAVIOR_NOT_PINNED", BUILD.verify, self.copy)

    def test_empty_licence(self):
        (self.copy / "license-gw-basic.txt").write_bytes(b"")
        self.fails("PC88BEHAVIOR_HASH_MISMATCH", BUILD.verify, self.copy)

    def test_extra_rom(self):
        shutil.copyfile(self.copy / "n88.rom", self.copy / "jisyo.rom")
        self.fails("PC88BEHAVIOR_FILE_SET", BUILD.verify, self.copy)

    def test_missing_licence(self):
        (self.copy / "license-gw-basic.txt").unlink()
        self.fails("PC88BEHAVIOR_FILE_SET", BUILD.verify, self.copy)

    def test_other_commit(self):
        path = self.copy / "README.md"
        path.write_text(path.read_text("utf-8").replace(
            BUILD.PINNED_COMMIT, "0" * 40), "utf-8")
        self.fails("PC88BEHAVIOR_COMMIT_MISMATCH", BUILD.verify, self.copy)

    def test_rebuild_differs(self):
        self.flip("disk.rom")
        self.fails("PC88BEHAVIOR_REBUILD_MISMATCH", BUILD.compare,
                   BUILD.TRACKED, self.copy)


if __name__ == "__main__":
    unittest.main()
