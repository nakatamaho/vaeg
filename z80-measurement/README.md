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

# Z80DIAG — standalone 2D disk (stage S2)

Z80DIAG V1 is a diagnostic monitor for the PC-88VA and PC-88VA2 in V1/V2
and for the PC-8801MA in V1/V2 (N only if the firmware boots the IPL).
The monitor runs IDENT and the stock ZEXALL and ZEXDOC exercisers via a
minimal CP/M shim. It is not a CP/M system. The probe set, Z80TIME,
FDD-unit tests and MS-DOS carrier are not included.

## Build and run

From the repository root, with Python 3 and z80asm 1.8 for builds:

```sh
python3 z80-measurement/build.py --output-dir ../z80diag-build
python3 z80-measurement/build.py --check
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --output ../z80diag-build/ident.json
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --record log
```

The default output directory is `z80diag-build` beside the checkout. The
optional `build` subcommand is the default action. `--check` does not write
anything; until a reference is installed under `images/`, it exits 1 with
`Z80DIAG_NOT_TRACKED`. The builder reuses the pinned ZEX assembler adapter
for the IPL and monitor. It searches `PATH` for `z80asm`, or accepts an
explicit `--assembler PATH`; it does not download tools. `extract` does not
require an assembler. The title hash is the first eight uppercase hex digits
of SHA-256 over the full 256-byte IPL sector, the assembled monitor (including
IDENT and the shim), then the exact stock ZEXALL and ZEXDOC bytes, in that
order. Compute it with eight ASCII zeroes in the hash field and without
monitor or exerciser sector padding.

Use a writable copy in drive 1, or write the image to a 40-cylinder,
double-sided 2D floppy with a D88-aware disk writer. Boot with the disk
inserted. The initial display runs IDENT; press the top-row `1` to sample
IDENT again, `2` to overwrite the IDENT slot, and `3` to read and
validate it. Use `4` for ZEXALL and `5` for ZEXDOC. The exerciser's
own text, including its current test name, goes to the scrolling lower ten
rows and to the log. An exerciser can take hours at 4 MHz. Hold `Esc` or `0` until
its next console call to abort; there is no polling while a test group
executes. A hung test that never makes another call cannot save a log.
`LINES` counts exerciser LF bytes (saturating at 65,535), without
interrupts or calendar access. The count remains visible at exit. After
the banner, ZEX emits one line per completed group: the counter advances
at group boundaries, not inside a group. Without interrupts the monitor
cannot identify a stalled group; the planned hung marker is not implemented
in S2.

Each operation has a status line. `[COMPLETE: LOG SAVED]` means the program
exited and the monitor finished writing the log, not that the CRC tests
agreed. `[ABORTED: LOG SAVED]` retains only the captured prefix; this also
covers an unsupported BDOS function or a full buffer. Disk errors and 8255
timeouts are separate aborts. Power down/eject only after the write ends.
An interrupted write need not retain the previous log.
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

- **[TO VERIFY]** The IPL error messages (`IPL IO S` for disk status,
  `IPL IO T` for 8255 timeout) assume the firmware leaves text display
  running at IPL entry (CRTC active, DMA starting at F3C8h).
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

## Memory map

| Inclusive RAM range | Use |
| --- | --- |
| `0000–00FF` | Shim page zero: `JP` at `0000h` (warm exit), `0005h` (BDOS), and `0038h` (Z80 interrupt guard) |
| `0100–24FF` | Exerciser load area: 36 sectors including zero padding |
| `8000–A3FF` | LOG header, bytes, CRC and padding |
| `B800–BBFF` | Exerciser and BDOS stack; initial SP = `BC00h` |
| `BC00–BC02` | BDOS trampoline; the operand of the jump at `0005h` also supplies the initial SP to ZEX |
| `BD00–BDFF` | IPL/monitor stack; SP reset to `BE00h` on exit, I/O abort and menu entry |
| `BE00–BE05` | IDENT port/overlay snapshots |
| `C000–C0FF` | IPL load area |
| `C100–CCFF` | Monitor load area, including shim routines |
| `CE00–CEFF` | IDENT and TRACK readback buffer |
| `F3C8–FD27` | Text screen, including attributes |

Unlisted ranges are unallocated by the instrument. BDOS `2` prints E,
BDOS `9` prints the `$`-terminated string at DE, and BDOS `0` exits as
`JP 0000h` does. The exercisers execute `EI` during the sweep. At entry and
again before launch, the monitor masks interrupt sources and closes the
8214 priority gate at `E6h`/`E4h` (**[TO VERIFY]** on hardware). Only the
identified Z80 path selects IM 1, so a latched interrupt can reach the
`0038h` guard, which disables interrupts and records the interrupted PC
before saving an aborted LOG and returning to the menu. The VA/VA2
interrupt path is **[TO VERIFY]** and not under guest control; the native
path relies on masking and does not execute IM 1.
The builder checks assembly layout symbols and disjoint memory/disk
reservations (`Z80DIAG_LAYOUT`).

## Disk layout and record format

Unprotected 2D D88: 80 linear tracks (`2 × cylinder + head`), 16 sectors
per track, 256-byte sector payloads. No filesystem or directory is embedded.

