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

# 88VA Eternal Grafx Rel.20261226 (M209)

Changes since Rel.20261206, through the explicitly accepted M209 scope.
This is not a claim that all outstanding emulator issues are resolved.

## Downloads

| Platform | Package |
| --- | --- |
| Windows x64 | `vaeg-20261226-m209-windows-x64.zip` |
| Linux x86_64 | `vaeg-20261226-m209-linux-x86_64.tar.gz` |
| macOS arm64 | `vaeg-20261226-m209-macos-arm64.tar.gz` |

Each package holds the `vaeg` executable (`vaeg.exe` on Windows), these
notes, the PC-88VA guest programs `HOSTFAT.SYS`, `SQEMM98.SYS` and
`HOSTDRV.COM`, the licence notices and the recording source materials.
Public builds enable recording; Linux public builds do not include MP4
compression. ROMs are not included. The Web version is at
<https://nakatamaho.github.io/vaeg/>.

## Highlights

- **V1/V2 speed closer to the machines.** Memory, display and I/O waits in
  the V1/V2 modes of the PC-8801mkII, PC-8801MA, PC-88VA and PC-88VA2 now
  come from timing loops measured on those four machines.
  - Programs run a little slower than in Rel.20261206 in many cases, and
    CPU-timed beeps and music change in length and pitch accordingly.
  - Text display now takes time from the CPU only while the screen is being
    drawn, so a tone made by the CPU can waver on the PC-8801mkII and in V1S
    on the PC-8801MA, as on the machines.
  - The PC-8801MA setup item メモリーウエイト (模擬 > 詳細設定) and the
    PC-8801mkII switch SW1-7 now change the speed at the next reset.
    `--n88-memory-wait on|off` and `--mkii-sw1-7 on|off` set them for one
    session.
  - The values are provisional. In the first series of measured loops the
    largest remaining difference is 3.5 % on the PC-88VA and 5.3 % on the
    PC-88VA2. Other models keep their earlier estimates. V3 speed is
    unchanged.
- **Keys are no longer dropped in V1/V2.** Short key presses, symbols typed
  on a US keyboard, Roman-Kana input and pasted text are held until the
  machine has read them, up to a short limit. A long press still stops when the key is released.
- **DIP switches and jumpers for the PC-8001mkII to PC-8801mkIIMR and the
  PC-88VA.** The model's submenu under 模擬 > 起動 has ディップスイッチ, which
  lists them with their factory positions. Switches that vaeg does not emulate are shown but
  cannot be changed.
- **Printing to PDF.** Printer > PDF に印刷… writes the output of a guest
  that prints to an NEC PC-PR201 as PDF pages (A4 or 15x11-inch continuous paper).
  Command line: `--printer-pdf PATH`, `--printer-paper a4|c15`.
- **Archives with three or more disks.** FDD1 ディスク and FDD2 ディスク list
  every disk image of an opened archive, so any of them can be put in a
  drive. 2TD1 and 2TD2 open archives too, and dropped images go to an FDD or
  2TD drive according to their content.

## PC-8801 modes, display and CPU

- The start menu and the status display name the modes of each model as the
  machine does (V1S, V1H, V2 (8MHz) and so on). `--n88-mode v2|v1h|v1s` boots
  in a chosen mode.
- The PC-8801mkIISR, TR, FR and MR have V1H, and their V2 runs at high speed.
- A PC-8801 in V1S no longer has high-speed text RAM, and text in main RAM no
  longer disappears after a blank frame.
- Colour graphics no longer appear twice vertically when a program leaves
  the 200-line bit clear, on the PC-8801 models and in V1/V2 on the VA.
- Monochrome text and its attributes are drawn as on the machines, on the
  PC-8801 models and in V1/V2 on the VA.
- Ports 31h, 32h, 40h and 6Eh return the machine's values on more models.
- SCF and CCF set flag bits 5 and 3 as measured on the PC-8801mkII and
  PC-8801MA. ZEXALL therefore reports the same `<daa,cpl,scf,ccf>` mismatch
  on the FH and later models as a real PC-8801MA.

## Sound, disk and tape

- Sound made through port 40h (`CMD SING`, game sound) no longer has
  intermittent clicks.
- Disk reads that end exactly at a sector boundary finish normally instead
  of reporting an error, as `DIR` in LSX-Dodgers did at 4 MHz.
- Cassette images (T88) that stopped with an error or restarted the machine
  part-way now load at normal speed, including after a reset.
- State slots are named after the medium the machine was booted from: the
  first floppy, 2TD, hard disk or tape that the guest reads.

## Test programs and demos

- Z80DIAG (`z80-measurement/`) builds free diagnostic disks that identify the
  CPU and run ZEXDOC and ZEXALL, for LSX-Dodgers and MS-DOS 4.0.
- `tools/hardware/waitprb/` holds the wait-measurement disks behind the new
  timing, and `tools/hardware/scfprb/` the SCF/CCF test.
- `demos/tsp-wide` shows how the TSP breaks up with a 96-byte-wide sprite.

## Known issues and checks not run

- At 4 MHz, lines with many symbols typed continuously at eight or more
  characters per second can lag or lose characters.
- `CMD SOUND` in V2 on the PC-88VA is silent. This does not come from the
  new timing and will be handled separately.
- Fast tape loading can miss the end of a BASIC program. Use normal speed.
- The setup screen that later PC-8801 models open with the PC key is not
  emulated.
- N88-BASIC (VA) in V2H can report "Bad allocation table" for `FILES`; V2S
  is not affected (issue #94).
- On the VA2 model, the number of TVRAM writes in vertical blanking is still
  too large (issue #75).
- States are not portable between Windows and Linux builds (issue #76).
- Speed-text OCR and the approval of the visual layout references were
  deferred; macOS Cocoa, physical-GPU and HiDPI desktop checks were not run.

See the [permanent correctness ledger](docs/modernization/bug-fixes.md) for
every fix. Private ROMs, system media, states, captures and personal
codec-enabled binaries are not included in the release or on the Web page.
