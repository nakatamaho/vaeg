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
"""Build or check the PC88Behavior ROM set in extra/PC88Behavior/ (M216).

  build.py verify                      the tracked files are the pinned ones
  build.py build --work-dir DIR        fetch the pinned sources and build the
                                       ROMs in a new DIR/build-*/rom
  build.py check --work-dir DIR        build and compare with the tracked files
  build.py update --work-dir DIR       build and replace the tracked files

The ROMs are never edited by hand: change PINNED_COMMIT, run update and
set SUMS_SHA256 to the value it prints.
"""
import argparse
import hashlib
import io
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

UPSTREAM = "https://github.com/uraraworks/PC88Behavior.git"
PINNED_COMMIT = "003c764315544b61d87fab7a6dc4e180c4d169a1"
# SHA-256 of SHA256SUMS, which lists the ROMs of this commit and the licences.
SUMS_SHA256 = "8bd7f70e569bbfe576a0deea2c4d3d6aa6bb429659d7e67f37bc4410725e1f0f"
# The start-up banner shows these; the upstream default is the local date.
BUILD_DATE = "2026-12-02"
FONTS = {
    "unscii/unscii-8.hex": (
        "https://raw.githubusercontent.com/viznut/unscii/"
        "257b4dfeb50651510fe8b9cf4f151a148a4490e4/fontfiles/unscii-8.hex",
        "03094f7fbab7085cf6a6b624cee61e47e71ce5d0c2f308c2f4436afdc17f776c"),
    "misaki/misaki_bdf_2021-05-05.zip": (
        "https://littlelimit.net/arc/misaki/misaki_bdf_2021-05-05.zip",
        "a275f173cf5935890f84d3e65d05b1bf73028e4d4bf41cb3de0ef3b5ebe8e217"),
}
# upstream name -> role name in vaeg (docs/modernization/extra-roms.md)
ROMS = {
    "N88.ROM": "n88.rom", "N88_0.ROM": "n88_0.rom", "N88_1.ROM": "n88_1.rom",
    "N88_2.ROM": "n88_2.rom", "N88_3.ROM": "n88_3.rom", "N88N.ROM": "n80.rom",
    "DISK.ROM": "disk.rom", "FONT.ROM": "font.rom",
    "KANJI1.ROM": "kanji1.rom", "KANJI2.ROM": "kanji2.rom",
}
LICENCES = {"LICENSE.txt", "license-gw-basic.txt", "license-misaki.txt",
            "license-shinonome.txt", "license-unscii.txt"}
DOCUMENTS = LICENCES | {"README.md", "SHA256SUMS"}
TRACKED = Path(__file__).resolve().parents[2] / "extra" / "PC88Behavior"


class CheckError(Exception):
    def __init__(self, code, text):
        super().__init__(f"{code}: {text}")
        self.code = code


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def sums_text(directory):
    return "".join(f"{sha256((directory / name).read_bytes())}  {name}\n"
                   for name in sorted(set(ROMS.values()) | LICENCES))


def verify(directory):
    """The directory holds exactly the listed files, with the listed hashes."""
    names = {p.name for p in directory.iterdir()}
    expected = set(ROMS.values()) | DOCUMENTS
    if names != expected:
        raise CheckError("PC88BEHAVIOR_FILE_SET",
                         f"unexpected {sorted(names - expected)}, "
                         f"missing {sorted(expected - names)}")
    if (directory / "SHA256SUMS").read_text("utf-8") != sums_text(directory):
        raise CheckError("PC88BEHAVIOR_HASH_MISMATCH", "SHA256SUMS")
    if sha256((directory / "SHA256SUMS").read_bytes()) != SUMS_SHA256:
        raise CheckError("PC88BEHAVIOR_NOT_PINNED", "SHA256SUMS")
    if PINNED_COMMIT not in (directory / "README.md").read_text("utf-8"):
        raise CheckError("PC88BEHAVIOR_COMMIT_MISMATCH", "README.md")


