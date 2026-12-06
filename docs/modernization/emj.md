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

# EMS board: NEC-compatible or EMJ-compatible I/O (M176)

vaeg has one EMS board in the bus slot. Its memory is the EMS memory of the
configured capacity (1-15 MB); its I/O is one of two styles, chosen with
the capacity:

- **NEC-compatible**: ports 08E1h-08E9h, a 64 KB frame at C0000h-CFFFFh
  (`io/emsio.c`, M146).
- **EMJ-compatible**: the registers of the Melco (now Buffalo) EMJ series,
  such as the EMJ-4000, at 6nEEh-7nEFh with eight 16 KB windows
  (`io/emj.c`, `io/emjva.c`, unit test `tests/emj/model.c`, probe
  `tools/hardware/emj`).

Both styles use the same memory, so the capacity and the state file's
`EXTMEM` section are shared. Bank memory at 80000h-9FFFFh (the EMJ boards'
"bank + EMS" functions) is not modelled: vaeg's main memory already covers
640 KB, and the I/O bank memory has its own setting.

## EMJ-compatible registers

`n` is the board number (the EMJ boards' SW1 BOARD NO., 0-F).

| Port | Access | Meaning |
| --- | --- | --- |
| `6nEEh` | write | window select, bits 2-0 (8 windows) |
| `6nEEh` | read | `40h \| (map & 38h) \| window`, map = the selected window's map register |
| `6nEFh` | read | switch byte `n << 4 \| 4` (function 4: EMS only) |
| `6nEFh` | write | the selected window's segment high byte: the window starts at that value `<< 12` (C0h = C0000h) |
| `7nEEh` | read/write | map register, low byte |
| `7nEFh` | read/write | map register, high byte |

The map register holds all 16 bits written. Bit 15 maps the window; the
low bits are the 16 KB page. Up to 8 MB, page bits 8-0 are decoded and
pages 200h-3FFh repeat 000h-1FFh (as on the 4 MB EMJ-4000); above 8 MB,
bits 9-0. Pages beyond the capacity have no memory (reads FFh, writes are
lost). A word `OUT` to 7nEEh writes both bytes.

Windows are decoded in A0000h-DFFFFh only, and are visible only while the
system memory area selects the bus slot (port 153h SMBC bits 3-0 = 0, see
M146), like the NEC-style frame. Window 0 wins when two windows overlap.

## Not modelled

- The EMJ boards' bank + EMS and protect + EMS functions, wait settings
  and switch lever.
- Power-on contents of the registers (vaeg starts with every window
  unmapped).
- Both I/O styles at once, or several boards.

## Settings

Menu: 模擬 > 詳細設定… > EMS ボード… : 容量 (MB), I/O (NEC 互換 / EMJ
互換) and ボード番号 (SW1) for the EMJ style; applying resets the guest.
Configuration file keys `ExMemory` (MB, 0 = no board), `EMS_IO__` (0 NEC,
1 EMJ) and `EMJ_SW1_` (hex). State files keep the I/O style and the EMJ
registers in the `EMJSTATE` section; files without it keep the current I/O
setting.
