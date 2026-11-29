<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M174 integration QA: media/demo regression and presenter automation

## Identity and decision

The maintainer passed G174 on 2026-11-29 and then requested both pre-merge
campaigns. Evaluated candidate: the merge of `milestone/m174-2td` into main,
`bcc30b2c62dff06e59919634fbbe3593cd791ed6` (main with M171, plus the G174 gate
build `85635df1`). Every check ran from a fresh detached clone, with inputs,
outputs and logs outside Git, using the same commands, runners and contracts
as [M155](m155_integration_qa.md), [M157](m157_integration_qa.md) and
[M158](m158_integration_qa.md).

| Check | Result and boundary |
| --- | --- |
| Demo media closure | **PASS 9/9**: fresh `.d88.xz` round-trip to the raw D88 and payload maps equal the committed disks; `all-demos-msdos4` and `sgp-boot` whole-image identical (same SHA-256 as M157); `demos/vab` reproduced by `build-d88.py --check` |
| All-demos drawing | **34/34 PASS_DRAW_CONTRACT** (17 PC-Engine, 17 MS-DOS 4.0), first pass |
| MANDEL.BAS from N88-BASIC | **PASS_PROGRESS_CONTRACT**, red-prefix rows 15 to 26 |
| Self-booting SGP | **PASS_BOOT_CONTRACT** |
| Utility FDD and two SASI images | Build exit 0; four boot contracts **PASS** (FDD on VA and VA2, each SASI alone on its model) |
| Mapped runtime-speed capture | Capture exit 0, `CAPTURED_UNREVIEWED`; OCR/content validation **NOT_RUN** (macOS-only helper) |
| Mapped layout matrix | Two independent 32-case captures: **32/32 matched; APPROVAL_REQUIRED** (exit 2), DRAFT references, not a visual gate PASS |
| CTest, `linux-ci-gcc` | **163/163 PASS** |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

## Workers and tools

| Worker or tool | SHA-256 |
| --- | --- |
| Linux x86_64 worker from the clean clone, `linux-release`, recording OFF, local MP4 encoders OFF, `Rel.20261129 (main, bcc30b2c)` | `47d28ca98fac12b508259f7c2f329c070b48f35bd1bcf4cfc89ba32e1f39f61c` |
| VA2 backup seed, freshly initialized by the worker | `8574dfc311e4bc14082bc2fac62c4bcce05c7f050e6aa5d8503220d1c304b059` |
| Task-local NASM 2.16.01 (as in M157) | `b2a8b5251fa7b16ae2a0f20156d63b9378761bce68c90d4e460cba341d28e3e3` |

The Open Watcom archive matched the pinned SHA-256
`e1bc4e88fa47191118f29e53731e7f4542803c7f4c503e15d72f1f571ac0832f` (DOSBox
backend). The PSD pipeline used the isolated virtual environment of M157
(psd-tools 1.26.0, Pillow 13.0.0, NumPy 2.5.4) with ImageMagick hidden from
the child PATH; `lha` was lhasa through a task-local PATH entry.

## Generated images

| Generated image | SHA-256 |
| --- | --- |
| GLASS | `9225372bda4e7361dea6ec58631cfe77129b01b1f996b04cf68959a39d08326f` |
| NEON3 | `a780ca1f9619dc06e15613da92c46ff8d50eb0096ecd0a04c91a402746d89ed9` |
| NEON4 | `f1a4e6175cf53467084dae7ff2d8cd4e10efa3a990f65e552e326ab36528d559` |
| SGP pseudo-sprite | `65a25e0c632ca385591fa740a9567e80d43dabe15e5c792f16271c03c4eeae4e` |
| SGP wireframe | `d991b18aef6f63c888fa9ca6e84d56dae209adb1cc65a1c47de56aa12fcc7058` |
| Zundamon | `6ad1d549f271d7c7593aa257f0d699f03e1aa1e14f3a6833253293ac891da88b` |
| All-demos distribution | `4047b73785bfad1c8394408d3ea0a7ddf1e9e0952fa1ba433c37e5e5d946de50` |
| All-demos MS-DOS 4.0 | `e88c0e0332094048bcf55b334cd0430fc1c77e158344b00e57946ad9bbc84a78` |
| Self-booting SGP | `67ead94dba0cee7aa9d9a0268cf1987bf3a2764fe1275e092b2e5ece06337154` |
| Utility FDD | `8297caee44905b999247fe18cd7a50790bd90fe32cab5cb7d0b8c810e23b22d1` |
| Utility SASI VA | `85f19e3e95d54a406aeb4b65c9200d64ed66e1cf09ecc9d113f32957a40da6aa` |
| Utility SASI VA2 | `877e098580ea80df3d627d43fb7264bfe2a7bb48deae9926d7d6b78c1beeec98` |

The other raw images differ in directory timestamps only. No committed disk
needs updating. The utility FDD installs 125 files; DIET processes 50
executables and saves 407,478 bytes, as in M157.

Retained runner failures, none an emulator defect:

1. The first media pass left the committed `demos/disks/*.d88.xz` in the
   clone, so the demo builders refused to overwrite them, the aggregate
   disks then missed their inputs, the VAB check lacked `--output-dir`, and
   the utility builder, without an explicit `VAEG_CACHE_DIR`, tried to
   download and got HTTP 403. The second pass moved the committed disks
   aside, set the shared cache and passed every step.
2. The first CTest run failed `vaeg_all_demos_msdos4_disk` only because the
   clone's `demos/disks/` was still emptied by step 1. After restoring it
   from Git the rerun passed 163/163.

## Live guest checks and presenter automation

The guest cases, contracts and presenter commands are those of M158
(Linux x86_64, SDL dummy guest frames for the guest cases; Xvfb 1280x1024 at
96 dpi with Openbox, SDL x11, a virtual-X11 software-integration target for
the presenter cases). The DRAFT reference set prepared from the first layout
capture (manifest SHA-256
`2d1a8e489a28fe813068c52e4875028261dd94a643ba20addafa2938f28cd663`) matches
the second **32/32**; the fail-closed approval rule returns
**APPROVAL_REQUIRED**, and approving references remains the maintainer's
decision.

## Retention

Inputs, generated images, captures, logs, failed attempts and runner scripts
stayed under the milestone's task scratch and were never staged; the
maintainer had them removed with the milestone's cleanup after this report.
The hashes above are the remaining record. Private input identities are not
recorded here.
