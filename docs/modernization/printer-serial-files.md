<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
-->

# VA printer and serial file backends

These SDL2 command-line options are session-only and work with scripted
runs. With no capture options there are no host device files.

| Option | Behavior |
| --- | --- |
| `--printer-out PATH` | Append raw printer bytes. |
| `--printer-pdf PATH` | Interpret the bytes as an NEC PC-PR201 and write the printed pages to a PDF file (M164; see below). |
| `--printer-paper a4\|c15` | Paper of the printer PDF: A4 portrait (default) or 15 x 11 inch continuous paper; overrides `PrinterPaper` for the session. |
| `--printer-busy-frames N` | Assert printer busy for the first N executed guest frames (default 0). Works without a capture file. |
| `--serial-in PATH` | Replay bytes from a seekable binary file of fixed length. |
| `--serial-out PATH` | Append raw serial transmit bytes. |

The PC-88VA Technical Manual, chapter 2, §2.2 (I/O port map), specifies
printer data at `0010h` and XPSTB/PBSY in bit 0 of `0040h`. Capture
samples the `0010h` latch on the falling edge of active-low XPSTB. PBSY
reads as 0 when ready and 1 when busy. Busy is a status input, not a
capture filter: a guest that strobes despite busy still produces a byte.
Capture includes any guest startup strobes. `--printer-out` stores the
bytes as they are; only `--printer-pdf` interprets them.

Either serial option attaches the backend. CTS, DSR and DCD are asserted;
there is no host flow control. Input arrives through the `0020h`/`0021h`
USART and its existing PIT-driven receive/interrupt path, at most one byte
per configured character interval. It waits while RX is disabled or the
receive register is unread, rather than simulating overruns. TX-enabled
writes are appended immediately; this is not bit-level or baud-paced TX.
A missing input or exhausted file supplies no bytes. A missing output
discards transmit bytes. Cassette routing still takes precedence when
selected. No PTY backend is implemented.

Capture writes are unbuffered and are not rolled back by resets or state
loads. Likewise, file position and the startup busy countdown are not
saved or rewound by guest reset/state load. Keep the input unchanged during
the run and use distinct paths, including via symlinks and hard links.
Open errors fail startup; read/write/close failures fail the session at
normal exit.

## Synthetic guest check

Assemble `tests/va_prnaux.asm` with `nasm -f bin -o PRNAUX.COM`, place it
on an MS-DOS 4.0 VA disk, and run it in V3 mode on each model. Supply an
input file containing exactly `VArx-0123456789` (no newline) and fresh
captures. Expect `PRNAUX PASS` on screen, the input pattern exactly in the
serial capture, and the byte sequence `00h` through `FFh` in the printer
capture after any startup bytes (measure those with a boot-only control).
The COM uses INT 89h raw output (AH=03h) and INT 8Ah timed receive and
character transmit; it is not an AUX DOS driver test.

Real hardware comparison and exact strobe timing: **NOT RUN**.

## PR notes: default-behavior audit

Compared with the pre-M163 branch base, with no printer or serial options:

- `0040h` bit 0 (PBSY) now reads 0 instead of 1. This is the intentional
  manual-backed ready/busy correction; see the [bug-fix ledger](bug-fixes.md#m163--va-printer-status-and-host-device-io).
- `--help` lists the new options. No host device files are opened by default.

Two unintended changes found in review were removed:

- The disconnected serial stub returns `F0h`. Using its DCD bit at `0040h`
  made bit 2 read as 1 and opened the stub on reads with the cassette
  deselected. Without a serial backend the read once again uses only the
  legacy cassette carrier expression. A selected cassette still takes
  precedence even when a serial file is attached.
- The `0040h` output latch is part of saved system-port state. Its reset
  value remains zero unless printer capture is attached, in which case XPSTB
  starts idle (1) to detect a first falling edge.

The remaining USART changes (RX polling and RXRDY, TX enable, async timing,
internal reset) are gated on attachment and preserve cassette routing. The
printer strobe has no output side effect without a capture file.

## PC-PR201 pages as PDF (M164)

`--printer-pdf PATH` feeds the same strobed bytes to a PC-PR201 command
interpreter ported from X88000 1.5.3 (`io/pr201.c`). Each page is drawn at
the printer's 160 dpi as one black-and-white image and appended to the PDF
as soon as the paper moves past it; the page in progress is finished when
vaeg exits. The paper is chosen when the job starts: A4 portrait cut sheets
(the default; each sheet is a 210 x 297 mm PDF page whose left edge is the
head's leftmost column, so the first 8.27 inches of each 13.6-inch line are on
the sheet, with the cut-sheet top and bottom margins) or 15 x 11 inch
continuous paper (15 x 11 inch pages). It is the `PrinterPaper` setting of
`vaeg.cfg` (0 = A4, 1 = continuous), set from the GUI's Printer -> 用紙, and
`--printer-paper` overrides it for a session. The GUI's Printer menu can also
start a job (PDF に印刷… (PC-PR201:160dpi)) and close it (PDF を閉じる); one job is open at a
time, and a paper change during a job applies to the next one. Characters are drawn with the bundled Noto Sans JP font
(OFL), stretched to the PR201's character cells: there are no Mincho,
Gothic or Courier faces, and no printer ROM fonts are used. Semigraphic
characters, downloaded characters, dot images and ruled lines are drawn
from their dot or shape definitions. The option can be combined with
`--printer-out` (different paths); a PDF job, like the raw capture, is not
rolled back by guest resets or state loads. Unknown commands, malformed
parameters and content beyond the per-page limits are reported on stderr
when vaeg exits.
