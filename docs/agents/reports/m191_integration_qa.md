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

The maintainer passed G191 and requested both pre-merge campaigns on
2026-12-06. Evaluated candidate:
[2dcfd8cb356ef0668129dbcea0a5cd9972be7e7a](https://github.com/nakatamaho/vaeg/commit/2dcfd8cb356ef0668129dbcea0a5cd9972be7e7a).
The SHA matched the local remote-tracking ref of `milestone/m191-pages`.
The Linux worker was built from a fresh, initially clean detached clone.
The campaign contracts are those of [M155](m155_integration_qa.md),
[M157](m157_integration_qa.md) and [M158](m158_integration_qa.md).

**Pre-merge campaigns incomplete; merge remains blocked.** No evidence was
reused. Compared with M157's media-build commit `afe6692e`, `external/` and
`demos/disks/` are unchanged, but the complete `demos/` and `tools/` trees
are not. Identical distribution archives do not prove fresh payload closure.

| Check | Result and boundary |
| --- | --- |
| Linux worker configure and build | **PASS**, final configure and build both exit 0 |
| Demo media closure (nine distributions) | **BLOCKED**: pinned NASM 2.16.01 not found; generators and payload comparisons **NOT_RUN** |
| Utility FDD / SASI VA / SASI VA2 generation | **BLOCKED**: pinned Open Watcom DOS-backend archive not found; builders **NOT_RUN** |
| All-demos drawing (17 PC-Engine + 17 MS-DOS 4.0), MANDEL.BAS, self-booting SGP | **NOT_RUN**: fresh media prerequisites not met |
| Utility FDD on VA and VA2, SASI alone on VA and VA2 | **NOT_RUN**: fresh utility media prerequisite not met |
| Drawing, runtime-speed and layout validator selftests | **PASS**, each exit 0 |
| Virtual-X11 target setup | **PASS** for 1280×1024 at 96 dpi and active Openbox only; isolation preflight **FAIL** for `subprocess.DEVNULL` |
| Mapped runtime-speed and layout certification | No mapped contract PASS; the execution record is kept out of Git. OCR and frozen-reference comparison **NOT_RUN** |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

## Workers and tools

| Worker | SHA-256 |
| --- | --- |
| Linux x86_64 `linux-release`, recording OFF, local MP4 encoders OFF, `Rel.20261206 (m191, 2dcfd8cb)` | `1fa2b1692b82977585fe685524a3354df83ead49e3f5471ee6e048a46aea39b5` |

```sh
cmake --preset linux-release -DVAEG_BUILD_TRACK=m191 \
  -DVAEG_ENABLE_RECORDING=OFF -DVAEG_ENABLE_LOCAL_MP4_ENCODERS=OFF
cmake --build --preset linux-release -j8
"$WORKER" --version
```

The initial configure was interrupted by the operator command timeout; the
same configure completed in the same fresh clone, before the first build.
Configure, build and version check then each exited 0. There were no reused
application objects.

The host NASM is 3.01; M155 documents payload differences with that version.
The available Open Watcom 1.9 archive does not match the DOS backend's pinned
2026-08-01 release archive (`e1bc4e88fa47191118f29e53731e7f4542803c7f4c503e15d72f1f571ac0832f`).
The isolated DOSBox installation named in `AGENTS.md` was not found. There
was no tool substitution or Docker/Colima fallback. No images were generated;
there are no image-builder exits or generated image digests to report.

## Live guest checks

The scoped contracts remain the drawing, BASIC progress, SGP menu and
utility directory checks documented in [M155](m155_integration_qa.md#live-guest-checks)
and [M142](m142_utility_media_regression.md#live-boot-and-rdbms-correction).
They were not run with substitute images. The synthetic drawing validator
selftest passed six profiles and 25 single-mutation negatives.

## Presenter automation

Target: Linux x86_64, Xvfb with Openbox at 1280×1024 and 96 dpi, SDL x11.
This is virtual-X11 software integration, not Cocoa, Windows, physical GPU
or true HiDPI. The initial display probe returned exit 1 (X authorization);
the isolated display's `xdpyinfo` and Openbox window-manager check both
returned exit 0. The display socket and lock were redirected to task scratch
for the isolated display.

The runtime-speed selftest passed 16 text/semantic and seven evidence
single-mutation negatives. The layout selftest passed case-set, geometry,
worker-binding and fail-closed reference-approval checks. Separately, in the
same filesystem namespace used for the display, a no-guest probe invoking
`subprocess.run(["true"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)`
returned exit 1 with `PermissionError: [Errno 13] Permission denied: '/dev/null'`.
This is a QA environment failure, not evidence of an emulator defect.

## Retention

The local execution record and raw evidence stay in task scratch. No raw
evidence or private input identity is tracked, and no product code changed.
This report does not authorize a merge or release.
