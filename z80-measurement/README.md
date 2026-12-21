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

# Z80DIAG — LSX-Dodgers and MS-DOS 4.0 carriers

The original self-booting carrier is no longer distributed. Its sources
and development tests remain; it is not a distribution
or a CTest target. The LSX-Dodgers carrier targets the PC-8801mkIISR and
later in N88-V2 mode. The MS-DOS carrier targets PC-88VA and PC-88VA2 in V3.

## Build and run (LSX)

From the repository root, with Python 3 and z80asm 1.8:

```sh
python3 z80-measurement/build.py --carrier lsx --output-dir ../z80diag-build
python3 z80-measurement/build.py --check
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88
python3 z80-measurement/build.py extract ../z80diag-build/returned.d88 --table
```

From a CMake build directory outside the checkout configured with z80asm
1.8, `cmake --build <dir> --target z80diag_lsx` runs the same LSX build and
writes `<dir>/z80diag/z80diag-lsx.d88` (LSX-Dodgers 1.64 with the M203 V1
patch, ZEXALL, ZEXDOC and the Z80DIAG autorun). The target is not part of
the default build because the first run may download the pinned release.

`lsx` is the default carrier; `both` builds the two Z80DIAG images. `all`
also builds the separate WAITPRB diagnostic carrier described below.
`--assembler PATH` overrides the assembler search. `--check` builds and
compares all three images and all manifests offline. It also needs NASM and
ndisasm. Missing prerequisites give `NOT_RUN` (exit 77); a hash or version
mismatch is an error, not a skip. `listing` generates all images and their
manifests outside the checkout (`--output-dir DIR`). Update the pinned hashes
in [`check_zex_archive.py`](../tests/z80_compat/check_zex_archive.py) when the
built distribution changes. `extract` needs no assembler.

### WAITPRB 1 — incomplete diagnostic, not for hardware

```sh
python3 z80-measurement/build.py --carrier waitprb --output-dir ../probe build
python3 z80-measurement/analysis/waitprb.py ../probe/output.d88 --extract ../probe/raw
python3 z80-measurement/analysis/waitprb.py ../probe/output.d88 --compare ../probe/other.d88
python3 z80-measurement/analysis/waitprb.py --before ../probe/runs
python3 z80-measurement/analysis/waitbudget.py
```

Use only a fresh writable scratch copy of `waitprb-lsx.d88` per synthetic
session. At the first menu Enter or timeout loads WAITPRB; `1`, `2`, `A`
retain their ZEX meanings. At the **second** prompt choose `1` MA, `2` mkII,
`3` VA or `4` VA2. For MA/mkII enter `0` off or `1` on (manual MW or SW1-7,
respectively). Never infer the switch from a loop count. DIAG-02 checks the
four-byte revision, repeats the mode/clock reads and checks the extension
signature on VA/VA2. Their MW setting remains unknown. The screen uses hex
except for the decimal WP
file number. The final prompt returns with a key. On SAVE_ERROR preserve
the RAM and both files; never overwrite or remove either one.

To bind the single-volume diagnostic to a copy, use
`analysis/waitprb.py images/waitprb-lsx.d88 --ticket HEX16 NEW_IMAGE`
with Python 3, a distinct nonzero 16-hex-digit identifier from an external
log and a new path outside the checkout. The ticket replaces the untrusted
date as the session ID; a zero ticket disables resend. On a transfer failure
with successful close and flush only, note the old WP number, do **not**
change disks, then press uppercase `R` to resend the sealed pair under new
names. Record the new number as well. Two retries per boot at most; a ticket
mismatch stops the probe. The internal WP number stays unchanged. Automatic
extraction rejects the damaged original or mismatched physical number:
retain the mapping for separate recovery. This is not multi-volume support.

This build cannot produce a B1 pass. It emits an incomplete prefix with
clock/IRQ blockers and, where permitted, raw DI counters, not calibrated
measurements. `--compare` juxtaposes corresponding rows without awarding a
pass. The reader expects one diagnostic session; an incomplete pair, bad CRC,
wrong order, missing diagnostic book or inconsistent summary is an error.
`--extract` writes the original pairs without editing. `--before` inventories
one build under `01/run.d88` through `22/run.d88` with the worker exit code
in each adjacent `exit` file (decimal, 124 for timeout). 13 is the shared
mkII baseline, not an independent switch test. A sealed contiguous prefix
is marked PREFIX, not accepted for extraction or comparison. Never combine
books from different sessions to fill a gap. See the
[design and implementation limits](../docs/agents/research/M209_waitprb_design.md).

