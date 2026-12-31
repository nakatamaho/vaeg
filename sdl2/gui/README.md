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
# SDL2 Dear ImGui GUI

The M10 GUI uses Dear ImGui with `imgui_impl_sdl2` and
`imgui_impl_sdlrenderer2`. It renders on the same `SDL_Renderer` that
`scrnmng` uses for the guest `SDL_Texture`.

## Input Routing

`Key -> F12 の割り当て -> 一時停止` makes F12 pause and resume (M110; the
menu bar no longer has a Pause button). Pausing suspends guest CPU
execution, guest timing, and host audio while leaving the GUI responsive; a
一時停止中 window with a 再開 button is shown, and resuming continues
execution without a wall-clock catch-up burst.

The configured `Fast forward` binding is first handled as a frontend-global
hold-to-fast-forward shortcut, so its keyup always clears the transient state
even while ImGui captures input. It defaults to F11 and is configurable in
the Keyboard mapping window. The `Mouse capture` host action is likewise
listed there; it is active when Key -> F12 の割り当て is set to マウス.
The same menu can route F12 to the guest PC key without enabling mouse capture.
It can also route F12 to `最大速度` (No Wait), which uses the same temporary
hold-to-fast-forward path as the configured host action.
All events are then passed to Dear ImGui. Other keyboard events and
SDL_TEXTINPUT reach the guest only when `ImGuiIO::WantCaptureKeyboard` is
false. Mouse events reach guest-side routing only when
`ImGuiIO::WantCaptureMouse` is false. When ImGui wants the keyboard,
mouse, or text input, the guest does not receive that event.

M14 adds a keyboard binding capture mode. While it waits for the next
host scancode, the captured keydown and matching keyup are consumed by
the GUI and never sent to the guest.

Roman-Kana input parses A-Z and apostrophe host scancodes before guest
routing. It emits guest keyboard make/break sequences through
`sdl2/kbdinject.c`; it never injects Unicode text or guest memory bytes.
The menu selects JIS-Kana or Roman-Kana as the kana input method. The
assigned KANA key controls guest kana mode: one press locks KANA, and the
next press unlocks it. Roman-Kana consumes A-Z scancodes only while that
KANA lock mirror is active.

M24 adds `編集 -> 貼り付け`, and a hotfix restores `編集 -> 画面の文字をコピー`.
Clipboard UTF-8 is filtered to printable ASCII and line breaks, converted to
M14 guest key roles, and paced through `kbdinject`. ImGui keyboard/text capture
prevents shortcut paste and pauses an active queue. Reset, state load, focus
loss, and shutdown cancel the queue and release any synthetic key. No Unicode,
IME text, or guest memory injection is used; 画面の文字をコピー handles guest-to-host text.

M26 routes mouse events only while SDL relative mouse mode is active and
ImGui does not want the mouse. The persistent capture request is independent
of temporary focus, menu, modal, and binding-capture blockers. Those blockers
release guest buttons and pending movement, suspend relative mode, and restore
it after the blocker clears. Button-up, focus-loss, reset, state-load, quit,
and shutdown cleanup are processed even when normal guest mouse input is
blocked, preventing stuck buttons. F12 is a host capture toggle only when its
binding is Mouse; middle click is always a host capture toggle outside ImGui.

## Storage Menus

FDD1/FDD2 開く… and 取り出し act immediately through the existing floppy
mount path. The GUI Reset command reapplies the mounted FDD paths after
the core reset. The paths are saved as `FDD1FILE` / `FDD2FILE` in
`vaeg.cfg`, so mounted FDDs are restored across reset and application
restart; 取り出し clears the corresponding saved path. FDD1/FDD2 履歴 list
the media inserted through the menus or by drag and drop (M110).

FDD1/FDD2 Open accepts ZIP, 7z, and LZH in LibArchive-enabled builds. FDD1
Open assigns the first two basename-sorted archive images to FDD1/FDD2. FDD2
Open assigns the second image (the first of a single-image archive) to FDD2
without replacing FDD1. Archive selection reuses the same bounded,
traversal-safe extraction and persistent managed storage as SDL drop events.

M196: an archive's images that went into no drive stay extracted while the
archive is in a drive. FDD1 ディスク / FDD2 ディスク list every image of the
archive in that drive (and of the archive in the other drive) by number and
file name, a multi-image D88 among them once per disk as `[2/3 NAME]`, and
put the chosen one into the drive. The mounted line shows `[アーカイブ 2/3]`.
The status after opening says how many more images can be chosen there.
2TD1/2TD2 開く lists `.2td`, `.d88`, `.2td.xz`, `.d88.xz`, `.zip`, `.7z` and
`.lzh` by default; an archive puts its first 2TD-format image by name (else
its first `.2td`/`.d88` image) into the drive, and 2TD1/2TD2 ディスク choose
among the others. Drops put 2TD-format images into 2TD1/2TD2 (see
`sdl2/README.md`). In an archive with both kinds, FDD1/FDD2 ディスク list the
FDD images and 2TD1/2TD2 ディスク the images the 2TD drive can use.

