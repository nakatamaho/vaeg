<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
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

# M175 — HOSTDRV writes: mutation protocol, guest verbs and host backends

**Status: COMPLETE; G175 human gate PASSED on 2026-12-01.** See [Gate record](#gate-record).
[Design amendment and implementation notes](../research/m175_hostdrv_write_design.md).
Assigned 2026-11-29 by the maintainer after G173 passed; branch
`milestone/m175-hostdrv-write` from `main` (`20443d6e`). This milestone
is the M172 design's **write milestone** (item 3 of its split).

## Basis

- The approved M172 design, `docs/agents/research/m172_hostdrv_design.md`,
  especially "Host policy", the write-phase notes on `1120h`, short
  writes and disk-full, alias races and case-only renames, item 3 of
  "Guest lifecycle and acceptance", and the item about `5701h` persistence
  that G172 deferred to this gate.
- The read-only implementation merged by M173 (`2f6148b0`): v1 transport,
  `HOSTDRV.COM`, the Linux and Windows backends, naming, lifecycle and
  save/load rules. Everything that M173 accepted remains in force unless
  this task changes it explicitly.

## Stages

1. **Design amendment (checkpoint, no code).** Add a write-phase section
   to the design document:
   - wire opcodes and packet layouts for create, exclusive create, write,
     truncate (zero-count write), commit, delete, rename, mkdir, rmdir,
     set attributes and set times; the version/capability
     bit that a read-only service advertises;
   - per-verb DOS semantics (INT 2FH AH=11H function, SFT fields DOS
     expects updated, error codes), with kernel source references;
   - host mutation rules per backend: anchored, handle-relative APIs;
     identity, share-mode and lock tracking; replacement and link races;
     partial write, disk-full and ambiguous transport failure; flush and
     crash semantics; what a rename does to issued aliases;
   - the opt-in mechanism, and that a read-only session stays exactly as
     M173 shipped;
   - decisions for the maintainer, each with a recommendation:
     (a) opt-in form (for example `--hostdrv-write` with `--hostdrv-dir`,
     or a separate `--hostdrv-rw PATH`); (b) whether `5701h` times
     persist to the host at commit/last close; (c) wildcard delete and
     rename (`DEL *.*`, `REN *.TXT *.BAK`): reject initially, or support
     with demonstrated DOS semantics; (d) backends in this milestone
     (Linux and Windows, macOS disabled unless it shares every
     guarantee); (e) any further amendment.
   Stop after this stage and report. Implementation starts only after the
   maintainer decides (a)–(e).
2. **Linux write backend and guest verbs**, with synthetic and guest tests.
   Trace the SFT time marker before enabling timestamp persistence. Verify
   wildcard delete in host/redirector fixtures and trace the DOS front-door
   conflict in the amendment without enabling FCB mutations.
3. **Windows write backend** on the NTFS model of M173, with the local
   NTFS fixture run by the maintainer side.

## Checks and G175

- Automated: protocol/unit tests ROM-free where possible; CTest entries;
  repository checks; the design's write test list (exclusive create,
  mkdir/rmdir, rename/delete, attribute/time limits, zero-count writes,
  disk-full, concurrent removal/replacement/links), each run or marked
  NOT RUN with a reason; the full M173 read-only checks repeated on a
  read-only session.
- Guest checks (VAEG VA and VA2, MS-DOS 4.0 VA): `COPY` to and from the
  host drive with byte comparison, `MD`/`RD`, `DEL`, `REN`, `ATTRIB`,
  editing a file in place, Japanese names created by DOS, disk-full,
  `CHKDSK`-free capacity report, both reset paths with open write handles,
  save/load rules.
- G175 human gate: the standard clean static MinGW handoff; the maintainer
  runs `HOSTDRV` with writes enabled on MS-DOS 4.0 VA under the Windows
  build and performs simple operations. Open a PR; do not merge before
  G175. Follow AGENTS.md on media/test-result disclosure.

## Gate record

**COMPLETE; G175 human gate PASSED on 2026-12-01.** Gate build
`4aa47405` (Windows static MinGW, SHA-256 `ea255c99…`). In the
maintainer's interactive G175 check on Windows (fixed local NTFS) with
that candidate, VA and VA2 both passed every step of the G175 checklist,
including return to DOS after reset with regrant refused. NTFS
quota/full and the exhaustive read-only repeat remain untested. See the
[Stage 3 implementation notes](../research/m175_hostdrv_write_design.md#stage-3-implementation-notes).

Gate feedback: a refused GUI state save now opens a modal dialog that
names HOSTDRV and asks for `HOSTDRV /VAEG /U` (`f254e697`, Windows
static MinGW SHA-256 `07322afc…`). Integration campaigns NOT_RUN. No
release authorized.

Merged to `main` with `--no-ff` at [839cce7f](https://github.com/nakatamaho/vaeg/commit/839cce7f9888db3776f393dd4d6ce774673eb114).

M175a (PR #102) added `--hostdrv-minix` (14-byte names for a matching
guest driver) and `--hostdrv-remount`, merged with `--no-ff` at
[09222da6](https://github.com/nakatamaho/vaeg/commit/09222da641e83c71077404ff4a7bfa373f2321fb).
The review found that a host file replaced or recreated during a session
disappeared from the guest in MINIX mode; fixed before the merge in
[54b353f2](https://github.com/nakatamaho/vaeg/commit/54b353f2efc5d4566d98953f89bfdd4f87946065)
with new cases in `tests/pc88va/hostdrv_linux_service.cpp`. That fix has
not been checked with a MINIX guest or on Windows at run time. The
media/demo and presenter campaigns are NOT_RUN (maintainer opted out).
