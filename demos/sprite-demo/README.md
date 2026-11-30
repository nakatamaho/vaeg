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

# Sprite demo: the TSP, the CPU and the SGP side by side

`SPRDEMO.COM` (`sprdemo.asm`, `video.inc`), an MS-DOS 4.0 program for a
PC-88VA, PC-88VA2 or PC-88VA3 (and vaeg), moves characters and letters
over the screen and draws them one of four ways, showing at the top how
fast it goes. It is a demo and a benchmark at once: the same scene can be
drawn each way, at each screen, colour depth and size, with or without
double buffering, and the number of objects changed while it runs.

Everything drawn is synthetic: the four characters (a round robot, a
squid, a box robot and a star) and the 6x8 font of
[demos/sprite-bench](../sprite-bench/README.md), at 8x8, 16x16, 32x32 and
64x64, and 16x16 letters made from that font for the moving text
(`gen_data.py`).

## Keys

| Key | |
|---|---|
| M | the way: TSP, CPU, SGP, MIX, HYB (HYB at 16 colours only) |
| V | the screen: 320x200, then 320x224, each at 16, 256 and 65536 colours (224 lines only at 15 kHz) |
| Z | the size: 8, 16, 32, 64 |
| D | double buffer on or off |
| P | the motion: BOUNCE, WAVE, CIRCLE, LISSAJOUS, RAIN, FORMATION, MIXED |
| T | the moving text (`PC-88VA SPRITES`) on or off |
| G | a shooter-like frame: 16x16, a 10x4 formation swaying and 8 more on loops (48 objects) |
| UP, DOWN | one object more or less (held: repeats); with SHIFT ten |
| ESC | back to MS-DOS |

The keys are read from the key matrix once a frame, so at a few frames a
second a key must be held a little longer.

## The ways

- `TSP`: the TSP's hardware sprites, in front of the graphics. The images
  are copied to TVRAM (a byte a graphics dot: a sprite dot is half a
  graphics dot), and every frame the CPU writes the descriptors of at
  most 31 objects (sprite 31 is the BIOS's cursor); the status says
  `(31 SHOWN)` when there are more. The text and the objects share the 31.
  No page is drawn, so double buffering does not apply (`HW`). While the
  TSP is used the text screen's attributes are made transparent (at 224
  lines rows past the BIOS's text showed), and the text screen is erased
  again at the end.
- `CPU`: compiled sprites (`SPRn.DAT`, as `CPUBENCH`'s `COMPLD`): each
  image (and, at 16 colours, each dot parity) is a routine that writes
  its dots. Every frame the CPU first clears where the objects were drawn
  on that page, then draws them where they are now.
- `SGP`: one SGP list a frame, built by the CPU: the old places cleared
  (`BITBLT 0005h` from zeros) and the objects drawn (`BITBLT 0105h`,
  colour 0 transparent, sources in main RAM). The CPU waits for the list.
- `MIX`: the CPU clears; then the SGP draws the first half of the objects
  while the CPU draws the second.
- `HYB`: hardware and software sprites together: the first 31 (the text
  first) as TSP sprites, the rest drawn by the CPU as `CPU` does, on G0
  behind the sprites. At 16 colours only: the TSP's sprites take their
  colours from the palette, which the 256- and 65536-colour screens do not
  use for the graphics. M skips it at other depths, and V back to 256 or
  65536 colours turns it into `CPU`.

With double buffering (`DBL`) a frame is drawn on the hidden page and
shown at the next VRTC (FB0's display start address); without it (`ONE`)
the objects are cleared and drawn on the page being shown, so they
flicker and tear. 320x224 at 65536 colours has no room for two pages and
always uses one.

## The two status lines

```text
320X224 16 CPU 16X16 N32 DBL BOUNCE TEXT
FPS 30.9 BUDGET 115% 154K/133K PC-88VA2/VA3
```

Line 1 is the settings and the number of objects (`N`, without the 15
letters). Line 2, renewed every second: the frames drawn a second, and
the frame budget: the CPU clocks a frame took against the clocks between
two VRTCs (8 MHz divided by the VRTC rate: about 130K at 200 lines, 133K
at 224 lines). A frame begins at a VRTC; what it takes (moving the
objects, building the list, clearing, drawing, waiting for the SGP) is
measured with an idle loop, counted after the frame's work until the
next VRTC and calibrated on an empty frame when the screen is set up. A
budget over 100 % means a frame takes more than one VRTC: at 101-200 %
the demo runs at half the VRTC rate, and so on. Then the machine, from
F000:FFFE.

## Building

```sh
demos/sprite-demo/build.sh [--msdos4 msdos4-pc88va-2hd.d88] [OUTDIR]
```

This writes `SPRDEMO.COM`, `SPR4.DAT`, `SPR8.DAT` and `SPR16.DAT` (the
compiled sprites of each depth); with `--msdos4` (the FreeDOS-88VA
msdos4-va.2 disk) also `sprite-demo-msdos4.d88`, a vanilla MS-DOS 4.0 copy
with the four files in its root: type `SPRDEMO`. The program reads the
depth's `.DAT` file from the current directory and needs 384 KB after
itself.

## The distribution disk

`sprite-demo-msdos4.d88.xz` in this directory is the allow-listed
distribution image. It boots by itself under the maintainer-approved
MS-DOS 4.0 exception of `AGENTS.md`, like
[`demos/disks/all-demos-msdos4.d88.xz`](../disks/README.md): its system is
the FreeDOS-88VA project's MIT-licensed MS-DOS 4.0 for the PC-88VA
(release `msdos4-va.2`, `msdos4-pc88va-2hd.d88`, SHA-256
`7c4b141d31e0034120e0b07eb93b9bea808e1c54822e48e15189cc7398385db0`), with
the release's `A:\LICENSE.TXT`. Everything else is built from this
directory's sources. Listing:

```text
A:\IO.SYS, A:\MSDOS.SYS, A:\COMMAND.COM          MS-DOS 4.0 system
A:\AUTOEXEC.BAT, A:\CONFIG.SYS                    MS-DOS start-up files
A:\LICENSE.TXT, A:\README.TXT                     MS-DOS release notices
A:\SPRDEMO.COM                                    sprdemo.asm, video.inc
A:\SPR4.DAT, A:\SPR8.DAT, A:\SPR16.DAT            gen_data.py --cpu
```

Rebuild it (the raw D88 must be outside the repository; NASM on the PATH
or in `NASM`):

```sh
python3 demos/sprite-demo/build-d88.py --output-dir /tmp/sprite-demo-disk
```

The builder refuses any other MS-DOS source image, gives directory entries
a fixed time stamp, checks that the image holds only the release's boot
sector and kept MS-DOS files plus the four files built here (error codes
`M178_SPRDEMO_*`), and checks the `.xz` round trip. `--check` rebuilds and
compares with the committed image instead of writing it. Write the disk
out with `xz -dc demos/sprite-demo/sprite-demo-msdos4.d88.xz >
/tmp/sprite-demo.d88`, boot it and type `SPRDEMO`.

## On the PC-88VA

The PC-88VA is slower here than the PC-88VA2: its main RAM from 40000h
has a wait, and the compiled sprites (`SPRn.DAT`) are loaded after the
program, above that address; its SGP draws more slowly, and slows the
CPU's GVRAM writes more, than the PC-88VA2's (see
[demos/sprite-bench](../sprite-bench/README.md)).
