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

Status: **S8 candidate; G192 pending.** No gate decision yet.
Branch: `milestone/m192-z80diag` (from origin/main `11028b7f`); commit prefix
`M192:`.
Plan: [`z80-accuracy-wait-plan.md`](../plans/z80-accuracy-wait-plan.md),
phase A1. Decisions: ADR-0015 Amendment 1 (ZEX programs on the disks), the
AGENTS.md exception for raw `.d88` under `z80-measurement/images/`.

## Request (maintainer, 2026-12-06)

Raise the accuracy of the N, V1 and V2 modes: first the Z80-family CPUs
(main and FDD unit), then the bus waits. The measuring instrument must be
free and publishable, so the earlier measurements are repeated with it.
M192 provides that instrument and its identification and result-capture
interfaces; it changes no emulator behaviour.

## Scope

1. `z80-measurement/` with the layout of the plan's section 9: `README.md`,
   `LICENSES.md`, `build.py`, `src/`, `images/`.
2. The LSX-Dodgers 1.64 disk `z80diag-lsx.d88`, for N88-V2 mode:
   `AUTOEXEC.COM` selects colour text, prints the raw probes and offers a
   retrace-timed choice of stock ZEXALL/ZEXDOC. Each run uses numbered
   v6 record and console files with a fresh identification snapshot;
   extraction verifies the pairs and can render a Markdown report.
   `ZDIDENT` and case-insensitive `ZDRUN` operands remain available at
   the prompt. The upstream licence and ZEX source notice accompany the
   programs. The previous standalone carrier's sources and development
   tests remain.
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
| S5 | monochrome text attributes, guest regression, regenerated distribution |
| S6 | documented uPD3301/8257 display restart, final attribute pairs, regenerated distribution |
| S7 | LSX-Dodgers carrier replaces standalone distribution |
| S8 | Append-only FAT placement, automatic menu and numbered records |

## Labels

Every identification rule is `[TO VERIFY]` until the gate: the flag-bit
rule, the `CALLN 91h` read, and what IN 30h/31h/6Eh return in each cell.

## Gate

