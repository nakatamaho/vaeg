# AGENTS.md — vaeg (88VA Eternal Grafx)

## Filesystem access boundary

Do not read or write directories above `~/work` (`/home/maho/work`),
or files or directories outside that tree. Keep all file access within
`~/work` and its descendants, including access through symlinks and tools.
This restriction takes precedence over any paths or workflows below.

Locations inside the boundary used by the workflows below:

- task scratch: `~/work/pc88va/tmp/m<id>/`; set
  `TMPDIR=~/work/pc88va/tmp` for tools that create temporary files;
- the shared download cache:
  `~/work/pc88va/pc88va-private-docs/pc88va-utilities-cache/`, the
  default of the repository's tools (`VAEG_CACHE_DIR` overrides it);
- private inputs (system disks, ROMs, extra ROMs) are read from
  `~/work/pc88va/pc88va-private-docs/` and copied into task scratch when a
  tool needs a writable or renamed copy.
- pi (the review tool below) keeps its configuration and credentials in
  `~/.pi/`; the maintainer allows pi to use that directory (2026-11-24).
  This exception is for pi only.

PC-88VA emulator derived from Neko Project II. Upstream (project-vaeg)
is abandoned; this fork is the living tree.

The active tree is the portable CMake build: C core, SDL2 frontend under
`sdl2/`, Dear ImGui GUI, and macOS / Linux / Windows-MinGW support. It
uses `cpu/upd9002/` for the VA native CPU instruction core, the built-in CPU
register model in `io/upd9002_regs.*`, the uPD70008-compatible main-CPU
adapter in `cpu/upd9002_upd70008.*`, the uPD780-compatible FDC instance in
`io/subsystem.cpp`, the shared suzukiplan-backed instruction implementation
in `cpu/z80_compat_*`, `sound/opngenc.c` for OPN generation (never define
`OPNGENX86`), and `memoryva/memoryva.c` for the VA memory layer.

## Language of replies

Write every reply, report, question and progress update to the maintainer
in Japanese, including short ones and those that follow tool output or a
context summary. Keep code, identifiers, commands, paths and quoted
messages as they are. This concerns the conversation only: repository text
(commit messages, code comments, English documents) keeps its own language
rules.

## Measurements on the machines

Software written to measure the PC-88VA, PC-88VA2 or PC-88VA3 (benchmarks,
probes, timing tests) is, as far as possible:

- free: synthetic data only, no ROM, game or other copyrighted data, so
  that it can be published and also serve vaeg's corrections (vaeg's
  `demos/`);
- an MS-DOS 4.0 program, run from the FreeDOS-88VA project's msdos4-va.2
  disk (a self-booting test disk only where MS-DOS cannot be used);
- able to tell the machine and show it on its screen, so that every
  photograph names its machine: the ROM word at F000:FFFE is FFFFh on a
  PC-88VA, FFFEh on a PC-88VA2 or VA3, and FFFDh on a PC-88VA with the
  PC-88VA-91 board.

Every probe given to the maintainer, for any machine (PC-88VA series,
PC-8801 series, PC-8001 series), shows on its own screen the conditions it
ran under: machine, mode (V1S/V1H/V2/V3) and clock (4/8 MHz), and any
other setting it depends on. A photograph must identify its run without a
separate list mapping photographs to conditions. On a PC-8801, show at
least the N88-BASIC version string at 79D5h (it tells the models apart)
and the raw IN 31h (bit 7 V1/V2, bit 6 H/S) and IN 6Eh (bit 7 the clock,
1 = 4 MHz, FH and later) values.

## CPU role and file naming

The hardware-facing names are deliberately distinct:

- `cpu/upd9002_upd70008.*` is the uPD9002 main-CPU adapter's uPD70008-
  compatible mode. It is not the FDC CPU.
- `io/subsystem.cpp` owns the FDC CPU and exposes it as `UPD780C`.
- Non-VA PC-8801/8001 selections use an independent main `UPD780C`
  instance, with the same `Upd780ConfigureCore` instruction configuration
  as the FDC but separate state, bus and clock. The existing main-CPU
  bridge in `cpu/upd9002_upd70008.cpp` selects it from the applied ROM
  machine flags; VA/VA2 keep their separate uPD70008-compatible instance.
  VA firmware still supplies the existing board bootstrap/device bridge.
- `cpu/z80_compat_cpu.*`, `z80_compat_bus.h`, `z80_compat_registers.h`, and
  `z80_compat_state.*` are the common Z80 compatibility implementation and
  compatibility layer shared by those two adapters. `cpu/upd780/upd780_disasm.*`
  is the FDC-facing uPD780 disassembler. The remaining Z80 terminology refers
  only to instruction-set, vendor, and historical save-state compatibility; it
  does not identify a separate FDC device.

Keep the shared `z80_compat_*` backend separate from the hardware-specific uPD780C and
uPD70008 layers. When changing hardware-facing code, use the role-specific
uPD70008/uPD780 names above. The stable `UPD9Z80` save-state section name is
also retained for existing state-file compatibility.

The former frozen reference tier (`win9x/`, `i286x/`,
`cpuxva/memoryva.x86`, and `hlp/`) was removed from the current tree in
M57. Its exact G56 snapshot remains available at the annotated tag
`archive/frozen-win9x-i286x-g56` for behavior archaeology and provenance.
Normal fixes land in the active CMake/C/SDL2 tree.

## How work is organized

All work is milestone-driven. Read, in this order:

1. `docs/agents/ROADMAP.md`       — milestone sequence and gates
2. `docs/agents/CONVENTIONS.md`   — repo invariants and new-code rules
3. `docs/agents/tasks/M*.md`      — the single task file you were assigned

