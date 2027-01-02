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
# SDL2 Frontend

This is the SDL2 frontend for the portable PC-98 / PC-88VA build. It
links the CMake `vaeg_core`, `vaeg_va`, and `vaeg_common` targets and
includes the M10 Dear ImGui menu layer. See `../BUILD.md` for OS-level
build recipes.

## Build

```sh
cmake --preset linux-debug
cmake --build build/linux-debug --target vaeg_sdl2
```

The executable is written to:

```text
build/linux-debug/sdl2/vaeg
```

## Native CRT

The optional librashader path uses Metal on macOS, D3D11 on Windows, and
OpenGL on Linux. Setup, package layout, capture boundaries, and recovery steps
are in the [Native CRT user guide](../docs/modernization/native-crt-user-guide.md)
and [troubleshooting guide](../docs/modernization/native-crt-troubleshooting.md).
The backend ownership and raw-capture boundary are documented in the
[presentation architecture](../docs/architecture/native-crt-presentation.md).

SDL2 is discovered through `find_package(SDL2)` first, then pkg-config.
`VAEG_FETCH_SDL2=ON` is reserved for the MinGW cross preset and fetches
the pinned SDL2 release recorded in ADR-0006.

## Run

```sh
./build/linux-debug/sdl2/vaeg [options]
```

### Command-line options

| Area | Options |
|------|---------|
| Machine | `--model va|va2`, `--no-bms` (disable I/O bank memory for this session), `--n88-memory-wait on|off` (PC-8801 FH/MH and later and PC-98DO: the setup item メモリーウエイト), `--mkii-sw1-7 on|off` (PC-8801mkII: main RAM data read wait). These three overrides are session-only and take effect at reset. |
| Sound | `--fmbackend np2|ymfm`, `--fmsound opn|opna`, `--ymfm-fidelity minimum|medium|maximum`, `--samplerate 11025|22050|44100`, `--soundbuffer 40..1000`, `--mute` |
| Media | `--fdd1 path|none`, `--fdd2 path|none`, `--fdd1-image N`, `--fdd2-image N` (disk N, from 1, of a D88 file holding several disks), `--sasi1 path|none`, `--sasi2 path|none`, `--scsi0 path|none` through `--scsi6 path|none`, `--hostfat-dir path`, `--roms path` |
| Persistence | `--cfg path`, `--no-cfg`, `--bkupmem path`, `--no-bkupmem` |
| Execution | `--cpumult 1..32`, `--sgp model|follow-cpu|1..16`, `--nowait`, `--frameskip auto|full|2|3|4` |
| Display/input | `--fullscreen`, `--windowed`, `--effect unfiltered|linear|scanline|crt-lite`, `--rotate none|right`, `--scaling native|fit|fit-8dot|integer|stretch`, `--controller joystick|mouse`, `--keyboard-layout jis|us|custom` |
| Printer and serial | `--printer-out PATH`, `--printer-pdf PATH` (PC-PR201 pages as PDF), `--printer-paper a4\|c15`, `--printer-busy-frames N`, `--serial-in PATH`, `--serial-out PATH`; see [file backend semantics](../docs/modernization/printer-serial-files.md) |
| Diagnostics/information | `--smoke`, `--selftest`, `--debug`, `--fdctrace`, `--scsitrace`, `--pacelog`, `--trace-cpu N`, `--headless-input-script path`, `--headless-audio`, `--debug-script path`, `--debug-output-dir directory`, `--screen-dump path`, `--screenshot FRAME:PATH`, `--screen-tvram-dump path`, `--version`, `--help`, `-h` |

Run `vaeg --help` for the built-in list. Enum values are ASCII
case-insensitive, and the last occurrence wins when an option is repeated.
Positional FDD arguments have been removed; use `--fdd1` and `--fdd2`.

Files vaeg writes go next to the executable (M110): 画面 >
スクリーンショットを保存 into `screenshots/`, saved states into `states/`, and
the CRT-effect shader cache into `vaeg-cache/`, whatever the current
directory. If that directory cannot be written, the user directory (where
`vaeg.cfg` is) is used instead.

History (M110): FDD1 履歴 and FDD2 履歴 (10 each), a 履歴 per SASI drive and
SCSI ID (5 each) and Tape > 履歴 (10) list media inserted through the menus or
by drag and drop (an archive is listed as the archive); missing files are
greyed, and each list ends with 履歴を消す. 模擬 > 最近の起動 (10) records, at
each reset from the GUI, the FDD, SASI and tape media with the machine and the
V1/V2 or N mode and the monitor (24 or 15 kHz); when that session ends (the
next reset, choosing another recent boot, or quitting) it also keeps the
window size, 描画方式, 拡大方法 and screen rotation then in use (M124).
Choosing one puts them back and resets. If only some recorded media are
missing, the entry remains selectable with `(一部なし)`; missing drives are
emptied rather than retaining unrelated current media, and the skipped paths
are shown. If all recorded media are missing the entry remains disabled;
media-less ROM boots are valid. Availability is rechecked before mounting
(M127). Records from before M124 leave these settings as they are. The FDD, HDD and tape
file windows each keep their own 最近のフォルダ (5) (M122). A window opens
in the folder of the medium in use, else its own newest folder, else the
newest of the FDD, HDD and tape lists in that order, else the home
directory. Media given on the command line or by
headless scripts are not recorded. The lists are kept in `vaeg-history.txt`
in the user directory (see the top-level README).

Quick save (M125): Key > F12 の割り当て > クイックセーブ makes F12 save the
running state at once as the newest of five quick saves (`quick1.sav` to
`quick5.sav` with thumbnails in the software's state directory; the oldest
is dropped, and a failed save leaves the five unchanged) and Shift+F12
load the newest. A second press within one second is ignored. A notice
appears at the top right; nothing stops. Before a quick load the running
state is kept as `quickundo.sav`. 状態 > クイックセーブ saves and 状態 >
クイックロード loads the newest, whatever F12 is assigned to. 状態 >
クイックロードの一覧 lists the five (newest first), loads any of them, and
returns to the state before the last quick load.

Multi-image D88 (M120): a D88 file may hold several disks back to back.
Opening or dropping one into FDD1 mounts its first disk there and its
second disk in FDD2 (into FDD2, the first disk only); FDD1 ディスク and FDD2 ディスク list the
disks of the file in that drive, and of a multi-image file in the other
drive, by number and the name in their headers, so disk 2 of the same file
can go into FDD2. The FDD menu shows the disk in use as `[2/3 NAME]`. The
disk is kept over a reset, in `vaeg.cfg` (`FDD1IMAGE`, `FDD2IMAGE`, from
0), in save states and in 最近の起動. Writes go to that disk; formatting a
disk of a multi-image file is refused. `--fdd1-image N` and
`--fdd2-image N` choose one from the command line.

模擬 has two speed controls (M110). 実行速度 (10-400 %, the right end = No
Wait) slows or speeds frames, timers and sound together. CPU クロック changes
the CPU alone, without a reset, frames, timers and music keeping real time:
機種の既定, the historical PC-8801 presets, 2倍, 4倍, 8倍, and 任意
(`clk_mult` and `CPU_Speed`, 10-100 %, in the configuration).
M132 accepts PR #55's source/history and corrects its scope: in 88 mode H
uses a nominal 7.9872 MHz base and S half of it, 3.9936 MHz. Additional CPU
multiplier/speed still apply; a saved S + x2 + 50 % now means nominal 2 MHz,
not 4 MHz. Select 機種の既定 for the standard multiplier and 100 %; custom
settings are not guessed or migrated away. Native V3 BRKEM does not inherit
S, and already charged native memory/I/O waits are not scaled twice.
The effective H/S input is initialized on both VA models, including first
boot; signature-bearing backup records are reconciled at reset, VA2 mode
output, or first applicable 88 entry after firmware initializes a record.
IN31h is unchanged (M131). The CPU heading and information bar use nominal
clocks including CPU speed %, never host-throughput-derived MHz. Exact
physical timing and ROM-trap calibration remain separate; see the
[design and verification limits](../docs/modernization/v1v2-hs-clock-status-plan.md).

音 > 全体の音量 (`master_volume`, 0-100 %, default 100) scales the final
mix, every source included; ミュート silences the output (as `--mute`).
個別の音量 sets the balance: 音源 (FM, SSG, ADPCM and rhythm together, as their
ratio is fixed on hardware), BEEP, テープ and シーク音.

状態 keeps ten slots per software in `states/<name>-<hash>/slotN.sav`, each
with a `slotN.png` thumbnail of the guest screen. The software is the medium
booted from: the first FDD, 2TD, hard disk or tape image the guest reads
after the last reset (a medium inserted but not booted, such as a 2TD in
8801 mode, does not count; a tape game loaded from ROM BASIC is its tape),
else `states/common/`; the name is the image's file name (Japanese kept) and the
hash tells equal names in different directories apart. The 保存 and 読み込み
lists show each slot's date and its thumbnail on hover; 一覧… shows the ten
thumbnails; 名前を付けて保存… saves `<name>.sav` in the same directory; and
ファイルから読み込み… opens any state under `states/` and closes once a state
is loaded. State files of earlier builds may be refused.

