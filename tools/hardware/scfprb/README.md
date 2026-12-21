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

# SCFPRB — F bits 5/3 after SCF/CCF on the PC-8801 main CPU (M208)

An N88-BASIC program with a Z80 routine (`scfprobe.asm`, loaded from DATA
lines at C000h). Synthetic data only. It loads A and F through
`PUSH BC; POP AF`, runs SCF, CCF or CPL after different preceding
instructions, and prints F afterwards for A bits 5/3 = 00/08/20/28 times
F bits 5/3 = 00/08/20/28, once with interrupts disabled (DI) and once
enabled (EI). Each case runs 64 times; `*` marks a case whose result
changed between runs.

The first line shows the conditions of the run: the N88-BASIC version
string at 79D5h (it tells the models apart) and the raw IN 31h (bit 7
V1/V2, bit 6 H/S) and IN 6Eh (bit 7 the clock, 1 = 4 MHz, FH and later).

| Row | Sequence |
|---|---|
| SCF, CCF | POP AF, then SCF or CCF |
| SCF2, CCF2 | the second of two SCF or CCF |
| CPL | POP AF, CPL |
| NSCF, NCCF | POP AF, NOP, then SCF or CCF |
| ZSCF, ZCCF | POP AF, LD SP,(nn), then SCF or CCF (ZEXALL's sequence) |

## Building

Assemble `scfprobe.asm` (any Z80 assembler; the binary is 244 bytes, byte
sum 34319 as line 40 of the BASIC program checks) and put the bytes in the
DATA lines of `SCFPRB.BAS.txt` (16 bytes a line). For the hardware runs the
program was saved as the ASCII file `SCFPRB` on a copy of an N88-BASIC
system disk, with `RUN"SCFPRB"` as the disk's start-up text (track 37,
sector 13: byte 1 the file count, then the text), so that it runs at boot.
The system disk is not part of this repository.

## Results (M208)

See [the M208 task](../../../docs/agents/tasks/M208_z80_scf_ccf.md).