Do exactly ONE milestone task per session. Every milestone ends at a
HUMAN GATE unless the task file states the gate is machine-verifiable.
The standard human gate is: build from clean checkout, boot in V3 mode,
run the bundled VA demo, boot an OS and perform simple operations.
The clean-checkout build is the fully static MinGW build described under
"Clean-build handoff"; give the maintainer the absolute path of `vaeg.exe`.
Never begin milestone N+1 until the user states that gate N passed.
Maintainer-approved exception for M167 only: implementation and candidate
verification may begin while G166 is pending. This neither accepts G166 nor
waives G167 or any merge or release approval. The one-task-per-session rule
still applies.
Always push the branch and report the exact commit SHAs when done.

### Cleanup after a passed human gate

When the maintainer states that a milestone's human gate passed, and after
the gate record, the `--no-ff` merge and the roadmap record are pushed,
remove that milestone's working directories. The gate pass is the approval
for these categories; no separate list is needed:

- the milestone's worktree and its local branch, after confirming that the
  branch is contained in `origin/main` and the worktree has no uncommitted
  changes;
- the temporary merge worktree;
- the static MinGW build directories of that milestone
  (`../vaeg-mingw-<short-sha>/`);
- its hardware handoff and private scratch directories
  (`~/work/pc88va/m<id>-hw/`, `~/work/pc88va/m<id>-private/`) and
  `~/work/pc88va/tmp/m<id>/`, after moving anything the maintainer asked
  to keep.

Never remove without explicit approval: `pc88va-private-docs/`, another
milestone's worktree or branch, the shared cache
`~/work/pc88va/pc88va-private-docs/pc88va-utilities-cache/` (it is
reused), the remote branch, and files the maintainer supplied (photos,
screenshots, media, archives). Report what was removed and what was kept.

## Demos stay buildable

Every milestone must leave every bundled demo buildable from a clean
checkout with the repository's own sources and tools. The full demo build,
payload comparison and guest-execution campaign below runs only when the
maintainer explicitly requests it, not automatically at a milestone or release:

- build each demo under `demos/` (GLASS, NEON3, NEON4, the pseudo-sprite and
  wireframe sets, sgp-scan, the self-booting SGP disk) and check that the
  payloads on the committed `demos/disks/*.d88.xz` are byte-identical to the
  fresh build; if a source change alters a payload, rebuild the affected
  distribution, all-demos and all-demos-msdos4 disks in the same milestone;
- rebuild the six M209 WAITPRB1-R1 hardware disks and compare their raw
  hashes, XZ companions and manifests as specified in the media campaign below;
- start every program of the all-demos disk in vaeg (PC-Engine and MS-DOS
  4.0) and confirm it draws, and run `MANDEL.BAS` from N88-BASIC;
- record the result in the relevant task or QA report.

For an ordinary milestone, run focused checks for changed demo/media sources
or tools and update affected distributable payloads as needed. Do not require
the full campaign merely to complete or merge that milestone.

`zundamon-orbit` is rebuilt with `demos/zundamon-orbit/build-from-psd.sh`
from the freely distributable "ずんだもん立ち絵素材2.3.psd" (a user-supplied
input, like the PC-Engine system disk); its profile tables are tracked under
`demos/zundamon-orbit/256/ida/` (M109).

## Media build regression on explicit request

Run this campaign only when explicitly requested by the maintainer, locally
from a clean clone of the pushed candidate (the PC-Engine and MS-DOS system disks
are private inputs, so hosted CI cannot run it). Downloads come from the
shared cache `~/work/pc88va/pc88va-private-docs/pc88va-utilities-cache/`
(the utility-media archives at its top, the CP/M archives in `cpm/`, and
`msdos4-va.2/dl/msdos4-pc88va-2hd.d88`, which
`build-all-demos-msdos4-disk.py` downloads from the FreeDOS-88VA
`msdos4-va.2` release when missing); a cache miss may download, a checksum
mismatch fails.

- Utility media: `tools/pc88va/build-utility-disk.sh` builds the utility
  FDD from PC-Engine 1.1, and `tools/pc88va/build-sasi-utility-disks.sh`
  builds both SASI images (PC-Engine 1.05 for the VA, 1.1 for the VA2)
  with that FDD as payload. In vaeg the FDD boots and each SASI image boots
  alone on its model.
