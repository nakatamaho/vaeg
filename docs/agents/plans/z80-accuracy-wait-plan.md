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
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->
# N / V1 / V2 accuracy plan: Z80-family CPUs first, then bus waits

M192 S7 supersedes the standalone carrier with LSX-Dodgers 1.64 in N88-V2 mode.
See [M192](../tasks/M192_z80diag.md) for the current gate.

Status: **ADOPTED by the maintainer on 2026-12-06 (revision 2).** A1 is
M192. No new measurement claimed. Revision 1 was the maintainer's draft
"Z80 Accuracy and Hardware Timing Roadmap" (2026-12-05); this revision
rebases it on what the tree already contains.

## 1. Goal

Raise the accuracy of vaeg's N, V1 and V2 modes in this order:

1. instruction and flag behaviour of the main CPU and of the FDD-unit CPU,
   from ZEXALL and reduced probes run on the machines, with the differences
   carried into the suzukiplan-based backend as per-role profiles;
2. a bus-wait model per machine and mode, from timing programs run on the
   machines.

Machines at hand: PC-88VA, PC-88VA2, PC-8801MA. Everything run on them is
free (source-built, synthetic data, no system disk), and every result is
recorded in a form that can be published.

PC-8001, PC-8001mkII, mkIISR and the PC-8801 models other than the MA are
not measured. Their behaviour is derived from the MA and from documents,
and is labelled `[INFERRED]` wherever it is recorded (section 8).

## 2. What already exists, and why it is measured again

Instruments built on CP/MVA cannot be published: CP/MVA needs a PC-Engine
system disk and CP/M 2.2, which are not free, so a reader with the same
machine could not rebuild them. Z80TIME is free (MS-DOS 4.0) but reaches the compatible mode by
`BRKEM` from V3, not by a V1/V2 start.

This plan therefore **repeats those measurements with the free disk of
section 4**, on all three machines. The published record then stands on
its own: free instrument, raw results, expected tables. The earlier
records are kept as they are and serve as a cross-check of the new
instrument (same program bytes where possible, same CRCs and files
expected on the VA2); they are not what the published claim rests on.


| Subject | State in the tree | Source |
|---|---|---|
| Backend and patch procedure | suzukiplan/z80 vendored at a pinned base with recorded downstream patches; per-instance flag profiles (`kZilog`, `kUpd9002`); upstream PRs #63 and #64 | `external/suzukiplan-z80/provenance.txt`, ADR-0011 |
| VA2 main CPU, compatible mode | ZEXDOC/ZEXALL and the probes (FLAGPRB, DAADUMP, CBPRB, EDPRB…, ALTPRB) run on the machine; rules R1-R19; CTest compares with the machine's CRCs and files | M101, M102, M103a, M108; `docs/modernization/qa/z80-family.md` |
| VA and VA2 main CPU, timing | Z80TIME 2 (46 instructions and classes) measured on both; a per-class cost model in the adapter, gate at 10 % | M135; `demos/z80-timing` |
| VA and VA2 FDD-unit CPU | RAM upload, execute, result return and recovery through the unit's monitor; relocated ZEXALL 67/67 against the same image on the host; AF and history probes; VA2 contract accepted | M140; `tools/hardware/upd780`, `docs/bios/fdc_monitor.md` |
| FDD unit as a coprocessor | transfer rates and a CPU loop count against VRTC, MS-DOS program | `demos/fdd-subsystem` |
| H/S and mode read-back on the VA | IN 6Eh and IN 31h for VA/VA2 x V1/V2 x H/S | M132 |
| PC-8801 and PC-8001 models | started from extra ROMs, the MA first; an independent main CPU instance with the Zilog profile | M113, M114, M139 |
| Waits of the non-VA models | S: 27 % / 16 % of the frame and a GVRAM wait, not fitted to measurements; H: none; PC-8001mkII/SR take the same | M180, M181, M184; `docs/modernization/pc8801-s-mode-waits.md` |
| Self-booting free disks | a V1/V2 IPL with no file system (`demos/vab`), a V3 one (`demos/sgp-boot`) | M160, M106 |

Open items those milestones left, which this plan takes up:

- the main CPU of the **original VA** has no ZEX or probe record of its own
  (only the VA2 has);
