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

# M203 — LSX-Dodgers in V1 on the PC-8801MA, PC-88VA and PC-88VA2

Status: **IN PROGRESS; G203 human gate PENDING.**
Branch: `milestone/m203-lsx-v1` (from origin/main `62a2e693`); commit prefix
`M203:`.
Follows [M192](M192_z80diag.md) (G192 passed) and
[issue #95](https://github.com/nakatamaho/vaeg/issues/95).

## Request (maintainer, 2026-12-14)

- Patch the Z80DIAG LSX carrier so that LSX-Dodgers 1.64 boots and runs
  in V1S and V1H on the PC-8801MA, and in V1S, V1H and V2 on the PC-88VA
  and PC-88VA2, with readable text from boot on the VA and VA2 (the
  system's own `OUT 30h,03h` makes the VA and VA2 draw every cell as a red
  semigraphic pattern until AUTOEXEC selects colour).
- Make vaeg reproduce what the machines do with the stock system:
  it stops before its banner in V1S on the PC-8801MA (G192), and the VA
  and VA2 decode V1/V2 text attributes as monochrome when port 30h bit 1
  is set (issue #95).

## Known facts

- The system's INIT (pinned `LD88.BIN`) clears port 32h bit 4 (TMODE),
  writes the blank screen at F3C8h and copies 2F0h bytes of console code
  to F000h, all in the high-speed text RAM window, then sets TMODE and
  keeps its own data in main RAM up to FFFFh. The CRTC's DMA reads F3C8h.
- vaeg maps the high-speed text RAM at F000h-FFFFh with TMODE clear in
  every V1/V2 mode, H and S, on every model (`n88_tvram_selected()`,
  M131 evidence on the VA), and the independent uPD3301 route of the
  8801 family reads F000h and above from it.
- Hypothesis, to be measured: the PC-8801MA has no high-speed text RAM in
  V1S (F000h-FFFFh is main RAM whatever TMODE says, and the text DMA reads
  main RAM), so INIT's console code and screen overwrite the system.

## Plan

| Stage | Content |
|---|---|
| P1 | Hardware probe (`TVPROBE`, autorun from a copy of the N88-BASIC system disk): ports 31h, 32h, 40h, 6Eh; whether the TMODE=0 and TMODE=1 views of F100h and F417h are distinct RAM; which view the text display shows. MA V1S, V1H, V2; VA and VA2 V1S, V1H, V2. |
| P2 | vaeg, 8801 family: high-speed text RAM per the probe (CPU window and text DMA); stock LSX stops in V1S on the MA model; synthetic regression. |
| P3 | vaeg, VA and VA2 V1/V2: attributes decoded as monochrome while port 30h bit 1 is set (issue #95); synthetic regression. |
| P4 | Carrier: INIT selects colour on port 30h (and WK30); in V1S without high-speed RAM the console works from main RAM; stock bytes stay pinned; guest tests. |
| P5 | Rebuilt image, listing, hashes; gate build. |

A `--n88-mode v2|v1h|v1s` option (session only) selects the BASIC mode
of the VA or of the `--extra-machine` model for automated runs.

## Gate

G203 (human): on the PC-8801MA the patched carrier boots and completes
ZEXALL/ZEXDOC in V1S at 4 and 8 MHz and in V1H; on the PC-88VA and
PC-88VA2 it boots with readable text in V1S, V1H and V2 and completes
ZEXALL/ZEXDOC; vaeg stops stock LSX in V1S on the MA model and draws its
screen as semigraphics on the VA and VA2 models; standard gate.

## Record

### 2026-12-14

- G192's notes stand: stock LSX stops before its banner in V1S on the
  PC-8801MA. Issue #95's statement that the MA showed the banner in V1S is
  set aside (maintainer, 2026-12-14).
- The upstream listing `88.LST` (tablacus/LSX-Dodgers `676336b1`, release
  1.64) matches the pinned `LD88.BIN` byte for byte. INIT copies the
  console code (AT_VRAM, 2F0h bytes assembled for F000h) to the high-speed
  RAM and clears the screen at F3C8h there; main RAM F000h-F6F8h holds
  system code, FATBF F700h, DTBUF FD00h and the key buffer, so with one RAM
  both are destroyed.
- P2 (provisional, before the probe): with no high-speed RAM at S on the
  8801 family, vaeg stops stock LSX on the MA in V1S and boots it in V1H
  and V2; the VA and VA2 boot it in every mode.
- Two vaeg defects found on the way (bug-fix ledger): the blank-frame sleep
  stopped 8801 main-RAM text, and the command line could not boot V1.
- P4: `src/lsx/v1s.asm` in INIT's zero padding; the builder places it and
  relocates the console code, checking every replaced byte. In vaeg the
  patched carrier shows its banner and menu on the MA, VA and VA2 in V1S,
  V1H and V2.
- The boot stack: START sets SP to D107h and INIT, the CCP and AUTOEXEC run
  on it until a program is started with SP from (0006h). A dump from
  AUTOEXEC showed the 32 bytes below D100h overwritten when the console
  code sat at CE10h-D0FFh, and the lowest written byte at D0D3h once it
  moved to CD10h-CFFFh; the builder keeps it below D000h.
- Moving the stack instead (to the new TPA end, in INIT's first call)
  works with high-speed RAM, but on the MA in V1S the search for
  AUTOEXEC then fails in vaeg: the FDD subsystem returns a 0-sector result
  to the same commands. Not explained; set aside with that design.
- vaeg TVPROBE (provisional model): MA V1S `88 F9 FF C0 20 20 54 4D 00 00
  54 4D`, display `M`; MA V2 `A9 79 7F C0 00 20 00 54 00 00 00 54`, `T`;
  VA2 V1S `88 F9 FF C0 00 20 00 54 00 00 00 54`, `T`. The hardware
  probe is pending; the disks autorun it from copies of the N88-BASIC
  system disks (ID sector text `RUN"TVPRB"`).

### 2026-12-15

- Hardware, PC-8801MA in V1S (switch checked with N88-BASIC `IN 32h` = 98h
  before each run): F000h-FFFFh is one RAM whatever port 32h bit 4 says
  (write probe `22 22 44 44 55 66`, V1H `11 22 33 44 33 55`); the
  display shows main RAM. The 2026-12-14 TVPROBE, FETCH and carrier runs
  read as V1S were most likely made at H. This confirms P2's model.
- IN 31h on the MA reads F9h in V1H and B9h in V1S (bit 6 = H); N88-BASIC
  sets port 32h to 98h (S) or 88h (H) from it (ROM 3BF2h). vaeg now
  clears bit 6 at S on the PC-8801 family and leaves the VA readback
  unchanged (M131); vaeg TVPROBE on the MA in V1S now starts `98 B9`.
- Unresolved: with the carrier's colour setup (30h=01h, CRTC 53h,
  attribute E8h) the MA in V1S stays black after a disk boot, although
  LSX runs and its screen is intact in RAM (memory dump after reset).
  The same setup is readable when started from N88-BASIC, and adding the
  palette, port 52h/53h and BASIC's 31h value to INIT changed nothing.
  The carrier therefore selects monochrome (30h=03h, CRTC 13h, attribute
  00h) when INIT finds no high-speed RAM, and colour otherwise; AUTOEXEC
  no longer writes port 30h. Readable on the MA in V1S (maintainer).
- The patched carrier also boots on the PC-8801mkII at 4 MHz, with
  readable monochrome text (maintainer, 2026-12-15; V1S, no high-speed
  RAM); ZEXALL/ZEXDOC were not run there. Other mkII/SR-family models are
  not tested.
- vaeg FDC defect (bug-fix ledger): a read sector moved to the next
  sector one byte time after its last data byte, so a terminal count from
  a slower subsystem CPU was ignored and LSX's multi-sector read of its
  own code ended with No Data on the MA at 4 MHz. The FDC now waits for
  the sector's CRC (2 byte times) first; selftest
  `selftest_fdc_read_tc_after_sector`.
- Pending: ZEXALL/ZEXDOC to the end on the MA in V1S at 4 and 8 MHz and in
  V1H; readable text on the VA and VA2 in V1S, V1H and V2; vaeg's 40h/6Eh
  identification values and E6C2h; the MA V1S clock (vaeg halves it);
  issue #95 regression.
- Maintainer decisions (2026-12-15): on the VA and VA2, ZEXALL/ZEXDOC run
  to the end in each of V1S, V1H and V2; both pre-merge integration
  campaigns (media/demo regression and presenter/screen automation) are
  requested, since the FDC change affects every disk.
- Both integration campaigns ran on `129c7001`
  ([report](../reports/m203_integration_qa.md)): demo media closure 9/9,
  drawing 34/34, MANDEL, SGP boot and utility boots 4/4 PASS; runtime-speed
  capture 10/10; layout 32/32 APPROVAL_REQUIRED after load-related capture
  failures. The runtime-speed OCR and the comparison against approved
  references were deferred by the maintainer (NOT_RUN, not PASS).
- At the maintainer's request the media/demo campaign now also rebuilds the
  Z80DIAG carriers and compares them with the committed images (AGENTS.md);
  done for `129c7001`, both match. CMake target `z80diag_lsx` builds the
  LSX carrier into the build directory.

### 2026-12-16 to 2026-12-19

- Hardware, carrier with self-recording (records 7 and 8): on the
  PC-8801MA ZEXALL/ZEXDOC completed in V1S at 4 and 8 MHz, V1H at 4 and
  8 MHz and V2 at 8 MHz, ZEXALL 66/67 (`<daa,cpl,scf,ccf>` only) and
  ZEXDOC 67/67; on the PC-8801mkII 67/67 and 67/67; on the PC-88VA and
  PC-88VA2 in V1S, V1H and V2 35/67 and 55/67, the same output on both.
  The VA's V1H run (loop count equal to the VA2's V1H) shows that its
  earlier two runs were at S.
- MA `<daa,cpl,scf,ccf>`: CRC c4ab71f0 at 8 MHz and, in the last 4 MHz
  run, also at 4 MHz (earlier 4 MHz runs varied). Offline, SCF/CCF taking
  F bits 5/3 from F (or F AND A) reproduces c4ab71f0. Out of M203; next
  milestone (maintainer, 2026-12-19).
- vaeg, from these runs: the FH and later clock switch is separate from
  V1H/V1S; port reads (6Eh on the MA, 31h/32h on the mkII, 40h bit 0) match
  the machines; a PC-8801 model started with the PC key held no longer
  enters V3.
- Attributes with port 30h bit 1 set, from an attribute probe (22
  attributes) on the VA, VA2 and MA (V1H) (bug-fix ledger):
  - VA and VA2: bit 7 semigraphics; bit 3 set, a colour from bit 5 (red)
    and bit 4 (blue), no green; bit 3 clear, decorations. Stock
    LSX-Dodgers' `E8h` gives the red semigraphics of issue #95.
  - MA: bit 3 set ignored; bit 3 clear, decorations with bit 7
    semigraphics; white; the state continues from the previous frame.
  vaeg's probe screens match the machines row for row.
- Issue #97: on the mkII and the MA in V1S the stock boot loader reads
  the FAT to F800h and code to FD00h, inside N88-BASIC's text screen, and
  the machines show it as white garbled text, bars and semigraphics for a
  few seconds. vaeg shows the same with the memory switch at D3h (25 rows);
  its default DBh gives 20 rows.
- Stock LSX-Dodgers in vaeg: stops on the MA in V1S at 4 and 8 MHz (black
  screen), boots in V1H and V2; red semigraphics in every cell on the VA
  and VA2. Open: vaeg also shows the loader's memory in V1H on the MA
  (written to the high-speed RAM); not observed on the machine yet.
- Scope (maintainer, 2026-12-19): M203 also covers a pull request to
  upstream LSX-Dodgers for V1S (no high-speed RAM) and the VA/VA2
  (port 30h); the integration campaigns ran on `129c7001`, before the
  text and port changes, and are to be repeated before merge.

### 2026-12-20: upstream patch checked on the machines

The LSX-Dodgers v1.66 source patch (fast-RAM detection; text at C158h and
TPA end C155h without fast RAM; console code at CD10h; port 30h colour with
fast RAM; GETL screen read-back without `OR 30H`; SP from (0006h) before
AUTOEXEC) boots and lists `DIR` in vaeg on the mkII, the MA in V1S 4/8 MHz,
V1H and V2, and the VA and VA2 in V1S, V1H and V2. On the machines the
maintainer saw the same on the MA in V1S and V1H, the mkII, the VA and the
VA2: white text, no red semigraphics. The mkII still shows garbage while
the boot loader runs; the loader has no source upstream and is outside the
PR. The upstream PR waits for the maintainer's consent to its wording.
Opened upstream as https://github.com/tablacus/LSX-Dodgers/pull/24
(2026-12-20, branch `pc8801-v1s-va`, commit a95bdb5, ASM sources only).

### 2026-12-20: G203 hardware check of the carrier

On the machines the carrier failed `DIR` with Error! in V1S on the MA and
MH (GETL read the command line back at H OR 30h) and showed `MODE V1H` on
the PC-8801 and mkII (IN 31h bit 6 reads 1 without a speed switch). Both
are fixed (30fe538f, 72e3daed): `DIR` works and the mode reads V1S in
vaeg on the mkII and the MA in V1S; V1H and V2 are unchanged. At
72e3daed `build.py --check` exits 0 and `--carrier all build` exits 0
(`z80diag-lsx.d88` a510d0909fab6d49…, `z80diag-msdos4.d88` unchanged);
the nine Z80DIAG, ZEX and LSX CTest cases pass.

Hardware recheck of the rebuilt carrier (e44c1584, maintainer): `DIR` lists
the files and `free` in V1S on the MA/MH, and the PC-8801 / mkII screen
shows `MODE V1S 4MHz`.

### 2026-12-20: G203

The maintainer passed G203 on build bbd44e5d. On the mkIISR the carrier
shows `HS RAM 01` in V2 and V1H on hardware. The maintainer also saw a
640x200 picture shown twice (top and bottom of 640x400) on the PC-88VA in
V1 standard and asked to carry it over. The branch did not yet have main's
M204/M206 colour 200-line fixes; after merging main, N88-BASIC graphics
(640x200, colour) appear once in V1S, V1H and V2 on the VA and VA2 in vaeg.
Whether the maintainer's case is fixed is still to be checked on the merged
build; if not, it is carried over.

Verification after merging main (e26ebfe9): the automatic 195-case run gives
the same verdicts as on bbd44e5d; the selftest passes; CTest passes except
vaeg_upd780_fdc_payloads (60 s limit) and vaeg_upd9002_trace_equivalence
(420 s limit), which timed out while other jobs kept the host at a load
of about 15 on 6 cores; the FDC probe produced the same clock count on main
and on the merge (52 and 77 s wall). vaeg_milestone_id_selftest failed on
main's M205 row naming G203 and passes after the wording fix.

After the merge the maintainer rechecked the PC-88VA V1-standard case on the
gate build 56c590c6: the 640x200 picture appears once. The item is closed.