- Demo disks: every `demos/*/build-d88.sh` distribution, the all-demos,
  all-demos-msdos4 and self-booting SGP disks build, and their payloads are
  byte-identical to the committed `demos/disks/*.d88.xz` (see "Demos stay
  buildable").
- WAITPRB1-R1 (M209, 2026-12-22): run `python3 z80-measurement/build.py
  --assembler <z80asm-1.8> --carrier waitprb-r1 --output-dir <scratch> build`
  to generate six raw D88s and populate the pinned public LSX cache. Run
  `python3 z80-measurement/build.py --assembler <z80asm-1.8> --carrier
  waitprb-r1 --check` to rebuild and compare all six XZ files and manifests
  under `tools/hardware/waitprb/`, plus `vaeg_waitprb_r1_disks` for the
  operator-sheet hashes and round trips. A skipped rebuild or missing input
  is BLOCKED, never PASS. No hardware run is part of this build check.
- M209 listening disk: repeat the WAITPRB build and `--check` commands
  with `--carrier sound` and run `vaeg_m209_sound_rebuild`. Compare the
  raw SHA-256 and the XZ and manifests in `tools/hardware/sound/`.
  A skipped or missing rebuild is BLOCKED. Listening is not a build check.
- TSP wide-sprite probe: `python3 -I demos/tsp-wide/build-d88.py --check
  --output-dir <scratch>` builds the disk; it must match the committed
  `demos/tsp-wide/tsp-wide-msdos4.d88.xz` and hold the photographed program.
  Never drop or replace its hardware photographs
  (`docs/modernization/tsp-wide-photos/`): the breakage is hard to reproduce.
- Record in the relevant task or QA report the commit, the commands,
  their exit status and the SHA-256 of each produced image. Generated images stay outside Git
  except the distributable `.d88.xz` files already allowed.

When the campaign is requested as a gate, a failure or missing required
evidence blocks that gate until corrected or explicitly deferred by the
maintainer. Otherwise, absence of this campaign is not itself a milestone
or release blocker. Fix demonstrated defects and record corrections in the
bug-fix ledger, as in M110 when the utility FDD had stopped building.

## Local QA and explicitly requested integration campaigns

Maintainer direction during M143: run the full media/demo regression and
actual presenter/screen automation (including F11/No Wait interaction,
window/fullscreen captures and frozen visual-reference comparisons) only
when explicitly instructed. Neither a milestone nor a release automatically
triggers these campaigns. This supersedes older per-milestone or release-only
requirements, including M143's task wording.

Before every milestone's merge into main, explicitly ask the maintainer
whether to run these two campaigns for that milestone and wait for the answer.
A general completion/merge instruction or human-gate pass is not an instruction
to run them. If the answer explicitly requests or skips either campaign,
record that decision in the task; do not ask again for the same unchanged
merge candidate unless the maintainer changes the decision. If requested,
complete the specified checks before merging or obtain explicit deferral.
If skipped, record NOT_RUN / maintainer opted out, never PASS; this does not
block the otherwise accepted milestone. Preserve existing evidence and
useful handoff artifacts during cleanup.

The media/demo campaign also rebuilds the Z80DIAG carriers from the
evaluated candidate (maintainer, M203, 2026-12-15): the LSX-Dodgers carrier
with stock V1 support, ZEXALL, ZEXDOC and Z80DIAG, and the MS-DOS 4.0 carrier.
Run `python3 z80-measurement/build.py --assembler <z80asm 1.8> --check`
(both images and manifests must match the committed ones) and
`build.py --carrier all --output-dir <scratch> build`, and record both
exits and the image SHA-256s. A missing z80asm 1.8, NASM or ndisasm is
BLOCKED, not PASS.

Ordinary milestones still require applicable builds, unit/contract tests,
repository validators, focused verification of changed behavior and their
specified human gate. Pure formatting/font/layout contract tests do not
require a real display and remain applicable to UI changes. Requested
integration campaigns must bind their evidence to the evaluated candidate,
with reuse only under the identity rules below. A passed milestone or a QA
opt-out does not authorize release publication.

Maintainer direction during M132: automate reproducible gate checks as local QA
instead of repeatedly asking the human to execute them. Private-input tests run
locally, with explicit input bindings and out-of-tree generated evidence; they
must not upload private assets, identities or captures to hosted CI. Reusable
runners and content validators belong in the repository, without private paths.

A zero worker exit, a saved screenshot or a plausible nominal clock is not a
semantic PASS. Check guest-visible results, expected state transitions, persistence
and appropriate image/text contracts. Use stable failure codes and passing-fixture,
single-mutation negatives. Distinguish PASS, FAIL and BLOCKED/NOT_RUN; dummy video
must not stand in for actual presenter, window or fullscreen inspection. Preserve
and reuse unchanged expensive evidence under the identity rules below.

Prioritize machine/mode/reset, H/S execution, paste, cassette and actual state-file
round trips. Visual/layout checks are also machine-owned: compare final-client
screenshots against independently approved, frozen references at fixed settings,
size, DPI and backend, with narrowly bounded dynamic masks and region checks.
Do not assign routine overlap/clipping/fullscreen checks to a human merely because
they are visual. Human work is reference approval, intentional visual-change
approval, genuinely unautomatable interaction and final acceptance. Lack of a
real display blocks that target's capture automation; it does not transfer the
whole test back to the maintainer. A mapped SDL client on virtual X11 with a
window manager is a valid explicitly labeled software-integration target, not
SDL dummy output; never promote it to physical-GPU, Cocoa, Windows or true-HiDPI
coverage. Report exactly which checklist items an automated case covers; adding
a runner does not mark unimplemented cases passed, retroactively upgrade prior
manual checks, or authorize a milestone merge without its required gate acceptance.

## Adversarial review

When an adversarial (independent) review is called for, run it with pi:
`pi -p --no-session --model openai-codex/gpt-6.2-sol --thinking high
"<request>"` (maintainer direction, 2026-11-24). Give it the code or the
diff to review, not the conclusion to confirm, and report its findings
with your own verification of each.

## CI and expensive-test discipline

Do not use hosted CI as an iterative debugger. Before requesting a hosted CI
run, complete the applicable local builds, tests, static validators, repository
checks, and final-commit scope checks. Confirm that the intended commit chain
and generated-evidence layout are final.

Preserve expensive intermediate results in commits or untracked, task-specific
work directories. Record the evaluated commit, worker-binary digest, corpus
identity, comparison-contract identity, target-policy identity, exact command,
exit status, and output digests. Reuse a completed SST or other expensive run
when these identities are unchanged and the task contract permits reuse. A
documentation-only, report-only, evidence-only, or validator-only edit does
not by itself justify rerunning unchanged emulator behavior; prove that the
build-relevant inputs and worker digest are unchanged instead. Never rerun an
unchanged failing hosted job without first retrieving its exact log and
addressing or explaining the failure locally.

Push and run hosted CI only after local validation and commit ordering are
settled. Prefer one final hosted run for the review candidate. If a hosted-only
failure requires another attempt, preserve the prior results, make the
smallest justified correction, rerun the affected local check, and avoid
repeating unrelated jobs or profiles.

## BIOS analysis documentation — canonical placement

**Publish BIOS analysis documents under `docs/bios/`.** Do not place new
interrupt/service reference documents under `docs/modernization/`, in the
emulator-source `bios/` directory, or only in a private work directory.
Use lowercase Markdown filenames based on the interrupt number, for example
`docs/bios/bios_int80h.md`; keep AH subfunctions in that interrupt's document.
Manual chapter numbers such as `601` are source references, not canonical
filenames. Include conventional-memory work layouts when established, and
clearly separate manual specifications, static ROM findings, and runtime
verification or unresolved hypotheses.

Publish independently written analysis only. Private source paths, asset
filenames and hashes, raw disassemblies, manual copies, ROMs, disk images,
and raw captures remain outside Git under the existing private-asset policy.

## Permanent bug-fix ledger

`docs/modernization/bug-fixes.md` is the permanent correctness ledger for
this fork. Update it in the same milestone and normally in the same commit
whenever a change fixes incorrect guest-visible behavior, a portability
crash or data-corruption risk, persistence/media handling, or a regression.

Each entry must identify the symptom, affected scope, demonstrated root
cause, correction, verification, milestone/task, and commit. Do not record a
hypothesis as a root cause. Keep unresolved defects in the ledger's open
section until evidence and a tested correction exist. Feature additions and
cosmetic restorations do not belong there unless they also correct a concrete
defect. Evidence documents and fixing commits must be clickable Markdown
links; commit links use the repository's GitHub commit URL with the full SHA.
Release notes may summarize the ledger but do not replace it.

## Repository invariants (steady state since phase 1)

- Sources and documentation are UTF-8 without BOM. Never introduce CP932
  content.
- EOL is LF throughout the current tree. Tool-mandated project formats remain
  declared in `.gitattributes`; do not add new CRLF files without an explicit
  repository-policy exception.
- Tracked paths are lowercase except tool- or project-mandated names listed
  by `tools/repo/check_case.py`, including top-level `CHANGES*.md` release
  notes. New paths must otherwise be lowercase.
- Never modify binary payloads: `romimage/`, ROM images, fonts, icons,
  cursors, or wave data.  A narrowly scoped distribution exception permits
  committing a reproducibly generated `.d88.xz` only when its directory has
  an explicit allow-list, the image listing proves that every stored file is
  a source-built and freely distributable payload, and the compressed image
  round-trips byte-for-byte to its generated raw D88.  A disk may be bootable
  if it meets these conditions; a disk that needs PC-Engine, NEC system files,
  or other non-redistributable payloads to boot does not.  A maintainer-
  approved exception (M106) admits the MIT-licensed MS-DOS 4.0 for the
  PC-88VA of the FreeDOS-88VA project as system files of a bootable demo
  disk: only from the pinned release `msdos4-va.2` image (its published
  SHA-256), only the files a `pcengine_disk.py vanilla` copy keeps, with the
  release's `LICENSE.TXT` on the disk and its boot sector and files checked
  by hash.  The raw D88, PC-Engine system files, private media, ROMs, and
  source templates remain untracked and must never be committed.
  A maintainer-approved exception (2026-12-06) admits raw `.d88` images of
  the free diagnostic disks under `z80-measurement/images/` only, so that
  they can be written to a disk as downloaded: each image is listed in
  that directory's allow-list, is rebuilt byte-for-byte by
  `z80-measurement/build.py` from the repository's sources, and holds only
  source-built, freely distributable files (ADR-0015 Amendment 1 for the
  ZEX programs; the M106 exception for the MS-DOS 4.0 system files).
  A maintainer-approved extension (2026-12-07) admits the pinned MIT
  LSX-Dodgers 1.67a PC-88 release (M209 update, 2026-12-22) in this same directory
  and allow-list, with ZIP, member image and upstream licence verified by
  SHA-256 and the licence included as `LSXLIC.TXT`. No other raw D88 is
  tracked, and a disk returned from a machine is not tracked as an image.
  A separate maintainer approval (M209, 2026-12-22) extends the distribution
  and pinned MIT LSX-Dodgers 1.67a exception only to the six pristine
  WAITPRB1-R1 `.d88.xz` files in `tools/hardware/waitprb/ALLOWED`, stored in
  that directory. The same ZIP, member and licence pins and on-disk
  `LSXLIC.TXT` are required. List every payload and its source/licence;
  only the pinned system and freely distributable source-built additions
  are allowed. Require raw and compressed SHA-256, reproducible XZ and
  byte-identical decompression to the source-built D88. No raw D88 or
  returned image is admitted there.
  The same M209 distribution conditions apply to the single pristine
  `tools/hardware/sound/m209-sound.d88.xz` in that directory's `ALLOWED`.
- A maintainer-approved exception (M216, 2027-01-01) admits the free
  PC88Behavior ROM set (MIT, clean-room, by its author's statement without any
  bytes of the official ROMs) in `extra/PC88Behavior/` only. Every file is in that
  directory's allow-list with its SHA-256, is rebuilt byte-for-byte from the
  pinned upstream commit by the repository's script, and is accompanied by the
  licences of PC88Behavior, GW-BASIC and the fonts used. Never edit these ROMs
  by hand, and never place a ROM of any machine there. All other ROMs stay out
  of Git.
- Treat private integration asset identities as sensitive. Tracked files must
  use neutral stable test identifiers; do not record private filenames,
  absolute paths, or hashes unless the maintainer explicitly authorizes that
  exact metadata. Keep raw private screenshots, logs, traces, and save files
  outside Git, and never stage, commit, or push them.
- **Prior consent for statements about using ROMs, disks, tapes or supplied
  media:** unless the maintainer explicitly authorizes the specific disclosure,
  do not state or imply that these inputs were obtained, available, used,
  loaded, booted, tested, compared or captured. This applies to commit subjects
  and bodies, all committed documentation (including task files, reports and
  ledgers), PR descriptions, release notes and other published records.
  Neutral case IDs, anonymized descriptions, counts and phrases such as
  "private inputs", "provided media" or "a ROM set matching MAME" do not
  exempt a statement that reveals use.
  Before each such disclosure, ask the maintainer, showing the exact proposed
  wording and destination, and wait for explicit approval. Permission to run
  a test, access an input, commit code or push a branch is not permission to
  disclose its use. Prior approval for another statement is not blanket
  approval. Without approval, keep those details outside Git and describe
  implementation changes or reusable test capabilities only; do not invent
  synthetic evidence, deny actual use, or imply an unapproved test result.
  Audit both messages and file contents before committing or publishing.
  Existing use disclosures are not grandfathered: flag them and request
  approval for removal or history rewriting rather than silently retaining
  them or rewriting unrelated history. General technical descriptions of
  supported hardware, formats and interfaces are distinct from claims that
  particular inputs were used.
- Technical references to commercial-machine ROM specifications use only
  MAME's published set and file names and SHA-1 values. This naming rule does
  not authorize disclosure of actual use; the prior-consent rule above takes
  precedence. Do not state who owns, dumped, or holds a ROM, where it came
  from, or that it was checked on hardware. Historical notes are subject to
  the same disclosure review, not an automatic exception.
- The maintainer's private reference tree (`pc88va-private-docs/`) is
  read-only for agents, except its `pc88va-utilities-cache/` directory,
  where the repository's tools may store archives they download (nothing
  else: no work files, builds, or logs there). Otherwise never create,
  modify, or delete anything under it:
  no work directories, scratch output, builds, logs, screenshots, or
  generated media. This includes audit or disassembly scratch
  (`*-audit-*`) and milestone work trees (`m<id>-*`), which have been
  found there and removed. Put task work under a task-specific directory
  elsewhere (for example `~/work/pc88va/m<id>-private/` or
  `~/work/pc88va/tmp/m<id>/`).
