# PC88Behavior ROM set

A free PC-8801 compatible ROM set, started in vaeg as `88Behavior`. It is not
the official N88-BASIC: it is a clean-room implementation that, by its
author's statement, holds no bytes of the official ROMs.

- Project: https://github.com/uraraworks/PC88Behavior
- Author: Masakazu Yonehara (URARA-works)
- Commit: 003c764315544b61d87fab7a6dc4e180c4d169a1
- Licence: MIT ([LICENSE.txt](LICENSE.txt)). The floating-point routines are
  partly ported from GW-BASIC ([MIT](license-gw-basic.txt)).
- Characters: [unscii-8](license-unscii.txt), [Misaki](license-misaki.txt) and
  [Shinonome](license-shinonome.txt).

The files are the unmodified output of the project's builders, renamed to the
role names of vaeg. `n80.rom` is a part of this BASIC, not an N-BASIC.
`SHA256SUMS` lists them and the licences. `python3 tools/pc88behavior/build.py check --work-dir
<directory>` in the vaeg repository rebuilds them from the commit above and
compares them. Do not edit them, and do not add other ROMs here.

It needs no ROM of a real machine: without the PC-88VA ROMs vaeg starts it by
itself. Put a data disk in drive 2, or insert it in drive 1 after the start,
and write the drive number in file names: `save "2:name",a`.

`TIME$`, `DATE$`, kanji and programs saved by the official BASIC in its normal
(tokenised) format are not supported, among others; see the project's README.
