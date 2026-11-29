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

# Melco/Buffalo EMJ-4000 EMS board (M176)

The EMJ-4000 is a 4 MB C-bus EMS board of Melco (now Buffalo), also usable
as bank memory. vaeg models it as a bus-slot board, separate from the NEC
EMS board of `io/emsio.c` (ports 08E1h-08E9h). Sources: `io/emj.c` (the
board, plain C99), `io/emjva.c` (I/O and memory maps), unit test
`tests/emj/model.c`, probe `tools/hardware/emj`.

## Switches

| Switch | Meaning |
| --- | --- |
| SW1 BOARD NO. | `n` in the port numbers below (0-F) |
| SW2 FUNCTION SEL. | 4 or C: EMS only; 5, 6, 7: bank + EMS for 512, 384 and 128 KB of main memory; D: bank + EMS |

SW2 = 0, 1, 8 and 9 (protect memory + EMS) are not modelled: the PC-88VA
has no address space above 1 MB for them. vaeg's default is SW1 = 0,
SW2 = 5.

## Registers

| Port | Access | Meaning |
| --- | --- | --- |
| `6nEEh` | write | window select, bits 2-0 (8 windows) |
| `6nEEh` | read | `40h \| (map & 38h) \| window`, map = the selected window's map register |
| `6nEFh` | read | switch byte `SW1 << 4 \| SW2` |
| `6nEFh` | write | the selected window's segment high byte: the window starts at that value `<< 12` (C0h = C0000h) |
| `7nEEh` | read/write | map register, low byte |
| `7nEFh` | read/write | map register, high byte |
| `00ECh` | write | bank number |
| `10ECh` | write | bank enable (FFh on, 00h off) |

The map register holds all 16 bits written. Bit 15 maps the window; bits
8-0 are the page (16 KB). Page bit 9 is not decoded, so pages 200h-3FFh
repeat 000h-1FFh; pages 100h-1FFh have no memory on a 4 MB board (reads
FFh, writes are lost). A word `OUT` to 7nEEh writes both bytes.

Windows are decoded in A0000h-DFFFFh only, and are visible only while the
system memory area selects the bus slot (port 153h SMBC bits 3-0 = 0, see
M146), like the NEC board's frame. Window 0 wins when two windows overlap.

## Banks (SW2 = 5, 6, 7, D)

With 10ECh = FFh and 00ECh = b (b not 0), 80000h-9FFFFh shows board memory
at b x 128 KB, the same memory as pages 8b to 8b+7. Bank numbers are
decoded like pages (bank 48h = bank 08h; banks 20h-3Fh have no memory on a
4 MB board). 00ECh is also the PC-88VA's second-level kanji ROM port: both
devices see the write; reads of 00ECh stay with the kanji ROM.

With bank 0, 80000h-9FFFFh is main RAM. When the main RAM is smaller than
the address (main RAM 512 KB, SW2 = 5, 6 or 7), the board fills
80000h-9FFFFh. **Guess:** with board memory at the same address
(80000h-9FFFFh of the board, pages 20h-27h). 60000h-7FFFFh and lower fills
for SW2 = 6 and 7 are not modelled.

## Not modelled

- Wait settings and the switch lever.
- Power-on contents of the registers and memory (vaeg starts from zero;
  windows unmapped).
- Several EMJ boards at once.

## Settings

Menu: 模擬 > 機種の構成 > EMJ-4000 EMS ボード… (applying resets the
guest). Configuration file keys `EMJ_Use_`, `EMJ_SW1_`, `EMJ_SW2_` (hex).
State files carry the registers and the 4 MB in the `EMJSTATE` section;
files without it leave the board as the current setting made it.
