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
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->
# ADR-0016: The V1/V2-mode series and its parallel V3 work

## Status

Accepted by the maintainer on 2026-10-02.

## Context

The PC-88VA's V1/V2 modes run the µPD9002 in its Z80 emulation mode on the
VA chipset in PC-8801 compatibility decoding. M76 through M102 built and
validated the CPU side of that mode (the uPD70008-compatible main-CPU
adapter, flag rules R1–R11, the undocumented and undefined opcode set
R12–R19, CALLN/RETEM and the live IVT read). The machine side — mode
register, 8801-style memory banking, text CRTC, keyboard matrix, display
pipeline in compatibility mode — does not exist in vaeg yet.

This is far more work than one milestone, and it must not block unrelated
V3-mode work (SGP and display features), which the maintainer wants to run
in separate sessions at the same time.

One usable behavioural reference exists: X88000 by Manuke
(<https://quagma.sakura.ne.jp/manuke/x88000.html>), a PC-8801-series
emulator released into the public domain. It emulates a PC-8801, not a
PC-88VA in compatibility mode.

## Decision

### Two milestone series, two worktrees

- **V1/V2 series: `M103a`, `M103b`, … (lettered).** Work happens on the
  integration branch `topic/v1v2-mode`; each lettered milestone is its own
  task file, its own branch off the integration branch, its own human gate,
  and is merged to `main` as soon as its gate passes. Until the mode is
  usable, every V1/V2 code path stays behind a build-time or configuration
  feature flag so that `main` remains shippable at every merge.
- **V3 series: `M104`, `M105`, … (integer).** Ordinary one-milestone
  branches off `main`, as before. The first reserved identifier, `M104`,
  is for SGP work.
- The two series use separate worktrees and must not edit the same
  subsystem in the same milestone pair. Shared infrastructure (the register
  model, state-save sections, the main-CPU adapter) is landed on `main`
  first — `M103a` is such a milestone — and both series rebase from there.
  A series that lets `main` advance underneath it takes `main` at the start
  of its next milestone.

### Priority and gates

- **V2 first** (PC-8801mkIISR level). V1 follows once V2 is usable.
- The V1/V2 series is complete when, on a PC-88VA2 configuration in vaeg:
  1. **N88-DISK BASIC V2** boots from a user-supplied disk image and
     accepts keyboard input and disk commands, and
  2. the **PC-8801mkIISR DEMO** runs.
  Each lettered milestone defines a smaller observable step toward these
  (for example Debug 8800's banner, the `Ok` prompt, keyboard echo, the
  first graphic frame).

### How X88000 is used

- As a **behavioural reference for the PC-8801 side** (memory banking
  ports, µPD3301 text CRTC, 8255 keyboard matrix, graphic VRAM layout and
  timing), not as code to transplant. The VA's compatibility mode is the
  VA chipset with 8801 decoding (`upd9002-upd70008-mode.md` §8), so vaeg's
  implementation follows the VA's own compatibility layer and the VA ROMs,
  and uses X88000 to check what 8801 software expects.
- Where a routine is nevertheless derived from X88000, the file header
  states the origin, the X88000 version and the public-domain status, and
  the deriving milestone records the exact source file and revision here
  under "Derivations". No X88000 file is vendored under `external/` unless
  a later ADR approves one.
- The 8801-side ROMs needed by V1/V2 mode (N88-BASIC, Debug 8800, the
  sub-ROMs) are already in the VA ROM set (`upd9002-upd70008-mode.md`
  §4.4–§4.6). No additional ROM image is introduced.

### M144a amendment: independent LSI versus VA emulation

The maintainer explicitly approved complete separation of the independent
PC-8801/PC-8001 family's uPD3301 from the VA/VA2 firmware/TSP emulation path,
and approved taking the independent model from X88000. The earlier
"behavioural reference, not transplant" rule continues to apply to VA hardware;
it does not prohibit this independently owned LSI model.

The independent controller must own its commands, registers, cursor, timing,
DMA connection and saved state. It must not obtain those from TSP fields or
VA firmware working memory. Non-VA adaptations added to the VA 3301 emulation
path are approved for removal as the independent route replaces them. Native
VA compatibility behavior, including its 40-column cursor width, is retained.
Shared pixel buffers or stateless glyph helpers are not shared device state.

`io/upd3301.c/.h` starts the C99 port from the pinned 1.5.3 `PC88Crtc.cpp/.h`
by Manuke: reset defaults, command/parameter handling, status and frame-based
blink phase. Original attribution and the adaptation's BSD notice are retained.
Unlike the earlier independent reimplementations, this is an explicitly
identified command/state adaptation. It is not an as-is vendoring of the C++
class. The source page identifies the source as PDS (Public Domain Software).
No ROM, private execution result or private disassembly is incorporated.

At the initial command-state checkpoint, only the standalone test compiled
this subset. Timing tables, VRAM WAIT estimates, interrupt delivery, DMA bus
traffic, pixel rendering and machine-SAV integration were not yet ported or
connected. In particular, a
caller-provided frame boundary is not a clock implementation, and the source's
shared status bit for two interrupt requests is preserved as a source-model
contract, not declared verified hardware behavior.

The next subset, `io/pc88_text_dma.c/.h`, adapts the same archive's
`PC88Z80Main.cpp::WriteIO_64/WriteIO_68` and `PC88Z80Main.h::GetTVRam`.
This is board-side DMA control, not a register block inside the uPD3301:
64h alternates address bytes; 68h resets the byte phase and supplies the
source model's `(mode & 84h) == 84h` enable condition. It is not a complete
8257 implementation: count/status/other-channel ports and timed transfers
remain unimplemented, and the enable condition is a source-model contract.

The C adaptation takes the reset address from its board caller, keeps address,
mode and byte phase per instance, and resolves the 16-bit wrapped address
before selecting main RAM or the fast-text F000h window. Read-only views use
explicit buffer lengths and reject a missing/short selected source without
falling back to a different memory bank. They do not invoke the CPU memory
bus, apply CPU ROM/bank switching, or alias VA TVRAM/TSP state. These views are
not DMA bus transactions. These independent subsets remain test-only until
board wiring, clocking, rendering and machine-state integration are qualified.

`vram/pc88_text.c/.h` next derives row decoding from the pinned
`X88ScreenDrawer.cpp::RatchText`: transparent mono/color attribute walks,
start/end-position lists, one pair per displayed cell, packed carry between
rows, and the source's full-cell reverse cursor. The C implementation uses a
bounded row snapshot and returns packed 40-cell or 80-cell output instead of
80 records with alternate placeholders. It does not perform the source's
unused read beyond the final attribute pair. No-attribute mode has an 80-byte
pitch; transparent modes have `80 + 2 * pairs` bytes.

Nontransparent/reserved modes and non-80-logical-slot geometry are explicitly
rejected rather than inheriting the source drawer's silent plain-text fallback.
A separately written glyph-row mask helper applies decoration/reverse and
8-to-16-pixel horizontal expansion. Vertical scaling, font/PCG selection,
palette/graphics priority, display blanking and clocked scanout remain caller
responsibilities. This is not a complete renderer or qualification of physical
cursor shape/mode bits. VA CURDEF and VA text rendering are untouched.

The vertical clock extension adapts `PC88Crtc.h::UpdateTimings`, `PassClock`,
`ResetCounter` and `IsVSync`, without the source's VRAM WAIT estimator or
horizontal scan counters. The source-model cycle/sync microseconds are
16270/3755 (low/20), 16020/3505 (low/25), 17720/1611 (high/20) and
18050/1933 (high/25). As in the source, a scanline count divisible by eight
selects the 25-line timing table. These values are not hardware measurements.

The C implementation keeps a 64-bit countdown in device ticks scaled by
1,000,000, preserving fractional ticks at non-integer-MHz clock rates. Bulk
advances use division rather than one loop per frame, retain the source's
16-bit frame-counter wrap and latch the vertical request independently of
display/DMA enable. R2 changes preserve the remaining countdown; START and
RESET COUNTERS restart it; interrupt acknowledge does not reset it. The board
adapter must supply an explicit device clock domain, not unscaled main-CPU
batches, host frame callbacks or wall time. The numerical clock guard is not
full SAV/model validation. All components still run only in standalone tests;
no VA/M135/FDC timing, IRQ delivery or application scheduler is changed.

`io/pc88_display_state.c/.h` adds the explicit state codec for these
dependent components: a 32-byte little-endian versioned payload covering the
controller, the byte-phase DMA control and the clock countdown. It is not a
native struct dump. Every field is validated (command/parameter consistency,
binary flags, interrupt masks, attribute bit 3, DMA enable agreement with
the mode byte, numeric clock bounds) against a caller-supplied clock binding
before either direction commits; version/size/argument failures are distinct
and outputs remain unchanged on rejection. The codec performs no machine
identity check, no legacy migration and registers no SAV section; those
belong to the future machine integration. The binding rule deliberately
rejects a saved device whose clock profile differs from the board's current
configuration rather than silently rescaling the countdown.

### Derivations

The earlier table entries were re-implemented from X88000 1.5.3 (public domain; source archive
`x88_1_5_3_src.tar.gz`, SHA-256
`66bc0b69d5a394e2195b5e277093eebcc045fbb3930c03637aa106394ae83cf3`,
<https://quagma.sakura.ne.jp/manuke/x88src.html>); no code copied:

| Milestone | vaeg code | X88000 source | What |
|---|---|---|---|
| M103c | `vram/maketextva.c` (`makeline_3301`) | `X88ScreenDrawer.cpp`, transparent attribute mode | µPD3301 attribute-pair walk and carry across rows |
| M103d | `memoryva/memoryva.c` (`n88_gvram_ex_read`/`_write`) | `PC88Z80Main.cpp`, `ReadMemoryGVRamEx`, `WriteMemoryGVRamEx*` | GVRAM extended access: latch, comparison read, ALU and copy modes |
| M103d | `vram/scrndrawva.c` (multiplane 1 bit/pixel merge) | `X88ScreenDrawer.cpp`, monochrome modes | Colour and reverse rule for graphics dots (the merge itself follows the VA technical manual) |
| M103e | `io/memctrlva.c` (`E2h`/`E3h`) | `PC88Z80Main.cpp`, `ReadIO_E2`/`WriteIO_E2`/`ReadIO_E3`/`WriteIO_E3` | Port numbering and bit layout of extended RAM control |
| M114 | `io/memctrlva.c` (port 31h on a PC-8001 model) | `PC88Z80Main.cpp`, `WriteIO_31_N80` | PC-8001mkII meaning of port 31h bits (all-RAM, graphics enable) |
| M115 | `io/pcg88.c` | `PC88Pcg.cpp` (`Reset`, `WritePcgPort`, `WriteITimerPort`, `GetITimerCounterValue`), `X88000.cpp` (`PcgSoundOutput`), `PC88Z80Main.cpp` (port map) | PCG-8100/8800 character RAM, banks, ports 00h-03h, 8253 counters at 0Ch-0Fh and the 4 MHz/count tone |

M144a implementation follow-up uses the same pinned 1.5.3 archive for
`PC88Z80Main.cpp::WriteIO_32` and `PC88Z80Main.h::Set*InterruptMask`:
`io/sysportva.c` resets independent selection on compatible GVAM edges;
`io/pic.c` clears newly unmasked source latches, retaining the VA bridge's
already offered vector transaction. These are independently implemented
port contracts, not new physical-VA measurements. The maintainer also
requests independent PC-8001mkII/SR emulation and PC-PR201 PDF output;
those additions remain in progress.

The subsequent M144a `io/pc8001_video.c` primitives independently reimplement
`PC88Z80Main.cpp::MemBankRomRamMode_N80`, `MemBankIERomMode_N80`,
`MemBankGVRamMode_N80/Ex_N80`, and `X88ScreenDrawer.cpp::DrawGraphics`
N80 colour addressing rules from the same pinned 1.5.3 archive. They cover
ROM-source/offset selection, the 8000h-BFFFh VRAM aperture, packed mkII pixels
and SR planar/page composition. At this checkpoint only the unit test target
links them; production device/ROM/state integration remains unfinished.
No third-party file or ROM/font data is copied into the tree.

The next M144a checkpoint connects ROM-source selection to the memory bus,
adds optional fourth-ROM input and the SR BASIC/IE buffers, relocates the N80
GVRAM aperture and persists model/bank registers in `N80BANK`. The maintainer
approved `e8.rom` explicitly as an optional X88000-compatible input name after
its non-MAME-qualified provenance was explained. Banking/SAV tests exercise
production dispatch, not guest CPU I/O-trap routing; display and full SR
startup remain unfinished. See the task's production banking checkpoint.

M164 (maintainer direction, 2026-11-22) ports X88000's PC-PR201 printer
from the same pinned 1.5.3 archive: `ParallelPR201.cpp`/`.h` and
`ParallelPrinter.cpp`/`.h` (command parser and page model) into
`io/pr201.c`/`.h`, and the page geometry of `X88PrinterDrawer.cpp` into
`sdl2/pr201_raster.cpp`. Unlike the entries above, this is a port of the
public-domain logic, stated in each file header. X88000's host-specific
drawing (GDI, cairo, PostScript) and host fonts are not used: pages are
rasterized at 160 dpi with the bundled Noto Sans JP and written as PDF by
vaeg's own `sdl2/pr201_pdf.c`.

Each choice and its status is listed in
[`v1v2-mode-decisions.md`](../../modernization/v1v2-mode-decisions.md).

## Notes on the implementation (2026-10-04)

- **No feature flag.** M103b–M103f did not put the V1/V2 paths behind a
  build or configuration flag. They run only when the VA ROM selects V1/V2
  from the boot media; V3 software never enables them (port 153H bit 6 and
  the I/O trap are set only on that path; the 8214 interrupt mode is the
  reset default, which V3 software leaves by writing 158H), and each gate
  rechecks V3 boot and the bundled demo. The maintainer accepted this
  (no flag) on 2026-10-04.
- **Series gate.** N88-DISK BASIC V2 operates (M103d) and the
  PC-8801mkIISR DEMO runs (M103e); both await G103d/G103e. V1 mode has not
  been run (no V1 media).

## Consequences

- `docs/agents/ROADMAP.md` lists both series. A session reads only the
  next task file of its own series.
- `main` may contain partial V1/V2 code behind a flag. Releases do not
  advertise the mode until the series gate passes.
- Conflicts between the series are resolved by landing the shared piece on
  `main` as its own lettered or integer milestone, never by cross-merging
  topic branches.