G192 (human): follow the [G192 checklist](../../../z80-measurement/README.md#physical-disks-and-g192-checklist)
for LSX in N88-V2 mode and MS-DOS in V3, plus the standard gate. CPU and
port interpretations remain `[TO VERIFY]`.

## Record

S2 adds the console-only CP/M shim, stock ZEXALL and ZEXDOC menu items,
a saturating console line count without interrupts, and a multi-sector
LOG result slot. The monitor reads a TRACK identification record to detect
2D addressing, displays the mapping as `[TO VERIFY]`, and saves it in
version 2 of IDENT (including undetermined). It checks program identity
and loaded CRC before execution, and checks all LOG track identities before
writing. Payload transfers stop before the physical track end. The monitor
masks the legacy interrupt controller at entry and before stock ZEX can
execute `EI`; the Z80 path uses an IM 1 guard to log a latched interrupt. The aggregate carries the corresponding-source notice
and the full ZEX licence. The checker can compare disk payloads with the
stock builds. `vaeg_cpm_runner` can compare results with the existing
role tables.

The CTest guest harness executes the assembled IPL and monitor with a
synthetic level-based 8255/intelligent FDD peer, keyboard matrix, CALLN
stub and Z80 interrupt controller/line model. It checks
IPL transfer, native and Z80-family IDENT, menu input, both disk-addressing
conventions, the transmitted IDENT sector, timeout, and short shim runs
(including `EI`, BDOS 2 and 9, both exit routes, and key abort). It compares
readback with the host decoder for a valid record, invalid padding, invalid
inapplicable fields, a CRC mismatch, and an invalid track mapping. This does not establish physical hardware behavior. The MS-DOS
carrier, tracked images, allow-list, listing, and archive validation remain
for S3/S4.

S3 adds the MS-DOS 4.0 build recipe and `Z80DIAG.COM`, with a separate
compatible-mode segment, shared flag-probe and BDOS dispatch bytes,
separate stock `.CIM` files checked before BRKEM, and text BIOS console
service with both PICs masked. Native DOS file I/O runs outside CALLN;
result files are deleted before launch, with the authoritative LOG record
written last on return and a retry option on failure. IDENT v3 identifies
the V3 BRKEM entry without changing the LOG v2 or standalone formats.
Extraction accepts record files and the DOS filesystem as well as the
standalone sectors. The COM structure and cache-only disk checks are
separate CTest cases. Tracked images and archive validation remain S4.

S3 also aligns the deferred TRACK checks: the probe validates the expected
role and part, and requires zero program CRC when inapplicable, as does
LOG preflight. Two single-mutation negatives start from passing fixtures
and recalculate the record CRC:

- Change a LOG track's `program_crc` from 0 to 1: expect zero writes and
  `DISK ADDRESSING`.
- Change the probe track's role from ZEXALL to ZEXDOC: expect `undetermined` in IDENT
  and no exerciser launch.

S4 supplies both reproducible raw D88 distributions, the exact allow-list,
whole-image and logical payload hashes, and a generated content/licence
listing. `build.py --check` compares both images and all manifests offline;
missing host prerequisites produce `NOT_RUN`. The source-archive audit
requires the diagnostic images at their recorded paths with pinned hashes
and matching manifest entries; release archives keep rejecting them. CTest
covers the distribution comparison, listing generation and archive-policy
negatives. The README documents disk writing, IDENT save/readback and the
physical G192 checklist. No hardware acceptance is recorded.

S5/S6 keep the uPD3301 parameter `13h` (transparent monochrome) and set
all 20 attribute pairs per row to `80h,00h`. `E8h` is not white in this
mode: it enables semigraphics and underline. The monitor follows the
documented uPD3301/8257 restart procedure with bounded vertical-retrace
polls, channel 2 only, interrupt mask `43h`, DMA mode `E4h`, and cursor
hidden. The only port `40h` writes are `19h` and `11h`, toggling only CRT
sync. The IPL preserves the inherited CRTC/DMA setup for its error path.
The guest checks the restart writes and attribute bytes, including after
scrolling. Restart timing and IPL error visibility are `[TO VERIFY]` on
hardware. The standalone monitor title hash is `8F252AE9`; distribution
hashes are in [`SHA256SUMS`](../../../z80-measurement/images/SHA256SUMS).
The DOS image and title hash (`FCA3946D`) are unchanged.

Residual risk: release archive auditing does not inspect nested archives or detect arbitrary D88 contents under other extensions; both checks are deferred.

The S7 carrier replaces the standalone distribution. It adds files to
the pinned LSX-Dodgers 1.64 FAT12 layout and
uses its BDOS instead of a custom IPL, monitor or raw sector result path.
The MS-DOS distribution is unchanged. Standalone sources and development
tests remain; the standalone image/build and guest CTest registrations are
withdrawn. G192 remains pending.

S8 residual risks:

- Finding 2: LSX write errors transfer control to the OS error display and warm boot rather than printing `Saved`, and the host verifies the CRC and LOG agreement, so the unchecked flush return does not attest to a false success.
- Finding 3: Misattribution requires deliberate replacement of a stock COM on the carrier, whose distribution bytes are pinned by `--check`; a follow-up can verify the COM SHA-256 values during host extraction.
- Finding 6: Corruption of the format discriminator fails closed (nonzero exit, no table), affecting error-code precision only.
- ZDRUN retries a failed program open once after a disk reset; what makes an open fail is not established, and the other disk calls are not retried.
- A hung run leaves no record of its own; absence of that record does not imply completion, and salvage can report any incomplete pair left by a reset.

## G192 passed (maintainer, 2026-12-14)

Both campaigns (media/demo regression, screen automation): NOT_RUN,
maintainer opted out.

The maintainer ran the carriers on a PC-8801MA, a PC-88VA and a
PC-88VA2 and read the result disks back with KryoFlux. The disks used
were written from the published images in this repository:
[`z80diag-lsx.d88`](../../../z80-measurement/images/z80diag-lsx.d88)
(SHA-256
`10fa6b9a5b56ed537f0f01ecc5378e00c0ea88536c4a712729eaf4e4952c426e`)
and [`z80diag-msdos4.d88`](../../../z80-measurement/images/z80diag-msdos4.d88)
(SHA-256
`99745bc61e975afc39324260654cb56a8fc7f3b29ec72c353baa75557d715c9b`,
from
[2aba4004](https://github.com/nakatamaho/vaeg/commit/2aba400440ac066e784edae17505e64df6d3a77c)).
Gate build: `vaeg.exe` SHA-256
`87e02209ec13ff7fb327882947009e112692e6bb53b26738fb8748a835bc926d`,
built from
[97653099](https://github.com/nakatamaho/vaeg/commit/9765309934500a3b8089d3ad9d89a4e6c6b1c05b).

| Machine | Mode, clock | Carrier | ZEXALL | ZEXDOC |
| --- | --- | --- | --- | --- |
| PC-8801MA | V2 and V1H, 4 and 8 MHz, memory wait off | LSX | 66/67 | 67/67 |
| PC-88VA | V2, 8 MHz | LSX | 35/67 | 55/67 |
| PC-88VA2 | V2, 4 MHz | LSX | 35/67 | 55/67 |
| PC-88VA | V3 | MS-DOS | 35/67 | not run |
| PC-88VA2 | V3 | MS-DOS | 35/67 | not run |

- PC-8801MA main CPU: only `<daa,cpl,scf,ccf>` fails, with a CRC that
  changed between runs at 4 MHz (`426c1eb9`, `06c1ed2e`, `ee047ed3`)
  and was `c4ab71f0` in both 8 MHz runs. vaeg passes 67/67 on this
  machine. The cause is not established; A2 examines it.
- PC-88VA and PC-88VA2: every group, failing CRCs included, matches
  `tests/z80_compat/upd9002_zexall_expected.txt` and
  `upd9002_zexdoc_expected.txt`, whether entered from V2 or by BRKEM
  from V3. The IDENT flags are `D7` in all four runs.
- LSX-Dodgers 1.64 did not boot in V1S on the PC-8801MA at 4 or 8 MHz,
  so V1S is not measured; it fails before the LSX banner.
- The MS-DOS carrier stopped at the first save until the guard of
  [2aba4004](https://github.com/nakatamaho/vaeg/commit/2aba400440ac066e784edae17505e64df6d3a77c);
  see the open defect "M192 — vaeg keeps the uPD9002 mode flag
  protected after RETEM" in
  [bug-fixes.md](../../modernization/bug-fixes.md) and
  [FreeDOS-88VA/freedos#22](https://github.com/FreeDOS-88VA/freedos/issues/22).
- The identification fields read in these runs are no longer
  `[TO VERIFY]` for these machines and modes; V1S and other models
  remain unverified.
