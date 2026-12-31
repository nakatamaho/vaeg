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

# PC-8801 and PC-8001 waits (M180, M181, M209, M210, M215)

The main CPU of these machines is slower than its instruction times alone:
it stops while the text DMA moves a byte, some models add a clock to memory
reads, and while GVRAM is selected its memory accesses wait for the display.
Tasks: [`M180`](../agents/tasks/M180_8801_wait.md),
[`M181`](../agents/tasks/M181_8801_port_sound.md),
[`M209`](../agents/tasks/M209_wait_tuning.md),
[`M210`](../agents/tasks/M210_n80_mkii_wait.md),
[`M215`](../agents/tasks/M215_sr_wait_profiles.md).

## Scope

| Machine and mode | Memory waits | Text DMA | GVRAM wait |
|---|---|---|---|
| PC-8801, mkII | M1: 1 clock (mkII also SW1-7, M209) | yes | yes |
| PC-8801mkIISR to MR, V1S | M1: 1 clock while the text is displayed, else none (M215) | yes | yes |
| PC-8801mkIISR to MR, V1H and V2 | none | none | none |
| PC-8801FH, MH, FA, MA, FE, MA2, PC-98DO | those measured on the MA (M209; the others M215) | in V1S | in V1S |
| PC-8801FE2, MC at 4 MHz | as the MA (M215) | in V1S | in V1S |
| PC-8801FE2, MC at 8 MHz (8MHzH) | none | in V1S | in V1S |
| PC-8001, PC-8001mkII | M1: 1 clock (M210) | yes | mkII only (M184) |
| PC-8001mkIISR (N, N80, N80SR) | none (M215) | yes | yes (M184) |
| PC-88VA, VA2, VA3 | separate model (M135, M209) | none | none |

Only the mkII and the MA were measured. The rest is `[INFERRED]`.
The memory waits are in `CurrentWaitProfile` and `MemoryWait` of
`cpu/upd9002_upd70008.cpp`, the text DMA in `n80_crtc_bus_stall()` of
`io/n80_crtc.c`.

## Published benchmark (M215)

