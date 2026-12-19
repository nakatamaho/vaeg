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

# M203 integration QA: media/demo regression and presenter automation

## Identity and decision

The maintainer explicitly requested both pre-merge campaigns on 2026-12-15;
they first ran on
[129c7001](https://github.com/nakatamaho/vaeg/commit/129c7001cacd444cc9b924250a53276e566cb5a8).
After the text-attribute and port changes the maintainer asked on
2026-12-19 for both to be run again on the final head. Evaluated candidate:
[0c26dcd6296ebded2e5a3bdadecd0b497a8ee493](https://github.com/nakatamaho/vaeg/commit/0c26dcd6296ebded2e5a3bdadecd0b497a8ee493).
Every check ran from a fresh detached clone of that SHA in task scratch,
clean before the media builds, with inputs, outputs and logs outside Git.
No result of the 129c7001 run was reused; only its scratch adapters and the
task-local tool environment were reused.

M203 changes the FDC: after a read sector's last data byte it now waits two
byte times (the data CRC) before searching for the next sector, so a late TC
ends the command normally. This affects every disk access, so the disk-boot
and disk-loaded program contracts below are the main signal for this
milestone. Since 129c7001, M203 also:

- decodes VA V1/V2 text attributes as the machines do while port 30h
  bit 1 (monochrome) is set, on the TSP text path;
- decodes PC-8801 monochrome attributes on the independent uPD3301 path,
  shows that text in white, and carries the attribute across frames;
- matches PC-8801-family port reads to the machines, separates the FH
  clock switch from V1H/V1S, and lets a headless script hold the PC key;
- extends the Z80DIAG LSX result lines.

`demos/`, `tools/` and `external/` are unchanged since 129c7001. The VA2 and
VA cases below run N88-BASIC or the native OSes; no case runs a
PC-8801-family model.

The host was loaded by unrelated jobs throughout (load average about 9 to
15 on 6 CPUs), less than in the 129c7001 run. The emulator ran at about
real time in the mapped X11 cases (the status tooltip showed 96% at nominal
speed).

| Check | Result and boundary |
| --- | --- |
| Linux worker | Built from the clean clone, exit 0 |
| Demo media closure | **PASS**: compressed round-trip 9/9; per-file payload equality 8/8 FAT images; whole raw-image equality for all-demos-msdos4 and self-booting SGP. The `.d88.xz` bytes match 2/9; archive equality is not the contract. |
| Z80DIAG carriers (LSX-Dodgers V1 patch with ZEXALL/ZEXDOC; MS-DOS 4.0) | **PASS**: `build.py --check` exit 0, both images and manifests match a fresh build; `--carrier all build` exit 0, `z80diag-lsx.d88` `a4a6a4b1e6ec259afcc3affd65d8695c0e264b71f40ad49b5e27cbf3cc44290f`, `z80diag-msdos4.d88` `9ddb25b25acf8a472e8719fefcf407682f91192ca121bc40e412b27d3a2a229d` (z80asm 1.8, NASM 3.01), both equal to the committed images. |
| All-demos drawing | **34/34 PASS_DRAW_CONTRACT** (17 PC-Engine, 17 MS-DOS 4.0), first pass |
| MANDEL.BAS from N88-BASIC | **PASS_PROGRESS_CONTRACT**, red-prefix rows 15 to 26 |
| Self-booting SGP | **PASS_BOOT_CONTRACT** |
| Utility FDD and two SASI images | Builds exit 0; four boot contracts **PASS** (FDD on VA and VA2, each SASI alone on its model), first pass |
| Drawing, runtime-speed and layout validator selftests | **PASS**, all exit 0 |
| Virtual-X11 target setup | **PASS** for the device-access fixture, 1280×1024 at 96 dpi and active Openbox |
| Mapped runtime-speed capture | **10/10**, exit 0, `CAPTURED_UNREVIEWED` |
| Runtime-speed OCR/content | **NOT_RUN**: the documented Vision validator is macOS-only. |
| Mapped layout matrix | Two complete 32-case captures, both exit 0 on the first pass; the DRAFT set from the first matches the second **32/32**; comparator **APPROVAL_REQUIRED**, exit 2, `gate_pass=false`. Not a visual gate PASS; reference approval is the maintainer's decision. |
| Comparison against independently approved frozen references | **NOT_RUN**: no approved reference set exists |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

On 2026-12-15 the maintainer deferred the runtime-speed OCR/content check
and the comparison against approved frozen references, closing both
campaigns for the merge as in M191. The deferral is not a PASS, and it is
recorded here unchanged for the rerun.

No guest, boot or drawing contract failed, so no case pointed at the FDC
or attribute changes and no control build was needed.

## Worker and tools

| Worker or tool | Version and SHA-256 |
| --- | --- |
| Linux x86_64 worker | `linux-release`, `VAEG_BUILD_TRACK=m203`, recording OFF, local MP4 encoders OFF, librashader ON (preset default), `Rel.20261220 (m203, 0c26dcd6)`; `afc2ca383c95f8b41e87910fabb5d6a8953681f8d02ca80b39ed1a60dd5ca505` |
| Task-local NASM | 2.16.01, `a18b47d49c54346bd12363bc7087fe5d3f24405898b929dd5f5f5d5bf6c9aaa5` (the binary built for M191 from `nasm-2.16.01.tar.xz`, `c77745f4802375efeee2ec5c0ad6b7f037ea9c87c92b149a9637ff099f162558`) |
| Open Watcom DOS-backend archive | 2026-08-01 release pinned by `tools/openwatcom/containerfile`; `e1bc4e88fa47191118f29e53731e7f4542803c7f4c503e15d72f1f571ac0832f` |
| Host DOSBox | 0.74-3, `/usr/bin/dosbox` |
| Isolated Python environment | Python 3.14.4, psd-tools 1.26.0, Pillow 13.0.0, NumPy 2.5.4; ImageMagick absent from the child PATH |

All builders ran with a task-local PATH directory that links the host
commands except ImageMagick, the host NASM 3.01 and jLHA. It selects the
task-local NASM and exposes host `lhasa` as `lha`. No Docker/Colima fallback
was used.

## Generated distributable images

The six distribution entries, including the Zundamon wrapper, and the
aggregate and self-boot builders follow the commands documented in
[M143](m143_runtime_integration_qa.md#commands-and-exits). All nine builders,
the PC-Engine all-demos builder and the closure check exited 0. All nine
fresh `.d88.xz` outputs decompress exactly to their generated raw D88s.
Recursive paths and per-file bytes match the committed distributions on all
eight FAT images. The self-booting SGP image is compared whole, including
boot code; it and all-demos-msdos4 match as raw images and as `.d88.xz`
archives, with the same SHA-256 as in the 129c7001 run. The seven other raw
D88s and their archives differ; compressed-container byte equality is not
the contract. No committed disk changed.

| Output (raw D88) | SHA-256 |
| --- | --- |
| GLASS | `7ad0019da9ad2d3377b78a27ecabf243511909f4a3ab96b0be109ca019295938` |
| NEON3 | `488bd4a1083d302266b46d66bde93f1ab32050a2d23ca40de622ef0846b7ecb0` |
| NEON4 | `7bdc8e749cfe109b4ad4c6f93c9fba04d78596a18d690452dcb2a9376f10497d` |
| SGP pseudo-sprite | `11c804f911de91979f149fa86674babc86ce25ccffbca2ed9694d4abb2f4b0a9` |
| SGP wireframe | `550e1e0fb58d5e913c800bf3489b57f7a66e10e3b9ef09b9939f03daeea25d76` |
| Zundamon | `639419ca5f800228b751ad7fee34c62b3a2734da80dc43b6208fd5dc4a7f6b24` |
| All-demos distribution | `3d4e90103f3ed2021f1d8386f2cdd6b78a99157f8feedca9015adff681d38525` |
| All-demos MS-DOS 4.0 | `e88c0e0332094048bcf55b334cd0430fc1c77e158344b00e57946ad9bbc84a78` |
| Self-booting SGP | `67ead94dba0cee7aa9d9a0268cf1987bf3a2764fe1275e092b2e5ece06337154` |

The CP/M prerequisite disks were built by `tools/cpmva/install_cpmva.py`
with the four documented `--accept-*-license` flags (exit 0). The utility
FDD installs 125 files; DIET processes 50 executables and saves 407,478
bytes, as in M142. Both SASI builders exit 0.

## Live guest checks

The guest-side contracts are the 17 drawing cases per OS, MANDEL progress,
self-booting SGP menu, and four utility boot/content cases in
[M155](m155_integration_qa.md#live-guest-checks) and
[M142](m142_utility_media_regression.md#live-boot-and-rdbms-correction).
Target: Linux x86_64, SDL dummy guest frames, VA2 (VA for the VA utility
cases), default H/8 MHz, isolated per-case disk copies, INI, HOME and fresh
backup file, four cases at a time. The content validator uses guest pixels
or native TVRAM, not worker exit alone. Directories are entered with one
`CD` per level (`CD SPRITE`, then `CD 16`), so no backslash is typed.

All 40 cases passed on the first run: 34 drawing cases, MANDEL (first-row
escape iterations 1/3/2; red-prefix rows 15 then 26 at frames 12000/18000),
the SGP menu at frame 900, and the four utility boots, judged by
`classify_boot` after a typed `DIR` at frame 3000 and a TVRAM dump at frame
4800. MANDEL's row counts depend on how far the guest got by each frame
(17 then 27 in the 129c7001 run); the contract checks progress, not a row
number. The utility INI is M142's (`Boot_FixedDisk=true` for SASI,
`Main_RAM_Auto=true`, `clk_mult=2`, `CPU_Speed=100`, 24 kHz, BMS absent).
The synthetic drawing selftest passed six profiles and 25 single-mutation
negatives. `execution-summary.json` summarizes
the contract outcomes, and `logs/generated-images.sha256` lists the
generated image digests.

## Presenter automation

Target policy: Linux x86_64, Xvfb with Openbox at 1280×1024 and 96 dpi, SDL x11.
This is virtual-X11 software integration, not Cocoa, Windows, physical GPU
or true HiDPI. As in M191, the task-local namespace maps the root read-only
with `--dev /dev --proc /proc`, keeping the Xvfb lock and socket in task
scratch; the `subprocess.DEVNULL` fixture exits 0. The VA2 backup seed was
freshly initialized by the worker, twice, with identical bytes
(`8574dfc311e4bc14082bc2fac62c4bcce05c7f050e6aa5d8503220d1c304b059`, the
same as in the 129c7001 run). No product code was changed.

The runtime-speed selftest passed 16 text/semantic and seven evidence
single-mutation negatives. The layout selftest passed case-set, geometry,
worker-binding and fail-closed reference-approval checks.

Runtime speed: the capture exits 0 (`CAPTURED_UNREVIEWED`, ten cases
including quick-save/load and reset). Without the OCR helper the text
contract is **NOT_RUN**. An unvalidated look shows the configured CPU
7.9872 MHz unchanged, 0.96x (about 7.64 MHz) at nominal speed and 4.01x
(about 32.04 MHz) with F11 held.

Layout: two complete 32-case captures ran with no other campaign job
running. Both exited 0 on the first pass, with no failed case. The DRAFT set
prepared from the first (manifest SHA-256
`f96c3d39e2c2f9db808b49f742285f6686a69e6e799da09ad8a7e080851f03c2`) matches
the second **32/32**. The fail-closed approval rule returns
**APPROVAL_REQUIRED** (exit 2); approving references remains the
maintainer's decision. No approval is inferred from capture or from a
comparison against a DRAFT.

## Retention

The first seed command combined `--screenshot` with `--smoke`, which the
worker rejects before running (exit 1, no file written); the seed was then
made without `--smoke`. All attempts are preserved separately in task
scratch. No raw evidence or private input
identity is tracked. This report does not authorize a merge or release.
