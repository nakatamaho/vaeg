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

"""Audit source and runtime archives for forbidden migration artifacts."""

import argparse
import hashlib
from pathlib import Path, PurePosixPath
import tarfile
from typing import List, Tuple
import zipfile


PROHIBITED_NAMES = {
    "zexdoc.cim",
    "zexall.cim",
    "zexdoc.src",
    "zexall.src",
    "zex-license.txt",
}
PROHIBITED_HASHES = {
    "b3015112a99bb72273e0cacde7c7549eb9840ba996af76f7bf7992ef7d6e2f90",
    "fbb1bb5d46f61c33ea6841a71f2b23c49b9b62410ce6ed4e57b7d9b2e7b437e0",
    "0e2e7d05e5dd27c932de64d4c3711351f53388ed02d2e99e2e706ef6216ca9b3",
    "a263efc67ed6f890268c6f9e00f7911d9376a6bc6ddaec5ce04e33a5f483733c",
    "e57f1c320b8cf8798a7d2ff83a6f9e06a33a03585f6e065fea97f1d86db84052",
}
DELETED_LEGACY_PATHS = {
    "cpucva/types.h",
    "cpucva/z80.h",
    "cpucva/z80if.h",
    "cpucva/z80c.h",
    "cpucva/z80c.cpp",
    "cpucva/z80diag.h",
    "cpucva/z80diag.cpp",
}
DELETED_LEGACY_HASHES = {
    "aff5219486b4264bf9e75c8994a1e6714cb3a93f59136f8e8cf19bd2557973e7",
    "eb8e12d76dc824ea993eab7a238aae5cc1ce9b2d7458188a033db93037e1a073",
    "28e187571b5da870c91ee8511b2f2c4de624c42cbe087ab617bb084b368b747d",
    "4e84d24bb22f41de50c73815547e6bdca245d6c51cbbe0eee32f7d76fdaaec5d",
    "34eb3b6accb856efee356b3cc6ac61fb24847874df4f31475db511ae638b30d8",
    "f6711f349f5c5febe05d23c47ee38c6314c46ba4b2d42894493f5d77a53298b1",
    "b4db3d4c5e4466fce62326c445b0ea86955335945e1e406afb09960cd75385ef",
}
PRIVATE_ASSET_SUFFIXES = {
    ".d88", ".d77", ".fdi", ".xdf", ".hdm", ".hdi", ".thd",
    ".nhd", ".rom", ".sav",
}
# M216: the free PC88Behavior ROM set (MIT) in source and release archives.
# Exactly these files at these paths; any other ROM stays private media.
FREE_ROMS = {
    "extra/88Behavior/disk.rom":
        "2ca102ca53c94c6d68cc1d4ee636f5dafb6a406ebda0e96329c0a8319d14828f",
    "extra/88Behavior/font.rom":
        "53d8cc9418149528c43174b309f34ec08138bdf45c54947cd8159956af3f2b97",
    "extra/88Behavior/kanji1.rom":
        "34762d3312b84c6e6ab8c08aeedba1c18c60da55281827013c5121043ae36313",
    "extra/88Behavior/kanji2.rom":
        "1d338710a95e9a54442c499ed038efe8e698404bccca7adbf079ce6d57a5881e",
    "extra/88Behavior/n80.rom":
        "a55a601e1e4d2d9ac2993bc04952b3d68725599d9bd17dd122322015b2e4e460",
    "extra/88Behavior/n88.rom":
        "287d854ed2b6791fe488b1d3fe8a5d1d7e585bc430afa1eac940eb51bef25694",
    "extra/88Behavior/n88_0.rom":
        "309c8352574f030d0dd2d4f5d4185ec08be87b60a4db78d9b98ed333ae1cf33d",
    "extra/88Behavior/n88_1.rom":
        "3dac53f54af0b31921753c49dce312da6d81bfc04f90223295a66e6385852215",
    "extra/88Behavior/n88_2.rom":
        "7d011c5ab01062b8df256b5e8af388f103d48d50c75e1e96a6975dce7b2f3074",
    "extra/88Behavior/n88_3.rom":
        "b7cf87c5c59631d241b7d85bca0d7e69490ca75836119b6f662352b64456b1c8",
}
# neon3-1.5: NEON RELAY 3 ver1.5 sources of the NEON3 demo port (ADR-0017).
APPROVED_EXTERNAL_ROOTS = {
    "imgui", "librashader", "neon3-1.5", "softfloat", "suzukiplan-z80", "ymfm",
    "zex"
}
# ADR-0015: the source archive may carry exactly these upstream ZEX files at
# exactly these paths. Release archives never may.
SOURCE_ARCHIVE_ZEX_FILES = {
    "external/zex/zexdoc.src":
        "0e2e7d05e5dd27c932de64d4c3711351f53388ed02d2e99e2e706ef6216ca9b3",
    "external/zex/zexall.src":
        "a263efc67ed6f890268c6f9e00f7911d9376a6bc6ddaec5ce04e33a5f483733c",
    "external/zex/LICENSE.txt":
        "e57f1c320b8cf8798a7d2ff83a6f9e06a33a03585f6e065fea97f1d86db84052",
}
# Existing public instruction-fetch fix, recorded with this digest in
# external/suzukiplan-z80/provenance.txt (e0c47ca4). Source archives only;
# neither a directory-wide patch exception nor a runtime-package permission.
SOURCE_ARCHIVE_PATCHES = {
    "docs/agents/reports/m140_upstream_upd780c1_profile.patch":
        "8143c2c3d59e8d8328a64aef923f905c5d57254314cb180abeccae2a808b6496",
    "external/zex/patches/m140-fdc-neg-smoke.patch":
        "dc1f2f61865b3045f21b8f95ea310c27a6df484aebe0d97862c6839f1ca68272",
    "external/zex/patches/m140-fdc-zexall.patch":
        "95cd9170f4f7e3f31eb72fc6c15a2c80f44a03aa6f427f35253975e23aa37378",
    "docs/agents/reports/upd9002_instruction_fetch_flag.patch":
        "424541f9d1136f7c0984363c549806ad41f4d17ca430294748c1778d6751125d",
    "docs/agents/reports/m208_upd780c_upd70008_scf_ccf.patch":
        "4e76530e1614ed0c60522ad89124bb45ffd149ff188800ab5112b7b490779adb",
}
DIAG_DIR = "z80-measurement/images/"
# Pin the published images and manifests independently of the archive.
DIAG_IMAGES = {
    "z80diag-lsx.d88": "1d2fe5b2c90b6c6939ea6805e4fe915372006fa1359d8053cf7b16aa76991b83",
    "z80diag-msdos4.d88": "9ddb25b25acf8a472e8719fefcf407682f91192ca121bc40e412b27d3a2a229d",
    "waitprb-lsx.d88": "d94dcd8d4058ee5f69502a0f66186dca164d6e7387eef5349f9d2e2cd2126c55",
}
DIAG_MANIFESTS = {
    "ALLOWED": "321380d2bcc946781c391d33e0f47957dfbf9650ae997d2039679990b32a457d",
    "SHA256SUMS": "a11a33b555fb00770cdc2396e2e708ab3094620fad0779f5743efba9ab5ed47f",
    "LISTING.md": "8620c330cc47db3d5022c9aa2c1284006bd180da0880f9b0f40bafc873f651f5",
}
DIAG_MANIFEST_CODES = {
    "ALLOWED": "DIAG_ALLOWLIST",
    "SHA256SUMS": "DIAG_SUMS",
    "LISTING.md": "DIAG_LISTING",
}
MODE_RELEASE = "release"
MODE_SOURCE = "source"
APPROVED_PATCHES = {
    "docs/agents/reports/m35_suzukiplan_irq_extension.patch",
    "docs/agents/reports/m101_suzukiplan_adc_sbc_carry.patch",
    "docs/agents/reports/m101_suzukiplan_adc_sbc_test.patch",
    "docs/agents/reports/m101_suzukiplan_flag_profile.patch",
    "docs/agents/reports/m101_suzukiplan_daa_cpl_scf_ccf.patch",
    "docs/agents/reports/m102_suzukiplan_undefined_opcodes.patch",
    "docs/agents/reports/m102_suzukiplan_ddcb_register_forms.patch",
    "docs/agents/reports/m102_upstream_upd9002_daa_cpl_scf_ccf.patch",
    "docs/agents/reports/m102_upstream_upd9002_ddcb_register_forms.patch",
    "docs/agents/reports/m102_upstream_undefined_opcodes.patch",
    "docs/agents/reports/m102_m35_irq_extension_on_1_11.patch",
    "docs/agents/reports/m102_upd9002_undefined_ed_semantics.patch",
    "tools/cpmva/patches/cpm22-64k.patch",
    "tools/cpmva/zex/zexall-fileout.patch",
    "tools/cpmva/zex/zex13s.patch",
    "tools/cpmva/zex/zexed.patch",
    "tools/cpmva/zex/zexiy.patch",
    "tools/cpmva/zex/zexund.patch",
    "tools/cpmva/zex/zexdoc-fileout.patch",
}


