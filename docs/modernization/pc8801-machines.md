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

# PC-8801 machines (M113)

vaeg starts the PC-8801 models whose ROMs are found under `extra/<model>/`
(see [Extra ROMs](extra-roms.md)). Task:
[`M113`](../agents/tasks/M113_pc8801_machines.md).

## How it works

A PC-8801 model runs in the PC-88VA's V1/V2 mode — the VA hardware in its
8801-compatible configuration, set up by the VA firmware as for any V1/V2
boot (see [V1/V2 mode plan](v1v2-mode-plan.md)) — with the ROM images that
V1/V2 mode reads replaced by the model's ROMs:

| Role | Replaces | Without the role |
|---|---|---|
| `n88` | N88-BASIC at `varom1` 10000h-17FFFh | (required) |
| `n88_0`-`n88_3` | the four extension banks at `varom1` 18000h-1FFFFh | the bank reads FFh |
| `n80` | the N-BASIC ROM of N mode | no N mode |
| `disk` | the FDD unit's ROM (`vasubsys.rom`); a 2 KiB ROM repeats over 8 KiB | **no FDD unit**: ports FCh-FFh read FFh and the unit does not run |
| `kanji1`, `kanji2` | the VA font image behind ports E8h/E9h and ECh/EDh | the port reads FFh |
| `font`, else `kanji1` 1000h-17FFh | the 8x8 characters | the VA's 8x8 characters |
| `jisyo` | the dictionary banks (ports F0h/F1h) | the window reads FFh |

The VA firmware and the VA ROM set are therefore still needed; so is
everything else the VA's compatibility mode provides (TSP text in uPD3301
emulation, the sub-CPU FDD unit, sound). Differences between the VA's
compatibility mode and a PC-8801 remain. (M129 had modelled one, the uPD3301
whole-screen reverse with monochrome graphics; M139 removed it, as a
PC-8801mkIISR reverses as the VA does.)

### 88Behavior (M216)

The bundled [PC88Behavior](../../extra/88Behavior/README.md) set is the
exception: it runs on the same V1/V2 hardware, but neither the VA firmware nor
any VA ROM takes part, whether the VA ROMs are present or not.
`io/n88boot.c` sets the machine up at reset and starts the ROM set in the
uPD70008 mode:

- the memory switches' defaults when there are none, the CPU's internal units,
  the timers, and the mode and clock registers;
- the TSP, one text screen, graphics screen 0 and both palette sets;
- the uPD8259, so that the uPD8214's interrupts reach the CPU;
- while it runs, ports 52h-5Bh (background, overlay, palette), which on the VA
  the firmware handles.

It is chosen with `起動 -> PC-88VA2/VA3 -> 88Behavior`,
`起動 -> PC-88VA -> 88Behavior` (on the PC-88VA model; `--model va`) or
`起動 -> PC-8801/8001 -> 88Behavior` (English: `Boot`), or with
`--extra-machine 88Behavior`. When the VA ROM set is not complete, and neither
the command line nor the configuration names a machine, vaeg starts it in V2 mode
at 8 MHz for that session; the configuration is not changed unless a machine is
then chosen in the menu. State files load only between 88Behavior sessions, not
to or from another machine.

Limits that come from this ROM set:

- Disks that load N88-DISK-BASIC, or call routines inside the official ROMs,
  do not run: this ROM set does not have those routines.
- It drives the 24.8 kHz, 400-line screen only, so the 15 kHz monitor setting
  has no effect.
- Its FDD unit program waits only about 13 ms for the FDC. The head load and
  the rotation of the disk therefore take no time in this mode (READ ID goes
  through the track in order); seeks still do.
- With a disk that does not boot in drive 1 at the start, BASIC does not
  appear. Put a data disk in drive 2, or insert it after the start. The web page
  has a check box that leaves drive 1 empty.
- File names need the drive number, as in `save "2:name",a`; programs are saved
  and loaded as text (`,a`).
- Software for the real N88-BASIC is not guaranteed to run.

### pbios (M216)

