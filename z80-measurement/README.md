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

# Z80DIAG — standalone 2D and MS-DOS 4.0 carriers

Z80DIAG V1 is a diagnostic monitor for the PC-88VA and PC-88VA2 in V1/V2
and for the PC-8801MA in V1/V2 (N only if the firmware boots the IPL).
The monitor runs IDENT and the stock ZEXALL and ZEXDOC exercisers via a
minimal CP/M shim. The separate MS-DOS carrier targets the PC-88VA and
PC-88VA2 in V3. Neither carrier is a CP/M system. Z80TIME and the FDD-unit
probes are separate instruments.

## Build and run

From the repository root, with Python 3 and z80asm 1.8 for builds:

```sh
python3 z80-measurement/build.py --output-dir ../z80diag-build
python3 z80-measurement/build.py --check
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --output ../z80diag-build/ident.json
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --record log
```

The default output directory is `z80diag-build` beside the checkout. The
optional `build` subcommand is the default action. `--check` always checks
both images and their three manifests without rewriting the distribution or
fetching dependencies. It needs z80asm 1.8, NASM, ndisasm and the cached
`msdos4-va.2` image. Missing prerequisites are `NOT_RUN` (exit 77), not
success. An incompatible z80asm version is `Z80DIAG_ASSEMBLER_VERSION`
(exit 1), not `NOT_RUN`. To regenerate the distribution, run
`build.py --output-dir DIR listing` (with the tool options before `listing`)
into a directory outside the checkout. [LISTING.md](images/LISTING.md) is
generated, not edited by hand.
When regenerated images or manifests change, update `DIAG_IMAGES` and
`DIAG_MANIFESTS` in [`check_zex_archive.py`](../tests/z80_compat/check_zex_archive.py)
in the same change.
[ALLOWED](images/ALLOWED) lists the exact image names; [SHA256SUMS](images/SHA256SUMS)
lists whole images and logical payloads (`image/key`, not host files).
The builder reuses the pinned ZEX assembler adapter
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
loads the monitor at C100h. The IPL unmasks text (`53h` ← `00h`) before any
error display and selects 20 rows (`31h` ← `03h`). The monitor programs
80 columns by 20 rows starting at
F3C8h, with a 120-byte row pitch and a 2,400-byte DMA transfer. It follows
the documented uPD3301/8257 restart procedure: assert CRT sync, wait for
a fresh vertical retrace, reset the CRTC, and program DMA channel 2 with
autoload selected and all channels disabled (`A0h`). Then send the five
CRTC format parameters, mask both CRTC interrupts (`43h`), enable DMA
with `E4h`, and start the display (`20h`). Wait for the next retrace to
end, then release CRT sync and hide the cursor. If the expected level is
not seen within 8,192 polls in any wait phase, the monitor proceeds anyway.
Without the expected edges, the CRTC reset or sync release may occur outside
the intended period; the monitor still initializes the menu and polls for
keys. The only writes to port `40h` are `19h` and `11h`: only the
CRT sync bit changes; printer strobe, calendar strobe/clock and beep stay
inactive. There are no writes to port `10h`.

The fifth uPD3301 parameter (`13h`) selects transparent monochrome with
20 attribute pairs per row. Each pair is `80h,00h`: the first applies at
column zero, and the rest are off-screen instead of duplicating column
zero. `00h` has no display effects; `E8h` would enable semigraphics and
underline. Text updates write only character cells; scrolling copies the
complete rows, including their attribute pairs.
The DOS carrier delegates display to DOS and the text BIOS without writing
attribute pairs directly. The standalone monitor scans the keyboard matrix
directly. The boot and monitor code do not directly
`CALL` compatibility ROM routines; IDENT has the separate native service
below. On VA/VA2 the display path depends on compatibility I/O translation
installed by the firmware (`50h`, `51h`, `53h`, `60h`–`68h`).

- **[TO VERIFY]** The IPL error messages (`IPL IO S` for disk status,
  `IPL IO T` for 8255 timeout) assume the firmware leaves text display
  running at IPL entry (CRTC active, DMA starting at F3C8h). The IPL does
  not stop either controller. Confirm access to the inherited screen and
  the monitor's retrace-synchronized restart at both monitor frequencies.
  N mode may inherit a different DMA base from V1/V2, so the IPL error
  may not be visible even when the inherited display is active.
- **[TO VERIFY]** The boot entry inherits 256-byte sector mode.
- **[TO VERIFY]** The main-side 8255 (`FCh`–`FFh`) resynchronizes with ATN,
  and the disk unit supports commands `01h` (write), `02h` (read), `03h`
  (send buffer), and `06h` (status) as used here.