def is_recorded_source_zex(normalized: str, digest: str) -> bool:
    for recorded_path, recorded_digest in SOURCE_ARCHIVE_ZEX_FILES.items():
        if normalized == recorded_path or normalized.endswith("/" + recorded_path):
            return digest == recorded_digest
    return False


def free_rom_digest(normalized: str):
    for recorded_path, recorded_digest in FREE_ROMS.items():
        if normalized == recorded_path or normalized.endswith("/" + recorded_path):
            return recorded_digest
    return None


def inspect_member(
    name: str, data: bytes, violations: List[str], mode: str = MODE_RELEASE,
    *, diagnostic_media: bool = False,
) -> None:
    normalized = name.replace("\\", "/").lstrip("./")
    path = PurePosixPath(normalized)
    basename = path.name.lower()
    digest = hashlib.sha256(data).hexdigest()
    recorded_zex = mode == MODE_SOURCE and is_recorded_source_zex(normalized, digest)
    if basename in PROHIBITED_NAMES and not recorded_zex:
        violations.append(f"ZEX_NAME prohibited ZEX artifact name: {name}")
    if digest in PROHIBITED_HASHES and not recorded_zex:
        violations.append(f"ZEX_CONTENT prohibited ZEX artifact content: {name} ({digest})")
    for legacy_path in DELETED_LEGACY_PATHS:
        if normalized == legacy_path or normalized.endswith("/" + legacy_path):
            violations.append(f"LEGACY_PATH deleted legacy Z80 path: {name}")
    if digest in DELETED_LEGACY_HASHES:
        violations.append(f"LEGACY_CONTENT copied legacy Z80 content: {name} ({digest})")
    if digest in DIAG_IMAGES.values():
        if mode == MODE_RELEASE:
            violations.append(f'DIAG_RELEASE diagnostic image in release archive: {name}')
        elif not diagnostic_media:
            violations.append(f'DIAG_PATH diagnostic image at another path: {name}')
    elif free_rom_digest(normalized) is not None:
        if digest != free_rom_digest(normalized):
            violations.append(f"FREE_ROM_HASH changed bundled free ROM: {name}")
    elif not diagnostic_media and path.suffix.lower() in PRIVATE_ASSET_SUFFIXES:
        violations.append(f"PRIVATE_MEDIA private-media filename class: {name}")
    parts = path.parts
    if "external" in parts:
        index = parts.index("external")
        if index + 1 >= len(parts) or parts[index + 1] not in APPROVED_EXTERNAL_ROOTS:
            violations.append(f"EXTERNAL_ROOT unrecorded external source root: {name}")
    if basename.endswith((".orig", ".rej")):
        violations.append(f"PATCH_WORK patch-work artifact: {name}")
    if basename.endswith(".patch") and not any(
        normalized == approved_patch
        or normalized.endswith("/" + approved_patch)
        for approved_patch in APPROVED_PATCHES
    ):
        recorded_digest = next((
            recorded_digest for recorded_path, recorded_digest in SOURCE_ARCHIVE_PATCHES.items()
            if normalized == recorded_path or normalized.endswith("/" + recorded_path)
        ), None)
        if mode == MODE_SOURCE and recorded_digest is not None:
            if digest != recorded_digest:
                violations.append(f"PATCH_CONTENT modified recorded patch artifact: {name}")
        else:
            violations.append(f"PATCH_UNAPPROVED unapproved patch artifact: {name}")


