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

# Photographs of CRTCPRB on a PC-8801MA, a PC-88VA and a PC-88VA2

Taken on 2026-12-31 at 24 kHz for [M213](../../agents/tasks/M213_crtc_rows_dma_stop.md),
which has the readings and what vaeg does. Each test page names its machine,
mode and clock. Page 7 on the PC-8801MA covers its own label; the page shown
before it named the conditions.

A selection: pages that look alike on several machines or modes are kept once.
Converted from the camera's files to JPEG without metadata and scaled down,
not retouched. A `-frames` picture holds eight frames of one video, in order from the
left, top row first; the time between them was not recorded. `SHA256SUMS`
lists the files.

## The disk

The probe is [`crtcprb.asm`](../../../z80-measurement/src/lsx/crtcprb.asm). With
z80asm 1.8,

```sh
python3 z80-measurement/build.py --assembler <z80asm> --carrier crtcprb --output-dir <scratch> build
```

makes `m213-crtcprb.d88`, SHA-256
`544dd6b68a14cf11518f8efeeb1c02a878fd97b986b180f186d868d0b01f2524`. The
photographed disk has the same hash; a rebuild from `ade1107e` matched it.

## Followed by vaeg

| Page | Picture | What it shows |
|---|---|---|
| S4, S5: DMA of two screens | [MA V1S S4](ma-v1s-s4.jpg), [MA V1S S5](ma-v1s-s5-frames.jpg), [MA V2 S5](ma-v2-s5-frames.jpg) | A (left) and B (right) in turn; a photograph or a video frame holds both |
| S4 from D000h in V2 | [MA V2, eight frames](ma-v2-s4-frames.jpg), [six frames, larger](ma-v2-s4-frames-large.jpg) | The high-speed text RAM repeats and the picture moves with the DMA position |
| S6: 32 rows of 12 lines | [MA V1S](ma-v1s-s6.jpg), [VA V2](va-v2-s6.jpg) | All rows, the glyphs cut off at the row's height |
| S8: 50 rows of 8 lines, D000h | [MA V1S](ma-v1s-s8.jpg), [MA V2](ma-v2-s8.jpg) | V1S shows all rows; in V2 the label of the page before appears again at the bottom, 4096 bytes on |
| S2: CRTC stopped | [VA V2](va-v2-s2.jpg) | The text is gone, the graphics stay yellow. The PC-8801MA is black (no picture kept) |

![S8 on the PC-8801MA in V2](ma-v2-s8.jpg)

## Not reproduced by vaeg

No rule is known for these; the pictures are the reference.

| Page | Picture | What it shows |
|---|---|---|
| S7: 50 rows, one attribute pair | [MA V1S](ma-v1s-s7.jpg) | Solid bars in the rows' colours, no characters; V2 is the same |
| S4 from D000h | [VA V2](va-v2-s4.jpg), [VA2 V2](va2-v2-s4.jpg) | A still field of spades and lines |
| S8 from D000h | [VA V2](va-v2-s8.jpg), [VA2 V2](va2-v2-s8.jpg) | A still field of triangles |
| S5 | [VA V2](va-v2-s5-frames.jpg), [VA V1](va-v1-s5-frames.jpg), [VA2 V2](va2-v2-s5-frames.jpg), [VA2 V1](va2-v1-s5-frames.jpg) | The layout is vaeg's; a solid band comes and goes, and rows below it change colour |
| S7 | [VA V2](va-v2-s7-frames.jpg), [VA V1](va-v1-s7-frames.jpg), [VA2 V2](va2-v2-s7-frames.jpg), [VA2 V1](va2-v1-s7-frames.jpg) | Colours change with time; the lower half is black on the VA and white stripes on the VA2 |
| S6 | [VA V2](va-v2-s6.jpg) | A piece of one more row below row 32 |

![S7 on the PC-8801MA in V1S](ma-v1s-s7.jpg)

![S4 on the PC-88VA in V2](va-v2-s4.jpg)

![S7 on the PC-88VA2 in V2, eight frames](va2-v2-s7-frames.jpg)
