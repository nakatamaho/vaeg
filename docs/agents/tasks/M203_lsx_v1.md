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