*pseudo bios* (pbios), by cisc, is a free replacement of the PC-8801's boot ROM
for emulators. It has no BASIC: it starts a part of the software that does not
use BASIC. Its text says that it is free software but gives no terms for
passing it on, so vaeg does not include it.

Put its `n88.rom` and `disk.rom` in `extra/pbios/`. `pbios` is listed under
`88Behavior`, at the bottom of the same menus, and without the files says where they
go; the option is `--extra-machine pbios`. It starts as
88Behavior does, without the VA firmware. The characters and the kanji it lacks
come from the bundled 88Behavior set unless `extra/pbios/` has its own
`kanji1.rom`, `kanji2.rom` or `font.rom`.

- Insert the disk in drive 1 before the start.
- `HALT` or `STOP` in the corner of the screen is a message of pbios: the
  program called a routine that it does not have, or the boot failed.
- pbios never starts the drive motors, which on vaeg also drive the FDC's
  interrupts, so `io/n88boot.c` starts them at reset.
- State files load only between pbios sessions on the same VA model.
- Without `disk.rom` it does not start.

### Extended bank RAM (M103e, M216)

V1/V2 mode, and every PC-8801 model run in it, has the banked RAM of the
PC-8801-02N: port E3h selects a 32 KiB bank, and port E2h maps it at
0000h-7FFFh for reading (bit 0) and writing (bit 4). On the VA the hardware's 16
banks (512 KB) are main RAM 20000h-9FFFFh.

`模擬 -> 詳細設定 -> V1/V2 拡張バンク RAM` (English: `Emulate -> Advanced
settings -> V1/V2 extended bank RAM`; `V1V2_Extended_RAM` in the configuration,
in KB) sets the capacity from the next reset:

- `なし` (`None`, 0): nothing is mapped, and E2h and E3h read FFh. The PC-8801-17
  Video Art Board, when on, still answers as its own card.
- 384 KB is the default (M216, maintainer): NEC describes the PC-88VA's V1/V2 mode
  as a PC-8801 system with 384 KB of RAM as standard (NEC Technical Journal,
  Vol. 40 No. 3, 1987, "パーソナルコンピュータPC-88VA"). That is E3h banks 0-11.
- 128 KB, 256 KB, and 512 KB, as up to M215. Banks that are not there, or that
  `メインメモリ容量` leaves out, read FFh and ignore writes.
- 1, 2, 4 and 8 MB: an extension of vaeg; no real machine or board is modelled.
  E3h's upper bits, unused on the hardware, select banks 16-31, up to 255 with
  8 MB. Software uses them only if it looks for bank numbers above 15.

Bits of E3h that no bank uses read 1. A state file records the capacity and the
contents, and loading it restores both until the next reset; a file from before
M216 has 512 KB. Versions before M216 do not restore the added banks.

### Base VA model and modes

| Model directory | Base | Modes offered |
|---|---|---|
| PC-8801, PC-8801mkII | VA2 | V1, N |
| PC-8801mkIISR, mkIITR, mkIIFR, mkIIMR | VA2 | V2, V1H (greyed), V1S, N |
| PC-8801FH, MH, FA, MA, FE, MA2, FE2, MC, PC-98DO | VA2 | V2 (8MHz), V2 (4MHz), V1H (8MHz), V1S (4MHz), N |
| PC-88VA | VA | V2H, V2S, V1H, V1S |
| PC-88VA2 | VA2 | V2H, V2S, V1H, V1S |

