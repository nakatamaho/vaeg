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

# EMJPROBE — EMJ-series EMS board on the PC-88VA (M176)

`EMJPROBE.COM` checks a Melco/Buffalo EMJ-series EMS board in a PC-88VA bus
slot without any EMS driver. It uses synthetic data only and names the
machine (F000:FFFEh) on every run; results go to the screen and are
appended to `EMJPROBE.TXT`.

```sh
tools/hardware/emj/build.sh [--msdos4 msdos4-pc88va-2hd.d88] OUTPUT.d88
```

builds the probe with NASM and a bootable MS-DOS 4.0 disk (the
msdos4-va.2 release files, `EMJPROBE.COM`, `README.TXT` from
`readme-disk.txt`). The disk stays outside the repository.

| Command | What it does |
| --- | --- |
| `EMJPROBE` | Reads only: ports 152h/153h, 0000:0470h, and 6nEEh/6nEFh/7nEEh/7nEFh for slots n = 0..F |
| `EMJPROBE ID n` | Board n: unmaps, writes 08h/00h to 6nEEh and 01FFh/0000h to 7nEEh with 6nEEh read back, 00h/FFh to 7nEFh read back |
| `EMJPROBE WIN n [ss] [pp]` | Sets 153h's system memory bank to the bus slot, window 0 at ss00h (default C0), maps pages pp and pp+1 (default 40h, 41h), writes `EMJa`/`EMJb`, reads them back and unmapped, restores the bytes and 153h |
| `EMJPROBE BANK [b]` | Reads only, interrupts off: 9000:0000 before, with bank b (default 8) through 10ECh = FFh / 00ECh = b, and after 10ECh = 00ECh = 00h |
| `EMJPROBE TBANK [b]` | Writes, interrupts off: saves 9000:0000 in bank 0 and bank b, writes `EMJk` in bank b, reads it back from bank 0 and bank b, writes both banks' bytes back; reports PASS (switched), NO-SWITCH, NO-WRITE or LOST |
| `EMJPROBE XMAP [b]` | Writes, interrupts off: markers at 8000:0000 and 8400:0000 of bank b (default 8), then every page 0..3FFh through window 0 at C0000h (153h on the bus slot); lists the pages that show each marker; writes the bank bytes back |
| `EMJPROBE EWIN n [pp]` | As `WIN n E0 [pp]`, but opens E0000h-EFFFFh to the bus slot through port 152h (ROM0 bank F) instead of 153h; restores 152h |
| `EMJPROBE PAGES` | Writes, interrupts off: tag `p xor A5C3h` in the first word of pages 3FFh..0, read back 0..3FFh; prints the ranges of pages that kept their own tag and their count; restores every word |
| `EMJPROBE REG n` | Board n: 6nEEh read back after selecting windows 0..7, then window 0 at C0h (153h untouched) and a fixed list of 7nEEh words, each followed by reads of 6nEEh and 7nEEh; ends unmapped |

The register model under test is recorded in
[docs/agents/tasks/M176_emj4000s.md](../../../docs/agents/tasks/M176_emj4000s.md).
In vaeg without an EMJ model every slot reads FFh and `WIN` reports FAIL.