Program 1-b of a [benchmark page](https://web.archive.org/web/20040828041520/http://cdlmaster.ld.infoseek.co.jp/data88/bench88.htm)
(primes up to 10000 in machine code; 24 kHz on the PC-8801, 15 kHz on the
PC-8001, 80 columns by 25 rows) was timed by its author on many machines.
Its instructions take 135,589,321 clocks, with 20,069,915 opcode fetches and
4,943,787 other instruction bytes. The same instructions were run in vaeg and
timed by the guest clock, with interrupts off:

| Machine and mode | Published (s) | vaeg (s) |
|---|---|---|
| PC-8801, mkII | 51.95 | 51.94 |
| mkII, text stopped | 38.97 | 38.98 |
| PC-8001mkII | 54.23 | 54.23 |
| same, text stopped | 38.97 | 38.98 |
| PC-8001mkIISR | 47.24 | 47.24 |
| same, text stopped | 33.95 | 33.95 |
| PC-8801mkIISR V1S | 51.95 | 51.94 |
| same, text stopped | 33.95 | 33.95 |
| PC-8801mkIISR V1H, V2 | 33.95 | 33.95 |
| PC-8801MA V2, 8 MHz | 20.10 | 20.11 |
| PC-8801MA V1S, 8 MHz | 25.81 | 25.65 |
| PC-8801MC V2, 8MHzH | 16.97 | 16.98 |
| PC-88VA V2 (not changed) | 14.54 | 12.69 |

The PC-8801MH gives the MA's times at 8 MHz, and 51.94 s in V1S at 4 MHz.
The PC-88VA is 12.8% too fast in this program; its cost table (M209) covers
other instructions, and this milestone does not change it.

The published times are the only evidence for the PC-8801mkIISR to MR and the
PC-8001mkIISR. On the MA in V1S at 4 MHz M209 measured the M1 wait with the
text stopped too; that rule is kept for the MA and the models that follow it.

Until M215 the mkIISR to MR, and the FH and later except the MA, lost a fixed
share of the time in V1S (27% with the text displayed, M180; 16% stopped,
M181), and had no memory wait at 8 MHz.

## PC-8001 family and PC-8801 (M210)

The text DMA moves the same number of bytes in every frame, whatever the
monitor, so its cost is counted per byte, not as a share of the display time.
Per text byte (rows x (columns + 2 x attribute pairs)) it takes **6 clocks at
4 MHz**. That one number gives all these measurements:

| Machine | Monitor, rows | Measured loss | 6 clocks a byte |
|---|---|---|---|
| PC-8801FH, 4 MHz, N and V1S (published measurement) | 24 kHz, 25 | 24.98% | 24.97% |
| same | 24 kHz, 20 | 20.35% | 20.35% |
| same | 15 kHz, 25 | 28.13% | 28.14% |
| same | 15 kHz, 20 | 22.16% | 22.16% |
| PC-8801mkII and MA, 4 MHz (M209) | 24 kHz, 25 | 28.0% of the display period | 27.96% |

M209 measured at 24 kHz only and kept 28% of the display period for 15 kHz and
20 rows too; at 15 kHz that was 22% of the frame instead of 28%.

The PC-8001, PC-8001mkII and mkIISR (N, N80, N80SR) and the plain PC-8801
use the PC-8801mkII's timing, but since M215 the PC-8001mkIISR has no M1 wait
`[INFERRED]`; none of them was measured:

| Item | Value |
|---|---|
| Opcode fetch (M1) | 1 extra clock |
| Text DMA | 6 clocks a text byte, in the display period only |
| Text stopped | none |
| IN 40h bit 5 (VRTC) | follows the same CRTC frame as the text DMA (not on the PC-8001) |

SW1-7 does not apply. The GVRAM wait below is unchanged. The PC-8001 has no
independent CRTC route: vaeg follows its writes to ports 50h, 51h, 64h and 68h
for the rows, the columns and whether the text is shown, and takes the DMA in
the display period of the VA's frame.

A tone made by a CPU loop is therefore low in the display period and high in
VRTC, once a frame. A PC-8001 game's melody note (a loop that toggles port 40h
bit 5), played in vaeg from N-BASIC at 80 columns and 25 rows:

| Machine | Monitor | Display period | VRTC | Mean |
|---|---|---|---|---|
| PC-8001 | 15 kHz | 958 Hz | 1497 Hz | 1079 Hz |
| PC-8001mkIISR (before M215, with the M1 wait) | 15 kHz | 958 Hz | 1497 Hz | 1076 Hz |
| PC-8801mkII | 15 kHz | 958 Hz | 1497 Hz | 1076 Hz |
| PC-8801mkII | 24 kHz | 1079 Hz | 1497 Hz | 1124 Hz |

The maintainer remembers it as C (1047 Hz) on a machine with a 24 kHz monitor.
Before M210 the PC-8001 played it at 1741 Hz without waits and the plain
PC-8801 at 1271 Hz, both without the wavering (calculated).

## GVRAM wait

| Item | Model |
|---|---|
| When | the graphics are displayed (port 31h bit 3) and GVRAM is selected in place of main RAM (a plane selected by ports 5Ch-5Eh, or the ALU) |
| Which accesses | every memory read or write of the CPU, opcode fetches and main-RAM addresses included, not only those to GVRAM |
| Display period, 15 kHz | 30 clocks (4 MHz) per access (`N80_CRTC_GVRAM_WAIT_DISPLAY`) |
| Display period, 24 kHz | 16 clocks per access (`N80_CRTC_GVRAM_WAIT_HIRES`): the 200-line graphics are read on every other raster only |
| VRTC | 3 clocks per access (`N80_CRTC_GVRAM_WAIT_VRTC`) |
| GVRAM not selected | none |

Code that draws with GVRAM selected slows down with it; code that runs with
main RAM selected, such as CPU-timed tones and delay loops, does not.

Functions: `memoryva_88_gvram_mapped()` in `memoryva/memoryva.c`,
`n80_crtc_gvram_wait()` in `io/n80_crtc.c`.

