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

The maintainer explicitly requested both pre-merge campaigns on 2026-12-15.
Evaluated candidate:
[129c7001cacd444cc9b924250a53276e566cb5a8](https://github.com/nakatamaho/vaeg/commit/129c7001cacd444cc9b924250a53276e566cb5a8).
Every check ran from a fresh detached clone of that SHA in task scratch,
clean before the media builds, with inputs, outputs and logs outside Git.
No earlier campaign result was reused: the M191 evidence no longer exists,
and `demos/`, `tools/` and `external/` differ from M191's candidate.

M203 changes the FDC: after a read sector's last data byte it now waits two
byte times (the data CRC) before searching for the next sector, so a late TC
ends the command normally. This affects every disk access, so the disk-boot
and disk-loaded program contracts below are the main signal for this
milestone. M203 also makes IN 31h bit 6 read 0 at S on PC-8801-family models;
no case below runs a PC-8801-family model.

The host was heavily loaded by unrelated jobs throughout (load average
about 8 to 52 on 6 CPUs). The emulator ran well below real time in the
mapped X11 cases (the status tooltip showed 15% at nominal speed).

| Check | Result and boundary |
| --- | --- |
| Linux worker | Built from the clean clone, exit 0 |
| Demo media closure | **PASS**: compressed round-trip 9/9; per-file payload equality 8/8 FAT images; whole raw-image equality for all-demos-msdos4 and self-booting SGP. The `.d88.xz` bytes match 2/9; archive equality is not the contract. |
| Z80DIAG carriers (LSX-Dodgers V1 patch with ZEXALL/ZEXDOC; MS-DOS 4.0) | **PASS**: `build.py --check` exit 0, both images and manifests match a fresh build; `--carrier all build` exit 0, `z80diag-lsx.d88` `1ded893b4debb64add41bcf91a37e37dfbb2e10a5731c23e6357e6addd76e869`, `z80diag-msdos4.d88` `99745bc61e975afc39324260654cb56a8fc7f3b29ec72c353baa75557d715c9b` (z80asm 1.8, NASM 3.01). Added at the maintainer's request after the campaign, on the same clone and SHA. |
| All-demos drawing | **34/34 PASS_DRAW_CONTRACT** (17 PC-Engine, 17 MS-DOS 4.0), first pass |
| MANDEL.BAS from N88-BASIC | **PASS_PROGRESS_CONTRACT**, red-prefix rows 17 to 27 |
| Self-booting SGP | **PASS_BOOT_CONTRACT** |
| Utility FDD and two SASI images | Builds exit 0; four boot contracts **PASS** (FDD on VA and VA2, each SASI alone on its model), first pass |
| Drawing, runtime-speed and layout validator selftests | **PASS**, all exit 0 |
| Virtual-X11 target setup | **PASS** for the device-access fixture, 1280×1024 at 96 dpi and active Openbox |
| Mapped runtime-speed capture | **10/10**, exit 0, `CAPTURED_UNREVIEWED`, twice (second run with no other campaign job running) |
| Runtime-speed OCR/content | **NOT_RUN**: the documented Vision validator is macOS-only. The unvalidated tooltips show the host below real time, so the speed contract would likely not hold on this host. |
| Mapped layout matrix | The first two 32-case captures failed under host load (exit 1, 13 and 15 cases with typed-input loss). An isolated retry of the failed cases completed both, but the DRAFT comparison then failed 27/32, all five mismatches between loaded first-run captures. A fresh isolated pair, both exit 0, matched **32/32**; comparator **APPROVAL_REQUIRED**, exit 2, `gate_pass=false`. Not a visual gate PASS; reference approval is the maintainer's decision. |
| Comparison against independently approved frozen references | **NOT_RUN**: no approved reference set exists |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

The maintainer approved publishing this wording and explicitly deferred the
runtime-speed OCR/content check and the comparison against approved frozen
references on 2026-12-15, closing both campaigns for the merge as in M191.
The deferral is not a PASS.

No guest, boot or drawing contract failed, so no case pointed at the FDC
change and the FDC-reverted control build was not needed. The presenter
failures below come from the loaded host's input and capture timing in
cases that attach no disk; they are not attributed to M203.

## Worker and tools

| Worker or tool | Version and SHA-256 |
| --- | --- |
| Linux x86_64 worker | `linux-release`, `VAEG_BUILD_TRACK=m203`, recording OFF, local MP4 encoders OFF, librashader ON (preset default), `Rel.20261215 (m203, 129c7001)`; `258a377b8d30dc1a4233983c319193bc59338ae32d0a814cdff8332f3e766e70` |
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
archives, with the same SHA-256 as in M191. The seven other raw D88s and
their archives differ; compressed-container byte equality is not the
contract. No committed disk changed.

| Output (raw D88) | SHA-256 |
| --- | --- |
| GLASS | `914e911cebb6d39b4d23b8e6177bb1335bb631ae5aca59fc0d64e5d9ac0d3917` |
| NEON3 | `57e1160dad8ceae28da3d915cd8a199d7e3d46e3362eb755ef5d2776036081a1` |
| NEON4 | `03e73dd8068c5fa8b10daa8e60190f2edc214dd4b1b55c3955cedc209b82740d` |
| SGP pseudo-sprite | `713a871513a68246becd0edc018a6d57d73bfbdf26109736d1041aa769feb90d` |
| SGP wireframe | `ce97dabd7471442e8bf038a347a2a3c8ca545581b32a016e91d62d04e5e09f06` |
| Zundamon | `e3ffa977482478d8a561bda33dd6eb79aeb26b91a3e6246c1e54ec38cf280746` |
| All-demos distribution | `f71e025c73321d9c6620740a4cb0c5c731e24a9f380554ea52919d9582ea7b90` |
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
escape iterations 1/3/2; red-prefix rows 17 then 27 at frames 12000/18000),
the SGP menu at frame 900, and the four utility boots, judged by
`classify_boot` after a typed `DIR` at frame 3000 and a TVRAM dump at frame
4800. The utility INI is M142's (`Boot_FixedDisk=true` for SASI,
`Main_RAM_Auto=true`, `clk_mult=2`, `CPU_Speed=100`, 24 kHz, BMS absent).
The synthetic drawing selftest passed six profiles and 25 single-mutation
negatives. `execution-summary.json` summarizes the contract outcomes, and
`logs/generated-images.sha256` lists the generated image digests.