Tape (V1/V2 BASIC, a vaeg extension: the VA itself has no cassette)
loads a raw `.cmt` or `.t88` tape image, or the first such image inside a
ZIP, 7z or LZH archive (with LibArchive), or records to a raw image;
`LOAD "CAS:"`, `BLOAD` and `SAVE "CAS:"` then use it. `--tape` and
`--tape-save` do the same from the command line. Loading and saving play
the tape's FSK sound; 音 > 個別の音量 > テープ sets its level.
Tape > Fast load (`CMT_Fast`, off by default) delivers the bytes 16 times
faster than the baud rate and skips the leader; off, a tape loads at its
real speed.

画面 > モニタ selects the monitor DIP switch (SW1): 24 kHz, or 15 kHz,
where 200-line modes show with scanlines as on a 15 kHz monitor. It
takes effect at the reset it triggers.

Boot mode (M111): 模擬 > 起動 > PC-88VA2/VA3 or PC-88VA selects the machine
and how it boots, and resets. 自動 lets the ROM decide from the boot disk, as
the machine does: a disk with a V3 IPL boots V3, anything else V1/V2 in the
mode last chosen (shown in the label; with no disk the VA2 asks for a disk).
V2H, V2S, V1H and V1S start V1/V2 even with a V3 disk or no disk: port
40h bit 3 (the original VA's SW7) reads OFF until compatible code runs, so
the ROM skips its V3 boot search, and N-88 BASIC then boots a V1/V2 disk in
drive 1 itself. V1/V2 is the VA's memory switch B1FC5h bit 0; standard speed
S is a vaeg extension. The choice is saved as `BootMode` (0 自動, 1 V1/V2,
2 N).
An optional 32 KiB PC-8001/8801 N-BASIC ROM in the ROM directory, which the
VA itself does not carry, named `n80.1.8.rom` or `n80.1.2.rom` (known dumps,
identified by SHA-1) or `n80.rom` (any content), enables N entries there, which start in N-BASIC without a disk, and lets V1S N-88
BASIC enter N-BASIC with `NEW ON 1`. N-BASIC boots a disk left in drive 1.
See `docs/modernization/v1v2-n-basic-mode.md`.

`--headless-input-script path` starts the emulator with dummy SDL video/audio
drivers and injects commands through the normal guest keyboard path.
Scripted input and the debug harness default to muted audio. Add
`--headless-audio` to retain configured mixer output for software audio checks,
including Native PCM recording; explicit `--mute` still wins regardless of
argument order. The flag requires one of the two script options and does not
switch away from dummy SDL devices or override disabled sound in the config.
It is not evidence of actual speaker output. Without this opt-in, silence in a
scripted recording cannot establish a guest sound-device defect.

Each nonempty script line is submitted with Return appended; blank lines and lines
whose first non-whitespace character is `#` are ignored. `@enter` submits a
bare Return, `@wait N` waits N guest frames before continuing, and `@fdd1 PATH`
or `@fdd2 PATH` performs a normal delayed floppy replacement on the selected
drive. `@text TEXT` submits text without Return. `@hold KEY N` holds one
unmodified repeat-eligible key for N guest frames before releasing it. It accepts
lowercase letters, digits, Backspace, the four cursor keys, and `pc` (the PC key).
`@start N`, given before any other command, starts the script at guest frame N
(0 to 600) instead of 600; `@start 0` then `@hold pc 900` holds the PC key from
power-on. The command
injects one make and one release; it does not synthesize repeats, so the guest
keyboard path under test remains responsible for repeating input. `@key NAME`
sends a mapped
guest make/break pair. Names include `ctrl-c`, `ctrl-z`, `ctrl-left`,
`ctrl-right`, `backspace`, `escape`, `up`, `down`, `left`, `right`, `home`,
`help`, `insert`, `delete`, `f1` through `f10`, `shift-f1` through `shift-f10`,
`shift-up`, `shift-down`, `shift-left`, `shift-right`, and the lock keys
`caps` and `kana`. Chords press the
modifier before the key and release it after the key; each make/break transition
is separated by three guest frames. An active text
paste completes before the next key command. Unknown names and unavailable key
mappings fail without injecting input, and held keys are released when the
script is reset or cleared. These commands automate frontend input only; they
do not emulate guest behavior. The option does not terminate the emulator; combine it with
`VAEG_SCREEN_EXIT_MS` and `VAEG_SCREEN_TVRAM_DUMP` for a bounded TVRAM capture
run.

`--debug-script PATH --debug-output-dir DIRECTORY` runs the versioned M74
sequential debug harness. The trace-enabled build is required when a script
contains `trace`. The two options start dummy SDL video/audio and may not be
combined with `--trace-cpu` or `--headless-input-script`. Use one script to own
input ordering; the legacy headless scheduler is independent and does not
coordinate key and paste ownership with the debug harness. A minimal script is:

```text
debug-script 1
limit-frame 3000
resource boot ../../private-media/boot.d88
counter service-entry e000:0180
wait-frame 600
enter
wait-frame 720
input-line basic
mount-fdd 1 boot
wait-pc e000:0180 1
trace service-event 128
capture service-event registers tvram screen video
exit
```

The required `limit-frame` declaration is an absolute deterministic guest-frame
ceiling, including when a selected PC is never reached. `wait-frame` uses the
absolute number of completed guest frames. `input-line`
appends Return; `enter` sends Return alone. `wait-pc` counts the selected
pre-instruction `CS:IP` after it is armed. On the selected ordinal, the CPU
pauses without consuming the instruction or advancing the guest clock. A
contiguous `trace` begins with that instruction, while `capture` writes the
pre-instruction register state plus optional TVRAM and rendered BMP before the
CPU resumes. `mount-fdd` accepts only a previously declared neutral resource
identifier; `none` ejects the selected drive.

#### Held keys

`key-down KEY` presses a guest key; `key-up KEY` releases it. These commands
run in file order at completed guest-frame boundaries. For example,
`wait-frame 120`, `key-down RIGHT`, `wait-frame 123`, `key-up RIGHT` holds
RIGHT for three guest frames. `key-tap KEY [FRAMES]` presses the key, waits
for `FRAMES` completed guest frames (a positive integer, default 1), then
releases it before continuing the script. A tap on an already-held key is a
no-op. A key command encountered at a mid-frame `wait-pc` pause waits for the
next completed frame. Repeated downs and unmatched ups are no-ops, including
when two names alias the same key. A down and release in the same frame enqueue
both keyboard events but leave no held interval for guest matrix polling;
`events.tsv` records `M152_WARN_KEY_SAME_FRAME`. Any keys left held at
end-of-script, `exit`, or the frame limit are released at a frame boundary.

Names are case-insensitive ASCII and refer to guest keys, independent of the
host layout, remapping and joystick overlays. They use the same guest
make/break codes and matrix mapping as the SDL frontend, without host-tap
stretching. CAPS and KANA are physical make/break pairs here, not host toggle
bindings; the keyboard LED state tracks their make/break transitions. A guest
keyboard reset re-sends held keys. Key commands following `input-line` or
`enter` wait until the paste finishes. Starting a paste while any scripted key
is held fails with `M152_DEBUG_KEY_PASTE_OVERLAP` and the script line number.
Unknown names fail parsing with `M152_DEBUG_KEY_NAME` and the script line
number.

| Group | Names (aliases in parentheses) |
| --- | --- |
| Letters and digits | `A` through `Z`, `0` through `9` |
| Punctuation | `MINUS`, `CARET`, `YEN`, `AT`, `BRACKETLEFT`, `BRACKETRIGHT`, `SEMICOLON`, `COLON`, `COMMA`, `PERIOD`, `SLASH`, `UNDERSCORE` |
| Basic keys | `ESC`, `RETURNL` (`RETURN`), `SPACE`, `TAB`, `BACKSPACE` (`BS`) |
| Cursor and editing | `UP`, `LEFT`, `RIGHT`, `DOWN`, `INSERT` (`INS`), `DELETE` (`DEL`), `HOME` (`HOME/CLR`), `HELP`, `ROLLUP`, `ROLLDOWN` |
| Number pad | `KP_0` through `KP_9`, `KP_SUB`, `KP_DIVIDE`, `KP_MULTIPLY`, `KP_ADD`, `KP_EQUAL`, `KP_COMMA`, `KP_PERIOD`, `RETURNR` (`KP_ENTER`) |
| Function keys | `F1` through `F10`, `STOP`, `COPY` |
| Modifiers | `SHIFTL` (`SHIFT`), `SHIFTR`, `CTRL`, `GRAPH` (`GRPH`), `KANA`, `CAPS` |
| Other VA keys | `HENKAN` (`XFER`), `KETTEI` (`NFER`), `PC`, `ZENKAKU` |

#### State and capture commands

`reset` runs the same full machine reset as the frontend Reset menu at the
next frame boundary, releasing scripted keys first. It is not a guest warm
bootstrap, and does not reset the script's frame count.

`save-state ID` writes `ID.state` under the debug output directory using the
same audio boundary and serializer as the GUI. IDs use the capture-ID grammar;
paths and existing destinations are rejected (`M142_DEBUG_STATE_ID`,
`M142_DEBUG_STATE_EXISTS`). `load-state RESOURCE` loads a declared resource
using the shared state/disk-remapping path. Neither action needs a PC event.
Generated states and private bindings stay outside Git.

`tools/qa/runtime_state_roundtrip.py --selftest` tests the independent content
layer. Its local integration mode accepts explicit `--worker`, `--roms`,
`--kit` (the source-built TVRAM kit), `--evaluated-commit` and a new out-of-tree
`--output-dir`. It checks actual save/load continuation registers, TVRAM/GVRAM,
expansion payload sizes, config/process restart and save-path guards. Clock
samples are retained, but cycle-exact prefetch-queue restoration is not its
contract. SDL dummy results do not establish GUI, presenter or cross-OS
interoperability acceptance. Input paths/hashes and raw output remain local;
this runner must not upload private assets or their identities to hosted CI.

Capture IDs become deterministic filenames under the output directory:
`.registers.tsv`, `.tvram.bin`, `.screen.bmp`, `.gvram.bin`, `.video.tsv`, and
`.trace.log` (for `trace`). `capture ID ITEM...` follows `wait-pc` as before;
items may be `registers`, `tvram`, `screen`, `gvram`, and `video`.
For a frame-based text checkpoint, use `wait-frame N` followed by
`capture-tvram ID`. It writes `ID.tvram.bin` at the frame boundary and
continues the script without waiting for a PC event. `events.tsv`
contains event and final counter rows. Its capture bitmask assigns `video`
value 16 (bit 4; other bits are unchanged). `key-down`, `key-up` and automatic
`key-release` rows record the canonical key ID and decimal guest make code.
The logs contain neutral IDs rather than
resource paths. Keep scripts, media, ROMs, and generated captures outside Git.
For repeatable local runs, `tools/m74-diagnostics/run_debug_case.sh` accepts one
neutral case ID and resolves the worker, script directory, output root, model,
and optional ROM directory from `VAEG_M74_*` environment variables.

#### Video capture format: `vaeg-video-v1`

`ID.video.tsv` describes current emulator state at the pre-instruction PC
stop, before any requested screen redraw. It has one `key<TAB>value<LF>`
row per field, beginning with `schema<TAB>vaeg-video-v1`. Indices are decimal.
Raw byte, word and address values are lowercase hexadecimal with 2, 4 or 8
digits, respectively; decoded modes and booleans are decimal (`0`/`1` for
booleans). No values are inferred from pixels.

| Fields | Meaning |
| --- | --- |
| `model_va` | Applied VA board model (1 = PC-88VA, 2 = PC-88VA2). For compatibility modes this is the underlying VA board model. |
| `crtmode`, `hsync_mode`, `hsync15khz` | Reset-latched CRT selection (0 = 15 kHz, 1 = 24 kHz), effective sync (0 = 15.98 kHz, 1 = 15.73 kHz, 2 = 24.8 kHz), and whether the effective sync is in the 15 kHz family. |
| `grmode`, `grres`, `colcomp`, `rgbcomp` | Display/output enables and scan mode, graphics resolution and pixel format, and palette/direct-colour layer priority selectors. |
| `mskmode`, `mskleft`, `mskrit`, `msktop`, `mskbot` | Window mask mode and raw bounds. |
| `palmode`, `palette_mode`, `palette.0` … `palette.31`, `blinkcnt` | Raw palette mode/blink controls, effective mode (0–3), internal colour words after palette component expansion (G6:R5:B5, not RGB565), and blink phase counter. |
| `dropcol`, `pagemsk`, `xpar_g0`, `xpar_g1`, `xpar_txtspr` | Backdrop colour, plane mask and text/sprite split, and transparency masks. |
| `fb.0.*` … `fb.3.*` | Framebuffers 0, 2, 3 form the G0 chain; framebuffer 1 is G1. Fields: framebuffer start `fsa`, pitch `fbw`, vertical wrap limit `fbl`, dot address `dot`, X/Y offsets `ofx`/`ofy`, display start `dsa`, sub-screen height `dsh` and position `dsp`. These are native framebuffer units; byte/plane interpretation is mode-dependent. |
| `tsp.dspon`, `tsp.spron`, `tsp.texttable`, `tsp.sprtable`, `tsp.lineheight` | TSP text and sprite enables, text and sprite table offsets from TVRAM, and rasters per text row. |
| `txtmode8`, `txtmode`, `tsp.syncparam.0` … `tsp.syncparam.13` | Text controls and TSP SYNC parameters used for display geometry. |
| `layer.0.enabled` … `layer.3.enabled`, `monitor_digital` | Emulator layer switches (text, sprite, G0, G1) and digital monitor output selection. |
| `mode_88`, `pc8001`, `n80.model`, `n80.color`, `n80.port33`, `n80.video.0`, `n80.video.1` | Compatibility compositor selectors, including the PC-8001 branch. |
| `hfplus.active`, `vab.active` | Whether the corresponding display override is active; board VRAM is not included. |

The file is a register/control snapshot, not a save state: raster buffers,
VRAM bytes and output pixels are separate from this schema.

`--screen-dump PATH` or `VAEG_SCREEN_DUMP=PATH` captures the final SDL
render-target image after scaling, viewport, and display effects have been
rendered (BMP by default, or PNG when the path ends in `.png`).
`--screen-tvram-dump PATH` or
`VAEG_SCREEN_TVRAM_DUMP=PATH` retains the raw `VAEGSCN1` TVRAM diagnostic used
by the QA decoder. If no capture option is supplied, the normal default
window, scaling, and effect settings are unchanged.

`--screenshot FRAME:PATH` captures the rendered screen immediately after the
absolute completed guest frame `FRAME` and continues execution. The option is
repeatable, supports `.bmp` and `.png` paths (case-insensitive), and exits
normally after the highest requested frame has been captured. Requests for the
same frame are written without running another guest frame between them. Frame
numbers are guest frames, not host display frames or wall-clock times. For
example:

```sh
./vaeg \
  --model va2 \
  --roms ./roms \
  --fdd1 demo.d88 \
  --screenshot 1800:docs/images/demo.png
```

Multiple documentation images can be captured in one run:

```sh
./vaeg \
  --model va2 \
  --roms ./roms \
  --fdd1 demo.d88 \
  --screenshot 600:docs/images/boot.png \
  --screenshot 1200:docs/images/title.png \
  --screenshot 1800:docs/images/demo.png
```

`--model va` selects `88VA1` and its unsuffixed ROM set. `--model va2` selects
the `88VA2` compatibility model and its `*_va2.rom` set. The effective model
and FM hardware must be compatible, so `--model va2 --fmsound opn` is an
explicit startup error. A changed model otherwise uses the same default-sound
policy as the GUI.

`--no-bms` starts the machine without an I/O bank memory board even when the
selected configuration enables BMS. The override applies at startup and on
subsequent resets. The stored BMS setting can still be edited and saved
independently. Loading a saved state restores the device state from that
state as usual.

Named FDD options accept existing direct image files. SASI options go further
than a file-existence check: the image is opened and accepted only when its
recognized geometry is usable through the SASI interface and the declared
sector data is present. Use `none` to make a named drive empty for the session.
An invalid media path or removed positional argument fails before SDL machine
initialization.

`--hostfat-dir` enables the read-only HOSTFAT drive for PC-Engine. Before the
machine starts, vaeg copies the selected directory into an immutable FAT12
snapshot. The M55 geometry uses 1024-byte sectors and 16 KiB clusters: its
DOS-visible size is 63.830078125 MiB and up to 63.71875 MiB of cluster payload is
allocatable before directory and per-file rounding. Valid unique ASCII 8.3
names are retained (and folded to uppercase); longer, spaced, or Unicode UTF-8
names receive deterministic 8.3 aliases. Invalid UTF-8, links/reparse points
that escape the selected root, special files, excessive depth/count, and
content that does not fit are rejected rather than omitted. On Windows, the
selected root and contained links/reparse points are canonicalized when they
remain inside the selected root.

Unpatched PC-Engine reports HOSTFAT free space as if every free FAT entry were
2 KiB, so `DIR` shows approximately 8 MiB even though 16 KiB cluster reads are
used. This is a display limitation, not the readable snapshot limit: the G55
integration check copied byte-identical data from beyond 60 MiB. PC-88VA
40 MB SASI disks use a separate built-in storage path and likewise demonstrate
16 KiB FAT12 clusters; 32 KiB clusters are not accepted by this CONFIG.SYS
driver path.

HOSTFAT can also be enabled persistently under 模擬 -> 詳細設定 -> HOSTFAT…. Selecting
a folder and pressing OK builds the replacement snapshot on a worker thread,
leaves the current mounted image unchanged during the build, then atomically
commits it and resets the guest. Disable HOSTFAT to unmount and reset. Host
changes are intentionally invisible until this explicit rebuild. A save state
records the SHA-256 identity of the mounted image; loading with a missing or
different mounted snapshot fails transactionally before live machine state is
changed. Build and install the matching `HOSTFAT.SYS` as described in
[`tools/pc88va/hostfat/README.md`](../tools/pc88va/hostfat/README.md).

All setting and media options are session-only. They are applied after
`vaeg.cfg` is loaded and restored before its normal shutdown save as long as
the active value still matches the CLI-applied value. A setting changed
through the GUI during the run can therefore persist. A pre-existing managed
archive image remains protected from pruning while a CLI FDD override is
active.

`--pacelog` prints pacing counters once per second for jitter diagnosis.

Disk images may also be dragged onto the SDL window. One drop operation is
sorted by case-insensitive basename: the first image mounts as FDD1, the
second as FDD2, and later images are reported as ignored, except the other
disks of a mounted archive, which stay available (M196, below). Dropped
images go by content (M196): a 2TD-format image (media type 50h, also one
named `.d88`), and a `.2td` that no FDD takes, go to 2TD1 and 2TD2 in name
order, in the same drop as FDD images go to FDD1/FDD2. A 2TD image is
inserted only into a drive that 模擬 > 詳細設定 > 2TD ドライブ数 configures (a
configured drive not yet attached takes it at the next reset); otherwise the
status says to set the drive count. `.2td`, `.2td.xz` and archives holding
them are accepted. Supported direct
extensions are `.d88`, `.88d`, `.d98`, `.98d`, `.fdi`, `.xdf`, `.hdm`,
`.dup`, `.2hd`, `.tfd`, and `.img`.
FDD > 開く lists `.d88.xz` and `.88d.xz` alongside D88/88D and ZIP/7z/LZH
in its default file-type filter (case-insensitive). The same inputs can be
mounted by dropping them on the window.

A supported single disk image compressed as `.d88.xz` (or another supported
image suffix followed by `.xz`) is also accepted and extracted to bounded
managed storage. ZIP, 7z, and LZH drops
extract only supported images to bounded managed storage under the platform
user-state directory when LibArchive support is built. Archive mounts are saved in `FDD1FILE` and
`FDD2FILE`, so they remain valid through reset and application restart.
Unreferenced managed images are removed after eject or replacement; an
archive with an image still mounted in either FDD or 2TD drive is retained
with all its extracted images.

Archives of several disks (M196): when an archive holds more disk images
than go into the drives (for example `DISKA.d88`, `DISKB.d88` and
`DISKC.d88`), FDD1 ディスク and FDD2 ディスク list every image of the archive in
that drive (and of the archive in the other drive), in the same
basename order, and put the chosen one into the drive; a multi-image D88
in the archive is listed once per disk. The FDD menu shows the position
as `[アーカイブ 3/3]`. The chosen image is kept over a reset and an
application restart (`FDD1FILE`/`FDD2FILE` name the extracted image), and
最近の起動 records its file name with the archive, so a recent boot extracts
the archive again and puts that image back. When 2TD drives are configured,
最近の起動 also records 2TD1/2TD2 (the archive and its chosen image, or the
image) and puts them back; a record from before M196 leaves the 2TD drives
as they are.

When a mounted image came from a ZIP, 7z, LZH, or single-image XZ stream, FDD1/FDD2 Open
starts in the directory that contained the source archive instead of exposing
the managed extraction directory. This association is kept per drive and is
restored with persistent managed mounts after an application restart.

FDD -> 新しい FDD/2TD イメージ creates formatted MS-DOS 2HD and 2DD (640 KB) images, and
unformatted D88 images (all sectors present, filled with E5h) of 2DD
720 KB, 2D 320 KB (N88-BASIC layout) and 2D 360 KB. Its 2TD… item creates a
blank 2TD image for the guest's FORMAT (M174; see
[../docs/modernization/2td.md](../docs/modernization/2td.md)).

