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

# PR #101 integration QA: media/demo regression and presenter automation

On 2026-12-31 the maintainer asked for both campaigns before
[PR #101](https://github.com/nakatamaho/vaeg/pull/101) (switchable English
GUI) was merged. They ran on the merge candidate
[e4f8fffa](https://github.com/nakatamaho/vaeg/commit/e4f8fffaeb3c3f5ade8f32542de599369d224d53),
which became the merge commit on `main`. The Linux x86_64 worker has SHA-256
`3fd775cccd919945119b2416d681878f01152872adedc45a9faae1418bdd996e`.

| Check | Result |
| --- | --- |
| Demo, utility and SASI media builds; Z80DIAG, WAITPRB R1/R2, sound and TSP-wide checks | **PASS**: 22 commands, all exit 0 |
| Payloads against the committed demo disks | **PASS** 9/9 |
| Rebuild tests (CTest) | **PASS** 6/6 |
| Guest cases | **PASS** 40/40. VA2 model: 17 demo programs under PC-Engine and 17 under MS-DOS 4.0, `MANDEL.BAS`, the self-booting SGP disk. VA and VA2 models: the utility FDD and the SASI image |
| Speed display, 10 cases | Captured 10/10. The figures were read from the images by eye and pass the sample validator; automatic reading (OCR) is **BLOCKED** on this host |
| Window layout in Japanese (the default), 32 cases | Two runs are identical and match the M203 reference, 32/32. **BLOCKED** for approval: that reference is still a DRAFT |
| Window layout in English, 32 cases | Captured on 2027-01-01. Two runs are identical, 32/32, and the geometry checks pass. Only the menu bar and the status bar differ from the Japanese captures. In the 960-pixel window at 200% GUI scale, Sound, State and Info fall off the right end of the menu bar (in Japanese, only Info). There is no approved reference. Opened menus and dialogs: **NOT_RUN** |
| `x11_gate`, `runtime_clock_matrix`, state round trip | **NOT_RUN**: a required tool kit was missing |
| Windows execution, physical GPU, listening | **NOT_RUN** |
| Hosted CI | **PASS**: [build](https://github.com/nakatamaho/vaeg/actions/runs/52924077763), [Web build](https://github.com/nakatamaho/vaeg/actions/runs/52924077865) |

The layout cases ran on a mapped client on virtual X11. They are not
evidence for a physical display, Windows or macOS. The BLOCKED and NOT_RUN
items are not passes.