def inspect_members(names, read, mode):
    """Validate archive content; permit one common top-level wrapper in source mode."""
    names = list(names)
    first = names[0][1].partition('/')[0] if names else ''
    prefix = (first + '/' if first not in ('', '.', '..', DIAG_DIR.split('/')[0])
              and all(name.startswith(first + '/') for _, name in names) else '')
    directory = prefix + DIAG_DIR
    violations = []
    seen = set()
    manifests = {}
    for member, name in names:
        data = read(member)
        diagnostic = False
        if mode == MODE_SOURCE:
            basename = name[len(directory):] if name.startswith(directory) else None
            if basename in DIAG_IMAGES:
                diagnostic = True
                if basename in seen:
                    violations.append(f'DIAG_DUPLICATE duplicate image: {name}')
                seen.add(basename)
                if hashlib.sha256(data).hexdigest() != DIAG_IMAGES[basename]:
                    violations.append(f'DIAG_HASH changed diagnostic image: {name}')
            elif name.startswith(directory) and name.lower().endswith('.d88'):
                diagnostic = True
                violations.append(f'DIAG_UNLISTED unlisted diagnostic image: {name}')
            if basename in DIAG_MANIFESTS:
                if basename in manifests:
                    violations.append(f'DIAG_DUPLICATE duplicate manifest: {name}')
                else:
                    manifests[basename] = hashlib.sha256(data).hexdigest()
        inspect_member(name, data, violations, mode, diagnostic_media=diagnostic)
    if mode == MODE_SOURCE:
        for basename in DIAG_IMAGES.keys() - seen:
            violations.append(f'DIAG_MISSING missing diagnostic image: {directory}{basename}')
        for basename, digest in DIAG_MANIFESTS.items():
            if manifests.get(basename) != digest:
                code = DIAG_MANIFEST_CODES[basename]
                violations.append(f'{code} missing or changed manifest: {directory}{basename}')
    return len(names), violations