SDL disk-image drops bypass ImGui capture and use the same FDD insertion path.
Direct images persist like manual mounts. ZIP, 7z, and LZH contents are
extracted under managed user-state storage and their mounted paths persist
through reset and application restart. Eject and replacement prune only
managed archives none of whose images is referenced by FDD1, FDD2, 2TD1 or
2TD2 (M196: the whole archive is kept or removed). Drop errors, ignored-image
counts and the number of other archive disks are shown at the bottom of the
FDD menu; successful mount
names are not duplicated there. The menu reads the live FDD state on every
frame and shows each mounted basename in normal text, including mounts
restored after application restart; hovering the name shows its full path.
FDD1/FDD2 Open remembers the source archive directory per drive and starts
there rather than displaying managed extraction storage. A small metadata file
inside each managed image directory preserves that browser location across an
application restart and is pruned together with the extracted image.

FDD -> 新しい FDD/2TD イメージ creates an empty FAT12 data disk as Japanese MS-DOS 2HD
(1.232 MB) or 2DD (640 KB). D88 output retains track/sector metadata; IMG
output is a headerless raw image suitable for mtools. The destination filename
is editable, existing files are never replaced, and the new image can be
mounted immediately as FDD1 or FDD2 through the same persistent mount path.
These are formatted data disks, not bootable MS-DOS system disks. 2D creation
remains deferred pending a separate compatibility audit.

HDD -> 新しい SASI イメージ… creates HDI images through the existing
`newdisk_hdi()` helper. Its default filename is `new-sasi-hdd.hdd`; the
extension is only a descriptive filename choice and the image remains HDI
format. It supports the legacy 5/10/15/20/30/40 MB SASI geometry choices and
refuses to overwrite an existing file.

HDD -> SASI-1/SASI-2 開く… updates `HDD1FILE` / `HDD2FILE` in
`vaeg.cfg` through the existing `diskdrv_sethdd()` path. HDD -> SCSI ->
ID 0 through ID 6 -> 開く… updates `SCSIHDD0` through `SCSIHDD6` through the
same path. The corresponding 外す command clears the selected entry.
HDD -> 新しい SCSI イメージ… creates a VHD-format image using the existing
`newdisk_vhd()` helper, with 5/10/20/40/80/160 MB choices, and can configure it
for SCSI ID 0 through SCSI ID 6 immediately. The default filenames are
`new-scsi-hdd_id0.hdi` through `new-scsi-hdd_id6.hdi`; both `.hdi` and `.hdd`
names are accepted for the VHD image. New SASI is listed above New SCSI.
Headless or scripted runs can attach the same images with `--scsi0` through
`--scsi6`, using `none` to clear a slot. The command-line path validates the
VHD geometry before startup and shares the `SCSIHDD0` through `SCSIHDD6`
configuration entries with the GUI.
Reset the guest after changing a SASI or SCSI image; reset is the reliable
point where `sxsi_open()`, `PCHDD_SASI`/`PCHDD_SCSI`, and the board binding
are rebuilt for the guest. The configured image paths are retained across
the GUI Reset command. The HDD menu shows the live mounted basename
below each 外す command and exposes its full path on hover. The separate
PC-Engine support-disk assembly flow remains available for bootable media
such as `pcengine110-scsi-support.d88`.

## Printer Menu

Printer -> PDF に印刷… (PC-PR201:160dpi) opens a save window like the tape window: choose a
folder and type or pick a file name (a bare name goes in the folder shown),
then Print to this file. An existing file is replaced only after a second
press, and a printer or serial device file of the session is refused. The
guest's PC-PR201 output then goes to that PDF, as with `--printer-pdf`;
PDF を閉じる finishes the page in progress and completes the file, and
quitting vaeg closes an open job the same way. Only one printer PDF job is
open at a time, whether started from the GUI or the command line. The menu
shows the open file, its paper and the pages written so far.

Printer -> 用紙 chooses A4 縦 (the default) or 15×11 インチ連続用紙 for the
next job; it is saved as `PrinterPaper` in `vaeg.cfg` (0 = A4, 1 =
continuous), and `--printer-paper` overrides it for a session. A change
while a job is open applies to the next job, never to the open PDF.

## Sound Menu