H and S are mode selections; entries before FH/MH offer S only. On these
machines V2 has no S/H (it always runs as H) and the clock is a separate
switch, so from the FH on the labels name the mode and the clock that vaeg's
one H/S setting gives with it (M195, maintainer 2026-12-07). The other
combinations (V1S at 8 MHz, V1H at 4 MHz) are not selectable yet. M132 imports
PR #55's source/history, then corrects reset/first-boot identification, V3
isolation and native-wait accounting. In 88 mode the nominal base is 7.9872 MHz
in H, 3.9936 MHz in S, before optional multiplier/speed adjustments. This is
implemented emulator policy, not newly calibrated hardware timing; G132 is
pending. See the [H/S and status design](v1v2-hs-clock-status-plan.md).
M131 preserves the VA ROM's IN31 value in both selections (F9h for V1,
79h for V2) and keeps fast text available in V1S, as measured on VA/VA2.
Do not restore the former IN31 bit-6 masking when integrating the proposal.
N needs `n80`. Sound is the base model's (the
VA2's OPNA; its first half is OPN-compatible); the original PC-8801 has no
FM sound, which is not modelled. The PC-8001 family (M114) uses the internal
N-ROM startup route (below); that route name does not identify the BASIC subtype. `PC-88VA` and `PC-88VA2` are
PC-8801-layout sets taken from the VA ROMs (`n88`, banks, `disk`, `kanji1`,
`kanji2`, `font`, `jisyo`; no N-BASIC).

## S-mode waits (M180)

At S the PC-8801 models (not the VA) run with bus waits and, while GVRAM
is selected, a wait on every memory access;
H, the VA and the PC-8001 family do not. See
[PC-8801 S-mode waits](pc8801-s-mode-waits.md).

## PC-8001 family (M114)

The PC-8001, PC-8001mkII and PC-8001mkIISR use the N-ROM route of the VA2's
V1/V2 backend with their own BASIC ROM (`n80`, `n80_2`, `n80_2sr`) in place
of a PC-8801's; a 24 KiB PC-8001 ROM leaves the 6000h-7FFFh socket reading
FFh. The VA's N88-BASIC stays. These BASICs program the CRTC for a 15 kHz
monitor, so the machine runs with SW1 at 15 kHz. Port 31h has its
PC-8001mkII meaning: N-BASIC and 200 lines stay selected. There is no FDD
inside; `disk.rom` gives the external unit. The mkII's own graphics modes
and its expansion ROM bank are not modelled; the mkII and mkIISR start their
N-80 BASIC. The maintainer specifically reports N80-BASIC boot on mkII.
That boot is not evidence that its model-specific graphics or N80SR switching
are implemented. mkIISR N/N80/N80SR functionality and runtime subtype switching
require separate verification. M132 reports the selected formal machine, turns
both V1/V2 lamps off for a live N-ROM selection, and uses `N/N80` or
`N/N80/N80SR` where the running subtype is not reliably distinguished. It does
not infer a running BASIC from strings found in its ROM. The concrete remaining
work is tracked in the [design backlog](v1v2-hs-clock-status-plan.md#pc-8001系の観測と積み残し).

## Starting a model

- `模擬 -> 起動 -> PC-8801/8001 -> <model>`: the entries `V2H` ... `V1S` (from the FH on
  `V2 (8MHz)` ... `V1S (4MHz)`)
  and `N` (per model since M195), reset into that model; `ROM` lists its files and
  revisions. A model with missing roles (不足あり) still starts; only a
  model without `n88.rom` cannot. Choosing a PC-88VA/VA2 entry under `起動`
  goes back to the VA.
- The configuration keeps the model in `ExtraMachine`; `最近の起動` records
  it. The window title and 情報 -> More show the running model.
- Command line: `--extra-machine <model>` starts it for the session, in V2
  where the model has V2 and in V1 otherwise.
- A model whose `n88.rom` is gone when the machine resets falls back to the
  VA ROMs with a warning.

## Verification

Selftest `PC-8801 machine` (synthetic ROM files): the replaced images, the
2 KiB FDD ROM repetition, no FDD unit without `disk.rom`, absent banks,
kanji ROMs in port order, the 8x8 characters from `kanji1.rom`, a missing
dictionary, 自動 started as V1/V2, and an incomplete directory leaving the
VA ROMs; the model profiles. With a ROM set matching MAME's `pc8801ma`, V2
BASIC reaches `Ok` with the MA's banner, a V2 disk boots, and N mode
starts its N-BASIC. (Statement approved by the maintainer, 2027-01-01.)