The first smoke invocation of the scratch guest adapter passed a relative
case path to a worker started in the case directory; both workers exited 1
before guest execution ("FDD image not found"). The adapter was corrected
outside Git to resolve the path; that attempt is retained separately.

## Presenter automation

Target policy: Linux x86_64, Xvfb with Openbox at 1280×1024 and 96 dpi, SDL x11.
This is virtual-X11 software integration, not Cocoa, Windows, physical GPU
or true HiDPI. As in M191, the task-local namespace maps the root read-only
with `--dev /dev --proc /proc`, keeping the Xvfb lock and socket in task
scratch; the `subprocess.DEVNULL` fixture exits 0. The VA2 backup seed was
freshly initialized by the worker
(`8574dfc311e4bc14082bc2fac62c4bcce05c7f050e6aa5d8503220d1c304b059`).
No product code was changed.

The runtime-speed selftest passed 16 text/semantic and seven evidence
single-mutation negatives. The layout selftest passed case-set, geometry,
worker-binding and fail-closed reference-approval checks.

Runtime speed: both captures exit 0 (`CAPTURED_UNREVIEWED`, ten cases
including quick-save/load and reset). Without the OCR helper the text
contract is **NOT_RUN**. An unvalidated look at the second capture shows the
configured CPU 7.9872 MHz unchanged, 0.15x (about 1.24 MHz equivalent) at
nominal speed and 0.58x (about 4.66 MHz) with F11 held: the host could not
run the guest in real time, unlike M155's 3.98x.

Layout, first attempt: two 32-case captures ran while the guest campaign
was also running. Both exited 1. Layout A failed 13 cases with
`M132_UI_GUEST_NOT_READY`; layout B failed 14 with that code and one with
`M132_UI_BOOT_NOT_READY`. The TVRAM dumps show N88-BASIC up but the typed
program line missing characters (`10 CLS:LOCATE 0,0ISPLAY QA"`, `RU` for
`RUN`): keystrokes typed by xdotool were lost while the guest ran far below
real time. These cases attach no disk, so the FDC change is not involved.

The failed cases alone were then recaptured with `--retry-from` while no
other campaign job ran; both retries completed (exit 0, 32/32 each with 19
and 17 reused). The DRAFT set prepared from the first (manifest SHA-256
`919c70afb62af0db03964ba1fc0e15e995adc42c74959fa8fd0a8b6bec30e0a1`) matched
the second only 27/32 (`SCREEN_QA_PIXEL_MISMATCH`, comparator exit 1). All
five mismatches (status-bar-on cases: software narrow s1p0 and s1p1, OpenGL
narrow, large-UI and fullscreen s1p0) compare two reused first-run captures.
In the two pairs inspected by eye, one screenshot shows the BASIC listing
and the other the running `LOCAL DISPLAY QA` screen; the other three differ
the same way in lit-pixel count. Under load the screenshot was taken
before or after the guest reached the run state, while the adapter checks
that state only in the exit-time TVRAM dump. This is a capture-timing
weakness of the adapter under load, not a product change; it is retained
as a failure and not counted as a layout result.

A fresh pair of complete 32-case captures was then taken with no other
campaign job running (host load about 8 to 25). Both exited 0 on the first
pass. The DRAFT set prepared from the first (manifest SHA-256
`2c8fc99978902925f97f3510f88ab7598d58167c14c8ea3a3f83c8dd27d3c68d`) matches
the second **32/32**. The fail-closed approval rule returns
**APPROVAL_REQUIRED** (exit 2); approving references remains the
maintainer's decision. No approval is inferred from capture or from a
comparison against a DRAFT.

## Retention

One scratch-only orchestration slip is recorded: the namespace wrapper
script was edited while its first run was still executing, so that run
ended with a shell syntax error after both layout captures and left its
Xvfb and Openbox running. Both were stopped by PID before the next run; no
capture was affected.

All attempts, including the failed layout captures and the adapter failure,
are preserved separately in task scratch. No raw evidence or private input
identity is tracked. This report does not authorize a merge or release.