- the main CPU of the **MA**, the only real Z80-type main CPU at hand, has
  never been measured; the non-VA role runs `kZilog` by assumption;
- the FDD-unit CPU of the original VA differs from the VA2's in SCF/CCF
  bits 5 and 3, unexplained; the MA's unit is unmeasured; absolute speed is
  not established for any of them;
- the non-VA waits have no machine measurement, and H has no wait at all;
- none of the above can be repeated by others, for the reason given at the
  head of this section; this is the first thing the plan removes.

## 2a. The CPUs

| Machine | Main CPU | Basis |
|---|---|---|
| PC-8001, mkII, mkIISR; PC-8801, mkII, SR, TR, FR, MR | uPD780C-1, 4 MHz | NEC's product pages `[DOC]` |
| PC-8801FH, MH, FA, MA, FE, MA2 | uPD70008AC-8, 8 MHz / 4 MHz | same |
| PC-8801FE2, MC | uPD70008AC-8, 8 MHz / 4 MHz, "main memory access without wait" | same |
| PC-88VA, VA2, VA3 | uPD9002, 8 MHz / 4 MHz; its compatible mode is stated to be uPD70008-compatible (an emulation inside the chip) | same; maintainer; M101-M135 `[MEASURED]` for how far it is one |

The pages are recorded, model by model, in
[`pc8801-pc8001-specifications.md`](../../modernization/pc8801-pc8001-specifications.md).
They name no part or clock for the FDD-unit CPU; their ROM row gives the
disk ROM's size (2 KB on the 2D models and the mkIIMR, 8 KB on the MH,
MA and VA, 16 KB on the VA2 and VA3). Only the FE2 and MC carry the
no-wait remark, so the MA is a machine of the generation with main-memory
waits at 8 MHz: what B1 and B2 measure on it stands for the FH to MA2,
not for the FE2 and MC.

FDD-unit CPU, uPD780C-1 (Z80A) at 4 MHz throughout the series, as far as
the sources found on 2026-12-06 go:

| Unit | What the source says | Source |
|---|---|---|
| PC-80S31 (external 2D) | uPD780C-1 (Z80A), 4 MHz, ROM 2 KB, RAM 16 K (4000h-7FFFh); "the ROM contents are the same from the mkIISR on; the 2HD models differ in ROM and RAM size" | [PC-80S31 notes](http://cmpslv3.stars.ne.jp/Pc80/Pc80s31.htm) `[DOC]` |
| PC-80S31K board (2D/2DD/2HD) | a board photograph's parts: D780C-1, D765AC, D8255AC-2, an 8 KiB ROM; the crystal's marking unread ("8 MHz?") | MAME `src/devices/bus/nec_fdd/pc80s31k.cpp`, header notes `[DOC]` |
| Built-in units of the mkIIMR, MA and the VA2 | modelled by MAME as the same device with a Z80 at 8 MHz / 2; no part marking given; an open note asks whether the 4.8 MHz FDC clock of the 2HD mode also changes the CPU clock | same file `[DOC]`, `[UNKNOWN]` for the 2HD clock |
| PC-88VA2 | uPD780C-1 | M140 |

Not found: a source that names the marking on the built-in boards of the
FH, MH, MA or the original VA. Until the maintainer reads them, those are
"uPD780C-1 by the series' pattern", `[INFERRED]`.

What follows from this:

- The MA's main CPU stands for the uPD70008 models (FH, MH and later).
  It is **not** the reference for the uPD780C-1 main CPUs of the PC-8001
  to the mkIIMR.
- The reference for those is the FDD-unit CPU, the same part: the flag
  behaviour measured there (M140, and A4) is what the uPD780C-1 main
  role takes, `[INFERRED]` across the two boards. The non-VA main role
  therefore splits in two profiles by model (uPD780C-1 and uPD70008) once
  A2 shows that the MA differs from the unit's CPU; if it does not, one
  profile stays and the split is recorded as unnecessary.
- Whether the uPD9002's compatible mode equals a real uPD70008 is a
  result of A2: the MA's files against the VA's and VA2's.
- B4 measures the unit's CPU clock in the 2D and in the 2HD setting on
  the MA and the VA2, which answers the open 4.8 MHz question.
- The PC-8001 notes give documentary figures for B5: one wait a memory
  access (about 20 % at 4 MHz), a further wait selectable, and about
  34 % lost to the CRTC and DMA, 46 % of the nominal speed left. They are
  `[DOC]`, to be set against the M180/M184 shares, not measurements.

## 3. Corrections to revision 1

1. **The VA's main CPU is not a Z80.** In V1/V2 it is the uPD9002 in its
   uPD70008-compatible mode. Its flags differ from Zilog by rule (R1-R19),
   so ZEX groups that "fail" there are correct, and its instruction times
   do not follow T-states (M135: register operations 2-3 clocks, memory
   accesses about 11). The model `C_base(T-states) + waits` holds only for
   the MA's main CPU and for the FDD-unit CPUs. For the VA the unknowns are
   the per-class costs themselves plus region waits.
2. **The expected result is per CPU role, never "ZEX all OK".** Roles:
   VA main, VA2 main, MA main, and the FDD-unit CPU of each machine. Each
   keeps its own expected table; results are not pooled and the stock CRCs
   are only one reference among them.
3. **The MA is a vaeg target already**, and the reference for every non-VA
   model. Its measurements are the main new input, not a side comparison.
4. **Mode matrix.** On the VA and VA2 the cells are V1/V2 x H/S (four per
   machine, read back by IN 31h and IN 6Eh, M132); there is no N-BASIC ROM
   (M137). On the MA the mode switch (V1S, V1H, V2) and the clock switch
   (4, 8 MHz) are separate; N is entered from there if the machine allows
   it (`[UNKNOWN]` until tried).
5. **ZEXDOC adds nothing to ZEXALL.** Same vectors, narrower masks
   (`z80-family.md`, section 2). Run ZEXALL; run ZEXDOC once per role for
   the record only if time allows. One ZEXALL pass takes hours at 4 MHz.
6. **Changing the core** follows ADR-0011: a patch against the pinned
   upstream, proposed upstream, recorded in `provenance.txt`; the vendored
   file is never edited by hand; a measured NEC behaviour becomes a
   selectable per-instance profile and does not change another role.
7. **Repository rules.** Milestones take ordinary `M<id>` numbers when
   they start (one a session, each with its gate); paths are lowercase and
   follow the existing layout (section 9); manifests carry no ROM hashes
   (MAME set names at most, with the maintainer's approval); statements
   that a private input was used need approval as before. Results from the
   free disk on a real machine involve no private input.
8. **Out of scope for now:** FDC mechanics and media timing (M183 covers
   the present model), logic-analyser capture, comparisons with other
   emulators, a separate "release" milestone. Each milestone publishes its
   own data; a release stays a separate authorization.

## 4. The free diagnostic disks (Z80DIAG)

Two carriers for the same test programs, byte for byte:

- **the LSX-Dodgers 1.64 2D disk** for N88-V2, with the stock exercisers,
  `ZDIDENT` probes and a `ZDRUN` console logger using LSX BDOS;
- **the MS-DOS 4.0 disk** for the VA and VA2 in V3 (`Z80DIAG.COM` on the
  FreeDOS-88VA `msdos4-va.2` system, as the other measuring programs):
  it enters the compatible mode with `BRKEM`, runs the same program
  images with the same shim inside one 64 KiB segment, and writes the
  result files through MS-DOS. Machine identification there is the ROM
  word at F000:FFFE read natively.

The VA and VA2 are measured **by both entries**, V1/V2 start and `BRKEM`
from V3, for every CPU-behaviour and timing program. The two are the same
CPU mode reached differently, and whether they behave and cost the same
is a result to record, not an assumption. The MA has only the first.

Historical standalone design (superseded by the LSX carrier in M192):

- **IPL and monitor**, own code (the `demos/vab` IPL is the starting
  point): relocates to high memory, switches the ROM out for 64 KiB RAM,
  interrupts off unless a test asks, text output to the text VRAM, sector
  read and write through the FDD unit's 8255 commands. No ROM call after
  start, so that the same code runs on every machine and mode.
- **CP/M shim**: page zero with the jump at 0005h, BDOS functions 2 and 9
  and the warm-boot exit, which is all the exercisers use; programs load
  at 0100h. Not a CP/M and not called one.
- **Identification on screen**, so that every photograph names its
  machine, mode and clock:
  - CPU kind from flags: `POP AF` with F = FFh then `PUSH AF`; bits 5 and
    3 read 0 on the uPD9002 (R1), 1 on a Z80;
  - on the uPD9002, the ROM word at F000:FFFE through `CALLN 91h` (M103a)
    gives VA / VA2 / VA+91; on a Z80 the machine is a PC-8801 and the
    N88 ROM identification bytes are shown raw;
  - IN 30h, 31h, 6Eh raw, and the title carries the program's hash.
  Each of these is `[TO VERIFY]` on the machines before it is relied on.
- **Results** go three ways: the screen (photograph), a text log, and
  fixed result sectors on the same disk written through the FDD unit
  (read back as D88; `tools/cpmva/zex/extract_d88.py` already reads such
  images). The result sectors hold only data the tests produced, so the
  returned image is publishable as it is.
- **Menu**: IDENT, ZEXALL, the probe set, Z80TIME, FDD-unit tests; one
  key each, a progress line, and a distinct end mark for complete,
  aborted and hung.
- **In vaeg** the same image is built to run on the VA, VA2 and MA models, and the
  same program bytes run in the host runner (`vaeg_cpm_runner --role`),
  which is what CI uses.

Decision D1 (section 10) settles how the GPL exercisers ride on a
distributed disk.

## 5. Phase A: CPU behaviour

Milestone numbers are assigned when each starts. A1 is **M192**
(maintainer, 2026-12-06).

### A1 (M192). Z80DIAG disks and identification

Build the two diagnostic carriers and follow the gate in
[M192](../tasks/M192_z80diag.md): N88-V2 with LSX on VA, VA2 and MA,
V3 with MS-DOS on VA and VA2. Preserve identification and read back
result files.

### A2. Main-CPU records

ZEXALL (file-output form) and the existing probe programs, rebuilt for
the shim, on:

| Role | Cells | New? |
|---|---|---|
| MA main | V2 at 4 MHz in full; the probes again at 8 MHz and in V1S, V1H | new |
| VA main, V1/V2 start | V2 H in full; probes in the other three cells | new |
| VA main, `BRKEM` from V3 | in full, MS-DOS carrier | new |
| VA2 main, V1/V2 start | V2 H in full; probes elsewhere | new entry path |
| VA2 main, `BRKEM` from V3 | in full, MS-DOS carrier | M101/M102/M103a taken again with the free instrument; the earlier files are the cross-check |

The VA2 by `BRKEM` comes first: its new files must equal the M101/M102
ones, which validates the shim and the program builds on the one path
that has a record. Then the VA2 from a V1/V2 start: a difference from the
`BRKEM` files is either a fault of the monitor or a real effect of the
entry, and is reduced until it is known which. Only then the VA and the
MA. Each entry keeps its own expected table until the two are shown
equal; `CALLN`-dependent probes (ALTPRB, the undefined-ED reads of the
native vector page) are compared with their native-side inputs recorded.

The probes repeated across cells show whether mode or clock changes any
flag result (expected: none; M140 found none for the FDD unit). No vaeg
change in this milestone. Output: raw files, manifests, and a per-group
comparison of each role with the stock CRCs, with the present vaeg role,
and with each other. Every difference gets an identifier and one of
`core`, `adapter`, `test-environment`, `machine-variant`, `open`.

### A3. Main-CPU corrections

For each A2 difference: reduce it to a probe with full input and output
state (as DAADUMP did for group 13), write the rule, add the failing
check, then change the layer it belongs to.

- First, with no change of behaviour, rename the flag profile `kZilog` to
  `kUpd780`: it implements SCF/CCF X/Y from A only, the uPD780C-1 rule
  that M140 fixed on the VA2's FDD-unit CPU, not the Zilog rule
  (maintainer, 2026-12-09).
- Profiles by part (maintainer decision, 2026-12-09): where the
  uPD780C-1 and the uPD70008 behave differently, vaeg distinguishes
  them. The FDD-unit CPU of every model is uPD780C-1; the main CPU is
  uPD780C-1 on the PC-8001 to the mkIIMR and uPD70008 on the FH, MH and
  later; the VA, VA2 and VA3 main CPU is the uPD9002 in its
  uPD70008-compatible mode, a profile of its own (`kUpd9002`).
- MA main: if it differs from `kUpd780`, a new `kUpd70008` profile
  selected by the non-VA main role for the FH and later models; that
  role then stops sharing the FDD unit's configuration function, and the
  PC-8001 to mkIIMR models keep `kUpd780`.
- VA against VA2: if they differ, the uPD70008 role takes the model as a
  parameter.
- Expected tables: `tests/z80_compat/<role>_zexall_expected.txt` and
  probe lists per role, as M108 set up.
- Ledger entry for each guest-visible correction.
- M212 (numbered M200 until 2026-12-28): conditional costs of the uPD70008 role (found by reading the source,
  2026-12-07; no machine timing involved). `cpu/upd9002_upd70008.cpp`
  decides "taken" after execution by comparing the new PC with
  `pc + length`, so a taken transfer whose target is the next address is
  charged as not taken: `JR cc,+0`, `DJNZ +0` with B not reaching zero,
  `JP cc`/`CALL cc` to the next address, `RET cc` returning there.
  First a regression test that runs the same bytes with the condition
  true and false and fails on the taken cases; then decide the condition
  before execution (cc against F, `DJNZ` by B) instead of from the PC.
  The cost values stay as they are; their check on the machines is B1.
  The non-VA main CPU and the FDD-unit CPU take their costs from the
  core and are not affected.
- uPD9002 mode flag after a BRKEM session (M192, 2026-12-13; a
  diagnostic COM under MS-DOS 4.0 in V3 on the VA2). After BRKEM and
  RETEM, a native `POPF` of a word with bit 15 clear entered compatible
  mode, while the same sequence with bit 15 set did not; a reset clears
  the state. vaeg keeps MD protected after RETEM (M159: "POPF behavior is
  unchanged"), so the same program keeps running there. First a guest
  test of BRKEM/RETEM followed by `POPF 0245h` and `POPF 8245h`; then
  model the write enable as left set by RETEM. Whether IRET, a second
  BRKEM or anything short of a reset changes it, and whether the original
  VA behaves the same, are still open and need further probes.

Gate: every recorded group and probe of each role reproduced by vaeg's
production configuration of that role, or listed as open with its
evidence; the other roles' checks unchanged.

### A4. FDD-unit CPU

- Move the M140 loader and programs (FDCZEX, FDCPRB, history probes) from
  CP/M to Z80DIAG, and take the VA and VA2 records again with it; the M140
  logs are the cross-check.
- MA: read the unit's command set first (it is a different firmware; the
  M140 tools are for the VA/VA2 monitor family only). The PC-80S31 notes
  of section 2a describe a user RAM area (6000h-7EFFh) and commands that
  set and read the unit CPU's registers and place a breakpoint, `[DOC]`;
  which of them the MA's 2HD unit has is checked on the machine. If store
  and execute exist, run the same programs; if not, the MA's unit is
  recorded `BLOCKED` with the reason.
- Original VA: the open SCF/CCF difference, with probes that control the
  preceding instruction (the Q hypothesis) and the address.
- Vendor the explicit NEC selector (the M140 upstream candidate) once the
  rule is settled; select it per unit.

### A5. Beyond ZEX

What ZEX does not run, per role, each as a small probe with a recorded
result: IN/OUT flags (INPRB), R, EI delay, HALT, IM 0/1/2 and the
acknowledge, interrupts inside block repeats, RETI/RETN, BIT n,(HL)
bits 5 and 3 (MEMPTR). raxoft/z80test (MIT) is ported only if these
probes leave a question it answers; SingleStepTests/z80 is emulator
output and is not a reference here.

## 6. Phase B: bus waits

### B1. Time base and Z80TIME 3

- Z80TIME 2 moved onto both carriers with one row set: the VA and VA2
  are timed from a V1/V2 start in each of their four cells and by `BRKEM`
  from V3, and the two tables are compared row by row; with the instruction list widened from 46
  rows to cover each machine-cycle pattern (M1 count, memory reads and
  writes, I/O) with independent rows, so that the per-cycle unknowns can
  be separated; the row set is fixed before any fitting, with a held-out
  set of mixed sequences.
- Three time bases, compared with each other on every machine before any
  row is trusted: VRTC count, the sound chip's timer (not stretched by
  CPU waits), and the interval-timer interrupt where the mode has one.
  The frame length is programmed by the CRTC and differs between 15 and
  24 kHz, so VRTC alone is a ratio, not a clock.
- Each row is taken in three placements: whole frames, inside VRTC only,
  inside the display period only (started on the VRTC edge). This
  separates per-access waits from time lost to the display.
- Factors, one at a time from a baseline: text on/off, DMA on/off,
  graphics on/off, GVRAM selected or not, code and data in main RAM, text
  RAM window, extended RAM, 15/24 kHz, mode, clock.
- The MA's setup menu has a memory-wait item (on or off) beside the
  start mode, the text format and the built-in FDD interface. It is a
  factor of its own: every MA row is taken with it on and with it off,
  and every MA table and reference value names the setting. Whether a
  port shows the setting is not known; IDENT taken with each setting
  answers that, and until then the setting is noted by hand.
- Per row: at least five repeats, raw counts kept, spread reported.

Gate: the raw tables for the MA (six cells, each with the memory wait on
and off) and the VA and VA2 (four
cells each from a V1/V2 start, and `BRKEM` from V3), published, with the clock of each cell established from two time
bases. No model yet.

### B2. MA model

Fit integer waits per cycle type and region where the data support them,
and time shares where they do not; state which. Implement in the non-VA
bus-wait path (`BusWaitsApply`, `io/n80_crtc.c`), replacing for the
MA-class models the M180 shares that were not fitted to measurements, and adding the
8 MHz waits that H lacks today. The setting itself (which models have
it, whether the guest can read it, a per-model on/off setting with no
timing effect) is M198's, outside this plan; the measurements and the
wait values stay here. The model carries the memory-wait
setting of B1 as a setting of the machine; which of the two the M180
shares stand for is settled by the tables. Gate: fitted rows and held-out rows
within the larger of 2 % and the measured spread, per cell; the sound
checks of M180/M181 still pass or their change is explained to the
maintainer.

### B3. VA and VA2 in V1/V2

Extend the M135 cost table with the new rows and with region costs (text
RAM, GVRAM, ROM, I/O); tighten the gate from 10 % toward the B2 criterion
where the spread allows, per model.

### B4. FDD-unit CPU speed

Clock and per-class times of the unit's CPU from programs run in its RAM,
counted by the main CPU against the B1 time bases with the transfer cost
calibrated out (row K of `demos/fdd-subsystem` is the precedent);
main-to-unit handshake latency per main-CPU cell. Then the unit's clock
and wait in `io/subsystem.cpp`.

### B5. Models that are not measured

Write down, per model (PC-8001, mkII, mkIISR, the PC-8801 models before
the MA), which measured cell its waits are taken from and why (CPU
behaviour from the FDD-unit uPD780C-1 for the models up to the mkIIMR,
from the MA for the FH and MH, section 2a), mark the
result `[INFERRED]`, and keep the M180 reference tuning where it is the
only evidence for the plain PC-8801. No hardware claim is made for them.

## 7. Evidence and publication

- Raw result files, exactly as returned, with a SHA-256 manifest and a
  short README naming program hashes, disk hash, machine, mode, clock and
  date, under `z80-measurement/results/` (section 9), in the form M101
  used. Photographs stay outside Git unless the maintainer adds them.
- Derived tables and fits are regenerated by a script in the tree from
  those raw files; nothing derived is edited by hand.
- Status words: `PASS`, `FAIL`, `BLOCKED`, `NOT_RUN`; coverage `full` or
  `reduced` with the reason. Unknown is written as unknown, never as 0.
- Labels in text: `[MEASURED]`, `[CODE]`, `[INFERRED]`, `[UNKNOWN]`.
- A machine's marking, board revision or oscillator value is recorded
  only when the maintainer has read it off the machine.

## 8. Order

A1, then A2. A3 and B1 can follow in either order (B1 needs only A1).
A4 after A1; B2 and B3 after B1; B4 after A4; A5 and B5 last.

## 9. Layout

Decided by the maintainer on 2026-12-06 (the directory name, raw `.d88`
images, existing sources gathered later): the instrument, its images and its results live in one top-level directory,
so that it can be read, published or split off as a unit, and so that the
GPL aggregate of ADR-0015 Amendment 1 has one boundary.

```text
z80-measurement/
  README.md        what it is, how to write a disk, run it, return results
  LICENSES.md      which files are BSD-2-Clause, which programs are GPL
  build.py         builds every image from source, deterministically
  src/
    boot/          IPL and monitor of the self-booting disk
    dos/           Z80DIAG.COM, the BRKEM host for MS-DOS 4.0
    shim/          the CP/M shim shared by both carriers
    ident/         machine, mode and clock identification
    probes/        the project's own probes
    timing/        Z80TIME 3
    fdd/           loader and programs for the FDD-unit CPU
  images/
    z80diag-lsx.d88
    z80diag-msdos4.d88
    ALLOWED        the allow-list
    SHA256SUMS     the images and every stored file
    LISTING.md     each image's contents with source and licence
  results/
    <machine>/<entry>-<mode>-<clock>/<date>-<instrument version>/
      raw/         result files exactly as returned
      manifest.sha256
      README.md    image hash, commit, what was run, status
  analysis/        scripts that derive tables and fits from results/
  derived/         their output, regenerated, never edited
```

- Images are tracked as raw `.d88`, ready to write, by the exception in
  AGENTS.md for this directory only; `build.py --check` proves that each
  tracked image equals a fresh build.
- The instrument has a version, shown on its title line and therefore in
  every photograph, and written into every result. Only the current
  images are tracked; an older one is rebuilt from its commit, and
  results name the image hash they were taken with.
- A returned disk is not tracked whole: its result files are extracted
  into `raw/` and the returned image's hash is recorded.
- Upstream ZEX stays in `external/zex/` and its patches in
  `external/zex/patches/` (vendored code keeps its place); `build.py`
  assembles from there.
- Existing sources are not moved in the first milestones. Programs that
  already exist (`tools/cpmva/zex/*.asm`, `tools/hardware/upd780/`,
  `demos/z80-timing/`) keep serving the CP/MVA and MS-DOS paths and CI;
  the builder takes shared sources from where they are, and a later
  rename-only commit may gather them once the new instrument has replaced
  the old use.
- `tests/z80_compat/check_zex_archive.py` rejects disk images in
  archives today. The milestone that adds the first image changes it for
  this exception (maintainer, 2026-12-06): source mode accepts the
  recorded images at `z80-measurement/images/` by path and hash, release
  mode stays as it is, with the negative tests of ADR-0015 Amendment 1.
- Expected tables used by CTest stay in `tests/z80_compat/`, generated
  from `results/` by a script in `analysis/`; models and methods stay in
  `docs/modernization/`, tasks in `docs/agents/tasks/`.

## 10. Decisions for the maintainer

- **D1. ZEX on a distributed disk: decided (2026-12-06).** ADR-0015
  Amendment 1 allows the assembled exercisers on the free diagnostic
  disks as a separate GPL aggregate with their source in the tree, never
  inside a vaeg executable package.
- **D2. Licence of published measurement data: decided (2026-12-06).**
  CC0-1.0 for the result files under `z80-measurement/results/` and the
  tables derived from them. Sources keep BSD-2-Clause, the ZEX programs
  their GPL.
- **D3. Gate tolerance for waits** (section 6: 2 % or the spread).
- **D4. Whether A2 repeats full ZEXALL in every cell** or once per role
  with probes elsewhere (recommended: once per role).
- **D5. Whether the plain PC-8801 tuning of M180 is kept** when the MA's
  V1S measurement disagrees with it (recommended: keep for the plain
  model, use the measurement for the MA).
- **Licence notice on the images: decided (2026-12-06)**, following M140: the ZEX
  sources say GPL version 2 or later, the bundled `external/zex/LICENSE.txt`
  is the version 3 text, and the M140 diagnostic build already selects
  version 3 (`external/zex/provenance.txt`). The images do the same: the
  notice quotes the source notices and distributes under version 3 with
  that text on the disk.