def compare(built, directory):
    for name in sorted(ROMS.values()):
        if (built / name).read_bytes() != (directory / name).read_bytes():
            raise CheckError("PC88BEHAVIOR_REBUILD_MISMATCH", name)


def fetch(work):
    source = work / "source"
    if not (source / ".git").is_dir():
        subprocess.run(["git", "init", "-q", str(source)], check=True)
    git = ["git", "-C", str(source)]
    head = subprocess.run(git + ["rev-parse", "-q", "--verify", "HEAD"],
                          capture_output=True, text=True).stdout.strip()
    if head != PINNED_COMMIT:
        subprocess.run(git + ["fetch", "-q", "--depth", "1", UPSTREAM,
                              PINNED_COMMIT], check=True)
        subprocess.run(git + ["checkout", "-q", "--detach", PINNED_COMMIT],
                       check=True)
    if subprocess.run(git + ["status", "--porcelain"], check=True,
                      capture_output=True, text=True).stdout:
        raise CheckError("PC88BEHAVIOR_SOURCE_MODIFIED", str(source))
    for name, (url, digest) in FONTS.items():
        path = work / "vendor" / name
        if not path.is_file():
            path.parent.mkdir(parents=True, exist_ok=True)
            with urllib.request.urlopen(url, timeout=60) as response:
                path.write_bytes(response.read())
        if sha256(path.read_bytes()) != digest:
            raise CheckError("PC88BEHAVIOR_FONT_HASH", name)
    archive = work / "vendor/misaki/misaki_bdf_2021-05-05.zip"
    with zipfile.ZipFile(io.BytesIO(archive.read_bytes())) as z:
        (archive.parent / "misaki_gothic.bdf").write_bytes(
            z.read("misaki_gothic.bdf"))
    return source


def build(work):
    work = work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    source = fetch(work)
    output = Path(tempfile.mkdtemp(prefix="build-", dir=work))
    upstream, rom = output / "upstream-out", output / "rom"
    upstream.mkdir()
    rom.mkdir()
    env = dict(os.environ, PC88_BUILD_DATE=BUILD_DATE,
               PC88_BUILD_REV=PINNED_COMMIT[:7], PYTHONDONTWRITEBYTECODE="1")
    for command in (["src/build_main_rom.py", str(upstream)],
                    ["tools/make_kanji_rom.py", "--output-dir", str(upstream)]):
        subprocess.run([sys.executable] + command, cwd=source, env=env,
                       check=True, stdout=subprocess.DEVNULL)
    for name, role in ROMS.items():
        shutil.copyfile(upstream / name, rom / role)
    return rom


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("action",
                        choices=("verify", "build", "check", "update"))
    parser.add_argument("--work-dir", type=Path)
    args = parser.parse_args()
    if args.action != "verify" and args.work_dir is None:
        parser.error("--work-dir is required")
    try:
        if args.action == "verify":
            verify(TRACKED)
        else:
            rom = build(args.work_dir)
            if args.action == "check":
                verify(TRACKED)
                compare(rom, TRACKED)
            elif args.action == "update":
                for name in ROMS.values():
                    shutil.copyfile(rom / name, TRACKED / name)
                (TRACKED / "SHA256SUMS").write_text(
                    sums_text(TRACKED), "utf-8", newline="\n")
                readme = TRACKED / "README.md"
                readme.write_text(
                    re.sub(r"(?m)^- Commit: [0-9a-f]{40}$",
                           f"- Commit: {PINNED_COMMIT}",
                           readme.read_text("utf-8")), "utf-8", newline="\n")
                print("SUMS_SHA256 =",
                      sha256((TRACKED / "SHA256SUMS").read_bytes()))
            else:
                print(rom)
    except CheckError as error:
        print(error, file=sys.stderr)
        return 1
    print(f"pc88behavior {args.action}: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