## Frame timing

Whether an access falls in the display period is decided at the access,
from the CPU's position in the CRTC frame (the machine time consumed in
the current slice), not averaged.

| Monitor | Frame (VRTC interval) | VRTC |
|---|---|---|
| 24 kHz | 18.05 ms (25 rows of 16 rasters) | 1.93 ms |
| 15 kHz | 16.02 ms | 3.505 ms |

The frame follows the monitor (the DIP switch and `Monitor15kHz`); the
PC-8001 family keeps 15 kHz.

## Beep

On the PC-8801 family (not the VA) the speaker takes the logic AND of a
free-running 2.4 kHz oscillator and BEEP (port 40h bit 5), a 0/1 signal
(`rategenerator88` in `sound/beepg.c`). A melody played by toggling BEEP
keeps its own pitch as the strongest component. The VA keeps its buzzer.

The port sound (port 40h bit 7) drives the speaker directly with a 0/1
level that software toggles, melodies included. Since M181 each edge is a
band-limited step (a Blackman-windowed sinc cut at 0.40 of the sampling
rate, 8 samples on each side, `portsound_generate` in `sound/beepg.c`).
Averaging the level over each sample, as before, folded the square wave's
harmonics above the Nyquist frequency back into the audible band about
29 dB below the tone, heard as rough, out-of-tune noise; they are now
about 70 dB below. The output is 8 samples late (0.36 ms at 22050 Hz).
Each edge steps toward an absolute level (0 or the amplitude), so an edge
lost at the end of a generation call cannot leave the level offset.

The position of every beep edge (port sound and BEEP) in samples is
computed from its CPU clock with a 64-bit ratio of sampling rate to clock
(`beep_clocks_to_position` in `sound/beepc.c`). Before M181 the ratio was
truncated to an integer in 1/65536 samples (180 instead of 180.92 at
22050 Hz and 7.9872 MHz), so edges drifted about 0.5% early within each
frame and jumped back at the next; that sawtooth added sidebands at the
frame rate about 22 dB below every harmonic, heard as a muddy tone.

## Tests

- selftest `88-bus-share`: 6 clocks a text byte in one frame on the PC-8801
  at S and on the PC-8001mkII; nothing with the DMA stopped, with the CRTC
  stopped, at H, or on the VA.
- ctest `vaeg_upd9002_brkem_upd70008`: the M1 wait and the text DMA of the
  PC-8001 family at either value of the VA's speed input, the four
  PC-8801FH losses, the mkIISR's M1 wait in V1S by the state of the DMA and
  the CRTC, and the waits of every model with the memory-wait item.
- selftest `88-gvram-wait`: 30 clocks in the display period at 15 kHz, 16
  at 24 kHz, 3 in VRTC, none with the graphics off.
- selftest `88-beep`: 0/1 on the PC-8801, symmetric on the VA,
  free-running oscillator, silence when off.
- selftest `88-portsound`: a square wave of 46.5 samples a period on the
  port sound folds less than -60 dB of its power at the Nyquist
  frequency, its mean level is half the amplitude, and a fall lost at
  the end of a call leaves no offset.
- selftest `beep-clock-position`: clocks convert to sample positions
  without the truncated ratio, over one call and over one frame.

## Status of the values

The memory waits and the text DMA were measured on a PC-8801mkII and a
PC-8801MA (M209); the other models borrow them or follow published times, as
the table under Scope says. The GVRAM waits (30, 16 and 3 clocks) and the
frame timings were chosen so that speeds agree with the maintainer's memory of
the plain PC-8801 at V1S. Still to be measured on the machines:

- the mkIISR to MR and the PC-8001mkIISR themselves;
- the values of the GVRAM wait, whether the 24 kHz display halves it, and
  whether selecting GVRAM slows every access as modelled
  ([issue #91](https://github.com/nakatamaho/vaeg/issues/91)).

The PC-88VA's own V1S/V2S speed is a separate question
([issue #92](https://github.com/nakatamaho/vaeg/issues/92)).