- Never re-encode, re-wrap, or reformat lines you are not changing.

## Hard rules

- One concern per commit. Renames (`git mv`) go in rename-only commits;
  reference fixups go in a separate, immediately following commit.
- Deletions happen only from a list the user has explicitly approved.
- New files created in phase 2 carry a 2-clause BSD header
  `Copyright (c) 2026 Nakata Maho` (see CONVENTIONS.md §New code).
  Never alter copyright headers of existing files.
- Do not restore the M57-deleted reference-tier paths (`win9x/`, `i286x/`,
  `cpuxva/memoryva.x86`, or `hlp/`) unless a task explicitly requires it.
  Use tag `archive/frozen-win9x-i286x-g56` for historical comparison.
- Core code (root, `io/`, `sound/`, `cbus/`, `vram/`, `*va/`,
  `cpu/upd9002/`)
  stays C. C++17 is allowed under `sdl2/` (frontend + GUI) and, when an
  approved third-party CPU core requires it, for CPU backends and thin
  compatibility adapters under `cpu/`. C++ and STL types must not cross
  existing C-facing subsystem or state-save interfaces. Other newly written
  emulator-core code remains C99 unless an ADR separately approves it.
- Vendored third-party code lives under `external/` with the exact
  version recorded in `docs/agents/DECISIONS/`. Never hand-edit it.