The FDD Open and New FDD dialogs provide a Windows host-drive selector
above `Target Dir`; the HDD Open, New SASI, and New SCSI dialogs provide the
same selector. It lists available `C:`, `D:`, and other host drives, changes
the browser to that drive's root, and updates the New-image default filename
there. Linux and macOS retain their normal filesystem-root navigation.

FDD1/FDD2 Open also accepts ZIP, 7z, and LZH when LibArchive support is built.
The FDD and tape file lists show the usual types by default (FDD: `.d88`,
`.88d`, `.zip`, `.7z`, `.lzh`; tape: `.cmt`, `.t88`, `.zip`, `.7z`,
`.lzh`); the file-type list below the path switches to All files (`*.*`).
The SASI-1/SASI-2 Open list likewise shows `.hdi` images by default, with
the same All files choice; SCSI Open lists every file.
Opening an archive from FDD1 mounts the first two basename-sorted images as
FDD1/FDD2. Opening from FDD2 mounts the second image (the first of a
single-image archive) as FDD2 and leaves FDD1 unchanged. The same extraction
limits, traversal/link rejection, persistent managed storage and reporting
used by drag and drop apply to menu-selected archives; the archive's other
images are offered in FDD1/FDD2 ディスク (M196).

2TD1/2TD2 開く (M196) also opens ZIP, 7z and LZH archives and an
xz-compressed `.2td.xz` or `.d88.xz`, in LibArchive-enabled builds: the
archive's `.2td` and `.d88` images are extracted to the same managed
storage, the first by basename goes into the drive, and 2TD1/2TD2 ディスク
lists all of them. `TD2FILE0`/`TD2FILE1` keep the extracted image, and
2TD1/2TD2 履歴 records the archive.

