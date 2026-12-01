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

# PC-8801 S-mode waits (M180)

At S (4 MHz) the main CPU of a PC-8801 family machine is slower than its
instruction times alone: it loses time to bus waits, and while GVRAM is
selected its memory accesses wait for the display. vaeg models both by time,
from the CRTC frame, not by averaged per-access constants. Task:
[`M180`](../agents/tasks/M180_8801_wait.md).

## Scope

The waits apply **only to the PC-8801 family models other than the VA
(the plain PC-8801 and the other models started from `extra/`, see
[PC-8801 machines](pc8801-machines.md)), and only at S (4 MHz)**.

| Machine and mode | Bus waits | GVRAM wait |
|---|---|---|
| PC-8801 family (not the VA), S | yes | yes |
| PC-8801 family (not the VA), H (8 MHz) | none | none |
| PC-88VA / VA2 / VA3, every mode (V1/V2 S or H, V3) | none | none |
| PC-8001 family (N, N80, N80SR) | none | none |

The code checks the independent main uPD780C being active, a PC-8801 model
(`memoryva_pc8801`), not the PC-8001 family (`memoryva_pc8001`) and S
(`pccore_88_standard()`), in `BusStall` and `GvramWait` of the main-CPU
bridge (`cpu/upd9002_upd70008.cpp`).

## Bus waits

| Item | Model |
|---|---|
| Share | 27% of the time (`N80_CRTC_BUS_SHARE`, 270 per mille) |
| When | always at S: whether the display runs or is stopped, and whether the text DMA (port 68h) runs or is stopped |
| Spread | evenly over the CRTC frame, in one slot per text byte (rows x (columns + 2 x attribute pairs); 25 x 120 = 3000 for the usual screen); each slot holds the bus for 27% of its length |
| Charge | at each bus cycle of the CPU (memory read or write, I/O), for the slots that started since its last one; the remainder carries |
| Monitor | the same 27% at 24 kHz and at 15 kHz |
| Effect | CPU-timed code runs about 1.37 times slower than without waits, whatever it executes |

Evenly spread waits keep CPU-timed tones at a steady pitch. A pause of the
waits in VRTC would make such tones warble at the frame rate, and a burst
at the start of each character row would roughen them.

Function: `n80_crtc_bus_stall()` in `io/n80_crtc.c`.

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

## Tests

- selftest `88-bus-share`: one frame takes 27%, half a frame half of it
  wherever it starts, the same with the DMA stopped, nothing on the VA.
- selftest `88-gvram-wait`: 30 clocks in the display period at 15 kHz, 16
  at 24 kHz, 3 in VRTC, none with the graphics off.
- selftest `88-beep`: 0/1 on the PC-8801, symmetric on the VA,
  free-running oscillator, silence when off.

## Status of the values

None of these values was measured on a PC-8801. The 27% share, the
GVRAM waits (30, 16 and 3 clocks) and the frame timings were chosen so that CPU-timed
sounds and speeds agree with the maintainer's memory of the plain
PC-8801 at V1S; that memory is the only check so far. All of them are to
be measured on the machines:

- the bus-wait share, and whether it changes with the display or the text
  DMA stopped, and in VRTC;
- the values of the GVRAM wait, whether the 24 kHz display halves it, and
  whether selecting GVRAM slows every access as modelled
  ([issue #91](https://github.com/nakatamaho/vaeg/issues/91)).

The PC-88VA's own V1S/V2S speed is a separate question
([issue #92](https://github.com/nakatamaho/vaeg/issues/92)).