- Run the machine checks named in your task file (`tools/repo/*.py`,
  cmake builds) and paste their output into the PR description.

## Local-only statically linked H.264/AAC encoders

Maintainer policy: H.264/AAC encoder implementations may be statically linked
**only into explicitly opted-in, maintainer-local builds** for personal use.
This permission is not a patent clearance, a redistribution authorization, or
an exemption from the selected implementations' copyright/license obligations.
It does not authorize publishing a codec-enabled executable.

- **Maintainer-local personal builds MUST have MP4 encoding enabled.** On Linux,
  explicitly configure `VAEG_ENABLE_RECORDING=ON`, `VAEG_STATIC_FFMPEG=ON`,
  `VAEG_ENABLE_LOCAL_MP4_ENCODERS=ON`, and
  `VAEG_LOCAL_MP4_ACKNOWLEDGEMENT=LOCAL_ONLY_NO_DISTRIBUTION` using the reviewed,
  isolated local SDK. Do not silently substitute an encoder-OFF build when its
  dependencies are missing: report the local build as blocked instead.
- On macOS/Windows, a personal local build MUST enable recording/OS-native MP4
  support (`VAEG_ENABLE_RECORDING=ON`), using AVFoundation/Media Foundation.
  Keep `VAEG_ENABLE_LOCAL_MP4_ENCODERS=OFF` there: that option is Linux-only and
  must not replace the preferred OS encoder with bundled implementations.
  Maintainer-confirmed Windows local QA configuration: recording/OS-native MP4
  and librashader ON, application dependency libraries static, bundled encoders
  OFF. OFF here does not disable OS-native H.264/AAC export; Media Foundation
  and its encoder implementations are supplied by Windows, not statically
  bundled into vaeg. This does not waive the separate Windows runtime check.
