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
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M191 integration QA: media/demo regression and presenter automation

## Identity and decision

The maintainer passed G191, requested both pre-merge campaigns and authorized
rerunning the blocked checks on 2026-12-06. Evaluated candidate:
[2dcfd8cb356ef0668129dbcea0a5cd9972be7e7a](https://github.com/nakatamaho/vaeg/commit/2dcfd8cb356ef0668129dbcea0a5cd9972be7e7a).
The rerun used the same detached clone and Linux worker as the
[initial attempt](https://github.com/nakatamaho/vaeg/commit/0354185b8a4146b26971e47b8ab6ce3f10d828be).
The clone was clean at the pinned SHA before the rerun, and the worker digest
and embedded identity matched. The build itself was not repeated. No earlier
campaign result was substituted: `demos/` and `tools/` differ from M157, even
though `external/` and `demos/disks/` are unchanged.

| Check | Result and boundary |
| --- | --- |
| Linux worker | **REUSED** from the first attempt for this same SHA, configuration and binary digest |
| Demo media closure | **PASS**: compressed round-trip 9/9; per-file payload equality 8/8 FAT images; whole raw-image equality for all-demos-msdos4 and self-booting SGP. The `.d88.xz` bytes match 2/9; archive equality is not the contract. |
| All-demos drawing | **34/34 PASS_DRAW_CONTRACT** (17 PC-Engine, 17 MS-DOS 4.0) |
| MANDEL.BAS from N88-BASIC | **PASS_PROGRESS_CONTRACT**, red-prefix rows 13 to 24 |
| Self-booting SGP | **PASS_BOOT_CONTRACT** after correcting the QA adapter outside Git: the empty input-script argument was rejected before guest execution (exit 1). Only this case was rerun; worker and validator both exited 0. |
| Utility FDD and two SASI images | Builds exit 0; four boot contracts **PASS** (FDD on VA and VA2, each SASI alone on its model) |
| Drawing, runtime-speed and layout validator selftests | **PASS**, all exit 0 |
| Virtual-X11 target setup | **PASS** for the device-access fixture, 1280×1024 at 96 dpi and active Openbox |
| Mapped runtime-speed capture | **10/10**, exit 0, `CAPTURED_UNREVIEWED` |
| Runtime-speed OCR/content | **NOT_RUN**: the documented Vision validator is macOS-only; deferred by the maintainer on 2026-12-06 |
| Mapped layout matrix | Two 32-case captures, both exit 0. The first produced a DRAFT reference set that matched the second **32/32**; comparator **APPROVAL_REQUIRED**, exit 2, `gate_pass=false`. Not a visual gate PASS; reference approval is the maintainer's decision. |
| Comparison against independently approved frozen references | **NOT_RUN**; deferred by the maintainer on 2026-12-06 |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

The maintainer approved publishing this wording and explicitly deferred the
two remaining presenter items on 2026-12-06, closing both campaigns for the
merge as in M158. The deferral is not a PASS.

## Worker and tools

| Worker or tool | Version and SHA-256 |
| --- | --- |
| Linux x86_64 worker | `linux-release`, recording OFF, local MP4 encoders OFF, `Rel.20261206 (m191, 2dcfd8cb)`; `1fa2b1692b82977585fe685524a3354df83ead49e3f5471ee6e048a46aea39b5` |
| Task-local NASM | 2.16.01, `a18b47d49c54346bd12363bc7087fe5d3f24405898b929dd5f5f5d5bf6c9aaa5`; built from the nasm.us release archive `nasm-2.16.01.tar.xz`, `c77745f4802375efeee2ec5c0ad6b7f037ea9c87c92b149a9637ff099f162558` |
| Open Watcom DOS-backend archive | 2026-08-01 release pinned by `tools/openwatcom/containerfile`; `e1bc4e88fa47191118f29e53731e7f4542803c7f4c503e15d72f1f571ac0832f` |
| Host DOSBox | 0.74-3, `/usr/bin/dosbox` |
| Isolated Python environment | psd-tools 1.26.0, Pillow 13.0.0, NumPy 2.5.4; ImageMagick absent from the child PATH |

The rerun selected the task-local NASM ahead of the host assembler. The DOS
backend checks its archive digest itself. Host `lhasa` was exposed as `lha`
through a task-local PATH entry. No Docker/Colima fallback was used.

## Generated distributable images

The six distribution entries, including the Zundamon wrapper, and the
aggregate and self-boot builders follow the commands documented in
[M143](m143_runtime_integration_qa.md#commands-and-exits). All nine builders
and the closure check exited 0. All nine fresh `.d88.xz` outputs decompress
exactly to their generated raw D88s. Recursive paths and per-file bytes match
the committed distributions on all eight FAT images. The self-booting SGP
image is compared whole, including boot code; it and all-demos-msdos4 match
as raw images. Only those two also match byte for byte as `.d88.xz` archives.
The seven other compressed archives differ along with their raw D88s;
compressed-container byte equality is not the contract. No committed disk changed.

| Output (raw D88) | SHA-256 |
| --- | --- |
| GLASS | `d90206bdae19e157144ea6823ea3f401cac548adc8192603fbb7cd15d924b1f8` |
| NEON3 | `40c1192ae897d7e364172eae3510541692e42a9d87ef586a501cbda53dc81fda` |
| NEON4 | `d8660610e7eb7aa3f954ddc3d432f8d644981442c2a15efe7c84710e9d0a7334` |
| SGP pseudo-sprite | `134e94d87b8c08c392fd712edfdfdea2daf90f91edac43d9937f56def9dcdfe5` |
| SGP wireframe | `f81febaa1bd1cfd1de444673f81ac7931bed753fae6615f3adbd3d7f12251e7a` |
| Zundamon | `d0c10c8cfa511ddebdcddf9234c2e8debd39ceb9b7730938254f4e2ac5ec1047` |
| All-demos distribution | `46d124102ac265294592d5e71d9ff05bee723efbf6b85424b7c00c4076c8fe0b` |
| All-demos MS-DOS 4.0 | `e88c0e0332094048bcf55b334cd0430fc1c77e158344b00e57946ad9bbc84a78` |
| Self-booting SGP | `67ead94dba0cee7aa9d9a0268cf1987bf3a2764fe1275e092b2e5ece06337154` |

## Live guest checks

The guest-side contracts are the 17 drawing cases per OS, MANDEL progress,
self-booting SGP menu, and four utility boot/content cases in
[M155](m155_integration_qa.md#live-guest-checks) and
[M142](m142_utility_media_regression.md#live-boot-and-rdbms-correction).
The content validator uses guest pixels or native TVRAM, not worker exit alone.
The synthetic drawing selftest passed six profiles and 25 single-mutation
negatives. The per-case guest and validator commands are in `guest/*/` in
local task scratch. `execution-summary.json` summarizes the contract outcomes,
and `logs/generated-images.sha256` lists the generated image digests. The
initial SGP attempt and the corrected no-input run are retained separately.

## Presenter automation

Target policy: Linux x86_64, Xvfb with Openbox at 1280×1024 and 96 dpi, SDL x11.
This is virtual-X11 software integration, not Cocoa, Windows, physical GPU
or true HiDPI. The initial wrapper's read-only root mapping made `/dev/null`
unusable. Adding `--dev /dev --proc /proc` to the task-local namespace
restored the no-guest `subprocess.DEVNULL` fixture (exit 0) while keeping the
Xvfb lock and socket in task scratch. No product code was changed.

The runtime-speed selftest passed 16 text/semantic and seven evidence
single-mutation negatives. The layout selftest passed case-set, geometry,
worker-binding and fail-closed reference-approval checks. As in M158,
`runtime_speed_qa.py capture` and `x11_matrix.py capture/prepare/compare`
separate capture and DRAFT repeatability from semantic/visual approval.
The DRAFT manifest SHA-256 is
`1f451e031ac7509f2d4bec86d3c5cea19962261654b60f21af9ffadda86b87ca`.
No approval is inferred from capture or from a comparison against a DRAFT.

## Retention

The original failures and the rerun are preserved separately outside Git.
No raw evidence or private input identity is tracked. This report does not
authorize a merge or release.