The `linux-release`, MinGW, and macOS release presets link the pinned archive
stack statically. Linux development builds use a system LibArchive when one is
available and otherwise report archive loading as unavailable.

The FDD menu can also create an empty FAT12 data disk as Japanese MS-DOS 2HD
(1.232 MB) or 2DD (640 KB). D88 preserves track and sector metadata; IMG is a
headerless raw sector image that can be accessed directly with tools such as
`mdir -i disk.img ::` and `mcopy -i disk.img`. The filename is editable,
existing files are never replaced, and the result can be mounted immediately
as FDD1 or FDD2. The generated image is formatted but does not contain MS-DOS
system files and is not bootable. 2D creation remains deferred pending a
separate compatibility audit.

Headless smoke check:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/linux-debug/sdl2/vaeg --smoke
```

`--smoke` initializes video, audio, and the PC-98 core, runs a short fixed
frame loop, then exits with status 0 when initialization succeeds.

Normal startup displays the historical 320x200 VAEG graphic from
`assets/vaeg.bmp` for at least 1.5 seconds while continuing to process SDL
events. CMake embeds the graphic in the executable; it is not a runtime file.
ROM-less `--smoke` and `--selftest` runs skip the graphic and delay. There is
no alternate-image fallback.

CMake also embeds the byte-identical historical VAEG icon from
`assets/vaeg.ico`. The frontend decodes the embedded ICO and supplies it to
SDL as the window icon on every platform. Windows builds additionally compile
it as a native executable resource. No adjacent icon file is required.

## SASI HDD Images

SASI HDD images are configured through `vaeg.cfg`:

```ini
HDD1FILE=/path/to/disk.hdi
HDD2FILE=
```

The SDL2 GUI also exposes HDD -> 新しい SASI イメージ… plus SASI-1/SASI-2
Open and Remove, and SCSI ID 0 through SCSI ID 6 Open and Remove. New SASI
image creates HDI images using the existing 5/10/15/20/30/40 MB SASI
geometry table and refuses to overwrite an existing file. Its default name is
`new-sasi-hdd.hdd`. HDD -> 新しい SCSI イメージ… creates VHD-format images in
5/10/20/40/80/160 MB sizes and can assign the new image to SCSI ID 0 through
SCSI ID 6. The default names are `new-scsi-hdd_id0.hdi` through
`new-scsi-hdd_id6.hdi`; both `.hdi` and `.hdd` names are accepted for the
corresponding VHD image. New SASI is listed above New SCSI. SCSI mounting
updates `SCSIHDD0` through `SCSIHDD6`; bootable PC-Engine support-disk
assembly remains a separate documented flow.
The same SCSI images can be attached without opening the GUI, for example
with `--scsi0 disk.hdi --scsi1 none --scsi2 none --scsi3 none` and
`--scsi4 none --scsi5 none --scsi6 none`. The command line validates the VHD geometry before starting the guest and applies the
paths to the same `SCSIHDD0` through `SCSIHDD6` configuration entries.
After changing a SASI or SCSI image, reset the guest so the existing
SxSI/SASI/SCSI open and bind path is rebuilt. IDE GUI mounting is not
implemented.

For disposable guest-level storage checks, the M75 harness retains a
same-run screen and trace pair. The existing SASI/HOSTFAT smoke and HOSTFAT
read-only file-I/O checks are:

```sh
python3 tools/qa/m75_storage_regression.py --guest-io \
  --worker build/linux-debug/sdl2/vaeg \
  --support-d88 /path/to/pcengine-support-hostfat.d88 \
  --roms /path/to/roms --hostfat-drive D --exit-ms 40000
