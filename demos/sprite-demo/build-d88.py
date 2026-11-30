#!/usr/bin/env python3
"""Build the bootable MS-DOS 4.0 sprite demo disk and its .d88.xz (M178).

The system files come from the FreeDOS-88VA project's MIT-licensed MS-DOS 4.0
for the PC-88VA (release msdos4-va.2, msdos4-pc88va-2hd.d88), checked by its
published SHA-256, exactly as for demos/disks/all-demos-msdos4.d88.xz.  The
payload is built here from this directory's sources: SPRDEMO.COM
(sprdemo.asm, NASM) and SPR4.DAT, SPR8.DAT, SPR16.DAT (gen_data.py,
synthetic images).  Directory entries get a fixed time stamp, so the same
inputs give the same bytes.  The raw D88 is written to --output-dir outside
the repository; the compressed companion goes to demos/sprite-demo/.
"""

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
# EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
# ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import lzma
import os
import subprocess
import sys
import tempfile
from pathlib import Path

DEMO_DIR = Path(__file__).resolve().parent
REPOSITORY_ROOT = DEMO_DIR.parents[1]
MSDOS4_BUILDER = REPOSITORY_ROOT / "tools" / "pc88va" / "build-all-demos-msdos4-disk.py"
STEM = "sprite-demo-msdos4"
NAMES = ("SPRDEMO.COM", "SPR4.DAT", "SPR8.DAT", "SPR16.DAT")


class BuildError(Exception):
    """A deterministic input or layout error."""


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise BuildError(f"could not load {path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def build_payload(root, work, nasm):
    """Write SPRDEMO.COM and the three .DAT files into root."""
    root.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, "-I", str(DEMO_DIR / "gen_data.py"),
                    str(work / "data.inc"), "--cpu", str(root)], check=True)
    subprocess.run([nasm, "-f", "bin", f"-I{work}/", f"-I{DEMO_DIR}/",
                    "-o", str(root / "SPRDEMO.COM"), str(DEMO_DIR / "sprdemo.asm")],
                   check=True, cwd=work)


def validate_image(image, payload_root, msdos4, names):
    """Content check: stable error codes, empty when the image holds only the
    release's boot sector and kept MS-DOS files plus this demo's payload."""
    helper = load_module("pc88va_all_demos_bootable_builder", msdos4.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    try:
        disk = module.PcEngineDisk(image)
    except module.DiskError:
        return ["M178_SPRDEMO_NOT_A_SYSTEM_DISK"]
    errors = []
    if hashlib.sha256(disk.boot_sector).hexdigest() != msdos4.MSDOS4_BOOT_SECTOR_SHA256:
        errors.append("M178_SPRDEMO_BOOT_SECTOR_MISMATCH")
    stored = msdos4.disk_files(disk, module)
    system = {name: stored.pop(name, None) for name in msdos4.MSDOS4_FILES_SHA256}
    if any(contents is None or hashlib.sha256(contents).hexdigest() != digest
           for (name, digest), contents in zip(msdos4.MSDOS4_FILES_SHA256.items(),
                                               system.values())):
        errors.append("M178_SPRDEMO_SYSTEM_FILE_MISMATCH")
    expected = {name: (payload_root / name).read_bytes() for name in names}
    if stored != expected:
        errors.append("M178_SPRDEMO_PAYLOAD_MISMATCH")
    return errors


def build_image(source, payload_root, msdos4):
    if hashlib.sha256(Path(source).read_bytes()).hexdigest() != msdos4.MSDOS4_SHA256:
        raise BuildError(f"source is not msdos4-pc88va-2hd.d88 of {msdos4.MSDOS4_RELEASE}")
    helper = load_module("pc88va_all_demos_bootable_builder", msdos4.BOOTABLE_BUILDER)
    module = helper.load_pcengine_module()
    module.fat_now = lambda: (msdos4.FIXED_FAT_TIME, msdos4.FIXED_FAT_DATE)
    with tempfile.TemporaryDirectory(prefix="vaeg-sprdemo-disk-") as temporary:
        disk = Path(temporary) / "sprdemo.d88"
        module.create_vanilla(str(source), str(disk))
        module.install_payload(str(disk), str(payload_root.parent))
        image = disk.read_bytes()
    if module.PcEngineDisk(image).system != "MS-DOS":
        raise BuildError("the result is not an MS-DOS system disk")
    return image


def main(argv=None):
    msdos4 = load_module("pc88va_all_demos_msdos4_builder", MSDOS4_BUILDER)
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", type=Path,
                        help=f"msdos4-pc88va-2hd.d88 of {msdos4.MSDOS4_RELEASE} (default: "
                             f"the shared cache, downloaded when missing)")
    parser.add_argument("--output-dir", required=True, type=Path,
                        help="directory for the raw D88s, outside the repository")
    parser.add_argument("--compressed-dir", type=Path, default=DEMO_DIR,
                        help="directory for the .d88.xz companion (default demos/sprite-demo)")
    parser.add_argument("--check", action="store_true",
                        help="build, and compare with the committed .d88.xz instead of "
                             "writing them")
    args = parser.parse_args(argv)
    nasm = os.environ.get("NASM", "nasm")
    output_dir = args.output_dir.resolve()
    compressed_dir = args.compressed_dir.resolve()
    results = []
    try:
        if output_dir == REPOSITORY_ROOT or REPOSITORY_ROOT in output_dir.parents:
            raise BuildError("the raw D88s must be written outside the repository")
        output_dir.mkdir(parents=True, exist_ok=True)
        stem = STEM
        if (output_dir / f"{stem}.d88").exists():
            raise BuildError(f"output already exists: {output_dir / f'{stem}.d88'}")
        if not args.check and (compressed_dir / f"{stem}.d88.xz").exists():
            raise BuildError(f"output already exists: {compressed_dir / f'{stem}.d88.xz'}")
        source = args.source if args.source is not None else msdos4.cached_source()
        with tempfile.TemporaryDirectory(prefix="vaeg-sprdemo-payload-") as temporary:
            payload_root = Path(temporary) / "payload" / "root"
            work = Path(temporary) / "work"
            work.mkdir()
            build_payload(payload_root, work, nasm)
            image = build_image(source.resolve(), payload_root, msdos4)
            errors = validate_image(image, payload_root, msdos4, NAMES)
        if errors:
            raise BuildError(f"{stem}: " + " ".join(errors))
        compressed = lzma.compress(image, format=lzma.FORMAT_XZ,
                                   preset=lzma.PRESET_EXTREME | 9)
        if lzma.decompress(compressed) != image:
            raise BuildError(f"{stem}: the compressed image does not round-trip")
        xz = compressed_dir / f"{stem}.d88.xz"
        if args.check:
            if lzma.decompress(xz.read_bytes()) != image:
                raise BuildError(f"{stem}: M178_SPRDEMO_COMMITTED_IMAGE_DIFFERS")
        (output_dir / f"{stem}.d88").write_bytes(image)
        if not args.check:
            xz.write_bytes(compressed)
        results.append((stem, hashlib.sha256(image).hexdigest(),
                        hashlib.sha256(compressed).hexdigest()))
    except (BuildError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"error: {error}\n")
    for stem, image_sha, xz_sha in results:
        print(f"{stem}.d88 SHA-256 {image_sha}")
        if args.check:
            print(f"  matches {compressed_dir / (stem + '.d88.xz')}")
        else:
            print(f"  {stem}.d88.xz SHA-256 {xz_sha}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
