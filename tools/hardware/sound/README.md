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

# M209 SOUND 8A76085A

Decompress [m209-sound.d88.xz](m209-sound.d88.xz), write the D88 to a
2D disk and reset with it in drive 1. Use a PC-8801mkII (SW1-8 OFF,
CMD SING) or PC-8801MA (memory wait OFF). Start at low volume.
No typing, log collection or disk return is needed.

- V1S: three pairs of TONE 1 (normal text) and TONE 2 (blank screen).
  Each label precedes its tone. Listen for about four seconds per tone,
  with about one second of silence between tones.
- MA V1H or V2: TONE 1 only, three times. Never stop text DMA in these modes.
- At DONE, press Space or another character key to repeat. Reset to exit.

[Source](../../../z80-measurement/src/lsx/sound.asm) uses the WAITPRB
Z80 flags and BASIC signatures within this two-model test set (1.3 mkII,
1.9 MA), not a unique identifier across the entire PC-88 family.
Unrecognized signatures stop without starting a tone. The direct speaker
is OUT 40h bit 7, not the bit 5 BEEP gate. Other bits come from LSX WK40,
not IN 40h. Only DMA transitions wait for vertical blank. No result is
inferred from the operator's setup.

In V1S, both tones call the same routine at B161h with interrupts disabled.
Each half-period runs the same code at B166h, executing `DJNZ` 160 times.
The target is equal duration (about four seconds each), not equal edge
counts. The outer loop counts 5100 edges for TONE 1 and 6900 for TONE 2
at 4 MHz, or 10000 and 12800 respectively at 8 MHz. These counts set when
each tone ends, not the interval between edges, so they do not cause the
pitch difference.

## Rebuild

From the repository root with z80asm 1.8 and an out-of-tree `$OUT`:

```sh
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier sound --output-dir "$OUT" build
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier sound --output-dir "$OUT" listing
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier sound --check
```

`build` uses the shared pinned LSX-Dodgers 1.67a cache. `listing` generates
XZ, [file inventory](LISTING.md), allow-list and [hashes](SHA256SUMS).
`--check` (CTest `vaeg_m209_sound_rebuild`) rebuilds offline, checks the
XZ round trip and compares the archive and manifests byte for byte.
Build ID: first eight hex digits of SHA-256 of AUTOEXEC.COM with the ID
field set to eight ASCII zeroes. The on-disk LSX licence is `LSXLIC.TXT`.
