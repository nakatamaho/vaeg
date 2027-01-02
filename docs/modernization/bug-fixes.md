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
# VAEG Fork Bug-Fix Ledger

This is the permanent index of demonstrated correctness fixes in the
maintained VAEG fork. It complements release-oriented `CHANGES*.md` files and
milestone-oriented `docs/agents/tasks/M*.md` records. It is not a feature
list.

The initial historical entries below cover the major active-tree fixes whose
cause and correction can be recovered from the milestone records and commit
history. Smaller build-only and presentation changes remain in their task
documents and git history. New correctness fixes must be added here when they
land.

## Maintenance Rules

### M105 — Port 40h sound (CMD SING, game sound) sounded wrong

- **Symptom/scope:** on the VA in V1/V2 mode, sound made by toggling port
  40h bit 7 (`CMD SING`, game sound) sounded unclear and as if its timing
  were off, at 100 % speed (maintainer report during G105 checks,
  2026-10-07; open since then).
- **Demonstrated cause:** three defects later demonstrated and fixed
  together explain it. The CPU-clock-to-sample ratio was truncated, so
  every beeper edge drifted within each sound_sync interval and left
  frame-rate sidebands on every harmonic (M181). The port sound averaged
  its level over each sample, so the square wave's harmonics folded into
  the audible band; `fbeep` serves every machine, the VA included (M181).
  The emulation and the audio device drifted apart until blocks were
  padded with sound generated ahead of the emulation (M180).
  A later report (M106) that the VA's `BEEP` (bit 5) pitch was also wrong
  is covered by the same clock-ratio and pacing fixes.
- **Correction:** see those entries: `beep_clocks_to_position` and
  `portsound_generate` in `sound/beepc.c` and `sound/beepg.c`, and
  `sound_pacing_adjust`.
- **Verification:** the maintainer confirmed that the port sound and the
  VA's `BEEP` pitch are fixed (2026-12-10); selftests `beep-clock-position`, `88-portsound` and
  `vaeg_sound_generation` with their negatives.
- **Milestone/task/commit:** [M181 task](../agents/tasks/M181_8801_port_sound.md),
  [61d2b800](https://github.com/nakatamaho/vaeg/commit/61d2b800259da626bcbcddc86a00168b3fba1217),
  [49ee4d4b](https://github.com/nakatamaho/vaeg/commit/49ee4d4bc2b95d94a5a22525cc0cd6d92ea5f7b0);
  [M180 task](../agents/tasks/M180_8801_wait.md),
  [edf731f9](https://github.com/nakatamaho/vaeg/commit/edf731f9b609cfd868953fa4a3b5823e857aefcf).

### M216 — The last machine's BASIC ROM stayed after a switch to the VA

- **Symptom/scope:** after a PC-8801 model from `extra/`, a switch to a VA
  whose `varom1` file is missing or short ran the VA's V1/V2 mode with the
  other machine's N88-BASIC.
- **Demonstrated cause:** `romva_initialize` cleared the ROM's "exists" flags
  but not `rom1mem`, and the N88-BASIC reads do not look at the flags.
- **Correction:** the space is filled with FFh before the ROM is loaded.
- **Verification:** code inspection (independent review) and the local ctest.
- **Milestone/task/commit:** [M216 task](../agents/tasks/M216_pc88behavior.md),
  [2991980b](https://github.com/nakatamaho/vaeg/commit/2991980b4ea8119cf2db01bc95ac7fc81fcd2b5a).

### M216 — A state saved while the drive motors started did not load

- **Symptom/scope:** `load-state` failed for a state saved within about 0.5 s
  of the start of the FDD motors, and left the motors starting. On pbios, whose
  motors start at reset, this was every state from the first half second.
- **Demonstrated cause:** the event tables of the state file had no entry for
  `NEVENT_FDDMOTOR` and its callback, so the load dropped the event.
- **Correction:** both are in the tables. Files saved without them still fail.
- **Verification:** `test_state_while_motors_start` of
  `tests/pc88va/test_pc88behavior_boot.py` fails before and passes after.
- **Milestone/task/commit:** [M216 task](../agents/tasks/M216_pc88behavior.md),
  [fbb909f7](https://github.com/nakatamaho/vaeg/commit/fbb909f721c99b19cfc125a387e29ed72ddcdef7).

### M215 — SR-generation machines ran at the wrong speed

- **Symptom/scope:** against published times of one machine-code program, the
  PC-8001mkIISR ran about 15% too slowly; the PC-8801mkIISR to MR in V1S ran
  about 10% too fast with the text displayed and 19% too slowly with it
  stopped; the FH and later except the MA had no waits at 8 MHz.
- **Demonstrated cause:** the PC-8001mkIISR borrowed the PC-8801mkII's wait in
  M1 (M210), and the PC-8801 models still used the averaged shares of M180 and
  M181, which are not the text DMA's cost. The published times fit no memory
  wait plus the text DMA, and, for V1S with the text displayed, one clock in M1.
- **Correction:** `CurrentWaitProfile` in `cpu/upd9002_upd70008.cpp` and
  `n80_crtc_bus_stall` in `io/n80_crtc.c`: the values above; the FH and later
  use the MA's waits, except the FE2 and MC at 8 MHz (8MHzH, none). Inferred:
  these machines were not measured.
- **Verification:** the program's instructions run in vaeg within 0.7% of the
  published time in all 12 PC-8801 and PC-8001 conditions; ctest
  `vaeg_upd9002_brkem_upd70008` (`M215_SR_M1`, `M215_MW_MODEL`) and selftest
  `88-bus-share`.
- **Milestone/task/commit:** [M215 task](../agents/tasks/M215_sr_wait_profiles.md),
  [68e6a14e](https://github.com/nakatamaho/vaeg/commit/68e6a14e9b4e5e48bef56ab3dfb2c94263620e71).

### M212 — Conditional transfers to the next address were charged as not taken

- **Symptom/scope:** in the uPD9002's compatible mode on the PC-88VA, VA2
  and VA3, a taken `JR cc`, `DJNZ`, `JP cc`, `CALL cc` or `RET cc` whose
  target is the next address (`JR NZ,+0`, `DJNZ +0`) took the time of one not
  taken, so delays written with them ran too fast. The PC-8801 and PC-8001
  models and the FDD unit's CPU are not affected.
- **Demonstrated cause:** `cpu/upd9002_upd70008.cpp` called a transfer taken
  when the PC after it was not the next address, which cannot tell this case.
  The same comparison kept the VA's data access history over such a
  transfer, which changed the time of a following `JP cc`.
- **Correction:** `BranchTaken()` decides from B or F before the instruction
  runs, also after a DD or FD prefix. The cost values are unchanged.
- **Verification:** ctest `vaeg_upd9002_brkem_upd70008` compares a transfer to
  the next address with one 16 bytes further for all 29 opcodes, with and
  without DD, taken and not, VA and VA2, H and S (464 cases). All 232 taken
  cases failed before; none fails now.
- **Task/commit:** [M212 task](../agents/tasks/M212_conditional_branch_cost.md);
  [7df3f11f](https://github.com/nakatamaho/vaeg/commit/7df3f11fb5b5d10fdecf89874801c162d4a21408).

### M211 — SGP 1-bpp expansion with TP=1 combined the old destination

- **Symptom/scope:** in 320x200 65536-colour mode, glyphs a commercial
  PC-88VA game draws one after another in a work area, reads back and
  composes on its picture came out as checkered blocks of every glyph so
  far; a PC-88VA3 shows clean text.
- **Demonstrated cause:** expanding a 1-bpp source with TP=1, the SGP takes
  the old destination as zero in all sixteen operations, at 4, 8 and 16 bpp,
  in main RAM and GVRAM, for BITBLT and PATBLT. SGPROP measured this on a
  PC-88VA and a PC-88VA2 with the same result. `io/sgp.c` used the real
  destination. The game draws with the graphics BIOS's XOR PUT (`AL=21h`),
  which becomes two such BITBLTs in mode 0106h.
- **Correction:** `write_dest2()` passes zero as the destination of the
  operation in this case; OP=3 (D) then stores zero. Zero source bits still
  leave the destination alone, and TP=0 is unchanged. SGPROP2 also showed that
  LINE with TP=1 draws as with TP=0; vaeg skipped colour 0 there, and now
  draws it.
- **Verification:** the emulator's SGPROP and SGPROP2 result files on the VA and
  VA2 models are byte-identical to the machines'. The self-test holds the
  measured tables (expansion: three depths, TP=0 and 1, sixteen operations;
  LINE: both colours, TP=0 and 1, sixteen operations). The same INT 87h calls left
  one uniform colour before and clean glyphs after.
- **Report/task/commit:** [issue #99](https://github.com/nakatamaho/vaeg/issues/99)
  by ume-3, who found the cause and wrote SGPROP;
  [M211 task](../agents/tasks/M211_sgp_expand_xor.md);
  [SGP notes, section 10.3](upd92017-sgp.md#103-1-bpp-expansion-with-tp1);
  [77a33e19](https://github.com/nakatamaho/vaeg/commit/77a33e19d5a31b691f90b017450dc7623c58a218).

### M210 — Text DMA waits too short at 15 kHz and 20 rows

- **Symptom/scope:** on PC-8801mkII and MA models in S mode with the 15 kHz
  monitor or 20 text rows, programs ran too fast and CPU-made tones were too
  high: at 15 kHz and 25 rows the text took 22% of the time instead of 28%.
- **Demonstrated cause:** M209 measured at 24 kHz and 25 rows and stored the
  result as a share of the display period. The DMA moves a fixed number of
  bytes a frame: published PC-8801FH losses at 24 and 15 kHz with 25 and 20
  rows, and M209's own value, all come to 6 clocks a byte at 4 MHz.
- **Correction:** `n80_crtc_bus_stall()` derives the share from the text bytes
  and the display period (`n80_crtc_text_dma_share()`).
- **Verification:** ctest `vaeg_upd9002_brkem_upd70008` checks the four FH
  losses; a CPU-made tone measured in vaeg follows them within 0.2%.
- **Task/commit:** [M210 task](../agents/tasks/M210_n80_mkii_wait.md);
  [bf187a9e](https://github.com/nakatamaho/vaeg/commit/bf187a9ee5e1c75aa5d549be6985c7e82e676e11).

### M209 — Missing short keystrokes and late releases after synthetic input

- **Symptom and cause:** In V1/V2 outside PC-8001, Shift processing can skip
  a VRTC scan, leaving a short tap or following key with only one sample.
  Counting repeated makes as changes delayed releases. Checking only left
  Shift added unnecessary transitions for right Shift and could fill the FIFO.
  Roman-Kana processed host repeats before the US symbol check, queuing
  kana that continued to appear long after key release. Serializing every
  ordinary chord transition after a tap could exhaust the FIFO and flush
  unread characters. Even without synthetic input, the two-tick minimum
  could expire before a second scan.
- **Correction:** For ordinary short presses, defer release per key until two
  ticks and two distinct scanned frames, capped at ten ticks from make.
  Independent presses can pass a pending re-press; Shift and letters stay
  ordered. Synthetic changes and their tail retain the 15-frame timeout.
  Keep Shift stable through letter scans, share it across consecutive capitals
  and force only the oldest event on overflow.
  Protect following keys for 40 frames after a tap and finish outstanding waits. Paste
  waits its turn. Ignore redundant ordinary events against the projected
  matrix and use both guest Shift references, not just the host state.
  While busy, skip host repeats before US taps and before feeding or flushing
  Roman-Kana. The maintainer accepted the extra short-release wait and
  the remaining lag or loss on sustained symbol-heavy lines at 8+ chars/s.
  GUI-captured releases can leave Shift down; a lone Roman-Kana `n` may
  remain uncommitted.
- **Verification:** [Matrix and paste selftests](../../sdl2/selftest.c) cover
  scan counts, timeout, short releases, paste retry, a queued break followed
  by a new make, repeat drain (including a held Roman-Kana vowel) and both
  Shift keys alone and together. `test_matrix_typing` checks both release
  orders, independent row waits and overflow. `test_matrix_short_press`
  covers skipped scans, re-presses, independent makes and cancellation.
- **Milestone/task/commits:** [M209](../agents/tasks/M209_wait_tuning.md),
  [taps](https://github.com/nakatamaho/vaeg/commit/1ef578cdf08b1d86ee9f781eb16c79166865e424),
  [following keys](https://github.com/nakatamaho/vaeg/commit/9a274722e82d03301d657e95ace512821a2e4f5d),
  [scans](https://github.com/nakatamaho/vaeg/commit/7d0cc4d0b7d9455fa434f10ba661a14c639b0c56),
  [repeats and Shift](https://github.com/nakatamaho/vaeg/commit/c9af5cdf95ab79d8a1f31ae8dbe0f3886f751168),
  [Roman-Kana repeats](https://github.com/nakatamaho/vaeg/commit/a57dd82c5f24fc362fa818469bca5f08de25a06e),
  [ordinary chords](https://github.com/nakatamaho/vaeg/commit/025603b06f46389d1f2d30032a6933ee6a9e2a7e),
  [short releases](https://github.com/nakatamaho/vaeg/commit/c1e3fe6cf0a5f5444cc45b58d4273835dfc39ce8).

### M209 — Port sound lost pairs of edges at sound syncs

- **Symptom/scope:** intermittent clicks in the shared port 40h bit 7 path;
  one half-period could last three times as long as expected.
- **Cause:** the M181 filter discarded edges beyond the last whole sample.
  The sync updated `lastenable` but not the filter target, so the next
  transition back to that target produced no step either.
- **Correction:** schedule fractional steps before the queue reset without
  advancing the ring. Retain later events across recording chunks.
- **Verification:** the [synthetic sync test](../../sdl2/selftest.c) failed
  with `M209_PORTSOUND_SYNC_PCM` before the fix. Split and continuous PCM
  now match, with all crossings within 0.1 sample. Full selftest passed.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [85821948](https://github.com/nakatamaho/vaeg/commit/8582194849aa35e338bc49538c3c9cfb921c0f87).

### M209 — VA compatible timing retained data history across IRET

- **Symptom and scope:** in VA and VA2 V1/V2 mode a taken conditional
  jump after a native excursion could still depend on the preceding
  compatible RAM access. A fractional text wait could also carry over.
- **Cause:** CALLN and trapped I/O returned before normal transfer cleanup.
  Native interrupt entry only synchronized registers, and IRET resumed
  without the bus reset used on fresh compatible entry.
- **Correction:** clear the [VA region history and bus fraction](../agents/research/M209_r1_results.md#stage3a)
  on native exit from compatible execution and on IRET, without changing
  the separate M135 instruction fraction or the state format.
- **Verification:** [instruction tests](../../tests/upd9002/main_cpu_roles.c)
  compare a taken JP NZ after CALLN/IRET, IRQ/IRET and state load against
  cold and uninterrupted controls, including the next VA2 text read.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [3061e4ec](https://github.com/nakatamaho/vaeg/commit/3061e4ec9e0bba939b357b37a2bdfe09df257b54).

### M209 — VA and VA2 V1/V2 timing treated graphics reads like RAM

- **Symptom and scope:** high-speed compatible loops can read graphics
  memory too quickly. Standard-speed main RAM timing also fails to
  distinguish the VA from the VA2.
- **Cause:** the bridge used the same M135 instruction costs on both
  machines, scaled uniformly for H/S. Only fast text had a region
  increment; a selected graphics read cost the same as a RAM read.
- **Correction:** apply [provisional instruction and bus costs](../agents/research/M209_r1_results.md#stage3a)
  to V1/V2 only. Distinguish a mapped graphics read from a write or a
  plane selection alone. The prefetch overlap and mixed-instruction
  costs remain estimates, not a cycle-exact model.
- **Verification:** [adapter tests](../../tests/upd9002/main_cpu_roles.c)
  check RAM, mapped text, graphics and retrace costs, pending versus
  applied speed and exclusion of V3. Native instruction timing is unchanged.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [08de6e2e](https://github.com/nakatamaho/vaeg/commit/08de6e2ee84d9ac39b571aba76c448d884fabf9b).

### M209 — Incorrect 88-mode display contention and access costs

- **Symptom and scope:** PC-8801mkII and PC-8801MA loops lost time even
  during vertical retrace or with text DMA stopped. The switch deltas
  also depended on the wrong access types and address ranges.
- **Cause:** the old bus model charged a frame-wide share even with DMA
  off. IN 40h used the VA latch rather than the DMA clock. IN 31h and
  40h inherited a native bus charge; the provisional fractions did not
  represent the fixed fetch cost or distinguish lower and upper mkII RAM.
- **Correction:** use the [conditional access table and display share](../agents/research/M209_r2_results.md)
  only for the two reset-latched models. Preserve other profiles and the
  VA text carry. The mkII 8000h split remains a working hypothesis.
- **Verification:** [adapter tests](../../tests/upd9002/main_cpu_roles.c)
  check absolute instruction clocks, model exclusions, switch and mapping
  changes, retrace boundaries and stopped DMA.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [4a8d5ef3](https://github.com/nakatamaho/vaeg/commit/4a8d5ef38c937a5a89768e97338e14fc4808a73b).

### M209 — Missing memory wait differences in 88 compatibility mode

- **Symptom and cause:** changing the PC-8801MA setup memory wait did
  not affect execution time. The CPU bridge used the S display stall but
  never consulted the setup latch. The mkII SW1-7 bit was inactive, and
  VA/VA2 compatible accesses lacked a separate fast-text RAM cost.
- **Correction:** apply [provisional stage 1 deltas](../agents/research/M209_r1_results.md#stage1)
  to memory cycles independently of display contention. Restrict SW1-7
  to main RAM data reads and VA text waits to actual mapped bus cycles.
  The first implementation mistook the shared setup latch for an MA
  timing profile, slowing eight unmeasured models. Latch MA eligibility
  separately at reset. Clearing bus carry only at reset also let a prior
  fraction add a clock after re-entry, direct state load or a profile
  change. Clear it at each boundary independently of M135 costs.
  Absolute speeds and the physical fetch/read/write split remain open.
- **Verification:** [synthetic bridge tests](../../tests/upd9002/main_cpu_roles.c)
  compare cycle totals across clock, switch, address and mapping changes,
  check all eight exclusions and cross boundaries with nonzero carry;
  [CLI](../../tests/n88/memory_wait_cli.c) and [selftests](../../sdl2/selftest.c)
  cover independent selection, persistence and reset latching.
- **Milestone/task/commits:** [M209](../agents/tasks/M209_wait_tuning.md),
  [29db7468](https://github.com/nakatamaho/vaeg/commit/29db746887f2ed2871f70afaab5e0881cdd862e2),
  [0cefc4a3](https://github.com/nakatamaho/vaeg/commit/0cefc4a3a9102d36ce947c2caffef2e0d23f8db3),
  [d43e09d8](https://github.com/nakatamaho/vaeg/commit/d43e09d89a0991ba7688dd7e662d740391083884),
  [d4e8363a](https://github.com/nakatamaho/vaeg/commit/d4e8363af8e2df22e06c8ccc318d54e3c61ecbf6).

### M209 — WAITPRB R2 did not restart the text display

- **Symptom and scope:** the mkII could remain blank instead of showing
  DONE. The MA V1S/V1H probes share the same R2 display recovery path.
- **Cause and correction:** `CF8BD840` rearmed the 8257 but never issued
  Start Display to the CRTC. This cannot restart a stopped display. The
  precise hardware trigger, including a possible underrun, remains open.
  `B51EC800` samples port 51h, restores the channel, masks interrupts at
  the CRTC, enables DMA and starts display before leaving DI. See the
  [recovery contract](../agents/research/M209_r2_design.md#lsx-と画面の復帰条件).
- **Verification:** the [guest port trace](../../tests/z80_compat/z80diag_lsx_guest.cpp)
  checks every stop through Start Display before BDOS or HALT, including
  [timeout, verification and save failures](../../z80-measurement/tests/test_waitprb.py).
  Physical display recovery still needs confirmation.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [397b9852](https://github.com/nakatamaho/vaeg/commit/397b9852180419452c9c539ea559394140b8eabc).

### M209 — WAITPRB R2 could halt with text DMA stopped or lose interrupt enables

- **Symptom and cause:** in R2 `62638E6E`, either failed RAM restore
  comparison jumped to the fatal halt before restarting channel 2. INT2
  cleanup also wrote 02h even though AUTOEXEC preserves other WKE6 bits.
- **Correction:** defer both comparisons' fatal exits until after the DMA
  restart. Preserve IM2 and the LSX vector table, and restore I and both
  saved E4/E6 values. See the [R2 design](../agents/research/M209_r2_design.md).
- **Verification:** the [guest tests](../../z80-measurement/tests/test_waitprb.py)
  inject each lost write and a stalled retrace, check the restart sequence,
  and exercise both work pages with non-default masks, timeout and unexpected
  interrupt vectors.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [8a31a87d](https://github.com/nakatamaho/vaeg/commit/8a31a87dde3f809f67fb9d228e4f67432ecbfa55).

### M209 — WAITPRB R1 rejected reverse-order cells

- **Symptom and cause:** a complete set could fail `WPRB_CELL_ORDER` because
  the decoder imposed ascending cell IDs in addition to physical slot order.
- **Correction and verification:** accept either acquisition order while
  preserving label membership, uniqueness, slot and book checks. The
  [session test](../../z80-measurement/tests/test_waitprb.py) covers both
  orders and rejects duplicate and foreign cells.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [b1080274](https://github.com/nakatamaho/vaeg/commit/b10802740db366ff3bce8c9906deb844e1a4f589).

### M209 — WAITPRB R1 could replace DONE with SAVE_ERROR

- **Symptom and cause:** after a successful save, resuming after HALT
  branched to the failure panel unconditionally. The wake source is unknown.
- **Correction and verification:** loop back to DI on all R1 terminal paths.
  The [archive test](../../z80-measurement/tests/test_waitprb_disks.py)
  checks the relative target and reconstructs the prior COM digest by
  reversing only the displacement and build tags.
- **Milestone/task/commit:** [M209](../agents/tasks/M209_wait_tuning.md),
  [569e53d9](https://github.com/nakatamaho/vaeg/commit/569e53d926738d265bad56b399b6d19a6adbbdb0).

### M209 — WAITPRB TR/TW sampled the hidden page in LD88 modes

- **Symptom/scope:** R1 TR/TW addressed F3C8h but sampled main RAM on
  MA V1H/V2 and VA/VA2 instead of the displayed high-speed text RAM.
- **Demonstrated cause:** LD88 BDOS selects main RAM with port 32h bit 4;
  the probe set HL without changing the CPU window.
- **Correction:** select high-speed RAM under DI before sample setup, restore
  the byte and port before EI, and identify the backing in the group and
  decoder. Leave MA V1S on main RAM and mkII inapplicable.
- **Verification:** the [synthetic guest](../../tests/z80_compat/z80diag_lsx_guest.cpp)
  checks the mapping at text reads/writes and restoration on BDOS calls;
  [decoder tests](../../z80-measurement/tests/test_waitprb.py) reject
  inconsistent RAM and saved-port fields.
- **Milestone/task/commit:** [M209 task](../agents/tasks/M209_wait_tuning.md),
  [e0bac83f](https://github.com/nakatamaho/vaeg/commit/e0bac83f3f017d89d14830f7f63edd64cd29aa81).

### M209 — WAITPRB recovery could discard unrelated orphan logs

- **Symptom/scope:** an orphan at the start of an R1 return or after a
  completed cell could be silently excluded from validation.
- **Demonstrated cause:** a following book 1 was sufficient even without
  an incomplete prefix; the orphan summary was not checked.
- **Correction:** require a verified incomplete prefix, check the next LOG
  and require a same-cell restart. Distinguish the narrowly defined
  [torn-sector case](../agents/research/M209_waitprb_design.md#r1)
  with an explicit unverifiable-header warning. Never merge attempts.
- **Verification:** [synthetic retry tests](../../z80-measurement/tests/test_waitprb.py)
  cover every ordinary orphan position and reject invalid placement,
  length, identity, slot, rows, totals, footer, stale tail and restart.
- **Milestone/task/commit:** [M209 task](../agents/tasks/M209_wait_tuning.md),
  [24db73ae](https://github.com/nakatamaho/vaeg/commit/24db73ae12c6dbd3d92bd386f3555efd088ea901).

### M209 — A failed WAITPRB save hid later complete R1 sessions

- **Symptom/scope:** the host decoder rejected an entire R1 return when a
  LOG without a matching REC separated an incomplete attempt from a retry.
- **Demonstrated cause:** the parser required a clean D88 status before
  checking sector ownership, and the session splitter required a pair in
  every slot, even before a restart at book 1.
- **Correction:** warn about the orphan and any CRC status confined to its
  data sectors. Validate and exclude the incomplete prefix only on a retry
  of that cell. Keep allocation, committed pair and session checks strict.
- **Verification:** the [synthetic retry test](../../z80-measurement/tests/test_waitprb.py)
  checks recovery with and without a CRC flag and rejects the same flag on
  a committed log (`Z80DIAG_LSX_CRC`).
- **Milestone/task/commit:** [M209 task](../agents/tasks/M209_wait_tuning.md),
  [af62c76e](https://github.com/nakatamaho/vaeg/commit/af62c76e0a0d822a4544b297194a4baef2b148e8).

### M208 — PC-8801 colours wrong with the factory DIP switches (M207)

- **Symptom/scope:** on the PC-8801 (V1) ZENON and DOOR DOOR showed no red
  and dim, V2-like colours; BASIC colour bars too. The PC-8801mkII was
  right, and turned the same with its SW1-6 off. PC-8801 to mkIIMR.
- **Demonstrated cause:** M207 applied the DIP switches to every IN 30h/31h.
  The VA ROM beneath the PC-8801 code (native mode, F000:1DE3 and F000:1E1A,
  in 88 mode) also reads them, as the VA memory switches; the PC-8801's
  factory SW1-6 off (DEL code) set IN 30h bit 5 for it, and it then set up
  the wrong colours.
- **Correction:** the switches apply only to reads by the PC-8801 code (the
  uPD9002 in Z80 mode); the VA ROM keeps reading the memory switches.
- **Verification:** BASIC colour bars on the PC-8801 and on the mkII with
  SW1-6 off are the eight colours again; selftest `M208_DIP_VA_ROM`.
- **Milestone/task/commit:** [M208 task](../agents/tasks/M208_z80_scf_ccf.md),
  [d9c96b59](https://github.com/nakatamaho/vaeg/commit/d9c96b5952a4c5b86784bcc0ef041616a9de419c).

### M208 — SCF/CCF set F bits 5/3 from A on every PC-8801 main CPU

- **Symptom/scope:** ZEXALL `<daa,cpl,scf,ccf>` passed in vaeg on the
  PC-8801FH and later, but fails on a real PC-8801MA (CRC c4ab71f0); the
  SCFPRB probe showed F bits 5/3 after SCF/CCF differing from vaeg on the
  PC-8801MA and the PC-8801mkII whenever the previous instruction did not
  write the flags. All non-VA main CPUs; the FDC CPU and the VA are unchanged.
- **Demonstrated cause:** the core always took the bits from A. Measured:
  after an instruction that wrote the flags both CPUs take A; otherwise the
  mkII (uPD780C-1) takes bit 3 from A and bit 5 from A OR F, and the MA
  (uPD70008) keeps F in V1H and V2 at 4 MHz and takes A AND F in V1S and at
  8 MHz.
- **Correction:** the core records whether each instruction wrote the flags;
  new profiles kUpd780C (PC-8001 series, PC-8801 to MR) and kUpd70008 (FH
  and later; F kept in V1H/V2 at 4 MHz, by the clock and H/S latched at
  reset) apply the measured rules.
- **Verification:** `vaeg_z80_compat_flag_profile` checks the photographed
  tables; SCFPRB in vaeg matches the MA in V1H and V1S at 4 and 8 MHz and
  the mkII; ZEXALL with kUpd70008 gives c4ab71f0, with kUpd780C passes.
- **Open:** why only the MA's V1H/V2 at 4 MHz keep F (the other FH-and-later
  models unmeasured); the varying 4 MHz ZEXALL CRCs seen earlier on the
  MA; the mkII's unstable bit 5.
- **Milestone/task/commit:** [M208 task](../agents/tasks/M208_z80_scf_ccf.md),
  [e79a920a](https://github.com/nakatamaho/vaeg/commit/e79a920ab36289c2221863ba1b5536705469f703).

### M207 — PC-8801 DIP switch ports read the VA memory switches

- **Symptom/scope:** on the PC-8801 to mkIIMR, IN 30h and IN 31h returned
  the PC-88VA memory switches (30h DBh, 20 lines at boot) instead of the
  machine's DIP switches; the M203 hardware read 30h D3h and 31h F9h on the
  mkII. There was no way to set them.
- **Demonstrated cause:** vaeg had no DIP switches for the PC-8801 models;
  the ports fell back to the VA backup-memory bytes 1FC2h and 1FC6h.
- **Correction:** per-model DIP switches at the factory positions unless
  changed in 起動 → model → ディップスイッチ; on the PC-8801 to mkIIMR they
  set IN 30h bits 0-5 (SW1; bits 1-5 from the mkIISR on) and IN 31h bits
  0-5 (SW2), ON reading 0, latched at reset; the N entry overrides SW1-1 on
  the PC-8801 and mkII.
- **Verification:** selftest `test_88_dip_switches`; the Z80DIAG LSX carrier
  reads PC-8801 F3h/D9h, mkII D3h/F9h (as the hardware), mkIISR V2 D3h/79h,
  and a changed switch changes the port.
- **Open:** memory wait, CMD SING, internal FDD, expansion bus, speed and
  RS-232C switches are listed but not emulated.
- **Milestone/task/commit:** [M207 task](../agents/tasks/M207_pc_key_setup_survey.md).

### M213 — uPD3301 rows, text DMA block and stopped display

- **Symptom/scope:** PC-8801 models at 24 kHz showed only the upper part of a
  32- or 50-row screen, with each row twice as high; a text DMA block of two
  screens (the 27-colour alternation) showed the first one only; in V1H and V2
  text DMA from below F000h showed main RAM. On the VA and VA2 in V1/V2,
  monochrome graphics turned black when the CRTC or its DMA was stopped, and
  a text screen from F000h lacked its first row and that row's colours.
- **Demonstrated cause:** rows of fewer than 16 lines were always doubled;
  port 65h was ignored; the DMA source was chosen by address. The VA route
  cleared the cell colours with the text, reset them whenever the TSP
  emulation restarted, and checked the address range at the two hidden cells
  before the first shown one.
- **Correction:** only frames of up to 200 lines are doubled; the DMA block
  runs on across frames and wraps at its count (state section `N80DMA`,
  optional); the high-speed text RAM repeats over the DMA's addresses; the VA
  route keeps the last colour and checks the first shown cell.
- **Verification:** `vaeg_pc88_text_dma`, the port role test, selftests
  `M213_*`; vaeg's CRTCPRB screens compared with photographs of the
  PC-8801MA, PC-88VA and PC-88VA2.
- **Open:** a PC-8801MA fills 50 rows with one attribute pair with solid
  colours, and the VA and VA2 show fixed patterns for text at D000h; neither
  rule is known and vaeg does not reproduce them (see the task).
- **Milestone/task/commit:** [M213 task](../agents/tasks/M213_crtc_rows_dma_stop.md).

### M199 — uPD3301 text attributes did not follow the attribute mode

- **Symptom/scope:** in V1/V2 mode and on the PC-8801 models, the same
  attribute bytes gave the same coloured screen whether the CRTC was in the
  monochrome (13h) or the colour (53h) attribute mode; E8h in monochrome was
  plain white text (issue #95). Attribute columns out of order, repeated or
  not starting at 0 were placed wrongly, a colour did not continue into the
  next frame, all-00h attributes were white on a PC-8801, and on the VA and
  VA2 a CRTC mode without attributes (B3h) showed kanji garbage.
- **Demonstrated cause:** neither text route looked at the attribute mode
  with port 30h bit 1 clear, both used one X88000-derived column walk, and
  the carried state restarted every frame. The VA route read the ROM's
  80-byte rows as two-byte characters while the TSP emulation was stopped.
- **Correction:** separate rules for the PC-8801 and the VA routes, as
  measured with ATTRPRB2 on the PC-8801MA, PC-88VA and PC-88VA2; the tables
  are in the task. The PC-8801's monochrome mode with port 30h bit 1 clear
  colours each dot by its glyph row.
- **Verification:** `vaeg_pc88_text` (column orders, all 256 monochrome
  attributes), selftest `check_3301_attribute_modes`; vaeg's probe screens
  compared with the machines' photographs.
- **Open:** the VA's rule for lists of end columns is `[DERIVED]`: vaeg keeps
  the former reading for lists that end with bit 7 set, as N88-BASIC's do.
  The PC-8801MA's nontransparent modes (93h, B3h) follow no rule that could
  be read from the screens and stay undrawn.
- **Milestone/task/commit:** [M199 task](../agents/tasks/M199_3301_attribute_mode.md).

### M203 — PC-8801 monochrome text was drawn in colour

- **Symptom/scope:** on the PC-8801mkII and on the PC-8801MA in V1S, the
  LSX-Dodgers 1.64 boot loader reads its FAT to F800h and code to FD00h,
  which lie in N88-BASIC's text screen (main RAM there). The machines show
  that memory for a few seconds as white garbled text, semigraphics and
  bars, with the function-key row kept (issue #97). vaeg showed most of it
  black or in colours, and not at all with 20 rows.
- **Demonstrated cause:** N88-BASIC leaves port 30h bit 1 set (monochrome)
  and the CRTC in the transparent monochrome attribute mode (13h). The
  8801 text route read every attribute with the colour rule (bit 3 a
  colour), so bytes with bit 3 set became coloured or black text.
- **Correction:** with port 30h bit 1 set, in either attribute mode
  (ATTRPRB on the PC-8801MA in V1H), the 8801 route ignores an attribute
  with bit 3 set, so the previous state continues, and reads one with
  bit 3 clear as a decoration: bit 7 semigraphics, bits 0–2 secret, blink
  and reverse, bits 4–5 upper and under line. Every cell is white, and the
  attribute state continues from the end of the previous frame. Stock
  LSX-Dodgers' `E8h` is therefore ignored and its text stays plain in V1H
  and V2.
- **Verification:** with the memory switch at D3h (25 rows, as on the
  maintainer's mkII) the mkII model's boot shows the bars and the code
  text of the photograph, the function keys kept; vaeg's ATTRPRB screen on
  the MA model in V1H matches the machine's video row for row; a unit test
  (`vaeg_pc88_text`) fails without the change.
- **Open:** vaeg's default memory switch (DBh) gives 20 rows, where the
  loaded code overwrites the function-key row. The other two items left
  here, and the rule for the monochrome attribute mode (bit 3 is not ignored
  there, contrary to "either attribute mode" above), are settled by M199.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — The mkIISR to MR had no V1H and ran V2 at S

- **Symptom/scope:** vaeg refused `--n88-mode v1h` on the PC-8801mkIISR,
  TR, FR and MR, and the 起動 menu showed V1H disabled; their V2 ran at S,
  without high-speed text RAM (Z80DIAG LSX: `HS RAM 00` in V2). These
  machines have V1S, V1H (V1 with the SR hardware at high speed) and V2.
- **Demonstrated cause:** one profile flag stood for both the 8 MHz clock
  (FH and later) and the H mode, so models without 8 MHz always ran at S.
- **Correction:** the mkIISR to MR now run at 4 MHz in every mode, with
  the SPEED switch (H/S) selecting only the text DMA wait and high-speed
  RAM; V2 runs as H. `--n88-mode v1h` and the menu's V1H entry are
  accepted on them.
- **Verification:** a selftest covers S/H, high-speed RAM, the 4 MHz clock,
  IN 6Eh and IN 31h bit 6 for V1S, V1H and V2. In vaeg the Z80DIAG LSX
  carrier shows `MODE V1H 4MHz` / `MODE V2 4MHz` with `HS RAM 01` and
  `MODE V1S 4MHz` with `HS RAM 00` on the mkIISR, FR and MR, and LSX-Dodgers
  `DIR` works in all three modes.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — PC-8801 port reads differed from the machines

- **Symptom/scope:** the Z80DIAG identification on the PC-8801MA, PC-8801mkII,
  PC-88VA and PC-88VA2 read ports that vaeg answered differently:
  - IN 6Eh on the PC-8801MA: 90h at 4 MHz and 10h at 8 MHz; vaeg gave the
    VA's FFh and 7Fh on the FH and later models;
  - IN 31h on the PC-8801mkII: F9h; vaeg cleared bit 6 (S). IN 32h: D3h,
    the value of IN 30h; vaeg gave its port 32h latch;
  - IN 40h bit 0 (printer BUSY) with no printer: 1 on all four machines;
    vaeg gave 0.
- **Demonstrated cause:** on the VA the VA ROM traps 6Eh (V1/V2 trap
  ranges 50h–5Bh and 60h–6Fh) and answers from the backup memory; the
  PC-8801 and mkII have neither H/S nor port 32h; vaeg reported the
  printer ready when none was attached.
- **Correction:** the FH and later models (with the clock switch) answer
  IN 6Eh directly: bit 7 the clock, bit 4 set. On the PC-8801 and mkII
  IN 31h keeps bit 6 and IN 32h reads as IN 30h. With neither a printer
  file nor a PDF job, IN 40h bit 0 reads 1.
- **Verification:** the carrier's identification line in vaeg now matches
  the machines for these ports (MA 6Eh 90h/10h, mkII 31h F9h and 32h equal
  to 30h, 40h bit 0 set on the MA, mkII and VA2); selftests cover each.
- **Open:** IN 30h reads the stored memory switch (DBh by default, D3h on
  the maintainer's machines); IN 40h bit 2 reads 1 on the MA only; the
  ZEX loop counts differ from the machines by up to a tenth (waits).
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — VA and VA2 V1/V2 text ignored the port 30h monochrome bit

- **Symptom/scope:** on the PC-88VA and PC-88VA2 models in V1/V2 mode,
  LSX-Dodgers 1.64 showed plain white text in vaeg; the machines show every
  cell as a semigraphic pattern (issue #95). The PC-8801 models are not
  affected.
- **Demonstrated cause:** the maintainer found that on the VA and VA2 the
  text attributes follow port 30h bit 1, not the CRTC's attribute mode:
  LSX-Dodgers writes `OUT 30h,03h` with colour CRTC attributes `E8h`, and
  `OUT 30h,01h` from its prompt restores normal text. vaeg's uPD3301
  emulation always read the attributes as colour. The VA ROM does not trap
  port 30h (its V1/V2 trap ranges are 50h–5Bh and 60h–6Fh), so the write
  reaches the text hardware directly.
- **Correction:** with port 30h bit 1 set (measured with ATTRPRB, 22
  attributes, on the VA and VA2 alike), bit 7 is semigraphics in every
  attribute; an attribute with bit 3 set is a colour, red from bit 5 and
  blue from bit 4, no green (E8h red, F8h and B8h magenta, 98h blue, 88h,
  48h and C8h black); one with bit 3 clear sets the decorations (bits 0–2
  secret, blink and reverse, bits 4–5 upper and under line) and keeps the
  colour.
- **Verification:** vaeg's ATTRPRB screen on the VA and VA2 models matches
  the machines' videos row for row; LSX-Dodgers shows red semigraphics in
  every cell; the Z80DIAG carrier stays readable; selftest cases for the
  semigraphics and the colours fail without the change.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — A PC-8801 model started the VA setup with the PC key held

- **Symptom/scope:** an `--extra-machine` PC-8801 model (seen with the
  PC-8801MA2 and MH) started with the PC key held showed the PC-88VA2
  setup screen (初期設定) and ran in V3 instead of the PC-8801.
- **Demonstrated cause:** the VA ROM, which still starts those models,
  reads the PC key once at power-on (VA2 F000:13EA, port 0Dh bit 2) and
  with it held enters the VA's own setup.
- **Correction:** with a PC-8801 model the PC key reads released until
  the first compatible-mode entry; afterwards, and on the VA itself, it
  reads as it is.
- **Verification:** with `@start 0` and `@hold pc 900` the PC-8801MA2
  boots N-88 BASIC and the PC-88VA2 still shows its setup; a selftest
  checks the port reads on both and after the entry.
- **Open:** the MA2 N-88 BASIC ROM read only rows 00h–0Bh while it
  booted, and no setup screen was found in its ROMs; what a real MA2 or
  MH shows with the PC key held is still to be confirmed.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — A multi-sector read missed a TC given right after a sector

- **Symptom/scope:** LSX-Dodgers 1.64 on a PC-8801MA, mostly at an
  effective 4 MHz (V1S by default, V1H with `--cpumult 1`): DIR answered
  `Error!` or the prompt stopped, and AUTOEXEC did not run; small timing
  changes decided it. Any read whose terminal count comes by programmed
  I/O just after the last data byte, before a next sector that is missing
  or does not match.
- **Demonstrated cause:** the FDC moved to the next sector one byte time
  after the last data byte, before the sector's two CRC bytes. LSX's
  sub-system routine reads C0H0 R1 (256 bytes) up to EOT and issues TC
  after it; when the sub-CPU's TC came later than that byte time, the FDC
  was already looking for 512-byte R2, ignored TC there and ended with No
  Data (ST0 40h, ST1 04h) instead of a normal end.
- **Correction:** the sector ends after its two data CRC bytes; TC until
  then ends the command normally, and only then does the FDC look for the
  next sector.
- **Verification:** selftest `fdd-media` (TC one byte after the last data
  byte ends normally; without TC, the missing next sector gives No Data;
  fails without the correction); the Z80DIAG LSX carrier reaches ZEXALL on
  the MA in V1S and V1H at `--cpumult` 1 to 4 and on the VA/VA2.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — A PC-8801 in V1S had high-speed text RAM

- **Symptom/scope:** LSX-Dodgers 1.64 stops in V1S on a real PC-8801MA
  (G192), but booted in vaeg. Every PC-8801 model in S mode (V1S, and the
  N/N88 S modes of the older models); the VA keeps its high-speed RAM in
  every mode (M131).
- **Demonstrated cause:** vaeg mapped the high-speed text RAM at
  F000h-FFFFh with TMODE (port 32h bit 4) clear and fed the text DMA from it
  whatever the H/S mode. The LSX release keeps its console code and screen
  there over system code in main RAM at the same addresses; with one RAM
  the two overwrite each other.
- **Correction:** `memoryva_n88_fast_text()` is false for a PC-8801 at S;
  the CPU window and `n80_crtc_text_peek` then use main RAM.
- **Verification:** selftest `88-v1s-text-ram` (S, H and the VA; fails when
  the window stays); stock LSX stops on the MA in V1S and boots in V1H and
  V2. Hardware: on the PC-8801MA in V1S a write through either TMODE view
  reaches the other, and in V1H they are separate RAMs (2026-12-15).
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — IN 31h reported H on a PC-8801 in S

- **Symptom/scope:** on the PC-8801 models in S mode, IN 31h bit 6 read 1
  (H), so N88-BASIC set port 32h to 88h instead of 98h. The VA is not
  affected (M131: F9h in V1 and 79h in V2 for both H and S).
- **Demonstrated cause:** port 31h returned the VA memory switch B1FC6h on
  every model. A real PC-8801MA reads F9h in V1H and B9h in V1S.
- **Correction:** `memctrlva_i031` clears bit 6 on the PC-8801 family at S;
  the stored switch is unchanged.
- **Verification:** the backup-memory selftest covers the PC-8801 and the VA
  at H and S; vaeg TVPROBE on the MA in V1S reads `98 B9` like the
  machine.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — 8801 text in main RAM disappeared after a blank frame

- **Symptom/scope:** on a PC-8801 model, a screen whose text is in main RAM
  below F000h stayed black after a frame with no visible text.
- **Demonstrated cause:** `maketextva_begin` stops redrawing after an
  all-blank frame until the VA text memory is written (`SLEEP_HACK`). The
  independent uPD3301 route reads 8801 main RAM, whose writes do not mark
  the text dirty.
- **Correction:** the sleep shortcut does not apply while the independent
  route is active.
- **Verification:** selftest `N88 main-RAM text after a blank frame` (fails
  without the correction); the M203 patched LSX in V1S (screen at C158h)
  shows its banner and prompt, black before.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M203 — The command line could not boot V1

- **Symptom/scope:** an `--extra-machine` model whose profile selects V1
  booted in the V1/V2 mode saved in the backup memory.
- **Demonstrated cause:** `bkupmemva_load()` ran after the V1/V2 switch had
  been written to the backup memory and replaced it with the saved setting.
- **Correction:** write the switch after loading the backup memory, and put
  the saved switch back before the backup memory is written, at exit or
  when the menu switches the model; at exit the H/S bit that the reset
  wrote follows the restored setting.
- **Verification:** the Z80DIAG identification reads port 31h as F9h (V1)
  with `--n88-mode v1s` or `v1h` and 79h with `v2`; the backup file keeps
  its V1/V2 and H/S bits after such a session.
- **Milestone/task/commit:** [M203 task](../agents/tasks/M203_lsx_v1.md).

### M206 — Colour graphics appeared twice vertically in the VA's V1/V2 mode

- **Symptom and scope:** On the PC-88VA and PC-88VA2 in V1/V2 mode, a
  program writing port 31h with HCOLOR set and 200LINE clear (`1Ch` or
  `1Ah`, for example) saw two copies of the same 200-line colour picture
  stacked vertically, as PC-8801 profiles did before M204.
- **Root cause:** M204 made HCOLOR select 200 lines in `memctrlva_o031()`
  only when `memoryva_pc8801` was true, so the VA/VA2 V1/V2 mode still
  drew colour graphics as 400 lines.
- **Correction:** By maintainer decision, colour graphics are always 200
  lines in the VA's V1/V2 mode as on the PC-8801; only monochrome has 400
  lines. The guard was removed; the stored port byte, `grres` and the
  monochrome 200/400-line selection are unchanged.
- **Verification:** The synthetic `test_v1v2_graphics()` cases pass for VA
  and VA2 colour (`1Ch`, `1Ah`), VA and VA2 monochrome (`08h`) and the
  return to 400-line monochrome after `1Ch`; the test fails without the
  correction. G206 human gate passed on 2026-12-16 (build 66eeb449).
- **Milestone/commit:** [M206](../agents/tasks/M206_va_color_200line.md),
  [69393451](https://github.com/nakatamaho/vaeg/commit/6939345169e38304329e4940a4730a037bbb46e6).

### M205 — A multi-sector read missed a TC given right after a sector

- **Symptom/scope:** a READ DATA up to EOT whose terminal count is given
  by programmed I/O just after the last data byte, followed by a next
  sector that is missing or does not match (for example 256-byte C0H0 R1
  read ahead of a 512-byte R2), ended with No Data (ST0 40h, ST1 04h)
  instead of a normal end, depending on timing. "Bad allocation table" on
  `FILES` in N88-BASIC (VA) was this defect (issue #94).
- **Root cause:** the FDC moved to the next sector one byte time after
  the last data byte, before the sector's two CRC bytes, so a TC arriving
  after that was ignored.
- **Correction:** the sector ends after its two data CRC bytes; a TC
  until then ends the command normally.
- **Verification:** selftest `selftest_fdc_read_tc_after_sector` (TC one
  byte after the last data byte ends normally; without TC the missing
  next sector gives No Data); fails without the correction. G205 human
  gate passed on 2026-12-15 (build a8a72f29).
- **Milestone/commit:** [M205 task](../agents/tasks/M205_fdc_tc_after_sector.md),
  [e37546de](https://github.com/nakatamaho/vaeg/commit/e37546de62b274622fddf0aa5de656c26ebb2c7e).

### M204 — PC-8801 colour graphics appeared twice vertically

- **Symptom and scope:** On PC-8801 profiles, a program writing port 31h
  with HCOLOR set and 200LINE clear (`1Ch` or `1Ah`, for example) saw two
  copies of the same 200-line colour picture stacked vertically.
- **Root cause:** `memctrlva_o031()` derived `grmode` bit 1 solely from
  port 31h bit 0, allowing 400-line colour even though only monochrome
  supports 400 lines on the PC-8801.
- **Correction:** In 88 mode, HCOLOR also selects 200 lines on PC-8801
  profiles only. The stored port byte and VA/VA2 V1/V2 behaviour are unchanged.
- **Verification:** The synthetic `test_v1v2_graphics()` cases passed for
  the stored byte, `grmode`, `grres` and `scrn200`, including the return to
  400-line monochrome on `1Ch` followed by `08h` and both VA controls.
  G204 human gate passed on 2026-12-15 (build 7f790b9f).
- **Milestone/commit:** [M204](../agents/tasks/M204_8801_color_200line.md),
  [44654840](https://github.com/nakatamaho/vaeg/commit/446548406a8a6cee61b5ef3aad9bdfe213776a7f).

### M202a — Cassette reception could hang after a machine reset

- **Symptom/scope:** An 88-mode cassette loader that writes `0Eh 40h 4Eh 14h`
  to port 21h immediately after reset never receives its first byte.
- **Demonstrated cause:** `rs232c_reset()` discarded the first control write
  instead of awaiting a mode instruction. After M202 began honoring the
  cassette command's internal reset bit, `4Eh` triggered an internal reset
  and `14h` was interpreted as a mode rather than enabling reception.
- **Correction:** Start in the mode-awaiting state. Leave the existing
  `00h 00h 00h 40h` preamble handling unchanged.
- **Verification:** The [synthetic cassette self-test](../../sdl2/selftest.c)
  checks RXRDY and the first byte after reset, then RXRDY and the second byte
  after the same initialization from command state, and reception after a
  bare `4Eh 14h` right after reset. Starting in the reset-byte (`pos = 0`)
  or command (`pos = 2`) state fails with `M202A_CMT_8251_RESET_MODE`. A
  state saved before the first control write by an earlier build restores
  the old state and keeps the old behavior until the next reset.
- **Milestone/commit:** [M202a](../agents/tasks/M202a_8251_reset.md),
  [mode-awaiting reset state](https://github.com/nakatamaho/vaeg/commit/8356e505fefc85bc32141a6d6c1c7fff275a17e4).

### M202 — Cassette reads could resume on a duplicate end record

- **Symptom/scope:** An 88-mode cassette loader that stopped reading after
  the first of two end records could see the duplicate instead of the next
  block on resuming.
- **Demonstrated cause:** Port 40h bit 2 falsely signaled carrier during data,
  so a loader waiting for a mark could read the previous block's trailing
  data. Transport also depended on the guest reading the receive latch before
  the next byte was scheduled.
- **Correction:** Advance from guest-clock deadlines independently of reads,
  replacing unread bytes. Motor-off stops immediately and preserves position
  and remaining time. Assert carrier only during the 2400 Hz mark. Raw and
  T88 images without a recorded mark supply a synthetic leader at every
  motor start without advancing the underlying tape. Use the playback baud
  to count untimed data toward the next absolute T88 timestamp.
- **Verification:** The [synthetic cassette self-test](../../sdl2/selftest.c)
  checks continuous reception, an immediate restart at the first end record,
  and reception of the next block's first byte even with a 240-tick mark and
  39-tick space, at normal and fast load settings. It also checks the frozen
  byte deadline, the fallback leader and next byte on restart, and mixed
  untimed/absolute tag timing. Restoring carrier during data alone delivers
  a duplicate byte and fails with `M202_CMT_CARRIER_DATA`. G202 end-to-end
  checks remain pending.
- **Milestone/commit:** [M202](../agents/tasks/M202_tape_read.md),
  [guest-clock transport](https://github.com/nakatamaho/vaeg/commit/082c6461f8ca5abe3235931521a6616098eb0960),
  [mark-only carrier](https://github.com/nakatamaho/vaeg/commit/52af9f2d1bce90da03fc568dc279667c4ba89f45),
  [immediate stops and leader fallback](https://github.com/nakatamaho/vaeg/commit/d1ba68bd8020bfd938d72334bf80a9adbd03425b).

### M193 — HOSTDRV diagnostics could overwrite an unrelated sidecar file

- **Symptom/scope:** Recording a refusal could replace an existing regular
  `hostdrv.log` next to the settings, even if the file was not vaeg's log.
- **Demonstrated cause:** The writer verified file type and links but did not
  distinguish a newly created sidecar from an unrelated existing file.
- **Correction:** Create the log exclusively, or verify the versioned diagnostic
  header on the opened file before writing. Keep stderr when the file is unrecognized.
- **Verification:** The [diagnostic fixture](../../tests/pc88va/hostdrv_linux_write.cpp)
  checks that an intact log can be updated, then mutates its header and verifies
  that the bytes stay unchanged and stderr still receives the refusal.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [sidecar ownership check](https://github.com/nakatamaho/vaeg/commit/83114692854daee2e4f9fda18195c86b63d1f399).

### M193 — A release build profile enabled scripted HOSTDRV grants

- **Symptom/scope:** The Linux release build could accept scripted HOSTDRV
  connections without the interactive write confirmation.
- **Demonstrated cause:** The release uses a test-enabled preset, and general
  test enablement also compiled the local QA grant command.
- **Correction:** Require local Linux QA opt-in and reject it in public builds
  and presets. Audit the executable before staging the Linux release package.
- **Verification:** The [build and artifact checks](../../tests/pc88va/test_hostdrv_release.py)
  exercise selective opt-in, public configuration refusals, and hook presence
  in QA but not in a public test-enabled executable.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [script-grant boundary](https://github.com/nakatamaho/vaeg/commit/ffe8d6f3778d6a0ec2479509b5e4754a92216066).

### M193 — HOSTDRV reported usage when no DOS drive letter was free

- **Symptom/scope:** A valid `HOSTDRV /VAEG` command could display a usage
  error when all DOS drive letters through `LASTDRIVE` were already in use.
- **Demonstrated cause:** The automatic drive picker correctly rejected every
  occupied or reserved DOS slot, but its failure used the argument-error message.
- **Correction:** Report drive-letter exhaustion with the `CONFIG.SYS` hint;
  give explicit letters and install/uninstall preflight failures their own
  messages. Leave DOS safety checks and host authorization unchanged.
- **Verification:** The [DOS fixture](../../tests/pc88va/run_hdteardown.py)
  checks exact stdout for exhaustion, out-of-range and occupied letters,
  presence/absence of the resident driver, syntax errors and unsupported DOS.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [preflight notices](https://github.com/nakatamaho/vaeg/commit/81453bdf3b52f4e3ea6ecfb1c94160c6bd755323).

### M193 — A pre-install HOSTDRV GUI connection was lost during boot

- **Symptom/scope:** Resetting the machine after an explicit GUI connection
  but before DOS installs HOSTDRV left nothing for the installer to attach.
- **Demonstrated cause:** The HOSTDRV lifecycle callback applied the same
  revocation to a GUI offer without a resident redirector as to an
  installed session.
- **Correction:** Preserve only the explicitly offered root and access mode
  while no resident guard exists, and advance the generation on reset.
  A resident session still loses all host authority on reset; only a full
  machine reset or confirmed uninstall clears its guard. State loading
  still revokes even an uninstalled offer.
- **Verification:** The [session tests](../../tests/pc88va/hostdrv_linux_write.cpp)
  cover an uninstalled offer across both reset paths, stale generations,
  revocation with a resident guard, explicit reconnection, and state load.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [lifecycle correction](../../sdl2/hostdrv_service.cpp) in this entry's commit.

### M193 — Settings could reset the guest during a HOSTFAT rebuild

- **Symptom/scope:** Confirming a reset-requiring settings dialog while a
  HOSTFAT rebuild was running could reset the guest once at confirmation
  and again when the new snapshot mounted.
- **Demonstrated cause:** Moving the settings to separate panels kept the
  rebuild guard only in the HOSTFAT panel, rather than at every OK action.
- **Correction:** Disable OK in the 8087, N mode, SGP, pacing and HOSTFAT
  dialogs during a rebuild and check the manager state again before
  applying their edits. The machine-menu BMS and EMS actions retain their
  independent reset behavior. HOSTDRV has no OK action and does not reset
  the guest when connecting or detaching.
- **Verification:** The [GUI selftest](../../sdl2/gui/gui.cpp) starts a
  synthetic asynchronous build, checks the five blocked OK actions and
  the independent BMS and EMS changes, then verifies the SGP change and
  its reset request after the snapshot mounts.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [af015aac](https://github.com/nakatamaho/vaeg/commit/af015aacc3ed49eda283b49eddd05693d8b007a9).

### M193 — HOSTDRV installation could omit the drive-letter notice

- **Symptom/scope:** HOSTDRV could install a working drive without printing
  its assigned letter and access mode.
- **Demonstrated cause:** The success path sent its notice through `INT 29h`,
  unlike the DOS stdout service used by the other HOSTDRV messages.
- **Correction:** Use DOS `INT 21h/AH=09h` after QUERY but before ATTACH.
  A DOS output abort therefore leaves neither a host attachment nor a CDS
  or vector pointing into a freed process. Refresh the DOS profile and
  recheck the slot and hook before ATTACH; publish without further DOS
  calls once ATTACH is confirmed.
- **Verification:** The [synthetic DOS fixture](../../tests/pc88va/run_hdteardown.py)
  checks both complete stdout lines, requires QUERY only through the return
  from the notice, and rejects occupied or relocated slots on recheck.
- **Milestone/commits:** [M193](../agents/tasks/M193_release_20261206.md);
  notice introduced in [d1bb3698](https://github.com/nakatamaho/vaeg/commit/d1bb369853e2c3e192f28c7d31bf1f2731e55645),
  switched to DOS output in [ff79d5d6](https://github.com/nakatamaho/vaeg/commit/ff79d5d6a3c4d3b6f1cac678a6ab3c7546b3120f),
  with the final [installation ordering](../../tools/pc88va/hostdrv/hostdrv.asm)
  in the commit updating this entry.

### M193 — HOSTDRV paths could appear in scheduled screenshots

- **Symptom/scope:** `--screenshot` could capture the HOSTDRV folder shown
  in the settings dialog, picker or write confirmation on Linux and Windows.
- **Demonstrated cause:** CLI screenshots read back the already composed
  client, but the private-UI predicate covered only continuous capture.
- **Correction:** Arm the same path-hiding predicate before any client
  rendering in a CLI screenshot invocation.
- **Verification:** The [GUI selftest](../../sdl2/gui/gui.cpp) checks that a
  synthetic path is drawn normally but not in settings or the confirmation
  when the CLI capture flag is armed.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [96d70e8d](https://github.com/nakatamaho/vaeg/commit/96d70e8d80d043f9d844f04650a7187acc263a7f).

### M193 — Open Configure dialog could move outside a resized client

- **Symptom/scope:** After shrinking the client with Configure still open,
  the dialog and its controls could be partly outside the client.
- **Demonstrated cause:** Dialog sizing updated every frame, but centring
  was applied only on appearance.
- **Correction:** Update both size and centre on each frame of this dialog.
- **Verification:** The [layout selftest](../../sdl2/gui/gui.cpp) shrinks an
  open 1440×900 client to 320×240, checks the bounds and scrolls the body.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [c34cba48](https://github.com/nakatamaho/vaeg/commit/c34cba4895664a21d9e80278e13f28f5dc618986).

### M193 — HOSTDRV picker could show or save a different path

- **Symptom/scope:** A trailing space in a Linux directory name could lead
  the picker to a different folder; the local INI did not round-trip all
  names, and its quoted-string writer could read past the input terminator.
- **Demonstrated cause:** The picker shared HOSTFAT's input normalizer and
  the INI quoted-string loop used only the destination size as a bound.
  The legacy reader trims spaces even inside quotes and does not unescape
  doubled quotes.
- **Correction:** Browse HOSTDRV paths verbatim; refuse spellings the local
  INI cannot represent exactly, and stop the quoted writer at the input NUL.
- **Verification:** The [picker selftest](../../sdl2/gui/gui.cpp) distinguishes
  a directory with a trailing space from its unspaced decoy and checks the
  rejected spellings. The [INI selftest](../../sdl2/selftest.c) checks exact
  bytes on reload of an accepted spelling.
- **Milestone/commit:** [M193](../agents/tasks/M193_release_20261206.md),
  [6025c3a4](https://github.com/nakatamaho/vaeg/commit/6025c3a45860ef58b2d059793f0ac9c991c92502).

### M192 — Standalone Z80DIAG text-display setup

- **Symptom/scope:** The standalone monitor can fail to display its menu;
  its initial text attributes also request effects instead of plain text.
  The DOS carrier does not program these controllers or attributes.
- **Established specification differences:** In transparent monochrome
  (`13h`), `E8h` requests semigraphics and underline, not plain text.
  Repeating column zero also violates the attribute column ordering rule.
  Separately, the former setup omitted documented uPD3301/8257 restart
  steps: CRT sync gating, vertical-retrace synchronization, interrupt
  masking for autoload, and the `A0h` / `E4h` DMA mode sequence. Which, if
  any, of these differences causes a blank screen on hardware has not
  been established.
- **Correction:** Follow the documented restart order with bounded polls
  and channel 2 programming only. Initialize every row's 20 attribute
  pairs to `80h,00h`; text writes preserve them and scrolling copies them.
- **Verification:** [`vaeg_z80diag_guest`](../../z80-measurement/tests/test_guest.py)
  checks the IPL settings, restart writes and sampled retrace edges with a
  synthetic 15/24 kHz signal, menu entry on stuck-high/low timeouts, and text
  memory at START DISPLAY and afterwards. Single-byte mutations of the
  restart sequence, wait, IPL settings and shim display write fail with
  `Z80DIAG_DISPLAY_RESTART`; an invalid attribute byte fails with
  `Z80DIAG_TEXT_ATTRIBUTES`. Physical restart is `[TO VERIFY]`.
- **Milestone/task:** [M192 S5/S6](../agents/tasks/M192_z80diag.md#record);
  fixing commit [`bfb5034b`](https://github.com/nakatamaho/vaeg/commit/bfb5034b012c78705fd4d4e9778e0568f393ebce).


### M185 — BEEP dropped and out of pitch after loading a state

- **Symptom/scope:** After loading a state (reported at the 24 kHz PC-8801
  monitor, not tried at 15 kHz), BEEP notes were dropped and out of pitch
  for the rest of the session; the same software was normal without a load.
- **Demonstrated cause:** The state load resets the sound timeline
  (`soundcfg.lastclock`) before the CPU section is read, and the CPU
  section then restores the saving session's absolute `CPU_CLOCK`, a
  free-running 32-bit counter that is large in any long session. The first
  `sound_sync()` then computes a length of billions of clocks and its
  32-bit arithmetic overflows; every later sync stays wrong. The BEEP
  section also carries the saving session's event clock (`beep.clock`),
  its queued events and a pitch derived at save time. Reproduced by the
  selftest with a synthetic state whose CPU clock is 3170328785.
- **Correction:** After all sections are restored the queued BEEP events
  are dropped, the sound timeline base restarts from the restored clock
  (`sound_rebase_timeline()`), and the BEEP pitch is derived again from
  the restored timer. A first attempt used `sound_reset()` after
  `fmboard_bind()`; its `streamreset()` clears the registered sound
  generators, which silenced every sound after a load (commit 20f8ce6e).
- **Verification:** selftest `beep state rebase` (a state with a large
  absolute CPU clock, a foreign BEEP event clock, queued events and a stale
  pitch; negatives `M185_BEEP_CLOCK_NOT_REBASED`,
  `M185_BEEP_PITCH_NOT_REDERIVED`, `M185_SOUND_TIMELINE_NOT_REBASED` and
  `M185_SOUND_GENERATORS_NOT_REGISTERED`; the last two each fail without
  their correction). Guest-audible confirmation on Windows is pending the
  maintainer.
- **Milestone/commits:** M185,
  [2a69b3a0](https://github.com/nakatamaho/vaeg/commit/2a69b3a01e62d2dcf0421a92f84d2c462891ead8),
  [20f8ce6e](https://github.com/nakatamaho/vaeg/commit/20f8ce6e317f8458730e75d835672fa9f6b1bf6d) and
  the sound-generator registration correction that follows them.

### M185 — State saves failed at the 24 kHz PC-8801 monitor

- **Symptom/scope:** PC-8801 family models (not the VA) with the 24 kHz
  monitor: saving a state failed with `M144A_N80_DISP_STATE`, reported by
  the maintainer. 15 kHz and the PC-8001 family were not affected.
- **Demonstrated cause:** The independent CRTC state bound the frame
  profile to `hires = 0` (`n80_crtc_state_encode`), but M180 runs the CRTC
  at `hires = 1` at 24 kHz (`n80_crtc_sync_monitor`), so
  `pc88_display_state_encode` returned `PC88_STATE_BINDING`. Reproduced:
  encode returns 0 at 15 kHz and 10 at 24 kHz.
- **Correction:** Saving binds the current `hires`, loading the `hires` flag
  of the state; only the crystal frequency stays fixed. The monitor in use
  re-asserts its profile at the next slice.
- **Verification:** selftest `88-disp-state-hires` at both profiles
  (save, validate, load into a device at the other profile, single-bit
  crystal mutation refused; negatives `M185_DISP_STATE_24K_SAVE`,
  `M185_DISP_STATE_24K_LOAD`, `M185_DISP_STATE_HIRES_LOST`,
  `M185_DISP_STATE_CLOCK_ACCEPTED`); it fails with
  `M185_DISP_STATE_24K_SAVE` before the correction; full selftest passes.
- **Milestone/task/commit:** [M185 task](../agents/tasks/M185_n80_disp_state_hires.md),
  [a3c629d4](https://github.com/nakatamaho/vaeg/commit/a3c629d4340f524ec1e11ef7882ba48d489e85bb).

### M183 — Disk reads took a small fraction of their time on the machine

- **Symptom/scope:** All machines with floppy drives: seeks ended at
  once, a sector was read as soon as it was asked for and a missing one
  failed at once. On the PC-88VA2/VA3, sprites of the bundled VA demo
  were sometimes garbled after a scene change, in scenes that varied from
  run to run (Issue #93).
- **Demonstrated cause:** The FDC (`io/fdc.c`) modelled no stepping, head
  load or rotation. The demo switches between its display and a disk
  loader on a timer interrupt without saving port 153h; the BIOS entry
  that the loader runs through restores the 153h value read at its entry.
  When the loader left the BIOS while the display copied a scene into
  TVRAM with 153h = 51h, 153h returned to 54h and the rest of the copy
  went to GVRAM. With reads that short, the loader's reads ended inside
  the copies: 3 of 10 copies were cut in a reproducible run.
- **Correction:** Seek and Recalibrate end after SRT per step with the
  drive's busy bit set (`NEVENT_FDCSEEK`); reads and writes load the
  head (HLT, held for HUT) and wait until the sector's data field reaches
  the head of a 360-rpm disk, placed by the recorded layout
  (`fdd_tracklayout`); Read ID returns the next ID to pass; a missing
  sector fails with ND at the second index pulse. The state uses the FDC
  state's former reserved bytes.
- **Verification:** Runs of about two demo loops at four rotation phases:
  no copy cut in 72; selftest `fdc-mechanics` (single-mutation negatives
  `M183_SEEK_ENDED_AT_ONCE`, `M183_SEEK_NOT_BUSY`, `M183_ROTATION_WAIT`,
  `M183_HEAD_LOAD`, `M183_MISSING_SECTOR_AT_ONCE`,
  `M183_MISSING_SECTOR_TIME`); CTest 184/184. Boot times are still
  shorter than on the machine (open, see the task).
- **Milestone/task/commit:** [M183 task](../agents/tasks/M183_fdc_mechanics.md),
  [5bc8c286](https://github.com/nakatamaho/vaeg/commit/5bc8c286587007b989505d90a58e82641c0ebd63),
  [069a14f3](https://github.com/nakatamaho/vaeg/commit/069a14f38ecfc1e3675989330781201bcb3b6a7b),
  [52655e07](https://github.com/nakatamaho/vaeg/commit/52655e07345d6b23b1b8a723d389b295e937958c).

### M182 — The audio callback and the emulation wrote the sound stream at once

- **Symptom/scope:** SDL builds: after an audio underrun, for example while
  the window is being moved, the sound stream could be written past its
  buffer, corrupting the heap and crashing.
- **Demonstrated cause:** The SDL builds never defined `SOUND_CRITICAL`,
  so `SNDCSEC_ENTER`/`SNDCSEC_LEAVE` were empty. The SDL audio callback
  (`sound_pcmlock`/`sound_pcmunlock`) and the emulation thread
  (`sound_sync`/`streamprepare`) updated `sndstream.ptr` and
  `sndstream.remain` concurrently; a lost update leaves them inconsistent
  and the next generation writes past the buffer. On an underrun the
  callback also ran every sound generator on its own thread. ThreadSanitizer
  reports these races.
- **Correction:** `sdl2/compiler.h` defines `SOUND_CRITICAL` with a POSIX
  mutex on every SDL platform (`SNDCSEC_PTHREAD` in `sound/sndcsec.h`),
  initialized before the audio device opens; the pacing counters are read
  under it. `sound_pcmlock` covers an underrun with counted silence
  (`streamfillsilence`) instead of running the generators, and no longer
  moves `soundcfg.lastclock`.
- **Verification:** ThreadSanitizer reports 228 races before and none
  after; selftest `sound-stream-lock` (single-mutation negatives
  `M182_SNDCSEC_EMPTY`, `M182_UNDERRUN_GENERATED`,
  `M182_UNDERRUN_NOT_SILENT`, `M182_UNDERRUN_NOT_FILLED`); CTest 184/184.
  The link to Issue #93 is not demonstrated.
- **Milestone/task/commit:** [M182 task](../agents/tasks/M182_sound_stream_lock.md),
  [1390b4f7](https://github.com/nakatamaho/vaeg/commit/1390b4f7d439411450d9bd47f80f5e72d04920af),
  [6cca7eab](https://github.com/nakatamaho/vaeg/commit/6cca7eab243d593958a152b9ddda1da2e43921fc).

### M181 — Beeps had frame-rate sidebands

- **Symptom/scope:** On every machine, tones made with the beeper (port
  40h bit 7 and BEEP, bit 5) sounded muddy: each harmonic carried
  sidebands at the frame rate.
- **Demonstrated cause:** The ratio converting CPU clocks to sample
  positions, `beepcfg.samplebase`, was truncated to an integer in 1/65536
  samples (180 for 180.92 at 22050 Hz and 7.9872 MHz). Edges drifted
  about 0.5% early within each sound_sync interval and jumped back at the
  next, a sawtooth at the frame rate that left sidebands about 22 dB
  below every harmonic.
- **Correction:** `beep_clocks_to_position` in `sound/beepc.c` converts
  with a 64-bit ratio.
- **Verification:** selftest `beep-clock-position` (a second and a frame
  of clocks, single-mutation negatives `M181_BEEP_CLOCK_POSITION` and
  `M181_BEEP_CLOCK_POSITION_FRAME`); the sidebands are gone from the
  generated tone; CTest 179/179.
- **Milestone/task/commit:** [M181 task](../agents/tasks/M181_8801_port_sound.md),
  [61d2b800](https://github.com/nakatamaho/vaeg/commit/61d2b800259da626bcbcddc86a00168b3fba1217).

### M181 — The PC-8801 port sound folded its harmonics

- **Symptom/scope:** On PC-8801 family models, melodies played by
  toggling port 40h bit 7 sounded rough and slightly out of tune.
- **Demonstrated cause:** The port sound averaged its 0/1 level over each
  sample, so the square wave's harmonics above the Nyquist frequency
  folded into the audible band about 29 dB below the tone.
- **Correction:** `portsound_generate` in `sound/beepg.c` makes each edge
  a band-limited step toward an absolute level (Blackman-windowed sinc
  cut at 0.40 of the rate); folded power is about -70 dB. The output is
  8 samples late. BEEP (bit 5) is unchanged.
- **Verification:** selftest `88-portsound` (folded power, mean level and
  offset after a lost edge, single-mutation negatives
  `M181_PORTSOUND_ALIASING`, `M181_PORTSOUND_LEVEL`,
  `M181_PORTSOUND_OFFSET`); CTest 179/179.
- **Milestone/task/commit:** [M181 task](../agents/tasks/M181_8801_port_sound.md),
  [49ee4d4b](https://github.com/nakatamaho/vaeg/commit/49ee4d4bc2b95d94a5a22525cc0cd6d92ea5f7b0).

### M181 — The PC-8801 ran too slowly at S with the text display stopped

- **Symptom/scope:** On PC-8801 family models at S, programs that reset
  the CRTC and draw only graphics ran CPU-timed code, such as tones made
  by a loop, about 1.15 times too low and slow.
- **Demonstrated cause:** The M180 bus waits took 27% of the time whether
  or not the CRTC displayed text with its DMA. With the text stopped,
  reference timings of a CPU-timed loop on a self-booting test disk run
  about 1.19 times slower than without waits, not 1.37; with it
  displayed, 1.36.
- **Correction:** `n80_crtc_bus_stall` takes 16%
  (`N80_CRTC_BUS_SHARE_STOPPED`) unless `upd3301_display_active`.
- **Verification:** the test disk's tone agrees with the reference within
  0.5% displayed and 0.05% stopped; selftest `88-bus-share`
  (single-mutation negatives `M181_BUS_DMA_STOPPED_SHARE`,
  `M181_BUS_DISPLAY_STOPPED_SHARE`); CTest 179/179.
- **Milestone/task/commit:** [M181 task](../agents/tasks/M181_8801_port_sound.md),
  [3bbf60fc](https://github.com/nakatamaho/vaeg/commit/3bbf60fc68fe166058626a1b8fa2b6cb4ea8474a).

### M180 — PC-8801 BEEP melodies lost their pitch

- **Symptom/scope:** On PC-8801 family models (not the VA), sounds made
  by toggling BEEP (port 40h bit 5) at audio rates, such as short effect
  sounds, sounded quite different: the pitch of the toggling was weak and
  the 2.4 kHz oscillator's harmonics dominated.
- **Demonstrated cause:** The shared rate generator drew a symmetric
  (+1/-1) 2.4 kHz square restarted at every BEEP change. The PC-8801
  speaker takes the 0/1 AND of a free-running oscillator and BEEP, whose
  strongest component is the toggling's own pitch (share of the
  fundamental 0.002–0.27 before, 0.28–0.30 after).
- **Correction:** `rategenerator88` in `sound/beepg.c` draws that 0/1
  signal from a free-running oscillator for the non-VA PC-8801. The VA is
  unchanged.
- **Verification:** selftest `88-beep` (unipolar on the PC-8801, symmetric
  on the VA, free-running oscillator, silence when off, a single-mutation
  negative); CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [098e6638](https://github.com/nakatamaho/vaeg/commit/098e6638e601254bd9beac42c83a8fff236c387e).

### M180 — The PC-8801 family ran too fast at S

- **Symptom/scope:** On PC-8801 family models (not the VA) at S (4 MHz),
  code timed by the CPU, such as beeps made by a loop, played too high
  and too fast, and programs timed by the CPU ran too fast.
- **Demonstrated cause:** At S the main CPU's instruction times were only
  converted to 4 MHz, without bus waits. CPU-timed loops run about 1.37
  times slower than without waits, whatever they execute and with the
  display or the text DMA stopped alike: a fixed share of the time, which
  per-access waits cannot give (a first, frame-averaged per-access model,
  7fda0e2b, matched one loop but not others and slowed GVRAM drawing about
  threefold). While GVRAM is selected, memory accesses wait further for
  the display; waiting only on GVRAM addresses (b49eee0a) left the
  main-RAM instructions of drawing code unwaited, and drawing ran too
  fast.
- **Correction:** At S the main CPU loses 27% of the time to bus waits,
  spread evenly over the CRTC frame and charged at each bus cycle
  (`n80_crtc_bus_stall`), at both monitors and whatever the display and
  the DMA do; with the graphics displayed and GVRAM selected, every memory
  access waits 30 clocks in the display period (16 with the 24 kHz
  monitor) and 3 in VRTC (`n80_crtc_gvram_wait`). The VA, H and the
  PC-8001 family are unchanged.
- **Verification:** On the plain PC-8801 at V1S the beeps' pitch, the
  tunes' length and the intervals of the sounds match the maintainer's
  reference; selftests `88-bus-share` and `88-gvram-wait` with
  single-mutation negatives; CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [b5e7813d](https://github.com/nakatamaho/vaeg/commit/b5e7813d66c088b2ba1553e1114b75d12019366d), [0ef82803](https://github.com/nakatamaho/vaeg/commit/0ef82803d7b88cd93a16d13d51a6e830e1217d5e), [e3dc053f](https://github.com/nakatamaho/vaeg/commit/e3dc053fcca8ba468b6b5e1721311fa92c67974c), [b49eee0a](https://github.com/nakatamaho/vaeg/commit/b49eee0a6dcd6c0fc530b446576ebe11d759e442), [05b7d337](https://github.com/nakatamaho/vaeg/commit/05b7d337c9e07a72df2ecf8bb9202fc9d6b78ba9) (replacing
  [7fda0e2b](https://github.com/nakatamaho/vaeg/commit/7fda0e2bf7847aa3ef7cbb7524c14dac92329005)).

### M180 — The PC-8801's VRTC came at the 15 kHz rate on a 24 kHz monitor

- **Symptom/scope:** On PC-8801 models with the 24 kHz monitor, code timed
  by VRTC ran about 13% too fast.
- **Demonstrated cause:** The independent uPD3301 was always clocked with
  the 15 kHz frame (16.02 ms); the firmware programs 25 rows of 16
  rasters for 24 kHz (18.05 ms).
- **Correction:** The device's frame follows the monitor (the DIP switch
  and Monitor15kHz) once the model is known; the PC-8001 family keeps
  15 kHz.
- **Verification:** The 24 kHz frame reads 18.05 ms; CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [92111073](https://github.com/nakatamaho/vaeg/commit/921110731342d874839326d3432c1c54831fc0cb).

### M180 — Sound broke up after a while and stayed broken

- **Symptom/scope:** On every machine, after some time of normal-speed
  running the sound broke up and stayed so (or, the other way, short
  stretches were dropped); whether and when depended on the run.
  Running at full speed for a moment and back cleared it.
- **Demonstrated cause:** The emulation is paced by the host timer and the
  audio device by its own clock, and nothing tied them together. The
  buffered sound drifted until the device found less than a block; from
  then on each block was padded with sound generated ahead of the
  emulation, about four times a second. In a two-minute real-time run with
  a disk audio device, padding started after about 40 s and recurred 80
  times.
- **Correction:** After each block the device takes, the frames still
  buffered (negative when padded) are recorded; at normal speed the run
  loop moves the emulation one frame early below a quarter of the reserve
  and one frame late above three quarters (`sound_pacing_adjust`,
  `vaeg_sound_pacing_step`).
- **Verification:** The same run padded once, at start-up, and kept 1,600-
  2,350 frames buffered, with no drop; `vaeg_sound_generation` covers the
  thresholds with a single-mutation check (its assertions now run in
  release builds); CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [edf731f9](https://github.com/nakatamaho/vaeg/commit/edf731f9b609cfd868953fa4a3b5823e857aefcf).

### M180 — The PC-8801's VRTC came too often when interrupts ended a slice

- **Symptom/scope:** On PC-8801/8001 family models with the independent
  uPD3301 (since M144a), software that writes the 8214 status port E4h in
  its interrupt handlers got VRTC interrupts more often than the frame
  rate and ran too fast; at S the bus and GVRAM waits, placed by the
  device's time, moved with it.
- **Demonstrated cause:** The device was advanced by the drop of
  `CPU_REMCLOCK` over a slice. `nevent_forceexit` (the E4h write) and
  `nevent_set` end the slice early by lowering `CPU_BASECLOCK` and
  `CPU_REMCLOCK` together, so the clocks left unrun were counted as run.
- **Correction:** The slice records `CPU_BASECLOCK - CPU_REMCLOCK` at its
  start (`pccore_slice_begin`) and counts the clocks run from it
  (`pccore_slice_elapsed`).
- **Verification:** The device's time follows the guest time, VRTC comes
  once per frame at either monitor; selftest `slice-elapsed`
  (`M180_SLICE_FORCEEXIT_COUNTED`) fails with the former count; CTest
  179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [53acd4f4](https://github.com/nakatamaho/vaeg/commit/53acd4f4b746d43f696131bdd1f55045264953e0).

### M180 — 40-column text took odd-position attributes one cell late

- **Symptom/scope:** On PC-8801 models in 40-column text, a character
  could show the colour of the attribute set for the position before it
  (one character of a line white among cyan).
- **Demonstrated cause:** The uPD3301 still runs 80 positions in
  40-column mode. The row decoder walked only the displayed cells and took
  at most one attribute pair per cell, so a pair at an odd position took
  effect one cell late.
- **Correction:** The decoder walks all 80 positions, one pair at most per
  position, and displays the even ones.
- **Verification:** The affected line shows in one colour; the text test's
  duplicate-position case covers 40 columns; CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [99b98e30](https://github.com/nakatamaho/vaeg/commit/99b98e30cab78e1f7a6f54386e7dcc098e5e4865).

### M180 — `--extra-machine` started a model without H at H

- **Symptom/scope:** From the command line, the plain PC-8801 and the
  other models without H ran at 8 MHz.
- **Demonstrated cause:** The menu sets S for such a model; the
  `--extra-machine` path kept the configured H/S.
- **Correction:** `--extra-machine` sets S when the model has no H.
- **Verification:** The plain PC-8801 started from the command line reads
  S (`pccore_88_standard`); CTest 179/179.
- **Milestone/task/commit:** [M180 task](../agents/tasks/M180_8801_wait.md),
  [200a196c](https://github.com/nakatamaho/vaeg/commit/200a196c0fd3a71eec6137a472f48d35b51501d1).
### M179 — CSM voices sounded too low under ymfm

- **Symptom/scope:** With the ymfm backend, voices made with the OPN's CSM
  mode (channel 3 keyed by timer A) sounded lower than they should, on
  the PC-88VA and PC-88VA2 models.
- **Demonstrated cause:** Timer A's overflow keyed channel 3 on for one
  sample at its CPU time, but the sound stream was generated in batches
  (register writes, frame ends) and was not synced first: the key-ons of
  one batch merged into one, so fewer pulses were heard than the timer
  gave.
- **Correction:** In CSM mode `fmport_a` syncs the stream before the
  key-on, so each key-on starts its own sample.
- **Verification:** With the stream fully generated, a counting build saw
  none of a CSM voice's key-ons merged after the change (before: about one
  in six); CTest 179/179.
- **Milestone/task/commit:** [M179 task](../agents/tasks/M179_csm.md),
  [78e44018](https://github.com/nakatamaho/vaeg/commit/78e44018beabe77019595763148f287027a7da4a).

### M179 — The NP2 generator had no CSM

- **Symptom/scope:** With the NP2 backend, CSM voices were silent.
- **Demonstrated cause:** Timer A overflows were passed to the ymfm
  backend only; the NP2 generator never keyed channel 3 for CSM.
- **Correction:** In CSM mode the overflow keys channel 3's slots on in
  the NP2 generator and, after one generated step, returns them to what
  register 28h holds.
- **Verification:** selftest `np2-csm`; CTest 179/179.
- **Milestone/task/commit:** [M179 task](../agents/tasks/M179_csm.md),
  [cf259a63](https://github.com/nakatamaho/vaeg/commit/cf259a63cb929edf6918caca813688e27da52bc0).

### M177 — The VA's OPN answered with the OPNA ID

- **Symptom/scope:** With the YM2203 (OPN) selected on a PC-88VA, software
  that looks for an OPNA found one: sounds it sent to OPNA-only parts were
  lost, and software waiting on port 46h hung.
- **Demonstrated cause:** Port 45h returned the stored value of every FM
  register, and register FFh held 01h (the YM2608's ID) from
  `fmboard_reset`, on the OPN as well as on the OPNA. Port 46h, unbound
  without an OPNA, reads FFh, so its busy bit never cleared.
- **Correction:** On the OPN, port 45h reads 00h for registers 10h-FFh;
  the YM2203 has no readable FM or ID registers. The OPNA is unchanged.
- **Verification:** selftest `va-opn-id` (OPN: FFh, 10h and B0h read 00h,
  SSG registers read back; OPNA: FFh reads 01h) passes, and fails with the
  previous read path.
- **Milestone/task/commit:** [M177 task](../agents/tasks/M177_va_opn.md),
  [06de793a](https://github.com/nakatamaho/vaeg/commit/06de793abf2446f577c547ef8c8d995c75f8697c).

### M171 — Multiboot checks depended on English DOS messages

- **Symptom/scope:** The builder could abort after a successful `SYS C: /P`
  when DOS printed the preparation confirmation in Japanese. Its `CHKDSK`
  and default DOS boot checks also depended on English captions.
- **Demonstrated cause:** The builder matched localized messages instead of
  checking the prepared state, allocation totals, or DOS boot banner.
- **Correction:** Verify the D5 state, parked capture, and four empty
  placeholders before running the second PC-Engine install. Compare
  `CHKDSK` totals with the FAT and check the DOS banner after timeout.
- **Verification:** A synthetic prepared volume and caption-free summary
  pass. A single nonempty placeholder or incorrect free allocation count
  fails with `D5_PREPARE_SLOT` or `GUEST_CHKDSK`, respectively.
- **Milestone/task/commit:** [M171 task](../agents/tasks/M171_sasi_multiboot_disk.md),
  [candidate report](../agents/reports/m171_sasi_multiboot_disk.md),
  [644cb202](https://github.com/nakatamaho/vaeg/commit/644cb202f9c27a5003c245244de1adf66ed610de),
  [5e938728](https://github.com/nakatamaho/vaeg/commit/5e93872864b067e7a93f1947710f31f3c296609f).

### M171 — Host-inserted SASI multiboot files had blank dates

- **Symptom/scope:** DOS directory listings could show blank dates for the
  multiboot builder's host-inserted utilities and startup files.
- **Demonstrated cause:** The root entry writer zero-filled the FAT write
  date/time fields and the final validator did not check them.
- **Correction:** Copy the source directory timestamps for DOS utilities;
  use caller-file modification time or build-local start time for startup
  files. Reject invalid or changed timestamps in the final HDI.
- **Verification:** Synthetic tests check source timestamp preservation,
  startup timestamps, and rejection of a single zero-date mutation.
- **Milestone/task/commit:** [M171 task](../agents/tasks/M171_sasi_multiboot_disk.md),
  [candidate report](../agents/reports/m171_sasi_multiboot_disk.md),
  [c48d4004](https://github.com/nakatamaho/vaeg/commit/c48d400432863e600b9297ac8ed2c8238b84f55e).

### M171 — SASI multiboot validation could miss a skipped menu or stale root slot

- **Symptom/scope:** The SASI multiboot builder could accept a DOS fallback
  as a successful menu timeout. Adding a startup file could also expose a
  stale root entry that was hidden behind the FAT end marker.
- **Demonstrated cause:** The timeout check inspected only the final screen
  and whether the HDI changed. Root insertion overwrote the end marker
  without replacing it, and validation reused the cached root entries.
- **Correction:** Require the menu and expected boot in the same no-input
  run. Move the end marker when inserting and reparse the final image bytes
  before publishing.
- **Verification:** Synthetic tests reject a DOS prompt without an earlier
  menu with `GUEST_TIMEOUT_MENU` and check that insertion followed by a
  fresh parse keeps a stale duplicate entry hidden.
- **Milestone/task/commit:** [M171 task](../agents/tasks/M171_sasi_multiboot_disk.md),
  [candidate report](../agents/reports/m171_sasi_multiboot_disk.md),
  [b518ef1c](https://github.com/nakatamaho/vaeg/commit/b518ef1ceb948479620d95d81d5cd7cffabcbae8).

### M175 — A delete-pending NTFS entry blocked HOSTDRV siblings

- **Symptom/scope:** On Windows, a host handle holding one entry delete-pending
  made HOSTDRV directory scans return DOS access denied, even for unrelated files.
- **Cause/fix:** NTFS still enumerates the entry, but opening it for lookup
  returns `STATUS_DELETE_PENDING` (`EBUSY`). Skip that entry in scans and
  reject its literal DOS name for the current scan only. Linux behavior is
  unchanged.
- **Verification:** The [native NTFS fixture](../../tests/pc88va/hostdrv_windows.cpp)
  checks find-first, opening and wildcard-deleting siblings, literal stat and
  create denial, and immediate create after the competing handle closes.
- **Milestone/task:** [M175](../agents/tasks/M175_hostdrv_write.md); fixed by the
  commit adding this entry (reproduced on [4a3f1074](https://github.com/nakatamaho/vaeg/commit/4a3f10742e7ad7eb27b649d6b1b38faaa09d6c2f)).

### M175 — HOSTDRV explicit timestamps bypassed live file eligibility

- **Symptom and scope:** In writable Linux and Windows sessions, a timestamp
  request could change a file after a host-created hard link made it
  ineligible for guest writes. On Windows, a successful time-only update on
  a writable token did not schedule a flush.
- **Cause and correction:** `SET_TIME` bypassed the live-handle metadata
  check used by write and truncate, and the NTFS path did not track metadata
  needing sync. Share the live identity/type/link check, skip ineligible
  updates with a once-per-session warning and DOS success, and schedule a
  best-effort Windows metadata sync on write-access handles.
- **Verification:** A live hard-link negative in the Linux service test and
  native NTFS fixture; Windows time-only commit/reopen verifies mtime,
  unchanged atime and creation time, and a real flush attempt.
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [Stage 3 notes](../agents/research/m175_hostdrv_write_design.md#stage-3-implementation-notes),
  [3e4fc6b7](https://github.com/nakatamaho/vaeg/commit/3e4fc6b71b9ee4ca4638955399f2be09855aff38).

### M175 — NTFS writable HOSTDRV lost ancestor pins and masked host errors

- **Symptom and scope:** Windows tokens dropped their checked-parent pins
  after open. Wildcard deletion could skip a failed metadata or name query
  as if the entry were ineligible; pending-delete names could fail a scan
  with DOS 31. Win32 system quota errors also fell through to DOS 31.
- **Cause and correction:** The parent chain belonged to a temporary target;
  the checked-leaf and delete paths collapsed policy and query errors, and
  the lookup and error mappers omitted pending deletion and resource quota.
  Give the token ownership of the chain, preserve query failures as definite
  DOS 31/4, map pending deletion to DOS 5, and distinguish system resources
  (DOS 4) from disk space or storage quota (DOS 39).
- **Verification:** Native NTFS fixture checks nested directory rename barriers,
  handle counts across close/revoke/reset, stale-parent replacement, partial
  wildcard progress with an injected second-entry query failure, wire-level
  pending deletion and immediate create after the competing handle closes,
  and the production mapper's quota/full codes.
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [Stage 3 notes](../agents/research/m175_hostdrv_write_design.md#stage-3-implementation-notes),
  [3e4fc6b7](https://github.com/nakatamaho/vaeg/commit/3e4fc6b71b9ee4ca4638955399f2be09855aff38).

### M175 — NTFS short aliases passed HOSTDRV's raw spelling check

- **Symptom and scope:** A Windows backend leaf lookup could accept an
  NTFS 8.3 alias as the exact raw name. Namespace enumeration normally
  supplies the long name, but that is not an authorization check.
- **Root cause:** `FileNameInfo` could return the short spelling through
  which the handle was opened instead of the stored long name.
- **Correction:** Compare against the normalized name from the verified
  handle. Continue to treat native short-name collisions as authoritative
  when creating or renaming, without binding the short alias.
- **Verification:** Native NTFS fixture rejects raw lookup by the short
  alias and confirms exclusive create returns 80 and no-replace rename 5
  without changing either identity. See the [stage 3 notes](../agents/research/m175_hostdrv_write_design.md#stage-3-implementation-notes).
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [c4a2f1e5](https://github.com/nakatamaho/vaeg/commit/c4a2f1e57287db5316072fed36e802a4f3d6bbf8).

### M175 — Writable HOSTDRV could fail COPY on an explicit timestamp

- **Symptom and scope:** Stock DOS 4.0 COPY could remove its writable
  HOSTDRV destination after successfully writing the data, for example
  when the source date word was zero.
- **Root cause:** The redirector surfaced a timestamp conversion or host
  metadata error as a close error. COMMAND COPY sets the source time with
  `5701h` and deletes the destination when `DODCLOSE` fails. Commit also
  skipped the data flush after a definite timestamp error.
- **Correction:** Attempt time updates through the authorized fd, including
  read-access handles, without failing close or commit on a definite time
  error. Warn once per session, and continue with flush or close.
- **Verification:** Linux contract tests check zero/invalid dates, DST gap
  and fold, injected `EPERM`, read-access touch and warning rate. HDTEAR
  checks timestamp-before-close/flush ordering and SFT ownership on abort.
  See the [stage 2b notes](../agents/research/m175_hostdrv_write_design.md#stage-2b-implementation-notes).
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [3f8d4d86](https://github.com/nakatamaho/vaeg/commit/3f8d4d862aaa79a2145f70c8eedafde30238ebfb).

### M175 — Writable HOSTDRV rejected the DOS XA stub used by COPY

- **Symptom and scope:** Stock DOS 4.0 COPY could abort after opening a
  writable HOSTDRV destination. Read-only sessions retain the original policy.
- **Root cause:** The redirector denied `5704h`, but local DOS's XA set is a
  success stub. COPY treats that call's failure as a reason to remove the
  destination, rather than proceeding to write it.
- **Correction:** Accept XA set on valid writable-session handles without
  examining the input list or updating the host. Mirror local DOS's empty
  get results; keep the read-only errors unchanged.
- **Verification:** The port-free resident fixture asserts get and set
  results, no wire exchange, the one-byte output case, and retired-handle
  rejection. See the [XA implementation notes](../agents/research/m175_hostdrv_write_design.md#stage-2b-implementation-notes).
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [17b32495](https://github.com/nakatamaho/vaeg/commit/17b32495d26aa624d1a292fc163525f0c58449d8).

### M175 — HOSTDRV could mistake a failed identity check for a new directory

- **Symptom/scope:** In the Linux write profile, retrying `UNLINK A.TXT`
  after guest deletion could delete the distinct host file issued as `A~1.TXT`
  if an identity query failed during the retry.
- **Root cause:** The cached-directory comparison returned false for both an
  identity mismatch and a failed `fstat`. This allowed a second namespace
  ledger without the original ledger's retired-name reservations.
- **Correction:** Distinguish match, mismatch, and query failure in both
  backends. Abort on comparison errors before creating a second ledger or
  publishing a refreshed name map; return 4 for resource failures or 31 for
  unexpected failures.
- **Verification:** The [Linux write fixture](../../tests/pc88va/hostdrv_linux_write.cpp)
  injects `EIO`, `EMFILE`, `ENFILE`, and `ENOMEM` and verifies both the alias
  and the original name's missing status survive.
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [fe20c420](https://github.com/nakatamaho/vaeg/commit/fe20c420276c59ea062b7906a3fb20a4e0efed6c).

### M175 — HOSTDRV write reauthorization masked checked-parent failures

- **Symptom/scope:** Linux write requests returned path-not-found (3) on
  descriptor exhaustion, out-of-memory, or I/O failure while reauthorizing
  an already resolved parent.
- **Root cause:** The checked-parent backend discarded open and identity-check
  errors, and the namespace mapped every failure to DOS 3.
- **Correction:** Preserve the backend reason. Return 3 only for a missing or
  non-directory component, 4 for resource failures, and 31 for unexpected
  failures; map access and traversal policy refusals separately.
- **Verification:** The [Linux write fixture](../../tests/pc88va/hostdrv_linux_write.cpp)
  injects `EMFILE`, `ENFILE`, `ENOMEM`, and `EIO` during parent reauthorization
  and verifies the exact statuses and no mutation. It separately checks
  missing and non-directory parents return 3.
- **Milestone/task/commit:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [cc258ef5](https://github.com/nakatamaho/vaeg/commit/cc258ef5970fe0ec93062a9fef763852f02beed0).

### M173 — An unused HOSTDRV grant could survive a native reboot

- **Symptom/scope:** A new VA DOS boot could inherit the previous boot's
  unattached folder grant.
- **Cause/correction:** The bootstrap hook revoked authority only when the
  resident guard was set. It now revokes both unattached and attached grants
  on re-entry, without clearing the resident guard. The initial cold firmware
  path can consume the host's explicit startup grant.
- **Verification:** The ROM-free lifecycle fixture checks recognized and
  unrelated entry addresses with and without a resident guard.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [02193476](https://github.com/nakatamaho/vaeg/commit/021934761d0467a2ab252a24e505740bd69e8878).

### M173 — Refused HOSTDRV close and abort skipped local cleanup

- **Symptom/scope:** A busy owned close could leave an SFT reference live
  after DOS released its JFN. A busy or single-step abort could leave FCB
  registry slots behind.
- **Cause/correction:** The refusal path bypassed retirement. It now performs
  bounded caller-stack cleanup without using the packet or channel. When an
  unreported final close leaves the host and guest lifetimes out of sync,
  the redirector blocks further service until revocation or reset.
- **Verification:** The resident fixture checks that busy close and abort use
  the local cleanup path without entering the private-stack worker.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [6116eccf](https://github.com/nakatamaho/vaeg/commit/6116eccff685d709e746dcdb2cf9f66edf6e4730).

### M173 — Windows HOSTDRV scans counted only accepted names

- **Symptom/scope:** A Windows scan could exceed the raw record budget, and
  one file beyond DOS's signed size limit could fail the whole listing.
- **Cause/correction:** Count each raw NTFS record before filtering and
  exclude oversized files at metadata authorization and before publication.
- **Verification:** The standalone NTFS fixture covers the cap and a normal
  file listed alongside a sparse oversized file; Windows execution pending.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [e4993fd9](https://github.com/nakatamaho/vaeg/commit/e4993fd9ccb9dc783bd103125676560bd5000f08).

### M173 — Read-only HOSTDRV commit queried file metadata

- **Symptom/scope:** DOS commit on a live read-only handle could fail on a
  metadata error even though it had no data or timestamp to flush.
- **Cause/correction:** The redirector used FSTAT for commit. It now checks
  only the live generation with QUERY, preserving the detached error.
- **Verification:** The `hostdrv.com` NASM build checks the updated dispatch.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [287ecadb](https://github.com/nakatamaho/vaeg/commit/287ecadb3f54c07affb5165c9d56461abe2fc059).

### M173 — Explicit Windows HOSTDRV paths required exact component case

- **Symptom/scope:** A drive-absolute selection could be rejected when its
  component spelling differed from the NTFS spelling only by case.
- **Cause/correction:** Mount selection used the same exact-spelling walk
  as the guest namespace. Explicit selection now accepts Windows case
  equivalence in the handle-relative walk and file-name check. Guest name
  lookup and metadata containment checks are unchanged.
- **Verification:** Added a mixed-case selection and same-object check to
  the standalone MinGW fixture; native execution pending. This is not an
  attribution of the initial NTFS preflight failure.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [e0819fd4](https://github.com/nakatamaho/vaeg/commit/e0819fd47a42a560d9eb6f05941d95cb31658528).

### M173 — HOSTDRV must not keep code in the BMS window

- **Symptom/scope and cause:** A redirector retained in the VA BMS window
  would leave INT 2Fh pointing at bank-dependent memory. The installer
  checked the bounce span, not the whole retained block before probing DOS.
- **Correction:** Reject an install when the paragraph-rounded resident
  image intersects `80000h–9FFFFh`, before any DOS profile or channel probe.
- **Verification:** The [HDBMS fixture](../../tools/pc88va/hostdrv/hdbms.asm)
  forces the high load and checks the vector and full CDS table for changes;
  its public CTest assembles the fixture only.
- **Milestone/task/commit:** [M173](../agents/tasks/M173_hostdrv_readonly.md),
  [d3d5e12e](https://github.com/nakatamaho/vaeg/commit/d3d5e12ed06f9fec927679fed1e0adeb9e3027c2).

### M173 — HOSTDRV rejected DOS output in upper conventional memory

- **Symptom/scope:** During M173 development, COMMAND `TYPE` and `COPY`
  could fail before reading an owned file. DOS can put the saved INT 21h
  register frame above `80000h`.
- **Demonstrated cause:** The TSR applied the host direct-copy ceiling to
  DOS-supplied CPU store destinations and refused the extended-open action
  or XA result before any file transfer.
- **Correction:** Validate CPU output spans for conventional addresses,
  segment wrap and resident-image overlap. Keep the v1 host bounce-window
  ceiling unchanged.
- **Verification:** The Linux build and HOSTDRV CTest suite pass. The
  `HDFILE.COM` fixture includes a negative at the conventional-memory ceiling;
  its public CTest checks assembly only. See the [M173 report](../agents/reports/m173_hostdrv_readonly.md#command-typecopy-and-upper-ram-qualification).
- **Milestone/task/commit:** [M173 task](../agents/tasks/M173_hostdrv_readonly.md),
  [a25921ab](https://github.com/nakatamaho/vaeg/commit/a25921abe9e8fce21f1f01d82aa7ef2834cf2af4).

### M170 — US preset lacked a dedicated guest FULLWIDTH key

- **Symptom/scope:** The US keyboard preset could not send a dedicated
  全角 make/break for guest Japanese input.
- **Demonstrated cause:** The US entry for guest `5Bh` had no scancode.
  The existing host clipboard shortcuts also accepted SDL's Right Ctrl bit.
- **Correction:** Bind Right Ctrl to `5Bh` and exclude it from Ctrl shortcut
  modifier handling in US mode only. Reuse normal focus-loss cleanup.
- **Verification:** The SDL event-queue selftest checks the whole matrix for
  make, break and focus loss, rejects extra guest CTRL, and checks clipboard
  chord routing and JIS/custom isolation. Dropping the single binding fails
  with `M170_US_MAKE`.
- **Milestone/task/commit:** [M170 task](../agents/tasks/M170_us_zenkaku.md),
  [22e53642](https://github.com/nakatamaho/vaeg/commit/22e53642cd18fdf25f3f35ea771b786229d03622).

### M168 — Bad SPDA encoding incorrectly fetched a valid sprite pattern

- **Symptom/scope:** Native-mode sprites could render the intended packed
  pattern instead of the solid rectangles described in
  [PRJ_SP PR #2](https://github.com/mazone-ma3/PRJ_SP/pull/2).
- **Demonstrated cause:** the old translation gave SPDA `5500h` and `9500h`
  the same TVRAM byte base (`AA00h`). Only `9500h` is the documented encoding
  for that byte address.
- **Correction:** supply `FFh` pattern bytes for native VA/VA2/VA3 sprite
  descriptors starting at `4000h–7FFFh` or `C000h–FFFFh` without VA-91.
  The regular pixel decoder still chooses the palette index. Other quarters
  and configurations retain their previous behavior.
- **Verification:** the raster selftest checks both alias quarters with
  seeded TVRAM, valid and legacy bases, row advancement and pixel modes.
  The eight-address probe found the same outlines and fills on both VA and
  VA2 hardware; see the task for the measured points and remaining limits.
- **Milestone/task/commits:** [M168](../agents/tasks/M168_tsp_spda.md),
  [initial correction](https://github.com/nakatamaho/vaeg/commit/6203479e8cd24cc98d891b9ec88fa46bcab926cf),
  [both quarters](https://github.com/nakatamaho/vaeg/commit/410dbe79d7c4a5e135e17b67acb6ed91136cb6bf).

### M167 — held guest keys could remain pressed after focus loss

- **Symptom/scope:** A held SDL2 keyboard key could remain down in the VA
  keyboard matrix if window focus changed without a matching key-up.
- **Demonstrated cause:** The SDL focus-loss handler canceled paste and
  cleared host shortcut state but did not release guest keys held by
  normal keyboard input.
- **Correction:** Release non-lock guest keys and clear transient input
  state on focus loss. Preserve the guest CAPS/KANA locks and the frontend
  Roman-Kana mirror.
- **Verification:** An SDL event-queue test compares the whole matrix after
  key-down, key-up and focus loss without a key-up. Omitting the cleanup
  makes the passing fixture fail with `M167_JIS_FOCUS_RELEASE`.
- **Milestone/task/commit:** [M167 task](../agents/tasks/M167_jis_japanese_input.md),
  [e379e701](https://github.com/nakatamaho/vaeg/commit/e379e7011081c1868c5ddcf5d815fcc9ff03519e).

### M167 — unnamed JIS scancodes could not be saved as custom bindings

- **Symptom/scope:** A custom assignment using an unnamed JIS scancode such
  as `International4` could be missing after restarting the SDL2 frontend.
- **Demonstrated cause:** SDL2 returned empty names for these scancodes.
  The sidecar writer skipped bindings with empty names.
- **Correction:** Use stable names for `International2`, `International4`,
  `International5` and `Lang5` in the binding UI, serializer and loader.
  Preserve legacy defaults for entries omitted from existing custom maps.
- **Verification:** The keyboard selftest checks legacy custom routing and
  parse/serialization of the new named binding alongside Right Alt.
- **Milestone/task/commit:** [M167 task](../agents/tasks/M167_jis_japanese_input.md),
  [e379e701](https://github.com/nakatamaho/vaeg/commit/e379e7011081c1868c5ddcf5d815fcc9ff03519e).

### M165 — compiled sprites ran 6-16% faster than on the PC-88VA and VA2

- **Symptom/scope:** CPUBENCH's compiled sprites (`demos/sprite-bench`,
  long runs of `MOV [DI+d16],imm16` into GVRAM) drew 6-16% more sprites a
  VRTC in vaeg than on both machines, the most at 65536 colours. Short CPU
  loops (M130's calibration, `demos/sgp-contention`) were not affected.
  Part of #47 (bus-bound CPU code too fast).
- **Demonstrated cause:** the code is bound by instruction fetch: about 21
  clocks a 6-byte instruction on both machines against 17.6 in vaeg, a
  constant difference at every sprite size; vaeg's prefetch queue took 4
  clocks a word.
- **Correction:** an instruction word the CPU waits for, from main RAM,
  takes 5 clocks from the third word after a transfer on
  ([775e2f08](https://github.com/nakatamaho/vaeg/commit/775e2f08ba4f502b7af921bca712c53bdd6d2ed6)). The first
  correction ([e369c6cb](https://github.com/nakatamaho/vaeg/commit/e369c6cb7bb6edfc74b170f4635483cb8657928e):
  4.5-clock waited-for words and a 6.5-clock bus hold for GVRAM word
  writes) was replaced: SGPMEM showed a GVRAM word-write loop as fast as a
  main RAM one (the hold made it 8% slow) and the 4.5-clock words slowed
  the register loop.
- **Verification:** CPUBENCH `COMPLD` within 0.97-1.04 of both machines at
  16 and 256 colours and 1.06-1.10 at 65536 (was 1.06-1.16), the two models
  equal as on the machines; SGPMEM's register, write and word-write loops
  within 1-6%; `demos/sgp-contention` rows A-K unchanged; ctest 160/160.
  Open: main RAM byte-read loops and CPUBENCH `LOOP` remain 7-13% fast
  ([timing notes](va-bus-timing.md#open-questions)).
- **Milestone/task/commit:** M165,
  [M165 task](../agents/tasks/M165_sgp_sprite_bench.md),
  [results](../../demos/sprite-bench/results.md),
  [775e2f08](https://github.com/nakatamaho/vaeg/commit/775e2f08ba4f502b7af921bca712c53bdd6d2ed6).

### M165 — TVRAM byte accesses took no wait

- **Symptom/scope:** a CPU loop reading TVRAM bytes ran 49% faster in vaeg
  than on the PC-88VA and VA2, one writing bytes 14% faster.
- **Demonstrated cause:** `memoryva/memoryva.c` charged TVRAM's wait to
  word accesses only (M141); on the machines SGPMEM's TVRAM byte loops take
  13 clocks a read and 4 a write more than the same loops in main RAM.
- **Correction:** a TVRAM byte read waits 17 clocks and a byte write 4
  ([2411c127](https://github.com/nakatamaho/vaeg/commit/2411c1279f69a16fcec3c1ea09787b2a481f099f)); 17 rather
  than 13 because vaeg's main RAM byte-read loop is itself about 4 clocks
  fast (open).
- **Verification:** SGPMEM's TVRAM read, write and word-write loops within
  1-2% of both machines; ctest 160/160.
- **Milestone/task/commit:** M165,
  [timing notes](va-bus-timing.md),
  [2411c127](https://github.com/nakatamaho/vaeg/commit/2411c1279f69a16fcec3c1ea09787b2a481f099f).

### M165 — an SGP sprite starting inside a word cost more than on the machines

- **Symptom/scope:** SGPBENCH (sprites at any start dot) was about 5% slow
  in vaeg and SGPMEM (sprites at dot 0) 4% fast, on both models.
- **Demonstrated cause:** `io/sgp.c` charged a BITBLT word per destination
  word written, so a destination starting inside a word cost one word a
  line more; on the machines both cost the same (4646 and 4662 CPU clocks
  for a 16x16 sprite on the PC-88VA).
- **Correction:** the word cost is charged per source word read (a 1-bpp
  source expanded keeps the destination count), and the BITBLT scale rises
  4.6% to SGPMEM's lists
  ([b00b3d05](https://github.com/nakatamaho/vaeg/commit/b00b3d05a28be4e365ba6f093899284a188f00ee)).
- **Verification:** SGPBENCH at 16 colours within 0.94-1.02 (PC-88VA) and
  0.98-1.01 (PC-88VA2), 256 and 65536 colours 0.91-1.02; SGPMEM's lists
  alone within 1.5%.
- **Milestone/task/commit:** M165,
  [timing notes](va-bus-timing.md),
  [b00b3d05](https://github.com/nakatamaho/vaeg/commit/b00b3d05a28be4e365ba6f093899284a188f00ee).

### M165 — the CPU lost as much with the SGP's source in GVRAM as in main RAM

- **Symptom/scope:** while the SGP copies from GVRAM the CPU keeps 0.87
  (PC-88VA) and 0.75 (PC-88VA2) of its speed on the machines, against 0.70
  and 0.46 with the source in main RAM (SGPMEM); vaeg charged the main RAM
  share in both cases.
- **Demonstrated cause:** M130's share was one value per model, measured
  with sources in main RAM.
- **Correction:** while a BITBLT reads its source from GVRAM the share is
  30/256 (PC-88VA) and 55/256 (PC-88VA2) instead of 80 and 142
  ([3e2023f6](https://github.com/nakatamaho/vaeg/commit/3e2023f684ea8ed85ee860fa336f922606422b43)).
- **Verification:** SGPMEM's register loop keeps 0.867 / 0.737 in vaeg
  (machines 0.870 / 0.747) with the GVRAM source and 0.695 / 0.449
  (0.696 / 0.460) with the main RAM source. Open: loops that read keep
  more on the machines than vaeg's single share gives.
- **Milestone/task/commit:** M165,
  [timing notes](va-bus-timing.md),
  [3e2023f6](https://github.com/nakatamaho/vaeg/commit/3e2023f684ea8ed85ee860fa336f922606422b43).

### M165 — the SGP barely slowed bus-bound CPU code

- **Symptom/scope:** MIXBENCH with the CPU's part the longer (`SGP1/4`)
  drew up to 17% more sprites a VRTC than both machines;
  `demos/sgp-contention`'s RAM-with-SGP row was 1.13 (VA) and 1.11 (VA2)
  of the machines.
- **Demonstrated cause:** M130's contention charges the CPU a share of the
  SGP's busy time, but the prefetch queue kept fetching meanwhile, so
  bus-bound code got the delay back in prefetched words (raising the
  share to 200/256 still left MIXBENCH 15% fast at 16x16).
- **Correction:** the delay also delays the BIU's next word
  (`upd9002_core_bus_stall`), charged before the CPU's clock moves.
- **Verification:** MIXBENCH within 3% of both machines at every share;
  DBLBENCH's `MIX` no longer above `CPU` on the PC-88VA2 (76/42/15/4
  against 76/40/15/4); `demos/sgp-contention` N 1.00/0.95, P 0.89/0.93 (was
  0.95/0.99).
- **Milestone/task/commit:** M165,
  [M165 task](../agents/tasks/M165_sgp_sprite_bench.md),
  [27dfccda](https://github.com/nakatamaho/vaeg/commit/27dfccdaa67119d82336e5391624c38c942f3476).

### M165 — SGP sources in GVRAM and main RAM took the same time

- **Symptom/scope:** SGPBENCH's two source rows were equal in vaeg; on the
  PC-88VA2 a GVRAM source is 4-15% faster, on the PC-88VA 1-6% slower
  (M128's single 16x16 figures agree).
- **Demonstrated cause:** `io/sgp.c` charged a BITBLT word the same for
  any source address.
- **Correction:** a source word from GVRAM (SGP addresses 200000h-23FFFFh)
  costs 6 SGP clocks less on the PC-88VA2 and 1.5 more on the PC-88VA.
- **Verification:** the GVRAM/RAM ratios of SGPBENCH within 0.04 of both
  machines at every depth and size (PC-88VA2 16 colours 1.03/1.07/1.12/
  1.15 against 1.04/1.08/1.13/1.15).
- **Milestone/task/commit:** M165,
  [M165 task](../agents/tasks/M165_sgp_sprite_bench.md),
  [00004337](https://github.com/nakatamaho/vaeg/commit/00004337370d7132554a5c401407c2524e338a12).

### M161 — A D88 track formatted in FM was recorded as MFM

- **Symptom/scope:** D88 images on every machine: after FORMAT TRACK with MF
  clear (FM), READ ID and READ DATA in FM could not find the new sectors, so
  for example copying a disk whose first track is FM failed its verification.
- **Demonstrated root cause:** `fdd_formating_d88` cleared each new sector
  header but never set its density byte, so every formatted sector carried
  the MFM value (00h) while the read paths compare that byte with the FDC MF
  bit.
- **Correction:** Store the inverse of the MF bit (40h for FM, 00h for MFM),
  matching the read paths.
- **Verification:** The D88 format density selftest formats an FM and an MFM
  track and fails without the correction (`M161_D88_FORMAT_FM_NOT_FM`).
- **Task/evidence:** [M161 task](../agents/tasks/M161_d88_fm_format.md),
  PR [#84](https://github.com/nakatamaho/vaeg/pull/84).
- **Fixing commit:** [64e55e11b5ea739fa4d32713153611d15f766664](https://github.com/nakatamaho/vaeg/commit/64e55e11b5ea739fa4d32713153611d15f766664).

### M162 — Compatible blocks left stale DF; native FLAGS could read bit 1 clear

- **Symptom/scope:** On the VA and VA2 main CPU, compatible block instructions
  left the incoming DF visible to native callbacks instead of the direction
  of the last block operation. Native FLAGS reads after a compatible context
  with F bit 1 clear also returned that bit clear.
- **Demonstrated root cause:** The adapter copied only compatible F and IFF
  back to the native flags and always preserved DF. Native flag reads did
  not distinguish fixed live bit 1 from the raw saved PSW bit.
- **Correction:** Latch DF per executed compatible block iteration. Force bit
  1 on native PUSHF and LAHF reads, without changing saved PSW frames.
- **Verification:** The synthetic adapter fixture checks both DF seeds,
  undefined ED neighbors, IRQ/IRET in each repeat, and the live/saved flag
  distinction after POP AF. Low block I/O flags are separately open.
- **Task/evidence:** [M162](../agents/tasks/M162_upd9002_block_df.md),
  [direction and FLAGS observations](upd9002-upd70008-mode.md#direction-flag-and-live-flags-m162).
- **Fixing commit:** [ef5ff7bc6d1c8834adc59acea39c3e2d04dedaaa](https://github.com/nakatamaho/vaeg/commit/ef5ff7bc6d1c8834adc59acea39c3e2d04dedaaa).

### M159 — uPD9002 saved PSW high bits and IRET mode selection

- **Symptom/scope:** On the VA and VA2 main CPU, stack PSW images could
  omit reserved high bits or mark compatible CALLN frames as native. A
  native IRET used the original stack position instead of the saved MD bit.
- **Demonstrated root cause:** PUSHF and mode-entry paths copied cached
  high bits, native external interrupts suppressed them, and compatible
  returns were keyed to a recorded SP.
- **Correction:** Emit reserved bits 14–12 and the current MD when saving
  PSW. Interpret MD during a compatible-mode native excursion, independently
  of SP. Preserve DF and the compatible F byte. RETEM remains a native exit.
- **Verification:** Instruction and SAV tests cover high PSW bits, nested
  native IRQ return, compatible IRQ return, a relocated MD=0 frame, and an
  MD=1 frame at the original SP.
- **M162 follow-up:** DFPROBE v4 confirms forward fetch and successful
  DF=1 entry in the measured variants. The v3 harness's stall remains
  unexplained. BRKEM execution is unchanged and the warning is trace-only.
- **Task:** [M159](../agents/tasks/M159_upd9002_df_psw.md).
- **Fixing commit:** [5c172aa9c4a7861ba222bb4fe4eb218cf316a437](https://github.com/nakatamaho/vaeg/commit/5c172aa9c4a7861ba222bb4fe4eb218cf316a437).

### M159 follow-up — Debug script line numbers and paste scheduling

- **Symptom/scope:** Debug script errors reported inflated line numbers for
  CRLF input. A scripted key after `input-line` could run late or be dropped
  at the frame limit, depending on host speed.
- **Demonstrated root cause:** The parser overwrote CR before testing for
  CRLF; the debug paste queue waited for host ticks as well as guest frames.
- **Correction:** Treat CRLF as one delimiter and advance debug paste on
  guest frames only. Ordinary clipboard and startup typing keep their host
  pacing. The guest-frame minimum per make/break phase remains in effect.
- **Verification:** The M152 parser contract checks equivalent LF/CRLF event
  streams, one malformed key at its exact source line, and identical paste
  completion frames in normal and No Wait modes.
- **Task/fix:** [M159](../agents/tasks/M159_upd9002_df_psw.md),
  [4dc2cb7b](https://github.com/nakatamaho/vaeg/commit/4dc2cb7b79371bddb38a4c39cb291a87cd54258b).

### M159 follow-up — GVAM selftest used a torn-down I/O core

- **Symptom/scope:** Full selftest and trace equivalence could crash on
  Windows or under AddressSanitizer before exercising the GVAM assertions.
- **Demonstrated root cause:** The test read port 32h after the preceding
  fixture had freed the I/O dispatch tables.
- **Correction/verification:** Give the 32 existing GVAM cases their own
  initialized, reset and subsequently torn-down machine fixture, still
  through the real port handlers.
- **Task/fix:** [M159](../agents/tasks/M159_upd9002_df_psw.md),
  [4dd94fc8](https://github.com/nakatamaho/vaeg/commit/4dd94fc80730acc8dbca7fcbba2d8c499c1fd850).

### M159 follow-up — N80 CRTC selftest left its audio callback live

- **Symptom/scope:** A later full selftest fixture could crash in the SDL
  audio callback while reinitializing the sound stream.
- **Demonstrated root cause:** The N80 CRTC IRQ test opened an audio device
  via `pccore_init()` and did not terminate the machine. A later fixture
  could clear the stream state while that callback was using it.
- **Correction/verification:** Pair initialization and teardown in the
  CRTC IRQ fixture. The full selftest still runs the same VRTC boundary,
  mask, acknowledge and withdrawal assertions.
- **Task/fix:** [M159](../agents/tasks/M159_upd9002_df_psw.md),
  [e16934c8](https://github.com/nakatamaho/vaeg/commit/e16934c8c231a6450fb27dc6ba6884d2fb54e2d7).

### M159 follow-up — Host playback advanced the PCG phase fixture

- **Symptom/scope:** The PCG phase SAV guard could report lost atomicity in
  the full selftest even though the rejected load did not change guest state.
- **Demonstrated root cause:** The host audio callback could advance PCG
  phase concurrently with the fixture's explicit PCM samples and state checks.
- **Correction/verification:** Hold host playback off for the synchronous
  fixture, including across state loads, then restore it. Keep the exact
  malformed-state atomicity and PCM continuation comparisons.
- **Task/fix:** [M159](../agents/tasks/M159_upd9002_df_psw.md),
  [90eca3cd](https://github.com/nakatamaho/vaeg/commit/90eca3cd31b8e3099568b487ea009eae3e02c124).

### M158 — A held OPN timer flag re-requested the sound interrupt

- **Symptom/scope:** PC-8801 models and VA/VA2 V1/V2 mode: a program that
  loads data with the sound interrupt level held off, while an OPN timer flag
  stays set, received a sound interrupt as soon as it re-enabled the level and
  stopped when its sound handler read the overwritten data.
- **Demonstrated root cause:** The OPN /IRQ output is a level that stays
  active until the register 27h reset bits clear the flag, and the 8214 latches
  a request and clears it on acceptance. `fmport_a`/`fmport_b` issued a new
  request at every timer overflow even while the flag was still set.
- **Correction:** Request only on the inactive-to-active transition of the
  output; unmasking SINTM with an active output still re-requests.
- **Verification:** The FM IRQ edge selftest fails without the correction
  (`M158_FM_IRQ_HELD`).
- **Task/evidence:** [M158 task](../agents/tasks/M158_fm_irq_edge.md).
- **Fixing commit:** [70ffab6cbade0224f47a34de0395727546fb9e6f](https://github.com/nakatamaho/vaeg/commit/70ffab6cbade0224f47a34de0395727546fb9e6f).

### M157 — 8255 input ports missed data driven before a mode change

- **Symptom/scope:** PC-8801 models and VA/VA2 V1/V2 mode: a program whose
  disk-unit code puts a transfer header on ports A/B before the main CPU
  switches its ports to input read stale bytes, loaded data to the wrong
  address and hung shortly after the game started.
- **Demonstrated root cause:** An 8255 input port latched a value only when the
  peer wrote it while the port was already an input; real input ports read the
  pins the peer is driving.
- **Correction:** Input ports A/B read the peer's output latch when the peer
  drives them (connection peek callback); the saved 8255 state is unchanged.
- **Verification:** An 8255 selftest that drives A/B before the receiver's mode
  change fails without the correction.
- **Task/evidence:** [M157 task](../agents/tasks/M157_ppi_input_pins.md).
- **Fixing commit:** [d8f700b11c4a35e332810336f8508da754b5b041](https://github.com/nakatamaho/vaeg/commit/d8f700b11c4a35e332810336f8508da754b5b041).

### M156 — A read starting above EOT stopped after one sector

- **Symptom/scope:** All FDC reads: a multi-sector READ DATA whose first R
  is above EOT (for example R=11h, EOT=05h) ended after one sector with EN, or
  with MT moved to head 1 sector 1 and reported No Data. A PC-8801 program that
  reads whole tracks this way loaded wrong data and crashed after its title.
- **Demonstrated root cause:** `inc_fdcR` ended the track when the incremented
  R exceeded EOT; the uPD765 ends it after the sector whose R equals EOT.
- **Correction:** The track end is the R == EOT comparison before the increment;
  unchanged when R starts at or below EOT.
- **Verification:** A selftest reading two sectors from R=2 with EOT=1 fails
  without the correction.
- **Task/evidence:** [M156 task](../agents/tasks/M156_fdc_read_above_eot.md).
- **Fixing commit:** [22a7cdbc9d4bc0e6c766d0220ab448d4e9020298](https://github.com/nakatamaho/vaeg/commit/22a7cdbc9d4bc0e6c766d0220ab448d4e9020298).

### M155 — CP/M installer misread lhasa 0.5 listings

- **Symptom/scope:** `tools/cpmva/install_cpmva.py` on hosts whose `lha` is
  lhasa 0.5: the CP/M prerequisite disks, and so the SASI utility media, did
  not build (`ARCHIVE_FORMAT: cannot parse lha member size`).
- **Demonstrated root cause:** lhasa 0.5 prints a UID/GID column
  (`*****/*****`) before each member's size; the listing parser read the
  second column as the size.
- **Correction:** The parser skips that column; lha-1.14i listings are read
  as before.
- **Verification:** A fake lhasa 0.5 listing test fails without the correction;
  a malformed size still fails with `ARCHIVE_FORMAT`. The M155 campaign then
  built the CP/M and SASI media.
- **Task/evidence:** [M155 integration QA](../agents/reports/m155_integration_qa.md).
- **Fixing commit:** [36fd5bef0cfd971ee20c778427ad54c745485219](https://github.com/nakatamaho/vaeg/commit/36fd5bef0cfd971ee20c778427ad54c745485219).

### M155 — 8255 kept its output latches across a mode word

- **Symptom/scope:** PC-8801 models and VA/VA2 V1/V2 mode: a program whose
  disk-unit code raises PC4 for a transfer and drops it by rewriting the
  8255 mode word hung after its first transfer.
- **Demonstrated root cause:** `i8255_outctrl` changed only the mode on a mode
  set word; an 8255 resets every output latch there. PC4 stayed set and the
  main CPU waited for it to fall.
- **Correction:** A mode word clears the output latches and drives the cleared
  values to the peer; a reset does not drive the peer.
- **Verification:** A selftest wiring two 8255s as the main and disk-unit
  ports fails without the correction.
- **Task/evidence:** [M155 task](../agents/tasks/M155_disk_unit_ppi_seek.md).
- **Fixing commit:** [f9e391ae4bc56d03b328088479224cb000c41f75](https://github.com/nakatamaho/vaeg/commit/f9e391ae4bc56d03b328088479224cb000c41f75).

### M155 — Seek-end ST0 carried the head address

- **Symptom/scope:** All FDC users: Sense Interrupt Status after Seek or
  Recalibrate with head 1 returned ST0 24h instead of 20h; disk-unit code that
  compares ST0 AND FCh with 20h recalibrated for ever.
- **Demonstrated root cause:** `FDC_Seek` and `FDC_Recalibrate` put the
  command's head address into ST0. The uPD765 reports only the unit, SE and
  the interrupt code at seek end (as X88000 `BuildST0`).
- **Correction:** Seek and Recalibrate build ST0 without the head address.
- **Verification:** The FDC selftest checks both commands on head 1 and fails
  without the correction.
- **Task/evidence:** [M155 task](../agents/tasks/M155_disk_unit_ppi_seek.md).
- **Fixing commit:** [804e8c9e361030a8ca46cdfe3866cbfdeb2330e9](https://github.com/nakatamaho/vaeg/commit/804e8c9e361030a8ca46cdfe3866cbfdeb2330e9).

### M154 — V1/V2 sound interrupts stopped after E6h prohibited a latched VRTC

- **Symptom/scope:** VA and VA2 in V1/V2 mode: a program that prohibits the
  VRTC level in E6h and drives FM music from the OPN timer (sound level 4)
  produced no FM music; earlier SSG sound was unaffected.
- **Demonstrated root cause:** The 8214 model kept offering a level 0-2
  request latched while E6h permitted it after E6h prohibited that level. The
  next E4h write gave the CPU that VRTC vector; the program's VRTC handler did
  not rewrite E4h, so the controller stayed disarmed and no sound-level request
  was delivered again.
- **Correction:** `pic8214_select` skips levels 0-2 whose E6h bit is clear,
  as X88000 `CPC88::IntVectChangeMain` does; the latch and the clear-on-permit
  transition are unchanged.
- **Verification:** The 8214 selftest covers a prohibited latched VRTC beside a
  sound request and fails without the correction.
- **Task/evidence:** [M154 task](../agents/tasks/M154_v2_sound_interrupt.md).
- **Fixing commit:** [bc0c9f64c6e7735b097d60249f71ed5ee7f70463](https://github.com/nakatamaho/vaeg/commit/bc0c9f64c6e7735b097d60249f71ed5ee7f70463).
### M153 — IRQ could corrupt the native stack during an SS:SP switch

- **Symptom/scope:** On the native uPD9002 path, an IRQ between an SS load
  and the following SP update could overwrite unrelated guest memory or
  corrupt control flow.
- **Demonstrated root cause:** SS-load handlers adjusted the remaining clock
  budget, but PIC arbitration did not check for an inhibit before committing
  the request and pushing the frame through new SS:old SP.
- **Correction:** Track and persist an instruction-boundary interrupt shadow.
  Leave the pending IRQ intact and defer the TF trap until the protected
  instruction completes.
- **Verification:** Synthetic native IRQ and TF cases check both SS load
  opcodes, prefixed forms, and the frame on the new stack; the SAV boundary
  cases check retention, clearing, and rejection of invalid shadow data.
- **Task/evidence:** [M153 task](../agents/tasks/M153_mov_ss_shadow.md),
  [implementation report](../agents/reports/m153_mov_ss_shadow.md).
- **Fixing commit:** [e9b165affcf9bc2efc29a27d36b13eb56d5ad8ef](https://github.com/nakatamaho/vaeg/commit/e9b165affcf9bc2efc29a27d36b13eb56d5ad8ef).

### M152 — Debug-script keyboard state diverged from guest input

- **Symptom/scope:** In the debug harness, a key after `input-line` failed while
  paste was active, a guest keyboard reset dropped scripted holds, CAPS/KANA
  did not update the controller LED state, and script exhaustion after a PC
  stop could release a key before the frame completed.
- **Demonstrated root cause:** Scripted transitions bypassed keyboard ownership
  and LED refs, paste overlap was treated as a hard error in both directions,
  and the command executor released held keys even on its mid-frame PC path.
- **Correction:** Track scripted refs in the keyboard layer while keeping exact
  matrix timing, retry key actions after paste, and defer normal cleanup to a
  completed frame.
- **Verification:** Parser contracts and synthetic VA/VA2 probes cover paste
  ordering, key state across guest reset, both LED refs and PC-stop cleanup.
- **Task/evidence:** [M152 gate](../agents/tasks/M152_debug_script_keys.md#status).
- **Fixing commit:** [6c40ac5d922164dd7ce5cb4385f6954be2fb90ea](https://github.com/nakatamaho/vaeg/commit/6c40ac5d922164dd7ce5cb4385f6954be2fb90ea).

### M147 — PC-8001 family sound fell behind and GVRAM waits doubled

- **Symptom/scope:** PC-8001, mkII and mkIISR: crackling sound, N80SR
  graphics slower than expected, and an "8 MHz" CPU clock shown while the CPU
  ran at 4 MHz. A native recording stopped with `audio_discard_underflow`.
- **Demonstrated root cause:** M144a reached 4 MHz by lowering the machine
  clock in the machine hook, after `pccore_reset()` had set the sound and beep
  clocks from the VA clock, and under VA memory waits counted in VA machine
  clocks: the mixer produced too few samples for the guest time and each
  GVRAM wait took twice as long.
- **Correction:** the machine clock stays at the VA's; the PC-8001 family's
  default x2 runs as x1 through the CPU clock, re-applied after the machine
  hook; H/S does not apply to the family.
- **Verification:** recordings complete on the PC-8001, mkII and mkIISR
  (before: underflow); the mkIISR demo is further along at the same guest
  frame; selftest with a single-mutation negative; CTest 183/183.
- **Task/evidence:** [M147 task](../agents/tasks/M147_pc8001_timing.md).
- **Fixing commit:** [a55cb0638db628410ff22aa5dfef44e3bdc925ae](https://github.com/nakatamaho/vaeg/commit/a55cb0638db628410ff22aa5dfef44e3bdc925ae).

### M147 — PC-8801 WIDTH 40 showed 80-column-width ANK and cursor

- **Symptom/scope:** PC-8801 models on the independent route: after
  N88-BASIC `WIDTH 40,25` the text showed 8-dot glyphs on alternate cells and
  a half-width cursor.
- **Demonstrated root cause:** M144a ignored port 30h on the PC-8801 and took
  the width from the CRTC column count; `WIDTH 40` keeps 80 CRTC columns and
  writes 22h to port 30h (measured on the PC-8801MA2).
- **Correction:** the PC-8801 follows port 30h bit 0 like the mkII/SR.
- **Verification:** PC-8801MA2 boot 80 columns, `WIDTH 40,25` doubled glyphs
  and 16-dot cursor, `WIDTH 80,25` back; selftest "PC-8801 WIDTH 40" with a
  single-mutation negative.
- **Task/evidence:** [M147 task](../agents/tasks/M147_pc8001_timing.md).
- **Fixing commit:** [2fb6bbf926b166a2ac5dbc6c40cdf2003868ac37](https://github.com/nakatamaho/vaeg/commit/2fb6bbf926b166a2ac5dbc6c40cdf2003868ac37).

### M147 — original PC-8001 40-column cursor at half width

- **Symptom/scope:** the original PC-8001 (model 0): the cursor covered half
  the 16-dot cell after `WIDTH 40,25`; mkII/mkIISR were right.
- **Demonstrated root cause:** model 0 stays on the VA firmware route, whose
  CURDEF cursor is 8 dots in 40 columns.
- **Correction:** the cursor sprite is drawn at double width for model 0
  while port 30h selects 40 columns; the VA's own V1/V2 is unchanged.
- **Verification:** 16-dot cursor at columns 0 and 2, 8 dots after
  `WIDTH 80,25`; mkII and VA2 V2 unchanged (headless captures).
- **Task/evidence:** [M147 task](../agents/tasks/M147_pc8001_timing.md).
- **Fixing commit:** [8fdf815945113c877dbbe80186dd9e56c06d7659](https://github.com/nakatamaho/vaeg/commit/8fdf815945113c877dbbe80186dd9e56c06d7659).

### M146 — SQEMM98 printed the EMS size digits reversed

- **Symptom/scope:** the generated `SQEMM98.SYS` reported "EMS Memory:
  31.0 MB" for a 13MB EMS board (12MB as "21.0", 11MB as "11.0", 10MB as
  " 1.0"); 1-9MB were right. The page count and the installed memory were
  correct; only the message was wrong. Every SQEMM98 built since M90
  (utility media, guest-driver bundle).
- **Demonstrated root cause:** upstream SQEMM 0.8 `print_kb_ems_fourchar`
  divides two-digit megabytes with `DIV` (tens in AL, units in AH) and then
  runs the `XCHG AL,AH` meant for the one-digit path, so `STOSW` stores the
  units first.
- **Correction:** `tools/openwatcom/prepare-sqemm98.py` adds one `XCHG AL,AH`
  on the two-digit path. `SQEMM98.SYS` is 13,255 bytes, SHA-256
  `e8fd90f9e72788bc3a756ec883634a474b4c332427a36194af0f5d19c8225654`; the
  guest-driver bundle pin follows.
- **Verification:** reported by the maintainer (31.0 MB at 13MB); MS-DOS 4.0
  `EMSBANK` disk on VA2 now prints "13.0 MB" at `ExMemory=13` and "10.0 MB"
  at 10; `check-sqemm98.py` passes.
- **Task/evidence:** [M146 task](../agents/tasks/M146_ems_bank.md).
- **Fixing commit:** [27572df269e0d35d59f8b5bae46f012cde8a5e05](https://github.com/nakatamaho/vaeg/commit/27572df269e0d35d59f8b5bae46f012cde8a5e05).

### M146 — EMS page frame replaced every system memory bank

- **Symptom/scope:** with the EMS board enabled (`ExMemory` 1-13) and an EMM
  loaded (EMMVA01, SQEMM98, EMMVA02, as on the utility media), CPU and DMA
  accesses to `C0000h-CFFFFh` reached the EMS page in every system memory
  bank: GVRAM, kanji ROM #1/#2, the dictionary ROM and TVRAM at those
  addresses read and wrote the EMS page. Graphics or ROM reads there got EMS
  data, and GVRAM writes there changed EMS pages (for example RDEMS RAM-disk
  data). PC-88VA and PC-88VA2, V3 mode.
- **Demonstrated root cause:** `ems_page_frame_active()` (M90) mapped the
  frame whenever an EMS target was selected, independently of the memory map
  register. On the machine the EMS board is in the bus slot, which the system
  memory area reaches only with port 153h SMBC = 0 (BNN technical manual,
  chapter 3); the PC-88VA EMM adapter EMMVA selects SMBC 0 for the EMM and
  leaves it there after a mapping call for that reason. `EMSBANK` on
  MS-DOS 4.0 showed the marker written with SMBC 0 at `C000:0000` both in
  GVRAM (SMBC 4) and in kanji ROM #1 (SMBC 8): FAIL on VA and VA2.
- **Correction:** the frame is active only when the selected system memory
  bank (or the DMA bank during DMA) is 0, the bus slot.
- **Verification:** `EMSBANK` PASS on VA and VA2 (MS-DOS 4.0 disk from
  `tools/hardware/emsbank/build.sh`, and a PC-Engine 1.1 disk); the previous
  build FAILs the same disks. Utility FDD with `ExMemory=13`: RDEMS `C:`
  copy, type and dir work on VA and VA2. VA EMS selftest checks banks 1, 4,
  8 and C, byte and word; removing the bank condition fails it with "a
  non-bus-slot bank read the EMS page frame". Native suite 183/183.
- **Task/evidence:** [M146 task](../agents/tasks/M146_ems_bank.md).
- **Fixing commit:** [df87b814b1bbd3cfddcf737a9082a9e05114e0c3](https://github.com/nakatamaho/vaeg/commit/df87b814b1bbd3cfddcf737a9082a9e05114e0c3).

### M144a — PC-8001 family FDD CPU at half its clock

- **Symptom/scope:** with a `disk.rom` FDD unit, the PC-8001mkIISR in N80SR
  mode did not load N80SR disk BASIC from its system disk: it fell back to
  the ROM BASIC prompt. The PC-8001 in N mode booted but its end-of-track
  read was intermittently retried. All PC-8001-family models (`extra/`) were
  affected; VA and PC-8801 models were not.
- **Demonstrated root cause:** `pccore_reset()` runs `iocore_reset()`, whose
  `Subsystem::Reset()` sets the FDD CPU's cost per cycle from
  `pccore.multiple` (2), before `romva_initialize()` runs the machine hook
  that sets the PC-8001 family to x1 (3.9936 MHz machine clock). The FDD CPU
  therefore ran at about 2 MHz: measured 204 machine clocks per byte against
  the uPD765 byte interval of 153, so the FDC's byte pacing fell behind and
  the end-of-sector step ran as soon as the last byte was read. A 14-sector
  read ending on EOT then terminated with ST0=40h/ST1=80h (End of Cylinder)
  before the unit's TC (`IN F8h`), eight retries alike, and the unit
  returned status 81h.
- **Correction:** `pccore_reset()` re-syncs the FDD CPU clock with the final
  `pccore.multiple` after `romva_initialize()` (`subsystemmx_sync_clock()`),
  so one FDD cycle costs one machine clock on the x1 machines and two on
  VA/PC-8801 (unchanged).
- **Verification:** the `PC-8001 machine` selftest checks the unit multiple
  after a full `pccore_reset()`; removing the re-sync fails it with "the FDD
  CPU keeps its 4 MHz at the x1 machine clock". With the private
  PC-8001-family ROM sets and system disks: the N80SR system disk reaches
  "N80SR-BASIC Disk version" (before: the ROM BASIC prompt), its EOT read
  ends ST0=00h; the N-mode disk boots with no EOT retry. VA/VA2 boots of
  the all-demos MS-DOS 4.0 and SGP boot disks are byte-identical to the
  previous build at two frames each. Native suite 183/183, selftest passes.
- **Task/evidence:** [M144a task](../agents/tasks/M144a_x88000_compat_review.md#pc-8001-family-fdd-cpu-clock).
- **Fixing commit:** [38225c0507ab5d71d9744b09c4b522c88e901169](https://github.com/nakatamaho/vaeg/commit/38225c0507ab5d71d9744b09c4b522c88e901169).

### M144a — 24 kHz 640x200 graphics without scanlines on the independent route

- **Symptom/scope:** the PC-8801 family on the independent uPD3301 route
  (PC-8801MH, PC-8801FA and the other `extra/` PC-8801 models) at the 24 kHz
  CRT showed the 200-line graphics line-doubled (every GVRAM line on two lit
  rasters), while the real PC-8801MH shows one lit and one blank raster per
  line (the maintainer's real-machine report, the M144a screen mode table).
- **Demonstrated root cause:** the firmware programs these machines in
  non-interlaced mode 1 (`grmode` B062h, measured). `drawscreenva` blanked
  the odd graphics raster of the independent route (`n80_200line_24k`) only
  in its 24 kHz non-interlaced mode 0 branch; the mode 1 branch reused the
  previous raster for every 200-line frame, the VA's own line doubling.
- **Correction:** the 24 kHz mode 1 branch blanks the odd graphics raster when
  `n80_200line_24k` holds (independent route, 200-line graphics); the VA route
  keeps its line doubling and the 400-line graphics stay one-to-one.
- **Verification:** headless captures with ROM sets matching MAME's
  `pc8801mh` and `pc8801fa`: `LINE(0,0)-(639,199)` ends on compose raster 398
  with 397 and 399 blank at 24 kHz (before: 398 and 399 lit); the 15 kHz
  captures and every VA V1/V2 (15/24 kHz, 8801 display on/off) and V3 capture
  (SGP boot menu, demos F and I, MS-DOS 4.0) are byte-identical to the
  previous build. Native suite passes.
- **Task/evidence:** [M144a task](../agents/tasks/M144a_x88000_compat_review.md#screen-mode-table-implementation).
- **Fixing commit:** [d222a27e1f85dd807a15554a0383bccde8b88705](https://github.com/nakatamaho/vaeg/commit/d222a27e1f85dd807a15554a0383bccde8b88705).

### M144a — PC-8801 text rendered at the wrong width on the independent device

- **Symptom/scope:** the PC-8801 models booted through the independent uPD3301
  route showed a nearly blank screen: the N88-BASIC sign-on lines rendered at
  40-column strided positions instead of 80 columns (the "How many files(0-15)?"
  prompt collapsed to a 148-lit-pixel band).
- **Demonstrated root cause:** the displayed width came from the mkII's
  firmware-mediated port 30h bit 0 flag alone. The PC-8001mkII/SR switch width
  through that flag while the CRTC parameters stay at the 80-column geometry;
  the PC-8801 instead rewrites the device parameters, so its width80 flag
  never became set and the renderer treated the 80-column N88 text as the
  doubled byte mode.
- **Correction:** `n80_crtc_sync_width()` derives `width80` from the parameter
  column count for the PC-8801 role (applied at reset and after every
  parameter write), and the port 30h notification now only feeds the
  PC-8001mkII/SR family, whose width switch is the captured firmware path.
- **Verification:** PC-8801MA2 (a set matching MAME's `pc8801ma2` combined
  `PC88.ROM`) boots through the firmware, echoes the typed files answer, and
  renders "NEC N-88 BASIC Version 2.3", the copyright line and the free-byte
  count at 80 columns through the independent device; the device state at the
  prompt reads 80x20 columns, 20 scanlines, display and DMA started. The
  mkII/SR width behaviour is unchanged (both models still pass the attribute
  matrix pixel contract). Native full suite 183/183.
- **Task/evidence:** [M144a task](../agents/tasks/M144a_x88000_compat_review.md#model-qualification).
- **Fixing commit:** recorded with the M144a model-qualification commit.

### M144a — independent N80 composition drops the blinking cursor

- **Symptom/scope:** the independent PC-8001mkII/SR framebuffer has no cursor,
  even when the existing CURDEF sprite generator produces its visible phase.
- **Demonstrated root cause:** the N80 branch of `scrndrawva_compose_raster`
  composes text/graphics and returns before generic sprite composition. It never
  consumed the cursor raster; the blink clock was not the demonstrated defect.
- **Correction:** export a separate derived CURDEF cursor raster and merge it in
  the N80 branch under the existing text/graphics priority and layer visibility.
  Do not expose other native sprites. Preserve the VA sprite raster, collision
  handling, line budget and blink timing; do not change SAV formats.
- **Verification:** 256 synthetic cursor/phase/model/mode/enable combinations,
  unrelated-sprite exclusion, layer hiding and raster clearing. Reverted single
  mutations fail with `M144A_N80_CURSOR_COMPOSITION` and
  `M144A_N80_CURSOR_RASTER`. Native full suite: 162 PASS, 16 SKIP, zero FAIL;
  not Windows presenter or physical-machine qualification.
- **Task/evidence:** [M144a cursor correction](../agents/tasks/M144a_x88000_compat_review.md#independent-n80-cursor-composition-correction).
- **Fix commit:** [e3adf0af83ddeee6ccdd3f2bee87477f06e43091](https://github.com/nakatamaho/vaeg/commit/e3adf0af83ddeee6ccdd3f2bee87477f06e43091).

### M144a — active PCG sound restarts its phase after SAV load

- **Symptom/scope:** synthetic mkII/SR SAV round trips restore matching PCG
  controller registers but restart active tones instead of continuing their PCM.
- **Demonstrated root cause:** `PCG88` serializes controller/glyph state only;
  the separate `pcgsnd.phase[3]` is reset on load and was never serialized.
- **Correction:** an optional version-1 `PCGPHASE` section stores three normalized
  phases as 24 little-endian binary64 bytes, without changing `PCG88`. Preflight
  validates size/version and each phase before state mutation. Legacy SAVs lacking
  the section preserve the old phase-zero behavior; they cannot recover lost phase.
- **Verification:** 24,576 codec classifications, numeric/endian and atomicity
  controls, full SAV continuation on two models with three unequal binary/BCD
  reloads, exact 512-value PCM comparisons, 16 malformed SAV rejections and
  missing-section legacy controls. Native build and nine focused CTests pass. Reverted
  mutations report `M144A_N80_PCG_PHASE_RESTORE` and `M144A_PCG_PHASE_SAV_GUARD`.
  Scope is synthetic mixer continuity at matching rate/volume, not device queues,
  actual speakers, hardware timing or cross-platform bit-identical synthesis.
- **Task/evidence:** [M144a active-phase continuation](../agents/tasks/M144a_x88000_compat_review.md#pcg-active-phase-sav-continuation).
- **Fix commit:** [d0546525b6e463e8070d554b215b4c358d9724c8](https://github.com/nakatamaho/vaeg/commit/d0546525b6e463e8070d554b215b4c358d9724c8).

### M144a — N80SR FM interrupt mask has no effect on timer gating

- **Symptom/scope:** in generated compatible-mode SR cases, port 33h bit 1
  could read back as masked while FM timer requests were still permitted by
  the VA mask. Conversely, the VA mask could suppress requests when SR allowed them.
- **Demonstrated root cause:** `memctrlva_o033` only stored the latch and updated
  ROM/palette selection; `fmboard_getintmask` returned `fmboardva.sintm` without
  considering the SR latch. No SR mask-transition notification reached FM/PIC handling.
- **Correction:** derive the effective gate from the existing SR latch in
  compatible mode and notify the shared FM transition helper after port-33 writes.
  Keep the VA mask separately, retain other machine/native behavior, and do not
  change timer clocks, PIC latching/offered-request semantics or save-state formats.
- **Verification:** 6,144 generated mask selections, A/B timers in 8214 and 8259
  modes, empty/pending unmask, unchanged gate, re-mask and native setter controls;
  guest OUT/IN under active traps; SAV restoration with opposing SR/VA masks.
  Restoring VA-only selection fails with `M144A_N80_FM_MASK_SELECTION`; removing
  the port-33 transition notification fails with `M144A_N80_FM_UNMASK_PENDING`.
  Both mutations are reverted; native build and nine focused CTests pass,
  including sound-generation/capture checks. These are source-model contracts,
  not hardware-timing or media-execution claims.
- **Task/evidence:** [M144a FM interrupt-mask checkpoint](../agents/tasks/M144a_x88000_compat_review.md#n80sr-fm-interrupt-mask-checkpoint).
- **Fix commit:** [bbf991e3566c77189ccc028e09644209e82e1c36](https://github.com/nakatamaho/vaeg/commit/bbf991e3566c77189ccc028e09644209e82e1c36).

### M144a — N80 automatic startup reads VA BASIC-switch bits

- **Symptom/scope:** generated mkII/SR input cases returned the VA backup byte's
  low mode bits rather than the N80/SR choice used by automatic startup. Guest
  IN 30h also remained on the VA trap path when input trapping was enabled.
- **Demonstrated root cause:** `memctrlva_i030` returned B1FC2h unconditionally,
  and the independent N80 direct-input list omitted port 30h. The existing
  handoff selected SR ROM for model 2 with a complete SR input, but that alone
  did not supply matching startup-switch bits.
- **Correction:** in mkII/SR compatible mode, derive bits 0/1 from that same
  automatic N80/SR policy using X88000's non-N/non-SR readback convention, preserving
  the upper bits and backing byte. Add only IN 30h to N80 direct routing.
  Native, PC-8801 and base-PC-8001 behavior, OUT 30h and state formats are unchanged.
- **Verification:** 1,024 input combinations and native/other/base controls;
  1,476 instruction/trap/model cases; guest startup-bit stability across live
  ROM switches. The readback fixture now enables input as well as output traps;
  its earlier output-only setting was not proof of input interception behavior.
  Separate bit/route negatives fail with `M144A_N80_BOOT_SWITCH_BITS` and
  `M144A_N80_MODE_READ_ROUTE`. Mutations are reverted; native build and seven
  focused CTests pass. This is model-contract verification, not hardware or
  disk-boot qualification, and does not implement an explicit BASIC-mode selector.
- **Task/evidence:** [M144a automatic startup-switch input](../agents/tasks/M144a_x88000_compat_review.md#automatic-n80-startup-switch-input-checkpoint).
- **Fix commit:** [a5a59c205e47d5838cb9de45e0610f45c0072678](https://github.com/nakatamaho/vaeg/commit/a5a59c205e47d5838cb9de45e0610f45c0072678).

### M144a — PCG BCD zero reload uses the binary divisor

- **Symptom/scope:** a mode-3 PCG counter programmed with BCD reload 0000h used
  divisor 65,536 instead of the four-digit BCD modulus 10,000. The shared PCG
  frequency query returned 60 rather than 399 Hz at the existing model clock;
  the same decoder supplied the PCM generator. All three PCG channels are affected.
- **Demonstrated root cause:** after BCD digit conversion, the count helper
  unconditionally replaced zero with the binary modulus. The zero exception
  therefore discarded the selected counting representation.
- **Correction:** choose the zero modulus by the BCD flag. Leave the input
  clock, binary zero, nonzero decoding, mute policy and serialized state unchanged.
- **Verification:** 60,003 frequency cases plus three-channel PCM equality
  against binary 10,000 after equal gate resets. Independent integer-phase sign
  checks guard against equal but wrong PCM periods. Separate one-change negatives
  fail with `M144A_PCG_COUNT_ENCODING`, `M144A_PCG_BCD_ZERO_PCM` and
  `M144A_PCG_PCM_PERIOD`. Mutations are reverted; native build and seven focused
  CTests pass. Physical clock/analog output and save/replay phase are unqualified.
- **Task/evidence:** [M144a BCD zero-reload contract](../agents/tasks/M144a_x88000_compat_review.md#pcg-bcd-zero-reload-interpretation).
- **Fix commit:** [a6e6bf50ef0ecb68302132d39f5cebea0e30864b](https://github.com/nakatamaho/vaeg/commit/a6e6bf50ef0ecb68302132d39f5cebea0e30864b).

### M144a — malformed PCG state selectors accepted before load

- **Symptom/scope:** a correctly sized PCG state payload could contain bank
  selectors outside the two-bank array. Accepting these values risks out-of-bounds
  glyph reads or programming writes after loading. The shared PCG state section
  is affected, not just one machine selection; no crash is claimed as reproduced.
- **Demonstrated root cause:** preflight checked only version and payload size
  for the binary PCG section. Its selector values later serve directly as array
  indices. A generated fixture with selector 2 was accepted before the fix.
- **Correction:** validate bank selectors and bounded flag/mode fields in a pure
  helper, invoked by preflight before machine reset/state application. Report
  `M144A_PCG_STATE`. Keep raw RAM/address/data/counter bits unrestricted and do
  not change the section version, structure or optional-section handling.
- **Verification:** 10,240 field-domain classifications and 80 single-byte SAV
  negatives across both N80 profiles. Rejection checks include unchanged live
  CPU IP, PCG state, banking and a RAM sample. Bypassing only the preflight call
  fails with `M144A_PCG_STATE_GUARD`; the mutation is reverted. Native build and
  seven focused CTests pass. This is not audio-phase or whole-machine acceptance.
- **Task/evidence:** [M144a PCG state-domain contract](../agents/tasks/M144a_x88000_compat_review.md#pcg-state-domain-preflight).
- **Fix commit:** [b325e7f6b17fae2d68aa2d02b0ada10ef6f4e85d](https://github.com/nakatamaho/vaeg/commit/b325e7f6b17fae2d68aa2d02b0ada10ef6f4e85d).

### M144a — PCG configuration re-enable leaves blank text asleep

- **Symptom/scope:** disabling and re-enabling PCG through configuration could
  leave programmable blank-code glyphs invisible in an otherwise blank text-only
  frame. The renderer/controller path is shared; explicit fixture coverage is
  mkII/SR, both text widths and both graphics-enable settings.
- **Demonstrated root cause:** the menu assigned `np2cfg.pcg_enable` directly.
  Its redraw call did not invalidate the blank-frame sleep decision, and the
  port 03h notification was not involved in this configuration-only transition.
- **Correction:** route the menu through `pcg88_set_enabled()`, which notifies
  text refresh on an option change without resetting RAM, selection or timer
  registers. Existing configuration-save and redraw requests are retained.
- **Verification:** the expanded 144-frame-start fixture checks option off/on,
  unchanged controller state and continuation of a pending counter-byte load.
  Single-mutation negatives reject missing refresh and unintended reset with
  `M144A_N80_PCG_CONFIG_REFRESH` and `M144A_N80_PCG_CONFIG_PRESERVATION`.
  Native build and seven focused CTests pass. Actual menu-click/presenter
  automation, audio-phase continuity and hardware timing are not qualified.
- **Task/evidence:** [M144a configuration-toggle contract](../agents/tasks/M144a_x88000_compat_review.md#pcg-configuration-toggle-refresh).
- **Fix commit:** [f96fb6e1dfc19cdc9b6cb4910fcc5d631a2cea6e](https://github.com/nakatamaho/vaeg/commit/f96fb6e1dfc19cdc9b6cb4910fcc5d631a2cea6e).

### M144a — programmable blank glyphs omitted or not refreshed

- **Symptom/scope:** the uPD3301-emulated text path omitted PCG glyphs at codes
  00h and 20h on a transparent background. In text-only operation, switching
  PCG display off and then on could also leave the character row blank.
  The path is shared with other PC-88-compatible models; the expanded fixture
  explicitly covers the mkII/SR model variants.
- **Demonstrated root causes:** the blank-code fast path preceded PCG lookup,
  even when the selected programmable glyph contained nonzero rows. Separately,
  display/bank changes in port 03h did not notify text refresh, so the renderer's
  blank-frame sleep decision could survive re-enabling programmable display.
- **Correction:** qualify the blank shortcut with absence of a selected PCG
  glyph. Notify text refresh when the displayed-bank or display-enable fields
  change; leave write-bank-only updates and character-row caching unchanged.
- **Verification:** 196,608 composition cases include codes 80h, 00h and 20h.
  Another fixture checks 112 frame starts, including zero-to-nonzero rewrites,
  inactive-bank writes and display off/on. Independent single-mutation negatives
  fail with `M144A_N80_PCG_LOW_CODES` and `M144A_N80_PCG_LIVE_FRAME` respectively.
  The native build and seven focused CTest checks pass. Hardware sampling-cycle,
  audio-phase and whole-machine acceptance are not inferred.
- **Task/evidence:** [M144a programmable blank glyph contract](../agents/tasks/M144a_x88000_compat_review.md#programmable-blank-glyphs-and-frame-refresh).
- **Fix commit:** [06e75085bb3c0483b005029681ac3044f111c322](https://github.com/nakatamaho/vaeg/commit/06e75085bb3c0483b005029681ac3044f111c322).

### M144a — N80 PCG writes intercepted by the VA bridge

- **Symptom/scope:** with an overlapping VA compatible-I/O trap, an enabled
  mkII/SR PCG write could leave the independent main CPU for the native trap
  vector before reaching the controller. This is a bounded N80 routing-contract
  correction; broader compatibility and human-gate acceptance remain pending.
- **Demonstrated root cause:** `N80DirectIO` admitted memory and digital-video
  controls but not PCG ports. The compatible instruction precheck consequently
  took the inherited VA trap before executing the PCG OUT. The RAM instruction
  fixture stopped in native mode after its first LD/OUT pair instead of reaching
  its pending-write checkpoint.
- **Correction:** admit writes to 00h–03h and 0Ch–0Fh only for enabled PCG on the
  independent mkII/SR main CPU in 88 mode. Preserve reads, disabled PCG,
  neighbouring ports and other role/mode routing.
- **Verification:** 1,440 instruction/trap/configuration cases check immediate,
  ED and block I/O. A guard-removal mutation fails specifically with
  `M144A_N80_PCG_GUEST_ROUTE`. The guest program's PCG write, CPU progress,
  state-file restoration and continuation pass on both model profiles; the
  native build and seven focused CTest checks pass. No audio-phase or
  frame-boundary timing qualification is inferred.
- **Task/evidence:** [M144a guest PCG contract](../agents/tasks/M144a_x88000_compat_review.md#guest-pcg-io-and-state-continuation).
- **Fix commit:** [fdc34a969870ae9ebe452a4dbf8e4fb22e3ba334](https://github.com/nakatamaho/vaeg/commit/fdc34a969870ae9ebe452a4dbf8e4fb22e3ba334).

### M144a — compatible GVAM selection and unmask request transitions

- **Scope/status:** implementation candidate, human gate pending. This corrects
  the maintainer-requested compatible-port contract, not a demonstrated cause
  of the deferred demo scene-transition artifact or a new physical-VA finding.
- **Symptom/root cause:** changing GVAM retained the previously selected
  independent VRAM plane; the 32h handler only assigned the GVAM latch.
  E6h prohibited-to-permitted transitions retained unacknowledged request
  latches because the mask handler only assigned the mask and scheduled the
  timer. Both differ from the pinned X88000 1.5.3 contract.
- **Correction:** either GVAM edge in 88 mode resets independent selection
  to main RAM; same-value writes and native-mode latch behavior are unchanged.
  E6h clears only newly permitted source latches, preserving unrelated sources
  and already offered CPU vector transactions, then updates the controller output.
- **Verification:** native Debug build and `vaeg_romless_tests` pass; 32 GVAM
  combinations and 256 E6h transition/pending combinations exercise production
  I/O handlers. Existing interrupt delivery and state tests pass. Tests were not
  yet mutation-checked; broader model/runtime validation remains pending.
- **Task/evidence:** [M144a implementation checkpoint](../agents/tasks/M144a_x88000_compat_review.md#initial-port-implementation-checkpoint).
  Candidate correction: [8393f1823dfec5bd562208818d7ae1929b5eb8e4](https://github.com/nakatamaho/vaeg/commit/8393f1823dfec5bd562208818d7ae1929b5eb8e4)
  (local commit; publication blocked by authentication).


### M142 — BMS snapshot RAM is skipped when the reader starts with BMS disabled

- **Symptom/scope:** the historical native load reaches the guest PC and exits
  0, but an enabled snapshot loaded with BMS-OFF startup loses all 16 MiB of
  bank RAM; re-save omits BMSMEM while BMSIO still declares the enabled device.
- **Demonstrated cause:** reset allocates from reader preferences before loading
  BMSMEM; that loader silently skips a NULL buffer, then later raw BMSIO restore
  does not reconcile allocation. Reverting the absent-board default is not a fix.
- **Correction:** mandatory explicit BMSSTATE v1 restores saved device/allocation
  and complete RAM together, validates metadata and supported ports, then binds
  the saved device. The user's next-reset preference remains separate. The new
  container deliberately rejects old SAV files, as authorized by the maintainer.
- **Verification:** seven production-path bank/configuration transitions and 11
  exact-code rejection guards pass. Fresh-process enabled snapshots loaded with
  reader OFF, smaller size or opposite port preserve all marked RAM and re-save
  bytes; saved OFF into reader ON also passes guest continuation and restoration.
  Native tests close this defect; Windows/Linux runtime is not inferred.
- **Evidence/task:** [historical reproduction and corrected evidence](../agents/reports/m142_save_portability_audit.md#authorized-restoration-correction-and-verification),
  [M142](../agents/tasks/M142_runtime_portability.md).
- **Fixing commits:** [714f6084bb0b23ffbd15d946b1d2650521800426](https://github.com/nakatamaho/vaeg/commit/714f6084bb0b23ffbd15d946b1d2650521800426),
  [098e9568906338a418180b14fe6b1a3ebba9897d](https://github.com/nakatamaho/vaeg/commit/098e9568906338a418180b14fe6b1a3ebba9897d).

### M142 — missing or wrong saved media and incomplete HDD-slot restoration

- **Symptom/scope:** a missing FDD can yield CPU/video continuation with exit 0
  and an empty restored drive. Timestamp/basename records cannot establish disk
  content identity; four-of-seven SCSI serialization and ignored empty HDD slots
  also lose saved or retain stale mounts. Mount failures were not all consumed.
- **Demonstrated cause:** old DISK records lack size/content hashes, missing media
  is only a warning, resolution context can be discarded before restore, the
  SCSI loop stops early, and empty HDD records do not detach old devices.
- **Correction:** DISK v2 binds all 13 slots by full size/SHA-256 and explicit
  protection/image flags. Flush dirty D88 data before identification, validate
  all candidates before mount changes, check mount results and detach all empty
  HDD slots. Missing/ambiguous/changed media and invalid selections are failures.
  External media is not embedded or rolled back by SAV loading.
- **Verification:** metadata/real-byte negatives, foreign remap, multi-image and
  protection checks, SASI/all seven SCSI IDs and nine empty HDD detachments pass.
  Fresh-process controls restore actual local media; single mutations reject
  exactly M142_DISK_MISSING and M142_DISK_IDENTITY instead of claiming success.
- **Evidence/task:** [current contract and native verification](../agents/reports/m142_save_portability_audit.md#authorized-restoration-correction-and-verification),
  [M142](../agents/tasks/M142_runtime_portability.md).
- **Fixing commit:** [540b9800074639acf1d8c396c33be3c32da9b1de](https://github.com/nakatamaho/vaeg/commit/540b9800074639acf1d8c396c33be3c32da9b1de).

### M142 — GUI and debug callers ignored actual state-load failures

- **Symptom/scope:** a passed preliminary check could be followed by a failed
  restore while GUI callers still displayed success; debug loads also accepted
  media warnings or silently retried a HOSTFAT override.
- **Demonstrated cause:** actual loader results were discarded or every
  non-fatal warning treated as successful restoration, independently of what
  required machine/media state had actually been restored.
- **Correction:** checked load APIs return actual errors to GUI/debug callers;
  only exact success updates the success path. Explicit HOSTFAT override remains
  separate and cannot bypass required disk validation. Unsupported, duplicate,
  missing required and malformed container sections are rejected.
- **Verification:** five exact GUI-controller result mutations pass after their
  passing controls; actual worker negatives return the expected codes and no
  restored output. This is headless/controller coverage, not window inspection.
- **Evidence/task:** [load-result contract](../agents/reports/m142_save_portability_audit.md#authorized-restoration-correction-and-verification),
  [M142](../agents/tasks/M142_runtime_portability.md).
- **Fixing commit:** [b8bbe14c0edf358f2dfe4b727898f1fee4beb84b](https://github.com/nakatamaho/vaeg/commit/b8bbe14c0edf358f2dfe4b727898f1fee4beb84b).

### M142 — read-only state/media input helper opened writable streams

- **Symptom/scope:** file_open_rb allowed writes and required update permissions
  for nominally read-only state/media/ROM consumers.
- **Demonstrated cause:** the shared SDL helper used rb+ rather than rb.
- **Correction:** use a genuine read-only rb stream.
- **Verification:** after its passing fixture, the probe detects the forbidden
  successful write before correction with M142_STATE_READ_ONLY (CTest exit 8).
  After correction the write is refused and the probe passes; original input
  bytes remain unchanged.
- **Evidence/task:** [before/after read-only probe](../agents/reports/m142_save_portability_audit.md#authorized-restoration-correction-and-verification),
  [M142](../agents/tasks/M142_runtime_portability.md).
- **Fixing commit:** [1cf19a8ad21f13aab22caa91872be9f8b531c946](https://github.com/nakatamaho/vaeg/commit/1cf19a8ad21f13aab22caa91872be9f8b531c946).

### M142 — failed save or quick undo could discard an existing snapshot

- **Symptom/scope:** a failed replacement could truncate/delete the prior SAV;
  quick load/undo could proceed despite missing protection or discard a held
  snapshot after failed restoration.
- **Demonstrated cause:** direct destination creation precedes serialization,
  close errors are ignored, GUI cleanup deletes the destination on failure,
  and undo callers do not consistently gate later steps on successful save/load.
- **Correction:** exclusive sibling temporary creation, checked serialization
  and close, then atomic replacement. Preserve old destination on failure;
  refuse unprotected quick load and retain both snapshots after failed undo.
- **Verification:** failed save preserves a prior SAV byte-for-byte, exclusive
  collision data survives, and rename-to-directory rejects with
  M142_STATE_COMMIT without removing the directory. Actual window interaction,
  every late load rollback and power-loss durability are not claimed.
- **Evidence/task:** [snapshot-protection checks](../agents/reports/m142_save_portability_audit.md#authorized-restoration-correction-and-verification),
  [M142](../agents/tasks/M142_runtime_portability.md).
- **Fixing commit:** [108b30aacba6b07387685a18d4bc07414ca34332](https://github.com/nakatamaho/vaeg/commit/108b30aacba6b07387685a18d4bc07414ca34332).

### M142 — utility media autoloaded a bank RAM disk without a BMS board

- **Symptom/scope:** newly generated utility FDD and VA2 SASI boot to Ready,
  but with BMS uninstalled the tested VA2 profile turns `DIR` input into only
  `R`. The default-off M142 machine settings exposed the unsafe media policy.
- **Demonstrated cause:** generated CONFIG.SYS unconditionally loads the
  BMS-dependent RDBMS RAM disk. Enabling BMS fixes the same image; removing
  only that directive also restores the directory/prompt with BMS absent,
  with every other stored file unchanged. Longer waits, held keys, EMS and
  disabling MSE do not fix the control. No internal RDBMS corruption address
  or CPU/keyboard timing cause is inferred.
- **Correction/verification:** do not autoload RDBMS in either default media
  configuration. Keep its driver/manual unchanged, document explicit opt-in
  after BMS installation, and preserve ordinary main RAM when BMS is absent.
  The controlled live mutation passes; two focused producer tests cover the
  FDD policy and eight SASI configurations. Fresh pushed-source FDD/both SASI
  generation and four VA/VA2 default-off directory/Ready boot contracts pass.
  Recursive readback confirms CONFIG.SYS is the only changed file payload;
  CPU/input implementations and all driver binaries are unchanged.
- **Evidence/task:** [utility regression](../agents/reports/m142_utility_media_regression.md),
  [M142 media correction](../agents/tasks/M142_runtime_portability.md#utility-media-rdbms-load-policy-correction).
- **Fixing commit:** [826eb848b37720aa6de1c89b1b40e56f296c1179](https://github.com/nakatamaho/vaeg/commit/826eb848b37720aa6de1c89b1b40e56f296c1179).

### M142 — state QA rejected valid disabled-expansion saves

- **Symptom/scope:** actual native state continuations passed, but the new local
  QA rejected their expansion/configuration/size evidence. This was a validator
  defect, not a serializer or guest-state failure.
- **Demonstrated cause:** the validator assumed zero-payload sections existed,
  absent INI keys were always written on exit, and enabled/disabled sizes
  differed only by RAM bytes. The writer omits empty sections, an unchanged
  config need not be rewritten, and enabled sections add two 16-byte headers.
- **Correction/verification:** validate absent payloads as zero, distinguish
  effective absent defaults from required explicit keys, and include headers.
  Ten passing-fixture single-mutation content negatives pass; three actual
  save/load continuations and three process restarts pass by rechecking the
  retained worker/output identities. Two live save-guard negatives preserve
  the existing file. Earlier validation failures remain recorded, not relabeled.
- **Evidence/task:** [M142 gate preparation](../agents/reports/m142_gate_preparation.md),
  [M142 task](../agents/tasks/M142_runtime_portability.md).
- **Fixing commit:** [ea62eda1eb2d1d3abed11f72af2e5e7899868652](https://github.com/nakatamaho/vaeg/commit/ea62eda1eb2d1d3abed11f72af2e5e7899868652).

### M142 — roadmap bank label misread as a gate identifier

- **Symptom/scope:** full CTest milestone discovery rejected the M142 roadmap
  row with `gate ID mismatch`; separate selftest/audit commands had not exercised
  discovery. The canonical gate validator itself was correct.
- **Demonstrated cause/correction:** the status used `G1/long-blank` as a GVRAM
  bank label, also lexically a gate ID. Use unambiguous `GVRAM/long-blank`; do
  not weaken validation or change historical gates. Complete discovery and
  the affected CTest pass after correction.
- **Evidence/task:** [M142 recovery](../agents/reports/m142_gate_preparation.md#full-local-ctest-and-focused-recovery).
- **Fixing commit:** [f8b570127a9d7656bd19fda6c21f8d50b788a0c4](https://github.com/nakatamaho/vaeg/commit/f8b570127a9d7656bd19fda6c21f8d50b788a0c4).

### M142 — complete selftest runners lacked shared scratch exclusion

- **Symptom/scope:** parallel CTest launched trace-equivalence full selftests
  alongside the romless worker, which failed in dropmedia. The exact failing
  archive assertion is not logged; no guest archive defect is claimed.
- **Demonstrated hazard:** the trace test omitted the resource lock already
  shared by the other two complete-selftest entries. Their dropmedia tests
  create/remove the same temporary directory, so overlapping workers can
  delete each other's scratch. This is a test-scheduling/data-integrity risk.
- **Correction/verification:** put trace equivalence under the existing lock.
  All three full-selftest CTest entries now run serially; the four affected
  tests pass with `-j4`. Worker digest remains unchanged. This protects this
  CTest suite, not independently launched external selftests.
- **Evidence/task:** [M142 recovery](../agents/reports/m142_gate_preparation.md#full-local-ctest-and-focused-recovery).
- **Fixing commit:** [cb64067b520c1a3535c24122156afb858489868e](https://github.com/nakatamaho/vaeg/commit/cb64067b520c1a3535c24122156afb858489868e).

### M140 — all-tools prototype exhausted space on the second history log

- **Symptom/scope:** an internal all-tools history disk completed both FDC
  programs but saving the second history log reported `M139_LOG_WRITE_FAILED`.
  The loader closed the partial file and returned to CP/M; the content validator
  rejected the incomplete persisted log. This prototype was not handed off.
- **Demonstrated cause:** bundling the three legacy FDC COMs/help, two new COMs,
  license and original CP/M files left too few allocation blocks for both new
  logs. Each program passed alone; the second same-disk log stopped at 10240
  bytes. Complete computation/recovery was visible separately from failed save.
- **Correction:** separate legacy/history suites, preserve original files and
  reserve block-rounded maximum log sizes plus directory entries before image
  output. The final history disk has 55296 free bytes with 24576 reserved.
  No loader, CPU semantics or log-length bounds are weakened.
- **Verification:** 35 unit tests and two focused CTest pass, including isolated
  block/directory/budget negatives. Final ROM-backed software checks run both
  programs in one boot, persist two complete 512-record logs, preserve original
  files and return a healthy DIR/prompt. The first log also survives a separate
  restarted-worker sequence. Initial prototype failure and artifacts remain
  outside Git; the default legacy D88 remains byte-identical.
- **Evidence/task:** [M140 history-disk record](../agents/tasks/M140_fdc_upd780_conformance.md#history-controlled-follow-up-disk-r2).
- **Fixing commit:**
  [1560faac6d1f2689c86614d3b6c26f76ea1388b0](https://github.com/nakatamaho/vaeg/commit/1560faac6d1f2689c86614d3b6c26f76ea1388b0).

### M140 — returned 2D diagnostic captures rejected by the result reader

- **Symptom/scope:** a returned physical FDC result image failed intake with
  `M139_D88_TRACKS` before CP/M log extraction; this was a tooling limitation,
  not a guest disk corruption or CPU failure.
- **Demonstrated cause:** the image uses the 2D double-step track-table layout
  `4*C+H` while sector C/H remain logical. The reader reused the writable
  builder's contiguous `2*C+H` assumption. Header-only normalization permits
  the same exact sector bytes to pass the existing strict geometry checks.
- **Correction:** accept only the enumerated 2D double-step layout on readback,
  validate geometry/bounds/order and normal sector status, and normalize a
  header copy in memory. Keep original captures and writable-builder rules
  unchanged; reject other layouts rather than adding a bypass.
- **Verification:** 24/24 unit and 2/2 focused CTest PASS, with passing-fixture
  single-mutation track/media/sector/status negatives and exact stable codes.
  The returned media yields complete three-program logs, unchanged original
  files/programs/system sectors and 67/67 mapped-host full-ZEX CRC matches.
  Original failure and subsequent normalized/production reports are retained.
- **Evidence/task:** [M140 analysis](../agents/reports/m140_fdc_va_observations.md),
  [M140 task](../agents/tasks/M140_fdc_upd780_conformance.md).
- **Fixing commit:**
  [26108cb2c3701b8511ba8a76064cb1db187bf74d](https://github.com/nakatamaho/vaeg/commit/26108cb2c3701b8511ba8a76064cb1db187bf74d).

### M138 — Matroska fixture cleanup aborted on Windows

- **Symptom/scope:** native Windows recording tests aborted at directory
  cleanup after successfully writing, finalizing and decoding the Unicode-path
  Matroska fixture. This did not demonstrate a recording writer defect.
- **Demonstrated cause:** test `ifstream` objects remained open across
  `remove_all`; Windows disallows deleting those open files. The original
  [failed fixture run](https://github.com/nakatamaho/vaeg/actions/runs/40197355081)
  identifies the cleanup assertion. Three reader lifetimes have this pattern.
- **Correction:** scope all three readers before cleanup; retain every
  writing, decoding, ownership, collision, cancellation and fault assertion.
  Application source and the release tag remain unchanged. Supply the complete
  corrected BSD-licensed testcase with corresponding-source materials rather
  than weakening the runtime archive's patch-artifact policy.
- **Verification:** focused local Matroska rebuild/CTest passes. Both subsequent
  native Windows builds pass all 139 runnable tests (five SKIP), including
  the complete Matroska fixture; the
  [final release run](https://github.com/nakatamaho/vaeg/actions/runs/40202401194)
  also passes packaging and publication. See the
  [M138 result](../agents/tasks/M138_release_20261025.md#published-result).
- **Milestone/commit:** M138,
  [9835507bede6802dd859ce96958130f6ca241cef](https://github.com/nakatamaho/vaeg/commit/9835507bede6802dd859ce96958130f6ca241cef).

### M138 — GCC 16 release build selected a newer filesystem API

- **Symptom/scope:** the native MinGW recording-enabled Windows release
  stopped while compiling `recording_mp4.cpp`; the completed static
  C++17 cross-build and Linux package were unaffected.
- **Demonstrated cause:** the
  [failed native job](https://github.com/nakatamaho/vaeg/actions/runs/40194230125/job/121173794828)
  invokes GCC 16.2 without a dialect flag. Its newer default gives
  `filesystem::u8string()` a `basic_string<char8_t>` result, incompatible
  with the C++17 recording code's `std::string` API. A C++17 feature floor
  did not constrain newer compiler defaults. A local isolated expression
  passes in C++17 and fails with the same type mismatch in C++20.
- **Correction:** explicitly require C++17 in public presets and release
  configure commands. Build the failed desktop packages from the unchanged
  release tag with explicit dialect/shell prerequisites, retaining the
  successful Linux package. The source and supplied rebuild instructions
  remain available; recording is not disabled as a workaround.
- **Verification:** 28 final release-contract tests, 21 local-codec policy
  tests, eight static SDK resolver tests, workflow parsers, shell syntax and
  actual source/draft/reuse preflight pass. The tagged clean static C++17
  cross-build and final native Windows build pass; native CTest has 139 PASS,
  five SKIP and zero final failures. The
  [published result](../agents/tasks/M138_release_20261025.md#published-result)
  preserves earlier failures and exact worker/package identities.
- **Milestone/commit:** M138,
  [443a3d80751855d1ae85a88a8cd8a114458915e2](https://github.com/nakatamaho/vaeg/commit/443a3d80751855d1ae85a88a8cd8a114458915e2).

### M138 — macOS release recording SDK stopped under system Bash

- **Symptom/scope:** the recording-enabled macOS release job stopped before
  application configuration; Linux succeeded and the release remained a draft.
- **Demonstrated cause:** the runner's system Bash 3.2 treats expansion of the
  SDK helper's empty `platform_args` array as unbound under `set -u`. The
  [original job log](https://github.com/nakatamaho/vaeg/actions/runs/40194230125/job/121173794820)
  identifies that exact expression. The expression fails locally with Bash
  3.2 and succeeds with Bash 5, which built the local native SDK.
- **Correction:** install and explicitly invoke Homebrew Bash for macOS SDK
  creation. The scoped desktop follow-up builds the failed targets from the
  unchanged release tag, requires original same-source Linux success and
  desktop failure evidence, and documents the shell prerequisite in the
  package. The tag and successful Linux binary are not moved or rebuilt.
- **Verification:** final local content/negative tests and workflow syntax
  checks pass. The corrected macOS hosted job succeeds with 141 CTest PASS,
  11 SKIP and zero failures, and its audited package is published/reused by
  digest, not rebuilt. See the
  [M138 result](../agents/tasks/M138_release_20261025.md#published-result)
  for the original failure, completed jobs and artifact identity; no physical
  GPU or display acceptance is inferred.
- **Milestone/commit:** M138,
  [f1a0d76fe7be5da6a68b2baee9924ae6c34b6b92](https://github.com/nakatamaho/vaeg/commit/f1a0d76fe7be5da6a68b2baee9924ae6c34b6b92).

### M133 — Hidden text blacked out text-merged monochrome graphics

- **Symptom/scope:** V1/V2 multiplane 1-bit/pixel graphics disappeared when
  the guest hid text; PR #56 reports this in a demonstration's fishing scene.
- **Demonstrated cause:** `maketextva_raster()` cleared `textcolorraster`
  together with the character raster for `148h` bit 7, although
  `scrndrawva_compose_raster()` uses that colour raster for graphics dots
  when `videova_textmerge()` is true.
- **Correction:** in text-merged graphics mode, generate the attribute-colour
  raster even with text hidden, then zero only the character raster. Preserve
  full blanking for non-merged modes and TSP display-stop.
- **Verification:** static producer/consumer review, successful ten-job
  candidate CI and clean static recording/OS-MP4-enabled MinGW build;
  explicit maintainer human acceptance of that Windows handoff. New raster
  tests and task-specific demo/media regeneration were not run; see the
  [M133 gate and coverage record](../agents/tasks/M133_hidden_text_graphics_colour.md).
- **Milestone/commit:** M133, [PR #56](https://github.com/nakatamaho/vaeg/pull/56),
  [bcfb11aa74b7856c10e9ce8868897673cde7dfc3](https://github.com/nakatamaho/vaeg/commit/bcfb11aa74b7856c10e9ce8868897673cde7dfc3).

### M132 — Installer test doubles failed on native Windows Python

- **Symptom/scope:** the Windows installer unit tests cannot discover their fake
  LHA executables and lose renamed case-alias fixtures. Production extraction
  is not demonstrated defective by these fixture failures.
- **Demonstrated cause:** extensionless POSIX shell scripts depend on executable
  lookup/shebang behavior absent from native Windows Python. Separately, the
  globally mocked `os.walk` returns the fixture-root file list for staging-dir
  cleanup too, letting Windows cleanup delete the renamed fixture.
- **Correction:** execute real strict-syntax Python fixture children through a
  test-only adapter; scope mocked traversal to the intended root and delegate
  other paths. Keep actual filesystem output and collision/inode checks.
- **Verification:** exact hosted log retrieved; 32 tests pass on macOS and Linux.
  A wrong-dialect single mutation requires exact `ARCHIVE_FORMAT`; a controlled
  broad-walk mutation is rejected by the outside-root traversal guard. The
  [native Windows follow-up](https://github.com/nakatamaho/vaeg/actions/runs/40172060736)
  now passes the installer and complete platform checks. Scope is recorded in the
  [M132 task](../agents/tasks/M132_hs_clock_status.md#hosted-windows-follow-up--test-doubles-only).
- **Milestone/commit:** M132,
  [068ccf1786290c00d9d34e71fe03ef9edcac66c0](https://github.com/nakatamaho/vaeg/commit/068ccf1786290c00d9d34e71fe03ef9edcac66c0).

### M132 — H/S selftest bound ports through a freed I/O table

- **Symptom/scope:** the hosted sanitizer profile aborts the H/S identification
  selftest, also failing trace-equivalence and compiled checks that invoke the
  same complete selftest. This is a test-fixture lifetime defect, not a
  demonstrated normal-emulation use-after-free.
- **Demonstrated cause:** the preceding ROM-port test calls `pccore_term`, which
  frees the I/O table. `test_88speed_identification` subsequently calls
  `systemportva_bind` without creating/building a new table; `getextiofunc`
  dereferences the freed map. The hosted allocation/free/access stacks and a
  local sanitizer reproduction establish this chain.
- **Correction:** give the H/S fixture its own balanced I/O create/build/destroy
  lifecycle. No production I/O/core paths or normal emulation behavior change.
- **Verification:** original [hosted sanitizer failure](https://github.com/nakatamaho/vaeg/actions/runs/40169935661)
  retrieved before retry; local original fixture fails with the same ASan
  heap-use-after-free. Corrected trace-equivalence, ROMless and compiled checks
  pass 3/3 under ASan/UBSan, 303.24 seconds. The
  [hosted follow-up](https://github.com/nakatamaho/vaeg/actions/runs/40172060736)
  passes the full sanitizer and Windows compatibility jobs, including those
  three checks. Details are recorded in the [M132 task evidence](../agents/tasks/M132_hs_clock_status.md#hosted-sanitizer-follow-up--test-fixture-only).
- **Milestone/commit:** M132,
  [303328982c9c741c1fe65cbe4f0b49f746500945](https://github.com/nakatamaho/vaeg/commit/303328982c9c741c1fe65cbe4f0b49f746500945).

### M132 — S-mode paste dropped characters after the H/S timing correction

- **Symptom/scope:** VA2/V1S paste turns CLEAR into LEAR, loses other characters
  and can merge BASIC lines. VA2/V1H accepts the same benchmark.
- **Demonstrated cause:** paste used the same two-guest-frame interval in H and
  S even though the compatible BASIC scan now executes more slowly in S.
  No Wait tests could mask the short interval because the separate 20 ms host
  floor let many guest frames elapse. A controlled frame-driven clock with the
  same full multiline queue reproduces the missing C, corrupt lines and LIST
  under two-frame S pacing; four-frame S pacing removes them without changing
  CPU, matrix or BASIC behavior. H remains unchanged in the same fixture.
- **Correction:** select four frames in live/restored 88 S and two in H/native;
  do not use a pending boot preference to slow native V3 paste. Retain the
  separate host-time floor, release/cancel behavior and all CPU timing.
- **Verification:** controlled full-queue VA2/V1H/S red/green captures and
  production four-case live-input/queue-boundary tests. The original constant
  interval fails exactly `M132_PASTE_SPEED_POLICY`; corrected focused tests
  pass. After removing the private driver, full CTest lists 141 tests,
  132 pass, nine unchanged skips and zero failures. After the refreshed Windows
  handoff, the maintainer reports VA2/V1S IN6Eh=FFh/SCORE=15303 and explicitly
  confirms the character loss is resolved (`解消しました。OK`). This is scoped
  paste-fix acceptance, not G132 passage. Extremely slow custom clocks and the
  exact desktop menu/shortcut path remain outside this proof.
- **Task/evidence:** [M132 paste regression](../agents/tasks/M132_hs_clock_status.md#s-mode-paste-regression-follow-up).
- **Fix commit:** [7fe3bebf](https://github.com/nakatamaho/vaeg/commit/7fe3bebf83cdd418b4c7154f99d929a61f648a80).

### M132 — CP/M media extraction rejected case-insensitive lookup aliases

- **Symptom/scope:** clean SASI utility-media generation aborted with
  `ARCHIVE_DUPLICATE` while restoring Lhasa's lower-case member names on a
  Linux bind mount backed by a case-insensitive host filesystem.
- **Demonstrated root cause:** the uppercase lookup existed but referred to
  the one lowercase directory entry and the same inode, not a second archive
  member. The collision guard treated existence as proof of a distinct entry.
  Independently, a direct case-only rename on that bind mount returned success
  without changing the stored directory-entry spelling.
- **Correction:** distinguish a lookup alias from separately enumerated entries
  and different inodes; both genuine collision classes still fail closed with
  `ARCHIVE_DUPLICATE`. Rename a true alias through a private intermediate
  sibling, avoiding the bind mount's no-op. Register the installer suite in CTest.
- **Verification:** the isolated passing-alias fixture fails on the old guard
  with `ARCHIVE_DUPLICATE`; a guard-only correction fails its stored-name assertion
  under modeled no-op renaming. The full correction passes all 31 installer
  cases and the focused CTest. Each collision negative first passes its alias
  baseline, mutates one property and checks the exact error code. The real
  bind-mount alias/no-op was also reproduced independently. All 31 cases pass
  on macOS and Linux. Clean-clone SASI generation then completes; both images
  boot alone on their intended models and accept DIR after the normal
  firmware-record initialization/reset, as recorded in the task.
- **Task/evidence:** [M132 media regression](../agents/tasks/M132_hs_clock_status.md#media-regression-portability-correction).
- **Fix commit:** [360eb71c](https://github.com/nakatamaho/vaeg/commit/360eb71c420e1e27b07adaa65a20b0d6516b9161).

### M132 — N-family execution showed the backend's V2 lamp

- **Symptom/scope:** N80-BASIC boot on PC-8001mkII shows a V2 lamp; N-family
  ROMs run through a VA2 compatibility route whose raw LED latch can remain V2.
- **Demonstrated cause:** frontend lamps directly exposed that raw latch,
  without classifying the live N-ROM selector. The internal N boot-route name
  also did not identify whether an N-family subtype was actually selected.
- **Correction:** one shared frontend classifier uses the live 88-mode N-ROM
  selection first, then valid one-hot mode lamps or running/system-mode inputs.
  All N-family classifications suppress V1/V2/V3 lamps; lock keys still use
  the compatible key matrix. Formal profile names and nominal clocks are
  shared with the status formatter. Ambiguous mkII/SR subtypes are explicitly
  `N/N80` or `N/N80/N80SR`, never inferred from ROM banner strings.
- **Verification:** profile/clock/format/N-lamp tests pass. Replacing only the
  effective lamp getter with the original raw-latch behavior makes that same
  passing fixture fail at the N-family lamp assertion; restoring the shared
  classifier removes the failure. Tests also reject a saved N boot preference
  as proof of active N-ROM selection. No full N80 graphics or runtime-subtype
  implementation is claimed.
- **Task/evidence:** [M132](../agents/tasks/M132_hs_clock_status.md),
  [mode/backlog contract](v1v2-hs-clock-status-plan.md).
- **Fix commit:** [677b57ca](https://github.com/nakatamaho/vaeg/commit/677b57ca4655d5db7a007049b784b0001b859111).

### M132 — S affected V3 BRKEM and rescaled native bus waits

- **Symptom/scope:** the imported PR #55 halves compatible instruction
  capacity even for V3 BRKEM code when a saved S preference is present.
  Its S factor also doubles native-clock memory/I/O waits a second time;
  CPU percentage/multiplier adjustments can likewise rescale those waits.
- **Demonstrated cause:** the PR bakes S into `pccore_compat_scale` without
  checking 88 mode. The adapter passes both compatible instruction cycles and
  already charged native elapsed waits through that same conversion.
- **Correction:** keep the PR's compatible clock API and baseline ratio, but
  apply the live H/S input only at compatible instruction accounting in 88
  mode. Route all four memory/I/O wait callbacks through a native-unit path.
  Restore-state latch values, not pending reset preferences, select H/S.
  Native V30, FDC, timer and SGP accounting are not changed.
- **Verification:** the isolation assertion fails on the imported proposal
  with `saved S selection slowed native V3 BRKEM code`. The corrected ROMless
  suite passes multiplier/percentage H/S matrices, V3 isolation, nominal
  clocks, native-wait identity and interleaved-wait fractional carry over
  30,000 instruction slices in each domain. The
  [real adapter probes](https://github.com/nakatamaho/vaeg/commit/13ebbb1a3272a9061f697adcd4a32797e124fddd)
  also execute ten NOP/IN/OUT instructions: H/S/S50/V3S NOP costs are
  40/80/160/40; IN and OUT are 130/240/460/130, retaining 20 native I/O clocks.
  Restoring only the old I/O wait route makes the passing fixture fail with
  130/260/520/130. These are emulator accounting checks, not physical
  instruction/ROM-trap calibration.
- **Task/evidence:** [M132](../agents/tasks/M132_hs_clock_status.md),
  [clock-domain contract](v1v2-hs-clock-status-plan.md).
- **Fix commit:** [576657dc](https://github.com/nakatamaho/vaeg/commit/576657dce046d9eb2d317caaf5c13e5a19098f1a).

### M132 — H/S identification retained a stale or first-boot speed

- **Symptom/scope:** PR #55's backup-bit synchronization alone leaves the
  original VA's effective IN6Eh source at S after H reset, or retains H after
  S reset. VA2 firmware can replace the H selection with its first-boot S
  default when no valid backup record was available.
- **Demonstrated cause:** `systemportva_reset()` ORed C1h into input latch A
  without assigning bit 5. Original-VA firmware does not perform VA2's OUT
  1C6h initialization. The former output handler independently copied bit 1
  of firmware data into that latch, including the first-boot default.
- **Correction:** reset explicitly assigns the selected H/S input on both
  models. Mode output still sets V1/V2, but the emulated H/S input remains
  menu-owned; the VA2 output also reconciles a now-valid BIOS record through
  PR #55's helper. Invalid records are not manufactured, unrelated bits and
  IN31h are preserved, and binding a restored state does not reapply a pending
  reset selection. A subsequent first-boot test also demonstrates that an
  original-VA record created by firmware after reset needs reconciliation:
  the first applicable 88 entry synchronizes that now-signature-bearing record
  using the live/restored input. V3 BRKEM does not consume or apply that step.
  This is the agreed emulator selection policy, not a new hardware measurement
  of writable port 1C6h semantics.
- **Verification:** the original PR integration fails the new matrix with
  `VA reset retained stale H/S or damaged unrelated input bits`. The corrected
  ROMless suite passes. The matrix covers both models, automatic/manual RAM,
  absent/valid/bad signatures, V1/V2, H→S→H, VA2 first-boot mode output,
  checksums, unrelated bits and restored-latch binding. Supplementary
  [guest BASIC checks](../agents/tasks/M132_hs_clock_status.md#rom-backed-basic-flag-checks)
  observe IN6Eh=7Fh/FFh for H/S and IN31h=F9h/79h for V1/V2 on both models;
  fast synthetic S typing requires spaced/held-key follow-ups. This does not
  establish physical timing or full ROMful first-boot/saved-state coverage.
- **Task/evidence:** [M132](../agents/tasks/M132_hs_clock_status.md),
  [selection contract](v1v2-hs-clock-status-plan.md).
- **Fix commits:** [6b12b849](https://github.com/nakatamaho/vaeg/commit/6b12b8494dadfea994ae95860636d02b66a02d54),
  [firmware-created first-boot record 46f6c75c](https://github.com/nakatamaho/vaeg/commit/46f6c75c20505e95fb74bdd3ed03e6d3b42f19b0).

### M131 — Graphics obscured by spurious main-RAM text

- **Symptom/scope:** private fixture `guest-start-01` boots, but Enter at
  Start produces severe bands and stray characters over the game display in
  V1/V2 H mode on both VA and VA2 models. The initial H-mode workaround
  leaves the same overlay visible in V2S on both models.
- **Demonstrated cause:** the M103h standard-speed text compatibility path in
  `maketextva_3301_row` selected main RAM whenever 88 mode and TMODE were set,
  without checking the standard-speed preference. The guest uses the RAM
  beneath fast TVRAM for game data. Independent GVRAM reconstruction shows an
  intact game image; the text renderer interprets unrelated RAM as characters
  and attributes and overlays it. Selecting the fast TVRAM source in H mode
  removes the corruption without changing CPU, VRAM writes or the guest disk.
- **Provisional correction (not approved for merge):**
  [e0be89d2](https://github.com/nakatamaho/vaeg/commit/e0be89d2133822514c188f81a2b6f7190b10bf04)
  restricts the main-RAM text source to the explicit S-mode extension
  (`np2cfg.v1v2_standard`), retaining the existing 88-mode, TMODE and
  text-window checks. H mode continues to display fast TVRAM; CPU banking and
  S-mode text behavior are unchanged. The shared source helper also fixes text
  copying from the displayed screen.
- **Verification:** the new H-mode selftest fails on the original helper and
  passes with the correction. It checks raster output and copied text for H
  and S with TMODE set, and prevents a saved S preference from changing V3
  sourcing. Existing TMODE-clear and memory-window tests still pass. macOS
  recording-ON build, selftest and CTest pass (140 listed, nine skipped);
  private scripted VA/VA2 runs show coherent gameplay after Start. Hardware
  behavior and the standard milestone human gate are not newly verified.
  Later manual review distinguishes CPU banking from display sourcing; the
  general H/S-qualified selector remains unproven, especially for V2S.
  The subsequent [X88000-alignment bf215b99](https://github.com/nakatamaho/vaeg/commit/bf215b998a616d07c9c909383c4160f5712f4597)
  replaces that provisional selector: V2 and
  V1H display fast text independently of TMODE; only V1S displays main RAM.
  One shared effective-mode policy also prevents CPU access to fast text in
  V1S and keeps the RAM-display sleep guard active independently of TMODE.
  The new V1/V2 × H/S × TMODE test fails on the provisional helper and passes
  with this follow-up; macOS selftest/CTest pass. The final worker's isolated
  eight-case matrix confirms coherent V1H/V2H/V2S gameplay on VA and VA2;
  V1S is explicitly rejected by the guest rather than entering gameplay.
  All eight BASIC PRINT/query cases pass, retaining V1S output. The demonstrated
  V2S overlay cause was the provisional selector displaying underlying RAM
  because S was selected, despite effective V2. These are emulator results,
  not hardware equivalence. Subsequent targeted hardware observations show
  A/A display and distinct CPU banks in all eight requested modes, exposing
  the V1S CPU/display restriction and both S-mode IN31 values as incorrect.
- **Hardware-driven follow-up:**
  [de47a4c0](https://github.com/nakatamaho/vaeg/commit/de47a4c0af20f457c7bc114951e44ce6222e3f68)
  removes the V1S CPU-fast-RAM restriction, the main-RAM display fallback and
  IN31 bit-6 masking. CPU banks remain distinct at the measured byte in all
  four modes; TMODE changes CPU access, not display storage. IN31 preserves
  B1FC6h (F9h for the measured V1 cases, 79h for V2). Controlled red/green
  tests demonstrate both corrections. The evaluated worker passes CTest
  (140 listed, zero failed, nine skipped) and 24 isolated runtime cases:
  eight games, eight BASIC queries and eight common-BASIC probes. All probe
  fields match the hardware transcription; emulator restore/PRINT pass in
  every case, while hardware PRINT was not photographed. All game cases,
  including V1S, now reach coherent gameplay without the overlay. The historical
  `NEW ON 1` workaround is not claimed as preserved. Clock calibration and
  IN6Eh remain separate [#58](https://github.com/nakatamaho/vaeg/issues/58)/
  [#59](https://github.com/nakatamaho/vaeg/issues/59) work, not acceptance of
  proposal PR #55. The broader gate remains pending. The linked task records
  the exact worker digest, incremental-build version-header caveat, commands,
  hardware observations and scope limits; no release/clean-build handoff is
  claimed for that private test binary.
- **Task/evidence and fixing commit:**
  [M131 investigation and verification](../agents/tasks/M131_guest_start_display_corruption.md).
  Source-built demo payload closure and the clean static Windows build are
  also recorded there. The M130-integrated candidate
  [3326349a](https://github.com/nakatamaho/vaeg/commit/3326349ae4b9f6ac352f5aabc07891b0009a407a)
  passes renewed CTest and all 24 compatibility cases; media regeneration,
  payload closure, both SASI model boots/DIR and all 34 demo drawing cases
  are complete, with a current clean static Windows handoff. G131 subsequently
  passed by explicit maintainer `gate passed` acceptance of that handoff and
  the 5888d899 preparation record. Windows/manual acceptance is maintainer-
  reported; timing and IN6Eh remain separate, unverified work.

### M100s11 — guest-resolution screenshots ignored display rotation

- **Symptom/scope:** the maintainer requires screenshots to follow a 90-degree
  rotated display. Normal composed-display readback already contains rotation;
  guest-resolution/unprocessed and graphics-analysis saves instead stayed
  landscape, independent of the selected display orientation.
- **Demonstrated cause:** both guest save paths constructed surfaces from the
  unturned shadow framebuffer and wrote them without consulting display rotation.
  The analysis path also composed its information panel in guest coordinates.
- **Correction:**
  [304f47b3](https://github.com/nakatamaho/vaeg/commit/304f47b317e3a4c8ead289fc440cfdb0a69f8622)
  rotates only these guest screenshot surfaces clockwise, after any analysis
  composition, using format/pitch-aware pixel copies and swapped dimensions.
  Normal displayed captures are not turned again; original shadow pixels,
  padding, recording behavior and state thumbnails remain unchanged.
- **Verification:** three focused actual-SDL/source-derived tests on macOS/Linux
  check 565/8888, odd/padded portrait/landscape inputs and source immutability.
  Separate missing-rotation/transpose mutations fail with precise dimension/pixel
  codes. Five application profiles each round-trip 18 PNG/BMP saves through
  0 -> 90 -> 0, with/without analysis, exact pixel mapping and original retention.
  An asymmetric displayed-SDL quadrant/crop check guards against double rotation.
  Builds and applicable selftests/CTest pass, with recorded skips/timeouts and
  completion ranges. Clean static Windows 97259966 build passes. After that
  handoff the maintainer reports "OK passed" for the requested screenshot rotation
  component gate. This visual acceptance is not inferred from dummy SDL and does
  not establish independent output hashes or coverage of every GPU/backend.
- **Task/evidence:** [M100s11](../agents/tasks/M100s11_recording_post_mp4.md),
  [handoff](../recording-v1/handoff.md). The screenshot requirement is explicitly
  added to G100s11; the overall human gate is subsequently
  [accepted by the maintainer](https://github.com/nakatamaho/vaeg/commit/f7722d05b78a8faa18d922dcf5c8d04b4454bc47).
  Other physical GPUs/backends remain unverified.

### M100s11 — Windows MP4 rejected after successful finalization by redundant Close

- **Symptom/scope:** the maintainer's native synthetic probe reports
  `MP4_WINDOWS_API_CLOSE_STREAM: 0x80070057` in all sixteen geometry/timing/
  hardware-preference cases, after passing the Finalize check. Conversion
  discarded its unpublished temporary output instead of publishing MP4.
- **Demonstrated cause:** finish released the owning Sink Writer/media sink,
  then explicitly closed its retained byte-stream interface again. On the tested
  Windows system the redundant Close returned E_INVALIDARG, incorrectly turning
  successful finalization into a conversion failure.
- **Correction:**
  [9c7ea061](https://github.com/nakatamaho/vaeg/commit/9c7ea061fff736036d83fde8b12bb62c8f4fe09b)
  checks Finalize and releases writer then stream without a second Close.
  Exceptional cleanup closes directly only if writer creation never took
  ownership. Encoder settings, timestamps, original MKV protection, exclusive
  temporary ownership and no-replacement publication remain unchanged.
- **Verification:** eight local generation/lifecycle tests, strict MinGW compile,
  clean static application/probe builds and import audits pass. The source-derived
  portable model covers success ordering, Finalize failure and cancellation;
  one re-close mutation fails precisely with `MP4_WINDOWS_DOUBLE_CLOSE`.
  After the corrected application handoff, the maintainer reports that compression
  now succeeds, and subsequently confirms audio playback. This is native user
  feedback, not an independently collected target-binary hash, full decode/seek, corrected sixteen-case
  probe result. That component feedback alone did not complete G100s11;
  the later [final gate record](https://github.com/nakatamaho/vaeg/commit/f7722d05b78a8faa18d922dcf5c8d04b4454bc47)
  records maintainer acceptance of playback/seek and the standard human checklist,
  not an independent Windows decode/quality corpus. No private media is published.
- **Task/evidence:** [M100s11](../agents/tasks/M100s11_recording_post_mp4.md),
  [application/probe handoff](../recording-v1/handoff.md).

### Valid native 60 Hz recordings failed compression with MP4_VIDEO_LAYOUT

- **Symptom/scope:** a maintainer reported compression failure. A synthetic clip
  produced by vaeg's own FFV1/PCM encoders and Matroska writer reproduces the same
  `MP4_VIDEO_LAYOUT`; the source MKV remains valid and unchanged.
- **Demonstrated cause:** initial decoded native frames lack duration metadata.
  The converter substituted 16.667 ms and required the next PTS to be at least
  that estimated end. Valid 60 Hz timestamps rounded to Matroska milliseconds,
  `0,17,33,...`, fail because 33 is less than `17 + 16.667`. Dimensions/BGRA
  layout are valid. Earlier export fixtures were made by the FFmpeg CLI and
  supplied duration hints, missing this actual-writer case.
- **Correction:** retain one pending scaled frame; emit it with the interval to
  the next strictly increasing actual PTS. Only the last frame uses a duration
  hint/nominal media rate. No tolerance, timestamp rewriting or source mutation;
  true duplicate/backward PTS now fail specifically with `MP4_VIDEO_TIMESTAMP`.
- **Verification:** the old worker rejects the same native 640x400/60 Hz clip;
  corrected macOS/Linux workers export all 60 frames with PTS within 1 ms, audio,
  full decode and unchanged source digests. Two single-timestamp mutations,
  preserving valid cluster CRCs, each fail with the exact timestamp error and
  no published output. Existing eight-case export profiles and ON/OFF suites pass.
- **Milestone/task/commit:** [M100s11 regression evidence](../agents/tasks/M100s11_recording_post_mp4.md);
  [fixing commit](https://github.com/nakatamaho/vaeg/commit/3473d15759057ff2974cca74c6f015ef71003f0f).

### macOS MP4 cancellation could leave an empty job temporary directory

- **Symptom/scope:** a real macOS post-recording cancellation returned
  `MP4_CANCELLED` but left its empty owner-only job directory. The MKV was
  unchanged; publication/overwrite protection was not bypassed.
- **Demonstrated cause:** C++ exceptions escaping `@autoreleasepool` skipped its
  drain. A weak-reference control probe stayed alive after the exception and
  died only when the outer pool drained. Native safe-save files could therefore
  outlive directory cleanup (observed `ENOTEMPTY`, errno 66); later thread exit
  removed those files but not the containing directory. ARC member destruction
  also occurred after the destructor body's pool. Bounded cleanup retries and
  explicit member release alone did not correct the exception path.
- **Correction:** catch/preserve exceptions inside each native-operation pool,
  drain on normal scope exit, then rethrow the original exception. Release native
  sink members inside the teardown pool. Do not recursively delete native or
  unexpected files and do not weaken source/no-replacement guarantees.
- **Verification:** actual macOS eight-case export passes; 64 focused
  cancellations on the same fixture retain the source and leave no job directory.
  A standalone ARC test checks normal and exceptional pool draining. Its passing
  fixture, mutated only to rethrow inside the pool, fails specifically with
  `MAC_POOL_EXCEPTION_RELEASE`. Linux export worker identity is unchanged by the
  Apple-only correction and its completed eight-case result is retained.
- **Milestone/task/commits:** [M100s11 follow-up evidence](../agents/tasks/M100s11_recording_post_mp4.md);
  [exception-boundary fix](https://github.com/nakatamaho/vaeg/commit/6de8b9085f83ddbbfe55dbe731ac27d465fda2df),
  [in-pool member teardown](https://github.com/nakatamaho/vaeg/commit/9030d1acd43297b0c0312e9cf6af39e538f05412).

### Relative MP4 source names could select a different FFmpeg file URL

- **Symptom/scope:** the new post-recording converter failed on a valid relative
  POSIX name beginning with `file:`. It could inspect the unprefixed neighboring
  file instead of the selected MKV. The archive writer itself was unaffected.
- **Demonstrated cause:** filesystem validation used the literal relative name,
  but both FFmpeg readers received that same string as a URL. A valid selected
  MKV passed with an absolute argument; the relative argument instead produced
  an EBML error from a deliberately invalid unprefixed neighbor.
- **Correction:** resolve one absolute filesystem path before validation/output
  setup, and give its UTF-8 representation to both read-only demuxers. Temporary
  and final output paths use that same absolute parent.
- **Verification:** the POSIX regression case now exports/fully decodes the valid
  selected movie while leaving both source and neighbor unchanged. It passes in
  the macOS-native and Linux-local eight-case export profiles; no source hash,
  codec, picture or audio assertion was weakened.
- **Milestone/task/commit:** [M100s11 evidence](../agents/tasks/M100s11_recording_post_mp4.md);
  [fixing commit](https://github.com/nakatamaho/vaeg/commit/67cf5889a4161fd9a3cde61fc290bfb37f7d23bc).

### Linux native OpenGL could not provide the final Displayed client image

- **Symptom/scope:** Linux native presentation could not initialize its GUI or
  deliver Displayed capture; startup fell back to SDL instead of native OpenGL.
- **Demonstrated cause:** the application window lacked `SDL_WINDOW_OPENGL`, the
  GL presenter did not override GUI preparation or output capture, and preset
  preparation failure discarded even an unfiltered presenter. Actual startup
  logs reproduced the device/preset failures; the bridge-only GL fixture exposed
  the difference between a GL-capable test window and the application window.
- **Correction:** request a GL-capable Linux native window with ordinary-window
  fallback, retain pass-through on unavailable filters, compose the pinned ImGui
  OpenGL3 backend, and read the one final back buffer before swapping. Normalize
  top-down opaque RGBA and restore pixel-pack/read state without shader replay.
- **Verification:** Xvfb/Mesa real GL GUI/readback/pack-state/geometry/off checks;
  actual native OpenGL startup and a four-frame Displayed FFV1/PCM movie decode.
  This is public empty-ROM frontend evidence, not a guest or physical-GPU gate.
- **Milestone/task/commit:** [M100s10](../agents/tasks/M100s10_recording_displayed_windows_linux.md);
  [fixing commit](https://github.com/nakatamaho/vaeg/commit/43fdb709aaf6fb02c7a231cf6cfa4b57f71b0647).

### FFmpeg 6 blocked Linux archive builds and tiny-frame round trips

- **Symptom/scope:** Ubuntu 24.04 recording ON failed to compile, and after the
  API correction three archive tests failed exact decoded-image checks.
- **Demonstrated cause:** FFmpeg 6 AVIO accepts a mutable-buffer callback while
  the writer supplied the newer const-buffer signature. Independently, its
  default multi-slice 3x2 BGRA round trip returned zero pixels/alpha; a one-slice
  A/B passed exact RGB/opaque-alpha and integration checks. The internal upstream
  codec defect is not claimed to have been isolated beyond this trigger.
- **Correction:** select the AVIO callback signature by libavformat API major,
  and request a single slice only for tiny frames within FFV1's small-frame
  single-slice limits. Normal window sizes retain automatic slicing.
- **Verification:** Linux FFmpeg 6 recording suite passes, including unchanged
  exact FFV1/Matroska and split-frame identity assertions; macOS newer FFmpeg
  recording suite also passes. No expected-pixel or alpha assertion was relaxed.
- **Milestone/task/commit:** [M100s10](../agents/tasks/M100s10_recording_displayed_windows_linux.md);
  [fixing commit](https://github.com/nakatamaho/vaeg/commit/43fdb709aaf6fb02c7a231cf6cfa4b57f71b0647).

### Recording source selection returned to Native after restart

- **Symptom/scope:** the frontend's Displayed video choice was lost on restart or
  GUI renderer reinitialization, forcing the user to select it again.
- **Demonstrated cause:** the choice existed only in `GuiState`, whose default is
  Native; the host configuration had no source preference to save or restore.
- **Correction:** save `RecordingSource` in the normal host configuration, mark
  explicit GUI selection changes dirty, and restore the choice during GUI init.
  Native remains the legacy default; invalid values normalize to Native. An
  unavailable saved Displayed choice remains selected/unavailable, not silently
  substituted. Neither loading the preference nor CLI recording overrides arm
  recording or rewrite the GUI preference. `--no-cfg` retains its existing policy.
- **Verification:** production INI save/load round trips for both sources, invalid
  value and legacy missing-key checks, GUI selection/no-auto-arm checks, recording
  ON/OFF frontend suites and isolated full selftests.
- **Milestone/task/commit:** [M100s9 preference follow-up](../agents/tasks/M100s9_recording_presenter_readback.md#recording-source-preference-follow-up).
  [Fixing commit](https://github.com/nakatamaho/vaeg/commit/a4c0b6a02fdd616071044c39d49c1fe6c1ccb162).

### Metal GUI could abort on a newly requested font atlas

- **Symptom/scope:** macOS Metal GUI presentation could abort on its first text
  draw, including the recording controls. The SDL renderer and guest CPU were
  unaffected.
- **Demonstrated cause:** GUI preparation ran before `ImGui::NewFrame()`, but
  NewFrame could request a font-atlas texture. The Metal command encoder then
  resolved `ImDrawCmd::GetTexID()` without handling that pending texture. An A/B
  public-window worker with only the baseline Metal object substituted reproduced
  the missing-upload assertion and exit 134.
- **Correction:** handle pending GUI texture updates after draw data exists and
  before resolving command texture IDs. This adopts the inherited Metal change
  without changing its bytes or adding a second GUI/shader evaluation.
- **Verification:** the corrected actual Metal probe exits 0 with first-frame
  text and GUI rectangles, filtered/unfiltered final-client readback, and exact
  independent FFV1 RGB/opaque-alpha plus PCM decoding. This is public synthetic
  GPU/archive evidence, not a private guest or audio-device timing claim.
- **Milestone/task/commit:** M100s9; [A/B evidence and scope](../agents/tasks/M100s9_recording_presenter_readback.md#metal-font-atlas-correction).
  [Correcting commit](https://github.com/nakatamaho/vaeg/commit/863c61f205af46fcda8814c975d09e239b470eca).
  Paired workers/logs and current artifact limits are recorded in the
  [handoff](../recording-v1/handoff.md#active-m100s9-follow-up).

### Compatible-mode operands were fetched through DS0

- **Symptom/scope:** Z80 code in the uPD9002's uPD70008-compatible mode
  whose code segment (PS) differs from its data segment (DS0) ran with
  wrong operands: a `JP` went to an address read from the data segment, an
  `LD A,n` loaded a data-segment byte. pc88va-gg, which runs its Z80
  programs with separate code and data segments, looped at its first jump
  and stopped at its start-up check; the PC-88VA and PC-88VA2 run it.
  Software with PS = DS0 (V1/V2 mode, Debug 8800, CPMVA, pc88va-pk,
  pc88va-dd) was not affected.
- **Demonstrated cause:** `Z80CompatCpu::ReadMemory` translated only the
  first byte of an instruction through the code base; prefixes' second
  bytes, displacements and immediates went through the data base, against
  the V30 manual's instruction fetch through PS
  ([section 3.3](upd9002-upd70008-mode.md#33-address-space-and-segments)).
- **Correction:** the vendored core's `fetch()` flags instruction-stream
  reads ([patch](../agents/reports/upd9002_instruction_fetch_flag.patch),
  recorded in `external/suzukiplan-z80/provenance.txt`) and `ReadMemory`
  translates them through PS. `CALLN`'s vector byte was already read
  through PS.
- **Verification:** selftest `vaeg_upd9002_brkem_upd70008` gains a case
  with PS and DS0 holding different bytes (immediates, an IX
  displacement, `ED`-prefixed `LD BC,(nn)`, `JP`), which fails without the
  fix; all 94 CTest cases pass on `linux-ci-gcc`; M103b V2 BASIC boot
  passes; upstream's `test/` suite gives the same output before and after
  the core patch. Hardware: the maintainer ran pc88va-gg, whose start-up
  check stops if an operand is read through DS0, on the PC-88VA and
  PC-88VA2 (2026-10-19).
- **Milestone/task/commit:** maintainer-requested fix outside the
  milestone sequence (2026-10-19);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/e0c47ca41f36ead299783d1dd21878449b0943fb).

### M127 — missing secondary media disabled an otherwise usable recent boot

- **Symptom/scope:** a recent-boot entry with an existing primary floppy was
  disabled if its recorded secondary floppy, HDD or tape no longer existed.
- **Demonstrated cause:** the menu enabled an entry only when the list of
  missing paths for the entire recorded set was empty. A secondary file
  was therefore treated as a prerequisite for every medium in the set.
  Availability was per record, not shared across different records.
- **Correction:** prepare a per-record plan of existing media. Allow partial
  records, mark them `(一部なし)`, explicitly eject missing media instead of
  retaining unrelated current media, and show the skipped paths. Keep
  all-missing records disabled and media-less ROM boots valid; recheck the
  plan before changing the running session. History format is unchanged.
- **Verification:** synthetic filesystem tests cover complete, partial,
  all-missing, media-less and HDD records, per-record isolation and a file
  removed after an earlier check. Four controlled mutations reproduce the
  intended failures. In the GUI, a public demo record with a missing FDD2,
  HDD and tape remains selectable beside an all-missing disabled record;
  selecting it mounts the demo, ejects the previously mounted FDD2, and
  reports the skipped media. GCC/ASan CTest: 94/94, four external skips.
- **Task/evidence:** [M127 recent-boot follow-up](../agents/tasks/M127_letter_keypad.md#maintainer-requested-pre-gate-follow-up-partially-missing-recent-boots).
- **Fix:** [f85cec0b](https://github.com/nakatamaho/vaeg/commit/f85cec0b5fda6198845e149d0f58ff9ccefeef63).

### M127 — FDD Open hid supported XZ-compressed D88 images

- **Symptom/scope:** FDD > Open listed ZIP/7z archives but hid `.d88.xz`
  and `.88d.xz` images in its default file-type view.
- **Demonstrated cause:** the GUI allow-list omitted the compound suffixes,
  and its matcher compared only `filesystem::path::extension()` (`.xz`).
  The existing archive path already recognized and extracted these formats.
- **Correction:** add both suffixes and compare complete, case-insensitive
  filename suffixes; keep tape/SASI filtering unchanged and reject bare
  `.xz` and backup suffixes.
- **Verification:** production-filter selftests cover supported/rejected names
  and other browsers. Four mutations reproduce the intended accept/reject
  failures. LibArchive 3.8.7 selftests extract both image suffixes in lower
  and upper case. The real GUI lists and mounts synthetic `.d88.xz` and
  `.88d.xz` copies of the public SGP demo, with byte-identical extraction.
  GCC/ASan CTest: 94/94, four external-fixture skips.
- **Task/evidence:** [M127 follow-up](../agents/tasks/M127_letter_keypad.md#maintainer-requested-pre-gate-follow-up-fdd-xz-visibility).
- **Fix:** [32cdedf6](https://github.com/nakatamaho/vaeg/commit/32cdedf64048b04ec46e0f56ee846da376bf54fd).

### M120 — the second disk of a multi-image D88 came back as the first

- **Symptom/scope:** with a disk other than the first of a multi-image D88
  in a drive (`--fdd1-image`/`--fdd2-image`), loading a save state, a reset
  from the GUI, or the next start put the file's first disk back. Only
  D88 files that hold several disks.
- **Demonstrated cause:** the state's disk record held the path and the
  write-protect flag only, and `flagload_disk` mounted with whatever disk
  number the drive had last used; the GUI reset and `vaeg.cfg` kept only
  the path (`FDD1FILE`), so they remounted disk 1.
- **Correction:** the state stores the disk number in bits 15-8 of the
  record's flag word (older states hold 0 there: the first disk) and the
  load sets it before mounting; `vaeg.cfg` keeps it as `FDD1IMAGE` and
  `FDD2IMAGE`, and the reset and 最近の起動 restore it.
- **Verification:** selftest `D88 multi-image state` (disk 2 in FDD1 and
  disk 1 of the same file in FDD2, saved and loaded over stale numbers);
  mutation-checked (number not saved; stale number kept). A start from a
  configuration with `FDD2IMAGE=1` shows the second disk as B: in PC-Engine.
- **Milestone/task/commit:** M120,
  [M120 task](../agents/tasks/M120_d88_multi_image.md);
  [state commit](https://github.com/nakatamaho/vaeg/commit/130e25812c72743cc5b8d76d198f4cfa26dc695b),
  [configuration commit](https://github.com/nakatamaho/vaeg/commit/449458eb95c723f0f8500e7e2ea32605cde8f91e),
  [reset and recent-boots commit](https://github.com/nakatamaho/vaeg/commit/9f4a0c02fc51a515fdfa7a3d3a5465d08632e41c).

### M118 — PC-8801, PC-8001 and PCG selftests accessed a destroyed machine

- **Symptom/scope:** hosted CI failed on `main` from M113 on: ASan aborted
  the ROM-less selftest with heap-use-after-free in `iocore_out8`, and the
  Windows and macOS trace-enabled selftests failed. Normal guest execution
  is not affected; the local release build passed because it reads the
  freed table without a sanitizer.
- **Demonstrated cause:** `test_extra_machine` (M113), `test_pc8001_machine`
  (M114) and `test_pcg88` (M115) used the I/O table without initializing a
  machine, after an earlier fixture had freed it with `pccore_term`; the
  ASan stacks show the allocation and free in the earlier fixture and the
  invalid reads in these three (the same class as the M106a entry).
- **Correction:** each of the three fixtures starts its own machine
  (`pccore_init`, `pccore_reset`) and terminates it on exit, as the M106a
  fixtures do.
- **Verification:** the uncorrected `linux-ci-asan` selftest aborts at each
  fixture in turn; after the correction it passes, and all 93 ASan/UBSan
  and 93 normal CTest cases pass (four external-fixture skips).
- **Milestone/task/commit:** M118,
  [M118 task](../agents/tasks/M118_release_notes_20261017.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/95846b952860aa7e6f32d4865e1c7d090de2d80e).

### M118 — a compatible-mode HALT never ended

- **Symptom/scope:** Z80 code in the uPD9002's uPD70008-compatible mode
  that executes `HALT` stopped for good: the native interrupt was serviced,
  but after its `IRET` the code stayed halted. Programs that wait for the
  frame with `EI; HALT` (the `ei-halt` probe of a compatible-mode test
  disk, C-BIOS under msx88va) hung; the PC-88VA and PC-88VA2 continue
  after the `HALT`.
- **Demonstrated cause:** the suzukiplan core keeps `IFF_HALT` set and its
  PC already after the `HALT`. A native interrupt taken from compatible
  mode saved that PC, but nothing cleared `IFF_HALT`, and `SetMainReg` on
  the `IRET` resume preserves it, so the core went on executing its halted
  NOP cycles.
- **Correction:** the adapter's interrupt-entry hook clears the HALT state
  before syncing to native (`Z80CompatCpu::LeaveHalt`); the `IRET` then
  resumes at the instruction after the `HALT`, as the V30 manual (chapter
  8) describes. The protected `cpu/upd9002/` core is unchanged.
- **Verification:** selftest `vaeg_upd9002_brkem_upd70008` gains a HALT
  case (`EI; HALT`, native interrupt, `IRET`, `LD A,55h` runs), which fails
  before the fix; the test disk's `ei-halt` probe PASS (hung before); msx88va boots
  C-BIOS with its HALTs; M103b V2 BASIC boot passes; all 93 CTest cases pass.
- **Milestone/task/commit:** M118,
  [M118 task](../agents/tasks/M118_release_notes_20261017.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/3bb56ce4b79468c3fc44ae0f6c9402b4c42f5bd7).

### M117 — the text cursor stayed visible after SYNC

- **Symptom/scope:** in a commercial game the blinking text cursor showed at the
  top left of the game screen on the VA and VA2 models; the hardware shows
  none. Software that leaves the text display off after SYNC with the
  CURDEF cursor enabled.
- **Demonstrated cause:** the game sends SYNC (which stops the text display)
  and no DSPON, with CURDEF CE still set; `vram/makesprva.c` forced the
  cursor sprite on from CE alone.
- **Correction:** the CE cursor is shown only while the text display is on
  (DSPON); sprites with SW set are unchanged.
- **Verification:** the game screen has no cursor on either model over eight
  sampled frames; the PC-Engine, V1/V2 and N-BASIC cursors still blink;
  selftest `TSP attribute modes` (cursor without DSPON), mutation-checked.
- **Milestone/task/commit:** M117,
  [M117 task](../agents/tasks/M117_tsp_attribute_blink.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/20214bebeaa910ca8342b88388b7f0f38a49e7df).

### M117 — text with the blink attribute did not blink

- **Symptom/scope:** text that blinks on the PC-88VA hardware stayed steady
  in vaeg; with TSP attribute modes 4 and 5 the background also showed one
  step too bright (F0h grey instead of white); modes 2 and 3 showed plain
  characters where the hardware shows double-width halves with lines (2)
  or nothing (3). V3 text in attribute modes 2-7 only.
- **Demonstrated cause:** `vram/maketextva.c` decoded attribute modes 0 and 1
  only and read modes 2-7 as mode 0, which has no blink bit, so bit 7 of
  modes 4 and 5 (blink) became background bit 3.
- **Correction:** modes 4 and 5 are decoded as documented (bit 7 blink, bits
  6:4 background, mode 5 line for colours 1 and 9); undocumented modes 6 and
  7 follow the PC-88VA2 TSPMODE observations; modes 2 and 3 decode their
  shape bits and colour/shape records
  ([second correcting commit](https://github.com/nakatamaho/vaeg/commit/06b5f07b1a14b629260808ae8a09382439a2030f)).
- **Verification:** TSPMODE 4 under PC-Engine blinks after the fix and was
  steady before; TSPMODE 2 and 3 on the self-booting SGP disk match the
  PC-88VA2 photographs; selftest `TSP attribute modes`.
- **Milestone/task/commit:** M117,
  [M117 task](../agents/tasks/M117_tsp_attribute_blink.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/746f3e4d405ca455f47884df0901eae13babba12).

### M115 — pasted text lost repeated characters

- **Symptom/scope:** pasting a BASIC program into N-88 BASIC (V1, Windows
  build) turned `100` into `10` and `3000` into `30`: a character repeated
  right after itself was dropped; other characters arrived. GUI paste
  (編集 -> 貼り付け) and scripted text, every guest mode.
- **Demonstrated cause:** the paste stepped key down and up by host time
  only (20 ms). Guest frames are run in bursts to catch up, so a release
  could pass with no guest frame; the guest saw one long press of the
  repeated key. Pacing the events by guest frames as well removed the loss
  on the maintainer's machine with the same program, and nothing else
  changed.
- **Correction:** each key event also waits for two guest frames.
- **Verification:** selftest `keyboard paste mapping` (events do not advance
  without guest frames; fails with the frame wait removed); the maintainer
  pasted the program again with the `b7e611e2` Windows build and it was
  entered and ran correctly.
- **Milestone/task/commit:** M115;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/f276bf1f055594251ef75bdb9265f3f3e7bcf15b).

### M107b — the legacy VOYAGE drew its lines mirrored

- **Symptom/scope:** the legacy `VOYAGE.COM` (three FM voices and noise)
  showed the "VA" logo broken and the sea's grid torn in vaeg and on
  hardware; every SGP LINE with exactly one direction bit set went the
  wrong way. Demo only; `VOYOPNA.COM` was correct.
- **Demonstrated cause:** M107b kept the legacy build byte-identical,
  including the Technical Manual's exchanged LINE direction bits (HD 0400h,
  VD 0800h) that M106a corrected from a PC-88VA2 photograph; only the OPNA
  variant used the measured bits.
- **Correction:** both variants use HD 0800h and VD 0400h.
- **Verification:** `test_voyage.py` asserts the measured bits; vaeg (VA2)
  shows the logo and the grid whole with the new build and broken with the
  old one; `VOYOPNA.COM` is byte-identical before and after.
- **Milestone/task/commit:** M107b;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/d351d2bba69919bd06ef1763393b9ed5d0de8165).

### M113 — V1/V2 level-2 kanji came from the wrong half of the font

- **Symptom/scope:** in V1/V2 mode, JIS level-2 kanji read through ports
  ECh/EDh above PC-8801 word address 4000h returned the glyphs of another
  row block. Guest-visible to every 8801 program that reads level-2 kanji
  on either VA model.
- **Demonstrated cause:** `cgrom88_offset` (`io/cgromva.c`) inverted byte
  offset bit 14 for both levels. The inversion is derived for level 1 from
  the VA2 ROM's BASIC; for level 2 it is wrong: reading the VA font image
  through the ports without it reproduces a PC-8801 kanji2 ROM matching
  MAME's `pc8801ma` glyph for glyph wherever that ROM has a glyph, and with
  it 3,667 of 4,096 glyph cells differ.
- **Correction:** the inversion applies to level 1 only.
- **Verification:** selftest `test_v1v2_rom_ports` reads a level-2 raster
  at word address 65C0h from byte CB80h (fails on the old order).
- **Milestone/task/commit:** M113;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/3d632a6ceee7068358f909e4582e6cc876e0d1d2).

### M110 — the utility FDD no longer built after the M106 merge

- **Symptom/scope:** `tools/pc88va/build-utility-disk.sh` failed with
  `not enough free space` on `main` from the M106 merge on; the SASI images,
  which take that FDD as payload, could not be rebuilt either. Build tooling
  only; existing images were unaffected.
- **Demonstrated cause:** the M106 branch put VZ Editor on the FDD and
  dropped five files to make room; M105a, on `main` meanwhile, added
  V480PAT, its source and its instructions to the FDD. The merge combined
  both, and the payload needed 28672 bytes more than the PC-Engine 1.1 disk
  has (measured from the builder's payload directory). The M106 gate media
  were built from the branch before the merge, so it went unnoticed.
- **Correction:** V480PAT and its files stay off the FDD; they remain on
  both SASI images, and V480PAT, TSPMODE and TSPFILL are on the
  self-booting SGP disk.
- **Verification:** the FDD builds from a clean clone with the shared cache
  (4096 bytes left), boots PC-Engine 1.1 in vaeg and lists VZ; both SASI
  images build with it as payload, boot alone on the VA and the VA2 and
  hold `\BIN\V480PAT.COM`; `test_vtiming_media.py` checks the FDD builder
  no longer copies the files (fails with them restored).
- **Milestone/task/commit:** M110;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/dd7a661e23164385b3995091db35b827d41bd3cc).

### M109a — SGP sprites read upwards were striped on the original VA

- **Symptom/scope:** in the VA (not VA2) model, sprites a commercial game
  draws with a vertically reversed SGP BITBLT appeared as horizontal
  stripes. Every program sending an SGP pitch with low bits set, VA model
  only.
- **Demonstrated cause:** the source descriptor's FBW is `FFF3h` for
  12-byte lines. Since M97b vaeg dropped its low two bits on the VA (-16)
  instead of reading it as on the VA2 (-12), so each line moved 4 bytes.
  The command stream is the same on both models; with the VA2 reading the
  VA draws them correctly.
- **Correction:** FBW is decoded the same way on both models: bit 0
  dropped, a negative pitch two bytes shorter (`sgp_decode_fbw`).
- **Verification:** SGP selftest (`FFF3h` is -12 on both models); the game
  in VA mode shows no striped sprite over 15 sampled scenes; SGPTEST shows
  0 differences on both models and 5 with the M97b rule restored.
  On a PC-88VA and a PC-88VA2 (G109a) SGPTEST equals vaeg except T07 and
  T09 (FBW FFF2h, FFF0h), whose hardware results vary between runs and
  models; they are no longer compared
  ([M109a task](../agents/tasks/M109a_sgp_fbw_and_sgptest.md)).
- **Milestone/task/commit:** M109a;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/d288656ce79e1c56eeb2022647079a8c498e1f23).

### M109 — the digital RGB monitor showed the NEC logo red

- **Symptom/scope:** with Emulate > モニタ > デジタル RGB (8色), the VA demo's
  NEC logo was red and the background showed many cyan and blue dots; on a
  PC-88VA2 with a digital RGB monitor the logo is yellow with a red edge and
  the background white. Display only; every program shown with the option.
- **Demonstrated cause:** the option turned a colour component on from a
  quarter of full scale (M103i `[POLICY]`). The logo's colour is R 31, G 7 of
  63; G 7 stayed off. The photograph needs G 7/63, R 5/31 and the rock's
  dark grey (5, 11, 5) on.
- **Correction:** a component is on above 1/31 of full scale
  ([digital8colormode.md](digital8colormode.md)). A first correction,
  "nonzero is on", showed a hidden R 1/31 screen of the demo in bright red;
  the PC-88VA2 shows it black.
- **Verification:** selftest `test_monitor_output_levels` (fails on the old
  rule); the VA demo in vaeg with the option shows NEC and VA yellow, the
  NEC edge red, the background white and the hidden screen black, as in the
  [photographs](m109-photos/va2-digital8-va-demo.jpg)
  ([hidden screen](m109-photos/va2-digital8-hidden-screen.jpg)).
- **Milestone/task/commit:** M109;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/80a6223a9b2e23c0298e104ffb1333603eda73b7).

### M107b — avoid retaining a demo-sized ADPCM wrap limit

- **Symptom/scope:** the unmerged OPNA prototype set a 4KiB ADPCM address
  wrap limit and retained it after Escape. This creates a sound-memory
  overwrite/wrap risk for a subsequent program that does not reset the limit;
  no private recording or media corruption is claimed to have occurred.
- **Demonstrated cause:** the initial guest wrote `007FH` to high registers
  `0CH/0DH`. `adpcm_setreg` computes `(limit + 1) << 5`, giving 4096; the
  transfer/playback paths wrap their position at that limit. Sound-memory
  ownership of the first 4096 bytes does not justify narrowing global limits
  for later programs.
- **Correction:** initialize the full `FFFFH` limit instead. The demo still
  transfers exactly 4096 bytes and uses inclusive stop unit `007FH`; each
  retrigger programs its own bounded start/end. No prior music/memory restore
  guarantee is added.
- **Verification:** source regression checks require both `FFH` limit bytes,
  reject the former narrow-limit write, retain the 4096-byte sample/stop
  contract, and check reset/mute shutdown. Native dispatch/return observations
  and their limits are recorded in the
  [M107b task](../agents/tasks/M107b_voyage_opna_playback.md).
- **Milestone/task/commit:** M107b;
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/d408a3d2e309b292eba5b8ac36122b325175c423),
  [M107b report](../agents/reports/m107b_voyage_opna_playback.md).

### M106a — I/O selftests accessed a destroyed machine

- **Symptom/scope:** ASan aborted the ROM-less selftest with heap-use-after-free
  in `iocore_inp8`; the affected monitor, cassette and port-40h fixtures also
  risked platform-dependent crashes. Normal guest execution is not affected.
- **Demonstrated cause:** an earlier V1/V2 fixture calls `pccore_term`, freeing
  the I/O table; the subsequent fixtures used that table without initializing
  their own machine. The local ASan stack identifies both allocation/free and
  the monitor fixture's invalid read.
- **Correction:** give each affected fixture its own initialized/reset machine
  and terminate it on exit, including its sound-manager lifetime.
- **Verification:** the uncorrected ASan worker fails at the monitor fixture;
  all 106 applicable ASan/UBSan CTests pass after correction (two external
  fixture skips). See the [M106a validation record](../agents/tasks/M106a_sgp_line_demofix.md#ci-prerequisite-fixtures-separate-commits).
- **Milestone/task/commit:** M106a CI prerequisite;
  [fix 179f6a10](https://github.com/nakatamaho/vaeg/commit/179f6a10ae3f3b1b2720af54ec4b2aa17fefd324),
  backported from [ded95a4b](https://github.com/nakatamaho/vaeg/commit/ded95a4b3b38f0b9e5b140f163e6badf8c87dc3d).

### M106 — SGP demos contained 386-only near conditional jumps

- **Symptom/scope:** in vaeg, `SPRITE\16\SGPD_7C.COM` and `SGPD_7D.COM`
  drew a cyan/yellow checkerboard and wrong ball colours (PC-Engine 1.1 and
  MS-DOS 4.0, VA2). On the maintainer's PC-88VA2, `SPRITE\256\SGP256S.COM`
  and `SGP256T.COM` hung at once (2026-10-09). Affects every disk carrying
  these programs (pseudo-sprite distribution, all-demos, all-demos-msdos4,
  the self-booting SGP disk) and the `sgp-scan` 16-colour build.
- **Demonstrated root cause:** the pseudo-sprite, wireframe and sgp-scan
  sources declared no CPU, so NASM encoded conditional jumps beyond the
  short range as the 386 near form `0F 8x`. The distributed SGPD_7C/7D
  contained four, SGP256S/T one each (a `jnz` right after the first
  `INT 8Fh`), the sgp-scan bar program one. The uPD9002 executes the 80186
  instruction set, where `0F` introduces NEC extended instructions, not a
  near jump. vaeg decodes `0F 85` as a one-byte reserved operation, so the
  following bytes are decoded out of step (shown by the wrong colours,
  which the rebuilt programs do not show). The rebuilt SGP256S and
  SGP256T run on the maintainer's PC-88VA2 (2026-10-14), so this encoding
  was the hardware hang.
- **Correction:** `cpu 186` in the nine SGP demo sources, as GLASS, NEON3,
  NEON4 and zundamon-orbit already declare a CPU; NASM now emits an
  inverted short jump around a near `JMP`. Only the five programs above
  change; all other SGP builds are byte-identical. The pseudo-sprite,
  all-demos and all-demos-msdos4 disks are rebuilt; only those four
  programs differ on them.
- **Also resolved:** SGPD_7C stalling under MS-DOS 4.0 in vaeg (noted
  during the M106 LINE work and deferred): the rebuilt program runs and
  leaves on ESC to a working prompt; the old one now stops at its
  `0F 85` (see below).
- **Verification:** no `0F 8x` remains in any rebuilt program; SGPD_7C,
  SGPD_7D, SGP256S and SGP256T draw with correct colours in vaeg (VA2)
  from the rebuilt PC-Engine 1.1 and MS-DOS 4.0 disks, where the old
  SGPD_7C/7D did not. On the PC-88VA2 the rebuilt SGP256S/T run
  (maintainer, 2026-10-14).
- **Emulator follow-up (maintainer request, [POLICY]):** vaeg no longer
  decodes `0F 80h`-`8Fh` as a one-byte reserved operation; the uPD9002
  stops on the `0Fh` byte as `HLT` does, without leaving it on an
  interrupt, and reports the first stop at each address on stderr. What
  the real uPD9002 does with these bytes is not known beyond the hang;
  this makes such programs hang in vaeg too instead of running out of
  step. The old SGPD_7C and SGP256S now stop at once in vaeg, at
  `0238h` and `0173h`; the rebuilt ones run. Other reserved `0F` forms are
  unchanged. Test `vaeg_upd9002_m106_near_jcc` (all sixteen second bytes,
  staying stopped, `0F 90` unchanged; three mutations caught).
  [b5be04ff](https://github.com/nakatamaho/vaeg/commit/b5be04fff33316c035bb03e025f887612cf9b64e).
- **Milestone/task:** M106, [task file](../agents/tasks/M106_sgp_bootable_demos.md).
- **Commits:** [eb953958](https://github.com/nakatamaho/vaeg/commit/eb953958c374fb2e1d47d46acb9896d1e9e3ba9e), [0a1076bb](https://github.com/nakatamaho/vaeg/commit/0a1076bb1308cc850b4910562f87e8501eb25e1f).

### M106 — Tapes whose loader chains a second block did not start

- **Symptom/scope:** a PC-8801 tape (T88) whose BASIC part auto-types the
  monitor's `mon`/`r` to load its machine-code part stopped on its
  "loading" screen after `LOAD "CAS:"` and `RUN`, with and without fast
  load; on a PC-8801 the game loads and starts. V1/V2 cassette, T88 images
  with more than one data block.
- **Demonstrated cause:** N-88 BASIC ends a cassette load by reading one
  byte past its program. On the tape that byte comes from the 1200 Hz
  (space) gap after the block, a run of 0 bits that the 8251 receives as
  00h. vaeg dropped the T88's timed blocks and joined the data, so BASIC
  took the first byte (3Ah, the monitor's record mark) of the machine-code
  block, and the monitor stopped after 7 bytes (tape position 781 of 780
  bytes of BASIC, then 788).
- **Correction:** T88 blank, space and mark blocks take their recorded
  time; space blocks deliver 00h at the baud rate; with fast load the
  blocks are shortened by 16 instead of dropped (decision C11 revised).
- **Verification:** the tape loads and the game starts in vaeg (original
  VA ROM BASIC 2.4, no disk) with fast load off and on; the cassette
  selftest checks the 00h count and carrier of space and mark blocks in
  both modes and fails with the zero bytes removed or with blocks skipped
  under fast load.
- **Task/evidence/commit:** [M106 task](../agents/tasks/M106_sgp_bootable_demos.md).
  Fix: [07d35f7c](https://github.com/nakatamaho/vaeg/commit/07d35f7ccc8e60b937e304c8290c05b3d9975166).

### M106 — The SASI utility HDD build had stopped at its first step

- **Symptom/scope:** `tools/pc88va/build-sasi-utility-disks.sh` failed at
  once with `unknown argument: --zim-img-archive`, so neither SASI utility
  image could be rebuilt. Host-side media tooling only.
- **Demonstrated cause:** since M97z4 (`10483d8c`) the wrapper downloads
  ZIM_IMG, RDEMS15, RDEMS152, G&M1, CLK21 and VA3DDEMO and passes them to
  `stage-development-tools.sh`, which at no commit in the history accepted
  those options; where the earlier images placed these packages is not
  recorded.
- **Correction:** the stager accepts and stages them: original archives
  under `\ARCHIVE`, IMG2ZIM/ZIM2IMG and CLK in `\BIN`, their manuals in
  `\DOC` (G&M stays an archive: it needs EMI.COM and ANIPLAY.EXE, which
  are not distributed; RDEMS 1.52 is already loaded from `\SYS`).
- **Verification:** both images build again; with a PC-Engine FDD boot in
  vaeg (VA and VA2) the image reads as drive C:.
- **Task/evidence/commit:** [M106 task](../agents/tasks/M106_sgp_bootable_demos.md).
  Fix: [77b01b2b](https://github.com/nakatamaho/vaeg/commit/77b01b2b3a35a73b28f3cc28c4b22a37f03a5176).

### M106 — Disk builders placed PC-Engine files where PC-Engine cannot read

- **Symptom/scope:** a PC-Engine disk built by `tools/pc88va/pcengine_disk.py`
  that filled past cylinder 76 did not work: the utility FDD with VZ Editor
  stopped while CONFIG.SYS loaded its drivers (vaeg, VA and VA2), because
  SCHD.SYS, SQEMM98.SYS, TFD.SYS and TSCLVA.SYS had been pushed to cylinders
  77-79. Every disk the tools build for PC-Engine (utility, demo and
  validation disks); the committed demo disks and earlier utility disks all
  ended below cylinder 77 and are unaffected. MS-DOS disks are not affected.
- **Demonstrated cause:** the tool allocated all 80 cylinders of the 2HD
  image (clusters up to 1270). PC-Engine uses 77: on a blank system disk its
  `DIR` reports 1,166,336 bytes free, 48 clusters (cylinders 77-79) fewer
  than the tool counted, and `TYPE` of a file placed on cylinder 77 or 79
  never seeks past cylinder 5 and prints other data, while a file on
  cylinder 76 reads correctly (vaeg, VA and VA2).
- **Correction:** PC-Engine disks are allocated only up to cluster 1222
  (cylinder 76); disks with the MS-DOS parameter block keep all 80
  cylinders.
- **Verification:** `tests/pc88va/test_pcengine_disk_capacity.py` (fails
  with the old limit); the rebuilt utility FDD boots and runs VZ; the
  committed demo disks rebuild with unchanged file placement.
- **Task/evidence/commit:** [M106 task](../agents/tasks/M106_sgp_bootable_demos.md).
  Fix: [61309af7](https://github.com/nakatamaho/vaeg/commit/61309af765c16a61b4db7016d2fe76c2b0acfa6a).

### M106 and M106a — SGP LINE drew with its two direction bits exchanged

- **Symptom/scope:** LINE commands went the wrong way whenever exactly one
  direction bit was set. GLASS ORBIT under PC-Engine 1.1 shows on a
  PC-88VA2 only the left half of the floor's fan, no right half, and four
  cube edges running down to the floor; vaeg drew the scene the demo
  intended, so vaeg did not match the hardware. V3 mode, every program that
  uses SGP LINE (the bundled GLASS, NEON3, NEON4, wireframe, 65536-colour
  pseudo-sprite and sgp-scan demos were written to the same wrong bits).
- **Demonstrated cause:** M97b set LINE's horizontal direction to `0400h`
  and vertical to `0800h` from the Technical Manual's table. The PC-88VA2
  photo matches vaeg with the two bits exchanged (all three features) and
  not with the manual's assignment (none of them).
- **Correction:** `SGP_BLTMODE_LINE_HD` is `0800h` and
  `SGP_BLTMODE_LINE_VD` `0400h` again. BITBLT and PATBLT are unchanged
  (not measured).
- **Verification:** the SGP selftest draws four 4bpp lines (no bit, `0800h`,
  `0400h`, both) and checks their end points and extents; it fails with
  the M97b assignment. 110 CTests pass. The re-encoded GLASS and the
  16-, 256- and 65536-colour SGPWIRE run correctly on the PC-88VA2 under
  PC-Engine 1.1 (maintainer, 2026-10-09;
  all-demos disk built from the distributions of commit
  [0af3fcf2](https://github.com/nakatamaho/vaeg/commit/0af3fcf2cfeda2978b941b395c551470892dbc94)).
- **Task/evidence/commit:** [M106 task](../agents/tasks/M106_sgp_bootable_demos.md),
  [photo](m106-photos/va2-pcengine-glass-line.jpg),
  [SGP notes section 13](upd92017-sgp.md#13-line-0009h).
  Fix: [cc915511](https://github.com/nakatamaho/vaeg/commit/cc9155117e433ce333a2451ffcf1325202209aba); demos: [ef036c12](https://github.com/nakatamaho/vaeg/commit/ef036c12154d3ae4919da2c744dce600f286d01f),
  rebuilt disks [a958fb1e](https://github.com/nakatamaho/vaeg/commit/a958fb1eae08c82e2fbc48de267fde7a16587f30). NEON3, whose original sources were missing,
  is rebuilt from the tracked NEON RELAY 3 ver1.5 sources
  ([ADR-0017](../agents/DECISIONS/ADR-0017-neon3-sources.md)):
  [ed3e052c](https://github.com/nakatamaho/vaeg/commit/ed3e052c96e6fc92b30fffd7c5aca6bf2b6b5af3), [42d45dd7](https://github.com/nakatamaho/vaeg/commit/42d45dd771827a67cdc754916a1bccf88245233a), [a55238ff](https://github.com/nakatamaho/vaeg/commit/a55238ff454e63bb6130037913e37df26b16f7b5), [2e8ed22b](https://github.com/nakatamaho/vaeg/commit/2e8ed22b0b5980f81bac4ec01c1fb08d75425335).
  Main-based backport (M106a, [task](../agents/tasks/M106a_sgp_line_demofix.md)):
  [50614fbb](https://github.com/nakatamaho/vaeg/commit/50614fbb218174fc57ba369cfd799b073b2eb8e9);
  its rebuilt disks [0f4b6f4e](https://github.com/nakatamaho/vaeg/commit/0f4b6f4e72015bc7a0ddf672f0ac232daf5eca62),
  superseded on merge by the M106 disks (identical demo sources, plus the
  `cpu 186` rebuild).

### M107 — VOYAGE packed pages showed through the restored console

- **Symptom/scope:** Escape returned to a usable PC-Engine prompt, but the new
  VOYAGE guest's VA title and wave mesh remained behind the text. This affected
  the guest prototype's shutdown, not the historical demo or emulator backend.
- **Demonstrated cause:** saved-mode restoration did not erase the owned 8bpp
  page bytes. Normal console composition still included G0, which interpreted
  those bytes in the restored graphics format.
- **Correction:** clear all 256 KiB of owned GVRAM with bounded SGP CLS commands
  before restoring the original mode/console composition; abort a failed clear
  before relinquishing SGP ownership.
- **Verification:** private bounded VA2 captures changed from ghost geometry
  behind the prompt to a clean prompt; DIR, visible relaunch and second Escape
  remained usable. Real-hardware review and G107 remain pending.
- **Task/evidence:** [M107 task](../agents/tasks/M107_visual_audio_voyage.md),
  [local verification report](../agents/reports/m107_visual_audio_voyage.md#demonstrated-guest-cleanup-defect).
- **Commit:** [656c5769](https://github.com/nakatamaho/vaeg/commit/656c5769cc19eeebdff3fcd6e23161e8ee4222f1).

### M105 — TSP frames with a sync shorter than 4 lines ran slow

- **Symptom/scope:** frames that set the vertical sync field `VS` below 4
  lines (VIEW480, V480PAT `S` above 400 lines and the `Q` option) ran at a
  lower field rate in vaeg than on a PC-88VA2: `480 S K` (499 lines) ran
  as 502 lines, 49.45 Hz, where the PC-88VA2's monitor read 49.7 Hz. V3
  mode, any program that writes such a SYNC.
- **Demonstrated cause:** `tsp_updateclock` raised `VS` to 4 (the
  uPD72022 data-book minimum) when it computed the frame length; the
  hardware read-outs (`pc88va-video-modes.md` section 12.4: 49.7 Hz for
  499 lines, 53.3 Hz for 467) match the written value.
- **Correction:** only an empty `VS` field is raised (to 1).
- **Verification:** romless test (a 1-line sync gives a frame 499/502 of a
  4-line one; fails with the old minimum).
- **Task/evidence/commit:** [M105 task](../agents/tasks/M105_scanline_fill_tape_leader.md),
  [measurements](pc88va-video-modes.md#124-third-round-sweeps-monitor-read-out-and-g160-rates).
  Fix: [62690c08](https://github.com/nakatamaho/vaeg/commit/62690c0883d8aba19e1da70b40b0678f60374ef6).

### M104 — TSP text stayed visible after a SYNC without DSPON

- **Symptom/scope:** after a program reprogrammed the TSP timing with SYNC
  and did not send DSPON (V480PAT's `S`, `T`, `U`, `R`, `D` runs; VIEW480
  uses the same sequence), vaeg kept drawing PC-Engine's text over the
  pattern, while the PC-88VA2 showed graphics only (M104 photographs, for
  example `va2-240-r-w.jpg`). V3 mode, any program that issues SYNC.
- **Demonstrated cause:** `[uPD72022]` "The SYNC command terminates display
  controller operation"; DSPON starts it again. vaeg's `exec_sync` left
  `tsp.dspon` set.
- **Correction:** SYNC clears `tsp.dspon`; sprites stay as they are (the
  data sheet stops the sprite controller only with DSPOFF).
- **Verification:** romless test (SYNC stops the text, DSPON restarts it,
  sprites untouched; fails without the fix); headless boots of the VA and
  VA2 ROM screens, PC-Engine at 24.8 and 15.98 kHz, V2 N88-BASIC and N mode
  still show their text; G256 keeps the text and V480PAT runs hide it, as
  on the PC-88VA2.
- **Task/evidence/commit:** [M104 task](../agents/tasks/M104_v3_display_timing.md),
  [measurements](pc88va-video-modes.md#12-measured-non-native-timings).
  Fix: [bf55c229](https://github.com/nakatamaho/vaeg/commit/bf55c2292e40dda45b9ddb839bec84b118f0f74a).

### M104 — frames taller than 400 rasters and non-native graphics windows

- **Symptom/scope:** V3 programs that reprogram the TSP frame (VIEW480,
  480-line and 15 kHz 240-line experiments) showed at most 400 rasters, so
  graphics lines past 400 were lost; 24.8 kHz line-doubled 200-line
  graphics kept advancing past line 200; at 15.98 kHz a top blanking under
  37 showed all graphics lines. The PC-88VA2 shows the frame buffer to
  line 479, repeats line 200 when doubling, and loses `37 - TBL` lines.
- **Demonstrated cause:** the SDL canvas, texture and shadow were fixed at
  640 x 400 (`SCRNMNG_CANVAS_HEIGHT`), and the graphics renderer had no
  model of the display circuit's own line window; both against the
  M104 hardware measurements.
- **Correction:** the canvas grows to 400-480 rows with the frame
  ([631e3e98](https://github.com/nakatamaho/vaeg/commit/631e3e980a3883cd7b7a950a612ad206b9a79077)); the
  measured windows are applied per frame through
  `videova_graphics_window` ([ee21db2a](https://github.com/nakatamaho/vaeg/commit/ee21db2a2c953c8319d5fb8c68290401eaf0905d);
  follow-up for a top over 37 and RSM = 00:
  [2cfa871a](https://github.com/nakatamaho/vaeg/commit/2cfa871ae32e0a6e35f56f2ba87279bdaf210e99)).
- **Verification:** romless test (window values, delayed start and line
  repetition; fails with either rule disabled); headless V480PAT sweeps
  `A` and `B` reproduce the last graphics lines photographed on the
  PC-88VA2.
- **Task/evidence/commit:** [measurements](pc88va-video-modes.md#12-measured-non-native-timings),
  [M104 task](../agents/tasks/M104_v3_display_timing.md).

### M104 — N mode from the menu did not boot a disk in drive 1

- **Symptom/scope:** with Emulate > Z80 mode > N, N-BASIC started with
  `Ok` even with a disk in drive 1, while `NEW ON 1` from V1 S booted the
  same disk (maintainer report). Both models, N mode only.
- **Demonstrated cause:** `[ROM]` N-BASIC reads port 40h bit 3 at start-up
  (00CBh `IN A,(40h) / AND 8 / XOR 8`) and skips its disk boot when the
  bit is 1. vaeg's N mode reported the bit as 1 (SW7 OFF) for the whole
  session so that the VA2 ROM enters V1/V2 without a disk; `NEW ON 1` in
  V1 S sees 0.
- **Correction:** the bit is reported only from reset until the first
  compatible-mode entry, i.e. during the VA ROM's boot search.
- **Verification:** romless test (the bit is clear after the compat
  entry; fails without the fix); headless N mode on VA and VA2 with a
  disk whose boot sector writes text: before the fix N-BASIC `Ok`, after
  it the boot sector's text; without a disk N-BASIC still starts.
- **Task/evidence/commit:** [N-BASIC mode](v1v2-n-basic-mode.md#6-booting-directly-in-n-mode-implemented-decision-c9).
  Fix: [39e9df39](https://github.com/nakatamaho/vaeg/commit/39e9df3919902cd378851f710506896067a18bce).

### M103i — BEEP and port sound silent at low master volume

- **Symptom/scope:** with the master volume below about 21 (of 128) the
  buzzer and the port sound were silent while FM sound still played
  (maintainer report; found while checking the port 40h sound fix). All
  modes, SDL frontend.
- **Demonstrated cause:** the slider set the buzzer volume as
  `round(volume × 3 / 128)`, a 0–3 value; every volume up to 21 gave 0.
- **Correction:** the buzzer volume has 1/128 steps (`BEEP_level`), set
  in proportion to the master volume; full scale equals the old maximum.
- **Verification:** romless test (a low master volume keeps the buzzer
  audible; fails with the old rounding); a real-time audio capture of
  `BEEP` and `CMD SING` shows output at default volume.
- **Task/evidence/commit:** [M103i task](../agents/tasks/M103i_v1_mode.md#port-40h-sound-maintainer-report).
  Fix: [1f0d0c16](https://github.com/nakatamaho/vaeg/commit/1f0d0c16f1ad7bb766f270b7c3ac58f73b848de3).

### M103i — V1/V2 BEEP and port sound (CMD SING) were silent

- **Symptom/scope:** in V1/V2 mode, sound made through port 40h was
  silent: the buzzer switched by bit 5 (N-88 BASIC `BEEP`) and the port
  sound driven by bit 7 (the PC-8801mkII `CMD SING` extension). The real
  VA plays both (maintainer report). Both models.
- **Demonstrated cause:** `sysp_o040` stored the latch but did not model
  bits 5 and 7; the buzzer followed only 1CDh bit 3 (XBEEP). The VA
  technical manual 5.10.3 has the buzzer on when either bit is on, and
  5.10.4 has 40h bit 7 drive the speaker directly, enabled by 190h bit 4
  (FBEN). A headless run of the maintainer's `CMD SING` demonstration
  toggles bit 7 about 106,000 times.
- **Correction:** the buzzer takes either bit; FBEEP feeds its own level
  stream through the one-shot beep generator, gated by FBEN.
- **Verification:** romless test of both bits and the FBEN mask (fails
  without the change); maintainer listening check pending.
- **Task/evidence/commit:** [M103i task](../agents/tasks/M103i_v1_mode.md#port-40h-sound-maintainer-report).
  Fix: [fab15174](https://github.com/nakatamaho/vaeg/commit/fab15174b719f38e0c54c8076c7323b40eacf4f5).

### M103h — The V1/V2 cursor stayed at the top left on the original VA

- **Symptom/scope:** on the original PC-88VA model the cursor was shown in
  the top left corner in every V1/V2 mode (maintainer report). Original VA
  only; any software positioning the cursor with TSP CURS.
- **Demonstrated cause:** the TSP model ignored ACTSCR (16h) and CURS (1Eh).
  The original VA's ROM moves the V1/V2 cursor with CURS (traced: row 4,
  cells 2, 4, … while typing); the VA2 ROM writes the cursor sprite
  descriptor itself, so it was unaffected.
- **Correction:** ACTSCR records the split screen; CURS writes the dot
  position of its row and column into the cursor sprite descriptor.
- **Verification:** for the same cursor positions the original VA now gets
  exactly the descriptor values the VA2 ROM writes (Y 40, X 0 and 32), and
  the cursor follows typed text; V3 BASIC and PC-Engine cursors unchanged;
  the romless test fails without the change.
- **Task/evidence/commit:** [M103h task](../agents/tasks/M103h_v1v2_nbasic.md#third-maintainer-check).
  Fix: [4613d9ec](https://github.com/nakatamaho/vaeg/commit/4613d9ec2775df0248d1ecd67689a3d51cff9337).

### M103h — The original VA ignored the V1/V2 selection

- **Symptom/scope:** on the original PC-88VA model, selecting V1 (Emulate >
  Z80 mode) still booted N-88 BASIC Version 2.x (maintainer report:
  V1 H/V1 S had no effect on VA, unlike VA2). Original VA model only.
- **Demonstrated cause:** port 150h (system mode, active low) was never
  initialised. The VA2 ROM sets it through port 1C6h from memory switch
  B1FC5h bit 0 (F000:12E4); the original VA's ROM reads 150h without
  writing 1C6h (F000:0A77), so it saw an unset value and took V2.
- **Correction:** reset starts port 150h from B1FC5h bit 0; the VA2 ROM
  rewrites the same value. How the original VA hardware chooses the mode
  is not documented (decision C8).
- **Verification:** with V1 selected the original VA now boots N-88 BASIC
  Version 1.9 (before: 2.4) and V2 still boots 2.4; the romless test reads
  port 150h after reset and fails without the change.
- **Task/evidence/commit:** [M103h task](../agents/tasks/M103h_v1v2_nbasic.md#second-maintainer-check).
  Fix: [827a3a67](https://github.com/nakatamaho/vaeg/commit/827a3a6799a0868ad80a6a5fc3b844c750d0e9df).

### M103h — Saved backup memory lost its memory switches at every boot

- **Symptom/scope:** with a saved backup-memory file, the VA2 ROM restored
  the default memory-switch record (B1FC0h–B1FC7h) at every boot, so
  settings stored there did not survive a restart; the RAM-size byte
  B1FC4h reverted from 64h to 63h. All modes, whenever backup memory is
  saved.
- **Demonstrated cause:** at reset the ROM sets bit 7 of B1FC6h, sums the
  record and compares the sum with B1FCDh (F000:23B7); it recomputes bit 7
  from the V1/V2 selection afterwards, leaving 79h after a V2 boot.
  `bkupmemva_sync_mainram` summed the saved 79h, so the checksum differed
  by 80h and the ROM's restore path (F000:23F9) ran (traced byte writes).
- **Correction:** the checksum is computed with B1FC6h bit 7 set.
- **Verification:** three boots in a row with one backup file keep the
  record unchanged (before: restored on the second); the romless test fails
  with the old rule.
- **Task/evidence/commit:** [M103h task](../agents/tasks/M103h_v1v2_nbasic.md#mode-selection-scope-item-1).
  Fix: [d7257d77](https://github.com/nakatamaho/vaeg/commit/d7257d77122fa42f857c1ab8eec321bf3bae73cb).

### M103g — Interrupts were not delivered through short EI windows in V1/V2 mode

- **Symptom/scope:** in the PC-8801mkIISR demonstration's winter scene the
  music did not start with the scene and played only briefly at its end
  (maintainer report). Any V1/V2 software that keeps interrupts disabled
  most of the time and enables them only briefly; native V3 code is not
  affected.
- **Demonstrated cause:** the scene scrolls GVRAM with `DI / LDDR / EI`
  twenty times per frame. The machine arbitrates interrupts only between
  CPU time slices (`pic_irq`) and only while interrupts are enabled; the
  native `STI` ends the slice one instruction later when a request waits,
  compatible-mode `EI` did not. A counter showed the sound timer raising
  about 75 requests per second while none was delivered for about 14 s,
  with the 8214 holding the request and the CPU sampled in the `LDDR`.
- **Correction:** when compatible-mode code sets IFF1 and a request is
  pending, the slice ends one instruction later, as for `STI`.
- **Verification:** in the same scene every request is now accepted (the
  counters match); the romless 8214 test fails without the change. Audible
  confirmation is part of G103g.
- **Task/evidence/commit:** [M103g task](../agents/tasks/M103g_v1v2_semigraphics_and_sound.md#sound-timing-scope-item-3).
  Fix: [01381a9f](https://github.com/nakatamaho/vaeg/commit/01381a9f2b9102fd6533ae8fd0203652f4be2711).

### M103f — V3 leftovers in GVRAM plane 3 showed through V1/V2 graphics

- **Symptom/scope:** after running a V3 game and resetting into V1/V2
  mode, V2 BASIC graphics (after `PAINT`) and the PC-8801mkIISR
  demonstration showed stray dots (maintainer report, G103d/G103e check).
  Multiplane 4 bit/pixel display, V1/V2 mode and any V3 software that
  clears 110h bit 7.
- **Demonstrated cause:** the multiplane 4 bit/pixel renderer always
  included plane 3, ignoring 110h bit 7 (G3MSK, plane 3 screen switch).
  The VA2 ROM sets 110h to 7F47h for V1/V2 (G3MSK clear, as BNN 8.3.2
  requires), and 88-mode software cannot reach plane 3, so earlier V3
  contents stayed visible. The self-test shows plane 3 data reaching the
  pixel with G3MSK clear.
- **Correction:** plane 3 is masked out of 4 bit/pixel pixels while G3MSK
  is clear.
- **Verification:** the romless self-test sets plane 3 data and checks the
  pixel with G3MSK clear and set; it fails without the mask. The reported
  V3 game was not run here; confirmation with it is part of the gate.
- **Task/evidence/commit:** [M103f task](../agents/tasks/M103f_v1v2_text_and_media.md#gate-feedback).
  Fix: [0a5cb5c9](https://github.com/nakatamaho/vaeg/commit/0a5cb5c98889b390b60b8f6df5bbaadfc8b1b041).

### M103e — D88 tracks were cut short by track 0 data read as pointers

- **Symptom/scope:** a PC-8801MA2 2HD disk hung while loading
  N88-日本語BASIC: a 26-sector read of cylinder 4, head 1 ended after 17
  sectors with "No Data", and the loader retried forever. Any D88 image
  with a 160-entry track table, where one of entries 160–163 decodes to an
  offset inside the image, is affected for the track containing that
  offset, in every mode.
- **Demonstrated cause:** the loader reads 164 track pointers, but such
  images start track 0 at 2A0h. Entry 160 is track 0's first sector ID
  (C=0 H=0 R=1 N=0), read as 10000h; `nexttrackptr` took it as the end of
  the track starting at EE40h, so `d88trk_read` loaded only 4544 bytes and
  sector 18 onward was not found (FDC trace and image table dump).
- **Correction:** the first track is the lowest entry 0–159 at or above
  2A0h; entries at or beyond it are ignored in memory. The header bytes
  are not modified.
- **Verification:** the disk now loads N88-日本語BASIC and runs its
  demonstration; the romless self-test builds a 160-entry
  image and fails without the fix, and a 164-entry image keeps entry 160.
- **Task/evidence/commit:** [M103e task](../agents/tasks/M103e_v1v2_demo_compatibility.md#ma2-demo).
  Fix: [4e1c7a0d](https://github.com/nakatamaho/vaeg/commit/4e1c7a0d372b283e80f71dbb1fc8f02eca4fc882).

### M103d — Graphics statements corrupted the text screen and restarted V2 BASIC

- **Symptom/scope:** in V1/V2 N-88 BASIC, `LINE` drew its dots into the
  text screen as stray characters, and a following graphics statement such
  as `CIRCLE` restarted BASIC at its `How many files` prompt. V1/V2 mode
  only; V3 software never uses ports 34h/35h.
- **Demonstrated cause:** BASIC's plotting code selects extended GVRAM
  access (port 32h bit 6), which vaeg did not model, so its writes reached
  main RAM and the 88-mode TVRAM window. In addition the VA2 ROM's text trap
  handler saves ports 34h/35h with `IN` and restores them with `OUT`; vaeg
  returned FFh, so the restore set 35h GAM and the next `LINE` mapped
  C000h–FFFFh, including BASIC's stack at E5xxh, to GVRAM (trace and ROM
  disassembly in the task).
- **Correction:** extended access with the per-plane ALU, latch and
  comparison reads, GAM mapping, and 34h/35h reading back the last value
  written.
- **Verification:** the drawn figures appear in GVRAM in the expected
  colours and `POINT` returns them; the romless self-test fails when the
  read-back or the comparison read is removed; the V2 BASIC acceptance test
  draws and paints a circle and round-trips a program through the disk.
- **Task/evidence/commit:** [M103d task](../agents/tasks/M103d_v1v2_graphics_and_disk.md#extended-access-scope-item-1).
  Fix: [e3ef809c](https://github.com/nakatamaho/vaeg/commit/e3ef809c8a3fbb788f2a051d1da7580a7490af73).

### M103c — Alternate registers started at zero instead of all ones

- **Symptom/scope:** after a hardware reset, Z80 `AF'` and `BC'` (and
  `DE'`/`HL'`) read `0000h` in compatible mode; a real PC-88VA2's Debug 8800
  `x` command in V1/V2 mode shows `A'=FF`, `F'=MZ-H-ENC`, `B'=FFFF` on a path
  where no code writes them. Visible to any compatible-mode code that reads
  the alternate set before writing it.
- **Demonstrated cause:** M103a chose zero for the hardware-reset value as an
  unmeasured policy; the §17.2 real-machine dump disagrees, and vaeg running
  the same ROM path reproduces every other field of that dump.
- **Correction:** hardware reset sets all four pairs to `FFFFh`. Power-on
  versus warm-reset behaviour and the `DE'`/`HL'` values are not measured.
- **Verification:** vaeg's V1/V2 `mon` → `x` output now equals the real
  dump in every field; the adapter self-test fails with the old value; full
  local CTest without failures (108 entries, two skipped).
- **Task/evidence/commit:** [M103c task](../agents/tasks/M103c_v1v2_interrupts_and_text.md#alternate-register-reset-value-maintainer-decision),
  [CPU document §17.2](upd9002-upd70008-mode.md).
  Fix: [13a3431a](https://github.com/nakatamaho/vaeg/commit/13a3431a0502663258a0251841b8430f1ee561c7).

### M103c — US-layout symbols were lost in matrix-scanning software

- **Symptom/scope:** with the US 101 host layout, symbols that the layout
  produces by synthetic taps or SHIFT chords (and Enter) did not reach V1/V2
  N-88 BASIC; JIS typing and V3 software were unaffected. Any guest that
  reads the key matrix (ports 00h–0Eh) once per frame is affected.
- **Demonstrated cause:** `keyboard_send` updated the matrix immediately for
  both the press and the release of a tap sent in one host event, so the key
  was never down when the VRTC handler scanned the matrix.
- **Correction:** a release becomes visible only after its key has been down
  across two VRTC starts; following events keep their order behind it and
  are applied at the start of VRTC. The keyboard controller FIFO is unchanged.
- **Verification:** a local host-event run with the US layout typed
  `@=':+*()"_` into BASIC with the fix and nothing without it; a
  `vaeg_romless_tests` case fails when events are applied directly; full
  local CTest without failures (108 entries, two skipped).
- **Task/evidence/commit:** [M103c task](../agents/tasks/M103c_v1v2_interrupts_and_text.md#us-layout-keys-in-v1v2-g103c-feedback).
  Fix: [2d5e471b](https://github.com/nakatamaho/vaeg/commit/2d5e471be95ccd0eaca804d85a71fd2bb17f4e72).

### M103c — Builds without tests failed after the M103b merge

- **Symptom/scope:** every configuration with `VAEG_ENABLE_TESTS=OFF`
  (`linux-release`, `mingw-release`, the static Windows container build)
  failed to compile `sdl2/selftest.c` with `upd9002_iotrap` undeclared, on
  `main` from the M103b merge until this fix. Test-enabled presets, which
  all local and CTest runs used, were unaffected.
- **Demonstrated cause:** the unconditional V1/V2 state-section test added in
  M103b uses `upd9002_iotrap`, but its header was included only inside the
  `VAEG_UPD780_INTEGRATION_TESTING` block.
- **Correction:** include `io/upd9002_regs.h` unconditionally.
- **Verification:** `linux-release` builds and its romless smoke passes; the
  static Windows container build succeeds; full CTest on `linux-ci-gcc`
  without failures (108 entries, two skipped).
- **Task/evidence/commit:** [M103c task](../agents/tasks/M103c_v1v2_interrupts_and_text.md#builds-without-tests).
  Introduced by [667dddd4](https://github.com/nakatamaho/vaeg/commit/667dddd4c8a75aae33144ed26a8ae74ec798ecc5);
  fix: [5c319d28](https://github.com/nakatamaho/vaeg/commit/5c319d28c8da441b0bd82359803b9476eb62c8a0).

### M103b — FDD interface fast transfer read garbage from port FDh

- **Symptom/scope:** a PC-8801-style disk loader using the 8255 fast
  protocol (main ports A and B both input) read header words `FF00h`
  and then waited forever. Affects any guest code that reads main port
  FDh or writes main port FCh; V3 transfers were unaffected.
- **Demonstrated cause:** of the four cross-wired 8255 data paths only
  main B→sub A and sub B→main A were connected; the main side also had no
  `IN FDh`/`OUT FCh` handlers, so sub port A output never reached the main.
- **Correction:** connect sub A→main B and main A→sub B through the
  existing callbacks and attach the missing main handlers. Saved `_I8255`
  layouts are unchanged.
- **Verification:** a production-seam test exchanging distinct bytes on
  all four paths fails without the fix and passes with it (`vaeg
  --selftest`); full local CTest has no failures (106 entries, one external
  SST skipped). Integration BASIC then receives a valid header and
  completes the transfer; BASIC boot completion is not yet established.
- **Task/evidence/commit:** [M103b FDD fast-transfer data path](../agents/tasks/M103b_v1v2_mode_plumbing.md#fdd-fast-transfer-data-path).
  Fix: [331e6759](https://github.com/nakatamaho/vaeg/commit/331e6759a20de2a04b98554d98238a8f8c605001).

### M103b — Memory-mode control readback ignored guest writes

- **Symptom/scope:** port `153h` bit 6 always read as V3 even after the
  firmware cleared it before BRKEM2, including word I/O at port `152h`.
- **Demonstrated cause:** `memctrlva_o153` discarded bit 6 and
  `memctrlva_i153` unconditionally ORed `40h` into the result.
- **Correction:** latch the inverted mode request independently of CPU
  execution mode, return it on reads, and clear the request on reset.
  A separate optional `MEM88MODE` state section avoids changing the old
  `MEMORYVA` layout. This fixes readback only: the 88-mode address decoder
  and successful BASIC execution remain pending.
- **Verification:** production byte/word I/O and reset regression passes;
  full local CTest has no failures (106 entries, one external SST skipped).
  Full state-file round trips remain unverified.
- **Task/evidence/commit:** [M103b implementation progress](../agents/tasks/M103b_v1v2_mode_plumbing.md#implementation-progress),
  [automatic handoff traces](v1v2-mode-plan.md#52-bounded-automatic-selection-traces).
  Fix: [cd7d16e4](https://github.com/nakatamaho/vaeg/commit/cd7d16e4c92ee8ff4c0ef8017cb4db93100f3b95).

### M103a — CALLN round trip set the compatible N flag

- **Symptom/scope:** after a native handler entered by `CALLN` (or by an
  interrupt taken in compatible mode) returned with `IRET`, compatible F
  bit 1 (N) read as one and bits 3/5 as zero, whatever F held before. On a
  real PC-88VA2, `CALLN 91h` returns F unchanged (00h stays 00h, C5h stays
  C5h); vaeg returned 02h and C7h.
- **Demonstrated cause:** the native `IRET` normalises every restored frame
  with `(flag & 0FD7h) | F002h`, including frames that resume compatible
  mode, whose low byte is the compatible F.
- **Correction:** when the `IRET` resumes compatible mode, bits 1, 3 and 5
  of the frame are kept; native returns are unchanged. Bits 3/5 are policy,
  not measured.
- **Verification:** the M103a ALTPRB real-machine run; the adapter self-test
  (`XOR A`, `CALLN`, `IRET`, F=44h) fails with the old masking and passes;
  full local CTest without failures (106 entries, one external SST skipped).
- **Task/evidence/commit:** [M103a ALTPRB results](../agents/tasks/M103a_alternate_register_storage.md#altprb-results-and-the-f-bit-1-correction),
  [ALTPRB outputs](../agents/reports/m103a_altregs_qa/README.md).
  Fix: [5ed797b2](https://github.com/nakatamaho/vaeg/commit/5ed797b28bb413af27e02ba458d4d8444e6ed982).

### M103a — States saved in compatible mode could not be resumed

- **Symptom/scope:** loading a state saved while compatible code (for
  example CP/MVA at `A>`) waited in a native handler entered by `CALLN`
  or by an interrupt hung the guest and then crashed; the PC-Engine BIOS
  reported a disk error. Present since M76 (reproduced at the M102 merge).
  States saved in native mode were unaffected.
- **Demonstrated cause:** UPD9CPU export/import skips the two padding bytes
  that hold the execution mode and the return-pending flag, and the return
  SP was a core static that was never saved. After loading, the flag was
  clear, the UPD9Z80 blob was skipped, and the handler's IRET returned into
  the Z80 code as native code.
- **Correction:** a new optional `UPD9MODE` section (mode, flag, return SP)
  between UPD9CPU and UPD9Z80. Older files without it whose UPD9Z80 payload
  shows active compatible code are refused with an explicit message, since
  the missing data cannot be reconstructed; native-mode older files load.
- **Verification:** headless CP/MVA save/load at `A>` lists the directory
  after loading in the same and in a fresh process; an end-to-end
  `vaeg_romless_tests` case and the adapter self-test; full local CTest
  without failures (106 entries, one external SST skipped).
- **Task/evidence/commit:** [M103a compatible-mode state save/load](../agents/tasks/M103a_alternate_register_storage.md#compatible-mode-state-saveload).
  Fix: [777d385a](https://github.com/nakatamaho/vaeg/commit/777d385a698e4a15acb59ca1c9ef1bb869b855d6).

### M99z40 — Small CRT windows overemphasize RGB-mask interference

- **Symptom/scope:** x1 and x2 CRT presentation could show conspicuous
  vertical RGB-mask interference and moire, even though the source pixels and
  scanline treatment were otherwise sharp.
- **Demonstrated cause:** the mask is a three-column raster pattern. At small
  output scales its contrast is not sufficiently resolved by the available
  output pixels, so the mask pattern beats with the displayed content.
- **Correction:** apply an automatic mask-intensity profile of 0.15 at x1,
  0.20 at x2, and 0.30 at x3 or larger. The profile changes mask contrast
  only; source padding, texel copies, scanline averaging and raw capture are
  unchanged. Manual mask control remains available in CRT settings.
- **Verification:** macOS arm64 build, focused librashader tests, ROM-less
  selftest, encoding/EOL/case checks and diff validation pass. Physical visual
  comparison at x1/x2/x3 remains a maintainer check.
- **Task/evidence/commit:** [M99z40 report](../agents/reports/m99z40_crt_mask_profile.md).
  Fix: [6cf059bb](https://github.com/nakatamaho/vaeg/commit/6cf059bb3c57a4bb0726ae37a6ae31d5d0faac94).

### M99z28 — Inset CRT viewports produce vertical mask bands

- **Symptom/scope:** the default CRT shows broad vertical bands when the guest
  viewport occupies only part of the native output target.
- **Demonstrated cause:** `vTexCoord * OutputSize` incorrectly treats the
  target dimensions as the viewport dimensions. This compresses the nominal
  pixel mask. A 640px viewport in a 1000px target reproduces a 24px beat.
- **Correction:** derive mask coordinates from `gl_FragCoord.xy` (D3D11
  `SV_Position`). Image sampling, curve, padding, scanline AA and raw capture
  are unchanged; the correction does not blur the guest image.
- **Verification:** actual inset-viewport EGL raster tests for all four masks,
  controlled old-coordinate negative test, exact unmasked-image A/B,
  GLSL/HLSL compilation, metadata and macOS ON/OFF tests. Corrected physical
  D3D11 display remains a maintainer check; software rendering is not that gate.
- **Task/evidence/commit:** [M99z28 report](../agents/reports/m99z10_renderer_settings.md#m99z28--raster-anchored-rgb-mask).
  Fix: [dadbd38f](https://github.com/nakatamaho/vaeg/commit/dadbd38fafcac017685239513a0cfe34b0d6e4ff).

### M99z27 — CRT AA mask compilation fails on D3D11

- **Symptom/scope:** the M99z26 default preset fails filter-chain creation on
  Windows; native pass-through remains active.
- **Demonstrated cause:** the maintainer's D3DCompile diagnostic is X3500,
  `array reference cannot be used as an l-value; not natively addressable`.
  The AA mask used a dynamically indexed vector write, `mask[channel]`.
  GLSL validation alone did not detect this D3D11 compilation restriction.
- **Correction:** replace that write with constant RGB component assignments;
  leave scanline AA, color equations, texture taps and raw capture unchanged.
- **Verification:** mask/source regression, GLSL and HLSL round-trip compilation,
  all-mask software-raster parity, runtime metadata, macOS ON/OFF tests and
  MinGW compilation. A real-runtime WARP probe is provided; local Wine 8
  cannot load the pinned DLL because `bcryptprimitives.dll` is absent.
  Corrected physical D3D11 playback is still a maintainer check, not a PASS.
- **Task/evidence/commit:** [M99z27 report](../agents/reports/m99z10_renderer_settings.md#m99z27--d3d11-mask-compilation-and-pass-through).
  Fix: [c3efc946](https://github.com/nakatamaho/vaeg/commit/c3efc946799a33e00f6ac739b240711bf8b626f5).

### M99z26 — CRT scanlines alias into broad horizontal bands

- **Symptom/scope:** at small/non-integer display sizes the default CRT
  produced broad horizontal bands, even with curvature disabled.
- **Demonstrated cause:** point-sampled periodic beam brightness aliases when
  the source-row/output-pixel ratio cannot resolve the scanlines. A neutral
  410-row synthetic input rendered to 400 pixels reproduces a 40px beat.
- **Correction:** the VAeg CRT AA pass integrates the brightness envelope
  over the local pixel footprint and fades unresolved contrast at 2-4 pixels
  per source row. Original color weights/kernel, padding and raw QA remain.
  The audited external shader is retained unchanged.
- **Verification:** production float-math integral/oracle tests, EGL/llvmpipe
  raster comparisons, actual runtime metadata, shader compilation, macOS
  ON/OFF and MinGW builds. No physical Windows GPU success claimed.
- **Task/evidence:** [M99z26 report](../agents/reports/m99z10_renderer_settings.md#m99z26--scanline-brightness-antialiasing).
  Fix: [058e238c](https://github.com/nakatamaho/vaeg/commit/058e238cb113ed8da9ae57895e09eba13944ad65).

### M99z24 — Pre-CRT size adjustment blurred source dots

- **Symptom/scope:** SCREEN_SIZE below 100 softened the image before CRT;
  the maintainer confirmed that 100 restored sharpness.
- **Cause:** the owned size pass linearly sampled a scaled image into a
  source-sized target, blending original neighboring pixels before CRT.
- **Correction:** integer black padding with 1:1 row copies, then a texel-copy
  shader and the unchanged CRT pass. Preserve aspect and symmetric margins;
  sizing is quantized. Raw QA and unprocessed capture remain unchanged.
- **Verification:** byte-exact source/border tests in both formats/origins,
  runtime metadata + fake-presenter retry integration, shader compilation,
  macOS ON/OFF and MinGW builds. Physical Windows visual confirmation pending.
- **Task/evidence:** [M99z24 report](../agents/reports/m99z10_renderer_settings.md#m99z24--pixel-preserving-padding-before-crt).
  Fix: [6bcda1e0](https://github.com/nakatamaho/vaeg/commit/6bcda1e02de3aae94b1605a01cd1c93e69f1b70d).

### M99z22 — CRT settings bypassed main configuration controls

- **Symptom/scope:** CRT parameter changes used a hard-coded standalone file,
  separately from the `--cfg` destination and `--no-cfg` persistence policy.
- **Cause:** both the GUI and presenter unconditionally supplied the separate
  parameter-state filename to the file writer, outside `ini.c`'s controls.
- **Correction:** bind a session buffer stored as `NativeCRTParameters` in the
  main configuration and use the existing save policy. Old state is ignored,
  with no import or deletion as requested by the maintainer.
- **Verification:** bounded transactional codec tests, main-ini round-trip,
  disabled persistence tests and local feature-on/off plus MinGW builds.
- **Task/evidence:** [M99z22 report](../agents/reports/m99z10_renderer_settings.md#m99z22--crt-parameters-in-the-main-configuration).
  Fix: [d8105e3c](https://github.com/nakatamaho/vaeg/commit/d8105e3c8da3d10f958756b9e1b35a4b2a404eb1).

### M99z20 — Default CRT preset failed parameter enumeration

- **Symptom/scope:** the M99z18 bundled two-pass CRT preset stopped working
  with "shader parameter enumeration failed". The shared librashader 0.12.0
  preprocessor is affected; reproduced locally using its official macOS runtime.
- **Demonstrated cause:** the VAeg size shader began with its BSD comment,
  rather than `#version 450`. The actual C API returned
  `PreprocessError(MissingVersionHeader)`; standalone glslang had accepted it.
- **Correction:** put the required version directive first without changing
  the license notice or shader math. Refresh distribution hashes and expose
  runtime error details in the GUI instead of hiding them behind a generic error.
- **Verification:** actual C API enumerates all nine parameters after the fix;
  adding just a leading comment to a passing temporary fixture reproduces the
  exact MissingVersionHeader error. Focused local builds/tests pass; physical
  Windows GPU revalidation remains pending.
- **Task/evidence:** [M99z20 report](../agents/reports/m99z10_renderer_settings.md#m99z20--librashader-version-header-regression).
  Fix: [0730d507](https://github.com/nakatamaho/vaeg/commit/0730d507e44a4e5fc4eb4d827763b5b93cbdabcf).

For every new entry, record:

- observed symptom and affected model/platform;
### Screen-text Copy included horizontal guard cells and mispaired kanji

- **Status:** fixed in the hotfix commit.
- **Symptom:** copying a VA directory screen could append the next row's first
  two characters at the right edge. Japanese text also became intermittently
  displaced when half-width and kanji cells were mixed.
- **Root cause:** the Copy path used the frame width value directly even though
  the VA renderer adds two horizontal guard cells, and it treated the HCCODE
  right-half marker independently instead of consuming a matching left/right
  pair. Shift-JIS trail selection must use JIS row parity, not the screen
  column parity.
- **Correction:** Copy now limits rows to the rendered 80-/40-column viewport,
  collapses matching HCCODE left/right pairs into one kanji, and retains the
  JIS-row-parity Shift-JIS conversion.
- **Verification:** MinGW cross-build completed successfully after the change;
  the copy width and pair handling mirror `vram/maketextva.c` and the
  existing TVRAM diagnostic decoder's HCCODE pair contract.
- **Evidence:** [Copy implementation](../../sdl2/gui/gui.cpp#L295).
- **Commit:** [6bbb8429](https://github.com/nakatamaho/vaeg/commit/6bbb842990b0503601df5aa933557f28960da30b).

- demonstrated root cause, clearly separated from rejected hypotheses;
- correction and compatibility boundary;
- automated and human verification actually performed;
- milestone/task document and fixing commit;
- status: `fixed`, `accepted parity correction`, `open`, or `reverted`.

Do not mark a defect fixed solely because a plausible code difference was
found. If the human reproduction still fails, retain the finding as a
separate parity correction or move it to Open Defects.

## Fixed Defects

### M191 — Japanese text in the Web notices could decode as Windows-1252

- **Symptom/cause:** the Web page linked to UTF-8 plain text with no encoding
  declaration when served by `python3 -m http.server`. Browsers could decode
  Japanese notices using their fallback encoding.
- **Correction:** publish a UTF-8 HTML document with an early charset declaration
  and literal, escaped notice text, including the SDL2 port supplements.
- **Verification:** the [generator test](../../tests/frontend/test_third_party_licenses.py)
  covers Japanese text and escaping. The [M191 task](../agents/tasks/M191_pages.md)
  records byte comparisons against the staged document.
- **Fix:** [f0b60e65](https://github.com/nakatamaho/vaeg/commit/f0b60e65ef593e2e7c252638a02c724e59916f6a).

### M191 — Web menus rendered smaller than their logical hit areas on HiDPI

- **Symptom/scope:** the maintainer reported tiny UI on a 4K browser display.
- **Demonstrated cause:** SDL2 creates a DPR-sized drawable, but the ImGui
  SDLRenderer2 backend passes window-space vertex positions to SDL unchanged.
  Scaling its clip rectangles is not a vertex transform. At unit renderer
  scale a 16-unit glyph spans 16 backing pixels even on a 2x drawable.
- **Correction:** on Web only, apply the framebuffer scale to the SDL renderer
  around the ImGui draw, then restore it. Keep SDL input in window units and
  constrain the canvas proportionally to the available browser space.
- **Verification:** [M191 investigation and local checks](../agents/tasks/M191_pages.md#web-版の-hidpi).
  Actual browser sizing and hit testing await the gate.
- **Fractional-scale follow-up:** SDLRenderer2's integer viewport save/restore
  could truncate the full output viewport used by the next guest draw (e.g.
  961 pixels to 959). After restoring the scale, reset the Web viewport to
  the actual output dimensions: [758e7a94](https://github.com/nakatamaho/vaeg/commit/758e7a944891376e727d838c26b59c6c79b206d5).
- **Fix:** [88d95fb6](https://github.com/nakatamaho/vaeg/commit/88d95fb6454b27b5ea9697c884f964b3238ab9cb).

### M191 — About omitted the licenses of the embedded default fonts

- **Symptom/scope:** desktop About and the derived Web notices credited Dear
  ImGui but not its embedded ProggyClean and ProggyForever fonts.
- **Demonstrated cause:** the GUI calls `AddFontDefault`; `imgui_draw.cpp`
  embeds both fonts, while the shared CMake notice list lacked their entry.
- **Correction:** register the font copyrights and MIT terms unconditionally.
- **Verification:** the [embedding test](../../tests/frontend/test_third_party_licenses.py)
  compares the complete font notice with the generated entry with CRT on and off.
- **Milestone/task/commit:** [M191 task](../agents/tasks/M191_pages.md),
  [82ef942e](https://github.com/nakatamaho/vaeg/commit/82ef942e15c8d7b3290e2097bafa6ae0dfda92ec).

### M144 — port 70h reset to 80h instead of 00h

- **Symptom/scope:** V3-mode software reading port 70h after power-on got
  80h in vaeg; PC-88VA and PC-88VA2 hardware return 00h (V1V2PORT), as V2
  N88-BASIC also shows.
- **Demonstrated cause:** `memctrlva_reset()` set the RAM-window origin to
  80h by policy (decision M2).
- **Correction:** the origin resets to 00h.
- **Verification:** V1V2PORT on both machines; selftest and ctest; the VA/VA2
  V3 and V1/V2 boots, MS-DOS 4.0, the PC-8801mkIISR demonstration, N mode,
  the PC-8801MA model and Testament still start.
- **Milestone/task/commit:** M144,
  [M144 task](../agents/tasks/M144_v1v2_port_decode.md),
  [9b468201](https://github.com/nakatamaho/vaeg/commit/9b4682010ddedef4c2ff9ab60354233e654e2303).

### M142 — host-sized DISK records prevented cross-host state loading

- **Symptom/scope:** #76: Windows and POSIX states fail the DISK section
  check because their native path fields have different widths.
- **Demonstrated cause:** `STATDISK` was written as `sizeof(struct)` with
  `path[MAX_PATH]`: Windows 260 bytes, Linux 4096, macOS 1024; ten records
  consequently occupy different section sizes. Original host paths also do
  not necessarily exist on the receiving host.
- **Correction:** DISK v1 has ten explicit 4108-byte little-endian records:
  4096 path bytes, a 32-bit read-only/D88-image field, four date bytes, three
  time bytes and a reserved byte. No native structure layout is serialized.
  The reader also accepts the three historical v0 widths. A shared frontend
  resolver serves both GUI and debug loads, using existing paths or unique
  same-basename files in configured media folders, with no recursive search
  or private-name table. Missing/ambiguous media remain disk-change warnings;
  an overlong unmapped path is not truncated into another filename.
- **Verification:** native full selftest writes a real two-image D88 state,
  loads independent v1 and Windows/macOS/Linux v0 fixtures through preflight
  and actual load, remaps Windows-style paths and preserves disk index and
  read-only flags. Five single-mutation negatives require exact stable
  version/size/path/flags error codes and nondestructive rejection. These are
  cross-layout fixtures, not a claim of native Windows/Linux execution.
- **Evidence/task:** [M142](../agents/tasks/M142_runtime_portability.md),
  [verification checkpoint](../agents/reports/m142_runtime_progress.md),
  [later save audit](../agents/reports/m142_save_portability_audit.md)
  (four new-process macOS layout restores, induced missing-media warning and
  exact version rejection; genuine foreign-producer exchange still NOT_RUN).
- **Fixing commit:**
  [033992d943409d607a9931b9ba90096449708ce5](https://github.com/nakatamaho/vaeg/commit/033992d943409d607a9931b9ba90096449708ce5).

### M141 — TSP sprites shown without DSPON, with no line limit; TVRAM without waits

- **Symptom/scope:** a program that sent SYNC and SPRON but no DSPON showed
  its sprites in vaeg and none on the PC-88VA and PC-88VA2; vaeg drew every
  sprite of a raster line, where the machines drop those beyond about 300
  bytes of image; SPROV returned nothing (the program read FFh); CPU word
  accesses to TVRAM ran at main RAM's speed, about 2.5 times as fast as on
  the machines; the status's VB on the VA lasted a quarter of the
  machine's; a SPRON took 0.7 times as long. A port using the hardware
  sprites, tuned in vaeg, would have shown nothing and run slower on the
  machines (issue #67).
- **Demonstrated cause:** TSPSPR (demos/tsp-sprites) photographed on both
  machines: SYNC stops the sprites until DSPON; a line's limit counts image
  bytes plus about 4 a sprite (same bytes, same count, monochrome or 16
  colours); TVRAM words cost about 13 (VA) / 12 (VA2) clocks more and bytes
  nothing; the VA's VB is about 23 rasters whatever the SYNC; vaeg had no
  model of any of these, nor SC, SPROV's result, OBF or IBF.
- **Correction:** `makesprva.c` shows sprites only while `dspon`, draws a
  line's sprites from the front while they fit 300 bytes (4 a sprite), and
  reports collisions and HSPN sprite-over to SC and SPROV; `tsp.c` returns
  SPROV through 146h with OBF, holds IBF after each byte (814 / 884 clocks)
  and extends the VA's VB to 23 rasters; `memoryva.c` charges TVRAM word
  accesses. The test `idp_m69_status_composition` reads the status after
  the IBF hold.
- **Verification:** TSPSPR in vaeg divided by the photographs: TVRAM word
  rows 0.97-1.01 (VA) and 1.01-1.03 (VA2), VB rows 0.99-1.06, SPRON 1.00,
  sprites a line within one of the photographs for all six kinds; selftest
  `VA sprite line` (16th sprite of 16 bytes dropped, none without DSPON,
  a collision reported); ctest 120/120. Open: the VA2's TVRAM writes in VB
  (row Q 1.45).
- **Milestone/task/commit:** M141,
  [M141 task](../agents/tasks/M141_tsp_sprite_timing.md),
  [442364c1](https://github.com/nakatamaho/vaeg/commit/442364c162ae1a6f520c51d9896c78a18eb76650).

### M139 — PC-8801 models ignored the whole-screen reverse with monochrome graphics

- **Symptom/scope:** on the PC-8801 models from `extra/`, the
  PC-8801mkIISR demonstration's CARIGRAPH was white lines on black; on a
  real PC-8801mkIISR it is black lines on white, as on the VA (recording
  reported on PR #31, 2026-10-25).
- **Demonstrated cause:** M129 ignored `SYNC.RV` on PC-8801 models while
  port 31h selected monochrome graphics, based on an earlier recording that
  showed the scene white on black.
- **Correction:** `SYNC.RV` applies on every machine and in every graphics
  mode (V1/V2 decision X9).
- **Verification:** selftest `TSP SYNC reverse` (the PC-8801 monochrome case
  now expects the reverse); the demonstration on the PC-8801mkIISR model.
- **Milestone/task/commit:** M139,
  [M139 task](../agents/tasks/M139_rv_all_machines.md),
  [47a84768](https://github.com/nakatamaho/vaeg/commit/47a847688d0ad695f741055e6ff38d6d6ed73de3).
### M138a — the Windows-native build failed on a Japanese system

- **Symptom/scope:** the MSYS2 MINGW64 build on Japanese Windows stopped in
  `tools/release/build-static-librashader.py` with a decode error.
- **Demonstrated cause:** the script read UTF-8 license files and Cargo
  output with Python's default encoding, the locale code page (cp932).
- **Correction:** every text read, write and command output names UTF-8;
  BUILD.md documents MSYS2's rustup (the build needs Rust 1.88.0 exactly).
- **Verification:** the reporter checked out the M138 branch and its MSYS2
  MINGW64 build completed (gate G138a).
- **Milestone/task/commit:** M138a (first numbered M138),
  [M138a task](../agents/tasks/M138a_msys2_native_build.md),
  [f4ff0629](https://github.com/nakatamaho/vaeg/commit/f4ff0629355882f67f63979643e336fc5d8f617b).
### M139 — ROM-substituted MA exposed the VA main-CPU flag identity

- **Symptom/scope:** neutral fixture `ma-detect-01` rejected execution as VA
  with PC-8801MA selected. The correction selects the main uPD780 for applied
  PC-8801/8001 machines, not for VA/VA2 or failed-ROM VA fallbacks.
- **Demonstrated cause:** the guest captures H after BIT. Documented Z80 BIT
  sets H, whereas measured uPD9002 R3 clears it. M113 substituted ROMs but
  retained the unconditional uPD9002 main-CPU profile. The identification
  routine does not use I/O or ROM-identity reads; the FDC is not its source.
- **Correction:** the board bridge owns independent main-uPD780 and VA
  compatible instances. Main uPD780 uses the FDC's instruction configuration,
  ordinary T states and byte-bus accesses, without native-vector ED behavior
  or CALLN/RETEM. FDC state/clocks and measured VA/VA2 semantics stay separate.
  Reset/load select from applied machine flags. New state CPU-family metadata
  rejects cross-family loads before mutation; legacy same-machine state
  behavior and `UPD9Z80` layout/name remain available.
- **Verification:** local CTest 138 PASS/10 SKIP/0 FAIL, then final focused
  role/timing/state tests PASS. Actual MA guest captures H=1 and writes result
  16 instead of the old 0, progressing beyond the rejection. A later guest
  fatal stop remains unresolved below: this fixes the identity condition,
  not complete demo compatibility or physical-device timing equivalence.
- **Milestone/task:** [M139 implementation validation](../agents/tasks/M139_upd780_or_upd9002_check.md#implementation-validation).
  [Investigation commit f9dc961d](https://github.com/nakatamaho/vaeg/commit/f9dc961d423b31d3b6c652530d2091b7255d73e4).
- **Fixing commit:** [3053ee65](https://github.com/nakatamaho/vaeg/commit/3053ee657eecf0c20aca3b967fa864620b1a2305).
  The maintainer subsequently [accepted the resolved identification scope](../agents/reports/m139_cpu_role_acceptance.md),
  while the later guest fatal stop remains OPEN, not fixed or passed.

### M136 — cursor keys assigned to an absent joystick or mouse were lost

- **Symptom/scope:** with カーソル割り当て set to ジョイスティック (or マウス)
  while the controller port held the other device, the cursor keys (and
  keypad 8/4/6/2) reached neither the keyboard nor the guest.
- **Demonstrated cause:** `keystat_keydown()` diverted those keys to the
  joystick/mouse state whenever the assignment was set, but only the
  matching device on the port reads that state.
- **Correction:** the keys are diverted only while the matching device is on
  the port; otherwise they stay keys.
- **Verification:** selftest `controller port` (one mutation caught).
- **Milestone/task/commit:** M136,
  [M136 task](../agents/tasks/M136_controller_port_none.md),
  [db0d78cb](https://github.com/nakatamaho/vaeg/commit/db0d78cba992c6a434c05b491f1728c581189afa).

### M135 — compatible-mode code ran at the Z80's clock counts

- **Symptom/scope:** compatible (uPD70008) mode code ran up to about 1.5 times too fast in vaeg on both models. Branches, memory accesses and CALL/RET were too fast; register instructions such as `ADD HL,rr`, `INC rr` and `EXX` were too slow by up to about 4 times. Software tuned in vaeg, such as a port running Z80 programs in compatible mode, ran slower on the machines (issue #62).
- **Demonstrated cause:** the adapter charged the vendored core's Z80 cycle counts. It also charged one memory wait for every byte, code and 16-bit operands included. Z80TIME 1 and 2 on the PC-88VA and PC-88VA2 show:
  - instruction times close to the V30's microcode, not the Z80's;
  - one wait per aligned code word and per 16-bit operand;
  - BRKEM, CALLN and RETEM 9-10 clocks longer than charged.
- **Correction:** `cpu/upd9002_upd70008.cpp` charges the measured cost of each instruction class (prefix, opcode, taken or not), keeping the core's cycles for I/O, HALT and interrupt acknowledge. Memory waits are charged word-wise. BRKEM and CALLN cost 47 clocks, RETEM 37. M132's H/S scale applies on top.
- **Verification:** vaeg divided by the photographs, per row:
  - Z80TIME 2: 0.98-1.03 on both models for every compatible-mode row (were 0.57-3.9 per instruction);
  - Z80TIME 1: 0.96-1.02.

  ctest 119/119; `--selftest` passes.
- **Milestone/task/commit:** M135, [M135 task](../agents/tasks/M135_compat_mode_timing.md).

### M134 — hidden text blanked the V1/V2 monochrome graphics; the VA's blank key blocks were missing

- **Symptom/scope:** V1/V2 software that hides the text with `OUT 53h` bit 0
  while showing monochrome graphics went black in vaeg: the PC-8801mkIIFR
  demonstration's fishing scene, and N88-BASIC `SCREEN 1` with
  `OUT &H53,1`, where PC-88VA/VA2 hardware keeps the graphics. On the
  hardware the reversed function-key labels also remain as blank white
  blocks (also while the PC-8801mkIISR demonstration starts, issue #50);
  vaeg showed nothing.
- **Demonstrated cause:** the ROM sets 148h bit 7 for `OUT 53h` bit 0, and
  `maketextva_raster()` then blanked both the text raster and the colour
  raster from which the multiplane graphics take their colours (G4).
- **Correction:** in V1/V2 mode hidden text keeps building the uPD3301
  rows: the colour raster stays for the graphics (PR #56, shitamo, merged
  as M133 at
  [af995613](https://github.com/nakatamaho/vaeg/commit/af99561345dc408ecb502ab40a7f2c0ae16c75c0);
  M134 carries the same change as b55ce02a); VA
  boots also keep the cell backgrounds with the glyphs and lines suppressed,
  in every graphics mode (maintainer); PC-8801/8001 models blank the text
  and keep the colours only for monochrome multiplane graphics. V3 mode
  hides the whole text as before (V1/V2 decision X10).
- **Verification:** selftest `TSP text hide` (VA in both graphics modes,
  PC-8801 model, V3; four mutations caught); vaeg VA and VA2 show the box
  and the blank key blocks after `OUT &H53,1` as the maintainer's
  photographs of both machines do, and the maintainer confirmed it in vaeg;
  the PC-8801mkIISR model shows the box only.
- **Milestone/task/commit:** M134,
  [M134 task](../agents/tasks/M134_v1v2_hidden_text.md),
  [b55ce02a](https://github.com/nakatamaho/vaeg/commit/b55ce02a2e8635b8f448aae7ce5a55286f89e4f8),
  [c0fbaa21](https://github.com/nakatamaho/vaeg/commit/c0fbaa2137a96240f8c651a852772b3569167fb0),
  [cc201696](https://github.com/nakatamaho/vaeg/commit/cc20169600d7d2fbe83930426e45d94089063d4b).

### M134 — media builders missed cached packages whose names differ in case

- **Symptom/scope:** with a shared cache copied through a case-insensitive
  file system (`isharc.com` for `ISHARC.COM`), `build-sasi-utility-disks.sh`
  tried to download the package again and failed (the softlib site answers
  403).
- **Demonstrated cause:** the builders open cached packages by exact name.
- **Correction:** `tools/pc88va/cache-case-view.sh` gives the builders a
  private view of the cache with upper- and lower-case links; downloads
  made through the view move into the cache on exit. Used by the SASI,
  SCSI-support and softlib-archive builders.
- **Verification:** the SASI builder finds the lower-case copies; the
  cache is unchanged after a run.
- **Milestone/task/commit:** M134,
  [f845a379](https://github.com/nakatamaho/vaeg/commit/f845a379b5a435b65d638431aa07e0cf3199f6b8).

### M130 — the CPU kept too much of its speed while the SGP drew

- **Symptom/scope:** CPU work done while an SGP list runs was 1.2x (VA)
  to 1.6x (VA2) faster in vaeg than on the machines for main RAM work
  (GG's BENCH2: 1229 / 1111 blocks against 990 / 706) and up to 1.25x
  for SGPBENCH's overlap rows on the VA2; a port splitting its drawing
  between the CPU and the SGP expected more from the split than the
  machines give (#38).
- **Demonstrated cause:** `io/sgp.c` charged the CPU a fixed four clocks
  for every SGP memory access, a value with no measurement (its own
  comment). On the machines the CPU loses about 0.31 (VA) and 0.55 (VA2)
  of the time the SGP is busy, nearly independent of what the CPU does
  and of the transfer size; the fixed charge gave 0.2-0.3 on both and grew
  with the SGP's access rate.
- **Correction:** the per-access charge is removed; each CPU instruction
  executed while the SGP is busy is stretched by share / (1 - share),
  share 80/256 (VA) and 142/256 (VA2). The SGP's own speed is unchanged.
  New demo `demos/sgp-contention` (SGPCONT.COM) repeats the measurement.
- **Verification:** SGPCONT and GG's BENCH2 in vaeg against the
  photographs, divided by the same loop without the SGP: CPU work with the
  SGP 0.96-1.10 (VA) and 0.96-1.07 (VA2) (were 1.07-1.23 and 1.43-1.57);
  SGPBENCH's overlap rows 1.02-1.03 (VA) and 0.90-1.04 (VA2) (were
  0.94-1.03 and 0.80-0.90); SPRBENCH's SGP25-75
  columns between its CPU-only and SGP-only ratios at every size. ctest
  112/112; `--selftest` passes.
- **Milestone/task/commit:** M130,
  [M130 task](../agents/tasks/M130_v30_timing.md),
  [demo](../../demos/sgp-contention/README.md).

### M130 — main-CPU code ran 1.5-2.6 times faster than on the PC-88VA and VA2

- **Symptom/scope:** every class of V30-mode code (register loops, main
  RAM and GVRAM accesses, string instructions) ran 1.5-2.6x faster in vaeg
  than on both machines (#53; also #38's CPU part and #47): software tuned
  in vaeg drew half as often on hardware. VA and VA2 differed only in
  main RAM above 40000h, which vaeg did not show.
- **Demonstrated cause:** `cpu/upd9002/` charged the 80286 clock counts of
  Neko Project II's i286 core (MOVSW 5, REP MOVSW 4 a word, Jcc 7), with
  no prefix cost, no odd-address bus cycle, no instruction prefetch limit
  and no programmed memory waits; GVRAM reads waited 4 clocks.
- **Correction:** the uPD70116's counts from its user's manual (byte or
  even-address word, prefetched; segment and REP prefixes 2); a second bus
  cycle (4 clocks) for an odd-address word; a prefetch queue (6 bytes, an
  aligned word every 4 clocks while the bus is free, emptied by a taken
  transfer whose count covers the target's first word; data cycles and
  their waits hold the bus); the wait control unit's registers
  (FFF4h-FFF6h) give the programmed waits by partition (VA: 1 in
  40000h-DFFFFh, VA2: 0; the A0000h-DFFFFh devices keep their own waits);
  GVRAM read wait 7 and back-to-back GVRAM writes spaced (5 clocks).
- **Verification:** a 10-loop benchmark (#53) within 0.95-1.09 of the VA
  and VA2 photographs (was 1.5-2.6); SGPBENCH's CPU rows within 0.95-1.07;
  SPRBENCH's CPU column 1.10-1.13 (was 1.48-1.62; the rest stays in #47).
  The trace and state fixtures changed in their clock fields only. ctest
  112/112.
- **Milestone/task/commit:** M130,
  [M130 task](../agents/tasks/M130_v30_timing.md).

### M129 — the uPD3301 whole-screen reverse was ignored

- **Symptom/scope:** V1/V2 software that starts the uPD3301 display with
  its reverse bit (START DISPLAY 21h) was shown unreversed; the
  PC-8801mkIISR demonstration's CARIGRAPH was white lines on black instead
  of black lines on white as on PC-88VA and PC-88VA2 hardware. V3 text
  using TSP `SYNC.RV` was affected the same way.
- **Demonstrated cause:** the VA ROMs translate 21h into TSP `SYNC` byte 1
  bit 3 (RV); a trace of the demonstration shows `OUT (C),A` with A = 21h to
  port 51h followed by `SYNC` byte 1 = 5Fh. Neither text renderer read RV.
- **Correction:** RV reverses every text cell on top of its own reverse
  attribute (contributed by shitamo, PR #31). PC-8801 models started from
  `extra/` ignore it while port 31h selects monochrome graphics, as a
  PC-8801mkIISR shows the scene (V1/V2 decision X9); VA boots and the
  PC-8001 family apply it.
- **Verification:** selftest `TSP SYNC reverse` (native, and VA, PC-8801
  and PC-8001 cases); the demonstration in vaeg: CARIGRAPH black on white
  booted as VA and VA2, white on black as the PC-8801mkIISR model; maintainer
  check on PC-88VA and PC-88VA2 hardware.
- **Milestone/task/commit:** M129,
  [M129 task](../agents/tasks/M129_tsp_sync_global_reverse.md),
  [73b4ce80](https://github.com/nakatamaho/vaeg/commit/73b4ce80539870e8549b703f1f7340c31e636c93),
  [cfef554d](https://github.com/nakatamaho/vaeg/commit/cfef554dd6404eda761fee2336705c7c8e8a08ba).

### M128 — upward SGP transfers with pitch FFF6h drew correctly; the SGP was too fast

- **Symptom/scope:** a VA port of an arcade game drew every vertically
  reversed sprite (BITBLT read upwards, source FBW FFF6h) garbled on the
  PC-88VA and PC-88VA2 but correctly in vaeg, and ran slower on both
  machines. SGPBENCH 2 measured BITBLT 1.6x (VA) / 2.0x (VA2) and CLS 2.0x /
  1.3x slower than vaeg.
- **Demonstrated cause:** vaeg decoded every negative FBW to an ordinary
  pitch; on hardware those with low bits 10b, and FFF0h, do not step
  through the source (SGPTEST T07/T09, SGPBENCH cases). SGP command costs
  were nominal, never measured.
- **Correction:** such pitches are marked and their source reads after the
  first line (read correctly on hardware, SGPBENCH 3) give FFFFh; setup, BITBLT and CLS costs are scaled per model to the
  measurements.
- **Verification:** SGPBENCH 3 in vaeg: the same 24 cases fail as on
  hardware; BITBLT and CLS within about 2% of the photographs; selftest and
  ctest pass.
- **Milestone/task/commit:** M128,
  [M128 task](../agents/tasks/M128_sgp_negative_fbw_timing.md).


### M124 — a two-disk archive came back as disk A in both drives

- **Symptom/scope:** a ZIP (or 7z/LZH) holding disks A and B, dropped or
  opened into FDD1, mounted A and B; choosing it again from 最近の起動 or
  from FDD2 履歴 put A into FDD2 as well. Archives of several disks only.
- **Demonstrated cause:** both drives record the archive as their source,
  so the recent boot holds it for FDD1 and FDD2; opening an archive for
  FDD2 mounted its first disk, A.
- **Correction:** an archive of two or more disks opened for FDD2 mounts
  its second disk there, as when it is opened for FDD1.
- **Verification:** with a two-disk game archive (GUI harness, LibArchive
  build): a recent boot recording the archive for both drives restores A
  and B (A and A with the correction undone); FDD1 履歴 gives A and B;
  FDD2 履歴 gives B.
- **Milestone/task/commit:** M124,
  [M124 task](../agents/tasks/M124_recent_boot_display.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/e2ba66dcde74b35d2644fb270a35ad86d83cdcbd).

### M123 — the 8087 FPATAN and F2XM1 series were inaccurate

- **Symptom/scope:** without the host x87 path (macOS arm64, or the setting
  off) FPATAN near Y = X was wrong from the sixth digit (atan(74/75):
  0.778679 instead of 0.778687) and F2XM1 of small operands lost most of
  its digits; FPTAN, FYL2X and FYL2XP1 followed the guest precision control
  in their intermediate steps.
- **Demonstrated cause:** FPATAN summed at most 191 terms of the arctangent
  series of y/x, which converges slowly near 1; F2XM1 computed 2^x and then
  subtracted one, cancelling the leading digits; the series used the
  guest's precision and rounding controls, which on the 8087 apply to
  arithmetic, not to these instructions.
- **Correction:** FPATAN reduces to t = (y - c x)/(x + c y) with c the
  nearest eighth and a table of atan(k/8); F2XM1 sums expm1(x ln 2) without
  a subtraction; every series runs at 64-bit precision, round to nearest,
  passing its PE/UE/OE flags to the guest.
- **Verification:** 20,000 random operands per instruction against
  long-double libm: series now at most 4 ulp (FPATAN, F2XM1), 5 (FPTAN), 2
  (FYL2X) and 6 (FYL2XP1), was up to 1.6e16 and 3.3e4; unit test `series
  transcendentals` (mpmath values, including atan(74/75), 2^(2^-18)-1 and a
  24-bit precision control) fails with each part of the correction undone.
  FPATAN 23.8 µs → 3.3 µs, F2XM1 11.1 µs → 4.5 µs.
- **Milestone/task/commit:** M123,
  [M123 task](../agents/tasks/M123_8087_host_x87.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/9b74f2fa3475788fd851351c1fcd9238d4242490).

### M123 — 8087 arithmetic rounded to 53 bits at its default 64-bit precision

- **Symptom/scope:** with the 8087's default precision control (64 bits,
  as after FINIT) every FADD, FSUB, FMUL, FDIV, FSQRT and the other SoftFloat
  operations were rounded to 53 bits (1/3 ended in ...A800 instead of
  ...AAAB); with 53-bit precision selected they were not rounded at all.
  Every V3 program using the 8087 is affected; 24-bit precision was right.
- **Demonstrated cause:** `configure_softfloat` set
  `extF80_roundingPrecision` to 53 and 64, but SoftFloat names the format
  width: 32, 64 (53-bit significand) or 80 (64-bit). 53 fell through to full
  precision and 64 selected double precision.
- **Correction:** precision control 10 maps to 64 and 11 to 80.
- **Verification:** SoftFloat with the corrected values equals the host x87
  bit for bit, value and flags, in 4,000,000 random add/sub/mul/div/sqrt
  cases over every rounding and precision control (ordinary, near-underflow,
  near-overflow, short-significand operands); unit test `precision control`
  (1/3 at 64, 53 and 24 bits) fails with the old mapping. The SoftFloat
  transcendental series improved from up to 1e4 ulp to 2-6 ulp (FPTAN,
  FYL2X, FYL2XP1).
- **Milestone/task/commit:** M123,
  [M123 task](../agents/tasks/M123_8087_host_x87.md);
  [correcting commit](https://github.com/nakatamaho/vaeg/commit/1376fa802217a889c371c8702a5df951674de528).

### Zilog BIT n,(IX+d)/(IY+d) took X/Y from a stale WZ

- **Status:** fixed on `topic/m102-upd9002-undocumented-opcodes`.
- **Symptom/scope:** under the Zilog flag profile, `BIT n,(IX+d)` and
  `BIT n,(IY+d)` set F bits 5 and 3 from whatever WZ (MEMPTR) held before the
  instruction instead of from the effective address, as a Zilog Z80 does.
  Affected: the FDC `UPD780C`, which uses the Zilog profile. The uPD9002
  profile is not affected because R1 keeps bits 5/3 at 0.
- **Demonstrated root cause:** the vendored core's `OP_IX4`/`OP_IY4` did not
  update WZ before dispatching the IX/IY-prefixed CB instruction; the BIT
  handlers read WZ for X/Y.
- **Correction:** the vendored core was rebased onto upstream master
  `ab97d3f` (1.11.0), which sets WZ = IX/IY + d in `OP_IX4`/`OP_IY4`
  ([ADR-0011](../agents/DECISIONS/ADR-0011-z80-migration.md#m102-rebase-on-upstream-1110)).
- **Verification:** `vaeg_z80_compat_flag_profile` checks F and WZ for
  `BIT 0/7,(IX/IY+d)` under both profiles (8 failures with the previous
  core); the host `CBPRB` Zilog output now has X/Y from the effective
  address in the BIT rows, and the uPD9002 host outputs are byte-identical
  to the previous reference. ZEXDOC/ZEXALL still pass 67/67.
- **Task/evidence/commit:** [M102 task](../agents/tasks/M102_upd9002_undocumented_opcodes.md);
  fix [bc890bf8](https://github.com/nakatamaho/vaeg/commit/bc890bf810917824a336d3bdbbcf44d9e3408cb2),
  test [17171b18](https://github.com/nakatamaho/vaeg/commit/17171b18a72d186c5bf7b05b6b90fa8de1c5340f).

### Undefined ED vector page read as zeros after loading a state

- **Status:** fixed on `topic/m103a-alt-registers`.
- **Symptom/scope:** when a state saved in the uPD70008-compatible mode was
  loaded into a fresh vaeg process (no mode entry since start), the
  undefined ED 00–3F/74/75/77 returned 0000h instead of the guest's IVT
  words until the next BRKEM, so guest code resumed from such a state saw
  different values than before the save.
- **Demonstrated root cause:** `StateLoad()` initialised the compat core
  with `SetFlagProfile` and `Init` but, unlike `Enter()`, never installed
  the `SetNativeVectorRead` callback added in M102; the core's default
  reader returns 0x00.
- **Correction:** `Enter()` and `StateLoad()` share `InitializeCore()`,
  which installs the reader.
- **Verification:** `upd9002_upd70008_alt_regs_selftest` (test
  `vaeg_upd9002_brkem_upd70008`) loads a compat blob before any entry and
  executes `ED 20` with the IVT word 2800h at bytes 30h/31h; it fails with
  0000h without the fix.
- **Task/evidence/commit:** [M103a task](../agents/tasks/M103a_alternate_register_storage.md);
  fix [b441a558](https://github.com/nakatamaho/vaeg/commit/b441a558456fd39c555a2761e986c1012de4863d).

### uPD9002 undefined ED opcodes followed the Zilog Z80

- **Status:** fixed on `topic/m102-upd9002-undocumented-opcodes`.
- **Symptom/scope:** in the uPD70008-compatible main-CPU mode, the
  undefined ED opcodes executed as two-byte NOPs or Zilog NEG/RETN
  duplicates. On a real µPD9002 they are a large, visible instruction set:
  loads from the native-side interrupt vector table, RRD/RLD variants,
  word block transfers and three-byte no-operations. Guest software
  running in V1/V2/V3 Z80 emulation observed wrong register, flag and
  memory results for all of them.
- **Demonstrated root cause:** the vendored core had no measured µPD9002
  behavior for these encodings; eight real-machine probe runs
  ([QA outputs](../agents/reports/m102_zexund_qa/README.md), runs 2–8)
  established rules R14–R19, including the reduction of the ED 00–3F value
  to a C-indexed read of the x86 IVT page (EDPRB3 isolation, INPRB
  refutation of the I/O hypothesis, EDPRB4 full sweep).
- **Correction:** R14–R19 in the `Upd9002` profile of the vendored core
  ([patch](../agents/reports/m102_upd9002_undefined_ed_semantics.patch)),
  with the native page read wired through
  `Z80CompatCpu::SetNativeVectorRead` to `upd9002_memoryread` so V3-mode
  guests read the live IVT. Unmeasurable mode exits (ED 54/55/AC/EE–FC),
  the ED 5C hang and the ED 5D fault keep the Zilog fallback.
- **Verification:** the uPD9002 host references reproduce all 911
  real-machine probe records byte for byte (EDPRB2 513, EDPRB2S 27,
  EDPRB3 28, EDPRB4 256, run-2 EDPRB 67) with the run-8 IVT fixture in the
  CP/M runner; the wrapper contract test asserts the new semantics; the
  upstream suite and ctest (112/112) pass; Zilog profile outputs are
  unchanged.
- **Task/evidence/commit:** [M102 task](../agents/tasks/M102_upd9002_undocumented_opcodes.md);
  fix [d90a6cd9](https://github.com/nakatamaho/vaeg/commit/d90a6cd997086269f297e56e09e20aafee7c408f),
  wiring [2125b159](https://github.com/nakatamaho/vaeg/commit/2125b159c2b0a0235601083e0046513246cca453),
  runner [97f04efe](https://github.com/nakatamaho/vaeg/commit/97f04efe53ed070834aed42f14142fb47712591f).

### uPD9002 DDCB/FDCB register forms followed the Zilog Z80

- **Status:** fixed on `topic/m102-upd9002-undocumented-opcodes`.
- **Symptom/scope:** in the uPD70008-compatible main-CPU mode, the
  undocumented DD/FD CB d xx forms with a register operand (low three bits
  not 6) behaved as on a Zilog Z80: BIT tested the memory byte, and RES/SET
  modified memory and copied the result to the register. A real PC-88VA2
  tests and modifies the register only.
- **Demonstrated root cause:** the `Upd9002` flag profile had no rule for
  these forms, so the core used its Zilog implementation. The M102 probe
  `CBPRB` recorded all 512 opcodes with two input sets on the real machine.
- **Correction:** R12 (BIT n,(i+d),r tests r) and R13 (RES/SET n,(i+d),r
  modify r only; memory is not written) in the `Upd9002` profile
  ([patch](../agents/reports/m102_suzukiplan_ddcb_register_forms.patch),
  upstream [#64](https://github.com/suzukiplan/z80/pull/64)). The rotate
  forms keep the Zilog behavior, which the probe confirmed.
- **Verification:** `vaeg_z80_compat_flag_profile` re-executes all 1,024
  real CBPRB records (560 fail without R12/R13); the host `CBPRB` output is
  byte-identical to the real one, and the `rot`, `bit` and `res,set` ZEX CRCs
  of `ZEXUND` equal the values read from the real screen
  ([QA outputs](../agents/reports/m102_zexund_qa/README.md)).
- **Task/evidence/commit:** [M102 task](../agents/tasks/M102_upd9002_undocumented_opcodes.md);
  fix [732bdf7f](https://github.com/nakatamaho/vaeg/commit/732bdf7f1c5d951341952ee61aa6bc58262f550b),
  test [378c69da](https://github.com/nakatamaho/vaeg/commit/378c69da89232b0faec29973251dc0775ffd70bf).

### Undefined Z80 opcodes crashed the emulator

- **Status:** fixed on `topic/m102-upd9002-undocumented-opcodes`.
- **Symptom/scope:** executing an undefined ED opcode (for example ED 00 or
  ED A4), a NEG/RETN/IM duplicate (for example ED 4C), or a DD/FD prefix
  before an opcode without an index form (for example DD 00) crashed vaeg
  with a segmentation fault. Both Z80-compatible CPUs were affected: the
  uPD70008-compatible main-CPU mode and the FDC `UPD780C`.
- **Demonstrated root cause:** the vendored suzukiplan core leaves 196 ED,
  90 DD and 90 FD opcode-table entries empty. vaeg builds the core with
  `Z80_NO_EXCEPTION`, which compiles out the unknown-opcode check, so the
  empty entry was called as a null function pointer.
- **Correction:** with `Z80_NO_EXCEPTION`, opcodes without a handler now run
  as on a Zilog Z80: undefined ED opcodes are two-byte NOPs, the NEG/RETN/IM
  duplicates act as the base instruction, and a DD/FD prefix before a
  non-index opcode is ignored
  ([patch](../agents/reports/m102_suzukiplan_undefined_opcodes.patch),
  upstream [#63](https://github.com/suzukiplan/z80/pull/63)). Real µPD9002
  behavior for these opcodes is measured separately in M102.
- **Verification:** the wrapper test executes all 256 ED, DD and FD
  opcodes under both flag profiles and checks NOP, NEG-duplicate and
  ignored-prefix semantics; with the previous core the same test crashes
  with SIGSEGV. The upstream test `test-undefined-opcodes` passes 38/38, and
  ZEXDOC/ZEXALL still pass 67/67.
- **Task/evidence/commit:** [M102 task](../agents/tasks/M102_upd9002_undocumented_opcodes.md);
  fix [3876ac80](https://github.com/nakatamaho/vaeg/commit/3876ac8037ff1164b7cd3e20ab02522511a12622),
  test [de48a275](https://github.com/nakatamaho/vaeg/commit/de48a27572fcb6dc3c718b70baa5e35562d5a302).

### uPD9002 Z80-emulation-mode flags followed the Zilog Z80

- **Status:** fixed on `topic/m101-upd9002-flag-profile`, including
  DAA/CPL/SCF/CCF; every rule is directly observed on a real PC-88VA2.
- **Symptom/scope:** in V1/V2 mode the main CPU produced Zilog Z80 flags. A
  real PC-88VA2 differs: stock ZEXDOC reports 12 and ZEXALL 32 failing
  groups, all of which the emulator passed. Only the uPD70008-compatible
  main-CPU mode is changed. The FDC `UPD780C` keeps the Zilog profile;
  whether the real µPD780C matches it is unverified (MAME 0.250 reports NEC
  NMOS SCF/CCF X/Y as `F & A & 28h`, unlike Zilog's `(F|A) & 28h`).
- **Demonstrated root cause:** the main-CPU adapter used the Zilog behaviour
  of the shared core. The real machine follows rules R1-R11 of
  [the ZEX results](uPD9002-zex-results.md): F bits 5/3 never held; AND and
  BIT clear H; accumulator rotates and block loads keep H and N; ADD rr keeps
  H; ADC/SBC HL take H from bit 3; CPL/SCF/CCF change only A or C; DAA uses
  an H-dependent high threshold and sets P/V to the signed overflow.
- **Correction:** the vendored core gained a per-instance flag profile
  ([patch](../agents/reports/m101_suzukiplan_flag_profile.patch), with
  R8-R11 in [a second patch](../agents/reports/m101_suzukiplan_daa_cpl_scf_ccf.patch));
  `Z80CompatCpu` exposes it, applies R1 to every F value the adapter writes
  (register import, state load, LD A,I/LD A,R), and the uPD70008 adapter
  selects `kUpd9002`. The FDC keeps `kZilog`.
- **Verification:** under `kUpd9002`, stock ZEXDOC and ZEXALL through the
  wrapper match the real machine in all 67 groups each, found CRCs included.
  The host reference reproduces all nine M101 real-machine output files byte
  for byte ([QA outputs](../agents/reports/m101_zexall_qa/README.md)), and
  `vaeg_z80_compat_flag_profile` checks every record of the real DAA/CPL/
  SCF/CCF dumps. Under `kZilog` both suites still pass 67/67.
- **Task/evidence/commit:** [M101 task](../agents/tasks/M101_upd9002_flag_profile.md);
  core [5c2a6c10](https://github.com/nakatamaho/vaeg/commit/5c2a6c10bfb86a7bc55a01de5ab195c052bc1bb6),
  adapter [b8b462e7](https://github.com/nakatamaho/vaeg/commit/b8b462e73743924199bece033dae3c519b8bc3b6),
  ZEX expectations [0133ff2d](https://github.com/nakatamaho/vaeg/commit/0133ff2de28f1dddc5811d078e3d3b3becf58cdb),
  R8-R11 [7a05e388](https://github.com/nakatamaho/vaeg/commit/7a05e3888739dccfbb912f9605dbd458f002135b),
  real-machine tests [485a4044](https://github.com/nakatamaho/vaeg/commit/485a4044350447eba65755071853b29fb5603bda).

### Z80 ADC/SBC HL,rr flags were wrong when the carry was set

- **Status:** fixed on `topic/m101-upd9002-flag-profile`.
- **Symptom/scope:** with C = 1, `ADC HL,rr` and `SBC HL,rr` produced a wrong
  H flag whenever `rr & 0FFFh = 0FFFh`, a wrong P/V flag whenever
  `rr & 7FFFh = 7FFFh`, and also lost C when `rr = FFFFh`. HL itself was
  correct. Both Z80-compatible CPUs were affected: the FDC `UPD780C` and the
  uPD70008-compatible main-CPU mode.
- **Demonstrated root cause:** the vendored suzukiplan core passed `c + nn`
  as one 16-bit operand to `setFlagByAdc16`/`setFlagBySbc16`. Folding the
  carry into the operand inverts the carry chain at each bit where `nn` has a
  run of ones, and truncates `FFFFh + 1` to `0000h`.
- **Correction:** pass the carry separately and compute the flags from
  `before + nn + c` (or `before - nn - c`), through the recorded downstream
  patch [m101_suzukiplan_adc_sbc_carry.patch](../agents/reports/m101_suzukiplan_adc_sbc_carry.patch)
  applied by the M36 provenance procedure.
- **Verification:** `vaeg_z80_compat_flag_profile` compares 1,600 ADC/SBC
  cases per profile with an independent arithmetic model. The pre-fix header
  fails 200 of them (all with C = 1, F only); the fixed header passes all.
  Stock ZEXDOC and ZEXALL still pass 67/67 on the raw core and through the
  wrapper.
- **Task/evidence/commit:** [M101 task](../agents/tasks/M101_upd9002_flag_profile.md);
  fix [5c2a6c10](https://github.com/nakatamaho/vaeg/commit/5c2a6c10bfb86a7bc55a01de5ab195c052bc1bb6),
  test [6410c90e](https://github.com/nakatamaho/vaeg/commit/6410c90e0b9b3172f4c493c4a5e27202e533cbc5).

### 8087 DC/DE register arithmetic passed operation direction incorrectly

- **Status:** fixed and integrated on `main`.
- **Symptom/scope:** VA2 N88 BASIC `/87` converted `A=1.5` and `B=2.25` to
  values scaled by the packed-BCD integer magnitude, so `PRINT A+B` produced
  `3.75E+17` instead of `3.75`. The affected scope was 8087 `DC`/`DE`
  register-form arithmetic, including the ROM's `DC F9` conversion loop.
- **Demonstrated root cause:** `execute_register_instruction()` passed the
  `binary_stack_operation()` `operation` and `reverse` parameters in the
  opposite order for the `DC` and `DE` register forms. `DC F9` therefore
  selected the add operation instead of the documented `FDIV ST(1),ST(0)`
  operation.
- **Correction:** pass the operation selector and operand-reversal flag in
  the declared order, with the documented `DC` and `DE` direction tables.
- **Verification:** focused `DC F9`/`DC F1` and `DE F9`/`DE E1` tests pass;
  `vaeg_8087_tests`, production selftest, full CTest (`98/98`, one existing
  external SST skip), and the VA2 `/87` FAC/BASIC workload pass. Evidence:
  [v7 progress record](../8087/v7/records/progress.md) and
  [VA2 BASIC issue record](../8087/v7/records/issue-basic87-va2-int-route.md).
- **Task/evidence/commit:** v7 8087 local QA; integrated in
  [6af71282](https://github.com/nakatamaho/vaeg/commit/6af7128276c0e03f496fc63ab10847f3ef94f366).

### Windows native CRT skipped the Dear ImGui menu

- **Status:** fixed in the MinGW native-presenter startup path.
- **Symptom/scope:** Windows sessions with `NativeCRT=1` showed no main menu,
  including when started with `--windowed`; the 8087 boot-profile menu was
  therefore unreachable even though it was present in the executable.
- **Demonstrated root cause:** `np2.c` only called `gui_initialize()` when
  `scrnmng_native_active()` was false on Windows. The native D3D11 presenter
  owns presentation, but `gui_initialize()` already has a native-presenter
  backend; skipping it left `g_gui.initialized` false and `gui_draw()` returned
  immediately.
- **Correction:** initialize Dear ImGui for both SDL and native presenter
  paths, retaining native-to-SDL fallback if native GUI preparation fails.
  `--windowed` remains a display-mode override and no longer depends on
  disabling NativeCRT to expose menus.
- **Verification:** Linux 8087 core tests and production selftest passed;
  MinGW cross build produced a PE32+ executable containing the 8087 profile
  menu strings. Physical Windows runtime remains unverified because Wine is
  unavailable in the local environment.
- **Task/evidence/commit:** local MinGW menu regression; fix in
  [17b0bc68](https://github.com/nakatamaho/vaeg/commit/17b0bc68539abccd8e11d4c39d7297e45333c564).

### 8087 default clock did not match the VA2 8 MHz field measurement

- **Status:** fixed and integrated on `main`.
- **Symptom/scope:** the emulator selected 10,000,000 Hz when a new optional
  8087 was configured without an explicit frequency, while the VA2 field
  report measured 8 MHz at the 8087 socket clock pin.
- **Demonstrated root cause:** `UPD8087_DEFAULT_CLOCK_HZ` and its default
  configuration test were hard-coded to 10,000,000 Hz; the reset and service
  paths correctly consumed that constant, so the wrong default also affected
  emulated NDP service time.
- **Correction:** set the default to 8,000,000 Hz, retain 5/8/10 MHz and
  custom-frequency selection, and document the hardware evidence and the
  unresolved physical BUSY/INT boundary in
  [8087 implementation notes](8087.md).
- **Verification:** `vaeg_8087_tests`, P04 gate, production selftest,
  Linux rebuild, and MinGW rebuild passed. Existing 10 MHz BASIC evidence is
  retained as explicit custom-frequency evidence.
- **Task/evidence/commit:** VA2 clock-policy correction; fix in
  [a4ec8dbc](https://github.com/nakatamaho/vaeg/commit/a4ec8dbcef807de6c557a6af7a1d3ac77e8d4c45).

### Native Metal CRT wrote the filter chain directly to the drawable

- **Status:** intermediate-surface correction landed in M99z36; it was
  necessary but not sufficient for the reported frame error. The actual
  first-frame failure is corrected in M99z37.
- **Symptom/scope:** after native Metal and the ImGui menu were restored, every
  filtered frame reported `MetalFilterError(FailedToCreateCommandBuffer)` and
  fell back to pass-through. Audio and the SDL fallback path were unaffected.
- **Demonstrated contract issue:** `sdl2/librashader/backends/metal_bridge.mm`
  passed the `CAMetalLayer` drawable directly as librashader's output surface.
  The pinned librashader contract requires a caller-provided filter surface
  followed by a caller-owned copy to the backbuffer. This was a real issue, but
  the maintainer reproduced the frame error after this correction.
- **Correction:** render the filter chain into a reusable drawable-sized,
  drawable-format intermediate texture, clear the drawable, blit the filtered
  guest viewport into it, and then retain the native Metal ImGui pass.
  Recreate the intermediate when the drawable changes size or format.
- **Verification:** macOS static build passed; the focused librashader,
  ROM-less, and viewport suite passed 16/16. Physical Metal confirmation is
  deferred; the follow-up diagnosis is in [M99z37 report](../agents/reports/m99z37_metal_history_clear.md).
- **Task/evidence/commit:** [M99z36 report](../agents/reports/m99z36_metal_filter_output.md).
  Fix: [b76d635d](https://github.com/nakatamaho/vaeg/commit/b76d635d1246899507afb02c6bc595e323fe1dab).

### Native Metal CRT requested an empty first-frame history pass

- **Status:** corrected in M99z37; physical Apple GPU confirmation remains a
  maintainer check.
- **Symptom/scope:** the default history-free CRT preset initialized and the
  menu rendered, but every filtered frame returned
  `MetalFilterError(FailedToCreateCommandBuffer)` and fell back to pass-through.
- **Demonstrated cause:** the pinned Metal runtime creates a render encoder
  whenever `clear_history` is true, even when the filter chain has no history
  attachments. The empty descriptor is rejected by Metal and is reported using
  the generic command-buffer error.
- **Correction:** the Metal bridge no longer requests a first-frame history
  clear for the bundled preset, which has no `OriginalHistory` resources. The
  M99z36 intermediate output surface and ImGui composition remain unchanged.
- **Verification:** macOS static build and the focused 16-test suite passed;
  no Metal device/display was available to this agent process.
- **Task/evidence/commit:** [M99z37 report](../agents/reports/m99z37_metal_history_clear.md).
  Fix: [583eb8a9](https://github.com/nakatamaho/vaeg/commit/583eb8a97a32dc4444c054ec124d71722b7fe96a).

### Native Metal CRT presentation omitted the ImGui menu

- **Status:** corrected in M99z35; physical Apple GPU visual confirmation
  remains a maintainer check.
- **Symptom/scope:** macOS native CRT presentation showed the guest output but
  the SDL/ImGui menu disappeared because the native presenter owned the
  drawable and no longer used the SDL renderer backend.
- **Demonstrated cause:** the macOS startup path deferred GUI initialization
  while the Metal presenter had no GUI render pass. Its drawable also ignored
  the SDL-calculated output viewport.
- **Correction:** initialize the existing SDL2 ImGui platform layer on macOS
  even when Metal owns presentation, upload its textures to Metal, and render
  the ImGui draw lists after the guest/filter pass on the same drawable. Pass
  the calculated guest viewport to the Metal bridge while leaving the SDL
  fallback path unchanged.
- **Verification:** macOS static `vaeg_sdl2` build and the focused 16-test
  librashader/ROM-less/viewport suite passed. A physical menu screenshot and
  the observed Metal filter-chain command-buffer failure remain separate
  maintainer checks.
- **Task/evidence/commit:** [M99z35 report](../agents/reports/m99z35_metal_imgui_menu.md).
  Main fix: [8855991b](https://github.com/nakatamaho/vaeg/commit/8855991bc0441e717a3037de2c600a2e181d61f0).
  Metal shader correction: [6c163c5f](https://github.com/nakatamaho/vaeg/commit/6c163c5ff5afa8f2df687280f2556bbb45c39a41).

### Startup splash omitted with native CRT presentation

- **Status:** corrected in M99z17; native GPU visual retest pending.
- **Cause:** `splash_show` returned immediately without an SDL renderer, even
  when a valid native presenter owned the window.
- **Correction:** submit the bitmap through native pass-through presentation
  and restore the guest viewport/filter afterward; share SDL/native sizing.
- **Verification:** [M99z17 report](../agents/reports/m99z10_renderer_settings.md#m99z17--two-thirds-splash-and-native-presentation).
  MinGW/macOS builds and focused tests pass; no physical GPU result claimed.
- **Commit:** [74e32878](https://github.com/nakatamaho/vaeg/commit/74e32878f70cb8809ab6306dd676927ad6225a8a).

### Normal screenshots omitted display effects and information overlays

- **Status/scope:** corrected in M99z11 for SDL and Windows native D3D11;
  physical Windows screenshot comparison pending.
- **Cause:** the GUI normal-save handler called `scrnmng_save_guest_frame`,
  which encodes the raw guest shadow before effects, scaling and overlays.
- **Correction:** queue a one-shot composed-output readback before presentation;
  retain enabled information overlays while excluding menus/dialogs. Preserve
  separate deterministic and raw-analysis capture paths.
- **Verification:** [M99z11 report](../agents/reports/m99z11_display_screenshots.md),
  including actual SDL software-renderer effect/overlay readback tests and
  controller target lifetime tests. Native Metal/OpenGL readback is unsupported.
- **Commit:** [5699d96e](https://github.com/nakatamaho/vaeg/commit/5699d96e471ac72b07203e26182ec62a5a210a06).
- **M99z12 follow-up:** the unprocessed GUI screenshot previously included
  both analysis sections unconditionally. It now follows the independent
  Video/Framebuffer visibility flags. The linked report records four-state
  surface tests, including byte-identical output when both flags are off.
  Fix: [e25b14c9](https://github.com/nakatamaho/vaeg/commit/e25b14c907d18e8bbdb73c1f364a3edc40a28bf5).

### Information overlays omitted by native CRT presentation

- **Status:** corrected in M99z9; Windows visual retest pending.
- **Symptom/scope:** Video info and Framebuffer info appeared in SDL but
  disappeared with native CRT, as reported by the maintainer after M99z8.
- **Demonstrated cause:** both overlay calls were below the native early
  return in `scrnmng_present_end()` and used SDL-renderer-only primitives.
- **Correction:** reuse the overlay data, layout and glyphs through the
  native ImGui background draw list, after guest filtering and behind menus.
  Convert drawable coordinates to logical GUI coordinates for high DPI.
- **Verification:** [M99z9 report](../agents/reports/m99z9_crt_info_overlays.md),
  including actual ImGui geometry/color checks at 1x and 2x scale and existing
  raw-capture boundary tests. No guest/core changes.
- **Commit:** [d8979d1d](https://github.com/nakatamaho/vaeg/commit/d8979d1d9f3ebcca6d035eeb0d5090d0379c66ed).

### Windows native CRT excluded the GUI and hid activation state

- **Status:** corrected in M99z6; physical CRT retest pending.
- **Symptom/scope:** the MinGW package displayed the guest with no apparent
  CRT effect; enabling native presentation also made the menu unavailable.
- **Demonstrated cause:** DLL presence did not enable the default-off setting,
  startup explicitly skipped GUI initialization for native presentation, and
  the native present call did not compose GUI draw data. The maintainer's DLL
  load result was not captured and is not inferred from appearance alone.
- **Correction:** compose the pinned ImGui D3D11 backend after the shader,
  share the SDL viewport/menu sizing, enable and toggle from the live menu,
  expose runtime state, resolve bundled assets beside the executable, and
  provide an explicit CRT launcher/log. Preserve native pass-through on filter
  errors and release GUI resources before native device/SDL transitions.
  Request Windows per-monitor DPI awareness and scale fonts and style from a
  baseline, with a persistent UI-size override. The previous fixed 16-pixel
  font did not account for effective Windows DPI; physical sizing is pending.
- **Verification:** MinGW build, macOS feature-on/off builds and 10/10 focused
  tests each; Debug assertion-enabled suite 8/8. Controller/presenter doubles
  cover repeated toggles and recovery, not physical GPU output.
- **Task/evidence:** [M99z6 report](../agents/reports/m99z6_windows_crt_gui.md).
- **Commit:** [271cb211](https://github.com/nakatamaho/vaeg/commit/271cb2117cc369694437668a16a2d9500409acdd).

### SDL resource creation success was treated as failure

- **Status:** fixed in M99z; real GPU presentation remains separately gated.
- **Symptom:** ROM-less smoke runs exited with status 1 after reporting the
  SDL renderer backend, and the same inverted condition could misreport SDL
  renderer recreation after a native-presentation fallback.
- **Affected scope:** SDL2 screen startup and native CRT fallback on all
  platforms using the portable frontend.
- **Demonstrated root cause:** `scrnmng_create_sdl_resources()` follows the
  repository convention `SUCCESS == 0`, but both callers used logical
  negation, so a successful resource creation entered the failure path.
- **Correction:** both callers now compare the helper result explicitly with
  `SUCCESS` and fail only when resource creation returns `FAILURE`.
- **Verification:** macOS feature-on build, seven focused librashader/ROM-less
  CTests, and dummy-driver ROM-less `--smoke` all pass after the correction.
- **Evidence:** [M99 final report](../agents/reports/m99-final-report.md).
- **Milestone/task:** M99 librashader CRT pipeline;
  [M99 specification](../agents/tasks/M99_librashader_crt_pipeline.md).
- **Commit:** [1bd5330f](https://github.com/nakatamaho/vaeg/commit/1bd5330f9b0458f19d8043bdefc28d2fc87f48d8).

### Drawable-size success was treated as failure

- **Status:** fixed in M99z1; maintainer confirmed Windows guest display during
  the M99z6 follow-up, but clarified that menu sizing remains too small.
- **Symptom:** the Windows MinGW frontend showed its menu and continued to
  produce emulated audio and floppy-drive sounds, but the guest display stayed
  black. Startup and scale-change diagnostics reported a zero-sized guest
  viewport even though the window and drawable had valid dimensions.
- **Affected scope:** SDL2 viewport calculation, high-DPI menu placement,
  window-to-guest pointer mapping, and native-presenter resize/presentation on
  every portable frontend platform.
- **Demonstrated root cause:** `scrnmng_get_drawable_size()` follows the
  repository convention `SUCCESS == 0`, but four callers used logical
  negation. A successful drawable query was therefore treated as failure;
  most visibly, `scrnmng_calculate_viewport()` returned before assigning a
  guest rectangle and left the diagnostic at `0x0`.
- **Correction:** all four callers now compare explicitly with `SUCCESS`.
  Startup also rejects an invalid viewport, and a dummy-driver ROM-less CTest
  exercises that guard.
- **Verification:** the macOS dummy-driver smoke diagnostic changed from an
  invalid guest rectangle to `guest=0,22 640x400`; 90 executed CTests passed
  and the external SSTS case was separately skipped. MinGW
  SDL-only and librashader-enabled console builds both linked successfully.
  The maintainer subsequently confirmed Windows guest display. Native D3D11
  shader output remains subject to the M99z6 retest.
- **Evidence:** [M99 final report](../agents/reports/m99-final-report.md).
- **Milestone/task:** M99z1 follow-up to the M99 librashader CRT pipeline.
- **Commit:** [fa2a3d78](https://github.com/nakatamaho/vaeg/commit/fa2a3d78749d84fc08d90ee749bc32f10b2f08fa).

### macOS FetchContent ran before Objective-C languages were initialized

- **Status:** fixed in M99z2.
- **Symptom:** the `macos-ci` FetchContent preset failed during CMake
  generation with missing `CMAKE_OBJCXX_COMPILE_OBJECT`, archive-create, and
  archive-finish rules, before any VAEG source was compiled.
- **Affected scope:** Apple builds that enable librashader while fetching SDL2
  and the other pinned dependencies; the MacPorts discovery build was not
  affected.
- **Demonstrated root cause:** the top-level project enabled Objective-C++ only
  after creating the FetchContent dependency graph. CMake therefore generated
  Apple subprojects before the required language rules existed. Enabling only
  Objective-C++ early also made SDL Objective-C sources inherit incompatible
  C++ language options.
- **Correction:** Apple librashader builds initialize both Objective-C and
  Objective-C++ before declaring or populating FetchContent dependencies. The
  later Objective-C++-only initialization was removed.
- **Verification:** a clean local `macos-ci` configure and complete build
  passed; 103 executed CTests passed with six skips. The hosted macOS job in
  [Actions run 33877195164](https://github.com/nakatamaho/vaeg/actions/runs/33877195164)
  passed configure, build, smoke, unit tests, package validation, and artifact
  upload.
- **Evidence:** [M99 final report](../agents/reports/m99-final-report.md).
- **Milestone/task:** M99z2 follow-up to the M99 librashader CRT pipeline.
- **Commit:** [2aeaf519](https://github.com/nakatamaho/vaeg/commit/2aeaf519e60695ce2f9f9bd4c32e3a115421f51a).

### Private IDA64 candidate exited during draw-order validation

- **Status:** fixed in M98aa; real VA/VA2 hardware confirmation remains
  pending.
- **Symptom:** the private 64-instance IDA candidate returned to the DOS
  prompt before entering graphics mode, while the same renderer's public
  candidate remained byte-identical and functional.
- **Affected scope:** private M98aa startup validation and SGP destination
  command construction; the public ZUNDAMON profile is unchanged.
- **Demonstrated root cause:** the private four-word draw-order seen mask was
  cleared with `ES` still selecting the BMS aperture. The first validation
  phase passed only because the image's initial bytes were zero; the next
  phase observed stale bits and rejected a valid permutation. The private
  capacity expansion also reused the footprint-index shift for the SGP
  destination selector, even though that wire field remains four bits.
- **Correction:** bind `ES` to the guest data segment for the bounded mask
  clear, restore the prior segment, and use an explicit fixed SGP destination
  shift independent of private footprint capacity.
- **Verification:** public rebuilds remain byte-identical to the accepted
  M98z guest. Private deterministic rebuilds remain 60,848 bytes; VAEG startup
  reaches a complete-frame flip checkpoint for private counts 1, 4, 16, and
  64, with the private HUD and instances rendered. Focused M98aa, M98z, and
  M98y tests pass.
- **Evidence:** [M98aa IDA64 report](../agents/reports/m98a1_ida_64_animation.md).
- **Milestone/task:** M98aa IDA 64-instance animation launch correction.
- **Commit:** [ee65ac70](https://github.com/nakatamaho/vaeg/commit/ee65ac701dec5d9d759b3efed245b76cf4686052).

### Private IDA64 RIGHT cadence request returned to DOS

- **Status:** fixed in M98aa; real VA/VA2 hardware confirmation remains
  pending.
- **Symptom:** pressing RIGHT to lower the FPS on the private IDA64
  candidate could leave the graphics program and return to the DOS prompt,
  most visibly at the 15 FPS ladder entry.
- **Affected scope:** private keyboard polling during SGP/VBLANK waits and
  publication-synchronous FPS HUD updates. The public ZUNDAMON binary is
  unchanged.
- **Demonstrated root cause:** the keyboard BIOS polling call was allowed to
  clobber caller registers used for SGP ports and bounded loop counters.
  Separately, a VBLANK edge falling during the private FPS field write was
  treated as a fatal HUD failure instead of a retryable boundary miss.
- **Correction:** the private poll path now preserves all caller registers,
  segment registers, and flags, and restores the guest data segment after the
  BIOS calls. Private cadence changes keep the previous active divisor until
  the FPS field write succeeds; a narrow VBLANK miss rolls back the request
  and retries at the next edge.
- **Verification:** the accepted public guest rebuild remains byte-identical;
  private deterministic rebuilds remain 60,848 bytes. Private VAEG startup
  reaches complete-frame checkpoints for counts 1, 4, 16, and 64, and the
  bounded divisor-change scenario completes without a runtime failure.
- **Evidence:** [M98aa IDA64 report](../agents/reports/m98a1_ida_64_animation.md).
- **Milestone/task:** M98aa private cadence-key failure correction.
- **Commit:** [36593140](https://github.com/nakatamaho/vaeg/commit/36593140e2fca01fdc62ae1aa18c195f08d593e1).

### NEON3 text overlay repainted the whole TVRAM surface every frame

- **Status:** fixed in M97; real PC-88VA/VA2 hardware confirmation remains
  pending for this increment.
- **Symptom:** the live NEON3 text blinked during rendering, stale console
  text remained until the first repaint, and the release payload stopped at
  the end of its 6144-frame timeline instead of continuing until `ESC`.
- **Root cause:** `neon_counter_update_overlay` toggled text composition,
  cleared all 25 TVRAM rows, and rewrote static labels on every frame after
  the page flip.  The frame-limit path then fell through to the diagnostic
  status screen after one timeline pass.
- **Correction:** clear TVRAM once before the first frame through the VA Text
  BIOS path, write static labels once, and update only fixed-width dynamic
  fields after the VBLANK-boundary presentation.  Rewrite the scene title only
  when the scene changes.  Text BIOS `INT 83h/AH=25h, AL=00h` suppresses cursor
  blink while running and `AL=03h` restores it on exit.  The default release
  build wraps the 6144-frame timeline to frame zero until `ESC`; diagnostic
  builds can disable wrapping with `NEON_BUILD_LOOP=0`.
- **Verification:** NEON3 200/400 NASM payloads build at 57328 bytes; VAEG
  startup/frame-loop capture reports `TEXT_VISIBLE=PASS`,
  `BOTTOM_GUIDE=PASS`, and `FORBIDDEN_VISIBLE=NONE`; `vaeg --selftest` passes;
  CTest passes 84/84 with one expected skip; repository encoding, case, and
  diff checks pass.  No real VA/VA2 hardware gate was run for this change.
- **Evidence:** [NEON3 text-console report](../port/neon3_text_console.md),
  [NEON3 P3 status](../port/neon3_p3_status.md), and
  [NEON3 source](../../demos/neon3/src/neon_counter.asm).
- **Milestone/task:** M97 NEON3 text repaint cleanup and continuous timeline.
- **Commit:** [b62e0e07](https://github.com/nakatamaho/vaeg/commit/b62e0e07d4f37f3dcbd8fb559667cc21536b7a2)

### NEON4 inherited the DOS soft-key guide instead of owning the VA text plane

- **Status:** fixed in M97; real PC-88VA hardware confirmation remains
  pending.
- **Symptom:** NEON4's graphics could be accompanied by the stale bottom
  console/function-key row (`DIR A:`, `DIR B:`, `COPY`, `TIME`), while the
  intended NEON status text was not rendered by the stage-8 port.
- **Root cause:** unlike GLASS, NEON4 must keep TEXT enabled, but its stage-8
  startup had no VA text-console ownership sequence and `text_update` was only
  a stub.  The inherited soft-key/system-line state therefore remained
  visible.
- **Correction:** stage 8 now calls VA Text BIOS `INT 83h/AH=2Fh, AL=00h` and
  Screen Editor BIOS `INT 94h/AH=01h, AL=FFh` before graphics.  A shared
  NEON3-style overlay selects text-only composition, clears all TVRAM rows
  while the display is hidden, writes fixed labels once, and restores
  text-above-G0 composition.  Dynamic fields are grouped immediately after
  each VBLANK edge, and the scene title row is rewritten only on a scene
  change.  Text BIOS `AH=25h, AL=00h` hides the cursor blink; exit restores
  `AL=0Ah` guide settings and the normal cursor.  TEXT stays enabled and no
  DOS or direct-TVRAM clearing path is used.
- **Verification:** 16-colour and 65536-colour payloads assemble; VAEG
  captures show the live overlay and blank rows below it, with no inherited
  guide text in the decoded TVRAM.  Graphics remains visible in both
  profiles.  CTest and hardware acceptance are reported separately below.
- **Evidence:** [NEON4 P5 report](../port/neon4_p5.md) and [NEON4 stage-8
  source](../../demos/neon4/src/neon4_p3.asm).
- **Milestone/task:** M97 NEON4 text-console cleanup.
- **Commit:** [d013466f](https://github.com/nakatamaho/vaeg/commit/d013466f35eb9af8666a0906a3a9e26435485eb5).

### NEON4 4bpp spans exposed a deferred four-pixel completion

- **Status:** fixed in M97.
- **Symptom:** the 640x400 16-colour profile could show a four-pixel hole in
  a face span before a later write filled it.  The completed framebuffer did
  not necessarily retain the hole, but the intermediate paint sequence was
  visibly wrong.
- **Root cause:** the packed 4bpp span writer split one logical span between
  immediate CPU RMW operations for partial endpoint words and an asynchronous
  SGP CLS operation for complete interior words.  That is two visible write
  stages for one span; it is not a geometry or nibble-mapping rule.
- **Correction:** the 4bpp path now walks every touched word through one
  geometry-independent exact CPU RMW routine.  The first and last words use
  their logical endpoint masks, while wholly covered words select all four
  nibbles through the same routine.  No endpoint-correction pass or SGP CLS
  overlap remains for face spans.  SGP remains in use for clear and LINE
  operations.
- **Verification:** NASM builds passed for the 16-colour and 65536-colour
  profiles; consecutive VAEG captures of the 16-colour profile retained the
  intended face geometry without a later span-completion stage; `git diff
  --check`, CTest (84/84 with one expected skip), and the repository case
  check passed.  Real-hardware timing remains outside this VAEG result.
- **Evidence:** [NEON4 P5 source](../../demos/neon4/src/neon4_p3.asm) and the
  local VAEG exact-span capture used for this correction.
- **Milestone/task:** M97 NEON4 4bpp transient span correction.
- **Commit:** pending publication.

### GLASS P4 face fill used geometry-specific repair and empty-span overdraw

- **Status:** fixed in M97; real-hardware keyboard-return parity remains a
  separate unresolved item.
- **Symptom:** the GLASS P4 cube needed a temporary one-pixel outline bridge
  after face filling, and a vertex row could gain a face-colour pixel outside
  the polygon when an empty span was swapped into an ordered range.
- **Root cause:** triangle spans used inconsistent integer-X ownership at
  `y+1/2`; the generic span emitter swapped `x_left > x_right` instead of
  treating it as an empty span. The earlier repair stage masked this symptom
  with cube-specific writes. This was not an SDL blank-raster presentation
  issue.
- **Correction:** use one general `ceil(left)`/`floor(right)` half-row rule,
  discard empty spans, preserve exact logical endpoints with masked 4bpp word
  RMW, and keep only the intended outline redraw. The CPU verification path
  now uses the same exact logical-span contract. A source-level no-repair
  guard prevents reintroducing named geometry-specific repair stages.
- **Verification:** independent x-mod-4 calibration, face underfill/overfill,
  internal-hole, edge-registration, vertex, shared-edge, slope, and rectangle
  matrices passed. CPU/SGP complete GVRAM and composed-screen comparison
  passed; CTest 84/84 passed with one external test skipped by policy; VAEG
  selftest passed. Real observations remain PC-88VA graphics/ESC PASS with
  keyboard-after-return unresolved, and PC-88VA2 graphics/ESC/keyboard PASS.
- **Evidence:** [M97 P4 visual report](../agents/reports/m97_p4_visual_holes.md),
  [shared SGP implementation](../../demos/glass-orbit/src/glass_orbit_sgp_backend.asm),
  and [no-repair guard](../../demos/glass-orbit/tools/check-p4-no-repair.py).
- **Milestone/task:** M97 P4 fill algorithm cleanup.
- **Commit:** [76d7de7](https://github.com/nakatamaho/vaeg/commit/76d7de7cfffd51b49302cd46cd47afb82ad200f4).

### GLASS final scene rebuilt the visible page and enqueued cube edges twice

- **Status:** fixed in M97a; real-hardware timing and keyboard parity remain
  separate pending items.
- **Symptom:** the complete P5 scene could visibly show face construction and
  a temporary four-pixel endpoint stage, with substantial flicker while the
  active page was cleared and rebuilt. The final VAEG framebuffer was correct.
- **Root cause:** P5 used the common backend at stage 3, so the first SGP list
  already contained the edge LINE commands before endpoint RMW and the scene
  submitted a second edge list. It also rendered every frame into the single
  displayed FB0 source half; the VBLANK poll happened only after construction.
- **Correction:** P5 now uses stage 2 (grid/faces only), applies the shared
  exact endpoint partition once, submits one outline list, and renders into
  the hidden 200-line FB0 source half. After SGP idle and CPU stars complete,
  it waits for TSP VBLANK and selects the complete source through Graphics
  BIOS `$RollTo`. CPU endpoint/stars use the matching A0000h aperture segment
  for each source half. Explicit `FRAME_READY`, geometry-complete,
  star-complete, and SGP-idle state bytes guard the page selection; partial
  endpoint words remain exact masked RMW writes and are never SGP-full-filled.
- **Verification:** P4 raw GVRAM and screen remained byte-identical to the
  pre-change capture; P5 VA and VA2 captures show complete presented frames;
  three temporal checkpoints showed no visible construction frame. The P5
  source/partition guard, P4 alignment/slope matrices, CTest, and repository
  checks passed.
- **Evidence:** [final temporal report](../port/glass_orbit.md), [temporal
  checker](../../demos/glass-orbit/tools/verify-temporal.py), and
  [final scene](../../demos/glass-orbit/src/glass_scene.inc).
- **Milestone/task:** M97 P5 temporal rendering cleanup.
- **Commit:** [49242f3](https://github.com/nakatamaho/vaeg/commit/49242f3d3d739eb1602042cb6819314f328ef7ac).

### SGP wireframe demo corrupted its projected solid geometry

- **Status:** fixed in the revised M97 visual-gate candidate; G97 remains
  pending.
- **Symptom:** the program identified its four objects as a tetrahedron,
  cuboid, dodecahedron, and icosahedron, but the animated line sets did not
  consistently resemble those solids. It also used 320x200 output instead of
  the subsequently required 640x400 mode.
- **Root cause:** the projection routine saved one multiplication result in
  `DX`, then executed another one-operand 16-bit `IMUL`, which overwrote
  `DX:AX` before the two products were combined. The second object also used
  unequal X, Y, and Z extents and therefore was a cuboid rather than a regular
  hexahedron.
- **Correction:** preserve every intermediate Q7 product in memory, use equal
  extents for the cube, retain the verified degree-3/30-edge dodecahedron and
  degree-5/30-edge icosahedron tables, and render at 640x400 from two halves of
  a BIOS-defined 640x800 Graphic 0 framebuffer.
- **Verification:** NASM builds the revised COM, and two VAEG captures at
  distinct animation phases show the connected regular tetrahedron, cube,
  regular dodecahedron, and regular icosahedron on a 640x400 reference grid.
- **Evidence:** [M97 report](../agents/reports/m97_sgp_tekumani_commands.md).
- **Commit:** [7df8bc9](https://github.com/nakatamaho/vaeg/commit/7df8bc9529c012695fcb5d38fe677dba984c1eba).

### SGP LINE directions and SCAN behavior diverged from the Technical Manual

- **Status:** fixed in M97; G97 visual-regression verification remains
  pending and real-hardware timing remains unverified.
- **Symptom:** LINE interpreted the documented vertical and horizontal
  direction bits in each other's positions, and both SCAN commands only
  logged a TODO before command processing continued. The original-VA block
  decoder also accepted later-model width, height, and pitch bits that the VA
  descriptor reserves.
- **Root cause:** the SGP implementation carried separate reversed LINE masks,
  unimplemented SCAN command handlers, and one unconditional VA2-style block
  decoder. The local PC-88VA Technical Manual defines common LINE/BLT
  direction bits, complete SCAN results, and the original-VA field widths.
- **Correction (LINE part reverted in M106 after a hardware photo, and
  backported as M106a; see the M106 and M106a entry):** use `VD=0800h` and `HD=0400h` for LINE, select original-VA
  versus VA2 descriptor profiles explicitly, and execute SCAN RIGHT/LEFT
  incrementally with the documented SET COLOR boundary and destination
  updates. No SGP timing coefficient or save-state layout changed.
- **Verification:** the compiled selftest covers both descriptor profiles,
  all sixteen ROPs, destination-zero transfer, and SCAN first/middle/miss and
  packed-word-boundary cases. Linux debug build/selftest and 83 CTests passed,
  one external-fixture test skipped, and the MinGW cross build passed.
- **Evidence:** [M97 report](../agents/reports/m97_sgp_tekumani_commands.md).
- **Commits:** [ffb8521](https://github.com/nakatamaho/vaeg/commit/ffb85210c62f984108ad9d022f7d046107744f60),
  [7b788ed](https://github.com/nakatamaho/vaeg/commit/7b788edc6e657f2d9e8e48f759c5cab6eb7c4899).

### Historical SGP demo COMs used byte cycles for word-only VA registers

- **Status:** hardware-safe access correction applied; real-hardware
  validation remains open. The bundled COMs are rebuilt from the corrected
  common sources.
- **Symptom:** the SGP pseudo-sprite COM programs could freeze on real
  PC-88VA hardware even though VAEG accepted the same I/O sequence.
- **Root cause:** the demos wrote the 32-bit SGP command-list pointer as four
  byte cycles and wrote FB1 `DSA1` as three byte cycles. The period Tech manual
  and the VA BIOS use word writes at `0500h`/`0502h` and at `022eh`/`0230h`;
  byte access to those word ports is not hardware-safe. The BIOS also
  reasserts `0580h=10h` before each SGP kick.
- **Correction:** all generated SGP stages use word I/O for the command
  pointer and DSA1, byte I/O only for `0504h`/`0506h`, and reassert the BIOS
  GVRAM write mode before each kick. `SET WORK` remains the first command in
  every drawing list.
- **Verification:** NASM rebuilt `SGPDEMO1.COM` through `SGPDEMO6.COM` and
  `SGPD_7A.COM` through `SGPD_7D.COM`; the data-only D88 contains exactly
  those ten byte-matching payloads; the clean macOS CMake build and repository
  encoding/EOL/case checks passed. Real-hardware rerun remains a maintainer
  gate and is not claimed here.
- **Evidence:** [SGP demo investigation](sgp-pseudo-sprite-investigation.md),
  [uPD92017 SGP interface](upd92017-sgp.md), and the Tech-manual/BIOS
  disassembly notes recorded there.
- **Commit:** pending publication; no fixing commit is claimed in this checkout.


### Bootable PC-Engine EMS media froze before reaching the prompt

- **Status:** fixed in M90; G90 human gate remains pending.
- **Symptom:** the generated EMS supplemental D88 was data-only and could not
  boot. After retaining the PC-Engine 1.1 system files, SQEMM98 printed its
  banner but froze before the prompt, and its page test initially failed in
  native VA mode.
- **Root cause:** native VA accesses to `C0000H` through `CFFFFH` bypassed the
  retained EMS page pointers. SQEMM98 also inherited DOS assumptions that did
  not hold for PC-Engine: its memory test used a stale `DI`, its interrupt
  return did not preserve the loader's complete caller state, and it treated
  an incompatible request-header field as a mutable DOS command tail.
- **Correction:** native VA page-frame reads and writes now use the selected
  EMS pages. The SQEMM98 preparation step clears `DI`, preserves caller
  registers and flags, and uses validated built-in defaults. The media builder
  now retains the PC-Engine 1.1 IPL and fixed system files.
- **Verification:** ROM-less native VA mapping selftest, macOS/Linux/MinGW
  builds, Linux CI CTest 81/81, reproducible driver/media generation, and the
  structural validator passed. The selftest now sweeps all 832 logical pages
  and all four page-frame windows at 13MB; removing the native VA correction
  makes that test fail. Disposable VA1 and VA2 headless boots both reached the
  prompt at 13MB and reported a usable 647,168-byte RDEMS `C:` drive. The
  earlier 1MB run also copied/read back its 114-byte `CONFIG.SYS`.
- **Evidence:** [M90 validation report](../agents/reports/m90_va_ems_board.md).
- **Commit:** [a4b6170](https://github.com/nakatamaho/vaeg/commit/a4b6170824dbfb8d602ca1ade19c60778a6eff1c).
- **Regression coverage:** [081a2bb](https://github.com/nakatamaho/vaeg/commit/081a2bbffaa14e4bdcc7a9d5627f147bd00f9970).

### Windows JIS RO was not mapped to the guest underscore key

- **Status:** fixed in the hotfix; Windows manual verification remains a
  maintainer-side check.
- **Symptom:** Shift+RO on a Windows JIS keyboard produced no guest underscore.
- **Root cause:** the SDL2 Windows backend can report the JIS RO key as
  `SDL_SCANCODE_NONUSBACKSLASH` through `VK_OEM_102`, while the JIS mapper only
  recognized the other alias and `SDL_SCANCODE_INTERNATIONAL1`.
- **Correction:** JIS now aliases both `NONUSHASH` and `NONUSBACKSLASH` to the
  guest underscore code `0x33`. `VAEG_KBD_TRACE=1` also writes a Windows GUI
  trace to `vaeg-kbd-trace.log`, or to `VAEG_KBD_TRACE_FILE` when specified.
- **Verification:** Linux normal and VA-model selftests, CTest 2/2, repository
  validators, and the MinGW PE32+ build passed. The keyboard-map selftest now
  checks the `NONUSBACKSLASH` alias, and the trace-file path was exercised by
  the selftest run.
- **Evidence:** [JIS keyboard mapping](../../sdl2/kbdmap.c#L708) and
  [keyboard trace instructions](../../sdl2/README.md#keyboard-mapping).
- **Commit:** [0109944](https://github.com/nakatamaho/vaeg/commit/0109944756fd6049a20838fe340de565f6e061ba).

### SDL keyboard repeat events were discarded by the frontend

- **Status:** fixed in the hotfix; Windows manual verification remains a
  maintainer-side check.
- **Symptom:** holding a guest text or navigation key did not repeat on SDL2
  hosts even though SDL generated repeat keydown events.
- **Root cause:** sdlkbd_keydown() treated every repeat event as captured and
  returned before the keyboard mapper, so no guest make event was generated.
- **Correction:** repeat events now reach kbdmap_keydown() and use the existing
  guest key/action path. KANA and CAPS Lock repeats are intentionally
  suppressed so a held lock key cannot toggle the lock repeatedly; the existing
  guest-side
  KBEX_NONREP policy remains authoritative for non-repeat keys.
- **Verification:** Linux CI build, normal and VA-model selftests, CTest 2/2,
  and the MinGW cross-build passed. The keyboard-map selftest covers KANA lock
  behavior; both KANA and CAPS use the shared repeat-suppression branch.
- **Evidence:** [SDL keyboard dispatch](../../sdl2/sdlkbd.c#L36) and
  [keyboard mapping](../../sdl2/kbdmap.c#L1106).
- **Commit:** [813de6c](https://github.com/nakatamaho/vaeg/commit/813de6cb582fce1d4ae7d365d7aceb21acf078ab),
  [98c25da](https://github.com/nakatamaho/vaeg/commit/98c25dab5b8ffc901b01ed4a9475264492d11f05).

### Retired FMBOARD state payloads were silently accepted

- **Status:** fixed in M85; G85 human gate passed.
- **Symptom:** a state saved with a removed non-VA sound-board option could pass
  the generic FMBOARD version check and report a successful load even though
  the current tree no longer had the corresponding board or payload decoder.
- **Root cause:** after M84 removed the old PCM86, CS4231, AMD98, and related
  C-bus implementations, statsave_check() still used version-only validation
  for FMBOARD. flagload_fm() mapped an unsupported usesound value to an empty
  branch, so the obsolete payload could be skipped without an explicit
  compatibility result.
- **Correction:** M85 validates the usesound word and current payload size
  during preflight. Current VA and retained sound values remain accepted;
  M84-retired values fail before live-state mutation with an explicit
  retired-hardware error.
- **Verification:** the ROM-less selftest mutates a disposable state only at
  the FMBOARD usesound word, requires both check and load failure, and
  verifies unchanged CPU and memory state. Current save/load round-trip and
  HOSTFAT identity tests pass.
- **Evidence:** [M85 state-save report](../agents/reports/m85_state_save_section_cleanup.md).
- **Commit:** [a6493d2](https://github.com/nakatamaho/vaeg/commit/a6493d2f481a3744f528d1a19d5ee3663df59e90).

### OPN/OPNA synthesis state was not restored by save/load

- **Status:** fixed in M96g4; G96g human verification remains pending.
- **Symptom:** loading a state reset the YMFM OPN/OPNA synthesis phase and
  envelope state instead of resuming the saved sound. The VA OPN board also
  had no FM payload beyond its `usesound` word.
- **Root cause:** the FMBOARD section saved the register image and selected
  wrapper state, but not the active YMFM engine state. Its flag selection was
  also limited to `FMBOARD_VA_OPNA`, so `FMBOARD_VA_OPN` state was silently
  incomplete.
- **Correction:** the FMBOARD payload now covers both VA OPN and VA OPNA,
  serializes the complete YMFM bridge through the upstream `save_restore`
  API, restores it after device rebinding, and rejects the previous payload
  format with a state-version bump.
- **Verification:** Linux selftest, including save/load/save section-byte
  stability, passed after the correction; focused encoding, EOL, case, and
  clang-format checks passed. MinGW and the maintainer's sound human check
  remain part of G96g.
- **Evidence:** [FMBOARD state implementation](../../machine/statsave.c) and
  [YMFM bridge state implementation](../../sdl2/ymfmbridge.cpp).
- **Milestone:** M96g4.
- **Commit:** [cc3c9f4](https://github.com/nakatamaho/vaeg/commit/cc3c9f4e4dcc6d6058ef60d847fea088460173e7).

### CP/MVA EXM=1 directory grouping omitted large-program data

- **Status:** fixed in the uncommitted M76 working tree; commit pending because this task prohibits commit and push.
- **Symptom:** CP/MVA hung when running BACKGMMN.COM and CC2.COM; the guest loaded only the first approximately 16 KiB.
- **Root cause:** the writer emitted one directory entry per 16 KiB, but CPMBIOS.MAC has EXM=1 and CP/M groups two 16 KiB sub-extents in one logical entry.
- **Correction:** build_cpm_raw() now encodes grouped EX/RC entries, and parse_cpm_raw() rejects duplicate or gapped logical extents.
- **Verification:** 17 focused installer tests pass; real-data tools and BDS C disks round-trip completely for 12 and 14 files.
- **Evidence:** [CP/MVA installer](../../tools/cpmva/install_cpmva.py#L866), [focused tests](../../tools/cpmva/tests/test_install_cpmva.py#L260), and [setup guidance](../cpmva-setup.md#run-cpmva-in-vaeg).
- **Commit:** pending; no commit or push was performed.

### uPD9002 FF /7 executed a POP-like operation instead of the observed stack push

- **Status:** fixed in the M65 residue campaign; formal approval deferred to
  terminal G65m.
- **Symptom:** all 5,000 applicable G65 `FF /7` SST cases terminated normally
  but failed final architectural comparison. The expected state decremented
  `SP` by two and wrote the selected `r/m16` value to the stack; the actual
  state followed the inherited POP-like dispatch.
- **Root cause:** the active `FF` ModR/M group table routed `/7` to the
  obsolete `_pop_ea16` helper. The reconstructed M65a evidence proves the
  observable `FF /7` contract is a stack push, including the `r/m = SP` alias
  writing the decremented `SP`.
- **Correction:** `FF /7` now uses an M65a-owned push helper. It preserves the
  existing `FF /6` helper for the later M65d-owned SP-alias residue.
- **Verification:** the focused `vaeg_upd9002_m65a_ff7` test covers register,
  memory, and SP-alias forms. The selective M65a replay ran the exact 5,000
  owned hashes as `5,000 pass / 0 fail`, with zero timeout/crash and an M65d
  guard preserving the exact 144 `FF /6` G65 failures.
- **Evidence:** [M65a report](../agents/reports/m65a_upd9002_ff7.md) and
  [M65 expected/actual reconstruction report](../agents/reports/m65_campaign_expected_actual_reconstruction.md).
- **Commit:** [15f2ac8e](https://github.com/nakatamaho/vaeg/commit/15f2ac8e861c3cfedbc12acc9ef470925d00716c).

### uPD9002 BOUND used unsigned range comparison

- **Status:** fixed in the M65 residue campaign; formal approval deferred to
  terminal G65m.
- **Symptom:** 1,244 applicable G65 `62` BOUND SST cases failed final
  architectural comparison. Some cases expected a type-5 event but completed
  normally; others expected normal completion but entered type 5.
- **Root cause:** the active BOUND implementation compared the register
  operand and memory bounds as unsigned 16-bit values. The reconstructed M65b
  evidence proves the observable contract uses signed 16-bit lower and upper
  bounds with inclusive boundaries.
- **Correction:** BOUND now converts the selected register, lower bound, and
  upper bound to `SINT16` before applying the inclusive range decision. It
  continues to use the existing effective-address and synchronous type-5
  event-entry paths.
- **Verification:** the focused `vaeg_upd9002_m65b_bound` test covers
  signed lower/upper inclusivity, negative, positive, and cross-zero ranges,
  segment override, offset wrapping, physical wrapping, and type-5 frame
  preservation. The selective M65b replay ran the exact 1,244 owned hashes as
  `1,244 pass / 0 fail`, with zero timeout/crash, M65a `FF /7` protection,
  M65d `FF /6` guard preservation, and 3,565 former BOUND frame-only hashes
  still passing.
- **Evidence:** [M65b report](../agents/reports/m65b_upd9002_bound.md) and
  [M65 expected/actual reconstruction report](../agents/reports/m65_campaign_expected_actual_reconstruction.md).
- **Commit:** [d0e01694](https://github.com/nakatamaho/vaeg/commit/d0e01694a9b82b4cd16500743d77e45459c74be1).

### uPD9002 F7 /2 word NOT updated only the low memory byte

- **Status:** fixed in the M65 residue campaign; formal approval deferred to
  terminal G65m.
- **Symptom:** 1,113 applicable G65 `F7 /2` word NOT memory SST cases failed
  final architectural comparison. The expected RAM contained both complemented
  operand bytes, while the actual RAM complemented only the low byte.
- **Root cause:** the `_not_ea16` memory fast path applied `^= 0xffff` through
  the byte pointer `mem + madr`, so only the low byte was modified. The
  inhibited word path already used the 16-bit memory read/write helpers.
- **Correction:** `_not_ea16` now loads the little-endian word with
  `LOADINTELWORD`, complements all 16 bits, and stores the complete word with
  `STOREINTELWORD` on the direct memory path.
- **Verification:** the focused `vaeg_upd9002_m65c_f72` test covers register
  protection, low-memory word writes, odd-address word-path protection,
  segment override, indexed displacement, offset boundary behavior, high
  memory path preservation, FLAGS, IP, and neighbor preservation. The M65c
  replay ran the exact 1,113 owned hashes as `1,113 pass / 0 fail` and the
  complete selected `F7 /2` population as `5,000 pass / 0 fail`, with zero
  timeout/crash and M65a, M65b, M65d, and M65e guards preserved.
- **Evidence:** [M65c report](../agents/reports/m65c_upd9002_f72.md) and
  [M65 expected/actual reconstruction report](../agents/reports/m65_campaign_expected_actual_reconstruction.md).
- **Commit:** [8d338a52](https://github.com/nakatamaho/vaeg/commit/8d338a528a7c3b4a18636f2f3a4678ece6dbcd4f).

### uPD9002 FF /6 pushed the old SP value for the SP register operand

- **Status:** fixed in the M65 residue campaign; formal approval deferred to
  terminal G65m.
- **Symptom:** 144 applicable G65 `FF /6` SST cases failed final RAM
  comparison. All owned cases were register-form `r/m = SP` rows. The
  predecessor decremented `SP` but pushed the pre-decrement SP value.
- **Root cause:** `_push_ea16` read the register operand before invoking the
  push macro. For the SP alias case, the observable pushed value must be the
  decremented SP value produced by the push.
- **Correction:** `_push_ea16` now captures `SP - 2` for the register
  `r/m = SP` case before using the existing push path. Other register and
  memory-source forms remain unchanged.
- **Verification:** the focused `vaeg_upd9002_m65d_ff6` test covers SP alias,
  segment-prefixed SP alias, non-SP register, memory operand, and stack-wrap
  cases. The M65d replay ran the exact 144 owned hashes as
  `144 pass / 0 fail` and the complete selected `FF /6` population as
  `5,000 pass / 0 fail`, with zero timeout/crash and M65a, M65b, BOUND frame,
  M65c, and M65e guards preserved.
- **Evidence:** [M65d report](../agents/reports/m65d_upd9002_ff6.md) and
  [M65 expected/actual reconstruction report](../agents/reports/m65_campaign_expected_actual_reconstruction.md).
- **Commit:** [5cfc3540](https://github.com/nakatamaho/vaeg/commit/5cfc3540b5f1d78a7aace699d51729d272529552).

### uPD9002 wrapped segment-offset word accesses used contiguous linear bytes

- **Status:** fixed in the M65 residue campaign; formal approval deferred to
  terminal G65m.
- **Symptom:** the exact ten-case M65e tail failed final architectural
  comparison across `61`, `81 /6`, `FF /5`, `A5`, `9C`, `D1 /6`, `C8`, and
  `C4` forms. The mismatches involved registers, FLAGS, or represented RAM
  when a word operand crossed offset `0xffff`.
- **Root cause:** several inherited word paths treated the second byte as the
  next contiguous physical byte after `segment_base + 0xffff` rather than the
  byte at the same segment base with offset `0x0000`.
- **Correction:** M65e adds segment-offset word helpers and applies them only
  to the proven tail paths: `POPA`, V30 `PUSHF`, wrapped memory word ALU and
  shift operations, `MOVSW`, `LES`/`LDS`, far pointer fetches, and `ENTER`
  frame-copy reads and writes. Generic stack macros remain protected.
- **Verification:** the focused `vaeg_upd9002_m65e_tail10` test covers all
  eight structural tail forms. The M65e replay ran the exact ten owned hashes
  as `10 pass / 0 fail`; the original 7,511-hash G65 architectural residue
  replayed as `7,511 pass / 0 fail`, with zero timeout/crash and all M65a
  through M65d protected populations preserved.
- **Evidence:** [M65e report](../agents/reports/m65e_upd9002_tail10.md) and
  [M65 expected/actual reconstruction report](../agents/reports/m65_campaign_expected_actual_reconstruction.md).
- **Commit:** [c7bb5ee2](https://github.com/nakatamaho/vaeg/commit/c7bb5ee274441d608096e4a33e2eca5a2d5af3a4).

### uPD9002 segmented word helpers bypassed mapped-memory dispatch

- **Status:** fixed in M68; G68 approved at
  `d1e0225c4edb716893fe5579283fbf0915db72b9`.
- **Symptom:** PC-Engine/MS-DOS text output stopped scrolling normally after
  reaching the bottom row. New output repeatedly overwrote the last text row
  instead of moving existing lines upward.
- **Root cause:** the M65e A5/MOVSW segmented-word path delegated through a
  helper that correctly calculated 16-bit segment wrapping but then
  independently selected a flat `mem[]` fast path. For VA TVRAM and BMS
  mapped regions this bypassed the canonical mapped-memory dispatcher,
  callbacks, dirty/display side effects, and the active backing store such as
  `textmem[]`.
- **Correction:** segmented word helpers now own only segment-offset address
  formation and `0xffff`-to-`0x0000` wrapping. Contiguous words delegate to the
  canonical generic word API, and only the noncontiguous segment-wrap case
  splits into canonical byte accesses. No A5-, TVRAM-, BMS-, or `A0000h`-
  specific special case was added.
- **Verification:** focused M68 mapped-memory probes fail on the predecessor
  for the flat-`mem[]` bypass and pass after the fix for TVRAM, BMS, normal
  RAM, segmented word reads/writes, REP and non-REP MOVSW, DF=0/1, `FFFEh`,
  and `FFFFh -> 0000h` wrapping. The full architectural CI/full and
  fingerprint-full SST profiles preserve the approved G67 counts and digests,
  and the maintainer reported the PC-Engine/MS-DOS manual gate passed.
- **Evidence:** [M68 report](../agents/reports/m68_upd9002_segmented_word_mapped_dispatch.md).
- **Commit:** [90258f26](https://github.com/nakatamaho/vaeg/commit/90258f26207b7ce7dc3473a5df2811da4bb0c19c).

### IDP/TSP 0142H status reads erased stored status flags

- **Status:** fixed in M69; G69 remains pending human review.
- **Symptom:** reading the IDP/TSP `0142H` status port could return only
  `00H` or `40H`. Stored flags such as BUSY at bit 2 were erased, and any
  nonzero stored status falsely produced the VB bit.
- **Root cause:** `tsp_i142()` used the expression
  `tsp.status | (tsp.vsync) ? STATUS_VB : 0`. C parses that expression as
  `(tsp.status | tsp.vsync) ? STATUS_VB : 0`, so the stored status was first
  converted to a Boolean condition and then replaced by `STATUS_VB` or zero.
- **Correction:** the `0142H` input path now starts from `tsp.status` and
  orthogonally ORs `STATUS_VB` when `tsp.vsync` is active. No command timing,
  parameter-port behavior, rendering, state format, or broader IDP/TSP status
  semantics were changed.
- **Verification:** M69 adds a registered-I/O-path regression test covering
  the minimum BUSY/VB truth table, every non-VB single bit, representative
  combinations, VB idempotence, word `IN 0142H`, observable BUSY during
  `CMD_SYNC`, and exhaustive `256 x 2` stored-status/VB composition. The test
  fails on the predecessor with 508 exhaustive row failures and passes after
  the correction. Native non-external CTest, ASan/UBSan focused tests, MinGW
  build, repository invariants, and maintainer PC-Engine/MS-DOS runtime
  validation passed.

### WD33C93 PIO register access advanced the DATA/COMMAND windows

- **Status:** open; M75b2 fixes the demonstrated register-boundary defect,
  while the post-SELECT phase engine remains in progress.
- **Symptom:** the PCPLUS/SCHD low-level `07h Select without ATN` path
  stopped after CSR `11h`/COMMAND request.  The controller model treated the
  selected register as an ordinary auto-incremented byte file, cleared
  Auxiliary Status on `0CC0h` reads, and had no explicit DBR/CIP/BSY
  composition.  This could not reproduce the WD33C93 PIO host contract for
  the fixed DATA window or distinguish device CSR consumption from an 8259
  EOI.
- **Root cause:** the active C-Bus implementation conflated the WD33C93
  register address counter with the fixed COMMAND/DATA windows and used the
  emulated PIC path as the only observable interrupt state.  The complete
  M75a trace separately proves PIO mode (`Control=08h`, `0CC4h=02h`) and a
  missing post-`8Ah` transfer sequence; no DMA behavior is implicated.
- **Correction:** M75b2 adds fixed AR `18h`/`19h` windows, composes Auxiliary
  Status from DBR/CIP/BSY/PE plus the depth-one CSR latch, consumes the device
  CSR only through AR `17h`, and records unsupported 0CC4h DMA strobes and
  NEC AR `32h`/`34h`/`35h` accesses as hardware-pending.  DMA and 0CC6h
  hardware claims remain outside this checkpoint.
- **Verification:** `tools/qa/m75_scsi_controller.py`, the Linux debug
  build, and `vaeg --selftest` pass after the correction.  The guest trace
  still stops before AR `12h`-`14h`, AR `18h=20h`, and AR `19h` CDB transfer;
  the remaining phase-engine gap is tracked by M75c.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [7b5672b](https://github.com/nakatamaho/vaeg/commit/7b5672b9f6823d92f86b17592878f928c133e76b).
- **Evidence:** [M69 report](../agents/reports/m69_upd9002_idp_0142_status_composition.md).
- **Commit:** [6ef4f98e](https://github.com/nakatamaho/vaeg/commit/6ef4f98ec1be20054db2aeb9c4a44c6a3d2e36bf).

### PCPLUS STATUS requests were exposed before target phase readiness

- **Status:** corrected in M75d1; full G75 acceptance remains pending.
- **Symptom:** the PCPLUS/SCHD low-level `07h Select without ATN` path received
  `CSR=8Bh`, but its phase handoff was consumed by the main event pump before
  the foreground transfer setup returned. The guest then did not issue the
  STATUS `AR=18h <- 20h` request.
- **Root cause:** the controller released a pending target phase as soon as
  the preceding CSR was consumed by `AR=17h`. CSR-latch consumption and target
  readiness are separate gates. The raw `8Bh` was normalized correctly; the
  event was simply visible while the previous completion path was still active.
- **Correction:** pending phase requests now hold DBR low until a general
  controller processing event exposes the target REQ. Same-phase PIO
  continuation does not incur a phase-transition event. No guest address,
  CDB, filename, or transfer-count special case was added. REQUEST SENSE is
  implemented with a fixed no-sense DATA IN response because it is observed in
  the PCPLUS probe before INQUIRY.
- **Verification:** the real PCPLUS trace now shows `CSR=8Bh` at the guest
  `1B67h` wait path, `CS:[047Eh]=3Bh` after consumption, `1BA1h -> 1C14h ->
  1C32h`, STATUS data `00h` with `CSR=1Bh`, MESSAGE data `00h` with `CSR=1Fh`,
  and REQUEST SENSE DATA IN beginning with `70h`. Static M75 validation,
  focused CTest, Linux SDL2 build, and `--selftest` pass. The bounded trace
  did not yet reach the later 36-byte INQUIRY golden, so this entry remains
  separate from terminal G75 approval.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commits:** [1cd3edb](https://github.com/nakatamaho/vaeg/commit/1cd3edb2b3bcde572f00b8a1131bd05f66ee3bff),
  [e56a16e](https://github.com/nakatamaho/vaeg/commit/e56a16edf18985f95d78868fed73031a77514e88),
  [9e6919f](https://github.com/nakatamaho/vaeg/commit/9e6919fdb5aa04b2a8d100ace89747c73a5059fc),
  [07c1074](https://github.com/nakatamaho/vaeg/commit/07c1074a2c664e4b88bf4c8731cbcf4c5c4ad666).

- **Follow-up:** [4ab457b](https://github.com/nakatamaho/vaeg/commit/4ab457bd8361bed27fd8e09eaa25bbbe97644ed0)
  preserves DATA IN cursor state across repeated one-byte PIO requests, and
  [dafeae0](https://github.com/nakatamaho/vaeg/commit/dafeae0da3b4657371a6181b72c40874db30905c) resets that
  cursor only at actual phase boundaries.  Compact diagnostic controls are
  provided by [dca6090](https://github.com/nakatamaho/vaeg/commit/dca6090a01076f244697be157f2aa4d80eec3d20) and
  [52f9788](https://github.com/nakatamaho/vaeg/commit/52f9788a5c7d2c86beadddea3e4a135e7536046c).

### State-load rejection feedback disappeared with the State menu

- **Status:** fixed; corrected G55 human gate passed on 2026-07-22.
- **Symptom:** after rebuilding a changed HOSTFAT snapshot, selecting an older
  state correctly refused the load but appeared to do nothing. Reopening the
  State menu was the only way to find the rejection text.
- **Root cause:** the SDL2 frontend stored the preflight error in
  `state_status`, but rendered that string only inside the State menu. Choosing
  a load slot closes that menu before the next frame, so no rejection feedback
  remained visible.
- **Correction:** every rejected state load now opens a root-scope modal and
  blocks guest input until it is dismissed. When a valid state's only blocking
  preflight condition is its HOSTFAT identity (apart from the already accepted
  disk-change warning), the modal offers an explicit `Force load`. That path
  retains the current HOSTFAT mount state and read-only snapshot and warns that
  guest-cached FAT, directory, open-file, or file data may differ.
- **Verification:** Linux and Wine selftests proved strict rejection leaves CPU
  IP and guest memory unchanged. They also proved the explicit override
  restores the saved CPU/memory state without changing the currently mounted
  HOSTFAT digest. A PC-Engine GUI run displayed the mismatch modal, returned to
  the live guest on cancel, and restored the earlier guest state on explicit
  force; the maintainer accepted the focused interaction and explicitly
  declared the corrected G55 human gate passed.
- **Evidence:** [M55 task](../agents/tasks/M55_hostfat_integration.md) and
  [M55 report](../agents/reports/m55_hostfat_integration.md).
- **Commit:** [40b96aca](https://github.com/nakatamaho/vaeg/commit/40b96acaea8b925873d50c33f6fd3fc52dd71eb1).

### HOSTFAT 32 KiB clusters truncated files under PC-Engine

- **Status:** fixed in the M55 human-gate correction; corrected G55 retest
  pending.
- **Symptom:** the proposed 128 MiB HOSTFAT mounted and listed files, but
  PC-Engine reported only about 8 MiB free. More importantly, copying a
  generated 96 KiB file produced only 6144 bytes on writable guest media.
- **Root cause:** M55 used 2048-byte sectors and 16 sectors per cluster, making
  each FAT entry represent 32 KiB. The PC-Engine CONFIG.SYS block-device path
  does not accept that cluster size: the three-entry source chain advanced as
  only 2 KiB per entry. The separate PC-88VA 40 MB SASI layout uses 16 KiB
  clusters and does not establish 32 KiB support for this driver path.
- **Correction:** HOSTFAT now uses 1024-byte sectors and 16 sectors per
  cluster. Its 65,362 visible sectors still yield exactly 4084 FAT12 data
  clusters; reserved cluster identifiers `0FF0H`--`0FF5H` remain unavailable.
  The readable payload limit is 63.71875 MiB.
- **Verification:** a nonzero 96 KiB source copied byte-identically through
  PC-Engine. A separate 4 KiB marker allocated after a 60 MiB filler also
  copied byte-identically, proving that PC-Engine's approximately 8 MiB free-
  space display is not the readable-capacity limit. The snapshot selftest now
  asserts both allocation boundaries, and the generated-driver checker
  requires the corrected BPB.
- **Evidence:** [M55 task](../agents/tasks/M55_hostfat_integration.md) and
  [M55 report](../agents/reports/m55_hostfat_integration.md).
- **Commit:** [14157f7d](https://github.com/nakatamaho/vaeg/commit/14157f7d5888bbc6d1e9243f382506a8ced863a8).

### HOSTFAT Browse opened its popup under a different ImGui ID scope

- **Status:** fixed in M55; corrected G55 retest pending.
- **Symptom:** Configure -> HOSTFAT -> Browse appeared to do nothing on the
  SDL2 frontend.
- **Root cause:** the button called `ImGui::OpenPopup` inside the HOSTFAT child
  region, while `BeginPopupModal` ran later in its parent. ImGui popup IDs are
  relative to the current ID stack, so those two calls addressed different
  popup IDs.
- **Correction:** the child records a one-shot browser request; the parent
  consumes it and calls `OpenPopup` from the same ID scope as
  `BeginPopupModal`.
- **Verification:** GCC, Linux release, and MinGW builds completed, and an
  Xvfb-driven Configure interaction visibly opened the directory selector
  with navigation and Select/Cancel controls.
- **Evidence:** [M55 task](../agents/tasks/M55_hostfat_integration.md) and
  [M55 report](../agents/reports/m55_hostfat_integration.md).
- **Commit:** [5e83dfc9](https://github.com/nakatamaho/vaeg/commit/5e83dfc9a7ab47166c7be46a53c9bcf253307676).

### HOSTFAT discarded host modification timestamps

- **Status:** fixed in the M54 supplemental human-gate correction; maintainer
  timestamp display recheck pending.
- **Symptom:** every HOSTFAT file and directory appeared in PC-Engine with the
  timestamp `80-01-01 00:00` regardless of its host last-write time.
- **Root cause:** the snapshot scanner captured regular-file modification time
  only to detect source mutation, while the directory-entry writer always
  emitted FAT time `0000H` and date `0021H`.
- **Correction:** files, directories, the volume label, `.` and `..` now use
  host local last-write time at FAT's two-second resolution. Values clamp to
  the FAT 1980--2107 range. Directory type and time are checked before and
  after construction so the metadata addition remains transactional.
- **Verification:** GCC, Clang and ASan/UBSan CTest passed with exact FAT-field
  and range-clamp assertions; MinGW compiled the Windows `FILETIME` path and
  its Wine selftest passed. Final hosted and human results are recorded in the
  clean-room report.
- **Evidence:** [M54 clean-room report](../agents/reports/m54_hostfat_cleanroom_reimplementation.md)
  and [M54 task](../agents/tasks/M54_hostfat_readonly_prototype.md).
- **Commit:** [9c707a93](https://github.com/nakatamaho/vaeg/commit/9c707a93bc64ded691c756e205a2b7a0ef42c899).

### HOSTFAT clean-room dispatch emitted unsupported 80386 branches

- **Status:** fixed in the M54 clean-room provenance correction; supplemental
  maintainer gate pending.
- **Symptom:** the independently authored replacement driver initialized far
  enough for PC-Engine to reach `Ready`, but the first HOSTFAT DIR printed the
  initialization message and failed to list the snapshot.
- **Root cause:** NASM's unspecified CPU level relaxed long conditional jumps
  to the 80386 `0F 84H` encoding. NEC V30 does not decode `0F 84H` as that
  conditional branch, so the sector-read command did not reach its handler.
  A same-disk comparison excluded snapshot geometry and host transport; an
  8086-safe build passed with either tested resident-end ordering.
- **Correction:** the source fixes NASM at the 8086 CPU level and implements
  dispatch with short `JNE` plus 8086 `JMP`. The checker decodes all nine
  command edges and rejects all `0F 80H`--`0F 8FH` encodings.
- **Verification:** the final 528-byte driver completed root DIR, TYPE, and
  COPY in a private PC-Engine boot. The 6,780-byte copied file was re-extracted
  from the temporary D88 and matched its source byte-for-byte and by SHA-256.
  Clean GCC, Clang, ASan/UBSan, MinGW/Wine, and hosted results are recorded in
  the clean-room report.
- **Evidence:** [M54 clean-room report](../agents/reports/m54_hostfat_cleanroom_reimplementation.md)
  and [clean-room contract](../agents/research/m54_hostfat_cleanroom_spec.md).
- **Commit:** [bdcbeae8](https://github.com/nakatamaho/vaeg/commit/bdcbeae89b254dd02b8916104baac81c94f94a4d).

### HOSTFAT COPY rejected valid lifecycle requests and misclassified its FAT

- **Status:** fixed in the M54 human-gate correction; remaining G54 media and
  reset checks pending.
- **Symptom:** root-directory listing worked, but PC-Engine COPY first reported
  that the drive's driver could not execute the command. After that rejection
  was isolated, file copying failed during source reads.
- **Root cause:** the driver returned unknown-command status `8103H` for the
  valid `0DH` device-open and `0EH` device-close notifications that bracket
  COPY. Independently, its 8192-sector BPB described 4087 data clusters,
  crossing the 4085-cluster FAT12/FAT16 boundary. PC-Engine consequently read
  the packed FAT12 table as FAT16: cluster 2's successor became `0040H`, and a
  later packed pair became the invalid source LBA `AE18H`.
- **Correction:** open and close are explicit successful no-ops; write and
  write-with-verify remain write-protected. The backing image remains 8192
  sectors, but the BPB and host service expose only 8186 sectors, yielding
  exactly 4084 data clusters. The inaccessible final six sectors are rejected
  by the same pre-transfer range check as every other out-of-range request.
- **Verification:** the generated-driver checker requires both lifecycle
  comparisons, decodes the BPB, and fails if its data-cluster count reaches
  the FAT16 boundary. The ROM-less transport test rejects the first hidden
  sector without modifying guest memory. In a private live PC-Engine boot,
  COPY of neutral `TEST.TXT` returned to `Ready`, and destination DIR reported
  the exact 3958-byte length.
- **Evidence:** [M54 task](../agents/tasks/M54_hostfat_readonly_prototype.md)
  and [M54 report](../agents/reports/m54_hostfat_readonly_prototype.md).
- **Commits:** [bf6896d8](https://github.com/nakatamaho/vaeg/commit/bf6896d801c2d021f44cec43b7070531030c780a),
  [5faa8ca0](https://github.com/nakatamaho/vaeg/commit/5faa8ca0b04aac954a1da3d08c882c32651a0033).

### HOSTFAT used an IBM-sized request layout on PC-Engine

- **Status:** fixed in the M54 human-gate correction; G54 PC-Engine retest
  pending.
- **Symptom:** PC-Engine printed `HOSTFAT read-only drive ready` while loading
  `HOSTFAT.SYS`, then hung before completing CONFIG.SYS processing.
- **Root cause:** both the guest driver and emulator service treated the
  non-IBM block request as an 18-byte packet. PC-Engine uses a 13-byte common
  header, including eight reserved bytes at offsets 5--12, followed by the
  media/unit byte at `0DH`, transfer pointer at `0EH`, count or BPB pointer at
  `12H`, and starting sector at `14H`. The wrong initialization offsets made
  PC-Engine reclaim most of the resident driver and later execute overwritten
  code.
- **Correction:** the driver and host service now use the complete 22-byte
  layout. The ROM-less transport test fills the reserved header bytes with a
  nonzero pattern, and the generated-driver checker verifies the exact field
  displacements in emitted machine code so the former layout fails closed.
- **Verification:** clean GCC, Clang, and ASan/UBSan suites pass all 36 tests
  apart from the configured external-corpus skip; the former generated SYS is
  rejected by the strengthened checker and two independent corrected NASM
  outputs are byte-identical. A private live PC-Engine boot printed the ready
  message and reached the command prompt instead of hanging. G54 retains live
  DIR/TYPE/copy/write-protect and reset checks.
- **Evidence:** [M54 task](../agents/tasks/M54_hostfat_readonly_prototype.md)
  and [M54 report](../agents/reports/m54_hostfat_readonly_prototype.md).
- **Commit:** [a07a8c4a](https://github.com/nakatamaho/vaeg/commit/a07a8c4a764a2b5d8560bdbaea8f5ebc5c0edae4).

### VA mode did not expose the emulator-private value/string channels

- **Status:** fixed in M54; G54 PC-Engine integration review pending.
- **Symptom:** a PC-88VA guest driver using vaeg's established emulator-private
  interface could not exchange the scalar values required by a request-packet
  protocol. The generic and VA I/O paths also disagreed about whether ports
  `07EDH` and `07EFH` were present.
- **Root cause:** `np2sysp_bind()` attached both scalar and string callbacks to
  `07EFH`, so the later string attachment replaced the scalar callback. It
  attached only the generic I/O table even though active VA execution uses the
  separate VA table.
- **Correction:** `07EDH` now carries four-byte values and `07EFH` carries
  command/response strings in both the generic and VA tables. These remain
  emulator-private channels; no physical PC-88VA port was reassigned.
- **Verification:** the M54 ROM-less test sends a version probe through both
  tables, performs a sector transfer through the VA table, and verifies that
  malformed packet, count, LBA, destination, and unmounted-image failures do
  not modify the guest destination. G54 retains a real PC-Engine driver gate.
- **Evidence:** [M54 task](../agents/tasks/M54_hostfat_readonly_prototype.md)
  and [M54 report](../agents/reports/m54_hostfat_readonly_prototype.md).
- **Commit:** [f79b677c](https://github.com/nakatamaho/vaeg/commit/f79b677c1e48071779349a4ac3b404ed291f821a).

### REP-prefixed 0F could enter unverified 80286 protected-mode behavior

- **Status:** fixed by the G47-approved M48 fail-closed policy; G48 human
  review pending.
- **Symptom:** F2/F3-prefixed 0F could run inherited NP2 80286 system handlers;
  in particular, F2/F3 0F 01 F0 could set `MSW.PE`. A saved state with
  `MSW.PE` set could then activate legacy selector processing after import.
- **Root cause:** `v30op_repne[0x0f]` and `v30op_repe[0x0f]` inherited
  `i286c_cts`, while CPU286 state validation accepted `MSW.PE`. M47's source,
  runtime, and state audit demonstrated both active paths. No primary source
  or pinned V20 record establishes that behavior as correct uPD9002/V52
  semantics.
- **Correction:** both dispatch slots now latch an emulator diagnostic and
  restore the complete pre-instruction runtime state before DMA or VA-device
  scheduling. State preflight rejects `MSW.PE` transactionally; dormant
  descriptor residue with PE clear remains opaque and compatible. This is a
  safety policy, not an architectural instruction claim.
- **Verification:** a 522-case regression covers all F2/F3+0F second bytes,
  segment-prefix entry, PE-set runtime state, full CPU-state equality, memory
  equality, and persistent stop. Direct and full-file state tests prove the
  new rejection leaves CPU runtime, compatibility image, PCCORE, UPD9002, and
  memory unchanged. The M48 transition manifest accounts for every graph,
  provenance, and support row while preserving all M42/M43 historical files.
- **Evidence:** [ADR-0013](../agents/DECISIONS/ADR-0013-upd9002-rep0f-correctness.md),
  [M48 task](../agents/tasks/M48_upd9002_rep0f_implementation.md), and
  [M48 report](../agents/reports/m48_upd9002_rep0f_implementation.md).
- **Commits:** [bc00b370](https://github.com/nakatamaho/vaeg/commit/bc00b370480283dbf7f7529fc6345def87a7dc75)
  and [9924b85c](https://github.com/nakatamaho/vaeg/commit/9924b85ca13a87610571392968ca63bd74e85321).

### The M48 diagnostic-stop poll slowed active uPD9002 runtime execution

- **Status:** fixed in M73; G73 human review pending.
- **Symptom:** maintainer runtime testing found that older CI binaries through
  approved G43 remained fast, while the approved G48 binary was slow on the
  same notebook workload. The slowdown was host-runtime visible and did not
  require an SST semantic mismatch.
- **Root cause:** M48 correctly added fail-closed REP-prefixed `0F`
  diagnostics, but the scheduler hot loop tested the diagnostic latch through
  an out-of-line `upd9002_diagnostic_pending()` function after every
  `v30c_step()`. For ordinary execution the result is almost always false, so
  this became a high-frequency call overhead on every uPD9002 instruction.
- **Correction:** the diagnostic state remains a single shared latch, but the
  pending test is now an inline macro reading the latch reason directly. The
  REP+0F fail-closed behavior, message, state atomicity, and diagnostic getter
  remain unchanged.
- **Verification:** the focused M48 diagnostic, M68 mapped-memory, M69 status,
  M70 prefix/string, full ROM-less CTest suite, normal macOS build, and MinGW
  cross build passed. The MinGW executable
  `/tmp/vaeg-m73-inline-diagnostic.exe` had SHA-256
  `cd3cd52fc5b83b9831acebfd7a2b1178b4ad7c18e657f2bd0bbd3e47cc547221`; the
  maintainer reported it was fast.
- **Evidence:** [M73 task](../agents/tasks/M73_upd9002_post_m49_performance_regression.md)
  and [M73 report](../agents/reports/m73_upd9002_post_m49_performance_regression.md).
- **Commit:** [e7ac7e93](https://github.com/nakatamaho/vaeg/commit/e7ac7e930c685e565bff131a42fe48f08c799990).

### Invalid CPU286 state payloads could partially alter the machine

- **Status:** fixed in M44 implementation; G44 human review pending.
- **Symptom:** a malformed CPU286 section, or a legacy payload selecting a CPU
  type other than V30, could be discovered only while loading raw live state,
  after unrelated machine sections had begun to change.
- **Root cause:** the CPU286 section used the generic raw binary statsave path,
  which had no CPU-specific size/type validation and no complete preflight
  before live-section application.
- **Correction:** introduced a dedicated CPU286 serialization adapter and
  statsave handler. It validates the complete temporary payload, requires
  `CPUTYPE_V30`, constructs temporary runtime state, and commits the runtime and
  opaque compatibility image together only after full-file preflight.
- **Verification:** invalid CPU type, malformed declared size, and truncation
  tests preserve CPU runtime, compatibility bytes, PCCORE, UPD9002 registers,
  and memory. Raw-G41/current bidirectional tests preserve every valid CPU286
  and UPD9002 payload byte, including reset and CPU_SHUT behavior.
- **Evidence:** [M44 state-boundary report](../agents/reports/m44_upd9002_state_boundary.md)
  and [M44 task](../agents/tasks/M44_upd9002_state_boundary.md).
- **Commits:** [2895c113](https://github.com/nakatamaho/vaeg/commit/2895c11354c73b1758b6c06fad4b5c5ec8e68570)
  and [8e709db3](https://github.com/nakatamaho/vaeg/commit/8e709db3431a3a7c64f7040c4cf719e5102de559).

### Portable V30/uPD9002 execution did not match the VA CPU path

- **Status:** fixed in M9.
- **Symptom:** the initial portable C core could not reliably execute the VA
  firmware and software paths handled by the frozen V30 core.
- **Root cause:** the portable opcode tables and reset handoff were missing or
  incorrectly mapping V30 behavior, including REPC carry semantics, REPC
  dispatch, POP SP, V30 IRET/trap handling, and preservation of V30 CPU type
  during reset.
- **Correction:** ported the required V30 handlers and table wiring, matched
  uPD9002 POP SP behavior, and restored the legacy V30 reset/mode handoff.
- **Evidence:** [V30/uPD9002 map](../agents/reports/m9_v30_map.md) and
  [M9 boot comparison](../agents/reports/m9_boot_debug.md).
- **Commits:** [b9b0da1](https://github.com/nakatamaho/vaeg/commit/b9b0da147d501e67e14eaba0a90d91f7a05eaf3b),
  [27b1712](https://github.com/nakatamaho/vaeg/commit/27b1712d15c9b1cd1af84bc92e625fc26bfea92e),
  [7765038](https://github.com/nakatamaho/vaeg/commit/77650387f3e62f602ca9fe4410fc22777202f48c),
  [dcb6939](https://github.com/nakatamaho/vaeg/commit/dcb6939492e3fd896a17ad2052484b7bb3b77ccd), and
  [ee1e9e9](https://github.com/nakatamaho/vaeg/commit/ee1e9e91e8fab4a2c4177a09a13def44c3603d03).

### Direct-mode FDD DMA stopped before a sector was transferred

- **Status:** fixed in M9.
- **Symptom:** after switching the VA FDD interface to direct mode, a
  1024-byte Read Data operation transferred only 35 bytes in the portable
  build, preventing normal disk boot.
- **Root cause:** the portable V30 loop used the plain V30 DMA pump instead of
  the VA-aware i286 cadence used by the frozen implementation.
- **Correction:** routed the active V30 execution and step loops through the
  VA-aware DMA pump and honored extended DRQ state.
- **Verification:** differential FDC/DMAC traces showed the same channel,
  range, and bank with the transfer reaching 1024 bytes.
- **Evidence:** [M9 boot comparison](../agents/reports/m9_boot_debug.md).
- **Commit:** [cc7a154](https://github.com/nakatamaho/vaeg/commit/cc7a154d2c4839a1a59d67cbfccb865a18f8f695).

### SDL2 pacing starved host-time work and diverged from legacy frame skip

- **Status:** fixed in M9.
- **Symptom:** FDD motor/seek sound events could remain dead or stuck, and
  automatic frame skipping did not follow the established VAEG cadence.
- **Root cause:** a simplified pending-frame loop stopped pumping the host
  tick while waiting and did not preserve the legacy NOWAIT/fixed/auto-skip
  state machine.
- **Correction:** serviced task and host ticks on every outer loop iteration
  and restored one-frame-at-a-time legacy auto-skip pacing with a bounded
  catch-up limit.
- **Verification:** `--pacelog`, FDD host-event testing, and the G9 timing
  comparison.
- **Evidence:** [M9 boot and pacing analysis](../agents/reports/m9_boot_debug.md).
- **Commits:** [0909547](https://github.com/nakatamaho/vaeg/commit/090954705ac235c1b47692bf9376e87c21b257d0) and
  [733b4fa](https://github.com/nakatamaho/vaeg/commit/733b4faf1804953967b23bce84c533db1e7c9926).

### Runtime handles and pointers were truncated on 64-bit Windows

- **Status:** fixed in M11.
- **Symptom:** MinGW LLP64 builds could truncate `FILE *`, handle, callback,
  and runtime pointer values stored through 32-bit `long`, risking crashes or
  invalid file/state access.
- **Root cause:** ILP32 assumptions inherited from the Win32 tree were used in
  active 64-bit runtime structures and conversions.
- **Correction:** stored runtime file handles as `FILEH`, introduced
  pointer-sized runtime conversions, and removed unsafe pointer-to-long
  comparisons while preserving serialized formats.
- **Verification:** the LLP64 audit classified each conversion and the MinGW
  build completed after the corrections.
- **Evidence:** [M11 LLP64 audit](../agents/reports/m11_llp64_audit.md).
- **Commits:** [3f0f4ce](https://github.com/nakatamaho/vaeg/commit/3f0f4ce8356503b5fd43713e5893aace84354afd),
  [08723d5](https://github.com/nakatamaho/vaeg/commit/08723d561930d88267d5935e6192d891e010467a), and
  [7faae73](https://github.com/nakatamaho/vaeg/commit/7faae736d711faa04e36100c5644dd70be42c1fc).

### VA backup memory was not consistently loaded and saved by SDL2

- **Status:** fixed in M11, with portable lookup aligned again in M19.
- **Symptom:** VA backup state could be missed or not persisted across active
  SDL2 sessions, depending on frontend and state-path selection.
- **Root cause:** the portable main lifecycle did not explicitly load/save VA
  backup memory, and path selection differed from the intended portable
  executable-local/user-state policy.
- **Correction:** connected backup-memory load/save to SDL2 startup/shutdown
  and unified its path priority with active configuration lookup.
- **Verification:** state-path tests and human persistence checks.
- **Evidence:** [M11 portability task](../agents/tasks/M11_mingw_macos.md) and
  [M19 portable runtime task](../agents/tasks/M19_portable_runtime.md).
- **Commits:** [06aaa90](https://github.com/nakatamaho/vaeg/commit/06aaa90a95952932d0f9aaebd2624d28f0863bfd) and
  [4d4f8a0](https://github.com/nakatamaho/vaeg/commit/4d4f8a01d4033f09898305d0d0353aedcb65bb10).


### Configuration and backup memory silently shared host state

- **Status:** fixed in M74.
- **Symptom:** normal launches could silently read configuration and backup
  memory from executable or per-user state directories, and VA and VA2 shared
  one backup-memory filename. Deterministic runs in separate working
  directories could therefore inherit unrelated host state or cross-model
  backup contents.
- **Root cause:** the SDL2 frontend retained executable/user-state fallback
  lookup and selected one `vabkupmem.dat` path before the final boot model was
  known.
- **Correction:** configuration now defaults to `./vaeg.cfg`; backup memory
  defaults to `./vabkupmem.dat` for VA and `./va2bkupmem.dat` for VA2/VA3;
  `--cfg` and `--bkupmem` select exact paths; `--no-cfg` and `--no-bkupmem`
  disable both reads and writes; and no fallback or implicit migration occurs.
- **Verification:** CLI/parser and persistence selftests, ROM-less current-
  directory smoke runs for both models, explicit-path and disabled-mode smoke
  runs, native trace-enabled and trace-disabled builds, and the MinGW cross
  build.
- **Evidence:** [M74 deterministic debug harness report](../agents/reports/m74_debug_harness.md).
- **Commit:** [433e6e3](https://github.com/nakatamaho/vaeg/commit/433e6e31a89ed7af4cbff6a7a6a269c634913faa).

### JIS Kana and punctuation scancodes produced incorrect guest keys


- **Status:** fixed in M14.
- **Symptom:** JIS Yen/pipe and related punctuation could be missing or mapped
  to US physical positions, and the Right Alt Kana-lock path did not behave as
  the selected JIS/Roman mode required.
- **Root cause:** several SDL scancodes needed explicit JIS physical actions;
  the US keytop translation and JIS physical preset could not share all
  punctuation assumptions.
- **Correction:** separated JIS physical mappings from US keytop actions and
  corrected Kana and punctuation bindings without injecting text directly.
- **Verification:** ROM-less mapping tests and the M14 human JIS/US keyboard
  gate.
- **Evidence:** [M14 keyboard mapping task](../agents/tasks/M14_keyboard_mapping.md)
  and [keyboard mapping reference](keyboard-mapping.md).
- **Commits:** [57be6f1](https://github.com/nakatamaho/vaeg/commit/57be6f1a658620a182f0efecacf2cf51aa7c0576) and
  [8bb09b4](https://github.com/nakatamaho/vaeg/commit/8bb09b40854a8e24ac59465d4c7a134f07c134d1).

### VA2/VA3 could silently use the wrong model ROM set

- **Status:** fixed in M18.
- **Symptom:** the flat historical ROM layout allowed VA and VA2/VA3 ROMs with
  overlapping names to be confused, producing model-dependent startup
  failures that were difficult to diagnose.
- **Root cause:** one unsuffixed lookup namespace was used for distinct model
  ROM contents.
- **Correction:** VA keeps unsuffixed files while VA2/VA3 requires MAME-style
  `*_va2.rom` names with no VA fallback; size, CRC32, and SHA-1 diagnostics
  identify mismatches.
- **Verification:** G18 model boot checks and checksum diagnostics.
- **Evidence:** [M18 ROM layout task](../agents/tasks/M18_rom_layout.md).
- **Commit:** [f59c106](https://github.com/nakatamaho/vaeg/commit/f59c106e4789217326cb53153908de49873a9e7b)
  and its linked M18 topic history.

### SDL2 dropped the rightmost VA guest pixel

- **Status:** fixed in M21.
- **Symptom:** the right edge of the 640-pixel VA display was one pixel short.
- **Root cause:** the legacy converter produces a 641-pixel row containing a
  left guard followed by 640 guest pixels, but SDL2 uploaded the first 640
  pixels and therefore displayed the guard while dropping guest pixel 639.
- **Correction:** retained the converter contract but uploaded from the first
  guest pixel and made uniform-frame checks use the same visible span.
- **Verification:** ROM-less checks cover the guard, guest pixels 0 and 639,
  and the 641-pixel backing row; the maintainer confirmed the edge display.
- **Evidence:** [M21 SDL2 display task](../agents/tasks/M21_sdl2_display_effects.md).
- **Commit:** [caaf97c](https://github.com/nakatamaho/vaeg/commit/caaf97c56dd39e861c12537a38b6b31b43bd8722).

### V30 LOOP timing made firmware BEEP delays too short

- **Status:** fixed in M21.
- **Symptom:** BASIC `BEEP` duration was shorter than original VAEG/hardware
  behavior in VA and VA2/VA3 modes.
- **Root cause:** opcode `E2` inherited i286 LOOP timing instead of the V30
  timing used by ROM delay loops.
- **Correction:** added a V30-specific LOOP handler using 17 clocks when taken
  and 5 clocks on termination, leaving i286, PIT, audio, and frozen code
  unchanged.
- **Verification:** ROM-less timing tests and maintainer VA/VA2 BASIC BEEP
  comparison.
- **Evidence:** [M21 SDL2 display task](../agents/tasks/M21_sdl2_display_effects.md).
- **Commit:** [a06ab6e](https://github.com/nakatamaho/vaeg/commit/a06ab6ec24f03116152492fa3a0e3c69d87830ad).

### Restored archive mounts disappeared from the FDD menu

- **Status:** fixed in M22.
- **Symptom:** an archive-extracted FDD image remained mounted after restart
  but its filename was no longer shown in the FDD menu.
- **Root cause:** the menu used transient archive/frontend state instead of
  the live FDD mount path restored from configuration.
- **Correction:** render FDD1/FDD2 labels from live disk state, including the
  delayed insertion path, and preserve full-path hover text.
- **Verification:** M22 persistence gate across restart.
- **Evidence:** [M22 disk-image drop task](../agents/tasks/M22_disk_image_drop.md).
- **Commit:** [afeee5b](https://github.com/nakatamaho/vaeg/commit/afeee5b20e23a27b4f5a1e75024fe1dbb0afe5f).

### Archive loading was unavailable or failed on POSIX Japanese paths

- **Status:** fixed in M22.
- **Symptom:** Linux release builds could report archive support unavailable;
  archives containing UTF-16LE/Japanese entry names could fail with a locale
  conversion error.
- **Root cause:** release dependency availability varied by build host, while
  LibArchive pathname conversion ran under the startup C locale.
- **Correction:** pinned the release archive dependency stack and perform
  POSIX entry-name decoding under a thread-local UTF-8 locale without changing
  global process locale.
- **Verification:** Linux release selftest/smoke and a Japanese 7z basename
  regression case.
- **Evidence:** [M22 disk-image drop task](../agents/tasks/M22_disk_image_drop.md).
- **Commits:** [bd905a2](https://github.com/nakatamaho/vaeg/commit/bd905a2b78fd950b9a8cc76c44427f25150f6445) and
  [c05411e](https://github.com/nakatamaho/vaeg/commit/c05411e5760d57d9530949a18fc4b19550ba0c2c).

### FDD Open exposed managed extraction storage after an archive drop

- **Status:** fixed in M32; macOS arm64 archive-browser check passed.
- **Symptom:** after dragging and dropping a ZIP, 7z, or LZH archive, opening
  FDD1/FDD2 Open started the browser in the managed user-state extraction
  directory instead of the directory containing the source archive.
- **Root cause:** the FDD browser always derived its initial directory from the
  live mounted image path. Archive mounts necessarily replace that path with
  an extracted image path, while the archive loader retained no association
  with the source archive directory.
- **Correction:** retain the source directory per mounted drive and extracted
  image, use it only when the live mount still matches, and store the
  association beside each managed image so it survives application restart
  and is removed by the existing prune lifecycle.
- **Verification:** ROM-less dropmedia tests cover ZIP and 7z source capture,
  metadata reload, drive/path matching, and unrelated-path rejection. Two
  apparent macOS arm64 failures used a stale executable copied to the wrong
  destination and were not valid results. With the `ce26003` build installed
  at the actual test location, the maintainer confirmed that FDD Open starts
  in the source ZIP directory and declared the defect fixed. The macOS
  MacPorts and MinGW cross targets build successfully and the full ROM-less
  selftest passes.
- **Evidence:** [M32 command-line startup task and G32 follow-up](../agents/tasks/M32_cli_startup_overrides.md#g32-archive-browser-follow-up).
- **Commit:** [ce26003782cec9b93639cc34b2e33c5de3e63d8a](https://github.com/nakatamaho/vaeg/commit/ce26003782cec9b93639cc34b2e33c5de3e63d8a).

### VA1 PC-Engine 1.00 selected a stack in banked TVRAM

- **Status:** fixed in M29; focused human boot gate passed.
- **Symptom:** a clean PC-Engine 1.00 system disk booted in VA2/VA3 but failed
  to complete startup in VA mode.
- **Root cause:** system-memory bank 1 exposed the full legacy 256KB
  `A0000H-DFFFFH` text backing to the CPU although VA TVRAM is only 64KB at
  `A0000H-AFFFFH`. The memory probe therefore selected `D000:FFFx` for its
  stack. A VA ROM switch from bank 1 to backup-memory bank 9 hid a pushed map
  value; the subsequent pop restored `FFFFH`, selected bank F, and corrupted
  stack/interrupt state.
- **Correction:** limited VA1 CPU-visible bank-1 TVRAM to 64KB, returned
  open-bus ones, and ignored writes in `B0000H-DFFFFH`, including
  boundary-crossing word access.
- **Verification:** ROM-less aperture tests and successful maintainer VA1
  PC-Engine 1.00 boot.
- **Evidence:** [M29 VA1 TVRAM aperture task](../agents/tasks/M29_va1_tvram_aperture.md).
- **Commit:** [c17d64a](https://github.com/nakatamaho/vaeg/commit/c17d64a71f6f32cf9ce6cd070da7ae3e68899af6).

### The M29 TVRAM clamp regressed VA2 V3 BASIC

- **Status:** fixed during M31 verification.
- **Symptom:** M28 could enter and use VA2 V3 BASIC, while its direct child
  M29 froze after entering BASIC. VA1 PC-Engine 1.00 still required the M29
  aperture correction.
- **Root cause:** the M29 `A0000H-AFFFFH` limit was implemented in shared
  `tvram_*()` handlers without a model check, so it changed the VA2/VA3
  memory path as well as VA1. NEC specifications identify 64KB of TVRAM in
  VA1 and 256KB in VA2/VA3.
- **Correction:** apply the 64KB/open-bus behavior only to `PCMODEL_VA1` and
  preserve the 256KB bank-1 backing behavior for `PCMODEL_VA2`. This matches
  the documented physical TVRAM capacities; the VA2 V3 BASIC regression test
  also exercises the active `A0000H-DFFFFH` mapping.
- **Verification:** ROM-less tests cover both model-specific mappings. Human
  testing confirmed VA2 V3 BASIC and VA1 PC-Engine 1.00; the separate inherited
  VA1 V3 BASIC command failure remains open.
- **Evidence:** [M29 VA1 TVRAM aperture task](../agents/tasks/M29_va1_tvram_aperture.md),
  [M31 CLI boot-model task](../agents/tasks/M31_cli_boot_model.md),
  [NEC PC-88VA specification](https://support.nec-lavie.jp/support/product/data/spec/cpu/b047-1.html),
  [NEC PC-88VA2 specification](https://support.nec-lavie.jp/support/product/data/spec/cpu/b048-1.html),
  [NEC PC-88VA3 specification](https://support.nec-lavie.jp/support/product/data/spec/cpu/b049-1.html),
  and the [PC-88VA hardware comparison](http://www.pc88.gr.jp/~va/va-hard.html#mem).
- **Commit:** [c580222](https://github.com/nakatamaho/vaeg/commit/c5802228f1d8f7cf91b41d1182aaad4ebd30ccea).

### VA BMS bank zero hid 128KB of conventional memory

- **Status:** M30's open-bus interpretation was corrected in M52 and G52
  passed. The post-G90 expansion-memory-default hotfix regressed this policy;
  the follow-up correction described below restores it.
- **Symptom:** enabling I/O Bank Memory with 640KB main memory prevented
  CONFIG.SYS RAM-disk and MSE registration. Reducing main memory to 512KB
  avoided the failure by leaving `80000H-9FFFFH` unused.
- **Affected scope:** CPU byte/word and SGP word access to the 128KB BMS
  aperture, both while BMS was disabled and after the driver reset the bank
  selector to zero.
- **Demonstrated root cause:** the M30 portable handlers treated selector zero
  as expansion bank zero and permanently overlaid `80000H-9FFFFH`. RDBMS 1.21
  instead selects a nonzero bank for each transfer and writes zero in its
  `ResetBank` macro to restore conventional memory.
- **Correction:** selector zero now passes through ordinary main RAM; selectors
  1 through N map one-to-one onto N allocated 128KB banks. Invalid nonzero
  selectors remain open bus. CPU and SGP paths use the same rule.
- **Verification:** the updated ROM-less lifecycle test covers disabled and
  enabled selector-zero pass-through, bank-one isolation, ordinary-reset
  retention, and disable-time restoration. Maintainer guest testing with
  640KB main memory is the G52 gate.
- **Evidence:** [M30 historical task](../agents/tasks/M30_va_bms_window.md) and
  [M52 corrected I/O Bank Memory task](../agents/tasks/M52_io_bank_memory.md).
- **Commit:** [5eb04ae9](https://github.com/nakatamaho/vaeg/commit/5eb04ae91a9900833096bb43b3b599d358c099c5).

### VA bank memory defaulted to the PC-9801 compatibility port

- **Status:** fixed in the M52 implementation; G52 passed.
- **Symptom:** a clean VAEG configuration selected `00ECH`, so a PC-88VA bank
  memory driver configured for the machine-native `01D0H` control port could
  not select the emulated banks without a matching manual configuration
  change.
- **Affected scope:** clean configurations and invalid persisted BMS port
  values. An explicitly saved valid `00ECH` selection remains supported and
  is not migrated.
- **Demonstrated root cause:** the restored portable dialog inherited the
  first generic BMS choice from the frozen frontend. The bundled historical
  specification help identifies `00ECH` as the PC-9801 choice and `01D0H` as
  the PC-88VA-01/02 choice, but the active default still used `00ECH`.
- **Correction:** made `01D0H` the active clean-config default, invalid-value
  fallback, and first GUI choice while retaining `00ECH` as an explicit
  compatibility option. BMS remained disabled by default at M52; the later
  expansion-memory-default hotfix enables it without changing the port choice.
- **Verification:** the ROM-less selftest checks the exact port constants and
  copied runtime default; Linux and MinGW clean release builds pass their
  selftests, including BMS configuration/window lifecycle coverage. A
  black-box run loading `BMS_Port=1234` logs fallback to `01d0` before machine
  startup.
- **Evidence:** [M52 I-O Bank Memory task](../agents/tasks/M52_io_bank_memory.md).
- **Commit:** [e9ad63e3](https://github.com/nakatamaho/vaeg/commit/e9ad63e3d720e8dad14d5a63289f3d3443b54422).

### VA zero-based BMS mapping hid 128KB of 640KB main RAM

- **Status:** fixed in the post-G90 follow-up hotfix.
- **Symptom:** after the expansion-memory-default hotfix, PC-Engine could boot
  with only 512KB visible, and selecting 640KB in the BIOS produced repeated
  invalid-drive-name errors or a damaged startup screen in both VA and VA2
  modes.
- **Affected scope:** CPU byte/word and SGP word access at
  `80000H-9FFFFH`, with or without an installed BMS driver. The 16MB BMS,
  native `01D0H` port, and 13MB EMS defaults remain valid.
- **Demonstrated root cause:** commit `2425f99` changed selector zero from the
  M52 main-RAM pass-through into BMS storage and numbered expansion banks from
  zero. The BIOS still advertised 640KB, while RDBMS selected nonzero banks for
  transfers and wrote zero afterward. Each reset-to-zero operation therefore
  exposed a different 128KB allocation instead of restoring upper main RAM.
- **Correction:** selector zero again reaches ordinary main RAM and selectors
  1 through N map the configured N BMS banks in both CPU and SGP paths. Clean
  configuration continues to provide 640KB main RAM, an enabled 128-bank
  (16MB) BMS at `01D0H`, and 13MB EMS.
- **Verification:** the ROM-less lifecycle selftest covers disabled and
  enabled selector-zero pass-through, bank-one isolation, reset retention,
  disable-time restoration, and unchanged BMS storage. Normal macOS and MinGW
  cross-builds completed. With the reproducibly generated development D88,
  both VA and VA2 booted with 640KB to `Ready`, and `DIR C:` returned the BMS
  RAM disk without the invalid-drive-name failure.
- **Evidence:** [M52 I/O Bank Memory task](../agents/tasks/M52_io_bank_memory.md)
  and [PC-88VA BMS/EMS environment notes](pc88va-utility-media.md#bank-memory-manager).
- **Commit:** [c52bd8d](https://github.com/nakatamaho/vaeg/commit/c52bd8dbc62dfabc5d7bbbc50b4fbfe7bd6deef4).

### Original VA ignored the RDBMS native-port override

- **Status:** fixed in the post-G90 development-disk hotfix.
- **Symptom:** the generated disk detected the 16MB BMS and registered RDBMS
  in VA2 mode, but original-VA mode reported that no BANKRAM board was
  installed and fell back to taking 128KB at segment `8000H`.
- **Affected scope:** RDBMS 1.21 on original-VA PC-Engine boots using the
  native `01D0H` BMS port. VA2 accepted the existing `-P1D0` line.
- **Demonstrated root cause:** RDBMS's own documentation states that some
  `CONFIG.SYS` parameters cannot be set on an original VA. The distributed
  `RDBMS.SYS` embeds the PC-9801-compatible `00ECH` port at offset `001AH`, so
  original-VA boot ignored `-P1D0` and probed a port different from VAEG's
  configured native VA port.
- **Correction:** the development-disk builder preserves the source archive,
  verifies the exact original driver hash and `EC 00` bytes, then changes only
  the generated copy's embedded default to `01D0H`. `CONFIG.SYS` retains
  `-P1D0` for models that accept parameters; at this stage VAEG intentionally
  did not mirror the board at the compatibility port.
- **Verification:** two complete builds produced byte-identical D88 images.
  The disk-extracted driver had the expected patched hash and `D0 01` word.
  Original-VA and VA2 640KB boots both reached `Ready`, and `DIR C:` accessed
  the RDBMS RAM disk without the BANKRAM warning.
- **Evidence:** [PC-88VA BMS/RDBMS environment notes](pc88va-utility-media.md#bank-memory-manager).
- **Commit:** [e08fd93](https://github.com/nakatamaho/vaeg/commit/e08fd938e6157ad9d05bb26dab6acc2842b3d192).

### Fixed BMS driver could not probe the VAEG native-first bank device

- **Status:** fixed in M97e; real VA/VA2 guest confirmation remains pending.
- **Symptom:** with the unchanged development-disk `BMSDRVA.SYS`, the guest
  reported the compatibility `00ECH` probe and only one visible bank even
  though VAEG was configured with the native `01D0H` device and its full
  capacity.
- **Affected scope:** BMS selector I/O during VA and VA2 startup, including
  software that probes `00ECH` before selecting the native VA port.
- **Demonstrated root cause:** the fixed BMS driver probes `00ECH`, while the
  VAEG device had been registered only at the configured `01D0H` address. An
  unhandled compatibility-port read therefore looked like a one-bank device;
  the disk driver was not defective and is intentionally unchanged.
- **Correction:** when BMS is enabled, register the same bank-selector
  callbacks at both `01D0H` and `00ECH`. The native `01D0H` setting remains the
  default and preferred configuration; both aliases share one bank state and
  storage, without adding a second device or modifying `BMSDRVA.SYS`.
- **Verification:** the ROM-less selftest selects banks through each alias in
  both native-preference and compatibility-preference configurations, checks
  that reads report the shared selection, and retains the existing aperture,
  reset, and disable lifecycle checks. Linux debug build, selftest, repository
  encoding/EOL/case checks, and diff validation pass.
- **Evidence:** [M97e BMS dual-port report](../agents/reports/m97e_bms_dual_port.md),
  [PC-88VA BMS/EMS environment notes](pc88va-utility-media.md#bank-memory-manager).
- **Commit:** [8386b4b](https://github.com/nakatamaho/vaeg/commit/8386b4b2986edaeac6660f9622c343d96ec1e50c).

### Z80 state-codec rejection was ignored by the state coordinator

- **Status:** fixed in M39.
- **Symptom:** a save whose embedded Z80 status revision was unsupported could
  continue through `statsave_load()` as though the subsystem CPU had restored
  successfully, leaving a partially loaded machine rather than reporting the
  incompatible state.
- **Affected scope:** revision-1 subsystem state loading under both production
  Z80 selections; valid revision-1 images are unchanged.
- **Demonstrated root cause:** the subsystem C bridge returned `void` and
  discarded `Z80C::LoadStatus()`'s Boolean result; `flagload_subsystemcpu()`
  therefore had no failure to propagate.
- **Correction:** return success/failure from the subsystem save/load bridge
  and convert a codec rejection into `STATFLAG_FAILURE` in the existing state
  coordinator. No scheduler or status-image layout changed.
- **Verification:** the ROM-less state test saves a valid complete state,
  copies it, changes only revision-1 byte 59 to unsupported revision 2, and
  requires top-level `statsave_load()` failure under both `legacy` and
  `suzukiplan`; the original image then loads and re-saves successfully.
- **Evidence:** [M39 integration task](../agents/tasks/M39_z80_integration.md)
  and [M39 integration contract](z80-compatibility-integration.md#state-boundary-and-error-handling).
- **Commit:** [23b7071](https://github.com/nakatamaho/vaeg/commit/23b70711b84deb027a1c8dbf11e6284b65d0d4fe).

### uPD9002 guest-visible FLAGS images lost or loaded reserved bits

- **Status:** fixed in the M60a implementation; G60a candidate review pending.
- **Symptom:** the saved FLAGS word in every executing `INT3`, `INT imm8`, and
  interrupting `INTO` frame lost bits 12 through 15. `POPF` and `SAHF` also
  loaded reserved bits 3 and 5 instead of forcing them to zero.
- **Affected scope:** guest-visible FLAGS materialization for software
  interrupt frames and `PUSHF`, plus the SST-observed loading rules for
  `POPF` and `SAHF`. Interrupt eligibility, vectoring, frame placement,
  stack addressing, `IRET`, and final FLAGS comparison contracts are
  unchanged.
- **Demonstrated root cause:** the software-interrupt path saved
  `REAL_FLAGREG`, which masks the internal FLAGS word to 12 bits. The V30
  `POPF` path copied the popped low FLAGS bits directly, and `SAHF` copied AH
  directly, so neither path applied the target-observed zero rule for bits 3
  and 5.
- **Correction:** construct the interrupt and `PUSHF` images explicitly from
  all 16 stored FLAGS bits plus the split overflow bit, and apply explicit,
  instruction-specific masks when loading `POPF` and `SAHF`. `LAHF` remains
  unchanged.
- **Verification:** focused deterministic tests cover ordinary, 64-KiB
  segment-wrap, and 20-bit physical-wrap frames and all affected bit rules.
  The complete architectural SST population improved from 84,329 to 60,582
  failures: all 19,968 directly targeted records passed, as did 3,565 BOUND
  and 214 divide-fault records that use the corrected saved-FLAGS primitive.
  No hash became newly failing, and all required profiles completed with zero
  timeout or crash. Hosted Linux GCC/Clang/ASan, macOS, Windows-MinGW, Z80
  conformance, repository-invariant, and architectural-ratchet jobs passed.
- **Evidence:** [M60a task](../agents/tasks/M60a_upd9002_flags_materialization.md)
  and [M60a report](../agents/reports/m60a_upd9002_flags_materialization.md).
- **Commit:** [aab78b78](https://github.com/nakatamaho/vaeg/commit/aab78b78a2473ce35b1e28a9af7420e46e72a1c4).

### uPD9002 IRET loaded reserved FLAGS bits 3 and 5

- **Status:** fixed in the M60e implementation; G60e candidate review pending.
- **Symptom:** 3,769 of the 5,000 applicable `CF IRET` SST records failed
  because the restored FLAGS value retained reserved bits 3 and 5 from the
  stack.
- **Affected scope:** real-mode uPD9002 `IRET` FLAGS restoration only. Stack
  word order, logical and physical stack addresses, restored IP and CS, final
  SP, termination, interrupt entry, and other FLAGS instructions are
  unchanged.
- **Demonstrated root cause:** the V30 `IRET` path masked the popped FLAGS word
  with `0x0fff`, which made bits 3 and 5 loadable. Complete pre-fix replay
  showed that the SST-observed rule forces both bits to zero while every other
  observed IRET rule already matched.
- **Correction:** use the IRET-specific `0x0fd7` stack mask, clearing only
  bits 3 and 5. The underdetermined bit 8 and the existing internal high-FLAGS
  representation are deliberately preserved.
- **Verification:** deterministic focused tests cover ordinary, 16-bit
  segment-wrap, and 20-bit physical-wrap stack reads and explicit FLAGS bit
  rules. The complete CF population improved from 1,231 pass / 3,769 fail to
  5,000 pass / 0 fail. Architectural full failures fell from 59,941 to
  56,172, with no newly failing hash, timeout, crash, or protected-form
  regression.
- **Evidence:** [M60e IRET task](../agents/tasks/M60e_upd9002_iret.md) and
  [M60e report](../agents/reports/m60e_upd9002_iret.md).
- **Commit:** [7f815acb](https://github.com/nakatamaho/vaeg/commit/7f815acb26f1be546bbcfd5de12972235dfd175c).

### uPD9002 C6/C7 register forms wrote the ModR/M extension register

- **Status:** fixed in the M61 implementation; G61 candidate review pending.
- **Symptom:** 1,088 C6 and 1,120 C7 applicable SST records failed. The
  encoded destination did not receive the immediate, and a different register
  could change instead.
- **Affected scope:** register-destination forms of `C6 /0 MOV r/m8, imm8` and
  `C7 /0 MOV r/m16, imm16`. Their memory forms and all other instruction
  families are unchanged.
- **Demonstrated root cause:** both register-form paths selected ModR/M bits
  5:3 through `REG8_B53` or `REG16_B53`. Complete pre-fix replay and direct
  code inspection show that the executed SST population selects the
  destination through r/m bits 2:0. The 161 C6 and 154 C7 pre-fix
  register-form passes are exactly the records where those two fields happen
  to name the same register; they are not value-coincidence passes.
- **Correction:** select the byte or word register through `REG8_B20` or
  `REG16_B20`. Immediate fetch, instruction length, FLAGS, termination, and
  the memory paths are unchanged.
- **Verification:** focused tests cover all eight byte-register encodings, all
  eight word-register encodings, immediate edge values, paired-byte and
  unrelated-register preservation, and representative memory displacement,
  segment-override, 16-bit offset-wrap, and 20-bit physical-wrap cases.
  Complete G61 SST results are recorded in the milestone report.
- **Evidence:** [M61 task](../agents/tasks/M61_upd9002_mov_immediate_register.md)
  and [M61 report](../agents/reports/m61_upd9002_mov_imm_register.md).
- **Commit:** [90fa7dec](https://github.com/nakatamaho/vaeg/commit/90fa7dec5d46708a807851f61ae0792ee39e9b8f).

### uPD9002 AAM ignored its encoded radix

- **Status:** fixed in the M62 implementation; G62 candidate review pending.
- **Symptom:** 4,803 of the 5,000 applicable `D4 AAM` SST records failed.
- **Affected scope:** real-mode uPD9002 `AAM imm8` result and FLAGS
  materialization. `D5 AAD` is unchanged.
- **Demonstrated root cause:** the active handler skipped the encoded
  immediate and always divided AL by 10. It also derived SZP from AX rather
  than the final AL and retained unrelated FLAGS state.
- **Correction:** consume the immediate as the SST-observed radix, place the
  quotient and remainder in AH and AL, apply the observed immediate-zero
  normal-result rule, and materialize the exact result FLAGS.
- **Verification:** the complete D4 population is 5,000 pass / 0 fail,
  including radix values 0, 1, 2, 9, 10, 11, 16, and 255; D5 remains 5,000
  pass / 0 fail.
- **Evidence:** [M62 task](../agents/tasks/M62_upd9002_semantics_bundle.md)
  and [M62 report](../agents/reports/m62_upd9002_semantics_bundle.md).
- **Commit:** [c55e5730](https://github.com/nakatamaho/vaeg/commit/c55e57305052b2670f0edf4f1e9bda6041cb0c80).

### uPD9002 ROR4 retained the old AL high nibble

- **Status:** fixed in the M62 implementation; G62 candidate review pending.
- **Symptom:** 4,692 of the 5,000 applicable `0F 2A ROR4` SST records failed.
- **Affected scope:** V30 packed-BCD `ROR4` register and memory operands only.
- **Demonstrated root cause:** the handler merged the source low nibble into
  the old AL high nibble instead of transferring the complete source byte to
  AL. The destination calculation was otherwise structurally correct.
- **Correction:** write the rotated destination first, preserving the AL
  alias case, then transfer the original complete source byte to AL.
- **Verification:** all 5,000 register and memory ROR4 records pass, including
  displacement, prefix, 16-bit offset-wrap, and physical-wrap partitions.
- **Evidence:** [M62 task](../agents/tasks/M62_upd9002_semantics_bundle.md)
  and [M62 report](../agents/reports/m62_upd9002_semantics_bundle.md).
- **Commit:** [e74d814f](https://github.com/nakatamaho/vaeg/commit/e74d814f4397a5d832e7fbef675a93df4160bb2f).

### uPD9002 decimal and ASCII adjust used inherited 286 behavior

- **Status:** fixed in the M62 implementation; G62 candidate review pending.
- **Symptom:** the complete G61 populations contained 34 DAA, 64 DAS, 124
  AAA, and 4,716 AAS architectural failures.
- **Affected scope:** `27 DAA`, `2F DAS`, `37 AAA`, and `3F AAS` only.
  `D4 AAM` and `D5 AAD` are independently governed.
- **Demonstrated root cause:** the inherited handlers did not implement the
  SST-observed V30 high-adjust branch and FLAGS rules. AAA/AAS additionally
  adjusted AX as a word, allowing a carry or borrow across AL/AH where the
  observed behavior adjusts the two bytes independently.
- **Correction:** add V30-specific low/high adjustment decisions, result
  materialization, AF/CF/SZP/OF rules, and byte-local AAA/AAS AH changes.
- **Verification:** each of DAA, DAS, AAA, and AAS is 5,000 pass / 0 fail;
  their exact pre-fix union contains 4,938 hashes.
- **Evidence:** [M62 task](../agents/tasks/M62_upd9002_semantics_bundle.md)
  and [M62 report](../agents/reports/m62_upd9002_semantics_bundle.md).
- **Commits:** [33bec007](https://github.com/nakatamaho/vaeg/commit/33bec0078328fdaf6612188b6341c6e938f6dcb6)
  and [bfd9710b](https://github.com/nakatamaho/vaeg/commit/bfd9710bdac52ec5092871a2f5595a34212df1f2).

### uPD9002 shifts used the inherited normalized-count paths

- **Status:** fixed in the M62 implementation; G62 candidate review pending.
- **Symptom:** 19,139 applicable shift records failed across the C0, C1, D2,
  and D3 `/4` through `/7` subforms.
- **Affected scope:** 8-bit and 16-bit SHL/SAL/SHR/SAR register and memory
  forms. Rotate subforms `/0` through `/3` are unchanged.
- **Demonstrated root cause:** the inherited group paths normalized counts
  and materialized destination and FLAGS with rules that differ from the
  complete V30 SST population, especially at zero, width, and beyond-width
  counts. Subform `/6` also required the evidence-proven SHL behavior.
- **Correction:** route only shift subforms through width-specific raw-count
  helpers with exact destination, CF, OF, AF, SZP, and count-zero
  preservation rules; retain the existing rotate paths.
- **Verification:** all 40,000 shift hashes pass, and all 40,000 protected
  rotate hashes remain architecturally green.
- **Evidence:** [M62 task](../agents/tasks/M62_upd9002_semantics_bundle.md)
  and [M62 report](../agents/reports/m62_upd9002_semantics_bundle.md).
- **Commit:** [2cdaed95](https://github.com/nakatamaho/vaeg/commit/2cdaed95072d74bbf7187ae854fb31d3886c995d).

### uPD9002 DIV and IDIV used inherited result and exception rules

- **Status:** fixed in the M64 implementation; G64 candidate review pending.
- **Symptom:** 12,486 applicable records failed across `F6 /6`, `F6 /7`,
  `F7 /6`, and `F7 /7`.
- **Affected scope:** byte and word unsigned and signed division arithmetic,
  result placement, divide-error decisions, and pre-event FLAGS only.
- **Demonstrated root cause:** the inherited paths used result, overflow, and
  FLAGS rules that differ from the complete V20 SST contract. The word signed
  path also exposed the host-language minimum-signed-value divided by `-1`
  hazard.
- **Correction:** use widened arithmetic with explicit zero and overflow
  checks, materialize the observed quotient/remainder and pre-event FLAGS,
  and retain the G60d-approved type-0 entry machinery unchanged.
- **Verification:** all four 5,000-case populations pass; the exact 214-case
  saved-FLAGS dependency set remains green.
- **Evidence:** [M64 task](../agents/tasks/M64_upd9002_div_idiv.md) and
  [M64 report](../agents/reports/m64_upd9002_div_idiv.md).
- **Commit:** [63f12b4e](https://github.com/nakatamaho/vaeg/commit/63f12b4e2bc38999efec66a43042673111e242fe).

### uPD9002 packed-BCD string operations used incomplete inherited behavior

- **Status:** fixed in the M64 implementation; G64 candidate review pending.
- **Symptom:** 91 `ADD4S` and 304 `SUB4S` architectural records failed, while
  `CMP4S` was monitor-authorized but remained an implementation gap.
- **Affected scope:** `0F20 ADD4S`, `0F22 SUB4S`, and `0F26 CMP4S`.
- **Demonstrated root cause:** the inherited ADD4S/SUB4S paths used
  incompatible decimal-adjust and address-wrap behavior, and no CMP4S
  handler existed.
- **Correction:** apply the independently observed packed-decimal carry,
  borrow, comparison, register-update, and logical/physical wrapping rules;
  implement CMP4S without a destination write.
- **Verification:** all three 1,000-case full populations pass; ROL4 and ROR4
  remain 5,000 pass / 0 fail.
- **Evidence:** [M64 task](../agents/tasks/M64_upd9002_div_idiv.md) and
  [M64 report](../agents/reports/m64_upd9002_div_idiv.md).
- **Commit:** [60385167](https://github.com/nakatamaho/vaeg/commit/60385167cede30a3c06e97373a92646e19021523).

### uPD9002 monitor-authorized bit-operation forms were incomplete

- **Status:** fixed in the M64 implementation; G64 candidate review pending.
- **Symptom:** six exact monitor-authorized forms remained classified as
  implementation gaps even though their byte/word and CL/immediate sibling
  forms were present.
- **Affected scope:** the expanded `TEST1`, `CLR1`, `SET1`, and `NOT1`
  opcodes `0F10` through `0F1F`.
- **Demonstrated root cause:** dispatch and handlers were missing for
  `0F13`, `0F15`, `0F16`, `0F17`, `0F1E`, and `0F1F`.
- **Correction:** add only the evidence-derived word/CL and NOT1 forms,
  including exact bit-index, register/memory, FLAGS, and instruction-length
  behavior, then activate their complete pre-approved structural sets.
- **Verification:** every one of the sixteen expanded 5,000-case populations
  passes. `0FFF BRKEM` is not counted: v20 has metadata but no SST shard, so
  selected and executed coverage is exactly zero.
- **Evidence:** [M64 task](../agents/tasks/M64_upd9002_div_idiv.md) and
  [M64 report](../agents/reports/m64_upd9002_div_idiv.md).
- **Commit:** [99c6388d](https://github.com/nakatamaho/vaeg/commit/99c6388df903dfc69432730cc9fa908a83946774).


### SCSI DATA IN ended without reporting an early phase change

- **Status:** corrected in M75d1; terminal G75 acceptance remains pending.
- **Symptom:** when a host allocation exceeded the target response, the AR19
  pump continued until the host count reached zero and never exposed the
  target's STATUS phase with the residual transfer count.
- **Demonstrated root cause:** DATA IN completion was tested only against the
  host-programmed remaining count; `cmdpos` exhaustion was not converted into
  the WD33C93 unexpected-information-phase status.
- **Correction:** [ca29efb](https://github.com/nakatamaho/vaeg/commit/ca29efb)
  preserves residual TC and emits `0x48 | (phase & 7)` (4Bh for STATUS) when
  response data ends first.  When TC ends first, the unrequested suffix is
  discarded and normal completion advances to STATUS.
- **Verification:** focused M75 QA, Linux SDL2 build, and
  `vaeg_m75_scsi_controller` CTest pass.  Normal-speed guest evidence for
  the short INQUIRY path is still outstanding.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).

### Transfer Info completion encoded the wrong phase and consumed post-count requests

- **Status:** corrected in M75d1; G75 manual acceptance remains pending.
- **Symptom:** TUR completion was logged as `1Ah` while the next request was STATUS (`8Bh`), and the following STATUS/MESSAGE-IN request could be consumed or regenerated instead of remaining available for the next Transfer Info.  Message-In completion and Negate ACK also produced the wrong lifecycle.
- **Demonstrated root cause:** successful completion used `0x10 | MCI` instead of the WD33C93A `1MCI` encoding; REQ and ACK were coupled; the post-count REQ was not an independent retained bus state; Message-In was treated like a normal post-count phase; and command admission rejected Level-I Negate ACK solely because a Level-II state was active.
- **Correction:** derive completion from the next service status (`0x18 | (service_status & 7)`), retain the post-count REQ with its sequence/phase/direction across CSR read, split target REQ and initiator ACK transitions, return `20h` after the Message-In byte while holding ACK, and make Negate ACK clear ACK without directly generating bus-free status.  Transfer-count writes are traced and SBT semantics are explicit.
- **Verification:** compiled controller-path selftest (21 named cases), focused CTest, controller QA, Linux SDL2 selftest/build, MinGW cross-build, and semantic-limit real-ROM trace.  The real trace now shows `1Bh` for TUR STATUS, retained request IDs across `1Fh`, `20h`, and later `85h`, INQUIRY DATA IN with 32 reads and `4Bh` residual completion, and no unexplained `010000h`.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [4e17c6f](https://github.com/nakatamaho/vaeg/commit/4e17c6f3fee67642ca69329147808cd18c71c9a7).

### M100s2 — recording start used a stale audio clock origin

- **Symptom/scope:** native FFV1 recording can reject start with
  `audio_clock_origin_invalid`; an audio grid ahead of generated PCM also waits
  for samples outside the guest interval. Applies to recording-enabled builds.
- **Demonstrated cause:** start captured guest/stream clock state before arming
  the audio capture, although arming may advance its watermark. The advancing-arm
  fixture rejects the old origin. The grid also used generated count N rather
  than the last generated sample index N-1; bounded-generation tests distinguish
  the interval endpoints, including the initial negative origin.
- **Correction:** adopt the already human-tested inherited audio correction:
  snapshot guest/stream/capture state after arm, validate rate/epoch/counters,
  use N-1, and calculate signed-origin rational offsets with checked wide
  arithmetic. Preserve split FIFO cursor semantics and fail-closed clock checks.
- **Verification:** native session/runtime integration/clock/Matroska4/4 and
  focused strict ASan/UBSan4/4. The two source files are byte-identical to the
  accepted macOS candidate. No new device/performance or Windows runtime claim.
- **Task/evidence:** [M100s2 acceptance](../agents/tasks/M100s2_recording_h264_boundary.md#accepted-ffv1-human-gate-and-main-integration).
- **Fixing commit:** [942a831a](https://github.com/nakatamaho/vaeg/commit/942a831ab68452d4148da604a1a7b2c1b7f878ea).

### M100s2 — ordinary TSP video changes ended an interactive recording

- **Symptom/scope:** a GUI recording ends at a guest TSP line-count/geometry
  change, preventing continuous DOS-to-game recording. Equal-size15/24kHz and
  manual rotation also need new fixed-descriptor files rather than stopping REC.
- **Demonstrated cause:** the coded descriptor incorporates canonical canvas
  height; the tap rejects its change, and the earlier safety policy finalizes
  without rearming. That avoids the prior emulator exit but cannot continue
  ordinary guest video transitions. The first new handoff candidate also tried
  initial audio discard again: real FIFO first_sample is its immutable origin,
  not its current read cursor, causing audio_discard_underflow at the split.
- **Correction:** approved GUI-only automatic files, old staged interval closed
  through boundaryT, changed snapshot seeded atT in a fresh per-file queue/mux.
  FIFO/grid/sample cursor persist without a second discard. Guest frequency is
  included even at equal canvas size; reset-driven monitor changes close the
  old clock/audio epoch before reset and rearm on its first frame. No padding,
  rescaling, cropping or batch auto-restart. Global frame limits/REC time persist;
  collision/error preserves finalized files and stops recording, not the guest.
- **Verification:**18 synthetic parts independently decode to61 exact RGB/alpha
  frames/48800 stereo sample frames; same-epoch sample/frame identities join
  without gaps/duplicates. Repeated parts, fixed FIFO origin, reset/new epoch,
  waiting/empty/limit and target collision assertions pass. ON25/one skip,
  OFF16 plus ROM-less1, strict focused ASan/UBSan4 pass. Owned-only workers pass.
  Authorized headless real-GUI-start geometry and final Release-object actual
  rotation/reset probes reach1200/exit0; all parts video/audio-decode. Not a
  DIGDUG-specific, physical Windows/device or full-guest sanitizer acceptance.
  MinGW build/import and full-worker cross-compilation pass.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [automatic handoff contract and limits](../recording-v1/screen-change-stop.md#current-automatic-splitting-policy).
- **Fixing commits:** [5b0eb6c1](https://github.com/nakatamaho/vaeg/commit/5b0eb6c129a6a4e01d24d757b2dc55d53fd49fdc),
  [9147dfa5 reset/state-load scope guard](https://github.com/nakatamaho/vaeg/commit/9147dfa530d2a486e0ca304cb5b3576fbba8e41b).
  The latter keeps generic state-load/rewind notifications on cancellation,
  tested from a valid active fixture, rather than silently auto-restarting.

### M100s2 — a screen-size change during GUI recording exited the emulator

- **Symptom/scope:** a neutral15kHz integration case exits when the guest changes
  video mode during recording. It reproduces with right rotation and without;
  the no-recording control reaches1200 frames.
- **Demonstrated root cause:** the fixed-descriptor native tap rejects the new
  geometry, but the frontend treats its recording error as a fatal emulator
  error and calls `taskmng_exit`. The reproduced exit is status1, not an ASan
  address fault; rotation alone is not the demonstrated cause.
- **Correction:** a C99 frontend boundary finalizes already accepted complete
  intervals before generic cancellation, stops interactive recording on screen
  settings/descriptor changes, and continues the guest. Other GUI recording
  errors and frame limits also stop recording, not the emulator. No resized
  frame is appended and no segment is silently restarted. Batch CLI failures
  and batch frame-limit exits retain their existing contracts.
- **Verification:** policy and actual queue/encoder/mux tests cover saved/empty/
  failed stops, batch failure and GUI frame limits. ON24/24, OFF15/15, GUI/FPS
  ROM-less1/1, focused ASan/UBSan2/2 pass. Real GUI-start automation with final
  minimal-LGPL Release objects saves the old stream and reaches1200 guest
  frames; independent FFmpeg CRC/video/audio decode passes. Original media
  remains untouched, all private evidence outside Git. Static MinGW build/import
  audit, cross-build integration and focused Wine policy pass; native Windows
  human confirmation remains pending. Full guest UBSan diagnostics are a separate
  unresolved issue below, not claimed clean.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [reproduction, contract, artifact and validation limits](../recording-v1/screen-change-stop.md).
- **Fixing commit:** [105e5cac](https://github.com/nakatamaho/vaeg/commit/105e5cac38962c5e408891a98f8620f61edd733b).

### M100s2 — title FPS stayed zero with the frame counter hidden

- **Symptom/scope:** title-bar FPS stays0.0 when FPS is enabled but the separate
  frame-counter display is disabled; its past intermittent appearance can
  depend on those display settings. This concerns title FPS, not an OSD item.
- **Demonstrated root cause:** `scrnmng_framedisp_tick` updated the FPS meter
  only when `framedisp_enabled` (the FRAME visibility option) was true, while
  the title used the independent FPS visibility bit. The same guard exists in
  [pre-recording main](https://github.com/nakatamaho/vaeg/commit/f81b1af9ae820b15c7ac29ac2fe29d8a641883bc);
  this is not introduced by the BGRA conversion.
- **Correction:** always update the draw-rate measurement; keep the two title
  visibility switches independent. No fabricated60FPS or recording-clock change.
- **Verification:** SDL title regression exercises FPS-only, FPS+FRAME, neither,
  and FRAME-only with120 draws/2s. Before the fix, FPS-only fails with stable
  `FPS_DISPLAY_DEPENDS_ON_FRAME_VISIBILITY mode=8`; afterwards measured60.0 and
  each visible/hidden title field are correct. Full macOS ROM-less test passes
  1/1, OFF build passes, and MinGW build/import audit passes. Startup measurement
  delay or a paused guest can legitimately show0.0. Native Windows review pending.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [current follow-up](../recording-v1/recording-ui-followup.md).
- **Fixing commit:** [9b0c44d7](https://github.com/nakatamaho/vaeg/commit/9b0c44d7c2d9044834f7078f0d41790f2c688d61).

### M100s2 — recording settings clipped controls in the default window

- **Symptom/scope:** the recording details window is too small or extends beyond
  the application viewport, hiding settings/buttons; long input labels/status
  text also consume space outside the visible form.
- **Demonstrated root cause:** this dialog retained a fixed 720x420 first-use
  size without the shared viewport/font-aware dialog preparation. A remembered
  small size bypassed that default, and the form placed long labels beside
  inputs and action buttons after all content instead of reserving a footer.
- **Correction:** use the common centered, font-scaled opening size bounded to
  95 percent of the current work area on each appearance. Wrap descriptions,
  place input labels above full-width fields, scroll settings/status separately,
  and reserve the bottom row for appropriately sized start/close buttons.
- **Verification:** ROM-less GUI regression checks five viewport/font profiles
  (640x400, 1280x800, 320x480, and 640x400/320x240 with double-size fonts), each
  seeded with a remembered 128x72 window and long status. Assert viewport bounds,
  opening size, reachable child scroll end, and visible/unscrolled footer.
  Local macOS ROM-less test passes 1/1; native Windows visual review is pending.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [recording follow-up](../recording-v1/recording-ui-followup.md).
- **Fixing commit:** [ee5ebc8d](https://github.com/nakatamaho/vaeg/commit/ee5ebc8d1c4b5efbbf2489639803f1b0b3abf8ee).

### M100s2 — FFV1 Matroska output omitted full-range RGB metadata

- **Symptom/scope:** archive files report unknown range/matrix rather than
  describing their full-range, 8-bit packed RGB pixels. The separately reported
  VLC white-to-yellow/red-cast symptom is still OPEN below.
- **Demonstrated root cause:** the custom Matroska writer reconstructs codec
  parameters, but filled color properties only for H.264, not FFV1. Independent
  inspection of the Windows-produced public file confirms the omission.
- **Correction:** declare full-range RGB and eight-bit components in the FFV1
  codec parameters; retain limited-range BT.709 for H.264. No RGB values change.
- **Verification:** mux/decode regression assertions check these properties;
  macOS recording tests pass 22/22. The new Windows Release public fixture
  reports `pc`/`gbr`/8-bit, independently decodes to all 180 original RGB frames,
  and has identical encoded payloads/timestamps for all 360 video/PCM packets.
  Native Windows/VLC confirmation remains pending; this is not a demonstrated
  correction of the reported player tint.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [evaluated source, artifact and limitations](../recording-v1/recording-ui-followup.md).
- **Fixing commit:** [8a7ca19a](https://github.com/nakatamaho/vaeg/commit/8a7ca19ab8fb0adb2a6740b4a327bedfc1b1b9a7).

### M163 — VA printer status and host device I/O

- **Symptom and scope:** the VA printer port always reported bit 0 set and
  produced no observable printer data. SDL2 USART had no attached host
  serial backend.
- **Root cause:** `0040h` did not handle the XPSTB transition and supplied a
  constant 1 for PBSY, which the VA I/O map defines as busy. The SDL2 serial
  factory selected the disconnected stub; the receive path also did not
  retain RXRDY until the pending byte was read.
- **Correction:** sample the printer data latch on the active strobe edge,
  default PBSY to ready, and add opt-in host files. For an attached serial
  file backend, retain received data until read and use the existing PIT/IRQ
  path with receive enable and the asynchronous start bit accounted for.
- **Verification method (A1v):** parser selftests and the
  [synthetic BIOS probe and payload contract](printer-serial-files.md#synthetic-guest-check).
- **Fix:** [155b99112ed84b5388ccfc803215e78d98e27fe4](https://github.com/nakatamaho/vaeg/commit/155b99112ed84b5388ccfc803215e78d98e27fe4).
- **A1v review follow-up:** the disconnected USART stub reported DCD high,
  incorrectly setting `0040h` bit 2 with no backend. Gate DCD on serial
  attachment and preserve the legacy cassette-carrier expression otherwise.
  The default `0040h` output latch also retains its zero reset value when
  printer capture is off. The port `0040h` selftest checks the default read
  bits and reset latch; see the [default-behavior audit](printer-serial-files.md#pr-notes-default-behavior-audit).

### M175 — HOSTDRV rejected replies to mutations with input attributes

- **Symptom/scope:** the writable TSR rejected valid status-only replies
  to attribute-bearing requests and revoked the session.
- **Root cause:** the guest expected-header snapshot copied input attributes
  from the response area. The wire contract echoes only bytes 0–31 before
  populating the response fields; it does not echo input attributes there.
- **Correction:** snapshot only the echoed prefix and clear the expected
  response area before filling the reply fields.
- **Verification:** the [port-free reply fixture](../../tools/pc88va/hostdrv/hdreply.asm)
  exercises successful and missing-file UNLINK replies with nonzero request
  attributes, each paired with a single-bit reply mutation.
- **Fix:** [M175](../agents/tasks/M175_hostdrv_write.md),
  [a0563e16becd4125a354f62cbf9fa467402b27c9](https://github.com/nakatamaho/vaeg/commit/a0563e16becd4125a354f62cbf9fa467402b27c9).

### M175 — System CP437 refusal is intentional

The maintainer confirmed active and system CP932 as the supported profile.
`msdos4-va.2` initializes the system page to CP437, so refusing that
profile is not a defect. No predicate change was made. See the
[profile contract](../agents/research/m175_hostdrv_write_design.md#stage-2b-implementation-notes)
and [profile decision record](https://github.com/nakatamaho/vaeg/commit/b66bf8bcfca9abc6f1d857a5425ed7924ceff9b6).

## Open Defects

### M216 — State files do not name the PC-8801 model or its H/S setting

A state file records the main CPU and, since M216, whether it is from
88Behavior, but not which PC-8801 model from `extra/` it is from. One saved on
one model loads on another, which continues with its own ROMs. On the FH and
later, the H/S mode latched at reset (`pccore_88_mode_standard`) is not
recorded either: a V1S state loaded in V1H gets the high-speed text RAM at
F000h-FFFFh. Load a state only on the machine and mode it was saved on. Found
by code inspection; not corrected.

### M202 — Fast cassette loading can miss the end of a BASIC program

With fast load enabled, an N-BASIC `LOAD "CAS:"` can fail to detect the
end of the program, read the `00h` bytes generated from the following
space, and end with `?BO Error`. Holding each byte until the guest reads
it does not cure it. The cause is not established. The maintainer deferred
it from [M202](../agents/tasks/M202_tape_read.md); normal-speed loading is
the corrected path.

### M192 — vaeg keeps the uPD9002 mode flag protected after RETEM

- **Symptom:** on the PC-88VA2 in V3, after a BRKEM/RETEM session, a
  native `POPF` of a word with bit 15 clear enters compatible mode. The
  MS-DOS 4.0 disk driver for the VA loads such a word before each INT 80h
  call, so DOS disk access stops after a program has used BRKEM. In vaeg
  the same program keeps working.
- **Scope:** native `POPF` after a BRKEM session on the uPD9002; V3
  software that uses BRKEM and then calls code that POPFs a constant.
  `IRET` and the original VA are not yet examined.
- **Evidence:** a diagnostic COM in the M192 task run on the VA2:
  `POPF 8245h` then INT 80h continued, `POPF 0245h` then INT 80h stopped.
- **Cause in vaeg:** the M159 model leaves `POPF` unable to change MD
  after RETEM ([upd9002-upd70008-mode.md](upd9002-upd70008-mode.md)).
- **Correction:** none yet; planned in A3 of the
  [Z80 accuracy plan](../agents/plans/z80-accuracy-wait-plan.md). The
  MS-DOS Z80DIAG works around it
  ([2aba4004](https://github.com/nakatamaho/vaeg/commit/2aba400440ac066e784edae17505e64df6d3a77c)).


### M173 — Initial NTFS fixture preflight rejected a normal test directory

The maintainer's diagnostic rerun isolated the failure to `ReOpenFile`
returning `ERROR_ACCESS_DENIED` during the mount probe, after component
validation passed. The underlying reason for the denial is not established.
[M173](../agents/tasks/M173_hostdrv_readonly.md) replaces that upgrade with
`OpenFileById` using the held metadata handle and checked NTFS file ID
([implementation](https://github.com/nakatamaho/vaeg/commit/0b62173f760cc5d58180481e00530f6c64d5d885)).
The fixture cross-compiles; NTFS runtime confirmation is pending. See the
[Windows adapter checkpoint](../agents/reports/m173_hostdrv_readonly.md#windows-adapter-checkpoint).

### M144a — independent N80 CRTC geometry remains unresolved

- **Status/scope:** RESOLVED for the guest interface; the independent
  controller/renderer/state contract (command/parameter handling, variable
  attribute-pair counts, byte-row pitch, SAV continuation) is implemented and
  validated, ending this open entry. Physical-machine agreement of the
  source-derived model remains unknown and stays unclaimed.
- **Public-source finding:** at
  [47af24d17138613af9d5e810ba1ae5cf3c9fa36e](https://github.com/nakatamaho/vaeg/commit/47af24d17138613af9d5e810ba1ae5cf3c9fa36e),
  the main-CPU bridge's `N80DirectIO` excludes ports 50h/51h. These retain the VA
  firmware trap path, rather than an independently modeled N80 CRTC. Variable
  attribute support in the TSP renderer is not proof of the complete guest path.
- **Cause/correction:** unresolved; this source-level boundary does not identify
  a particular firmware's behavior as the root cause. Do not hardcode a row pitch,
  patch private firmware addresses or mark the interface corrected without a
  tested controller/renderer/state contract.
- **Verification/task:** [M144a remaining gate work](../agents/tasks/M144a_x88000_compat_review.md#remaining-gate-work-not-promoted-by-this-sweep).
  Public qualification must cover variable counts, row addressing, interrupted
  parameter sequences, reset and SAV continuation. This entry records the public
  source boundary, not private-input execution or emulator-comparison outcomes.
  The maintainer has approved an X88000-source compatibility model, corroborated
  by M88M source, with physical-machine agreement unknown. The
  [geometry packet foundation](../agents/tasks/M144a_x88000_compat_review.md#geometry-packet-foundation-not-yet-the-guest-path-correction)
  has synthetic packet/pitch/codec tests. The subsequent
  [renderer and machine-SAV connection](../agents/tasks/M144a_x88000_compat_review.md#renderer-and-machine-sav-connection-checkpoint)
  checks the shared raster/text-copy stride, partial packets through actual SAV
  files, reset, legacy fallback and preflight rejection. Guest I/O remains
  unconnected; this entry stays OPEN, not fixed.

### VA2/V2H demo scene transitions briefly show reported text-like garbage

- **Status:** OPEN; correction explicitly DEFERRED by the maintainer during
  M143 runtime-integration review. This is not a fixed defect.
- **Reported symptom/scope:** the PC-8801mkIISR demo briefly shows text-like
  garbage when scenes change under the VA2 model in V2H mode.
- **Cause/correction:** not investigated; no demonstrated root cause, production
  change or fixing commit. Do not attribute this to timing, text-memory clearing
  or the presenter without evidence.
- **Verification:** maintainer-reported only; no agent reproduction or attached
  capture. Exact executed build, host/backend, media revision, scene pair and
  frequency have not been bound. No behavior on other model/mode pairs is claimed.
- **Evidence/task:** [M143 carry-forward record](../agents/tasks/M143_runtime_speed_display.md#carried-forward-demo-transition-artifact).
  A GitHub Issue was requested; filing is pending task-scoped authentication,
  and no Issue number is claimed. The closed [boot/function-key issue #50](https://github.com/nakatamaho/vaeg/issues/50)
  is a different reported symptom, not an established common cause or regression.

### M142 — VA-compatible 4MHz clipboard paste loses characters

**OPEN; correction DEFERRED by the maintainer's G142 scope revision.** A mapped
Linux/X11 run of the VA/V1H profile at nominal 4MHz loses characters during
clipboard paste and fails its BASIC result contract. The independently selected
PC-8801mkIISR main-uPD780C baseline at nominal 4MHz passes actual multiline paste,
repeated-digit arithmetic and subsequent variable use. These are distinct CPU
roles; the passing baseline does not repair the VA-compatible path.

Root cause is **not established**. Separate timing of mapped Shift/key events
makes the clock runner's keyboard path work, but that is not a clipboard-paste
fix. No production change or fixing commit is claimed. Evidence and the bounded
follow-up contract are tracked as M142-R1 in the
[G142 issue definitions](../agents/tasks/M142_runtime_portability.md#g142-closure-and-redefined-issues).
The PC-Engine LHA/PCEPAT prerequisite question and OCR/target-coverage gaps are
tracked there separately, not represented as proven emulator defects.

### M142 — VA2 short-VB TVRAM chunk count exceeds hardware (#75)

- **Observed scope:** the published TSPSPR Q row is 602 on the VA2 versus
  875 in vaeg (1.45); S is 20 versus 21. Q/S is 30.1 versus 41.7, while the
  VA control is about 28.0 and the other published rows are 0.92–1.09.
- **Cause/correction:** unresolved. Chunk quantization, entry/poll phase and
  memory arbitration are hypotheses, not demonstrated hardware mechanisms.
  No generic TVRAM slowdown or fitted 1.45 adjustment is justified.
- **Verification/status:** the [M142 checkpoint and complete published table](../agents/reports/m142_runtime_progress.md#d--75-published-screen-5-measurements-not-a-new-hardware-run)
  retain the controls and limits. The [returned hardware follow-up](../agents/reports/m142_tvram_vb_hardware.md)
  records ten DONE screens, all 240 rows and ten matched native software runs:
  VA2/3 32-byte Q nearly agrees, whereas 128/256-byte counts have large ratios.
  Completed-chunk thresholds can amplify a small timing difference; the
  responsible timing error is not yet established. The returned VA first-phase
  S=20 versus long-blank X=86 also conflicts with the older VA S=86 condition
  and the current unconditional VA 23-raster extension; retain both corpora
  until their conditions are reconciled. Missing physical results no longer
  block analysis; cause remains OPEN and correction NOT_IMPLEMENTED. No
  fixing commit, speculative phase adjustment or gate pass is claimed.
  The [instruction-cost/SYNC follow-up](../agents/reports/m142_tvram_vb_events.md)
  observes late polls authorizing whole extra copies and scheduler-dependent
  REP costs. Selecting 200-line SYNC before screen 5 also produces a large
  S on VA2 without a VA hold; this is an alternative condition, not proof
  of the historical VA's key/SYNC history or the physical cause. Nine local
  diagnostic executions complete with the unchanged worker; one earlier
  incomplete script attempt is retained. Subsequent
  [G1/long-blank controls and all-row register returns](../agents/reports/m142_tvram_vb_events.md#g1-and-long-blank-controls)
  add four successful diagnostic executions. A common earlier cutoff cannot
  reduce 256-byte Q while retaining the five-chunk G1 window under unchanged
  traced costs/phase; it is not a modified-scheduler test or physical cause
  proof. Reusable trace analysis has passing content/CLI negative tests.
  No timing correction is selected; ordinary-row and VA-condition constraints
  remain in force. Later [REP alignment accounting](../agents/reports/m142_tvram_vb_events.md#rep-alignment-accounting)
  reuses the nine traces: odd-address GVRAM continuations incur a two-clock
  modeled prefetch stall absent from even-address TVRAM. The 1422 dispatches
  explain software residuals, not a physical limiter or a selected correction.
- **Maintainer disposition:** [M142 scope revision](../agents/tasks/M142_runtime_portability.md#maintainer-approved-75-investigation-closure)
  accepts the investigation as complete for M142 and defers cause identification
  and correction. Issue #75 remains OPEN here; no fixing commit or evidence of
  negligible impact exists. This removes the correction from M142's gate
  prerequisites, not the other gate obligations, and does not accept G142.

### M142 — reported Information FPS versus high-digit display

- **Observed scope:** the maintainer reports `32.0FPS` under overclocking
  where `132.0FPS` was suspected. A 132-to-32 truncation has not been reproduced.
- **Cause/correction:** unresolved as a reported runtime case; unrestricted
  formatting and measurement tests pass through 1000 FPS. Actual render rate,
  emulated MHz and final-client clipping must not be conflated. No guessed
  production correction is claimed.
- **Verification/status:** [M142 FPS findings](../agents/reports/m142_runtime_progress.md#a--fps-measurement-and-digits);
  the real overclock/presenter-width case remains NOT_RUN, not a format-fix PASS.

### M140 — physical AF probe disagrees on SCF/CCF undocumented X/Y bits

The [returned VA observations](../agents/reports/m140_fdc_va_observations.md)
contain 35 distinct input pairs differing from the current host arithmetic
baseline: 34 SCF, 35 CCF. A and documented flags agree; POP AF, BIT and AND
show no differences. The same mapped full ZEX image agrees in all 67 CRCs.
This is an unresolved diagnostic discrepancy, not yet a demonstrated NEC-only
backend defect. Hidden Q/history is uncontrolled in the current probe and is
not modeled by the arithmetic helper; its causal contribution is unproved.
Do not change profiles until a history-controlled reduction and independent
Zilog control establish the rule. No fixing CPU commit or root cause is claimed.
The controlled probes now have VA2/V2/S physical results: both 512-row logs
match mapped-host input/control/output AF completely, and that machine/setting's
legacy AF matrix has zero differences. The original discrepancy is VA/V2/H;
changing both machine and speed setting initially did not isolate its cause.
The four-setting controlled matrix is now complete. A subsequent original-VA/V2/S
capture reproduces a controlled difference: FDCHIST has 84 post-AF X/Y rows
(42 SCF, 42 CCF) and 56 pre-AF rows, while FDCFLAG matches. VA2/S has zero
in both matrices with identical COMs. H/S mismatch alone therefore cannot
explain this same-setting observation; CPU variant/firmware/internal-history
causality and a general flag rule remain unproved. Original-VA/V2/H then gives
byte-identical controlled logs to VA/S, so this reported VA's controlled flag
results agree across H/S; that is not a timing/clock comparison. The final
new VA2/V2/H capture also matches VA2/S byte-for-byte and current host in all
1024 rows. The observation tracks reported machine, not H/S, across these four
captures, but CPU variant/firmware/history causality and a general rule remain
unestablished. No current host-backend correction is established. A corrected filename does not
supply H evidence, and these S results do not establish a fixing CPU rule.
The [offline reduction](../agents/reports/m140_fdc_va_observations.md#offline-reduction-and-separate-software-q-controls)
now isolates six VA post cases outside both A-only and old-F/A OR to one AF
input and three predecessors. A software history candidate does not explain
both programs. Pinned Ares-derived SingleStepTests supply a separate software
A/F/Q control, not independent Zilog silicon. Neither choosing a whole-instruction
OR/A-only rule nor copying that reference establishes a NEC correction. Physical
Q, the root cause and a justified CPU/profile fix remain unresolved.
The [returned seed/readback cases](../agents/reports/m140_fdc_va_observations.md#returned-fdcseed-seedreadback-controls)
have 80 complete rows each: VA-labeled data differs in 30 X/Y rows, VA2-labeled
data matches host. Both paths agree on captured RAM. One VA CCF group differs
between nominally equivalent XOR-A/zero-OR-A seeds, but seed/opcode and IUT
address/context are confounded. A formatter-only explanation is insufficient;
shared capture/RAM and internal-history causes remain open. No fixing CPU
commit, deterministic NEC rule or gate acceptance is established.
The [returned fixed-address controls](../agents/reports/m140_fdc_va_observations.md#returned-fixed-address-repetition-controls)
now supply 160 rows per label. VA has 160 host differences, with OR fitting
159 rows and one SCF repeat outlier; VA2 matches all 160 host results. Raw/text
agreement holds, but result-storage cells differ per row. The one outlier causes
both repeat and per-seed-set variation flags, not a deterministic seed/order law
or a demonstrated bad RAM cell. Capture/storage effects, internal state and the
root cause remain unresolved; no fixing CPU/profile commit is established.
The [returned FDCCAP controls](../agents/reports/m140_fdc_va_observations.md#returned-fdccap-controls)
have 96 rows per label, with no findings in bounded RAM/triple/mirror checks.
VA differs from host in 96; OR fits 56 and three CCF groups vary, with each row's
three exports agreeing. VA2 matches all 96 host results. The current variation
has no isolated store/stack-cell signature, but common CPU/export/mailbox/context
paths remain; neither a defective RAM cell nor a universal OR/Q law or CPU
correction is demonstrated. Earlier FDCFIX's 159/160 fit is context-bounded,
not retroactively erased or generalized across the changed executable.
The [offline context audit](../agents/reports/m140_fdc_va_observations.md#offline-binarycontext-audit)
checks selected binary spans and finds no missing capture BC reload; nominal
primary stack placement is unchanged between fixed/capture. IUT/caller address
bits still covary. Repeated results and explicit counterexamples reject literal
address-bit copying/static-input-only rules, not richer context/phase mechanisms.
No address-based workaround or root cause is established.
The [returned crossed relocation controls](../agents/reports/m140_fdc_va_observations.md#returned-fdcxadr-controls)
have 128 rows per label, with clean bounded RAM/triple/mirror checks. All four
VA sites have identical counts: AF0029 SCF=0021 eight times and CCF=0030 seven/
0038 once per site, with the rare value at different pass IDs. VA has 128 host
differences, OR fits 68; VA2 matches host throughout. Four differing descriptive
pairs per axis are not a causal effect or differing site frequencies. No simple
address-bit/site rule, unique Q law, bad cell or fixing CPU commit follows;
finite equal counts also do not exclude every context/address interaction.
The [VA2 uPD780C-1 baseline](../agents/tasks/M140_fdc_upd780_conformance.md#va2-upd780c-1-instructionflag-baseline-frozen)
is now frozen separately: current A-only behavior is retained and locked by
393216 software cases through production configuration and guest flag export.
Public NEC NMOS findings corroborate the bounded VA2 records; no instruction
correction is needed there. This narrows the unresolved original-VA discrepancy,
not a claim of complete chip/timing conformance or G140 acceptance.
[Returned FDCPREF controls](../agents/reports/m140_fdc_va_observations.md#returned-fdcpref-controls)
now match A-only on both labels in all128 CP-produced immediate/NOP/DD/FD cases,
with byte-identical logs and no bounded integrity findings. VA2 is corroborated;
VA is not universally different. Earlier VA observations remain unresolved:
producer, input F/S/H/N, code and history changed together, so neither a POP-AF
root cause nor a general Q/OR correction follows. No fixing CPU commit is claimed.
The maintainer subsequently accepted the [scoped VA2 G140 checkpoint](../agents/reports/m140_g140_va2_acceptance.md).
**This original-VA discrepancy remains OPEN and is carried forward**; scoped
VA2 acceptance is neither a fixing commit nor broader gate acceptance.
Tracking/carry-forward: [M140](../agents/tasks/M140_fdc_upd780_conformance.md#g140-scoped-closure-and-carry-forward).

### M139 — guest reaches a fatal stop after successful CPU identification

- **Observed scope:** `ma-detect-01` under selected MA now passes its main-CPU
  identification, writes the non-VA result, then reaches a later fatal-stop
  path and a solid red screen. Captures at three later frame points and a
  bounded CPU trace establish a terminal guest self-loop, not an animation
  capture mistaken for a frozen screen. Explicit BASIC file-channel allocation
  does not resolve it.
- **Cause/correction:** unresolved. CPU identity is independently verified as
  corrected above, but that does not establish the cause of this subsequent
  stop. No FDC, ROM, interrupt, timer, firmware-bridge or timing hypothesis is
  promoted to a root cause. No guest patch or check bypass is recommended.
- **Verification/gate:** actual private guest text/register/trace evidence
  stays outside Git; dummy/software output is not display acceptance. Demo
  drawing remains FAIL, not fixed. It blocked the former broad gate; the
  maintainer subsequently [accepted the narrower resolved-identification scope](../agents/reports/m139_cpu_role_acceptance.md)
  without promoting this drawing defect to PASS.
- **Task/evidence:** [M139 private-guest result](../agents/tasks/M139_upd780_or_upd9002_check.md#private-guest-cpu-identity-pass-demo-drawing-fail).
  [Merge a9b1d6c0](https://github.com/nakatamaho/vaeg/commit/a9b1d6c02fdbcec5781565a626a0bffa939bf01c)
  integrates that accepted CPU work with M141. The merged native worker again
  passes identification; its later red capture remains outside that acceptance.

### M132 — T88 LOAD waits while the raw cassette control loads

- **Observed scope:** the maintainer reports that a supplied T88 cannot be
  loaded while raw CMT works. Local VA2/V1H ROM BASIC reproduces this with
  fast load both ON and OFF: the tagged-input case remains after LOAD without
  Found/completion at frame 10000; the supplied raw control reaches Found/Ok.
  Inputs have different extracted byte populations, so this is not yet a
  same-payload encoding comparison or a completed-gameplay assertion.
- **Cause/correction:** unresolved. The preserved 338174ee worker also fails
  the fast T88 case, excluding the later paste correction as its introduction
  in this fixture. No pre-M132 runtime comparison or demonstrated parser,
  carrier/leader, interrupt or timing root cause exists yet. No fix is claimed.
- **Verification:** the reusable local QA runner returns exactly
  `BASIC_QA_TAPE_HEADER_NOT_FOUND` for T88 and PASS for the raw control even
  though both workers exit 0. Content checks require Found and the following
  Ok after LOAD, not merely a screenshot or a prior prompt. Initial unsupported
  LOAD-with-R syntax errors are retained as setup failures, not tape failures.
- **Task/evidence:** [M132 cassette/local QA reproduction](../agents/tasks/M132_hs_clock_status.md#t88-versus-raw-cassette-reproduction).

### M132 — original PC-8801 starts after a long black screen

- **Observed scope:** the maintainer's original PC-8801/V1 eventually boots,
  but initially looks hung with a prolonged black screen. The local production
  7fe3bebf worker reproduces that symptom with the FDD unit absent.
- **Established mechanism in the local fixture:** missing disk-unit ROM selects
  the existing absent-unit/open-bus handlers; status reads return FFh. Bounded
  compatible traces show BASIC polling that status and consuming its software
  timeout. At standard CPU settings/S, frame 3000 is still black and frame 4000
  shows the boot question. Changing only FDD-unit presence in private scratch,
  still with no disk inserted, shows that question by frame 500. Thus an absent
  unit differs from an attached unit with empty drives. The exact maintainer
  role/configuration combination has not been matched.
- **Cause/correction status:** the timeout mechanism is established for this
  fixture, but whether its duration/absence status matches real original
  hardware is unresolved. No production correction or recommended ROM patch
  exists; do not label the delay hardware-correct or bypass the boot code.
- **Maintainer follow-up:** the real original PC-8801 reportedly starts
  immediately in a tape-only setup; the emulator may assume an attached disk
  unit. Do not justify the long timeout as normal hardware behavior. DIP input
  mapping and absent-unit status remain distinct hypotheses to isolate; missing
  disk-unit firmware input is not itself a user-selected DIP configuration.
- **Tracking:** [issue #61](https://github.com/nakatamaho/vaeg/issues/61), created
  at the maintainer's request; includes the controlled comparison and remaining
  hardware/fixture uncertainty. No fixing commit exists.
- **Task/evidence:** [M132 original-model boot investigation](../agents/tasks/M132_hs_clock_status.md#original-pc-8801-long-black-screen-boot-investigation).

### M132 — BASIC TIME$ stopwatch remains at zero

- **Observed scope:** the maintainer's V1/V2 BASIC benchmark finishes its nested
  FOR loops but reports `ELAPSED: 00:00:00` after setting TIME$ to zero. The
  unchanged M132 application-code-freeze worker reproduces the H result under
  NEC N88-BASIC Version 2.4. This is not evidence that the loop takes zero time
  or that H/S scaling is absent.
- **Cause/correction:** unresolved; no RTC, BASIC, interrupt or host-calendar
  root cause has been established and no emulator correction is claimed.
  The assistant withdraws its unvalidated TIME$ stopwatch recommendation.
- **Verification/alternative:** an independently clocked eight-VRTC-period
  machine-code loop entered through BASIC gives H=29802 and S=15303 polling
  iterations, with IN6Eh=7Fh/FFh respectively. This demonstrates slower compatible
  execution in S without depending on TIME$. It does not fix the clock symptom
  or prove real-hardware timing. Slow pure-BASIC VRTC polling is also rejected
  as a reliable ratio test because it can miss pulses.
- **Task/evidence:** [M132 BASIC checks](../agents/tasks/M132_hs_clock_status.md#user-reported-basic-stopwatch-failure-and-clock-independent-check).
- **Tracking:** [issue #60](https://github.com/nakatamaho/vaeg/issues/60), created
  at the maintainer's request with reproduction, confirmed scope and unresolved
  clock-policy/root-cause questions; separate from H/S calibration issue #58.
- **Next step:** isolate TIME$ reads/writes and elapsed-clock progression in the
  compatible guest before selecting a production fix. No fixing commit exists.

### M100s11 — earlier Finalize E_INVALIDARG report, no longer reproduced

- **Observed scope:** before the sixteen-case probe, the maintainer reports
  `MP4_WINDOWS_API_FINALIZE: 0x80070057` from the application; original MKV exists.
  No private clip metadata or raw capture is recorded here.
- **Cause/correction:** unresolved for that report. Finalize can expose queued
  encoder/muxer errors. The subsequent public synthetic cases instead reached
  the redundant-close defect above; that does not establish the cause of the
  earlier Finalize report. Its failure is still checked and never suppressed.
- **Latest status/next step:** after the 9c7ea061 handoff the maintainer reports
  compression succeeds, so the earlier symptom is not currently reproduced.
  Its independent root cause was not established; do not attribute a separate
  codec/geometry or Finalize correction to this evidence. Preserve the observation
  for monitoring and collect an exact error if it returns. Audio playback is
  now confirmed by the maintainer; the later
  [final human gate](https://github.com/nakatamaho/vaeg/commit/f7722d05b78a8faa18d922dcf5c8d04b4454bc47)
  also accepts playback/seek and standard V3/demo/OS operations. This does not
  resolve the earlier report's independent cause or provide an automated Windows
  decode/quality corpus. Continue monitoring rather than claiming a separate fix.
  [M100s11 task/handoff](../agents/tasks/M100s11_recording_post_mp4.md).

### M100s2 — unrelated signed-arithmetic sanitizer diagnostics during guest reproduction

- **Observed scope:** UBSan reports signed left-shift/overflow in PSG synthesis,
  PRNG arithmetic and a shared vendor instruction while executing a neutral
  private integration case. The first halt-on-error run stops at the PSG shift.
  Reporting-only UBSan allows the separate recording exit to be reproduced with
  ASan still stopping on address errors. This is not a clean full UBSan run.
- **Locations:** [PSG generation](../../sound/psggenc.c),
  [PSG mixer](../../sound/psggeng.c), [PRNG](../../common/parts.c),
  [shared vendor backend](../../external/suzukiplan-z80/z80.hpp).
- **Cause/correction:** the diagnostics demonstrate host-language undefined
  signed arithmetic, not the intended hardware wrap semantics or the cause of
  the maintainer's exit. No tested correction is established here. Do not
  hand-edit the vendored backend or roll unrelated arithmetic changes into the
  screen-change lifecycle fix.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [screen-change verification limits](../recording-v1/screen-change-stop.md).

### M100s2 — saved FFV1 video has a red cast on Windows

- **Symptom/scope:** the maintainer reports a red cast in saved FFV1 movies,
  while the emulator window itself has normal colors. Reported against the
  [recording-enabled MinGW build](https://github.com/nakatamaho/vaeg/commit/d63955c00cbb31d249be767f8b3f8f6014e3542e).
- **Demonstrated compatibility boundary:** the maintainer sees seven colors
  with the controlled opaque-BGRA fixture but only three with the BGR0 control
  in the same VLC. Both files independently decode to the original RGB values.
  The internal VLC failure stage is not established; do not attribute it to
  capture or to a specific VLC decoder/renderer implementation.
- **Correction:** the archive encoder, capability probe, encoder-info contract
  and Matroska parameters now select explicit BGRA, with alpha255 on every
  visible pixel. Full RGB values, FFV1v3/GOP1/slice-CRC, PCM and H.264 policy
  are unchanged. Tests verify decoded alpha as well as exact RGB, including
  every RGB565 value and padded/odd-sized fixtures. Actual new-application
  movie playback remains pending before closing this entry.
- **Verification so far:** public primary/random RGB FFV1 encode/decode checks
  pass for the Windows test executable under a repaired task-local Wine prefix.
  All 65,536 RGB565 values round-trip on macOS and Wine. A public color-bar
  movie encoded/muxed by the exact Windows Release objects independently
  decodes to all 180 source RGB frames and exact PCM on macOS. These synthetic
  checks do not reproduce or disprove the saved-movie report. See
  [follow-up evidence](../recording-v1/recording-ui-followup.md).
- **Player follow-up:** VLC shows only yellow/red/green in the public pattern,
  with white appearing yellow. Full RGB is still present in independently
  decoded frames. The missing RGB metadata is now corrected separately above;
  the new tagged fixture preserves every encoded packet. The maintainer now
  confirms **no visible improvement in VLC**, so this metadata correction is
  not a solution to the tint. Controlled BGR0/BGRA public fixtures then isolate
  a working BGRA route in the affected player; source values are not adjusted.
  No private guest images or clip identities are needed or published.
- **Fixing implementation:** [a5f5b3fb](https://github.com/nakatamaho/vaeg/commit/a5f5b3fb36c51c843f9598036d4537e1afc4033f).
  Mac round-trip/mux tests and three focused Wine tests pass; full-resolution
  Windows generator is blocked by a Wine allocator assertion independently
  reproduced by a CRT-only24MiB aligned allocation. Native macOS application
  objects produce exact640x400 RGB/alpha/PCM. New-app native Windows playback
  remains pending; keep this entry OPEN rather than claiming the private guest
  report resolved.
- **Task/evidence:** [M100s2](../agents/tasks/M100s2_recording_h264_boundary.md),
  [recording status](../recording-v1/os-assisted-status.md).

### M106 — NEON3 and NEON4 leave the MS-DOS text console broken

- **Symptom/scope:** on the maintainer's PC-88VA2 with the MS-DOS 4.0
  all-demos disk (2026-10-14), NEON3 and NEON4 draw, but text stays visible
  on the right while they run, and after they exit the console scrolls
  only one line. Under PC-Engine 1.1 they are correct. In vaeg (VA2, same
  disk) NEON3 leaves its status text after ESC but scrolling stays normal,
  so the one-line scroll is not reproduced.
- **Cause:** not established. Hypothesis, untested: NEON hides the system
  line with the Screen Editor `INT 94h` (`AH=01h`) and restores it on exit,
  calls made for PC-Engine that MS-DOS 4.0 may implement differently.
- **Next step:** deferred to a later milestone (maintainer decision): trace
  NEON's text-console calls under MS-DOS 4.0 and compare the text BIOS
  scroll-region state before and after.

### M106 — VA3DDEMO draws nothing in vaeg

- **Symptom/scope:** the Softlib `VA3DDEMO` source, assembled with JWasm
  2.20 (`-mz`, one duplicated `stack` word removed from the segment
  declaration; 3700-byte EXE, reproducible), runs in vaeg (VA2) but draws
  nothing. Not installed on the utility media.
- **Cause:** not established. The program declares `.186` and contains no
  `0F 8x` near jump.
- **Next step:** compare its graphics setup with the documented BIOS and
  SGP calls; check on hardware if possible.
- **Packaging follow-up:** [M126](../agents/tasks/M126_utility_softlib.md)
  installs the reproducibly built EXE, unchanged source and documentation on
  the utility HDDs. It does not fix or close this rendering defect.

### M106 — GLASS, NEON3 and NEON4 do not run on the original VA model

- **Symptom/scope:** in vaeg with the original VA ROM (`--model va`), the
  ROM's PC-Engine 1.0 starts from the PC-Engine 1.1 all-demos disk; there
  GLASS stops with nothing drawn (magenta cursor), NEON3 fills the screen
  with garbled text and NEON4 shows nothing (2026-10-13, with the disks
  rebuilt after the `0F 8x` fix; the same with the older disks). The SGP
  pseudo-sprite and wireframe programs run. On the VA2 model all of them
  run. Whether a real original VA behaves the same is not known (the
  maintainer's hardware is a VA2).
- **Cause:** not established; none of these programs contains `0F 8x`.
- **Next step:** compare the PC-Engine 1.0 and 1.1 services these programs
  call (graphics BIOS, SGP and text BIOS entry points).

### M106 — SGPD_7A FPS digits are solid blocks on the original VA model

- **Symptom/scope:** in vaeg with the original VA ROM, the FPS/count glyphs
  of `SPRITE\16\SGPD_7A.COM` (drawn by SGP into graphics) show as a row of
  solid blocks; the balls and background are correct. The same under
  PC-Engine and from the self-booting SGP disk; on the VA2 model the digits
  are readable. Real original-VA behaviour is not known.
- **Cause:** not established.
- **Next step:** compare the glyph source data and the SGP transfer of the
  overlay between the VA and VA2 models.

### M104 — V3 programs run about 2.2 times faster than on the PC-88VA2

- **Symptom/scope:** the M104 test program G160 redraws its picture 3.0,
  3.4 and 4.25 times per second at 16, 8 and 4 bits in vaeg against 1.4,
  1.6 and 1.9 on a PC-88VA2, at 15.98 and 24.8 kHz alike
  (`pc88va-video-modes.md` section 12.4). V3 mode; other code not measured.
- **Status:** the main CPU's part fixed in M130 (V30 clock counts, waits,
  prefetch) and the CPU/SGP contention in M130. The CPU clock
  (7.9872 MHz) matches the board; the ratio being the same at every depth,
  with very different GVRAM write counts, points away from GVRAM waits
  alone. Next step: a hardware benchmark per instruction class (register,
  MUL/DIV, main RAM, TVRAM, GVRAM) compared with vaeg, in a later milestone.
- **Further evidence (M106, maintainer, 2026-10-14):** demo A of the
  self-booting SGP disk (SGPD_7A, 16 pseudo-sprites, one SGP command list
  per frame) shows 30 FPS on the PC-88VA2 and 60 FPS in vaeg, so SGP-bound
  work is also about twice as fast.

### M103g — V1/V2 voice pitch observation without a demonstrated cause

- **Symptom/scope:** in V1/V2 mode, a PC-8801 game's spoken title voice
  plays slightly low in pitch (maintainer report, G103g check, Windows
  build `1ae6cccf`). A reported missing floppy access sound was the
  drive-sound setting being off, not a defect.
- **Status:** not investigated; no root cause is claimed. Tracked in
  [`v1v2-mode-decisions.md`](v1v2-mode-decisions.md) §9.

### M100g — Configuration save failures were silently ignored

- **Status:** implementation candidate; runtime failure-injection verification pending.
- **Scope:** SDL2 configuration persistence, including the main-RAM menu.
- **Source finding:** ini_write ignored write results and file_close always
  returned success, preventing the frontend from reporting failed persistence.
- **Correction:** check writes and close, replace configuration atomically,
  and preserve the previous menu settings on failure. Do not report a saved
  setting when --no-cfg disables persistence.
- **Verification:** Linux compilation completed; runtime tests NOT RUN.
- **Task/evidence:** [M100g report](../agents/reports/m100g_main_ram_sync.md).
- **Commit:** [fccc71f6](https://github.com/nakatamaho/vaeg/commit/fccc71f63310755b89f367cd4119cc8b1d8aba22).


### Windows native-to-SDL switch stalls the frontend

- **Status:** M99z8 candidate; affected-machine verification pending.
- **Symptom:** audio continues but menus stop responding after librashader
  then SDL selection. Only exiting/relaunching VAEG restores operation.
- **Scope/findings:** native DXGI and the new SDL renderer inherited the same
  HWND; GUI teardown did not explicitly release SDL mouse capture. These
  lifecycle findings do not yet identify the blocked Windows call.
- **Candidate correction:** recreate the host window on return to SDL,
  release GUI mouse capture and ignore retired-window focus/size events.
  Preserve guest state and framebuffer; do not reset CPU or host pacing.
- **Evidence:** [M99z8 report](../agents/reports/m99z8_windows_renderer_switch.md)
  records the ten-cycle SDL window/render/readback test and platform limits.
- **Commit:** [1773322b](https://github.com/nakatamaho/vaeg/commit/1773322beb0093855be9c2bf652ded9283f7cf4a).

### Windows librashader unavailable and black fallback after M99z6

- **Status:** open for maintainer-machine confirmation; M99z7 candidate prepared.
- **Symptom/scope:** the maintainer still reports `CRT unavailable` and black
  guest output with the Windows native renderer, while SDL displays normally.
- **Demonstrated findings:** the packaged official DLL imports the external
  D3DX9 and MSVC runtimes; the previous package audit did not check dependency
  availability on the target. Their absence on the maintainer's machine has
  not yet been established. The pass-through strip is counterclockwise in
  render-target coordinates, but default D3D11 state culls that winding.
- **Correction candidate:** explicitly disable pass-through culling; preserve
  loader, preset and filter errors in UI/logs; check required runtime symbols
  and API/ABI; provide real SDL/librashader selection instead of an enable toggle.
  Remove the unwanted UI-size menu while retaining automatic DPI scaling.
- **Verification:** see [M99z7 report](../agents/reports/m99z7_windows_crt_fallback.md)
  for local tests and the real-rasterizer WARP regression test. WARP is not
  physical GPU or CRT filter-chain acceptance. No guest/core changes.
- **Commit:** [ee58bda0](https://github.com/nakatamaho/vaeg/commit/ee58bda0f3652cc9936f791806d6f2f65e94b2a1).

### Legacy Z80 reset leaves saved undocumented flag bits uninitialized

- **Status:** open; demonstrated during M34 contract capture, with no behavior
  change authorized in that milestone.
- **Symptom:** a revision-1 Z80 state saved immediately after reset can depend
  on an indeterminate `xf` byte, and architectural F bits 3 and 5 can inherit
  that value when flags are materialized.
- **Demonstrated root cause:** `Z80C::Reset()` zeroes the register structure and
  lazy-flag mask but does not initialize member `xf`; `GetAF()` merges `xf`
  into F, and `SaveStatus()` serializes it.
- **Current containment:** the M34 ROM-less legacy fixtures execute `XOR A`
  before capture so their bytes are deterministic. This avoids the defect in
  evidence generation but does not correct production reset behavior.
- **Next step:** decide in a separately authorized correctness milestone
  whether to initialize `xf` in the legacy path or correct it only at the M41
  replacement cutover, then add a reset/save regression test and human gate.
- **Evidence:** [M34 legacy Z80 contract](z80-compatibility-legacy-contract.md#verified-legacy-execution-behavior)
  and [ADR-0011](../agents/DECISIONS/ADR-0011-z80-migration.md#consequences-and-unresolved-risks).

### VA1 N88 BASIC V3.0 commands can enter an apparent hang

- **Status:** open.
- **Symptom:** in the inherited VA1 execution path, commands including
  `FILES`, `LIST`, and `BEEP` can leave the guest executing a repeated path;
  sound-enabled `BEEP` may also expose text-screen corruption.
- **Known exclusions:** it reproduced in original VAEG; Sound Off, suppressing
  BEEP PCM registration, suppressing the BEEP event, correct ROM checksums,
  `clk_mult=2`, M29, and M30 did not establish a fix for this command path.
- **Current evidence:** the CPU remains active and repeated FDC Sense Interrupt
  Status polling has been observed, but the exact guest wait condition is not
  yet demonstrated.
- **Next step:** use an independently authorized, bounded guest-behavior
  investigation to capture the decisive CPU/register/I/O state and correct
  the defect only if its root cause is proven.
- **Evidence:** [M21 diagnostic record](../agents/tasks/M21_sdl2_display_effects.md),
  [build and runtime notes](BUILD.md), and
  [M30 BMS investigation result](../agents/tasks/M30_va_bms_window.md).

### 2D floppy track mapping is corrected; guest acceptance is pending

- **Status:** corrected and host-qualified in M16; FreeDOS guest acceptance is
  pending.
- **Symptom:** native 2D D88 tracks were rejected or mapped to the wrong
  recorded cylinder by the VA FDD path.
- **Demonstrated root cause:** D88 access always applied the 96-TPI double-step
  translation, even when the configured 1D/2D subsystem mode selects 48 TPI.
  The subsystem mode path also left track density at its reset default.
- **Correction:** select track density from the configured subsystem mode and
  map 48-TPI 2D cylinders directly. Keep double stepping for 96-TPI access and
  reject an odd physical half-track. FDC byte pacing now uses the command's
  sector size and sectors-per-track values.
- **Verification:** the ROM-free production-path selftest reads and writes
  synthetic 2D 320/360, 2DD 640/720, 2HC 1.2 MB, and native 2HD regression
  profiles through D88/FDC paths, checks boundary sectors, protection,
  persistence, and concurrent drives. Linux CI build and selftest passed;
  CTest reported 98 passed, one external-input skip, zero failures.
- **Evidence:** [M16 D88/FDC selftests](https://github.com/nakatamaho/vaeg/blob/ce9e7b25a28fbac83f517ef6c0f20f593eed6dc1/sdl2/selftest.c)
  and [fixing commit](https://github.com/nakatamaho/vaeg/commit/ce9e7b25a28fbac83f517ef6c0f20f593eed6dc1).
  The earlier investigation remains at the
  [M23 formatted FDD task](../agents/tasks/M23_formatted_fdd_images.md).


### PCPLUS bus-free completion was left pending after MESSAGE IN

- **Status:** corrected in M75d1; full G75 acceptance remains pending.
- **Symptom:** after PCPLUS consumed `CSR=1Fh` and the MESSAGE IN byte, the
  controller did not deliver the configured ending-disconnect `CSR=85h`.
  The guest could continue without a visible bus-free completion, and the
  terminal controller sequence was incomplete.
- **Demonstrated root cause:** the target-phase helper assumed every phase
  transition would be followed by a host `TRANSFER INFO`.  Bus free has no
  such request, so the pending `85h` status remained not-ready and was never
  scheduled after the `1Fh` CSR was consumed.
- **Correction:** mark only `85h`/`80h` bus-free results target-ready at the
  MESSAGE IN boundary.  The existing depth-one CSR latch, AR17 consumption,
  DBR gating, and processing event for data-bearing transitions are unchanged.
- **Verification:** the normal-speed full trace now shows MESSAGE `00h`,
  `CSR=1Fh`, then IRQ6 `CSR=85h`, `AR17=85h`, and `AR16=00h`.  The focused
  M75 validator and Linux SDL2 build pass.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [bc29d9e7](https://github.com/nakatamaho/vaeg/commit/bc29d9e7cecc426c4da22cbc628ab95f8c7efe8f).

### INQUIRY response payload has not been guest-validated

- **Status:** open; no payload-field change is authorized from static
  inspection alone.
- **Symptom:** the current direct-access response table is 32 bytes while the
  observed INQUIRY allocation is 36 bytes.  This requires the corrected short
  transfer contract, not forced padding.
- **Demonstrated state:** byte4 is now `1Bh`, equal to the 32-byte table length
  minus five, enforced by [4eeacda](https://github.com/nakatamaho/vaeg/commit/4eeacda).
- **Next step:** observe the normal-speed guest branch after the short `4Bh`
  response, then decide whether ANSI level, vendor/product text, or response
  length needs a separately evidenced change.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).

### CPU-multiplier SCSI timing mismatch

- **Status:** reopened in M75d1; the prior `f406b86` closure is superseded.
- **Symptom:** the normal-speed run (the intended CPU/device ratio) reaches
  TUR completion but does not reach the later MODE SENSE DATA IN within the
  180-second bounded run, while the diagnostic `--cpumult 8` run reaches
  INQUIRY, READ CAPACITY, and MODE SENSE but exhibits partial DATA IN.
- **Demonstrated state:** the source audit proves that phase readiness and
  interrupt delivery use emulated-clock events and that AR19 byte access is
  synchronous.  It does not prove that the chosen target-processing quantum
  is long enough for the normal-speed guest to return to its intended wait
  consumer.  Progress under an artificial multiplier therefore cannot be
  classified as expected behavior.
- **Correction:** none yet.  Compare the normal-speed and `--cpumult 8`
  consumer paths for the second SELECT/COMMAND event (`1CCDh` wait path
  versus `1742h`/`1747h` main-pump path), then derive any processing delay from
  the emulated device contract rather than tuning to PCPLUS.
- **Verification:** controller QA, builds, CTest, and selftest pass, but the
  timing defect and normal-speed INQUIRY/MODE SENSE evidence remain open.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md),
  [0c80c447](https://github.com/nakatamaho/vaeg/commit/0c80c447b6b655b81b3d08e5b67c8a1457d5be91),
  and [df2981e](https://github.com/nakatamaho/vaeg/commit/df2981e).


### MODE SENSE page-04 geometry was omitted from the SCSI target

- **Status:** corrected in M75d1; normal-speed SCHD registration remains open.
- **Symptom:** PCPLUS/SCHD issued `1A 00 04 00 24 00` but the target ignored
  the page code and returned only a 12-byte mode header and block descriptor,
  omitting the rigid-disk cylinder/head geometry.
- **Demonstrated root cause:** `scsicmd_datain()` treated every MODE SENSE(6)
  request as the descriptor-only case and capped the response at 12 bytes.
- **Correction:** decode page `04h` and `3Fh`, emit the allocation-bounded
  page-04 geometry with mounted `SXSIDEV` values, validate the geometry
  product, and return CHECK CONDITION/ILLEGAL REQUEST for unsupported pages or
  inconsistent geometry.  REQUEST SENSE exposes and then clears the sense
  data.
- **Verification:** M75 controller QA, Linux SDL2 build, focused CTest, and
  SDL selftest pass; the accelerated real-ROM trace reaches the MODE SENSE
  DATA IN phase.  Normal-speed SCHD registration is not yet demonstrated.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [03d4cd765](https://github.com/nakatamaho/vaeg/commit/03d4cd76541a3058cf32b0c239b499e0c0431627).

### WD33C93 transfer count byte-order hypothesis (superseded)

- **Status:** superseded in M75d1; no low/middle/high production correction is retained.
- **Observed symptom:** the intermediate MinGW run with the low/middle/high experiment produced `TC=060000` for a six-byte CDB, `TC=010000` for a one-byte transfer, and `TC=0a0000` for a ten-byte CDB.
- **Demonstrated correction:** the WSLg `scsitrace` proves PCPLUS/WD33C93 uses AR12/AR13/AR14 as high, middle, low: the expected counts are 6, 1, and 10, while the experiment multiplied them by 65536. The original high/middle/low decode and decrement order is restored.
- **Follow-up commit:** [c959453](https://github.com/nakatamaho/vaeg/commit/c959453a0a482994ac25ab6db0b33e425306a0e9).
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and [M75 task](../agents/tasks/M75_scsi_support.md).
### MODE SENSE block length was written at the reserved-byte offset

- **Status:** corrected in M75d1; SCHD/SCFORM manual confirmation remains pending.
- **Symptom:** after INQUIRY completed and SCHD reported direct-access fixed-media mode, the driver halted during MODE SENSE geometry processing.
- **Demonstrated root cause:** the six-byte MODE SENSE block descriptor places the three-byte block length at response bytes 9--11.  `scsicmd_datain()` wrote it at byte 8, overwriting the reserved byte and shifting the value read by SCHD.
- **Correction:** write the mounted `SXSIDEV` block size at `scsiio.data + 9`; no device-specific or guest-address workaround was added.
- **Verification:** M75 QA, Linux SDL2 build, focused CTest, and SDL selftest pass.  The corrected MinGW/manual SCFORM run is still required to confirm SCHD registration and format completion.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and [M75 task](../agents/tasks/M75_scsi_support.md).


### CSR pending queue admitted target events ahead of the host consumer

- **Status:** corrected in M75d1; later normal-speed guest progress remains open.
- **Symptom:** a target transfer-completion CSR could be requested while the
  previous SELECT/command CSR was still active, filling the runtime pending
  slot and later causing overrun/drop and wrong event ordering.
- **Demonstrated root cause:** the old implementation let target state advance
  on scheduled time while the WD33C93 CSR latch was unread, so the runtime
  state contained an active event, a visible latch, and a successor pending
  event.  The pre-correction WSLg trace records the active `CSR=11h`, a
  concurrent `CSR=1Ah`, `pending=1`, and subsequent `csr-overrun` records.
- **Correction:** remove the CSR pending slot.  Target-origin events are
  pulled from persistent target state only after AR17 consumes the visible
  CSR; host-synchronous transfer-completion events remain serialized by the
  host I/O boundary.  Overlap is fail-closed and trace-visible.  Add a
  deterministic watchdog for unread CSR, stalled target delay, and missing
  DATA IN request handoff.
- **Verification:** fixed 4000/40000-clock stress and five seeded jitter runs
  produced zero `csr-overrun`, `csr-drop`, and `invariant` records.  QA,
  focused CTest, and SDL selftest pass.  A normal-speed bounded run still
  reports an unread later `CSR=8Ah`, so SCHD registration and G75 acceptance
  remain open.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [ccb0666](https://github.com/nakatamaho/vaeg/commit/ccb066695907456314783cc3bb9a28dfad279c55).

### DATA IN TC=1 was incorrectly treated as a phase end

- **Status:** corrected in M75d1; fresh SCFORM/SCHD acceptance remains pending.
- **Symptom:** the WSLg SCFORM/SCHD trace completed TUR and selected ID0, but an INQUIRY DATA IN request programmed `TC=1` after an initial `TC=36`.  The emulator moved to STATUS after the first byte, so SCHD saw an incomplete INQUIRY response and reported that no device was connected.
- **Demonstrated root cause:** `scsiio_data_read()` changed `SCSIPH_DATAIN` to STATUS whenever the host count reached zero, even while `rddatpos < cmdpos`.  PCPLUS uses repeated one-byte TRANSFER INFO requests within the same DATA IN phase.
- **Correction:** keep DATA IN active and call the phase-aware transfer path for the next byte; transition to STATUS only when the target response cursor is exhausted.  No guest address, CDB-order, image-name, or fixed-length workaround was added.
- **Verification:** M75 controller QA, focused CTest, SDL selftest, and MinGW cross-build pass.  The corrected binary requires a new manual SCFORM/SCHD run.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md), [M75 task](../agents/tasks/M75_scsi_support.md), and [84bc2ef](https://github.com/nakatamaho/vaeg/commit/84bc2efe1de9e5661fd28d31ba087a304f1a82ac).

### Transfer Info was not represented as an active Level-II lifecycle

- **Status:** corrected in M75d1; PCPLUS/SCHD integration remains open.
- **Symptom:** after `AR18=20h`, the emulator could treat a REQ-waiting
  Transfer Info as an abandoned legacy phase transfer, causing the guest to
  fall back to single-byte recovery and fail to complete device discovery.
- **Demonstrated root cause:** the Transfer Info path had no single explicit
  lifecycle distinguishing command acceptance, REQ wait, byte pending, and
  post-count REQ.  Service Required could therefore be considered while the
  command was still active, and completion could be emitted without a
  distinct post-count REQ.
- **Correction:** add the explicit lifecycle in `cbus/scsiio.c`; reject
  commands while INT/CSR is pending, preserve active state while waiting for
  REQ, enforce REQ/DBR/ACK byte accounting, emit `4MCI` for early phase
  changes, and emit successful MCI only after the post-count REQ.  An already
  asserted REQ starts transfer immediately.  No guest-address or payload
  workaround was added.
- **Verification:** M75 Transfer Info selftest (10 tests), controller QA,
  focused CTest, Linux SDL2 build, and SDL selftest pass.  The bounded real-ROM
  run still times out before INQUIRY DATA IN, so manual SCHD/SCFORM acceptance
  remains open.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md),
  [M75 task](../agents/tasks/M75_scsi_support.md),
  [f0b14d7](https://github.com/nakatamaho/vaeg/commit/f0b14d71a2015b9469c92ea51abe2b9ebf964b43),
  [9827d09](https://github.com/nakatamaho/vaeg/commit/9827d09756779943d46b0973436f26f32142dced).


### SCSI target LUN isolation and malformed INQUIRY response

- **Status:** corrected in M75d1; SCHD/SCFORM registration remains open.
- **Symptom:** one configured SCSI image could be interpreted through multiple
  logical-unit discovery paths, and the 32-byte INQUIRY response left SCHD
  reading stale bytes for Product Revision.
- **Demonstrated root cause:** the backend did not centrally require both the
  WD Target LUN register and CDB LUN to be zero, and `hdd_inquiry` advertised
  `1Bh` additional length in a 32-byte table with revision bytes in the wrong
  fixed-width offsets.
- **Correction:** centralize LUN0 validation for PIO and Select-and-Transfer;
  return GOOD/36-byte byte-`7Fh` INQUIRY for unsupported LUNs and
  CHECK CONDITION `05/25/00` for other unsupported-LUN commands; replace the
  normal response with the exact 36-byte `NEC`/`NP2-HDD`/`1.00` layout.
- **Verification:** compiled production selftests, M75 QA, focused CTest,
  Linux SDL2, MinGW cross-build, and bounded target/LUN trace pass.  SCHD
  still issues unsupported READ(10), so SCFORM and manual registration are
  not claimed.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [M75 task](../agents/tasks/M75_scsi_support.md).
- **Commit:** [103d59e](https://github.com/nakatamaho/vaeg/commit/103d59e).


### SCSI block commands were missing from the target backend

- **Status:** corrected in M75d2; guest enumeration and persistent filesystem gates remain open.
- **Symptom:** SCHD reached READ(10) during discovery, received CHECK CONDITION `05/20/00`, and later reported that the registered C: drive had no sectors.  The earlier multi-device report is not classified because it lacked a target/LUN/registration matrix.
- **Demonstrated root cause:** `cbus/scsicmd.c` had no common READ/WRITE(6/10) command path, so no SXSIDEV media operation occurred for block access.
- **Correction:** add shared 6-/10-byte LBA/count decoding, overflow-safe range validation, SXSIDEV-backed chunked PIO DATA IN/OUT, complete-write commit accounting, and fixed sense mappings for range, write-protect, and backend errors.  The implementation reuses `sxsi_read()`/`sxsi_write()` and does not special-case SCHD, SCFORM, target IDs, or guest addresses.
- **Verification:** compiled production selftests cover zero-count semantics, 6-/10-byte decoding, range and sense handling, read/write persistence, incomplete writes, chunk boundaries, and LUN isolation.  Normal-speed real-ROM trace now shows READ(10) LBA 0 with 256 DATA IN bytes, one backend block, zero residual, and GOOD status, followed by STATUS/MESSAGE IN.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md), [M75 task](../agents/tasks/M75_scsi_support.md), and [a4d21e9](https://github.com/nakatamaho/vaeg/commit/a4d21e9a5e0a3b31818cc1dfcd8b281b3b62a67d).
- **Commit:** [a4d21e9](https://github.com/nakatamaho/vaeg/commit/a4d21e9a5e0a3b31818cc1dfcd8b281b3b62a67d).


### Legacy SCSI DATA OUT bypassed the backend commit and erased CHECK CONDITION

- **Status:** corrected in M75; fresh SCFORM/FAT persistence remains open.
- **Symptom:** a legacy SCSI DATA OUT request could fill the staging buffer,
  switch directly to STATUS, and report completion without proving that the
  mounted image had been updated.  A backend write failure could also be
  replaced by GOOD during STATUS transfer.
- **Demonstrated root cause:** `cbus/scsiio.c`'s 0CC6h handler wrote the
  buffer directly and emitted `8Bh` without calling the common
  `scsicmd_transinfo()`/`scsicmd_block_dataout_complete()` lifecycle.  The
  STATUS branch in `cbus/scsicmd.c` unconditionally assigned `00h`.
- **Correction:** AR19 and 0CC6h now share DATA OUT payload accounting;
  complete chunks call the common command layer, which alone invokes
  `sxsi_write()`, advances chunks, and selects status.  STATUS preserves the
  command-layer result.  No SCFORM, FAT, target-ID, or guest-address special
  case was added.
- **Verification:** SDL production selftest covers successful 0CC6h commit,
  no direct STATUS completion, failed backend write, and CHECK CONDITION
  persistence; Linux build, SDL selftest, focused CTest, and M75 QA pass.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [d284468](https://github.com/nakatamaho/vaeg/commit/d284468fd256598489e07307fda58fbd1a0aa302).


### Added VHD/FAT16 forensic inspection for the G75 free-space failure

- **Status:** diagnostic tooling added; guest FAT acceptance remains open.
- **Symptom:** freshly formatted guest volumes report no free disk space, but
  the first incorrect on-disk byte was not available in the current sandbox.
- **Correction:** add `tools/inspect_vaeg_fat.py`, which matches the VAEG
  VHD header, respects physical/header offsets, assembles four-block logical
  sectors, validates FAT16 BPB geometry, compares FAT copies, counts free
  clusters, inspects root-directory entries, and reports changed physical-LBA
  ranges.  Generated fixtures reject duplicated/reordered four-block metadata
  and zero-free or mismatched FAT tables.
- **Verification:** the initial seven generated unittest cases and focused CTest
  pass.  At that time the original user images were inaccessible; the later
  read-only copies and their truncation evidence are recorded in the
  superseding forensic entry below.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).


### Supplied SCFORM images were truncated before FAT validation

- **Status:** evidence limitation recorded in M75; G75 remains open.
- **Symptom:** the supplied `scsi40_formatted.hdd` was expected to explain the
  guest's zero-free-space report, but no valid FAT16 BPB could be decoded.
- **Demonstrated finding:** both supplied VHD1.00 headers report a 40 MiB
  image with 163,840 256-byte blocks, while the actual files contain only 3
  and 651 complete data blocks (plus 220-byte tails).  The formatted artifact
  has early IPL/formatter data and partial writes, not a complete filesystem
  image.
- **Correction:** the inspector now reports file size, complete block count,
  truncation, and changed partial tails; it never fabricates missing blocks.
  Original files were opened read-only.
- **Verification:** nine generated inspector tests pass.  No FAT free-cluster
  count or post-fix SCFORM result is claimed from these truncated artifacts.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).

### SCSI VHD creator left declared capacity truncated

- **Status:** corrected in M75; guest SCFORM and filesystem acceptance remain open.
- **Symptom:** VHD1.00 headers declared 163840 256-byte blocks, but newly created backing files ended after the header/initial IPL and SXSIDEV could read past the actual EOF.
- **Demonstrated root cause:** the image creator wrote the header and boot bytes without setting the logical file length; the production `VHDHDR` is 220 bytes, so validation must use `sizeof(VHDHDR)` rather than an inferred 256-byte header.
- **Correction:** `newdisk_vhd_create()` performs checked geometry arithmetic, writes a complete 220-byte-header image through a temporary path, sets the exact sparse logical length, flushes and atomically renames it.  SCSI open/read/write paths now reject incomplete or overlong stores and propagate short I/O/flush failures.
- **Verification:** production selftests cover exact size, sparse zero reads, first/middle/last block boundaries, persistence after reopen, out-of-range rejection, truncated-image rejection, and no-overwrite behavior.  The generated 40 MiB image is recorded in the M75 report.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).


### FAT padding was counted as usable free space and 64KiB PIO positions wrapped

- **Status:** corrected in M75; guest CHKDSK and file lifecycle remain open.
- **Symptom:** FAT inspection reported free entries beyond the valid data-cluster
  range, while exact 64KiB READ(6) transfers could address a repeated data
  window at the 64KiB boundary.
- **Demonstrated root cause:** the inspector counted the physical FAT entry
  capacity rather than `FAT[2]..FAT[ClusterCount+1]`; AR19 and 0CC6h DATA IN
  indexing masked the 32-bit data position with 16-bit and 15-bit masks.
- **Correction:** derive valid cluster and padding ranges from the BPB, and use
  checked unmasked positions for both PIO data paths.  Transfer traces now
  compare backend, staging and delivered bytes, and record TC `010000h` as a
  valid 65,536-byte count.
- **Verification:** compiled SDL selftests cover 65,535/65,536/65,537-byte
  boundaries, READ(6) 256-block semantics and READ(10) exact 64KiB/chunked
  reads; ten FAT-inspector tests pass; the bounded formatted-image run shows
  equal backend/staging/AR19 digests for its first three block reads.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md) and
  [a7d244d](https://github.com/nakatamaho/vaeg/commit/a7d244d61d93eedaf8498185ec55f8e8ac743926).


### Direct Select-and-Transfer WRITE committed before guest DATA OUT

- **Status:** fixed; G75 remains open for the independent SASI, HOSTFAT, and
  non-SCSI regression gates.
- **Symptom:** PC-Engine issued a successful WRITE(10), but the guest's
  subsequent AR19 DATA OUT bytes arrived after the controller had already
  committed the stale staging buffer. The first write could therefore update
  the image with the preceding command's data and reject the actual DATA OUT
  phase.
- **Root cause:** the direct Select-and-Transfer WRITE path called the
  backend write at command acceptance, before the guest drained the DATA OUT
  window. This was demonstrated by the first WRITE trace: 1024 bytes were
  reported as backend-written before the first guest DATA OUT byte, followed
  by phase-direction-mismatch warnings.
- **Correction:** direct WRITE commands now remain active in DATA OUT, accept
  bytes through AR19, and call the backend write only after the programmed
  byte count is complete. The trace digest equality predicate covers both READ
  and WRITE data paths.
- **Verification:** the isolated guest creation run completed a WRITE(10) at
  LBA 572 for four 256-byte blocks with TC `000400`, AR15h `00h`, AR19 DATA
  OUT, GOOD status, residual zero, commit_count one, and equal backend,
  staging, and delivered digests. The guest read/reopen/delete run printed
  `G75 READ-REOPEN-DELETE OK`; a second boot printed `G75 DELETE PERSISTED`.
  The focused Python tests, `M75_SCSI_CONTROLLER_OK`, Linux build, and
  `git diff --check` passed.
- **Evidence:** `docs/agents/reports/m75_scsi_support.md`, G75b screen and
  trace artifacts retained outside the repository.
- **Commit:** [13c978b](https://github.com/nakatamaho/vaeg/commit/13c978b)

### HOSTFAT configuration could make startup unrecoverable

- **Status:** fixed in M75; HOSTFAT remains read-only and its guest
  filesystem contract is unchanged.
- **Symptom:** changing `HOSTFATDIR` and closing vaeg before the asynchronous
  rebuild/reset completed could leave the configuration pointing at a new
  path while the old snapshot remained mounted. A later startup could then
  fail before the emulator window appeared; deleting the configuration was
  required to recover.
- **Root cause:** the GUI persisted `HOSTFAT`/`HOSTFATDIR` before the worker
  had built and mounted the replacement image, and startup treated a failed
  configured HOSTFAT rebuild as fatal.
- **Correction:** retain pending GUI values until successful mount, commit the
  path only at the mount event, and disable invalid configured HOSTFAT on
  startup while retaining the path so the emulator can boot and the setting
  can be corrected later.
- **Verification:** Linux SDL selftest, HOSTFAT manager failed-rebuild
  retention selftest, invalid configured-directory startup recovery probe,
  `M75_SCSI_CONTROLLER_OK`, all required local builds, and `git diff --check`
  passed.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).
- **Commit:** [bc51051](https://github.com/nakatamaho/vaeg/commit/bc510511326b9fdb3f61018d751dfc598159512a)


### HOSTFAT rejected a Windows Dropbox root path

- **Status:** fixed in M75; links that escape the selected root, special files,
  and containment checks remain rejected.
- **Symptom:** a Windows HOSTFAT directory selected under a Dropbox tree could
  be treated as unavailable when the selected root was exposed as a junction or
  directory reparse point. Paths copied with surrounding quotes were also
  passed to filesystem validation literally.
- **Root cause:** the GUI and snapshot builder did not normalize user-entered
  HOSTFAT paths, and the builder rejected a Windows root reparse point before
  canonicalizing it.
- **Correction:** normalize whitespace/quotes, use `USERPROFILE` for the
  Windows browser start directory, canonicalize the selected Windows root and
  contained links/reparse points, and reject links that escape the snapshot
  tree.
- **Verification:** HOSTFAT snapshot selftest now covers a quoted path and,
  on Windows when permitted, both a root reparse point and a contained
  reparse-point directory. Linux debug and MinGW cross builds pass.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).
- **Commit:** [1ec024b](https://github.com/nakatamaho/vaeg/commit/1ec024b)
- **Follow-up:** [7e6ede7](https://github.com/nakatamaho/vaeg/commit/7e6ede7)


### HOSTFAT GUI hid rebuild failures and overstated capacity

- **Status:** fixed in M75.
- **Symptom:** Configure displayed `127.44 MiB usable` although the current
  PC-Engine FAT12 geometry provides about 63.72 MiB, and asynchronous rebuild
  errors were not visually distinguished from normal status text.
- **Root cause:** the GUI retained a stale capacity label and rendered the
  manager error message with the normal text style.
- **Correction:** display the actual 63.72 MiB limit, render
  `HOSTFAT_MANAGER_ERROR` messages in red directly below the rebuild button
  with their detailed reason, and reopen Configure automatically after an
  asynchronous failure.
- **Verification:** Linux selftest, Linux/macOS/MinGW builds, M75 QA, and
  repository encoding/EOL/case checks passed.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).
- **Commit:** [55800c6](https://github.com/nakatamaho/vaeg/commit/55800c6)
- **Follow-up:** [2515598](https://github.com/nakatamaho/vaeg/commit/2515598)
- **Follow-up:** [eb65a14](https://github.com/nakatamaho/vaeg/commit/eb65a14)


### HOSTFAT rebuild failure was not explicit after OK

- **Status:** fixed in M75.
- **Symptom:** after pressing `Rebuild + reset on OK` and then `OK`, a
  failed asynchronous rebuild could leave the user without an immediately
  obvious error notification.
- **Root cause:** the detailed error was retained in the Configure dialog,
  but there was no dedicated failure notification at the moment the worker
  reported failure.
- **Correction:** show a red `HOSTFAT error` modal for both asynchronous
  worker failures and synchronous rebuild-start failures. After dismissal,
  keep the detailed error directly below the rebuild button and reopen
  Configure for correction.
- **Verification:** Linux debug selftest, `M75_SCSI_CONTROLLER_OK`, Linux
  release, macOS release, MinGW cross build, and `git diff --check` passed.
- **Evidence:** [M75 report](../agents/reports/m75_scsi_support.md).
- **Commit:** [024855e](https://github.com/nakatamaho/vaeg/commit/024855e799750d762be0526cb10ada43a573f30d)


### GLASS P4 SGP face spans left localized holes

- **Status:** fixed in M97.
- **Symptom:** the P4 cube contained short diagonal black runs inside otherwise
  solid colored faces.  Regular horizontal blank-raster gaps were a separate
  presentation effect.
- **Root cause:** each convex face was split into two triangles and each span
  was independently rounded inward to packed-4bpp words, leaving an unpainted
  word at the shared diagonal.
- **Correction:** round span endpoints outward to complete packed words.  The
  change remains SGP-only and does not post-process the host framebuffer.
- **Verification:** raw logical G0 inspection changed from 155 interior runs to
  zero; the independent eight-way rectangle alignment matrix passed; the
  fixed PNG was visually inspected; CTest passed 84/84 with one expected skip.
- **Evidence:** [M97 P4 visual-hole report](../agents/reports/m97_p4_visual_holes.md).
- **Commit:** [db8ce8f](https://github.com/nakatamaho/vaeg/commit/db8ce8f)


### GLASS P4 SGP loader returned through a corrupt stack

- **Status:** fixed in M97.
- **Symptom:** leaving the SGP payload with ESC did not reliably return to the
  local loader and could leave a black or unusable screen.
- **Root cause:** the loader saved the pre-continuation stack pointer instead
  of pushing and saving its `loader_return` continuation, so the payload
  `retf` consumed a flags word as a return frame.
- **Correction:** preserve flags, push `cs:loader_return`, save the real
  `ss:sp`, and use the VA Keyboard BIOS documented `BH=0, BL=1Bh` ESC result.
- **Verification:** the VAEG P4 SGP capture returned with exit status 0 after
  the ESC input event; NASM payload build passed.
- **Evidence:** [M97 P4 visual-hole report](../agents/reports/m97_p4_visual_holes.md).
- **Commit:** [db8ce8f](https://github.com/nakatamaho/vaeg/commit/db8ce8f)


### GLASS P4 outward word rounding overfilled polygon edges

- **Status:** fixed in M97.
- **Symptom:** the first hole correction produced horizontal stair-step
  protrusions beyond blue, yellow, and green face boundaries.
- **Root cause:** rounding the logical span outward changed polygon coverage;
  packed-word alignment was incorrectly treated as geometry.
- **Correction:** retain inclusive logical `[x0,x1]` spans, emit only complete
  interior words through SGP, and apply one exact masked CPU word RMW for the
  endpoint words.  The packed 4bpp layout is four pixels per word, with the
  VA byte-swapped mask order recorded in the source.
- **Verification:** independent face oracle reports underfill=0 and overfill=0
  before outlines; exhaustive alignment/endpoint/outside-border tests pass;
  final PNG was inspected; CTest remains 84/84 with one expected skip.
- **Evidence:** [M97 P4 visual-hole report](../agents/reports/m97_p4_visual_holes.md).
- **Commit:** [9a778bc](https://github.com/nakatamaho/vaeg/commit/9a778bc)


### NEON inherited the caller's soft-key guide

- **Status:** fixed in M100; TEXT remains enabled for the NEON overlay.
- **Symptom:** the NEON bottom row showed the caller's `DIR A:`, `COPY`, and
  `TIME` function-key/status guide while the intended NEON text was visible.
- **Root cause:** startup left the VA Text BIOS soft-key producer and Screen
  Editor system-line presentation owned by the loader/editor environment.
- **Correction:** use Text BIOS `INT 83h/AH=2Fh, AL=00h` to stop the producer,
  then Screen Editor `INT 94h/AH=01h, AL=FFh` to hide the system-line display;
  restore both services on exit.
- **Verification:** NASM payload builds for 640x200 and 640x400, VAEG raw
  TVRAM validation (`TEXT_VISIBLE=PASS`, `BOTTOM_GUIDE=PASS`), repository
  case/diff checks, and the dedicated stale-console validator passed.
- **Evidence:** [NEON text-console report](../port/neon3_text_console.md).
- **Commit:** [93ac88b](https://github.com/nakatamaho/vaeg/commit/93ac88b3d98cbb117c688a16d569f93e31b2986e)


### NEON4 320x200 direct-colour spans used a corrupted SGP destination

- **Status:** fixed in M97.
- **Symptom:** the 320x200 x 65536-colour NEON4 profile regressed to sparse
  or missing graphics after the 640x400 packed profile was added; the 16-colour
  profile remained on its separate path.
- **Root cause:** the packed-profile refactor shared a post-address label with
  the direct-colour path.  The second `p5_emit_color_if_needed` call converted
  the colour through `SI`, overwriting the already calculated SGP `CLS`
  destination address before the command was emitted.
- **Correction:** keep the second colour emission conditional on the 4bpp
  path, which reaches that label after address calculation.  The 8bpp and
  16bpp paths emit colour once before calculating the destination and now keep
  `SI` intact.
- **Verification:** fixed 320x200 direct-colour capture reached the stable
  frame-loop checkpoint and rendered the scene on the VAEG VA2 model;
  640x400 packed capture also reached its checkpoint; all three NASM profiles
  built; VAEG selftest passed; CTest passed 84/84 with one expected skip.
  The separate VA-model display path remains outside this regression result.
- **Evidence:** [NEON4 P5 source](../../demos/neon4/src/neon4_p3.asm).
- **Commit:** [1a02f35](https://github.com/nakatamaho/vaeg/commit/1a02f354363b7aedfa699f6a51d73c3745842abd)


### NEON4 640x400 4bpp CPU endpoint writes wrapped at 64 KiB

- **Status:** fixed in M97.
- **Symptom:** the 16-colour profile showed a detached duplicate tetrahedron
  and diagonal fragments at a different location from the rendered face.
- **Root cause:** the exact endpoint read-modify-write path calculated a
  128 KiB page offset in a 16-bit offset register, so rows in the upper half
  wrapped at 64 KiB and wrote endpoint nibbles into unrelated rows.
- **Correction:** retain the exact packed-4bpp endpoint mask, but select the
  next 4 KiB CPU-aperture paragraph when the calculated offset has a non-zero
  high word.  The SGP 24-bit destination path and polygon geometry are
  unchanged.
- **Verification:** disabling endpoint RMW in a diagnostic build removed the
  detached shape, proving the fault was in the CPU endpoint path; the fixed
  4bpp VAEG capture has only the intended central geometry.  The 16-colour and
  65536-colour payloads build successfully, P4 CPU/SGP builds pass, and CTest
  passes 84/84 with one expected skip.
- **Evidence:** [NEON4 P5 source](../../demos/neon4/src/neon4_p3.asm).
- **Commit:** [4c10eb4](https://github.com/nakatamaho/vaeg/commit/4c10eb432befa6d0bff66d19c9246ee7a4bc86b5)


### NEON4 direct-colour scenes used low-colour face indices

- **Status:** fixed in M97.
- **Symptom:** the 65536-colour profile rendered scene faces with grey or
  otherwise incorrect hues around frame 0x1CE, even though the direct
  `pegc_palette_grb` to G6/R5/B5 table was correct.
- **Root cause:** the shared 286 geometry path selected `low_face_theme_pairs`
  (16-colour analog indices such as 3, 5, and 13) before the direct-colour
  backend converted the value.  Those indices are grayscale entries in the
  original 256-colour palette, so the direct profile never reached the blue
  ramp selected by the original cross-area shade calculation.
- **Correction:** direct profiles now retain the original 256-colour shade
  rule (`clamp((projected_cross >> 11) + 8, 8, 31)`) and produce the original
  ramp indices before conversion.  Direct-profile ribbon strips and finale
  blades likewise use their original 256-colour indices; low-colour graph
  colouring and dithering remain confined to the 4bpp profile.
- **Verification:** the source `pegc_palette_grb` table independently converts
  to all 256 RGB332 bytes and all 256 G6/R5/B5 words with zero mismatches;
  NASM builds pass for 4bpp, RGB332, and direct 16bpp profiles; the bootable
  validation disk contains both rebuilt payloads; CTest remains subject to
  the pre-existing `vaeg_upd9002_trace_equivalence` FMBOARD statsave failure.
- **Evidence:** [NEON4 P5 source](../../demos/neon4/src/geom4_low.inc),
  [NEON4 P5 colour report](../port/neon4_p5.md).
- **Commit:** [f86c3c0](https://github.com/nakatamaho/vaeg/commit/f86c3c0de7e224166d6eaadf2b0f56bba8e3e01f)


### NEON4 direct-colour CAT image used a clobbered span-table cursor

- **Status:** fixed in M97.
- **Symptom:** the 65536-colour NEON4 RASTER TRANSFER scene (frames around
  `0620h`-`0700h`) rendered the moving square CAT image with corrupted spans;
  the first row was plausible, but later rows contained misplaced or stretched
  coloured runs.  The 4bpp CPU endpoint path did not reproduce the failure.
- **Root cause:** `low_draw_cat48` and its 200-line overlay walk their source
  span tables with `DI`.  The SGP `p5_emit_span_physical` and
  `p5_emit_line_physical` routines also used `DI` as their command-list cursor
  without preserving the caller's value.  After the first SGP span, the CAT
  walker therefore read x coordinates from command-list words instead of from
  `low4_data.inc`.
- **Correction:** save and restore `DI` in both physical SGP emitters, while
  retaining `p5_list_offset` as the command-list state.  No CAT coordinates,
  image data, colour conversion, or geometry-specific correction was changed.
- **Verification:** the CAT span tables were independently compared with the
  canonical 48-row source (650 spans, zero differences); NASM builds pass for
  4bpp, RGB332, and direct 16bpp profiles; the assembled direct-profile listing
  contains matching `push di`/`pop di` pairs in both emitters; a rebuilt
  bootable validation disk contains the corrected `65536/neon4.com`.
- **Evidence:** [NEON4 P5 source](../../demos/neon4/src/neon4_p3.asm),
  [NEON4 P5 status](../port/neon4_p5.md).
- **Milestone/task:** M97 NEON4 direct-colour CAT span cursor preservation.
- **Commit:** [7c3fb85](https://github.com/nakatamaho/vaeg/commit/7c3fb857b49b90c4f384411125c94d37ce75bf0)


### ZUNDORB cadence demo treated command Return as exit

- **Status:** fixed in M98r; corrected VAEG VA2 candidate accepted by the
  maintainer; real hardware remains pending.
- **Symptom:** the interactive M98r candidate returned immediately to the
  Human prompt after `ZUNDORB` was entered, without displaying the synthetic
  scale animation and without printing an M98R failure diagnostic.
- **Affected scope:** the ZUNDORB guest's interactive keyboard polling; the
  atlas, BMS, SGP, G1, and cadence rendering paths were unchanged.
- **Demonstrated root cause:** the guest accepted Return as a second exit key,
  and its remaining ESC test recognized scan code zero without checking the
  BIOS internal code. A command-confirming Return left in the guest keyboard
  path could therefore request normal cleanup before a visible publication.
- **Correction:** Return is no longer an exit key. Both interactive polling
  paths require the complete INT 82h/AH=09h ESC result: scan code `00h` and
  internal code `1Bh`.
- **Verification:** a release-mode regression injects an additional Return at
  the relocated guest entry and then captures 58 publications. All 58 G1
  buffers match the accepted M98r golden byte-for-byte, with exactly 58 SGP
  sources and destinations. The 131 demo tests, VAEG selftest, all eight
  static VA2 divisor cases, opposite-page V1/V4/V8 runs, selector ladder,
  pause/resume, and missed-slot cases pass.
- **Evidence:** [M98r cadence report](../agents/reports/m98r_zundamon_vblank_cadence.md).
- **Milestone/task:** M98r interactive Return/ESC discrimination.
- **Commit:** [3c3f233](https://github.com/nakatamaho/vaeg/commit/3c3f233305915aa61c594886520764b578ef5025).

### ZUNDORB atlas streaming failed after leaking the saved ES value

- **Status:** fixed in M98t; VAEG VA2 validation passed; real hardware remains
  pending.
- **Symptom:** after the M98t guest grew, the accepted atlas could return from
  the bounded BMS loader with corrupted metadata state and fail before the
  first depth-coupled publication.
- **Affected scope:** the ZUNDORB guest's incremental atlas file-CRC setup.
  The atlas bytes, BMS implementation, SGP implementation, and emulator memory
  map were unchanged.
- **Demonstrated root cause:** `load_atlas_to_bms` saved `ES`, temporarily set
  it equal to `DS` for the header CRC, but did not restore the saved word. The
  unmatched stack word shifted the loader's return path; the larger M98t image
  made the latent imbalance reproducible.
- **Correction:** balance the local `push es` with `pop es` immediately after
  `crc32_update_es`, before streaming payload chunks or reaching cleanup.
- **Verification:** the first corrected bounded VA2 run streamed and CRC-
  checked the 5,912-byte public atlas, completed 64 depth/scale publications,
  and passed the independent BMS, SGP-trace, indexed G0/G1, HUD, and composite
  oracle. The final four 128-publication full/dirty parity runs, eight cadence
  runs, dynamic scheduler cases, 159 host tests, and VAEG selftest pass.
- **Evidence:** [M98t depth/scale and HUD report](../agents/reports/m98t_zundamon_depth_scale_hud.md).
- **Milestone/task:** M98t ZUNDORB bounded atlas loader stack restoration.
- **Commit:** [9440798](https://github.com/nakatamaho/vaeg/commit/9440798d13bd00229b03163f98f9fee7c4caac68).
