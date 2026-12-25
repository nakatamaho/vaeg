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

# Photographs of TSPWIDE on a PC-88VA and a PC-88VA2

Taken on 2026-12-24 of the ten pages of [`demos/tsp-wide`](../../../demos/tsp-wide/README.md),
which has the readings. They are the reference for the way the TSP's picture
breaks when a raster line is over its limit with a wide sprite; vaeg does not
reproduce it.

Converted from the camera's files to 2400x1800 sRGB JPEG without metadata;
nothing was cropped or retouched. The machine's name is on each page. Moire and
the lean come from the camera. `SHA256SUMS` lists the files.

| Page | PC-88VA | PC-88VA2 |
|---|---|---|
| 1: the 96x96 alone, correct | [va-p1](va-p1.jpg) | [va2-p1](va2-p1.jpg) |
| 2A: 16-dot staircase | [va-p2a](va-p2a.jpg) | [va2-p2a](va2-p2a.jpg) |
| 2B: the staircase goes on | [va-p2b](va-p2b.jpg) | [va2-p2b](va2-p2b.jpg) |
| 3A: 8-dot staircase | [va-p3a](va-p3a.jpg) | [va2-p3a](va2-p3a.jpg) |
| 3B: 4 bytes a step | [va-p3b](va-p3b.jpg) | [va2-p3b](va2-p3b.jpg) |
| 4: 96x96 first | [va-p4](va-p4.jpg) | [va2-p4](va2-p4.jpg) |
| 5A: two 96x96 | [va-p5a](va-p5a.jpg) | [va2-p5a](va2-p5a.jpg) |
| 5B: half outside on the left | [va-p5b](va-p5b.jpg) | [va2-p5b](va2-p5b.jpg) |
| 5C: half outside on the right | [va-p5c](va-p5c.jpg) | [va2-p5c](va2-p5c.jpg) |
| 6: 96x96 moving behind three rows | [va-p6-1](va-p6-1.jpg), [va-p6-2](va-p6-2.jpg), [va-p6-3](va-p6-3.jpg) | [va2-p6-1](va2-p6-1.jpg), [va2-p6-2](va2-p6-2.jpg), [va2-p6-3](va2-p6-3.jpg), [va2-p6-4](va2-p6-4.jpg) |

Page 6, the PC-88VA2: in each row of small sprites the first one is damaged and
the 96x96 image stands still.

![Page 6 on the PC-88VA2](va2-p6-1.jpg)

Page 3B, the PC-88VA2: correct at 272 bytes (N = 8), wrong from 276 (N = 12).

![Page 3B on the PC-88VA2](va2-p3b.jpg)
