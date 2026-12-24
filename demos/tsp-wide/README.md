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

# TSPWIDE: a 96x96 TSP sprite and the bytes a raster line takes

`TSPWIDE.COM` (`tspwide.asm`), an MS-DOS program for a PC-88VA, VA2 or VA3,
puts one 96x96 16-colour sprite on lines with a growing number of small
sprites. On the machines the picture breaks earlier than with small sprites
alone, and in another way: **the front sprites are damaged and the large image
stops advancing**, where vaeg only leaves out the last sprites of the line.

Synthetic images only. The 25 photographs of the ten pages on a PC-88VA and a
PC-88VA2 are in [`tsp-wide-photos/`](../../docs/modernization/tsp-wide-photos/README.md).

## Building

```sh
python3 -I demos/tsp-wide/build-d88.py --output-dir /path/outside/the/repository
python3 -I demos/tsp-wide/build-d88.py --check --output-dir /path/outside/the/repository
```

The first form writes `tsp-wide-msdos4.d88` and, if there is none here, the
committed `tsp-wide-msdos4.d88.xz`; `--check` builds the disk and compares it
byte for byte with the committed one. It needs NASM (`NASM` overrides the
command) and the pinned FreeDOS-88VA msdos4-va.2 image (`--source`, or the
shared cache). The build stops if `TSPWIDE.COM` is not the program that was
photographed (SHA-256
`2fe6905d6118bd3b7c159d106ee430e7825ea89b74862b67766fd13ce0e004e8`); a changed
program needs new photographs. `tests/pc88va/test_tsp_wide_disk.py` checks the
committed disk, the source and the photographs.

## Running

The disk starts the program by itself. Use a 15 kHz display and V3 mode; at
24 kHz the program stops with a message. SPACE: next page, BS: previous page,
ESC: back to DOS. Every page names its machine from the word at F000:FFFE (FFFF
PC-88VA, FFFE VA2/VA3, FFFD VA with the PC-88VA-91 board).

The display is 15.98 kHz with 224 lines, two 8-bpp 320-dot graphics screens,
order G1, sprites, G0. A sprite costs one byte a graphics dot: 96, 16 and 8 dots
are 96, 16 and 8 bytes a line. All text is graphics and costs the sprites nothing.

## Reading a page

- Red is drawn on a graphics screen behind the sprites: red shows where a
  sprite of the list is not drawn.
- Each step is 8 lines high. Beside it stand N, the sum in bytes (image + 4 a
  sprite), and `O` (at most 300) or `X` (over 300, vaeg's rule).
- `TSP STATUS` is port 142h read in the VRTC interrupt, `SPROV` the answer to
  command 81h; `ALL` is the OR since the page came up. HSPN is 31.
- The `RULE:` text on the screen is **vaeg's prediction, not the machines'
  behaviour**. It is kept because the program is the photographed one.

| Page | Sprites, front to back |
|---|---|
| 1 | the 96x96 alone (descriptor 30) |
| 2A | N = 0-11 of 16 dots, 96x96 last |
| 2B | N = 8-19 of 16 dots, 96x96 last; 12-19 overlap 1-8, but only the left 6 dots of each are opaque |
| 3A | N = 10-21 of 8 dots, 96x96 last |
| 3B | 8 of 16 dots, one of N = 4, 8 ... 48 dots, 96x96 last: 4 bytes a step, always 10 sprites |
| 4 | 96x96 first, then N = 10-21 of 8 dots |
| 5A | N = 0-10 of 8 dots, then two 96x96 (the step marked 11 has 10) |
| 5B, 5C | N = 3-14 of 16 dots, 96x96 last and half outside on the left / right |
| 6 | three rows of 10 sprites 16x16, 96x96 behind them (sum 300), moving 1 dot a frame |

## Results on the machines (2026-12-24)

Read by eye from the photographs. The PC-88VA and the PC-88VA2 failed at the
same steps.

| Page | Last sum shown correctly | First sum wrong | vaeg's rule: first sum wrong |
|---|---:|---:|---:|
| 1 | 100 | none | none |
| 2A | 260 | 280 | 320 |
| 2B | 260 | 280 | 320 |
| 3A | 268 | 280 | 304 |
| 3B | 272 | 276 | 304 |
| 4 (96x96 first) | 280 | 292 | 304 |
| 5A | 272 | 284 | 308 |
| 5B, 5C | 260 | 280 | 320 |
| 6 | none | 300 | none |

What breaks, on both machines:

- **The front of the list, not its end.** With the 96x96 last, sprite 0, and on
  pages 3A and 3B also sprite 1, is missing (red) or shows bytes of the 96x96
  image. Most small sprites behind them stay.
- **The 96x96 image stops advancing.** On a line that is over, its next line
  repeats earlier image data: numbers and diagonal become vertical streaks and
  the part below is displaced. Page 6 shows it best: the image goes on normally
  between the rows of small sprites and stands still in each row.
- **Partial lines.** Red pieces begin at a dot that moves from line to line in
  the 96x96, so a line can also be cut.
- On pages 3A and 3B single red lines cross nearly all sprites.
- With the 96x96 first (page 4), it is the 96x96 that disappears from 292 on,
  with a dashed remnant every few lines; the last small sprites are partly drawn.
- Hidden dots cost as much as shown ones (5B, 5C).
- At very high sums (page 2B from about N = 14) the 96x96 is missing whole.

Status: the PC-88VA gave STATUS 40h on pages 1 and 2A and 60h on the others,
SPROV 00h. The PC-88VA2 gave STATUS 00h and SPROV 00h on pages 1 and 2A, SPROV
20h on 2B to 5C, and STATUS 20h on page 6. So neither machine reported the
over-full lines of page 2A in SPROV. `LATE` was 0 on both.

For software: keep the sum at 272 or less on every line that has a
96-byte-wide sprite. The limit of about 300 measured with `demos/tsp-sprites`
is for sprites 4 to 32 bytes wide.

Not measured: widths between 32 and 96 bytes, a PC-88VA3, a PC-88VA with the
PC-88VA-91 board, other display modes, and why the limit differs.