- **[TO VERIFY]** The handshake bound of 16 batches of 65,536 polls per
  wait (about 6.8 seconds at 8 MHz or 13.6 at 4 MHz, excluding bus waits)
  allows motor start, recalibration and rotation without false aborts.

## MS-DOS 4.0 carrier (V3)

Add `--carrier msdos4` to build just the DOS D88, or `--carrier both`
for both disks. The DOS build also needs NASM (`--nasm PATH` overrides
`PATH`). It uses the existing `msdos4-va.2` cache and pinned hashes
(`VAEG_CACHE_DIR` overrides the cache root; a miss may download). Its
root contains only the M106 vanilla system files, `Z80DIAG.COM`,
`ZEXALL.CIM`, `ZEXDOC.CIM`, `ZEXGPL.TXT` and `ZEXSRC.TXT`. The original release `AUTOEXEC.BAT` is
unchanged; the diagnostic does not auto-start. `--check` verifies both carriers.

From a writable copy, run `Z80DIAG`. Choose `1` IDENT, `2` ZEXALL,
`3` ZEXDOC, or `Q` to return to DOS. The title shows the instrument
version, the first eight SHA-256 hex digits of the complete COM with its
hash field set to ASCII zeroes, and the native machine word and label
(**[TO VERIFY]** on hardware). Hold STOP or `0` to abort at the next
console call after the first output, not in the middle of a test group.

The COM keeps the PSP, native code, result buffers and native stack in the
original DOS allocation. It checks the allocation size on the loader's
stack before moving SP, then shrinks the block and allocates a separate
32 KiB block. In that block, offsets `0000h` and `0005h` jump to warm exit and
BDOS; stock ZEX starts at `0100h`, the bridge starts at `2500h`, and the
compatible stack grows down from `7E00h` (also the BDOS trampoline). The
native stack owns the BRKEM/CALLN frames. The compatible flag probe and
BDOS dispatch through the four relative branches are copied byte for byte
from the assembled monitor; the absolute jumps at the branch targets and
console implementation differ between carriers. The separate, unchanged
stock `.CIM` files are byte-identical to the standalone disk payloads.
The COM contains their expected lengths and CRC-16 values, not their code;
it loads and verifies the selected file before BRKEM. The `.CIM` suffix
prevents normal launch from the DOS prompt as native code.

The program borrows vectors `70h`/`75h` only during the compatible run,
saving and restoring them under CLI. Environments with TSRs using those
vectors are **[TO VERIFY]**. Both V3 PICs remain masked throughout, even
when ZEX executes `EI`. For BDOS 2/9, the CALLN handler appends to the
bounded buffer and outputs each byte to text BIOS INT 83h AH=00h, never
calling DOS. STOP/`0` are read directly from the keyboard matrix. BDOS 0,
warm exit and abort redirect the CALLN return IP to RETEM. The native path
restores the vectors and masks before DOS file I/O. The program ignores
DOS INT 23h and fails INT 24h requests so a held key or DOS critical error
cannot terminate it during result saving. This does not mask NMI. Display
and cursor consistency with DOS, V3 interrupt routing, flag preservation,
and physical keyboard and PIC behavior are **[TO VERIFY]** on hardware.

`IDENT.REC` is a 256-byte IDENT v3 record: saved F, native machine word
(little-endian), raw native reads of `30h`, `31h`, `6Eh`, `40h`, and entry
byte 1 (BRKEM from V3). No track or overlay fields apply. These port reads
are raw values, not measured clock/mode indicators. Before starting a run,
the program deletes its previous result files and checks that it can write.
After RETEM, an exerciser run writes and closes `ZEX.LOG` (exact console
bytes, no Ctrl-Z terminator) before saving the authoritative `LOG.REC`
(LOG v2). On a write failure, `R` retries from deletion with the result
still in memory (the disk may be replaced); `M` returns to the menu.
`LOG [COMPLETE]` means program exit, not CRC agreement.
`extract` accepts `.REC` files or the `.d88` containing them, even if the
image is write-protected. With `--record log`, `LOG.REC` is required;
`ZEX.LOG`, if present on the DOS disk or alongside a raw record, must
match the recorded console bytes or extraction fails with
`Z80DIAG_TEXT_MISMATCH`. For example:

```sh
python3 z80-measurement/build.py --carrier msdos4 --output-dir ../z80diag-build
python3 z80-measurement/build.py extract ../z80diag-build/returned-msdos4.d88 --record ident
python3 z80-measurement/build.py extract IDENT.REC
python3 z80-measurement/build.py extract LOG.REC --record log
```

## Physical disks and G192 checklist

These are single-disk D88 containers with a track-offset table and sector
headers, not flat sector dumps. Use a writer and drive that support the
selected format; do not write the D88 container bytes as raw sectors.
Use separate writable work disks, verify the intended destination before
overwriting it, and read back an untouched write to check sector contents.

| Carrier | Physical floppy | Geometry | Start |
| --- | --- | --- | --- |
| [z80diag-v1v2.d88](images/z80diag-v1v2.d88) | Double-sided 2D | 40 cylinders × 2 heads × 16 sectors × 256 bytes, IDs 1–16 | Boot in drive 1; wait for `Z80DIAG V1  MONITOR` followed by the eight-digit title hash |
| [z80diag-msdos4.d88](images/z80diag-msdos4.d88) | Double-sided 2HD | 80 cylinders × 2 heads × 8 sectors × 1,024 bytes, IDs 1–8; FAT12 | Boot in V3; type `Z80DIAG` at the DOS prompt |

1. **PC-88VA and PC-88VA2:** test V1 and V2 at H and S on each machine.
   Also test the DOS carrier in V3 on each. **PC-8801MA:** test V1S, V1H
   and V2 at both 4 and 8 MHz; try N where the machine allows it. Record
   unavailable cells separately from cells that start but fail.
2. For each cell, record the physical model, mode and clock settings.
   Photograph the whole screen with title, eight-digit program hash and
   IDENT output visible; include the settings in the photo or its label.
   Treat reported machine and mode clues as `[TO VERIFY]`, not proof by
   themselves. For the standalone carrier press `1` to refresh IDENT, `2`
   to save and `3` to validate; photograph the save/read status as well.
   For DOS press `1` to save IDENT, photograph the result/status and use
   `Q` to exit when done.
3. **No standalone title** is an IPL-stage failure for the gate, even if
   neither `IPL IO S` nor `IPL IO T` is visible. Stop that cell without
   trying menu keys. Photograph the screen (even if blank) and report the
   model, settings and what appeared. On the DOS path distinguish failure
   to reach the DOS prompt from failure to reach the diagnostic title.
4. Return one readback per tested cell with a saved result, plus the photos
   and a cell-to-file mapping. Use distinct filenames so later writes
   cannot hide earlier results. Read the standalone disk back as a D88 and
   run `build.py extract returned.d88` to validate IDENT. For DOS, return
   the readback D88 or copy `IDENT.REC` as binary and run `build.py extract
   IDENT.REC`. Keep returned media and raw results out of Git. Full ZEX
   sweeps are A2, not required for G192. If a sweep is run, preserve IDENT
   first, and return `LOG.REC` and `ZEX.LOG` together on DOS; extract with
   `--record log`. The standard MinGW/V3/demo/OS gate is separate.

## Identification rules (standalone 2D)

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
| 4 | 1 | Record format version: 2 (standalone IDENT, LOG and TRACK), 3 (DOS IDENT only) |
| 5 | 1 | Record type, 1 = IDENT, 2 = LOG, 3 = TRACK |
| 6 | 2 | Payload length, little-endian (IDENT v2 = 10, IDENT v3 = 8, TRACK = 6) |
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
unavailable. `vaeg_z80diag_dos_com` checks the COM structure, the shared
bytes and result-file extraction without emulator or system image;
`vaeg_z80diag_dos_media` additionally checks deterministic assembly of the
DOS disk and skips if the pinned image is not cached (no download in CTest).
Both DOS tests require z80asm 1.8, NASM and ndisasm (included with NASM)
and skip if any is unavailable. `vaeg_z80diag_check` compares both
published images and all manifests against a fresh offline build.
`vaeg_z80diag_listing` tests listing generation and mismatch codes without
assembly tools. `vaeg_zex_archive_audit` tests the source-only image
exception and unchanged executable-package policy.

The full stock runs are a separate, long-running host check:

```sh
python3 z80-measurement/tests/check_exercisers.py --assembler /path/to/z80asm \
  --runner /path/to/vaeg_cpm_runner --image ../z80diag-build/z80diag-v1v2.d88 \
  --output-dir ../z80diag-host-results
```

This extracts the same program bytes the monitor loads, verifies them
against the pinned stock builds, and compares output against the existing
uPD70008 (ZEXALL and ZEXDOC) and uPD780 (ZEXALL) expectation tables.