```

The SASI lifecycle check uses the actual `HDFORM.COM` from the supplied
PC-Engine 1.1 D88. It copies that D88 to the output directory, runs
`HDFORM C:`, then boots separate guest processes to create a file, close and
reopen the SASI image for byte-exact readback to A:, and delete the file. It
also confirms the 40MB SASI image and the positive free-space screen result:

```sh
python3 tools/qa/m75_storage_regression.py --sasi-format \
  --worker build/linux-debug/sdl2/vaeg \
  --support-d88 /path/to/pcengine-support-hostfat.d88 \
  --sasi-source "/path/to/PC-Engine 1.1.d88" \
  --roms /path/to/roms --output-dir /tmp/m75-sasi-format
```

The SCSI G75 check creates a disposable blank 40MiB VHD through the native
image-creation path, runs SCFORM, then performs separate guest boots for
create, close/reopen readback, and delete:

```sh
python3 tools/qa/m75_storage_regression.py --g75-scsi \
  --worker build/linux-debug/sdl2/vaeg \
  --support-d88 /path/to/pcengine-support-hostfat.d88 \
  --roms /path/to/roms --output-dir /tmp/m75-g75-scsi
```

The two-target regression uses a disposable D88 whose `CONFIG.SYS` contains
both `SCHD.SYS -I0` and `SCHD.SYS -I1`. It formats both targets, then tests
create, close/reopen readback, and delete on C: (SCSI ID 0) and D: (SCSI ID 1):

```sh
python3 tools/qa/m75_storage_regression.py --g75-scsi-two \
  --worker build/linux-debug/sdl2/vaeg \
  --support-d88 /path/to/pcengine-support-hostfat.d88 \
  --roms /path/to/roms --output-dir /tmp/m75-g75-scsi-two
```

Use `--full-g75` with `--sasi-source` to run SASI HDFORM, the one-disk SCSI
flow, and the two-target SCSI flow. The support D88, ROM directory, and
source D88 are never modified. For SCSI, the script compares read-back file
bytes with the source `SCFORM.COM`, validates both FAT copies and positive
free clusters, and checks that deleted files are absent from both guest
screens and backing images.

The support D88 must contain `HOSTFAT.SYS` in `CONFIG.SYS` for `--guest-io`;
the SCSI flow does not require HOSTFAT to be mounted. The script creates all
headless input files, validates screen/trace identity and process-exit
termination, and stores disposable captures under `--output-dir`.

The storage script divides the checks as follows:

| Automated by `m75_storage_regression.py` | Remains a human/environment gate |
|---|---|
| SASI HDFORM, create/readback/delete, and positive free-space screen | Supplying the owned ROM set and correct source/support D88 |
| SCSI blank 40MiB VHD creation, SCFORM initialization, FAT validation | Reviewing screen/trace captures when accepting a release |
| One-disk SCSI file creation and `G75TEST.COM` root/FAT verification | GUI Configure / Rebuild + reset interaction |
| Two-target SCSI ID 0/1 formatting and file-operation verification | Non-SCSI disk regression gates |
| Separate-process close/reopen readback and host byte comparison | Real hardware comparison |
| Separate-process delete and backing-image absence check | Manual hardware multi-disk comparison |
| HOSTFAT `TYPE` success and read-only `DEL` rejection | None of the disposable guest steps is a substitute for release review |

### Storage harness operation and artifacts

The harness is `tools/qa/m75_storage_regression.py`. It accepts exactly one
storage mode per invocation. `--selftest` is fixture-only and does not boot
the emulator. The guest modes require a worker executable, the support D88,
and a ROM directory; SASI modes additionally require a source D88 containing
`HDFORM.COM`.

Each guest step is run by `tools/qa/m75_scsi_harness.py` with a generated
headless-input script. The harness checks a zero worker exit, a `process-exit`
termination, and a matching run ID in the screen and trace pair. With
`--output-dir OUT`, the disposable evidence is arranged as follows:

```text
OUT/
  sasi-format/
    boot.d88  sasi.hdi
    guest/    format screen/trace/input
    create/   create screen/trace/input
    readback/ readback screen/trace/input
    delete/   delete screen/trace/input
  g75-scsi/          one-target SCSI lifecycle
  g75-scsi-two/      SCSI ID 0 and ID 1 lifecycle
```

`screen.bin` is the decoded text-plane capture, `trace.log` is the
same-run emulator trace, and `headless-input.txt` records the exact DOS
commands and waits. The JSON result on standard output includes the
per-step screen/trace digests, image digests, and byte-comparison result.
The output directory is disposable; the source D88, support D88, and ROM
files are read-only inputs.

Typical verification order is:

```sh
python3 tools/qa/m75_storage_regression.py --selftest
python3 tools/qa/test_m75_storage_regression.py -v
python3 tools/qa/m75_storage_regression.py --full-g75 \
  --worker build/linux-debug/sdl2/vaeg \
  --support-d88 /path/to/pcengine-support-hostfat.d88 \
  --sasi-source "/path/to/PC-Engine 1.1.d88" \
  --roms /path/to/roms --output-dir /tmp/m75-full-g75
