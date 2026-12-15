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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M205 integration QA: media/demo regression and presenter automation

## Identity and decision

The maintainer explicitly requested both pre-merge campaigns for M205 on
2026-12-15. Evaluated candidate:
[a8a72f294f9915892482433ce60a0d40fc0006ee](https://github.com/nakatamaho/vaeg/commit/a8a72f294f9915892482433ce60a0d40fc0006ee).
Every check ran from a fresh detached clone of that SHA in task scratch,
with inputs, outputs and logs outside Git. No earlier campaign result was
reused: M203's evidence (`129c7001`) has a different base.

M205 changes the FDC: after a read sector's last data byte it waits for the
two data CRC bytes before searching for the next sector, so a TC until then
ends the command normally. This affects every disk access, so the
disk-boot and disk-loaded program contracts below are the main signal.

| Check | Result and boundary |
| --- | --- |
| Linux worker | Built from the clean clone, exit 0 |
| Media builders | 16/16 exit 0 (nine demo distributions, PC-Engine all-demos, draw selftest, Z80DIAG check and build, CP/M prerequisites, utility FDD, both SASI images) |
| Demo media closure | **PASS** 9/9: compressed round-trip 9/9; per-file payload equality on the eight FAT images; whole raw-image equality for the self-booting SGP disk. The `.d88.xz` bytes match 2/9; archive equality is not the contract. |
| Z80DIAG carriers | **PASS**: `build.py --check` exit 0; both images equal the committed ones (`z80diag-lsx.d88` `10fa6b9a5b56ed537f0f01ecc5378e00c0ea88536c4a712729eaf4e4952c426e`, `z80diag-msdos4.d88` `99745bc61e975afc39324260654cb56a8fc7f3b29ec72c353baa75557d715c9b`) |
| All-demos drawing | **34/34 PASS_DRAW_CONTRACT** (17 PC-Engine, 17 MS-DOS 4.0), first pass |
| MANDEL.BAS from N88-BASIC | **PASS_PROGRESS_CONTRACT**, red-prefix rows 14 then 25 |
| Self-booting SGP | **PASS_BOOT_CONTRACT** |
| Utility FDD and two SASI images | Four boot contracts **PASS** (FDD on VA and VA2, each SASI alone on its model), first pass |
| Drawing, runtime-speed and layout validator selftests | **PASS**, all exit 0 |
| Virtual-X11 target setup | **PASS** (device-access fixture, 1280×1024 at 96 dpi, Openbox) |
| Mapped runtime-speed capture | **10/10**, exit 0, `CAPTURED_UNREVIEWED` |
| Runtime-speed OCR/content | **NOT_RUN**: the documented Vision validator is macOS-only |
| Mapped layout matrix | Two complete 32-case captures, both exit 0 on the first pass. The DRAFT set prepared from the first (manifest SHA-256 `e7056efd4f3212c3c7aac7a0a83cb6492e059e3ff65b90ac652a0bca578bec4d`) matches the second **32/32**; comparator **APPROVAL_REQUIRED**, exit 2, `gate_pass=false`. Not a visual gate PASS. |
| Comparison against independently approved frozen references | **NOT_RUN**: no approved reference set exists |
| Cocoa, Windows execution, physical GPU, true HiDPI | **NOT_RUN** |

The maintainer explicitly deferred the runtime-speed OCR/content check and
the comparison against approved frozen references on 2026-12-15, closing
both campaigns for the merge as in M203. The deferral is not a PASS.
The maintainer approved publishing this report on 2026-12-15.

No guest, boot or drawing contract failed, so the FDC-reverted control
build was not needed for this campaign.

## Worker and tools

| Worker or tool | Version and SHA-256 |
| --- | --- |
| Linux x86_64 worker | Release, `VAEG_BUILD_TRACK=m205`, recording OFF, local MP4 encoders OFF, librashader ON (default), tests OFF, `Rel.20261215 (m205, a8a72f29)`; `f8323769efc7797824909838c1b0f49cc69635193f3ad513ce7317ab749ae2fe` |
| Task-local NASM | 2.16.01, `a18b47d49c54346bd12363bc7087fe5d3f24405898b929dd5f5f5d5bf6c9aaa5` |
| Open Watcom DOS-backend archive | release pinned by `tools/openwatcom/containerfile`; `e1bc4e88fa47191118f29e53731e7f4542803c7f4c503e15d72f1f571ac0832f` |
| z80asm | 1.8 |
| Host DOSBox | 0.74-3 |
| Isolated Python environment | Python 3.14.4, psd-tools 1.26.0, Pillow 13.0.0, NumPy 2.5.4 |

The builders ran with M203's task-local PATH layout (host commands except
ImageMagick, the host NASM and jLHA; task-local NASM; host `lhasa` as
`lha`). No Docker/Colima fallback was used.

