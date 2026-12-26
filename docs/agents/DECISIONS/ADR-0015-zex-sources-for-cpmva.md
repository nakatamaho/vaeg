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
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->
# ADR-0015: Track ZEX sources for user-built CP/MVA disks

## Status

Accepted by the maintainer for M101 on 2026-09-29. Amends the "ZEX
acquisition" section of ADR-0011 for the source tree only.

Amended by the maintainer on 2026-12-06 (Amendment 1 below): assembled ZEX
programs may be distributed on the free diagnostic disks, as a separate
GPL aggregate. The rest of the decision stands.

## Context

ADR-0011 kept the ZEXDOC/ZEXALL inputs out of Git and out of every source and
release archive. They were fetched by hash for conformance CI only.

M101 needs the exercisers on the real PC-88VA2 and in vaeg: the stock
programs, variants that also write their console output to a file, and a
ZEXDOC-derived split of the `<daa,cpl,scf,ccf>` group. The real-machine
evidence in `docs/modernization/uPD9002-zex-results.md` could not record the
source of its modified exercisers (O5). The CP/MVA installer already builds
user-run CP/M disks locally from locked sources with z80asm 1.8, and those
disks are never distributed by the project.

## Decision

- Track the upstream `zexdoc.src`, `zexall.src` and the bundled `LICENSE.txt`
  from suzukiplan/z80 `test-ex` at the ADR-0011 base commit
  `e3926769a790fab0af1c34a5540e317f8d4f0ddc`, byte-for-byte, under
  `external/zex/`. `external/zex/provenance.txt` records URLs and SHA-256.
- The stock `.cim` binaries stay untracked. Conformance CI keeps fetching
  them by hash. `tools/cpmva` rebuilds them from the tracked sources and must
  reproduce the stock hashes byte-for-byte.
- ZEX-derived sources and patches are GPL-2.0-or-later, following the source
  notices, and are marked as such. They live beside the tracked ZEX sources
  or the CP/MVA tooling, never in the emulator core.
- No ZEX source, derived source, or assembled program is compiled into,
  linked into, or packaged with a vaeg executable or release archive. The
  resulting CP/M programs exist only on disks that a user generates with the
  CP/MVA installer.
- `tests/z80_compat/check_zex_archive.py` has two modes:
  - release mode (the default) rejects every ZEX name and content hash, as
    before;
  - source mode accepts exactly the three recorded `external/zex/` upstream
    files, and ZEX-derived files at their recorded paths, and still rejects
    them anywhere else. The stock `.cim` hashes stay rejected everywhere.
  CI uses source mode only for the `git archive` check.

## Consequences

- The vaeg source archive contains GPL test sources as a separate aggregate.
  The emulator itself and all release packages stay free of GPL code.
- ADR-0011's statement that the ZEX `.src` files never enter source archives
  is superseded for the recorded `external/zex/` paths only.

## Amendment 1 (2026-12-06): ZEX programs on the free diagnostic disks

### Context

CP/MVA disks are built by each user from a PC-Engine system disk and
CP/M 2.2, which are not free, so an instrument that depends on them cannot
be published as a whole: only a reader who holds those inputs can build
it. The N/V1/V2 accuracy plan
([`z80-accuracy-wait-plan.md`](../plans/z80-accuracy-wait-plan.md)) makes
these measurements with a free instrument, which must be a disk image
anyone can write and run. That image has to carry the assembled
exercisers, which the fourth item of the decision above forbids.

### Decision

The fourth item of the decision ("No ZEX source, derived source, or
assembled program is ... packaged with a vaeg executable or release
archive. The resulting CP/M programs exist only on disks that a user
generates with the CP/MVA installer.") is replaced by:

- No ZEX source, derived source, or assembled program is compiled into or
  linked into a vaeg executable, and none is placed in a vaeg executable
  package (the Windows, Linux or macOS release archives). This is
  unchanged.
- Assembled ZEX programs and ZEX-derived programs may be stored on the
  **free diagnostic disks** and those disk images may be tracked and
  published. The free diagnostic disks are:
  - the LSX-Dodgers PC-88 disk for N88-V1/V2 (2026-12-07 extension;
    pin updated to 1.67a in M209 on 2026-12-22; the original standalone
    carrier is withdrawn), whose system files
    are from the pinned MIT release under the AGENTS.md exception;
  - the MS-DOS 4.0 disk for V3 (the compatible mode entered with `BRKEM`),
    whose system files are those of the FreeDOS-88VA `msdos4-va.2` release
    under the existing M106 exception.
- Conditions for such an image:
  - every ZEX program on it is assembled by the repository's builder from
    `external/zex/` and the recorded patches under `external/zex/patches/`
    or beside the tooling, with the pinned assembler; the unpatched
    programs still reproduce the stock hashes byte for byte;
  - the image carries the ZEX licence text and a notice naming the
    programs that are GPL, the commit of this repository that holds their
    complete corresponding source, and the build command;
  - the image's directory has an explicit allow-list, its listing shows
    that every stored file is freely distributable and either source-built
    or covered by a pinned system-file exception, and
    the tracked image is byte-identical to the one the builder generates.
    These images are tracked as raw `.d88` under `z80-measurement/images/`
    by the exception recorded in AGENTS.md (2026-12-06);
  - the image is a separate aggregate: the monitor, loader, shim and the
    project's own probes on it keep their BSD-2-Clause licence and do not
    include ZEX code; the ZEX programs are loaded and run as separate
    programs.
- The images are published from the source tree or as downloads of their
  own, labelled as containing GPL programs. They are not added to a vaeg
  executable package.
- CP/MVA disks stay user-built and are not distributed, as before: their
  CP/M and PC-Engine parts are not free.

### Checks

`tests/z80_compat/check_zex_archive.py`:

- release mode is unchanged and rejects every ZEX name and content hash;
- source mode additionally accepts the diagnostic disk images at their
  recorded paths and hashes, and still rejects a ZEX program or an
  unrecorded disk image anywhere else.

The milestone that adds the first such image adds these entries, the
allow-list, the image-listing proof and single-mutation negative tests
(an unrecorded image, a recorded image at another path, a ZEX program in
a release-mode archive) in the same change. Until then no image is
tracked.

### Consequences

- The source tree and the published disk images contain GPL programs in
  binary form with their source alongside. The emulator, its packages and
  the project's own measuring code stay free of GPL code.
- Results produced by running the exercisers are data, not derived works
  of them, and are published under the project's terms.
- Statements of the licence version follow the notices in the ZEX sources
  and the bundled `external/zex/LICENSE.txt`; the image's notice quotes
  them and adds no wider grant.