音 -> FM の方式 selects `ymfm` (the default) or `NP2` and persists the choice as
`opn_backend` in `vaeg.cfg`. Both engines mirror FM register writes, so changing
the output selector uses the existing guest-reset flow to rebuild the selected
synthesizer from a clean board state while retaining mounted FDD/SASI paths.
The ymfm option currently replaces only YM2203/YM2608 FM operator synthesis;
NP2 continues to own timer/IRQ, SSG, ADPCM, rhythm, and stream mixing.
サンプリング周波数 selects 11.025, 22.05, or 44.1 kHz for the complete mixed output;
22.05 kHz remains the compatibility default and 44.1 kHz is recommended for
new configurations. バッファ provides 40/100/200/500/1000 ms presets and
a validated 40-1000 ms custom value. Both settings rebuild NP2 and ymfm sound
through the media-preserving guest reset path and persist as `SampleHz` and
`Latencys`.

ymfm の精度 selects 最小, 中, or 最大 native OPN generation before
box downsampling, approximately 166/333/998 kHz at the configured chip clocks.
Minimum remains the compatibility default; Maximum has the highest CPU cost.
The choice persists as `ymfm_fidelity` and is shown only while ymfm is
selected, as NP2 has no equivalent fidelity control.
ミュート silences only host audio output; 全体の音量 scales it. It does not clear `SNDboard` or
detach the guest FM hardware, so muting cannot remove the selected OPN/OPNA
check or stall software waiting for the FM timer.

## Boot Model Menu

模擬 -> 起動 selects the machine and its V1/V2 or N mode in one step:
`PC-88VA2/VA3` writes `pc_model=88VA2` and `PC-88VA` writes
`pc_model=88VA1`, each with 自動 (the ROM decides from the boot disk), V2H,
V2S, V1H, V1S (V1/V2 even with a V3 disk or no disk, M111) and, with an
N-BASIC ROM, N; the choice is saved as `BootMode`. The 8087 is on by default on both (M110) and is switched off in
模擬 -> 詳細設定 -> 8087…. The VA selection uses the unsuffixed ROM names, while
the VA2 uses MAME-compatible `*_va2.rom` names. Both sets are read beside the executable. Selection immediately uses
the existing guest-reset flow, including preservation of configured FDD and
SASI media. Missing ROMs are reported with the selected model and expected
root.

## 詳細設定 submenu

模擬 -> 詳細設定 is a submenu, not a single dialog. The machine settings
are listed first:

- メインメモリ容量, バックアップメモリへ自動反映, HDD から起動,
  and 2TD ドライブ数 (including BIOS 設定へ強制反映) change the configured
  values immediately; the hardware and BIOS changes take effect at the next
  guest reset.
- PCG-8100/8800 (V1/V2), PC-8801-17 ビデオアートボード, and the
  enable and view choices under HyPER-FRAME+... take effect immediately
  without resetting.
- メモリーウエイト (FH 以降・PC-98DO) (M198) is the setup item of the
  PC-8801 FH/MH and later models and the PC-98DO, stored as
  `N88MemoryWait` (default OFF).
  It is enabled only while such a model from extra/ is the machine, and
  is read at the next guest reset. M209 applies a memory wait by
  H/S and clock, measured on the PC-8801MA; since M215 the other models
  use it too (inferred), except that the FE2 and MC have none at 8 MHz
  (8MHzH). PC-8801mkII uses its own SW1-7 in
  the DIP switch menu (`DipSw_PC8801mkII`, bit 6, default OFF), also
  latched at reset, for main RAM data reads only.
- I/O バンクメモリ… and EMS ボード… open individual dialogs. OK applies a
  change and resets the guest; Cancel leaves the running guest as it was.

The other entries each open their own dialog or confirmation. Cancel,
Escape, and window close discard pending edits in the OK dialogs. While a
HOSTFAT snapshot is building, OK is disabled in 8087, N mode, SGP, host
pacing and HOSTFAT. This does not block the independent I/O bank memory
and EMS dialogs or HOSTDRV's live connection controls.

- 8087… shows the active and requested clock for the single machine-owned
  8087 (no FPO2 attachment). The clock field accepts 1,000,000 through
  20,000,000 Hz, with 5, 8, and 10 MHz presets; custom values are stored as
  integer Hz under `NDP8087Hz`. OK resets the guest if enable or clock
  changes. The Host x87 option alone takes effect on OK without a reset.
- N モード（N-BASIC）を使う confirms the change before applying it and
  resetting the guest on OK.
- SGP 速度… offers Model default, Follow CPU, and Custom x1-x16 and displays
  the effective SGP clock. Model default is 3.9936 MHz on VA and 7.9872 MHz
  on VA2/VA3. OK applies a change through the FDD-preserving reset path.
  The CPU multiplier remains under 模擬 -> CPU クロック and applies
  immediately without reset.
- ホストの待ち時間… sets the minimum host interval per guest frame in
  milliseconds (0 disables the extra delay). OK applies a change and
  resets the guest.