| Linear track(s) | Sector(s) | Payload |
| --- | --- | --- |
| 0 | 1 | IPL |
| 0 | 2–13 | Monitor |
| 0 | 14 | IDENT result slot (moved from sector 10 in S1) |
| 2, 4, 6 | 1–12 | ZEXALL (8,590 bytes, then zero padding) |
| 8, 10, 12 | 1–12 | ZEXDOC (8,590 bytes, then zero padding) |
| 14, 16, 18 | 1–12 | One LOG result slot for the most recent saved exerciser |
| 2, 4, …, 18 | 15 | Read-only TRACK identification records (head 0 of cylinders 1–9) |
| 20–28 | from 1 | Full GPL licence text (`external/zex/LICENSE.txt`, 35,150 bytes) |
| 30 | from 1 | GPL notice with corresponding-source commit and build command (ASCII, zero padded) |

Unlisted space and both result slots start zero-filled. Before WRITE or
an exerciser launch, the monitor reads drive 0, address 2, sector 15. A
valid head-zero TRACK record identifying cylinder 1 means linear-track
addressing; cylinder 2 means cylinder addressing (**[TO VERIFY]**). If
undetermined, IDENT can still be written at address 0; an exerciser cannot
start. The monitor checks the first program track's identity and verifies
CRC over all 9,216 loaded bytes before entering the program. It checks all
three LOG track identities before writing any LOG bytes, then writes the
header track last. Like the IPL, payload transfers use at most 12 sectors
and stop before physical end of track. The S1 development disk and records
are not supported; the formats are incompatible.
Extraction accepts one 2D D88 member whose
declared size equals the file length. It scans each requested track within
the track table bounds and requires unique sector IDs in the requested set.

| Offset | Size | Contents |
| --- | ---: | --- |
| 0 | 4 | ASCII `ZD80` |
| 4 | 1 | Record format version, currently 2 |
| 5 | 1 | Record type, 1 = IDENT, 2 = LOG, 3 = TRACK |
| 6 | 2 | Payload length, little-endian (IDENT = 10, TRACK = 6) |
| 8 | length | Payload |
| 8 + length | 2 | CRC-16/CCITT over header and payload, little-endian |
| 10 + length | rest | Reserved zero padding (not covered by CRC) |

IDENT payload: saved F, machine-word low and high, raw `30h`, `31h`,
`6Eh`, N88 window bytes `0000h`, `0001h`, raw `40h`, and the detected
2D track mapping (0 = undetermined, 1 = cylinder, 2 = linear).
The machine word applies only when F bits 5 and 3 are both clear;
the window applies only when both are set. Inapplicable fields must be zero
on disk and are JSON `null` on extraction. The CRC uses polynomial `1021h`,
initial value `FFFFh`, no reflection and no final XOR. The guest checks a
fixed CRC vector at startup. On readback, both the guest and the host
validate the IDENT header and CRC and reject nonzero inapplicable fields or
padding.

LOG payload: one program ID byte (1 = ZEXALL, 2 = ZEXDOC), one end-state
byte (1 = complete, 2 = aborted), then exactly `length - 2` original
console bytes (including CR and LF). The same header, CRC and padding rules
apply across the entire 9,216-byte slot. The maximum text length is 9,204
bytes, with 24 bytes of console capacity reserved for the interrupt line. `extract --record log` exposes text (byte-preserving Latin-1 mapping),
text byte length, program and state. A key held during loading is honored
at the first console call after output exists. The guest distinguishes
key abort, unsupported BDOS, a full LOG buffer and interrupt abort on screen.
Menu key `3` validates only IDENT.

TRACK payload: cylinder, head (0), role (1 = ZEXALL, 2 = ZEXDOC,
3 = LOG), zero-based part, and the little-endian program CRC-16/CCITT.
The CRC is present only on part 0 of a program; elsewhere the field is
zero. `extract --record track --cylinder N` validates and decodes the
identification sector at physical cylinder N.

Extract exits 1 on error and prefixes its diagnostic with a stable code:
`Z80DIAG_BAD_MAGIC` (including an empty slot), `Z80DIAG_BAD_CRC`,
`Z80DIAG_TRUNCATED`, `Z80DIAG_SCHEMA`, `Z80DIAG_D88_TYPE` (not 2D),
`Z80DIAG_D88_SIZE` (trailing bytes), `Z80DIAG_D88_BOUNDS` (invalid track
bounds or sector count), `Z80DIAG_D88_DUPLICATE` (duplicate result ID), or
`Z80DIAG_D88` (invalid result sector metadata or missing slot).

## Host checks

CTest `vaeg_z80diag_format`, `vaeg_z80diag_build` and `vaeg_z80diag_guest`
cover wire validation, deterministic packaging, and execution of the built
IPL and monitor with a synthetic bus. The latter two skip when z80asm is
unavailable. The full stock runs are a separate, long-running host check:

```sh
python3 z80-measurement/tests/check_exercisers.py --assembler /path/to/z80asm \
  --runner /path/to/vaeg_cpm_runner --image ../z80diag-build/z80diag-v1v2.d88 \
  --output-dir ../z80diag-host-results
```

This extracts the same program bytes the monitor loads, verifies them
against the pinned stock builds, and compares output against the existing
uPD70008 (ZEXALL and ZEXDOC) and uPD780 (ZEXALL) expectation tables.
