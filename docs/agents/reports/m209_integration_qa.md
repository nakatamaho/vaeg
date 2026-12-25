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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M209 integration QA: media/demo regression and presenter automation

## Identity and decision

On 2026-12-25 the maintainer explicitly requested **both full campaigns**
before merge. The candidate is
[f5c12250](https://github.com/nakatamaho/vaeg/commit/f5c122508f26f8ccac0cc49fe2416e984f75d02a).
[G209](../tasks/M209_wait_tuning.md) awaits the maintainer's decision.
This report covers source changes, builds, synthetic checks and the limits
of the automation. It does not assign a pass to either campaign as a whole.
Results by revision are [listed below](#campaign-results-by-revision).

| Check | Result and boundary |
| --- | --- |
| Linux x86_64 worker, f5c12250 | **PASS**: clean detached build, configure and build exits 0. The independently built worker and the keyboard QA worker have identical SHA-256. |
| Static MinGW build, f5c12250 | **PASS**: clean cross-build and import audit. Windows execution **NOT_RUN** in this automation. |
| Synthetic port-sound synchronization | **FAIL** before 85821948 (`M209_PORTSOUND_SYNC_PCM`); **PASS** after the fix, including split versus contiguous output. |
| Synthetic keyboard matrix repeat and release | **FAIL** with the preceding implementation (`M209_MATRIX_PLAIN_REPEAT_RELEASE`, exit 1); **PASS** with f5c12250 (keyboard selftest exit 0). |
| Independently approved visual comparison | **BLOCKED**: DRAFT is not approval. The comparator must keep `gate_pass=false` and return 2 for an otherwise matching draft. |
| OCR-dependent checks | **BLOCKED**: Tesseract unavailable and the Vision helper requires macOS. Official runtime-speed text validation **NOT_RUN**. |
| Physical GPU, true HiDPI, Cocoa, listening tests | **NOT_RUN** in this automation. |

## Worker and scope of reuse

The Linux build uses `linux-release`, `VAEG_BUILD_TRACK=m209`, recording and
local MP4 encoders off, target `vaeg_sdl2`. SHA-256:
`28b0d512e9ed0c943f833602527b89969b67d47b4346bf044bf4c89883e75e43`.
The static Windows executable has SHA-256
`24166a23ab1aeb519194f1a45182640d87c11b72c3246133df691d56d7ccdb70`.
These are different targets, not interchangeable evidence.

- [4ff32c01](https://github.com/nakatamaho/vaeg/commit/4ff32c01ae75a02b30d82bf78cb665aeaa81d9f9)
  is the media-build baseline. `demos/`, `tools/`, `z80-measurement/` and
  `external/` are unchanged through the candidate. The builders and payload
  comparators do not depend on the emulator executable. The self-starting
  SGP menu contract needs neither key input nor audio. This rationale does
  not extend to the 39 scripted guest contracts or to waveform checks.
- Through [7b493afe](https://github.com/nakatamaho/vaeg/commit/7b493afec03d7a50a0193b421d1eae6adec79fa9),
  product changes cover port-sound edges and keyboard handling. The audio
  implementation is unchanged from
  [367e8a1f](https://github.com/nakatamaho/vaeg/commit/367e8a1f9a5945172129d7c831ff0f7fa9adda86)
  onward. Autonomous waveform checks are independent of key delivery.
  Earlier F11/No Wait, `x11_gate` and `runtime_clock_matrix` results must
  retain their original revision, not be counted as fresh candidate runs.
- From 7b493afe to f5c12250 only `io/serial.c`, `sdl2/selftest.c` and
  documentation changed. CPU, waits, disk, audio, video and the QA runners
  did not. Typing, paste and commands entered by scripts remain sensitive
  to the matrix change. A successful paste cannot substitute for typing.

## Corrections and remaining limits

The port-sound generator could discard an edge past the last whole output
sample, suppressing the next transition too. The
[synchronization fix](https://github.com/nakatamaho/vaeg/commit/8582194849aa35e338bc49538c3c9cfb921c0f87)
retains the fractional position. The synthetic check bounds crossing error
at 0.1 sample. This is not an assessment of host playback.

A single matrix wait could block unrelated keys. A full queue could then
apply transitions before software scanned them. The
[per-key change](https://github.com/nakatamaho/vaeg/commit/025603b06f46389d1f2d30032a6933ee6a9e2a7e)
protects Shift ordering and forces only the oldest paced event on overflow.
[Deferred short releases](https://github.com/nakatamaho/vaeg/commit/c1e3fe6cf0a5f5444cc45b58d4273835dfc39ce8)
let independent keys proceed. The final fix stops a host repeat from
restarting the scan wait for a held ordinary key. Short simultaneous keys,
rapid symbol-heavy input, typing during paste, GUI interception of Shift
release and a lone Roman-kana `n` remain limitations.

The presenter target is virtual X11 with Openbox, 1280×1024 at 96 dpi.
The standard layout contract covers 24 windows and eight fullscreen cases.
The gate runner's initial-mode assumption, menu coordinates and clock
presets need review. Guest and draw rates have different sampling windows;
a ratio outside the specified range must not be silently accepted or used
as a direct measure of emulated instruction timing.

The maintainer must decide whether to resolve or explicitly defer outstanding
checks. Neither a build nor a reference comparison accepts G209, establishes
B1 clock independence, or authorizes a merge or release.

## Campaign results by revision

| Check | Revision, result and boundary |
| --- | --- |
| Demo builds and payloads | 4ff32c01 **PASS**: nine compressed round trips, eight FAT file trees, whole self-booting SGP image. Both all-demos boot variants, CP/M prerequisites, utility FDD and two SASI builds passed. Retained, not rebuilt at f5c12250. |
| Diagnostic builds | 4ff32c01 **PASS**: Z80DIAG LSX and MS-DOS 4.0, legacy WAITPRB, six R1, three R2 and one sound image. Build and check commands exited 0; raw images, manifests and applicable XZ checks matched. Retained. |
| Guest media | 4ff32c01 **PASS** 40/40. Retained only the self-starting SGP menu at frame 900. All 39 scripted cases ran again at 7b493afe and f5c12250, **PASS** 39/39 each. At f5c12250: 17 drawing contracts per OS, MANDEL first-row iterations 1/3/2 and red rows 14 to 25, four utility directory listings. All worker and validator exits 0. |
| BASIC | 7b493afe and f5c12250 **PASS** 15/15: mkII V1S, MA V1S/V1H/V2 at both clocks, VA and VA2 V1/V2 at both speeds. Same paste, 6 × 7 = 42, rectangle, diagonal and completion text. At f5c12250 seven matched at frame 2450; eight were still typing. Longer observation with identical input gave 14 exact final matches overall and one blinking cursor cell on mkII. |
| Presenter | 367e8a1f **FAIL** for paste and typing. At 7b493afe paste recovered, but all 32 standard typing cases still failed. At f5c12250 **PASS** for the formerly failing single case at 100 ms per character, no retry. Separate same-worker evidence: 3/3 standard captures and 32/32 matrix cases with the expected TVRAM. All 32 matched both the 7b493afe paste DRAFT and M203 DRAFT. Both comparisons returned 2, **BLOCKED** for approval. |
| Speed and state | 7b493afe retained: state round trips **PASS**. Two 10-case speed captures and two interleaved c24ab0db controls completed. F11 and No Wait transitions worked; transcribed guest/draw ratios **FAIL**. Narrow F11 and No Wait also missed on the control. Normal-width F11 missed once only on the candidate (14.000 then 14.947; required 14.5–17.5), cause unresolved. |
| Gate and clock | 7b493afe retained: **FAIL** for the V1H assumption on a V2H start, stale cancel coordinate and obsolete 16 MHz preset. OCR-dependent steps **BLOCKED**; unreached steps **NOT_RUN**. The clock matrix timed out once; its only retry reached the OCR block, as did the control. |
| Generated audio | 367e8a1f full matrix; 7b493afe four representative configurations and seven tone conditions rechecked, retained at f5c12250. **PASS** for BEEP near 2397 Hz and port-tone continuity. Against c24ab0db, long tone half-cycles fell from 321 to zero. V1S tone 1 slowed during display; tone 2 and V1H tone 1 stayed nearly constant. VA V2H PLAY was 439.22 Hz; decay crossings remain inconclusive. V2 CMD SOUND was silent on both revisions (**FAIL**, pre-existing); pitch and unsupported V1 commands **BLOCKED**. |

The guest checks use isolated copies and guest pixels or text memory, not presenter evidence. The virtual X11 checks use mapped clients. Neither the timing exceptions nor the missing approvals are treated as passes.
