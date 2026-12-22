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

# Z80DIAG licenses

The diagnostic programs (including `AUTOEXEC.COM`, `ZDIDENT.COM` and `ZDRUN.COM`),
builder, documentation and tests are licensed under BSD-2-Clause,
reproduced above.

## GPL programs in the disk aggregate

ZEXALL and ZEXDOC are separate stock programs, not linked to the monitor,
shim, DOS carrier or emulator. The DOS disk stores the unchanged stock
programs as `ZEXALL.CIM` and `ZEXDOC.CIM`, not in `Z80DIAG.COM`. They are
loaded and run separately at `0100h` in the compatible mode. The DOS disk
and the LSX disk carry `ZEXGPL.TXT` and `ZEXSRC.TXT`; LSX stores the stock
programs as `ZEXALL.COM` and `ZEXDOC.COM`. The source notices identify
Frank D. Cringle (1994) and
changes by J.G. Harston (2002) and grant GPL version 2 or, at your option,
any later version. The bundled licence text is GPL version 3, copied
verbatim from [`external/zex/LICENSE.txt`](../external/zex/LICENSE.txt).

Complete corresponding source for the programs is under `external/zex/`
at [4d8a5eb17c99fd23fd7e54feff8e9ec6da056332](https://github.com/nakatamaho/vaeg/commit/4d8a5eb17c99fd23fd7e54feff8e9ec6da056332),
with the `tools/cpmva/zex/zexbuild.py` assembler adapter. No patches are
applied to these two programs; the stock hashes are checked. In the Z80DIAG
source tree, build the aggregates with z80asm 1.8 (and NASM for MS-DOS):

```sh
python3 z80-measurement/build.py --assembler /path/to/z80asm --carrier lsx build
python3 z80-measurement/build.py --assembler /path/to/z80asm --nasm /path/to/nasm --carrier msdos4 build
```

Both include the full GPL licence and a corresponding-source notice.
They are root files on both disks. See the [generated payload and licence
listing](images/LISTING.md). Distribute the
images with this document and the corresponding source; label each image
as containing GPL programs. Neither image belongs in a vaeg executable
package.

## LSX-Dodgers system files

The recipe pins the PC-88 image from the public [LSX-Dodgers 1.67a
release](https://github.com/tablacus/LSX-Dodgers/releases/tag/1.67a), under
the 2026-12-07 exception as updated for M209. Both system binaries are stock. The MIT licence from the same tag is included
verbatim as `LSXLIC.TXT`. See `LSX_INPUTS` and `LSX_BASE_HASH` in `build.py`
for the pinned SHA-256 values. No other ZIP members are distributed here.

## MS-DOS 4.0 system files

The DOS disk recipe uses only the pinned FreeDOS-88VA `msdos4-va.2`
vanilla system files and boot sector under the M106 exception, with the
release MIT licence at `LICENSE.TXT` on the disk. The
[upstream release](https://github.com/FreeDOS-88VA/MS-DOS/releases/tag/msdos4-va.2)
provides the system source; the boot sector and each system file are
identified in [SHA256SUMS](images/SHA256SUMS). The system licence does not
apply to the ZEX programs or Z80DIAG source.
