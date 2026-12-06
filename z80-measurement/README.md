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

# Z80DIAG — standalone 2D disk (stage S1)

Z80DIAG V1 is a diagnostic monitor for the PC-88VA and PC-88VA2 in V1/V2
and for the PC-8801MA in V1/V2 (N only if the firmware boots the IPL).
Stage S1 has IDENT and result-sector I/O, but no CP/M shim, ZEX, probe set,
Z80TIME, FDD-unit tests or MS-DOS carrier.

## Build and run

From the repository root, with Python 3 and z80asm 1.8 for builds:

```sh
python3 z80-measurement/build.py --output-dir ../z80diag-build
python3 z80-measurement/build.py --check
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --output ../z80diag-build/ident.json
```

The default output directory is `z80diag-build` beside the checkout. The
optional `build` subcommand is the default action. `--check` does not write
anything; until a reference is installed under `images/`, it exits 1 with
`Z80DIAG_NOT_TRACKED`. The builder reuses the pinned ZEX assembler adapter
for the IPL and monitor. It searches `PATH` for `z80asm`, or accepts an
explicit `--assembler PATH`; it does not download tools. `extract` does not
require an assembler. The title hash is the first eight uppercase hex digits
of SHA-256 over the full 256-byte IPL sector followed by the assembled
monitor (including IDENT), with eight ASCII zeroes in the monitor's hash
field and without monitor sector padding.

Use a writable copy in drive 1, or write the image to a 40-cylinder,
double-sided 2D floppy with a D88-aware disk writer. Boot with the disk
inserted. The initial display runs IDENT; press the top-row `1` to sample
IDENT again, `2` to overwrite the single result slot, and `3` to read and
validate the slot. Each operation has its own status line (`...`,
`[COMPLETE]` or `[ABORTED: …]`). Power down/eject only after completion.
Read a physical floppy back as a 2D D88, or use the writable image after
closing the emulator, then run `extract`. Extract prints JSON and optionally
writes the same JSON to a file. Keep the source-built disk separate from
returned results; this is a raw layout, not a filesystem.

The firmware loads the IPL at C000h; the IPL runs there, disables maskable
interrupts, selects all-RAM mode with the text aperture available, and
loads the monitor at C100h. The IPL writes `00h` to port `53h` before any
error display. The monitor programs 80 columns by 20 rows starting at
F3C8h, with a 120-byte row pitch and a 2,400-byte DMA transfer. It scans
the keyboard matrix directly. The boot and monitor code do not directly
`CALL` compatibility ROM routines; IDENT has the separate native service
below. On VA/VA2 the display path depends on compatibility I/O translation
installed by the firmware (`50h`, `51h`, `53h`, `60h`–`68h`).

- **[TO VERIFY]** The IPL error message assumes the firmware leaves text
  display running at IPL entry (CRTC active, DMA starting at F3C8h).
- **[TO VERIFY]** The boot entry inherits 256-byte sector mode.
- **[TO VERIFY]** The main-side 8255 (`FCh`–`FFh`) resynchronizes with ATN,
  and the disk unit supports commands `01h` (write), `02h` (read), `03h`
  (send buffer), and `06h` (status) as used here.
- **[TO VERIFY]** The handshake bound of 16 batches of 65,536 polls per
  wait (about 6.8 seconds at 8 MHz or 13.6 at 4 MHz, excluding bus waits)
  allows motor start, recalibration and rotation without false aborts.

## Identification rules

- **[TO VERIFY]** After `POP AF` with F=FFh, immediately `PUSH AF` and inspect
  the saved F. Bits 5 and 3 both clear suggest uPD9002; both set suggest a
  Z80-family CPU in the intended machine matrix. A mixed pair is unknown.
- **[TO VERIFY]** On the uPD9002 path, two `CALLN 91h` native byte reads at
  F000:FFFE and F000:FFFF return the low and high bytes in C. FFFFh suggests
  PC-88VA, FFFEh PC-88VA2 or VA3 (not distinguishable by this word alone),
  and FFFDh PC-88VA with the PC-88VA-91 board. Other values are unknown.
- **[TO VERIFY]** On the Z80 path, temporarily enable the N88 overlay and
  display bytes at 0000h and 0001h raw. The label names the PC-8801 family
  for this target matrix; the sample does not establish a specific model.
- **[TO VERIFY]** `IN 30h`, `IN 31h`, and `IN 6Eh` are raw IPL-entry samples,
  captured before changing the mapping. This version does not decode them
  into an asserted mode or clock. Later IDENT runs reuse these boot samples.
- **[TO VERIFY]** The monitor separately snapshots raw `IN 40h` at display
  setup and uses bit 1 to select the documented firmware CRTC parameters:
  set means `CE 93 69 BE 13` (`CRT 15K`); clear means `CE 93 73 38 13`
  (`CRT 24K`). The screen label names the selected configuration, not a
  measured line frequency. Verify both configurations and the meaning of
  bit 1 on the target hardware, including PC-8801MA.

## Disk layout and record format

Unprotected 2D D88: 80 linear tracks (`2 × cylinder + head`), 16 sectors
per track, 256-byte sector payloads. Track 0 sector 1 holds the IPL;
track 0 sectors 2–9 hold the monitor. The result slot is track 0,
sector 10 (C=0, H=0, R=10, N=1), on the same head as the IPL. It is
initially zero-filled. Each write replaces that sector. Extraction accepts
one 2D D88 member whose declared size equals the file length. It scans the
entire result track within the track table bounds, using the sector count
from the headers, and requires a unique result sector ID.

| Offset | Size | Contents |
| --- | ---: | --- |
| 0 | 4 | ASCII `ZD80` |
| 4 | 1 | Instrument version, currently 1 |
| 5 | 1 | Record type, 1 = IDENT |
| 6 | 2 | Payload length, little-endian (IDENT = 9) |
| 8 | length | Payload |
| 8 + length | 2 | CRC-16/CCITT over header and payload, little-endian |
| 10 + length | rest | Reserved zero padding (not covered by CRC) |

IDENT payload, in display and disk order: saved F, machine-word low and
high, raw `30h`, `31h`, `6Eh`, N88 window bytes `0000h`, `0001h`, and raw
`40h`. The machine word applies only when F bits 5 and 3 are both clear;
the window applies only when both are set. Inapplicable fields must be zero
on disk and are JSON `null` on extraction. The CRC uses polynomial `1021h`,
initial value `FFFFh`, no reflection and no final XOR. The guest checks a
fixed CRC vector at startup. On readback, both the guest and the host
validate the header and CRC and reject nonzero inapplicable fields or padding.

Extract exits 1 on error and prefixes its diagnostic with a stable code:
`Z80DIAG_BAD_MAGIC` (including an empty slot), `Z80DIAG_BAD_CRC`,
`Z80DIAG_TRUNCATED`, `Z80DIAG_SCHEMA`, `Z80DIAG_D88_TYPE` (not 2D),
`Z80DIAG_D88_SIZE` (trailing bytes), `Z80DIAG_D88_BOUNDS` (invalid track
bounds or sector count), `Z80DIAG_D88_DUPLICATE` (duplicate result ID), or
`Z80DIAG_D88` (invalid result sector metadata or missing slot).
