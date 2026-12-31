<!--
Copyright (c) 2027 Nakata Maho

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

# 88VA Eternal Grafx Rel.20270101 (M215)

Changes since Rel.20261227: an English GUI (PR #101), 14-byte MINIX names
for HOSTDRV (PR #102) and the accepted milestones M194, M199, M200, M212,
M213 and M215. This is not a claim that all outstanding emulator issues are
resolved.

## Downloads

| Platform | Package |
| --- | --- |
| Windows x64 | `vaeg-20270101-m215-windows-x64.zip` |
| Linux x86_64 | `vaeg-20270101-m215-linux-x86_64.tar.gz` |
| macOS arm64 | `vaeg-20270101-m215-macos-arm64.tar.gz` |

Each package holds the `vaeg` executable (`vaeg.exe` on Windows), these
notes, the PC-88VA guest programs `HOSTFAT.SYS`, `SQEMM98.SYS` and
`HOSTDRV.COM`, the licence notices and the recording source materials.
Public builds enable recording; Linux public builds do not include MP4
compression. ROMs are not included. The Web version is at
<https://nakatamaho.github.io/vaeg/>.

## English GUI

- **The menus, dialogs, status bar and messages can be shown in English**
  (PR #101, by S0urceror). Choose 情報 > 言語 / Language > English. The
  choice is saved; Japanese stays the default.

## Window

- The window follows the guest's line count: with 224 or 240 lines it grows
  instead of shrinking the picture, and it returns to its size afterwards.
  It does not change in full screen, when maximized, while the displayed
  picture is being recorded, or when it would not fit the display.

## PC-8801 and PC-8001 speed and sound

- **PC-8801mkIISR to MR in V1S:** slower while text is displayed, faster
  while it is stopped. V1H and V2 are unchanged.
- **PC-8001mkIISR:** about 15% faster, so sound made with CPU loops is
  higher.
- **PC-8801FH, MH, FA, FE, MA2 and PC-98DO:** they now have the PC-8801MA's
  memory waits, so they are slower at 8 MHz. The FE2 and MC keep running
  without waits in 8MHzH.
- One machine-code program runs within 1% of its published times on all the
  PC-8801 and PC-8001 models compared. The machines named above were not
  measured for vaeg; their waits are inferred from those times and from the
  PC-8801MA.

## PC-8801 text display

- Text attributes follow the CRTC's monochrome or colour attribute mode, and
  attribute columns that are out of order or repeated are placed as on the
  machines (issue #95).
- Screens of 32 and 50 rows at 24 kHz are shown whole.
- A text DMA block that holds two screens, used to alternate colours, shows
  both.

## PC-88VA in V1/V2 mode

- Monochrome graphics no longer turn black when the text display is stopped,
  and a text screen from F000h keeps its first row.
- Delay loops that branch to the next instruction (`JR NZ,+0`, `DJNZ +0`)
  take the right time.

## HOSTDRV

- `--hostdrv-minix` gives a matching guest driver names of up to 14 bytes, as
  MINIX uses. `--hostdrv-remount` is new as well. MS-DOS use is unchanged.

## Other changes

- The 8087 is called i8087 in the sources and in new state files. Older state
  files still load.

## Known issues and checks not run

- In English, menus at the right end of the menu bar can be cut off when the
  window is narrow for the GUI scale, for example 960 pixels at 200%. In
  Japanese this affects fewer menus. A wider window shows them.
- The opened menus and dialogs in English were not covered by the automated
  screen tests.
- `--hostdrv-minix` was not checked with a MINIX guest in its final form, nor
  on Windows.
- The demo and media rebuild and the automated screen tests ran for the
  English GUI ([report](docs/agents/reports/pr101_integration_qa.md)), but
  not for PR #102 and M215.
- The PC-88VA runs one published benchmark in V2 about 13% too fast (issue
  #103).
- GLASS, NEON3 and NEON4 do not run on the original PC-88VA model under
  PC-Engine 1.0; under MS-DOS 4.0 they do (issue #36).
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

See the [permanent correctness ledger](docs/modernization/bug-fixes.md) for
every fix, and the [Rel.20261227 notes](CHANGES.20261227.md) for the previous
release. Private ROMs, system media, states, captures and personal
codec-enabled binaries are not included in the release or on the Web page.