```

Use `--sasi-format`, `--g75-scsi`, or `--g75-scsi-two` to rerun only one
media family. Use `--guest-io` separately for HOSTFAT `TYPE` success and
read-only delete rejection; it is intentionally not part of `--full-g75`.

## M75 Human Gate: guest storage

The automated harness is evidence for the disposable path. The M75 human
gate confirms the same operations through the normal PC-Engine frontend and
keyboard path. Run this gate with disposable copies of every D88 and disk
image; never use the source support D88 as the writable test disk.

### Preparation

1. Use the MinGW executable produced by the cross build:
   `build/mingw-cross/sdl2/vaeg.exe` relative to the checkout.
2. Prepare a support D88 containing `PCPLUS.SYS` and `SCHD.SYS`. For the
   two-target check, `CONFIG.SYS` must load both `SCHD.SYS -I0` and
   `SCHD.SYS -I1`. Keep `HOSTFAT.SYS` present when testing HOSTFAT.
3. Create disposable blank SASI and SCSI images with the GUI, or copy the
   images created by the automation into a temporary test directory.
4. Record the executable, D88/image copies, model, and configuration before
   booting. A failed test must leave the source media untouched.

### Guest storage sequence

Perform the following sequence and record the final screen after each
reset or process restart:

| Area | Operation | Pass condition |
|---|---|---|
| SASI | Run `HDFORM C:` and confirm the format | Format completes and reports positive free capacity |
| SASI | `COPY A:\HDFORM.COM C:\G75SASI.COM` | The file is listed with size 6706 bytes |
| SASI | Reset/reopen, then `COPY C:\G75SASI.COM A:\G75SASB.COM` | The A: copy is byte-identical to `HDFORM.COM` |
| SASI | `DEL C:\G75SASI.COM`, then `DIR C:` | The file is absent and free capacity increases |
| SCSI ID 0 | Format C:, create/read back/delete one file | Create, byte-identical readback, delete, and persistence succeed |
| SCSI ID 1 | Format D:, create/read back/delete one file | The second target is visible and has the same successful lifecycle |
| HOSTFAT | `TYPE D:\REGRESS.TXT` | The expected text is displayed |
| HOSTFAT | `DEL D:\REGRESS.TXT` | Delete is rejected for the read-only snapshot |

For SCSI, use `C:` for target ID 0 and `D:` for target ID 1. After creating
each file, close/reopen or reset before the readback step. Compare the
readback on the A: disk with the original source file on the host. Repeat
the final `DIR` after deletion and confirm that no stale directory entry is
shown.

### GUI reset and non-SCSI checks

Also verify the frontend path used by normal users:

- Configure a valid HOSTFAT directory and press `Rebuild + reset on OK`.
  The guest resets and the new directory is visible after reboot.
- Configure an invalid or unsupported directory. The operation reports a
  red error beside the rebuild control or in the visible status area, and
  the emulator remains restartable without deleting `vaeg.cfg` manually.
- Boot the existing non-SCSI disk path, run its normal format/read/write or
  simple file operation, and confirm that its image is unchanged by the
  SCSI/SASI tests.
- Boot the bundled VA demo and perform the standard simple OS operation
  required by the project human gate.

The human gate passes only when every row succeeds, both SCSI target IDs
remain usable after reset, and no source D88/image or configuration recovery
is required. Attach the final screen or a short recording, the tested
binary/configuration identity, and any failing image copy to the review.


## ROM Placement

ROMs are not included and must be extracted from hardware you own. Place the
selected set beside the executable:

| Model | Model ROM files |
|---|---|
| VA | `vadic.rom`, `vafont.rom`, `varom00.rom`, `varom08.rom`, `varom1.rom` |
| VA2/VA3 | `vadic_va2.rom`, `vafont_va2.rom`, `varom00_va2.rom`, `varom08_va2.rom`, `varom1_va2.rom` |

The VA2/VA3 names follow MAME's `pc88va2` `ROM_START` declaration in
[`src/mame/nec/pc88va.cpp`](https://github.com/mamedev/mame/blob/master/src/mame/nec/pc88va.cpp).
VA2/VA3 does not fall back to the unsuffixed VA files. Both models also use
`vasubsys.rom` as an extra: unlike MAME's currently unconnected FDD subsystem
ROM entry, vaeg executes the Z80 FDD subsystem.

After resolving a complete set, the frontend compares each file's size,
CRC32, and SHA-1 with MAME's `pc88va` or `pc88va2` declaration. The extra
`vasubsys.rom` uses the CRC32/SHA-1 from MAME's disabled FDD subsystem
declaration. A mismatch logs a warning with expected and actual values but
does not stop the emulator.

The active frontend resolves ROMs in this order:

1. the executable directory, using the filename set selected by model;
2. the current working directory, for development.

If neither complete set exists, the executable directory remains the expected
root and the frontend reports the selected model and first missing ROM. The
old `biospath` INI key is ignored by SDL2 and is no longer written.
`np2cfg.biospath` remains the shared core loader path but is derived at
runtime.

Use `模擬 -> 起動 -> PC-88VA` for `pc_model=88VA1` and unsuffixed files.
Use `VA2/VA3` for `pc_model=88VA2` with the optional 8087 disabled, or
`VA2/VA3 + 8087` for the same ROM set with the single optional 8087 enabled.
Changing the selection performs the existing reset flow and retains configured
FDD and SASI media.

On x86 and x86-64 hosts (GCC or Clang builds: Linux, Windows) the 8087's
FPTAN, FPATAN, F2XM1, FYL2X and FYL2XP1 run on the host x87 through inline
assembly (M123): about 50 times faster than the SoftFloat series and within
one ulp of the exact result. The other instructions, the domain checks and
the status flags are unchanged. 模擬 > 詳細設定 > 8087… has the Host x87
checkbox (`NDP8087HostFPU`, on by default; OK applies it without a reset);
off, or on other hosts (macOS arm64), SoftFloat series accurate to a few
ulp are used, so results may differ between hosts in the last bits.

## Configuration

The configuration syntax is unchanged. By default, the SDL2 frontend reads and
writes `vaeg.cfg` in the process current working directory. Relative paths are
resolved from that same directory; there is no executable-directory or user
state-directory fallback.

Use `--cfg path` to select a different configuration file. A missing selected
file starts from built-in defaults and is created when settings are normally
saved. Use `--no-cfg` to disable both configuration reads and writes for the
session. `--cfg` and `--no-cfg` are mutually exclusive.

An absolute command-line path to `vaeg.exe` does not change the working
directory. To use a portable installation's existing config and relative HDD
paths, run `Set-Location 'D:\Emulators\vaeg'` followed by `& .\vaeg.exe`
in PowerShell (substitute the actual installation directory). ROM discovery
can still succeed beside the EXE when the config is absent in the working
directory; seeing a V3 boot with no HDD access is therefore not evidence that
the EXE failed to start. `--cfg` alone does not rebase relative media paths or
select the backup memory beside that config.

Backup memory also defaults to the current working directory and is separated
by boot model: VA uses `vabkupmem.dat`, while VA2/VA3 uses `va2bkupmem.dat`.
Use `--bkupmem path` to override either model default, or `--no-bkupmem` to
disable both backup-memory reads and writes. These two options are mutually
exclusive. No implicit migration or fallback reads old user-state copies.

`Boot_FixedDisk=true` (the default; 模擬 -> 詳細設定 -> HDD から起動)
makes the BIOS setup's 起動ディスク follow the attached media, so a SASI or SCSI
hard disk boots without opening the setup menu with the PC key. At
startup/reset vaeg sets bit 7 of B1FC4h (固定ディスク) when a hard disk is
attached and clears it (フロッピーディスク) otherwise, in a backup-memory record
that carries the BIOS signature, and corrects its checksum. Clearing keeps a
state the hardware can reach: a real machine cannot select the fixed disk
without one, and the original VA otherwise hangs instead of starting
N88-BASIC. A bootable floppy in
drive 1 still boots first. With `false` vaeg does not set the bit, leaving
the BIOS setup's choice while a hard disk is attached; without one the bit
is cleared in either case.

For VA/VA2 models, `Main_RAM` is the installed conventional-RAM capacity.
模擬 -> 詳細設定 -> メインメモリ容量 selects 256, 384, 512, or 640 KB and
whether to synchronize the BIOS backup-memory capacity at startup/reset:

```ini
[NekoProjectII]
Main_RAM=640
Main_RAM_Auto=true
```

Defaults are 640 KB and automatic synchronization ON. Existing valid Main_RAM
values are preserved; a missing Main_RAM_Auto key defaults to ON. Unsupported
capacities produce a warning and use 640 KB. Menu changes are saved immediately
to the active vaeg.cfg (including a --cfg override), but installed RAM and
backup-memory synchronization change together at the next reset. The menu shows
the currently applied capacity. Failed configuration writes leave the previous
file/settings intact and display an error; --no-cfg prevents menu persistence.

With automatic synchronization ON, startup/reset updates only the capacity bits
and their checksum in an existing backup image, preserving other BIOS settings.
A missing or truncated image receives the existing initial BIOS record when ON;
when OFF, it starts cleared without seeding a capacity record. With OFF, the
emulator performs no capacity correction, including the former missing-file
initialization; the guest BIOS remains free to modify backup memory. This allows
intentional discrepancies for diagnostics. No continuous correction runs while
the guest is executing. Normal backup-file saving persists the resulting state;
--no-bkupmem still disables backup-file I/O, not the in-memory synchronization.

Addresses above the applied capacity are unavailable to the guest CPU. BMS/EMS
and MEMswtch do not define or increase installed conventional memory. Automatic
synchronization is an emulator convenience, not a replacement for guest RAM
measurement. Only resetting applies pending changes; save-state loading does
not itself synchronize the backup-memory record.

Obsolete `np2.cfg`, `np2.ini`, and `vaeg.ini` files are not read. Fixed GUI
save-state slots and keyboard sidecars remain in the user state directory.

## Mouse Input

`Device -> Mouse` separates three settings: host pointer capture, the VA
controller-port device, and rapid buttons. Capture uses SDL relative mouse
mode and feeds movement plus active-low left/right buttons through the
existing guest mouse interface. It does not write guest coordinates or BIOS
state directly.

Select `Key -> コントローラポート -> マウス` for VA mouse software;
`ジョイスティック` keeps the original controller-pad path. `Key -> マウスを捕捉`
traps the host pointer only
while the vaeg window has focus and Dear ImGui is not using the mouse. F12
toggles capture when `Key -> F12 の割り当て -> マウス` is selected. The same
menu can route F12 to the guest PC key. Middle
click also toggles capture outside the GUI. Focus loss, reset, state load, and
shutdown release both guest buttons and pending movement.

The settings use the original-compatible `vaeg.cfg` keys:

```ini
Mouse_sw=0
Mouse_VA=0
MS_RAPID=0
```

`Mouse_VA=0` selects joystick and `Mouse_VA=1` selects mouse. Existing
configuration files without these keys remain uncaptured in joystick mode.

## Clipboard Copy and Paste

`編集 -> 画面の文字をコピー` copies the visible logical TVRAM text to the host
clipboard. Cmd+C is supported on macOS; Ctrl+Shift+C is supported on
Linux/Windows. HCCODE ASCII, half-width kana, and JIS kanji are converted to
UTF-8, with trailing line spaces removed.
Copy uses the rendered 80-/40-column viewport rather than the frame's two
horizontal guard cells, and collapses paired left/right HCCODE kanji cells.

`編集 -> 貼り付け` sends host clipboard text to the guest as paced keyboard
make/break input. The shortcut is Command+V on macOS and Control+V on
Linux/Windows. Printable ASCII and CR/LF line breaks are supported; CRLF is
one Return. Paste waits at least 20 ms between transitions. On the V1/V2
matrix (except PC-8001), paste also waits for the previous matrix transition
and any queued keys to finish before sending the next event. The same scan
and frame limits as for US symbols apply. Typing during paste can interleave
characters or pick up a temporary Shift; let the paste finish first.
Unsupported control characters and non-ASCII UTF-8 code points are skipped
and counted in the Edit menu.

The queue finishes an in-flight key release, then pauses while Dear ImGui
captures keyboard/text input or a modal is open. Reset, state load, focus
loss, quit, and 貼り付けの取り消し stop the queue and release synthetic
keys. Paste does not access guest memory or text buffers. Japanese/IME paste
and guest-to-host copy is provided by 画面の文字をコピー.

## Display

The SDL2 window is resizable and keeps the guest framebuffer fixed at
640x400 RGB565. 画面 -> 拡大方法 selects 等倍, 合わせる, 合わせる (8 ドット単位), 整数倍, or
引き伸ばし. 縦横比の補正 is independent of scaling. ウィンドウサイズ 等倍/2倍/3倍/4倍
are presets, and 任意… accepts a logical width and height. High-DPI
drawable dimensions are calculated separately and are never saved as logical
window size.

画面 -> エフェクト selects 加工なし, 線形補間, 走査線, or CRT 簡易. Scanline
and CRT Lite are procedural SDL_Renderer overlays aligned to the 400-line
guest raster. CRT Lite adds a restrained RGB pattern and edge darkening. No
MAME renderer code, shader, LUT, mask texture, or artwork is used.

Screen provides immediate Windowed and Exclusive fullscreen choices. Exclusive
fullscreen uses the current desktop resolution on the saved monitor, so no
separate Apply step or resolution setup is required. Failed transitions roll
back to Windowed. The backend retains the legacy `fscrn_cx`, `fscrn_cy`, and
hexadecimal `fscrnmod` fields, but detailed monitor/mode selection and
Borderless desktop are not exposed in the current GUI.

`画面 -> スクリーンショットを保存` writes the most recent 640x400 guest frame as a
PNG into `screenshots/` next to the executable; it never contains the host GUI
menu or overlays. Names include the local time, the SDL tick count, and a
collision suffix, so existing captures are never overwritten. `PrintScreen`
invokes the same host action and is no longer sent to the guest COPY key.
`Key -> F12 の割り当て` can also assign the same action to F12;
existing F12 selections remain unchanged.

## Execution Speed And Pacing

The VA base clock stays at 3.9936 MHz; `模擬 -> CPU クロック` (M110) sets
the V30's execution capacity at once, and `模擬 -> 詳細設定 -> SGP 速度…` the SGP's. CPU x2 is the
standard 7.9872 MHz setting for VA, VA2, and VA3. CPU x1-x32 changes only the
amount of V30 work available per unit of machine time. Unlike the CPU, the
SGP model-default clock differs by model.

SGP speed has three modes:

- `Model default`: 3.9936 MHz for VA and 7.9872 MHz for VA2/VA3,
  independent of CPU;
- `Follow CPU`: scales Model default by `clk_mult / 2`;
- `Custom`: scales Model default by an integer x1-x16.

These nominal clocks correspond to the 4 MHz and 8 MHz model clocks recorded
in [Inside PC-88VA Wiki section 4.4.6](http://www.pc88.gr.jp/inside88va/wiki/index.php?%A5%B0%A5%E9%A5%D5%A5%A3%A5%C3%A5%AF).
The GUI displays both the relative scale and effective clock. SGP changes
reset the guest through the media-preserving reset path; CPU-clock
choices apply without a reset. The settings
are stored as:

```ini
clk_base=3993600
clk_mult=2
sgp_mode=0
sgp_mult=1
```

CPU or SGP scaling does not change VBlank/TSP timing, sound pitch and timers,
FDD timing, RTC, or normal one-to-one host pacing. The `模擬` menu's 実行速度
slider paces guest frames at 10-400 % of real time in 10 % steps
(`s_speed`); its right end is No Wait (`s_NOWAIT`), which removes host
waiting. Sound follows the guest, so it breaks up below 100 % and above
it (the BEEP worst, as it is built from CPU-timed on/off events). To slow
only the program, use `CPU クロック` below it (its 任意 speed is `CPU_Speed`, 10-100 %
in 5 % steps): every instruction cycle costs 100 / speed machine clocks, in
V3 (on top of the multiplier) and in the V1/V2 compatible mode,
while frames, timers, FM, BEEP and disk timing keep real time.
`情報 -> 前面パネル (ランプ)` (`FrontPanelMode`: 1 on, the default; 0
off) shows a slim bar of lamps below the screen in a window (14 rows per 640
dots): FDD1 and FDD2 light for 120 ms after each sector access, red for
2D/2DD media and green for 2HD. The second row has the access lamps of the
attached 2TD drives (2TD1, 2TD2, under FDD1 and FDD2) and SASI1/SASI2. V1/V2/V3 use the shared effective mode;
N-family ROM selection leaves all three off even if the backend latch says V2.
KANA and CAPS (amber, at the right end of the bar) show the guest's lock state: in V3 the BIOS shift-state
byte 0040:06B0h, in V1/V2 the locked key in the PC-8801 key matrix (port 08h
bit 5, port 0Ah bit 7).
The bar takes its own rows below the guest picture: turning it on or off
adds or removes them from the current window, and the saved window size
excludes them. It is not shown in full screen or under a headless video
driver; with the native CRT presenter it
is drawn through the GUI overlay.
`画面 -> フレームスキップ` selects 自動, 全フレーム, 1/2, 1/3, or
1/4 presentation without changing guest time. Holding the configured
`Fast forward` keyboard action (F11 by default) temporarily uses No Wait and
draw skip 16; releasing it, losing focus, resetting, loading a state, or
quitting clears the temporary mode. The active host action is not sent to the
guest, and the saved No Wait/frame-skip/CPU/SGP values are not overwritten.
Key -> F12 の割り当て can select `最大速度` (No Wait) as an
alternative hold-to-fast-forward shortcut; in that mode F12 uses the same
temporary path and is not sent to the guest. It can also select `一時停止`
(M110, `F12_bind=8`), which pauses and resumes; the menu bar has no Pause
button, and a paused machine shows 一時停止中 with a 再開 button.

`情報 -> 機種・動作情報` (`MachineStatus`, default 1, including an old config
without that key) independently shows/hides the bottom information bar. It is
separate from the moved lamp toggle and works in windowed/fullscreen SDL and
native-presenter paths; headless runs reserve neither bar. Windowed toggles add
or remove their own rows without resizing the guest picture. Narrow windows
progressively omit equivalent MHz, SGP/FRAME and machine/mode text before
nominal CPU and draw FPS; hovering reveals the complete line and details.

`情報 -> FPS を表示`, `CPU クロックを表示`, `SGP クロックを表示`, and `フレームを表示`
independently control that bar's fields, not window-title suffixes. A new config
shows CPU/SGP/FPS, not FRAME; existing `DspClock` choices are preserved. For
example: `PC-88VA2 | V2S | CPU 4MHz | SGP 8MHz | 60.0FPS`. Formal extra-machine
names replace backend VA/VA2 names; SGP is shown only for the PC-88VA family.
CPU/SGP MHz are configured nominal clocks, rounded for the short line and
independent of host pacing/No Wait. The tooltip gives exact MHz, base,
multiplier, CPU speed %, CPU domain and measured draw/guest-frame FPS.
M143 adds a separate measured guest-time/host-time ratio. While F11 is held or
No Wait is enabled, the bar shows `▶▶ 8.0倍` and, when space permits,
`CPU 8MHz → 約63.9MHz相当` (illustrative values, not a benchmark). The estimate
is nominal CPU Hz multiplied by guest-time speed, not instruction throughput
or a changed CPU/device clock. Guest time comes from `pccore_guest_clock()`
and `pccore.realclock`; neither a fixed 60Hz frame rate nor draw FPS is used.
The one-second measurement window restarts on reset/load, pause/resume,
clock/mode/pacing transitions, clock regression or host gaps over ten seconds.
Until a new window completes, speed is `計測中`; pause is explicitly labeled.
F11's existing one-in-16 draw policy is unchanged. The tooltip distinguishes
its requested draw-skip from automatic skipping and actual measured draws
(recording can independently require every frame).
Regular FPS measures completed guest draws per host second; FRAME is the
cumulative draw count since reset, not the number of host presents. Neither
changes guest timing. The title keeps the application name and optional FDD
information, without duplicating clocks/FPS/FRAME. N-ROM selection is detected
at runtime, not from `BootMode` or ROM banners; ambiguous mkII/SR BASIC subtypes
are explicitly `N/N80` or `N/N80/N80SR`, not falsely asserted as N80/N80SR. `情報 -> テキストを表示`, `スプライトを表示`,
`グラフィック 0 を表示`, and `グラフィック 1 を表示` independently enable the four VA composition
layers; graphics 0 and graphics 1 are the VA's two graphics planes. These layer
switches are frontend display filters and do not modify guest VRAM or video
registers. `情報 -> ビデオ情報を表示` reports the logical graphics
state (`ON`/`OFF`, logical size, and bpp). `情報 -> FB 情報を表示`
lists all four VA framebuffer descriptors vertically (`FB0` through `FB3`).
Each active descriptor is split into `source` (virtual source geometry), `view`
(visible sub-screen geometry), and `DSA` (display source address); unavailable
descriptors are shown as `OFF`. `情報 -> About` opens the version and runtime
information dialog.

## OPN/OPNA FM Backend

The Sound menu exposes `FM sound backend -> NP2` and
`FM sound backend -> ymfm`.
The selection is saved in the selected `vaeg.cfg` as:

```ini
opn_backend=ymfm
ymfm_fidelity=minimum
```

`ymfm` is the default and selects the BSD-3-Clause ymfm YM2203/YM2608 FM
operator implementation. Select `np2` for the established NP2 sound behavior.
The backend change performs the normal GUI reset so the selected synthesizer
starts from a fully replayed board state; mounted FDD/SASI paths are retained.
Timer/IRQ, SSG, ADPCM, rhythm, board I/O, and final mixing remain on the NP2
path in this stage. Missing or unknown configuration values fall back to `ymfm`.

This backend choice is independent of emulated sound hardware. The Sound
menu also exposes `FM sound OPN/OPNA`: VA defaults to its built-in YM2203/OPN
(`SNDboard=100`) and can select Sound Board II YM2608/OPNA
(`SNDboard=200`). VA2/VA3 defaults to YM2608/OPNA; its OPN-only choice is
not shown. Hardware changes reset the guest and preserve mounted media.

`音 -> ミュート` pauses or resumes host audio output without removing the
selected guest OPN/OPNA hardware. The choice is stored separately as
`sound_enabled`; `SNDboard` always remains a valid hardware value so FM timer
polling software continues to run while output is muted.

The Sound menu also selects the mixed output rate and requested buffer length
for both FM backends. Supported rates are 11.025, 22.05, and 44.1 kHz;
22.05 kHz remains the compatibility default, while the GUI recommends 44.1
kHz for new configurations. Buffer presets are 40, 100, 200, 500, and 1000 ms,
with custom values accepted from 40 through 1000 ms. These persist as
`SampleHz` and `Latencys` and rebuild the SDL audio device through the normal
media-preserving guest reset.

When ymfm is selected, `ymfm_fidelity` can be `minimum`, `medium`, or
`maximum`. It controls ymfm's native YM2203/YM2608 generation rate before box
downsampling; Maximum has the highest CPU cost. Minimum preserves the previous
behavior and is the fallback for missing or unknown values. NP2 has no
equivalent control, so the fidelity menu is disabled for that backend.

## VA Configuration Requirements

For PC-88VA booting, check these keys in the selected configuration:

- `pc_model=88VA1` or `pc_model=88VA2`: non-VA models can halt at V2.
- `SNDboard=100` for VA built-in OPN, or `200` for VA Sound Board II.
- `SNDboard=200` for VA2/VA3 built-in OPNA. Other values can leave sound
  hardware unbound and cause a silent hang in FM-timer waits.
- `clk_base=3993600`; `clk_mult=2` is standard, while x1-x32 selects V30
  execution capacity without changing machine/peripheral time.
- `PacingMs=0` disables extra host pacing. Values from 1 through 1000 defer
  guest frames by that many milliseconds while the frontend continues to poll
  input and render ImGui. This is useful for reading transient boot messages;
  it does not change emulated CPU clock accounting.

The frontend logs prominent warnings for stale VA sound-board or clock
settings. It never rewrites the user's configuration silently.

## Keyboard Mapping

The SDL2 keyboard path is scancode based. The default host layout is
`keyboard_host_layout=jis`; `us` is a US-keytop preset for text entry,
and `custom` stores GUI-edited bindings as SDL scancode names in the
user-state sidecar `keyboard.map`.
`keyboard_custom_map=file:keyboard.map` in the selected configuration
points to that
sidecar.

The Key menu exposes:

- カーソル割り当て: 通常, テンキー 8/4/6/2 (the tenkey overlay), ジョイスティック
  or マウス (`cursor_keys`, M110)
- ホストの配列: JIS, US, カスタム
- かな入力: JIS かな, ローマ字かな
- テンキー代用 (YUI/HJK/NM,.): YUI=789, HJK=456, NM,=123, period=0;
  independent of cursor assignment, off by default, persisted as
  `keyboard_letter_keypad=true` (M127)
- F12 の割り当て
- キーの割り当て…: the full key binding table with capture-next-key

JIS physical maps host scancode position to PC-88VA physical key
position. US keytop maps printable US punctuation keytops/chords to
guest keys or guest Shift chords that produce the intended ASCII symbol.
In V1/V2 (except PC-8001), an ordinary short press stays down for at least
two frames and until its row is read in two distinct frames, at most ten
frames from key-down. This extra wait does not block unrelated presses.
Re-presses, Shift and letters, and synthetic input retain their order.
Shift alone or with arrows needs no extra hold.
US symbols, Roman-Kana and paste share one queue with following keystrokes. A symbol reuses either guest Shift or temporarily
releases and restores the held sides. For 40 frames after a synthetic change
and until pending work finishes, ordinary keys can share scans. Each key waits
for its own row to be read in two different frames before reversing state.
The minimum is three frames (five at 4 MHz, two for ordinary keys catching up
at 4 MHz); each wait times out after 15 frames. Redundant events add no delay.
While busy, host repeats cannot trigger US symbol taps or advance or flush
Roman-Kana input. Initial presses still count. A full 64-event queue forces
only the oldest change through. Sustained symbol-heavy typing at eight or
more characters per second can lag or lose characters. Shift can stick if
the GUI takes the release, and leaving Roman-Kana with a lone `n` pending
does not always commit it.
In US mode, Right Ctrl sends the guest 全角 (ZENKAKU/FULLWIDTH) key and
is not a host Ctrl shortcut modifier; Left Ctrl remains guest CTRL.
Left Alt is GRPH, Right Alt is KANA, and Application is 変換. The existing
F11 fast-forward action takes precedence over the F11 → 決定 guest binding.
The tenkey overlay is a game-oriented mode for tenkeyless keyboards and
is independent of the host layout preset. No Unicode or text-buffer
injection is used. Set `VAEG_KBD_TRACE=1` to log keyboard event routing
and selected guest actions. On Windows GUI builds, the same trace is written
to `vaeg-kbd-trace.log` in the current directory; set
`VAEG_KBD_TRACE_FILE` to choose another path. For example, in PowerShell:

```powershell
$env:VAEG_KBD_TRACE = "1"
$env:VAEG_KBD_TRACE_FILE = "$pwd\kbdtrace.txt"
.\vaeg.exe
Get-Content .\kbdtrace.txt
```

Roman Kana parses A-Z and apostrophe host scancodes and emits the same
guest keyboard make/break sequence as physical keys. It never injects
Unicode, CP932, BIOS buffers, DOS buffers, RAM, or VRAM. When ImGui
captures keyboard or text input, neither raw keys nor Roman Kana output
reach the guest. The menu selects the kana input method only. Enter and
leave guest kana mode with the assigned KANA key (`RightAlt` in US,
`International2` in JIS): one press locks KANA, the next press unlocks it. When the
menu is set to Roman Kana and KANA is locked, A-Z host scancodes feed the
helper and are not sent as direct alphabetic guest keys; when KANA is
unlocked, A-Z is normal guest input.

The PC key defaults to `ScrollLock`. VA2/3 use PC-held reset or power-on
for the BIOS setup path, and some VA popup helpers use PC key chords such
as PC+D. See `docs/modernization/keyboard-mapping.md` for the full
inventory and evidence table.

## Font Manager Stub

Host GUI text is rendered by Dear ImGui using
the build-time embedded `assets/NotoSansJP-Regular.ttf`; it does not use
an external runtime font or `sdl2/fontmng.c`.
The SDL2 `fontmng` stub remains linked because the shared core still
builds `font/fontmake.c`, whose `makepc98bmp()` path references
`fontmng_create()`, `fontmng_get()`, and `fontmng_destroy()`. Removing the
stub leaves those symbols unresolved. The current SDL2 consumers are
therefore `CMakeLists.txt` and the shared `font/fontmake.c` link path.
