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

"""Checks of the TSPWIDE probe: committed disk, source and photographs.

The content validator of demos/tsp-wide/build-d88.py must accept the
committed disk and reject each single mutation with its own error code; the
source must still assemble to the photographed program (skipped without
NASM); the photographs must be the listed ones and carry no metadata.
"""

import hashlib
import importlib.util
import lzma
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
DEMO = ROOT / "demos" / "tsp-wide"
PHOTOS = ROOT / "docs" / "modernization" / "tsp-wide-photos"
SPEC = importlib.util.spec_from_file_location("tsp_wide_under_test", DEMO / "build-d88.py")
builder = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(builder)
msdos4 = builder.load_module("pc88va_all_demos_msdos4_builder", builder.MSDOS4_BUILDER)
helper = builder.load_module("pc88va_all_demos_bootable_builder", msdos4.BOOTABLE_BUILDER)
module = helper.load_pcengine_module()
IMAGE = lzma.decompress((DEMO / f"{builder.STEM}.d88.xz").read_bytes())
FILES = msdos4.disk_files(module.PcEngineDisk(IMAGE), module)


def locate(name):
    """Image offset of the first data byte of a root file."""
    disk = module.PcEngineDisk(IMAGE)
    offset, _ = module.find_entry(disk.root, module.short_name(name))
    cluster = struct.unpack_from("<H", disk.root, offset + 26)[0]
    return disk.normal_sectors[module.DATA_START_LBA + cluster - 2][0]


def segments(data):
    """The JPEG marker bytes before the image data."""
    found, at = [], 2
    while data[at + 1] != 0xDA:
        found.append(data[at + 1])
        at += 2 + struct.unpack_from(">H", data, at + 2)[0]
    return found


class TspWideDisk(unittest.TestCase):
    def errors(self, image):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for name in builder.NAMES:
                (root / name).write_bytes(FILES[name])
            return builder.validate_image(image, root, msdos4, builder.NAMES)

    def mutated(self, offset):
        image = bytearray(IMAGE)
        image[offset] ^= 0x01
        return self.errors(bytes(image))

    def test_committed_disk(self):
        self.assertEqual(self.errors(IMAGE), [])
        self.assertEqual(hashlib.sha256(FILES["TSPWIDE.COM"]).hexdigest(),
                         builder.PHOTOGRAPHED_COM_SHA256)
        self.assertEqual(FILES["AUTOEXEC.BAT"], builder.AUTOEXEC)

    def test_changed_program(self):
        self.assertEqual(self.mutated(locate("TSPWIDE.COM")), ["TSPWIDE_PAYLOAD_MISMATCH"])

    def test_changed_system_file(self):
        self.assertEqual(self.mutated(locate("COMMAND.COM")), ["TSPWIDE_SYSTEM_FILE_MISMATCH"])

    def test_source_is_the_photographed_program(self):
        nasm = shutil.which(os.environ.get("NASM", "nasm"))
        if nasm is None:
            self.skipTest("NASM not found")
        with tempfile.TemporaryDirectory() as temporary:
            program = Path(temporary) / "tspwide.com"
            subprocess.run([nasm, "-w+error", "-f", "bin", "-o", str(program),
                            str(DEMO / "tspwide.asm")], check=True)
            self.assertEqual(program.read_bytes(), FILES["TSPWIDE.COM"])


class TspWidePhotographs(unittest.TestCase):
    def test_listed_and_without_metadata(self):
        listed = dict(reversed(line.split("  ")) for line in
                      (PHOTOS / "SHA256SUMS").read_text().splitlines())
        found = {path.name: path.read_bytes() for path in PHOTOS.glob("*.jpg")}
        self.assertEqual({name: hashlib.sha256(data).hexdigest()
                          for name, data in found.items()}, listed)
        self.assertEqual(len(listed), 25)
        for name, data in found.items():
            # APP0 (JFIF) only: no Exif, XMP, IPTC or comment.
            self.assertFalse([m for m in segments(data) if 0xE1 <= m <= 0xEF or m == 0xFE], name)


if __name__ == "__main__":
    unittest.main()
