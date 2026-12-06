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

# M192 — Z80DIAG: the free diagnostic disks and identification (A1)

Status: **IN PROGRESS.** No gate decision yet.
Branch: `milestone/m192-z80diag` (from origin/main `11028b7f`); commit prefix
`M192:`.
Plan: [`z80-accuracy-wait-plan.md`](../plans/z80-accuracy-wait-plan.md),
phase A1. Decisions: ADR-0015 Amendment 1 (ZEX programs on the disks), the
AGENTS.md exception for raw `.d88` under `z80-measurement/images/`.

## Request (maintainer, 2026-12-06)

Raise the accuracy of the N, V1 and V2 modes: first the Z80-family CPUs
(main and FDD unit), then the bus waits. The measuring instrument must be
free and publishable, so the earlier measurements are repeated with it.
M192 builds that instrument and proves that it starts and names its
machine; it changes no emulator behaviour.

## Scope

1. `z80-measurement/` with the layout of the plan's section 9: `README.md`,
   `LICENSES.md`, `build.py`, `src/`, `images/`.
2. The self-booting 2D disk `z80diag-v1v2.d88` (PC-88VA and PC-88VA2 in
   V1/V2, PC-8801MA in V1/V2/N where the mode exists):
   - IPL and monitor, own code, no ROM call after start; 64 KiB RAM;
     text output; keyboard menu; sector read and write through the FDD
     unit's 8255 commands;
   - IDENT: CPU kind from flag bits 5 and 3 (`POP AF` / `PUSH AF`), on the
     uPD9002 the ROM word at F000:FFFE through `CALLN 91h`, IN 30h, 31h
     and 6Eh raw, the instrument version and program hashes on the title
     line;
   - fixed result sectors on the same disk (magic, instrument version,
     record type, length, check sum), written by the monitor and read
     back by `build.py extract`;
   - the CP/M shim (page zero, BDOS 2 and 9, warm-boot exit) and the
     ZEXALL and ZEXDOC programs built from `external/zex/` with its
     recorded patches, as menu items. Running them on the machines is A2;
     here they prove the shim.
3. The MS-DOS 4.0 disk `z80diag-msdos4.d88` (PC-88VA and PC-88VA2 in V3):
   `Z80DIAG.COM` on the `msdos4-va.2` system (M106 exception), machine
   word read natively, entry to the compatible mode with `BRKEM`, the same
   IDENT, shim and program bytes, result files through MS-DOS.
4. `images/ALLOWED`, `images/SHA256SUMS`, `images/LISTING.md`;
   `build.py --check` proves each tracked image equals a fresh build.
5. `tests/z80_compat/check_zex_archive.py`: source mode accepts the
   recorded images by path and hash, release mode is unchanged; negative
   tests with stable error codes (ADR-0015 Amendment 1).
6. CTest: the builder's determinism and `--check`, the result-sector
   reader, and the shim with the same program bytes in the host runner.

Out of scope: the measurement records themselves (A2), any change to the
CPU cores or waits, Z80TIME 3 (B1), the FDD-unit programs (A4), moving the
existing sources.

## Method

Implementation by pi (`openai-codex/gpt-6.2-sol`, thinking medium), review
by a separate pi run of the same model, decisions on the findings by an
independent Opus run, in stages:

| Stage | Content |
|---|---|
| S1 | builder, IPL, monitor, IDENT, result sectors, menu |
| S2 | CP/M shim, ZEX programs, host-runner check |
| S3 | MS-DOS 4.0 disk and `Z80DIAG.COM` |
| S4 | images, allow-list, listing, archive check, CTest |

## Labels

Every identification rule is `[TO VERIFY]` until the gate: the flag-bit
rule, the `CALLN 91h` read, and what IN 30h/31h/6Eh return in each cell.

## Gate

G192 (human): the self-booting disk starts on the PC-88VA, PC-88VA2 and
PC-8801MA in each cell of the matrix that exists, and the MS-DOS disk on
the PC-88VA and PC-88VA2; photographs show the identification; a result
sector written on each machine reads back with `build.py extract`. Cells
that do not start are recorded as such. If the `Z80DIAG V1 MONITOR` title
does not appear after starting, treat it as an IPL-stage failure (`IPL ERROR`
may not be visible). Stop there, take a photograph and report it.
Plus the standard gate (MinGW
build, V3 boot, bundled demo, OS boot), since nothing in the emulator
changes.

## Record

S1 guest-path coverage is local QA only. The repository-reproducible
execution test is deferred: S2 adds a synthetic 8255/intelligent FDD peer
and exercises IPL transfer, IDENT branches, menu input, the transmitted
result sector, readback, and timeout. The S2 host runner compares guest
readback with the host decoder for five cases: a valid record, a nonzero
final padding byte, a nonzero inapplicable ROM window byte with a valid
CRC, a nonzero inapplicable machine word with a valid CRC, and a CRC
mismatch. S4 registers that test in CTest.
S1 CTest covers only host-side image building and format validation.
