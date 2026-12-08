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
# PC-88VA 2TD Floppy Research

This note records the available evidence for the PC-88VA 9.3MB 2TD floppy
system and how vaeg emulates it. M33 wrote it as a research note; M174 added
the emulation described in [M174 implementation](#m174-implementation). The
ROM driver that the emulation follows is analysed in
[INT B9H](../bios/bios_intb9h.md).

## M174 implementation

### What the ROM showed

The VA2 and VA3 share one ROM, and it already contains the 2TD BIOS
(INT B9H, drives BD0/BD1). It drives two controller slots with their own
ports, interrupts and DMA channels:

| Controller | Ports | Interrupt | DMA |
|---|---|---|---|
| 1E0H unit (taken as the VA3 internal drive) | 1E0H-1EEH (even) | IR5 (vector 0DH) | channel 1 |
| 1F0H unit (taken as the external drive) | 1F0H-1FEH (even) | IR3 (vector 0BH) | channel 3 |

A unit is present when its first port reads 00H. With both present the ROM
makes the 1E0H unit BD0 (the boot candidate) and the 1F0H unit BD1; with one,
its drives 0 and 1 are BD0 and BD1. In 2TD mode the controller takes command
packets (parameters on the third port, the command on the fourth) and
reports through status and result bytes; 2DD/2HD mode uses a uPD765
protocol on the same two ports. The ROM's FORMAT does no physical format: it
writes the boot sector, tests every track by writing and reading it back,
and writes the FAT and root directory. Its parameter table fixes the DOS
layout: media byte E9H, 512-byte sectors, FAT12 with two 7-sector FATs,
976 root entries, 4KB clusters, data from logical sector 76, 2270 clusters
(9,297,920 bytes, the figure the PC-88VA2/3 user's guide shows).

Which controller is internal is a guess; vaeg takes the 1E0H unit (see
the guessed parts below).

### What vaeg does

- `io/td2.c`: the controller in 2TD mode as the ROM uses it (commands 20H,
  30H, 40H, 58H, 68H, 90H, B0H/C0H, F0H/E0H; seek attention; DMA with the
  VA engine's early terminal count; write protect; media-change latch).
- `io/td2img.c`: images in an extended D88 layout (maintainer decision),
  described below.
- `io/td2va.c`: the units on VA2-ROM sessions. `TD2_Drives` 1 attaches
  the 1E0H unit with one drive, as on a VA3; 2 (the default) adds the 1F0H
  unit with one drive (VA3 plus one external drive). Memory switch B1FC7H bits
  2-1, the setup screen's drive count, follow it at every reset while
  `TD2_Auto` ("BIOS 設定へ強制反映", default on) is set, as the RAM size
  does; with it off they keep what the setup screen stored. Both settings
  are under 模擬 > 詳細設定 > 2TD ドライブ数.
  `TD2FILE0`/`TD2FILE1` or `--2td1`/`--2td2` select the images. In the GUI,
  2TD1 and 2TD2 follow FDD1 and FDD2 in the FDD menu with the same items
  (open, history, eject, the inserted image), its 新しい FDD/2TD イメージ
  submenu has 2TD…, and the front panel's second row has 2TD1/2TD2 lamps before SASI1/SASI2.
  2TD1/2TD2 開く also takes a ZIP, 7z or LZH archive or a `.2td.xz`/`.d88.xz`
  (M196): its `.2td`/`.d88` images are extracted, the first by name goes in,
  and 2TD1/2TD2 ディスク choose among the others. A dropped 2TD-format image
  (media type 50h, whatever its extension) goes into 2TD1/2TD2 when the drive
  count configures them, and 最近の起動 records the 2TD drives.
- The VA (VA1) ROM has no INT B9H, so VA sessions attach nothing. The
  PC-88VA-22 path for VA/VA2 (two drives on one controller) is not modelled.
- 3.5" 2DD/2HD media: the 2TD drive reads them and cannot write them.
  In the 2DD/2HD mode (control latch bit 7; bit 6 = 2HD) the controller is
  a uPD765 on the same two ports: SPECIFY, SENSE DRIVE STATUS,
  RECALIBRATE, SEEK, SENSE INTERRUPT STATUS, READ DATA and READ ID; WRITE
  and FORMAT end with ST1 NW (not writable), as the ROM refuses writes in
  that mode anyway. The slots take ordinary D88 images (media 00H/10H
  2DD, 20H 2HD), always read-only; the menu marks them "2DD 読み取り専用"
  or "2HD 読み取り専用". The ROM's BD driver tries 2TD, 2HD, then 2DD and
  reads the FAT ID byte, so MS-DOS 2DD/2HD disks show up as BD drives.
  A density mismatch (2HD media in the 2DD mode and the reverse, or
  2DD/2HD media in the 2TD mode) reads as a missing address mark.
- Guessed: which unit is the VA3's internal drive. The ROM boots only from
  BD0, and with both units present BD0 is the 1E0H unit; its descriptor
  also comes first with flag 00H (the 1F0H one has FFH). Taking 1E0H as
  internal keeps the internal drive BD0, the boot drive and the first
  2TD drive letter when an external drive is added. A published VA2/VA3
  expansion table agrees on the interrupts (INT0, IR3, external; INT1,
  IR5, internal) but lists DMA channel 3 as the 2TD's, which would point
  the other way (maintainer decision, 2026-11-29).
- Guessed: command timings (200us; seek 2ms + 100us per cylinder; no
  rotational latency), the meaning of the 20H parameters, READ ID returning
  the first ID of the current track, result bits the ROM ignores, a reset on
  the rising edge of bit 1 of the second port.
- `VAEG_TD2_TRACE` prints the port traffic to standard error.

### Image format

Standard D88 holds 164 tracks. vaeg's 2TD images keep the D88 header and
sector records but carry 480 track offsets:

| Offset | Size | Content |
|---|---|---|
| 00H | 17 | disk name |
| 11H | 9 | reserved |
| 1AH | 1 | write protect (bit 4) |
| 1BH | 1 | media type 50H (2TD; no D88 media uses it) |
| 1CH | 4 | file size |
| 20H | 480 x 4 | track offsets, logical track = cylinder * 2 + head, 0 = unformatted |
| 7A0H | | tracks of ordinary D88 sector records |

A new image is in the factory state: every sector ID present (N = 2), data
00H, 9,632,672 bytes. As in the user's guide, `FORMAT C:` under PC-Engine
makes it a data disk and `SYS C:` a system disk.

### Verification

- `vaeg_td2` (`tests/td2/model.c`): image indexing with single-mutation
  negatives, every command, the result positions the ROM checks, write
  protect, terminal count; ordinary 2DD/2HD D88 images and the uPD765
  side (ST3, seek and sense, multi-sector reads ended by terminal count,
  end of cylinder, not found, density mismatch, refused writes, READ ID,
  protocol switch).
- With the VA2 ROM and PC-Engine 1.1: the setup screen shows the configured
  drive count; `FORMAT C:` reports 9,297,920 bytes total and usable; after
  `SYS C:` the machine boots from the 2TD drive with no floppy and the 2TD
  drive is A:. With two drives (booted from a floppy) the internal drive is
  C: and lists the system disk made on it, and the external drive is D:.
- With the VA2 ROM and PC-Engine 1.1 booted from a floppy: a 2HD (PC-98
  1.25 MB) disk and a synthetic 640 KB 2DD disk in the 2TD drive list with
  `DIR`, and `TYPE` reads a file; `COPY` to the drive stops with the
  write-protect message and the image file is unchanged.

## Hardware Summary

NEC's [PC-88VA3 specification](https://support.nec-lavie.jp/support/product/data/spec/cpu/b049-1.html)
lists one built-in 3.5-inch 2TD drive with a formatted capacity of 9.3MB in
addition to the two standard 5.25-inch 2D/2HD drives. It also states that an
external 9.3MB drive requires the PC-88VA-22 interface board and that a VA3 can
use only one external drive.

Contemporary and later descriptions give the following geometry:

| Property | Reported value |
|---|---:|
| Form factor | 3.5 inch |
| Unformatted capacity | 12.5MB |
| Formatted capacity | 9.3MB marketing value |
| Surfaces | 2 |
| Cylinders | 240, numbered 0 through 239 |
| Sectors per track per surface | 38 |
| Bytes per sector | 512 |
| Encoding | MFM |
| Rotation | 360rpm |
| Formatted byte count | 9,338,880 bytes |

The byte count follows directly from the geometry:

```text
2 surfaces * 240 cylinders * 38 sectors * 512 bytes = 9,338,880 bytes
```

This is approximately 9.12MiB. The 12.5MB and 9.3MB figures are respectively
unformatted and formatted decimal marketing capacities.

The geometry and FAT12 use are independently summarized by the
[2TD technical entry](https://www.wdic.org/w/TECH/2TD) and a
[floppy technology overview](https://electrelic.com/electrelic/node/832).
The latter also notes that the unusually high track count required feedback
head positioning rather than a conventional open-loop stepper arrangement.
The later
[JIS X 6227 10MB 90mm media standard](https://kikakurui.com/x6/X6227-1997-01.html)
specifies 360rpm, MFM recording, and recorded servo positioning for the same
general class of high-capacity media. It specifies a later 255-track format,
however, so it corroborates the technology but not the exact VA3 geometry.
The exact drive mechanism, recording-density tolerances, and controller timing
must still be verified from a hardware manual or drive specification before
they are treated as emulator constants.

At 360rpm, one revolution takes about 166.67ms. Carrying 38 512-byte sectors
plus address marks, CRCs, and gaps in that period is consistent with a 1Mbit/s
controller data rate. This is an engineering inference, not yet a confirmed
PC-88VA controller specification.

## Model and Expansion Configuration

The VA3 contains one 2TD drive. The original VA and VA2 could use an external
PC-88T31 drive through the PC-88VA-22 9.3MB microfloppy interface board. The
PC-88VA-22 and PC-88T31 pairing is listed in a
[PC-8800 option-board index](https://www.je1vuj.net/pc88/boad.html), while the
VA3 external-drive requirement is stated directly in NEC's specification.

A [PC-88VA-22 hardware entry](http://pc88pc98.web.fc2.com/pc-8801etc/pc-88va-22.html)
adds that the PC-88T31-01 was a one-drive expansion for the PC-88T31 and
explicitly says that a VA3 cannot connect a second PC-88T31. Taken together,
this supports the following maximum configuration:

| Model | Built-in 2TD | External 2TD configuration | Apparent maximum |
|---|---:|---|---:|
| VA | 0 | PC-88T31 plus PC-88T31-01 expansion | 2 |
| VA2 | 0 | PC-88T31 plus PC-88T31-01 expansion | 2 |
| VA3 | 1 | One external PC-88T31; no second external unit | 2 total |

The source is a retrospective hardware catalog rather than an NEC manual, so
the two-drive limit for VA and VA2 should still be checked against a surviving
PC-88VA-22 or PC-88T31 manual. It is nevertheless stronger evidence than the
previous assumption that the optional path exposed only one 2TD drive.

An individual [VA3 hardware report](https://www.asayan-town.com/nec/pc-88va3/)
records the following resource assignment:

| Resource | Assignment in the report |
|---|---|
| Internal 2TD interrupt | INT1 |
| External 2TD interrupt | INT0 |
| 2TD DMA channel | DMA3 |
| Standard 5.25-inch FDD DMA channel | DMA2 |

This table is useful implementation evidence but is not a substitute for the
PC-88VA-22 or VA3 circuit documentation. In particular, the exact external
board I/O ports, interrupt-selection behavior, and whether every model uses
DMA3 identically remain unverified.

A [video posted on X](https://x.com/ume3fmp/status/1643944904178159616) shows
a 2TD disk being formatted on a real machine. It is rare footage of the drive
in use and a reference for the FORMAT progress display and its duration.

## Compatibility with Conventional Media

The 2TD drive could read conventional 3.5-inch 2HD and 2DD media. The
[PC-88VA2/3 retrospective](https://akiba-pc.watch.impress.co.jp/docs/column/retrohard/1319404.html)
reports this read compatibility. Secondary references state that conventional
2HD/2DD media was read-only in the 2TD drive.

This behavior should be modeled as a drive capability rather than as a property
of every mounted image:

- 2TD media: read and write, subject to image write protection.
- Conventional 2HD/2DD media in the 2TD drive: read-only.
- Standard 5.25-inch VA drives: retain their current independent behavior.

The exact set of accepted conventional 3.5-inch geometries must be verified.
It should not be inferred from all formats accepted by vaeg's existing generic
FDD layer.

## Current vaeg FDD Architecture

The current implementation models the standard VA 5.25-inch subsystem, not the
VA3 2TD device:

- `io/fdsubsys.c` is explicitly a mock-up PC-88VA FD subsystem. It exposes
  two drives and implements a subset of the intelligent subsystem commands.
- `io/fdc.c` and the global `fdc` state implement one uPD765A-style controller
  path for 2D, 2DD, and 2HD media.
- `fdd/fddfile.h` defines only `DISKTYPE_2D`, `DISKTYPE_2DD`, and
  `DISKTYPE_2HD` media classes.
- `fdd/fdd_d88.c` handles standard D88 images and rejects track indexes at or
  above 164.
- `fdd/newdisk.c` creates only 77-cylinder 2HD and 80-cylinder 2DD MS-DOS
  images.
- `machine/pccore.h` distinguishes VA1 and VA2 only. The active frontend presents the
  latter as `VA2/VA3`; there is no runtime `PCMODEL_VA3` hardware distinction.

The standard subsystem uses ports `0FCh` through `0FFh` for its main/subsystem
handshake and the VA FDC control path around `01B0h`. No separate 2TD controller
or image slot is bound.

The local `docs/tekumani/601FDD.TXT` material describes conventional floppy
BIOS operations and 2D/2DD/2HD modes. A search of the local technical-manual
set found no 2TD description. The required register-level information must
therefore come from another manual, ROM analysis, bus traces, or board reverse
engineering.

The current MAME PC-88VA source likewise defines `pc88va` and `pc88va2`, but no
VA3/2TD machine or device is present in the
[current PC-88VA driver](https://github.com/mamedev/mame/blob/master/src/mame/nec/pc88va.cpp).
MAME therefore does not currently provide a ready 2TD implementation to use as
a semantic reference.

## D88 Image Limitation

Standard D88 is not large enough to describe a complete 2TD disk. Its header
contains 164 track pointers, enough for up to 82 double-sided cylinders. A 2TD
disk requires 480 physical track entries:

```text
240 cylinders * 2 surfaces = 480 tracks
```

This is visible directly in `fdd/d88head.h`, where `_D88HEAD.trackp` has 164
entries, and in `fdd/fdd_d88.c`, where track indexes of 164 or greater are
rejected. Reusing standard D88 would either truncate the disk or require a
private incompatible extension and should not be done silently.

M33 proposed a fixed-size raw format. M174 uses the extended D88 layout
above instead (maintainer decision), which keeps sector IDs and per-sector
status and makes the format explicit through its media type.

A raw image cannot preserve weak bits, unusual address marks, per-sector CRC
errors, duplicated IDs, exact gap layout, or servo information. Preservation
of original media and copy protection needs a flux or other timing-aware image
format as a separate later scope.

## Required Emulator Boundary

The 2TD drive should not be added as a third entry that shares the existing
global FDC state without further analysis. The real machine can operate its
standard 5.25-inch subsystem and 2TD controller with different interrupt and
DMA resources. A correct design needs independently owned controller state.

A staged implementation should use these boundaries:

1. Add an explicit VA3 distinction or a separate 2TD hardware configuration.
   This must also represent the optional PC-88VA-22 path for VA and VA2.
2. Add a dedicated 2TD controller/device state with its own reset, IRQ, DMA,
   motor, seek, ready, write-protect, and rotational timing state.
3. Determine the actual register and command interface from the VA2/VA3 ROM,
   PC-88VA-22 documentation, or real-hardware traces before binding I/O ports.
4. Add up to two separately addressable 2TD media slots and a fixed-geometry
   raw backend. Do not overload the two standard FDD menu entries or
   `DISKTYPE_2HD`. Model the VA/VA2 external two-drive topology separately from
   the VA3 internal-plus-external topology.
5. Route the verified interrupt and DMA resources independently from the
   standard FDD subsystem.
6. Implement 2TD sector read first, followed by write and format after the
   on-disk FAT12/BPB layout is verified from genuine media.
7. Add conventional 2HD/2DD read-only compatibility only after the accepted
   geometries and controller mode-switch behavior are known.
8. Add rotational latency, 240-cylinder seek behavior, and format timing after
   functional controller compatibility passes.

The controller chip used by the VA3 has not been established by this research.
The later NEC uPD72070 documentation shows that a uPD765-compatible controller
can support 2TD, but its 1991 specification is not evidence that the 1988 VA3
used that chip. It may be used only as general controller background until the
VA3 hardware is identified.

## Image and Filesystem Acquisition

A reliable implementation needs at least one legally obtained known-good 2TD
image. Before using it as a reference, record:

- source hardware and drive model;
- imaging hardware and software;
- whether the capture is sector-level or flux-level;
- full file size and cryptographic hash;
- sector numbering and interleave;
- boot-sector BPB values and FAT type;
- whether both surfaces and all 240 cylinders were read;
- bad sectors, CRC errors, deleted-data marks, and retries;
- write-protect state and whether the disk is an original or user-formatted
  medium.

The published geometry identifies FAT12 use but does not prove the exact BPB,
media descriptor, FAT size, root-entry count, sectors per cluster, boot code,
or interleave used by PC-Engine. `newdisk.c` must not invent these values from
generic MS-DOS defaults.

## Automated Verification

ROM-less tests should cover:

- exact 9,338,880-byte image-size acceptance and all other sizes rejected;
- CHS/LBA conversion at the first and last sectors;
- cylinder 239, head 1, sector 38 access without integer truncation;
- independent standard-FDD and 2TD controller state;
- independent selection and bounds for both possible 2TD drives;
- reset, ready, motor, write-protect, IRQ, and DMA transitions;
- rotational wrap at 360rpm;
- 2TD read/write bounds and short-file handling;
- conventional 2HD/2DD write rejection in the 2TD slot;
- malformed-image handling without guest or host memory corruption.

The human gate should include:

- VA3 boot with the 2TD drive empty;
- mounting and listing a known-good 2TD system or data disk;
- reading files from the first and last cylinders;
- writing, remounting, and verifying a disposable 2TD image;
- formatting only after the genuine FAT12 layout is known;
- reading supported 2HD and 2DD media and rejecting writes to them;
- simultaneous use of the standard 5.25-inch drives and 2TD drive;
- both 2TD drives on VA/VA2, and the internal-plus-external pair on VA3;
- interrupt/DMA conflict checks for internal and external configurations;
- no behavior change when 2TD hardware is disabled.

## Open Questions

- What controller and drive model are used in the VA3 and PC-88T31?
- What are the 2TD controller I/O ports, registers, commands, and status bits?
- How do internal and external configurations select INT0/INT1 and DMA3?
- What are the exact 1Mbit/s clock, gap, interleave, seek, and servo timings?
- Which 2HD and 2DD geometries are accepted, and how is read-only behavior
  reported to software?
- What is the exact PC-Engine FAT12 BPB and boot-sector layout?
- Which image format can preserve original 2TD media beyond plain sectors?
- Is a distinct `PCMODEL_VA3` required, or should 2TD presence remain an
  independently configurable peripheral for VA/VA2 external-drive support?

M174 answered the I/O ports, commands and status bits the ROM uses, the
interrupt and DMA resources per controller, and the FAT12 layout from the
ROM's FORMAT; the rest stays open.