`build.py --carrier vaeg-clock-qa --output-dir ../probe build` is a separate,
**emulator-only** Timer A fixture, excluded from `all` and distributions.
Never use it on hardware. It assumes a disposable cold boot with exclusive
access to the virtual sound board and no previous timer state to recover.
For MA/VA/VA2 it stops after the first book, trying five 64-frame samples
per divider (32, 64, 128 ticks), stopping on the first device error. It
leaves the timers stopped, not restored to an arbitrary previous state.
`analysis/waitprb.py` reports the raw differences, not qualified clocks.
A zero sample error does not establish an independent oscillator or a local
worst-case poll bound. The mkII path never dispatches this fixture.

### LSX layout

The LSX builder checks the pinned public 1.64 ZIP, member image and MIT
licence hashes. Missing items are downloaded to `lsx-dodgers/` under the
shared utility cache (`VAEG_CACHE_DIR` overrides the cache root). The
bootstrap, directory prefix (including deleted entries), allocated FAT
entries and original data sectors are preserved, except those of
`LD88.BIN`, which the M203 patch rewrites in place. Additions append in
never-used root slots and allocate consecutive clusters above the
release's highest occupied cluster. The original release uses the PC-88-specific DPB, not a
standard FAT boot-sector BPB: 40 cylinders, two heads, nine 512-byte
sectors per track except C0H0, where R1 and the extra R10 are 256-byte
bootstrap sectors. The additional R10 is outside the FAT logical-sector
sequence. See the generated [listing](images/LISTING.md). Generation
requires identical FAT copies. Readback validates the primary FAT and
its live directory entries because LSX can leave the secondary FAT stale.

Boot a writable copy in drive 1 in N88-V2, V1H or V1S mode. LSX-Dodgers
1.64 runs `AUTOEXEC.COM` automatically. The released system selects
colour CRTC attributes but writes `03h` to port `30h` (bit 1 selects
monochrome), followed by its copy WK30 at `EEBEh`, an address specific to
the pinned release. The builder requires the matching initialization
sequence exactly once in `LD88.BIN`, the IPL's preferred system file.

The builder then patches `LD88.BIN` (M203, `src/lsx/v1s.asm`), checking
every byte it replaces. The released system keeps its console code
(`F000h`) and screen (`F3C8h`) in the high-speed text RAM selected by
port `32h` TMODE, over system code and buffers in main RAM at the same
addresses. A PC-8801 in V1S has no high-speed text RAM, so the release
stops there. The patched initialization moves the console code to
`CD10h` in every mode, below the stack that INIT and the command
processor use from `D107h` down until they start AUTOEXEC, and, when a
write through TMODE 0 reaches main RAM, puts the screen at `C158h`. It
selects the text colour to match: with the high-speed RAM, colour (`01h`
to port `30h`, CRTC attribute mode `53h`, attribute `E8h`), so machines
whose text attribute decoding follows bit 1 display the colour
attributes as text; without it, monochrome (`03h`, `13h`, `00h`). On a
PC-8801MA in V1S, colour text from this boot stayed black on the machine
for a reason not found (M203); monochrome text is shown. The BDOS jump
at `(0006h)`, the exclusive TPA limit, is then at `C155h` instead of
`CD0Dh`; the release had it at `D906h`. The addresses to relocate come
from the upstream listing `88.LST`, which matches the pinned binary. The
command processor sizes its load buffer for that first program from the
boot stack, so an `AUTOEXEC.COM` larger than about 48 KiB could
overwrite the BDOS jump and the screen; this carrier's is about 2 KiB.

AUTOEXEC also enables the
VRTC keyboard interrupt before the first prompt would normally do so;
the builder checks the corresponding port `E6h` and WKE6 sequence.

