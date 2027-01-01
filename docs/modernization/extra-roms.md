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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# Extra ROMs: PC-8801 and PC-8001 families

M112 lets vaeg find user-supplied ROMs of the PC-8801 and PC-8001 families,
check them, name them, and remember which revision of each ROM to use. M113
starts the PC-8801 models from them ([PC-8801 machines](pc8801-machines.md));
the PC-8001 family follows in M114. Task:
[`M112`](../agents/tasks/M112_extra_roms.md).

No ROM of a real machine is provided by this repository. Dump ROMs from
hardware you own. The one set that comes with vaeg is the free PC-8801
compatible ROM set [PC88Behavior](../../extra/PC88Behavior/README.md) (M216),
in `extra/PC88Behavior/` beside the program. It is listed as `88Behavior`,
also when the ROM directory is elsewhere, runs as an FH or later model (V2,
V1H and V1S at 8 and 4 MHz) and has no N mode: its `n80.rom` is a part of its
BASIC. It needs no other ROM, and vaeg starts it by itself when the VA ROMs are
missing; see [88Behavior](pc8801-machines.md#88behavior-m216).

`extra/pbios/` takes the free boot ROM *pseudo bios* (pbios) by cisc, which is
not part of vaeg: download `pbios00.lzh` from
<http://retropc.net/cisc/m88/download.html> and put its `n88.rom` and `disk.rom`
there. See [pbios](pc8801-machines.md#pbios-m216).

## Layout

The ROM directory is the one holding the VA ROMs (beside the executable, or
`--roms`). Below it:

```text
extra/
  PC-8801MA/
    n88.rom  n88_0.rom ... n88_3.rom  n80.rom  disk.rom
    kanji1.rom  kanji2.rom  jisyo.rom
  PC-8001/
    n80.rom  n80_v1.01.rom  n80_v1.02.rom  font.rom
```

- One directory per model, named after it: `PC-8001`, `PC-8001mkII`,
  `PC-8001mkIISR`, `PC-8801`, `PC-8801mkII`, `PC-8801mkIISR`,
  `PC-8801mkIITR`, `PC-8801mkIIFR`, `PC-8801mkIIMR`, `PC-8801FH`,
  `PC-8801MH`, `PC-8801FA`, `PC-8801MA`, `PC-8801FE`, `PC-8801MA2`,
  `PC-8801FE2`, `PC-8801MC`, `PC-98DO`, and (M113) `PC-88VA` and `PC-88VA2` for PC-8801-layout sets
  taken from the VA ROMs. Other directory names are listed as an unknown
  model.
- One file per role, named after the role (case does not matter).
- Revisions of a role: `<role>_v<label>.rom`, for example `n80_v1.01.rom`.
  The plain `<role>.rom` is the default.
- A combined 112 KiB or 88 KiB `PC88.ROM`, as used by other emulators, may
  be placed in a model directory instead; it is split (below). A plain
  `<role>.rom` takes precedence over the part of `PC88.ROM`, which in turn
  takes precedence over `<role>_v<label>.rom` files.

### Roles

| Role | Size | Contents |
|---|---|---|
| `n88` | 32 KiB | N88-BASIC main ROM (its banner gives the V1 version) |
| `n88_0` ... `n88_3` | 8 KiB each | N88-BASIC banks at 6000h; `n88_2` carries the V2 banner |
| `n80` | 32 KiB (24 KiB on the PC-8001) | N-BASIC |
| `n80_2` | 32 KiB | PC-8001mkII ROM (N-BASIC and N80-BASIC) |
| `n80_2sr` | 32 KiB | PC-8001mkIISR ROM |
| `n80_3` | 40 KiB | N80SR-BASIC (32 KiB) and its IE bank (8 KiB) |
| `e8` | 8 KiB | Optional mkII/SR fourth-ROM socket input; X88000-compatible name, not a verified MAME filename |
| `disk` | 2 or 8 KiB | FDD unit ROM |
| `kanji1`, `kanji2` | 128 KiB each | JIS level 1 and level 2 kanji |
| `jisyo` | 512 KiB | kana-kanji dictionary |
| `cdbios` | 64 KiB | CD-ROM BIOS (PC-8801MC) |
| `font`, `font80sr`, `fonthira` | 2 (or 4, of which the first 2 are used), 4, 2 KiB | 8x8 character ROMs of the PC-8001 family and the PC-8801 |

M144a accepts optional `e8.rom` by explicit maintainer approval. The source
reference is X88000 1.5.3's fourth-ROM loading and 6000h–7FFFh bank mapping,
not an independent physical-machine qualification. An absent socket reads FFh;
it does not fall back to unrelated ROM contents. It is not added to the
required-role lists or the MAME identity table. M144a's production banking
integration is under development; loading these ROMs does not yet qualify
full SR graphics, guest I/O trapping or SR startup.

For SR glyphs, the complete `font80sr` input takes precedence. If it is
absent, the loader accepts `fonthira` for the second 2 KiB glyph bank. Port 33h bit 4 selects it while
ordinary ANK and PCG precedence remain unchanged. This accepted-input alternative
is not a claim that MAME's complete set omits either file. Disk BASIC also needs
the optional external FDD-unit `disk` ROM; mounting a disk image alone does not
supply that device's firmware.

### Roles each model needs

The requirements follow MAME's ROM definitions, with two maintainer
corrections: the PC-8801 does not need `disk` (its FDD is the external
PC-80S31), and the PC-8801mkII needs `disk` and `kanji1` (every mkII model
carries the FDD ROM; a model 10 runs a drive once one is fitted).

| Model | Required |
|---|---|
| PC-8001 | `n80`, `font` |
| PC-8001mkII | `n80_2`, `font` |
| PC-8001mkIISR | `n80_2sr`, `n80_3`, `font`, either `font80sr` or `fonthira` |
| PC-8801 | `n88`, `n88_0`, `n80`, `font` or `kanji1` |
| PC-8801mkII | `n88`, `n88_0`, `n80`, `disk`, `kanji1` |
| PC-8801mkIISR, mkIITR, mkIIFR | `n88`, `n88_0`-`n88_3`, `n80`, `disk`, `kanji1` |
| PC-8801mkIIMR, FH, MH, FA, FE, FE2 | as mkIISR, and `kanji2` |
| PC-8801MA, MA2 | as MH, and `jisyo` |
| PC-8801MC | as MA, and `cdbios` |
| PC-98DO | `n88`, `n88_0`-`n88_3`, `n80`, `disk` |
| PC-88VA, PC-88VA2 | `n88`, `n88_0`-`n88_3`, `disk`, `kanji1` |

A model with a missing role is shown as 不足あり; its ROMs are still listed,
and (M113) it can still be started as long as it has `n88`.

## Checks and names

Any revision is accepted. A ROM is checked only for the size of its role and
for not being blank (every byte equal); a file that fails, or whose name
names no role, is listed as not used, with the reason.

Each ROM is shown with, in order of preference:

1. MAME's BIOS label when MAME lists its SHA-1 with one (for example
   "N-BASIC v1.01");
2. its version banner, read from the ROM ("N-88 BASIC Version 1.9",
   "PC-8001 BASIC Ver 1.3 + N-80 BASIC Ver 1.0" when one ROM holds two
   BASICs);
3. its size.

When two files of a role would read the same but differ in content, the
first eight hex digits of their SHA-1 are added. Equal banners do occur
with different contents (two PC-8001 "Ver 1.0" ROMs, two N-BASIC "Ver 1.8"
ROMs, three N88 V2 "2.3" ROMs), so a banner alone does not name a revision.

MAME defines no ROMs for the mkIITR, FE and FE2 (their machine entries are
commented out), so their files are never shown as MAME matches; their
required roles follow the mkIISR and the FA.

### MAME's published values

`sdl2/extrarom_mame.inc` lists the SHA-1, machine, file name, BIOS label and
BAD_DUMP mark of every ROM in MAME's `src/mame/nec/pc8001.cpp`,
`src/mame/nec/pc8801.cpp` and `src/devices/bus/nec_fdd/pc80s31k.cpp`. It is
generated by `tools/pc88va/extrarom-mame-table.py` from those files at the
MAME revision recorded in its header; no MAME code is used. When one SHA-1
appears under several MAME machines, the entry of the model directory's own
machine is preferred.

A match is not marked; it names the ROM and is a reference only, not proof
of a good dump: MAME's declared values for the original PC-88VA's
`vafont.rom` and `varom00.rom` differ from confirmed readbacks
([VA ROM dump notes](va-rom-dump-notes.md)). (Statement approved by the
maintainer, 2027-01-01.) A ROM MAME does not list is
accepted and marked "MAME と不一致"; one MAME marks BAD_DUMP is marked so.

## Combined PC88.ROM

Other PC-8801 emulators accept one combined file with this layout:

| Offset | Size | Part |
|---|---|---|
| 00000h | 32 KiB | `n88` |
| 08000h | 8 KiB | last 8 KiB of `n80` (6000h-7FFFh) |
| 0A000h | 8 KiB | copy of `n88` 6000h-7FFFh (not used) |
| 0C000h | 4 x 8 KiB | `n88_0`-`n88_3` |
| 14000h | 8 KiB | `disk`; a 2 KiB ROM is padded with FFh and is taken as 2 KiB |
| 16000h | 24 KiB | first 24 KiB of `n80` (0000h-5FFFh) |

An 88 KiB file ends before 16000h and has no `n80`. Blank parts are not
used. The original PC-88VA's ROM file of the same 112 KiB size does not
follow this layout; do not place it here.

## PC-8001 BASIC startup selection

The mkII model submenu offers **N** and **N80**; mkIISR additionally offers
**N80SR**, disabled when the SR ROM role is missing. Selecting an entry resets
the machine. This is an explicit startup choice, not emulation of the physical
SHIFT/CTRL reset-key sampling interval or a claim about SR DIP electrical polarity.

`N80BasicMode` in the configuration selects `0` (automatic, the default), `1`
(N), `2` (N80), or `3` (N80SR). Automatic retains the previous policy: base
PC-8001 uses N, mkII uses N80, and mkIISR uses SR when its full SR role is present,
otherwise N80. The required base BASIC role must still be supplied. An unsupported
request after role loading emits a warning and applies automatic selection; it
must not be interpreted as successfully starting the requested unavailable mode.
`BootMode=2` remains the internal VA-to-N-family bootstrap route, not the choice
between these interpreters.

The applied choice is independent of later configuration changes and guest ROM
bank switching. Port 30h reports the applied startup switches; port 33h remains
the live SR bank/mask latch. SAV uses an optional one-byte `N80BOOT` section;
files without it retain historical automatic selection. Recent-boot records
retain the applied choice in an additional final field; older records default
to automatic. Older application versions may ignore the extended history rows.
The running-mode status still distinguishes live SR mapping from the ambiguous
shared N/N80 ROM family; it does not infer the current interpreter solely from
the startup choice.

## Selecting revisions

`模擬 -> 起動 -> PC-8801/8001 -> <model> -> ROM` lists the model's missing
roles and its files; the directory is scanned (SHA-1) each time the
起動 menu opens. A role with several files becomes a submenu of its
revisions; the choice is stored per model and role in the configuration key
`ExtraROMSelect` (`<model>/<role>=<revision>;...`). Hovering an entry shows
its file, size, SHA-1, banner and MAME name. A file changed after the scan
is not read until the menu is opened again.

The start entries of a model (M113) are in the same model submenu.
Since M195 they use the model's own labels, written without a space
everywhere: `V1` on the PC-8801 and mkII; `V2`, `V1H` and `V1S` from the
mkIISR to the MR (vaeg runs these models without an H/S setting at S, so
`V1H` is shown greyed); and `V2 (8MHz)`, `V2 (4MHz)`, `V1H (8MHz)`,
`V1S (4MHz)` from the FH on. These machines have no V2S/V2H: V2 always runs
fast and the 4/8 MHz clock is its own switch, which vaeg's one H/S setting
moves with the mode, so the label names both. About writes the clock after
the mode ("emulating PC-8801MA V2 mode (8MHz)"). The VA keeps `V2H`, `V2S`,
`V1H`, `V1S`. The status bar, the recent-boot list and the VA's own 起動 entries
use the same labels. Only the labels changed; how a model runs is
unchanged.

## Command line

`vaeg --list-extra-roms [--roms DIR]` prints the same information (one line
per file: role, file, size, SHA-1, name, MAME name, `*` for the file in use)
and exits.