- HOSTFAT… edits the persistent read-only host folder. Browse selects a
  directory; OK starts a replacement snapshot when enable or folder changes,
  or when Rebuild + reset on OK was selected. The worker reports progress,
  leaving the GUI and old snapshot available. Success atomically replaces
  the snapshot and resets the guest; failure preserves the old mount.
  Disabling on OK unmounts and resets. Host changes are never reflected live
  inside a mounted FAT view.
- HOSTDRV… selects a host folder but does not grant access until 接続.
  Read-only is the default; each writable connection requires explicit
  confirmation. Choose the write policy before connecting; it is locked
  until disconnection. 切り離し is available before the guest installs
  HOSTDRV, and a connected but uninstalled offer survives a machine reset.
  While resident, use `HOSTDRV /VAEG /U` or reset the machine and reconnect.
  A guest warm reset revokes installed access but retains the resident
  guard, so if the TSR cannot be unloaded, use the emulator's リセット.
  A remembered path never reconnects automatically. The entry is disabled
  on macOS and omitted on the Web.
- On Linux and Windows, HOSTDRV's `最後の拒否理由` shows the latest refusal
  code, DOS or transport status, and native error number when one was
  returned. The same records go to stderr and, when settings are enabled
  and the directory is writable, to a bounded `hostdrv.log` beside the
  active settings file. An existing file without vaeg's diagnostic header
  is left untouched; stderr still receives the refusal. The log contains
  no folder names, filenames or file contents and is not part of a saved
  state. Use the matching
  `HOSTDRV.COM` to get DOS-side preflight codes and the host refusal notice.
  `HD_DOS_*` indicates a guest preflight or cleanup failure; `HD_CHANNEL_*`,
  `HD_QUERY_*`, and `HD_ATTACH_*` identify discovery and installation stages.
  Successful QUERY and ATTACH do not reopen the approved folder. A
  `win32_no_delete_open=32` during folder selection or a later lookup is a
  sharing conflict, not evidence that the installer failed at that stage.
  Check the conflicting handle or try a different ordinary local NTFS
  folder; directory opens that protect containment still exclude delete
  sharing. Reparse points (including cloud placeholders with reparse tags)
  and alternate short-name aliases are not fallback access paths.

State loads remain strict by default. A missing or different HOSTFAT identity
opens a modal rejection instead of leaving its error hidden in the closed State
menu. If every other preflight result is acceptable, the modal offers
`Force load` with a warning: the current HOSTFAT mount state and read-only
snapshot remain active while the rest of the saved guest state is restored.
Cancel leaves the running guest untouched.

Screen exposes the persisted No Wait and frame-skip controls. The configured
Fast forward host action (F11 by default) is non-persistent: while held it
selects effective No Wait and draw skip 16, then immediately returns to the
saved values on release.

## Display Controls

Screen exposes Unfiltered, Linear, Scanline, and CRT Lite effects; Native,
Fit, Fit 8-dot, Integer, and Stretch scaling; Native/x2/x3/Custom logical
window sizes; and Windowed, Borderless desktop, or Exclusive fullscreen.
Display settings enumerates SDL displays and resolution/refresh combinations.
Custom size and display changes use pending values, and failed fullscreen
changes roll back without saving the failed selection.

The guest shadow framebuffer and texture remain 640x400. The common viewport
uses SDL renderer output pixels for High-DPI placement and keeps the ImGui
menu outside the guest rectangle. SDL2 remains the only renderer backend;
effects are procedural SDL draw operations and contain no MAME assets.

## Display Language

`情報 -> 言語 / Language` switches the GUI between Japanese and English at
once. The choice is saved in `vaeg.cfg` as `GUI_language` (0 = Japanese, the
default; 1 = English); any other value shows Japanese.

The Japanese literal in the source is the lookup key, and
`ui_text.cpp` holds the English table. A text without an entry stays Japanese.
To add one, write `TR("日本語")` where the text is drawn and add the pair to the
table, keeping the printf conversions, the `##` ID suffix and the outer spaces.
Look a static table up where it is drawn, not in its initializer.
`vaeg_ui_text` and `vaeg_ui_text_coverage` check these rules.

Menus, dialogs, the status bar, status messages and the DIP switches are
translated. Texts that are English in the source are shown as they are. A
message already on screen keeps the language it was made in.

## Embedded Font

The GUI loads `NotoSansJP-Regular.ttf` with
`ImGuiIO::Fonts->GetGlyphRangesJapanese()`. The guest font ROM is never
used for host GUI text.

`assets/NotoSansJP-Regular.ttf` is the canonical source asset. CMake embeds
its bytes in the executable, and Dear ImGui reads the static data through
`AddFontFromMemoryTTF()`. Runtime font files, platform font lookup, and
`VAEG_ASSET_DIR` are not used. Release packages retain `assets/OFL.txt`
and `assets/NOTICE.md` for license compliance and provenance.
