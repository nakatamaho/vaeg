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
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# 88VA Eternal Grafx Rel.20261227 (M211)

Changes since Rel.20261226: the accepted milestones M210 and M211.
This is not a claim that all outstanding emulator issues are resolved.

## Downloads

| Platform | Package |
| --- | --- |
| Windows x64 | `vaeg-20261227-m211-windows-x64.zip` |
| Linux x86_64 | `vaeg-20261227-m211-linux-x86_64.tar.gz` |
| macOS arm64 | `vaeg-20261227-m211-macos-arm64.tar.gz` |

Each package holds the `vaeg` executable (`vaeg.exe` on Windows), these
notes, the PC-88VA guest programs `HOSTFAT.SYS`, `SQEMM98.SYS` and
`HOSTDRV.COM`, the licence notices and the recording source materials.
Public builds enable recording; Linux public builds do not include MP4
compression. ROMs are not included. The Web version is at
<https://nakatamaho.github.io/vaeg/>.

## PC-8001 and PC-8801 speed and sound

- **The PC-8001, PC-8001mkII and PC-8001mkIISR, and the original PC-8801 at
  4 MHz, now use the waits measured on the PC-8801mkII.** The PC-8001 and
  the original PC-8801 ran too fast, and sound that games make with CPU
  loops was too high and too clean.
- **Text display takes the right time from the CPU at 15 kHz and with 20
  rows.** The earlier value fitted only a 24 kHz monitor with 25 rows. This
  also changes the PC-8801mkII and the PC-8801MA in S mode (4 MHz).
- The same game therefore sounds lower on a 15 kHz monitor than on a 24 kHz
  monitor, because the text display stops the CPU for a larger share of the
  time.
- No PC-8001 family machine or original PC-8801 was measured. Their values
  are inferred from the PC-8801mkII and from published PC-8801FH
  measurements.

## PC-88VA graphics

- **Broken text in a PC-88VA game is fixed** (issue #99, found by ume-3).
  When the SGP expands a 1-bpp picture to colours with TP=1, it takes the old
  destination as zero, as measured on a PC-88VA and a PC-88VA2. Glyphs drawn
  this way came out as checkered blocks. The reporter
  confirmed that the game now shows its text correctly.
- SGP LINE with TP=1 now draws colour 0, as on the machines.

## State menu

- 状態 has クイックセーブ and クイックロード next to each other; quick load
  returns to the newest quick save, whatever F12 is assigned to.
- 状態 > クイックロードの一覧 lists the five quick saves and can return to the
  state before the last quick load.
- 状態 > ファイルから読み込み closes its window once a state is loaded, and
  stays open if loading fails.

## Test programs

- `tools/hardware/sgprop/` holds the SGP programs behind the graphics fix.

## Known issues and checks not run

- The full demo and media rebuild and the automated screen tests were not
  run for M210 and M211.
- At 4 MHz, lines with many symbols typed continuously at eight or more
  characters per second can lag or lose characters.
- `CMD SOUND` in V2 on the PC-88VA is silent.
- Fast tape loading can miss the end of a BASIC program. Use normal speed.
- The setup screen that later PC-8801 models open with the PC key is not
  emulated.
- N88-BASIC (VA) in V2H can report "Bad allocation table" for `FILES`; V2S
  is not affected (issue #94).
- On the VA2 model, the number of TVRAM writes in vertical blanking is still
  too large (issue #75).
- States are not portable between Windows and Linux builds (issue #76).

See the [permanent correctness ledger](docs/modernization/bug-fixes.md) for
every fix, and the [Rel.20261226 notes](CHANGES.20261226.md) for the larger
changes of the previous release. Private ROMs, system media, states, captures
and personal codec-enabled binaries are not included in the release or on the
Web page.