def inspect_tar(path: Path, mode: str = MODE_RELEASE) -> Tuple[int, List[str]]:
    with tarfile.open(path, "r:*") as archive:
        def read(member):
            with archive.extractfile(member) as stream:
                return stream.read()

        return inspect_members(((member, member.name) for member in archive if member.isfile()),
                               read, mode)


def inspect_zip(path: Path, mode: str = MODE_RELEASE) -> Tuple[int, List[str]]:
    with zipfile.ZipFile(path) as archive:
        return inspect_members(((member, member.filename) for member in archive.infolist()
                                if not member.is_dir()), archive.read, mode)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Reject deleted legacy, fetched ZEX, and private artifacts"
    )
    parser.add_argument(
        "--mode",
        choices=(MODE_RELEASE, MODE_SOURCE),
        default=MODE_RELEASE,
        help="release (default) rejects all ZEX material; source accepts only "
        "the ADR-0015 recorded external/zex files and diagnostic images",
    )
    parser.add_argument("archives", type=Path, nargs="+")
    args = parser.parse_args()

    failed = False
    for path in args.archives:
        try:
            if zipfile.is_zipfile(path):
                count, violations = inspect_zip(path, args.mode)
            elif tarfile.is_tarfile(path):
                count, violations = inspect_tar(path, args.mode)
            else:
                raise ValueError("not a supported tar or zip archive")
        except (OSError, ValueError, tarfile.TarError, zipfile.BadZipFile) as error:
            print(f"FAIL {path}: {error}")
            failed = True
            continue
        if violations:
            print(f"FAIL {path}:")
            for violation in violations:
                print(f"  {violation}")
            failed = True
        else:
            print(f"PASS {path} ({args.mode}): checked {count} files; no forbidden artifacts")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
