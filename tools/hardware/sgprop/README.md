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

# SGPROP: SGP 1-bpp expansion on a machine

`SGPROP.COM` runs under PC-Engine or MS-DOS on a PC-88VA, VA2 or VA3. It
expands a 1-bpp pattern to 4, 8 and 16 bpp with each of the sixteen SGP
operations, with TP=0 and TP=1, in main RAM (`M`) and graphics memory (`G`),
and with PATBLT for 16 bpp (`MP`, `GP`). It shows the table and writes it to
`SGPROP.TXT` on the current drive. It does not change the screen mode; it uses
the last 64 bytes of graphics memory and restores them.

Build: `nasm -f bin -o SGPROP.COM sgprop.asm`

The colour is S=3 and the old destination D=5. The first column of digits is
for source bits that are one, operations 0 to F from the left; the second is
for zero bits. `F000:FFFE=` is FFFF on the VA, FFFE on the VA2 and VA3, FFFD on
a VA with the version-up board.

By the manual, every `bit=1` row reads `0145236789CDABEF`. A PC-88VA and a
PC-88VA2 gave that for TP=0 and `00003333CCCCFFFF` for TP=1, that is, the
operation with D taken as zero, in every row (2026-12-26). vaeg gives the same
file since M211.

`SGPROP2.COM` (`nasm -f bin -o SGPROP2.COM sgprop2.asm`, result in
`SGPROP2.TXT`) asks the same of transfers between equal formats, of colour 0
and of LINE, with TP=0, 1 and 2, in main RAM only. On the same two machines TP=1
uses the real destination between equal formats, and LINE treats TP=1 as TP=0;
vaeg gives the same file.

SGPROP was written by ume-3 for
[issue #99](https://github.com/nakatamaho/vaeg/issues/99); the result file and
the PATBLT rows were added here. SGPROP2 is based on it.