- **Every non-personal-local build MUST explicitly set
  `VAEG_ENABLE_LOCAL_MP4_ENCODERS=OFF`.** This includes all CI, public/release,
  packaging, clean-build handoff and distribution builds, even when executed on
  the maintainer's own machine. Classify by intended use, not physical location.
  The OS-API adapter exception below does not permit bundled static encoders.
- The local-codec cache default must remain **OFF** as a fail-safe; the mandatory
  personal Linux ON setting above is an explicit build instruction, not automatic
  detection. Installed encoders, inherited environment or dependency caches must
  never silently enable it. Normal Native/Displayed FFV1/PCM recording remains
  independent of this option.
- **Never enable this option in any CI job**, including PR, branch, scheduled,
  test, debug, release, or self-hosted CI jobs. Configuration/build entry points
  must reject local-codec enablement in CI rather than silently producing a
  codec-enabled target. Do not upload such binaries, libraries, SDKs, symbols,
  source bundles, or dependency caches as CI artifacts.
- **Never include these statically linked H.264/AAC encoder implementations in
  a public release.** Release presets, packaging scripts and clean-build handoff
  helpers must explicitly keep the option OFF and reject conflicting local
  enablement. A codec-enabled local build must not be copied to release staging,
  the usual release destination, GitHub Releases, or other public downloads.
- Keep codec-enabled builds, dependency stages and caches outside Git and
  separate from ordinary/CI/release build trees. Do not commit or push encoder
  archives or local codec-enabled artifacts. Rebuild the normal release target
  in a fresh, option-OFF tree; never relabel or reuse a local codec-enabled
  executable or its application objects as a release build.
- Before implementing this option, add fail-closed configuration/packaging
  checks and focused tests for default-OFF, local explicit enablement, CI
  rejection and release rejection. Release dependency/configuration audits
  must prove that no H.264/AAC encoder implementation was pulled in through a
  static FFmpeg archive or another dependency. Absence of codec DLL imports is
  **not** evidence that static encoder code is absent. Keep the ordinary static
  FFmpeg encoder allow-list restricted to FFV1/PCM; do not expand it for this
  local-only feature.
- Pin and document the exact local encoder implementations and their licenses
  before linking them (for example, libx264's GPL/commercial licensing is
  separate from codec patents). Do not claim that private use, static linking,
  or an external/OS API automatically resolves all patent/license obligations.

M100s11 implements this boundary with `cmake/mp4_policy.cmake`, public-preset
markers, configure/pre-build static archive audits and focused negative tests.
See `docs/agents/DECISIONS/ADR-0018-post-recording-mp4.md`. Policy-only script-mode
test fixtures may simulate local settings, but must never configure/build a
codec-enabled vaeg target or compile/link encoder implementations in CI.

macOS/Windows OS-API export adapters may be built in normal CI/release profiles:
they call encoders already provided by the OS, rather than bundling encoder
implementations. Do not interpret this distinction as patent clearance or an
approval of the OS/application's license terms for every use or distribution.

## Validator design and negative-test isolation

Design new evidence and repository validators as three independently callable
layers:

1. content validation for schemas, counts, hashes, classifications, and
   semantic evidence;
2. protected-history validation for explicitly enumerated approved artifacts;
3. Git-topology validation for evaluated/evidence commit ordering and
   evidence-only commit scope.

The production entry point may compose all three layers, but focused tests
must call the smallest relevant layer. Do not make a content-mismatch test
depend on the current Git history, and do not make a commit-topology test
depend on a large real evidence corpus. Exercise Git-topology checks in a
purpose-built temporary repository.

Every fail-closed negative test must:

- start from a fixture that passes all checks relevant to that test;
- apply exactly one controlled mutation;
- assert a stable, machine-readable error code for the intended invariant,
  not merely a nonzero exit status or message substring;
- fail if an unrelated validator masks the intended failure;
- retain one final integration test that composes every layer.

Use explicit protected artifact manifests or closed path prefixes. Never
protect an open-ended parent directory when later milestones legitimately add
new children beneath it. Generators must write out of tree and be validated as
generated output before repository-placement or commit-scope checks run.
Generation must not require the future evidence commit to exist.

Keep stable error codes separate from explanatory text, for example
`M60D_FRAME_SET_MISMATCH` versus
`M60D_EVIDENCE_COMMIT_SCOPE`. A test for one code must not pass when it
receives the other. Do not add production bypass flags merely to make a
negative test reach its intended branch; isolate the underlying validator
function instead.

## Build reference

- Active: CMake >= 3.20. `cmake --preset linux-debug` etc. SDL2 is
  discovered via find_package/pkg-config by default, with the
  ADR-0006-pinned FetchContent path only where a preset opts into it.
  Dear ImGui is vendored under `external/imgui`.
- Archived reference: the former VS2017 v141/Win32 tree is available only at
  tag `archive/frozen-win9x-i286x-g56`; it is not a current build target and
  has no CI or compile-guarantee coverage.

### Local DOSBox on macOS arm64

On the maintainer's macOS arm64 setup, use the isolated DOSBox build at
`~/work/pc88va/dosbox/bin/dosbox` for DOS-based media build tools. Add it to
PATH for the child command only; do not install a system port or change the
login-shell PATH:

```sh
PATH="$HOME/work/pc88va/dosbox/bin:$PATH" \
  VAEG_OPENWATCOM_BACKEND=dosbox \
  VAEG_OPENWATCOM_DOS_ARCHIVE="$OPENWATCOM_ARCHIVE" \
  tools/pc88va/build-utility-disk.sh --source "$SYSTEM_01" --output "$UTILITY_FDD"
```