AUTOEXEC prints the same identification as `ZDIDENT`: F, raw IN
30h/31h/32h/40h/6Eh, the ROM version field, and a CPU family hint
**[TO VERIFY]**. The ROM read temporarily switches the lower memory
mapping from upper RAM, with interrupts disabled, and restores the mapping
without calling a ROM service; it returns with interrupts enabled, as the
OS runs its programs (NMI is not handled). It changes ports `31h` and
`71h` only: with another read priority in force, such as extension RAM
selected for reading on port `E2h` (the OS deselects it after each
transfer), the field holds whatever is mapped at that address. The builder guards the release-specific `WK31` shadow at `EEBFh`.
The title hash is the first eight uppercase SHA-256 digits of AUTOEXEC,
ZDIDENT, ZDRUN (zero placeholders), then stock ZEXALL and ZEXDOC, in order.

| Key | Action |
| --- | --- |
| `A` or no key | Run ZEXALL, then ZEXDOC |
| `1` | Run only ZEXALL |
| `2` | Run only ZEXDOC |
| Any other key | Leave to `A>` |

The menu waits 600 vertical retrace periods (about 10 seconds), with
bounded polling that selects the default if the signal does not change.
At `A>` the manual commands are `ZDIDENT`, `ZDRUN ZEXALL`, and
`ZDRUN ZEXDOC`; type the ZDRUN operand in either case. ZDRUN loads the
selected stock program at `0100h` after moving its resident code to
`B000h` and checking the TPA limit and file size. STOP or Ctrl+C during
console output, or an ordinary key polled after output, saves the partial
result as `aborted` and stops the sequence. Once the exact final
`Tests complete` line (CRLF) has been printed and the OS call has returned,
a key at that poll preserves `complete` but skips the second program;
the save summary reports the skip. Later output invalidates the marker.
Ctrl+S pauses output; any key resumes it without aborting. A hung test
that never returns or reaches console output leaves no record. Direct
`ZEXALL` and `ZEXDOC` do not capture a result. When the program file
cannot be opened, ZDRUN resets the disk system and tries once more
before it reports the error.

Each wrapped run takes a fresh identification snapshot and saves a pair
`ZDnn.REC` and `ZDnn.LOG`, using the first free number from `00` to `99`.
From M203 the run first prints the identification block (the `ZDIDENT`
screen: ports, ROM, CPU family, `HS RAM`, `LOOP`, `CLOCK`, `MODE`, `EXT0`)
and it becomes the start of the saved transcript, so `ZDnn.LOG` alone names
the machine and mode of the run. After boot, AUTOEXEC runs ZEXALL then
ZEXDOC unless a key is pressed within about ten seconds; no key is needed.
Even a half-pair occupies its number. The wrapper checks free space and
claims two directory entries before starting, writes LOG before REC, and
prints a summary naming the successfully written pairs. An interrupted
write can leave an incomplete pair. An aborted run with no output is
saved with an empty LOG text file. Keep the pairs together.