## Generated images

| Output (raw image) | SHA-256 |
| --- | --- |
| GLASS | `19f19207b157e436859163896504897831b33fb47983b39cb2fa626f34c1ffe9` |
| NEON3 | `8aaadc038d5b4f955a98ab921c3e83ad1996f642285a45a2fa881802027298e9` |
| NEON4 | `12adeac45bc52f0e7ee7aed21aa2b7913f3b31f6e5715f11587b842938d328bb` |
| SGP pseudo-sprite | `b7b40c4df562690beb90f4012b2ba6df9a34f7ffd62da236fcb5ee2d6ab47922` |
| SGP wireframe | `fbb8a1e3d93eb899cd61c2128e8874fc11288588195c051ca0e5363ec70b5798` |
| Zundamon | `6966a98be8e57e2a23ca1eba510d1d2dd5fa2ea982a954d38499edc246b4fdb3` |
| All-demos distribution | `66dafd654767235a2b70e502a07b374b861ff78646fa37c02b2905b13c01827e` |
| All-demos MS-DOS 4.0 | `e88c0e0332094048bcf55b334cd0430fc1c77e158344b00e57946ad9bbc84a78` |
| Self-booting SGP | `67ead94dba0cee7aa9d9a0268cf1987bf3a2764fe1275e092b2e5ece06337154` |
| PC-Engine all-demos (test only) | `98984dbb59b3abd4cce6d985cf81fe3bc6ed170231ab8e20507643e51609ba8f` |
| Utility FDD | `b72561bafea76d885f68f4c46811bbd43f3296e2a53d3e926bb1fa4b244d664a` |
| SASI VA | `e8b3899240945e5679df014132544ddbbce5aef7f1dc582e25b0ea22d49ea1d8` |
| SASI VA2 | `a2c1a54c214d2b55bf573c7eaf83c5ec145095b91c3eb19f193fdc3a1d2204b6` |

The all-demos MS-DOS 4.0 and self-booting SGP images have the same SHA-256
as in M203. No committed disk changed.

## Live guest checks

The 40 guest contracts are those of
[M155](m155_integration_qa.md#live-guest-checks) and
[M142](m142_utility_media_regression.md#live-boot-and-rdbms-correction):
Linux x86_64, SDL dummy guest frames, VA2 (VA for the VA utility cases),
default H/8 MHz, isolated per-case disk copies, INI, HOME and backup file,
four cases at a time. The validator judges guest pixels or native TVRAM,
not worker exit alone. All 40 passed on the first run.

## Presenter automation

Target policy: Linux x86_64, Xvfb with Openbox at 1280×1024 and 96 dpi, SDL
x11, in a task-local namespace. This is virtual-X11 software integration,
not Cocoa, Windows, physical GPU or true HiDPI. The VA2 backup seed was
freshly initialized twice by the candidate worker; both runs agree
(`8574dfc311e4bc14082bc2fac62c4bcce05c7f050e6aa5d8503220d1c304b059`, as in
M203). The presenter steps ran with no other campaign job running (load
average about 3 to 5 on 6 CPUs); no typed-input loss occurred.
No product code was changed for the campaign.