This is DOSBox 0.74-3 with a console entry point and local SDL libraries,
not a GUI-tested application or a fully static executable. Keep the whole
`~/work/pc88va/dosbox/` installation together; its launcher confines HOME
and configuration to that directory. Source/build identities and logs are
recorded in its `BUILD-REPORT.md` and `build-manifest.json` outside Git.
The compiler archive binding is the exact release pinned by
`tools/openwatcom/containerfile`; the DOS backend verifies it before using
its `binw` tools. See `docs/modernization/pc88va-utility-media.md` for the
backend contract and `docs/agents/reports/m142_utility_media_regression.md`
for the subsequent WSP/DIET/JWasm, compiler, media and scoped boot results.
Tool availability alone is not a complete utility-media or runtime PASS.
If this local installation is unavailable, report it rather than silently
installing system packages or falling back to a container.

### Colima and Docker storage

Create a dedicated directory under the current working directory for Colima
and Docker runtime storage, for example `$PWD/build/container-runtime/`.
Keep Colima configuration, VM disks, and Docker image/container data there;
configure `COLIMA_HOME` and any underlying VM storage paths accordingly.
Docker images must reside in that local VM/daemon storage, not a shared default
Colima environment or an unrelated Docker daemon. A local Dockerfile or bind
mount alone does not satisfy this storage requirement. Keep generated runtime
files out of Git. Do not move or delete existing environments without approval.

Select vaeg's dedicated daemon per process with `DOCKER_HOST` or an explicitly
selected, project-specific `DOCKER_CONTEXT`. Never run `docker context use`,
change the persisted global current context, or overwrite another project's
context definition. `DOCKER_CONTEXT` takes precedence over `DOCKER_HOST`:
when selecting a Unix socket with `DOCKER_HOST`, unset inherited
`DOCKER_CONTEXT` in the child process, not in the user's login-shell setup.
Fail if the dedicated runtime/socket is unavailable; never fall back to the
shared/default daemon. Start Colima with `--activate=false`; newly created
runtimes must use project-specific profile names to avoid context-name
collisions. Do not rename or recreate an existing runtime without approval.

On the maintainer's macOS setup, `~/work/tmp/vaeg-container` is a local-only
wrapper for the existing vaeg runtime. It sets `COLIMA_HOME` and `DOCKER_HOST`
for its child command, clears inherited context/TLS overrides, and leaves the
global context untouched. Use it when an explicitly needed container workflow
runs on this setup, for example:

```sh
~/work/tmp/vaeg-container docker info
```

The standard macOS MinGW build does **not** use this wrapper, Docker or Colima;
it uses the installed MacPorts cross-toolchain as described below.

The wrapper stays outside Git. On other setups, apply the same process-local
selection to that checkout's dedicated runtime; do not assume this local
wrapper exists. Verify that `docker context show` is unchanged after use.

### Clean-build handoff

Whenever a clean build is needed, including the "build from clean
checkout" step of a human gate, produce a fully static MinGW-w64 build of
the pushed commit using the host-specific standard path below.

**Never use Docker or another container for this build** (maintainer
direction, M176): on Linux the maintainer's machine is ordinary Linux, so
cross-build with the distribution's MinGW-w64 toolchain through
`tools/release/build-mingw-macports.py`, as below. Do not start with
`build-mingw-static-container.sh` and fall back; use it only when the
maintainer explicitly asks for a container build.

**On macOS, use the already installed MacPorts MinGW-w64 toolchain.** This is
not a container fallback: it is the standard macOS build and handoff path.
Select MacPorts' `x86_64-w64-mingw32-gcc`, `g++` and binutils from `/opt/local/bin`
for the child command only. A stopped or unavailable Docker/Colima daemon is
not a macOS MinGW build blocker. Do not start a container, install or modify
system ports, or change the login-shell PATH for this build.

Bind `MINGW_SDK` to the existing reviewed, isolated target-dependency SDK under
`~/work`; keep it separate from the new work directory. Use `main` or the
canonical lowercase milestone for the explicit build track:

```sh
PATH="/opt/local/bin:$PATH" \
  python3 tools/release/build-mingw-macports.py --commit <full-sha> \
  --work-dir ../vaeg-mingw-<short-sha> --sdk-dir "$MINGW_SDK" \
  --build-track <track> --jobs 4
```

The helper creates a fresh clean clone and application build with the
`mingw-macports` preset. Only hash-validated target dependencies may be reused;
never application objects or an old executable. Recording, native Windows
Media Foundation MP4 and librashader remain ON; bundled local H.264/AAC
encoders remain explicitly OFF. If the MacPorts tools or SDK are unavailable
or fail validation, report that precise cause rather than substituting a
container or a recording/shader-OFF build. See `BUILD.md` for prerequisites.

**On Linux x86_64, use the installed distribution MinGW-w64 toolchain** with
the same helper, without Docker or another container. `x86_64-w64-mingw32-gcc`
and `g++` under `/usr/bin` must use the posix thread model (on Debian/Ubuntu
select the `-posix` alternatives); the helper fails with
`MACPORTS_THREAD_MODEL` otherwise. A missing Docker daemon is not a Linux MinGW
build blocker. Do not install or change system packages or alternatives for
this build; report a missing tool instead. Bind `MINGW_SDK` to the isolated
Linux target-dependency SDK, `~/work/pc88va/mingw-sdk-linux`:

```sh
python3 tools/release/build-mingw-macports.py --commit <full-sha> \
  --work-dir ../vaeg-mingw-<short-sha> --sdk-dir "$MINGW_SDK" \
  --build-track <track> --jobs 8
```

The toolchain prefix defaults to `/usr` on Linux (`--ports-prefix` overrides it)
and the `mingw-macports` preset is reused with that prefix. The container
helper `tools/release/build-mingw-static-container.sh --commit <full-sha>
--recording` (pinned Ubuntu 24.04, `mingw-cross` preset) remains available
only when the maintainer explicitly asks for a container build; the container
storage and daemon-isolation rules above then apply.

Both paths keep SDL2, LibArchive, zlib, xz, librashader, FFmpeg and MinGW runtimes
static, verify the embedded source/date/track identity, audit the FFmpeg encoder
archive, and restrict PE imports to Windows system DLLs. Never reuse an existing
application build tree. Hand the maintainer the absolute path of `output/vaeg.exe`,
its SHA-256 and the absolute path of `output/BUILD-REPORT.md`. Cross-build/import
success does not establish Windows execution or presenter coverage.

### Maintainer release handoff

When the maintainer says to copy release builds to "the usual place", the
destination is:

`/mnt/c/Users/maho/Dropbox/Documents/Emulators/PASOCON/NEC PC-88VA/vaeg_new/`

- Copy `build/linux-release/sdl2/vaeg` there as `vaeg`.
- Copy the MinGW release executable there as `vaeg.exe`; its source is
  `build/mingw-release/sdl2/vaeg.exe` for a native build or
  `build/mingw-cross/sdl2/vaeg.exe` for the Linux cross-build.
- Verify each copied executable against its build artifact with `cmp` or
  SHA-256.

The destination is outside `~/work`, so under the filesystem access
boundary agents do not write there: put the two executables in
`~/work/pc88va/release-handoff/` as `vaeg` and `vaeg.exe`, verify them as
above, and give the maintainer their absolute paths and SHA-256 values for
the copy.

This is a maintainer-local directory outside Git. Unless explicitly requested,
replace only `vaeg` and `vaeg.exe`; do not alter or inventory its ROMs, disk
images, configuration, save data, or other private integration assets.

## Release identity and artifact names

Maintainer-approved policy (M142, amended after the main-build handoff): keep
the date as the release number and always display BOTH the build track and
the actual source commit's first **eight** hexadecimal characters, not six.

- Main build display: `Rel.20261101 (main, 8f24e727)`.
- Milestone build display: `Rel.20261101 (m142, 2bad38ce)`; use the canonical
  lowercase milestone label (`m60a`, `m62b1`, etc.) for other milestone builds.
- Build track and accepted release scope are distinct. A main build can contain
  accepted work through M142; displaying `main` must not erase that separately
  declared milestone. Keep the source milestone's `-dev` acceptance marker in
  metadata/package identity until the gate is accepted, even though the display
  track itself is `m142`. Neither track nor a successful build grants acceptance.
- Configure with `-DVAEG_BUILD_TRACK=main` or `-DVAEG_BUILD_TRACK=m142` when the
  checkout is detached or the build track must be explicit. Attached main
  checkouts select `main`; other checkouts default to the explicitly declared
  source milestone without `-dev`, never the highest task filename. Clean-clone
  build helpers must carry the intended track across checkout/detachment.
  MacPorts accepts `--build-track`; the container helper accepts the process-local
  `VAEG_BUILD_TRACK` environment variable. Both preserve current main HEAD's
  track automatically. Historical/tag/milestone builds should declare it explicitly.
- Official Windows archive: `vaeg-20261029-m141-windows-x64.zip`.
- Keep the executable inside the archive named `vaeg.exe` (native Unix/macOS:
  `vaeg`); do not append the date, milestone or SHA to the executable name.
- Declare the source milestone explicitly in tracked build metadata. Never
  infer it from the latest commit subject, the highest task filename, or the
  most recently merged branch: later documentation commits can carry an older
  milestone ID, and historical parallel IDs do not establish release scope.
- Use the same generated identity for the window title, About, `--version`
  and build report. Keep the date-only release value available separately for
  existing format/version compatibility; the descriptive suffix is not a
  reason to change state or operation-record wire formats.
- Release packaging must use that declared milestone and distinguish official
  releases from `-dev` candidates. Do not publish a development milestone as
  accepted merely because its build succeeded. Development archive names must
  also distinguish the source SHA when more than one candidate is produced.
- Existing published tags, releases and asset names are immutable. Apply this
  naming policy to future builds/releases; do not rename or replace old assets
  or publish a new release without the maintainer's release authorization.

## GUI text in both languages

Every change that adds or alters GUI text includes its English version in the
same milestone (maintainer, 2027-01-01): menus, dialogs, the status bar,
messages and tooltips. Write `TR("日本語")` where the text is drawn and add or
update the pair in `sdl2/gui/ui_text.cpp`, as `sdl2/gui/README.md` ("Display
Language") describes. Run `vaeg_ui_text` and `vaeg_ui_text_coverage`, and check
that the English text fits where it is drawn.

## Posts for X

Every draft of a post for X includes the tags `#88va` and `#vaeg`
(maintainer, 2027-01-01) and, tags included, fits the 280-character limit,
where a Japanese character counts as two and a URL as 23. Agents only draft;
the maintainer posts.

## Commit messages

UTF-8, LF, English subject, canonical `M<id>:` prefix. The ID is an integer
or an integer followed by one lowercase letter and an optional nonzero decimal
suffix, such as `M58:`, `M60a:`, or `M62b1:`.