`extract` lists the verified records in number order; it rejects gaps,
duplicate entries, incomplete pairs, bad CRCs and differing LOG bytes.
`--table` shows status, F, the raw port values in hex, and the count of
lines ending in `OK` versus the number of test lines. It names tests that
did not print `OK`, including a last test interrupted after printing its
label. A run that completed is not necessarily a run with all tests OK.
The CPU family column decodes the flag probe just as `ZDIDENT` does.
Mode and Speed decode IN `31h`: bit 7 clear/set is `V2`/`V1`, and bit 6
clear/set is `S` (standard)/`H` (high speed). MHz decodes IN `6Eh` bit 7:
clear is `8`, set is `4`. These are decodings of the raw snapshot, not
measurements of clock rate or an inference of the machine name. The `ROM`
column on the identification screen and in the table shows the mapped
N88-BASIC ROM's own version text, the four bytes at `79D5h`–`79D8h`:
bytes `20h`–`7Eh` as text, ending at the first byte below `20h`; when the
first byte is below `20h`, or a byte `7Fh`–`FFh` comes before the end, the
four bytes in hex. The field is the raw content of that address, not a
proof of what is mapped there. See
[the PC-88 identification reference](https://www.kiwi-us.com/~ohta/pc88/ident.htm)
for interpretation.

Records from M203 on (record version 7) add three fields, also shown on
the identification screen as `HS RAM`, `LOOP` and `CLOCK`. `HS RAM` is
`yes` when the patched INIT found high-speed text RAM (its BDOS jump at
`0006h` points to CD0Dh) and `no` without it (C155h), as on a PC-8801 in
V1S; anything else is `?`. `Loop` is the number of passes of a fixed
58-state loop over one VRTC period with interrupts off, which reflects
the effective CPU speed including the cycles the text DMA takes; it is
`-` when port `40h` bit 5 does not change. On a PC-8801 the
identification screen shows the mode as `MODE V1S 4MHz`, `MODE V1H 8MHz` or
`MODE V2 8MHz` (S/H from IN `31h` bit 6, MHz from IN `6Eh`). Without
high-speed RAM it shows V1S: the PC-8801 and mkII have no speed switch
and read IN `31h` bit 6 as 1 (M203 hardware). The VA and
VA2 setup has a V1/V2 mode and a speed, standard or high speed, and gives
no clock; IN `31h` does not show the speed, IN `6Eh` bit 7 follows it
(clear is high speed; seen on both machines). For the uPD9002 family the
screen shows `MODE V1 STANDARD`, `MODE V1 HIGH SPEED`, `MODE V2 STANDARD`
or `MODE V2 HIGH SPEED`, and the table shows `standard` or `high` in the
Speed column and `-` for MHz. The
last field is the byte at `7377h` of N88 extension ROM bank 0 (port `71h`
bit 0 low and port `32h` bits 0-1 clear for that one read, interrupts off,
then restored), shown as `EXT0 7377h=..`. Comparing the PC-88VA and PC-88VA2
ROM images, it is the only byte that differs in all that 88 mode can map
(N88-BASIC, the four extension banks, the monitor): one instruction, `29h`
(ADD HL,HL) on the PC-88VA and `19h` (ADD HL,DE) on the PC-88VA2. For the
uPD9002 family the screen and the CPU family column name the model from
it; other values are shown as an unknown VA model. `Clock` is the date and time from LSX BDOS 2Ah and 2Ch
as `yy-mm-dd hh:mm:ss`; the PC-88VA and PC-88VA2 have no backup battery
for their clock, so their value is not the real date, and the year of a
uPD1990AC clock is not meaningful.

Record version 8 (M203) adds six bytes after them saying why an aborted
run stopped: kind, code, SP and the 16-bit word at SP. The kind is `K`
for a key seen while the child ran (code: the key), `B` for a BDOS call
other than 2 and 9 (code: the function), `T` when the child ended before
its completion line (code 0 for JP 0, 1 for BDOS 0, 2 for a plain RET) and
`F` when the transcript is full; kind 0 marks a complete run. SP and the
word there are kept for `B` and `T` only. The Stop column shows it, and
after `Saved:` the screen shows a line such as `Stop: K 1B  SP 0000  (SP) 0000`.

For a partially written LSX image, `extract returned.d88 --salvage`
prints a table of all numbers found, retaining their original numbers
across gaps. An incomplete pair, empty file, broken chain or invalid
record is shown with its error code; all numbers involved in a shared
chain are marked, and unrelated pairs are decoded normally. Unlike strict
extraction, salvage flags an empty LOG even when the REC is valid.
The command exits 0 if no row is in error and 3 otherwise. Image-level
errors (such as invalid geometry) still prevent extraction.

## MS-DOS 4.0 carrier (V3)

Add `--carrier msdos4` to build just the DOS D88, or `--carrier both`
for both disks. The DOS build also needs NASM (`--nasm PATH` overrides
`PATH`). It uses the existing `msdos4-va.2` cache and pinned hashes
(`VAEG_CACHE_DIR` overrides the cache root; a miss may download). Its
root contains only the M106 vanilla system files, `Z80DIAG.COM`,
`ZEXALL.CIM`, `ZEXDOC.CIM`, `ZEXGPL.TXT` and `ZEXSRC.TXT`. The original release `AUTOEXEC.BAT` is
unchanged; the diagnostic does not auto-start. `--check` verifies both carriers.

From a writable copy, run `Z80DIAG` (from M203 the disk's `AUTOEXEC.BAT`
starts it after boot). Choose `1` IDENT, `2` ZEXALL,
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
stock `.CIM` files are byte-identical to their LSX `.COM` counterparts.
The COM contains their expected lengths and CRC-16 values, not their code;
it loads and verifies the selected file before BRKEM. The `.CIM` suffix
prevents normal launch from the DOS prompt as native code.

At start the program sets bit 15 in the flag word that the MS-DOS 4.0
disk driver for the VA loads with `POPF` before each ROM floppy call
(`PUSH CS:[w]` / `POPF` / `INT 80h`) and shows the number of words
changed as `DOS DRIVER MD GUARD`. Bit 15 of the uPD9002 PSW is the mode
flag; after a `BRKEM` session it can stay writable, so a `POPF` of a word
with bit 15 clear would enter compatible mode inside the driver and stop
all later DOS disk access. While the flag is protected the bit is
ignored. The state lasts until reset: restart the machine after leaving
Z80DIAG.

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

`IDENT.REC` is a 256-byte IDENT record: saved F, native machine word
(little-endian), raw native reads of `30h`, `31h`, `6Eh`, `40h`, and entry
byte 1 (BRKEM from V3). From M203 (IDENT v5) it also holds the memory
switch record B1FC0h-B1FCAh, read through system memory bank 9 at start-up:
the setup values and the BIOS signature `KZM`. The start-up screen shows
B1FC6h/B1FC5h and, with the signature, the mode of the next V1/V2 boot in
words: B1FC5h bit 0 is V1, bit 1 is H. On the VA, H is the 8 MHz clock of
the V1/V2 modes (`V1S 4MHz`, `V1H 8MHz`, `V2 4MHz`, `V2 8MHz`), as the
ROM reports it in IN `6Eh` bit 7 (VA2 ROM analysis). The V3 test itself
does not depend on these settings. No track or overlay fields apply. These port reads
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

Use a D88-aware writer and separate writable work floppies. Do not write
the D88 container bytes as a flat sector dump. The LSX image uses the
release's own mixed-sector 2D format; preserve sector IDs and sizes.
Verify the destination and compare the initial readback before testing.

1. In N88-V2 mode on PC-8801MA, PC-88VA and PC-88VA2, boot
   [z80diag-lsx.d88](images/z80diag-lsx.d88) in drive 1. Record settings
   (including clock) and distinguish boot, command launch and save failures.
2. Photograph the automatic title, eight-digit hash and probes, with the
   machine and settings identified. Select `1`, then use a key to abort
   at a console call. Check the saved-pair summary. A full sweep belongs to A2.
3. Read the result D88 back after disk I/O ends (exit vaeg before reading a
   writable emulator image). Validate with `build.py extract returned.d88
   --table`. Keep raw results out
   of Git and retain a cell-to-file mapping.
4. Test [z80diag-msdos4.d88](images/z80diag-msdos4.d88) in V3 on PC-88VA
   and PC-88VA2. Capture the identification and validate the saved record
   as described above. The standard MinGW/V3/demo/OS gate is separate.

## Result format

Records begin with `ZD80`, version, kind, and 16-bit little-endian payload
length, followed by the payload, a little-endian CRC-16/CCITT (1021h,
initial FFFFh, no reflection or final XOR). The CRC covers the header and
payload. LSX numbered records are v6 to v8, kind 2, with no padding. The payload
is program ID (1 ZEXALL, 2 ZEXDOC), state (1 complete, 2 aborted), entry
tag 2, raw F, raw ports 30h, 31h, 32h, 40h, 6Eh, four raw ROM version bytes,
then exact console bytes. The paired LOG contains the console bytes without
conversion or a terminator. V5 numbered records omit the four ROM bytes
and show `-` in the ROM column. Legacy binary IDENT records (including v4)
and padded LOG v2 remain readable. The MS-DOS carrier continues to use IDENT v3 and LOG v2.

## Host checks

CTest covers record validation, FAT12 writer mutations, and assembled LSX
programs under synthetic BDOS. This does not check LSX device drivers.
The DOS COM and media checks remain separate; the media and distribution
checks skip when the pinned inputs are missing. The source-archive audit
allows only the pinned diagnostic images; release mode rejects them.
