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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# 88VA Eternal Grafx Rel.20261206 (M193)

Changes since Rel.20261122, through the explicitly accepted M193 scope.
This is not a claim that all outstanding emulator issues are resolved.

<div align="center">
<img width="80%" src="https://raw.githubusercontent.com/nakatamaho/vaeg/rel-20261206/docs/images/rel-20261206-web-pages.png" alt="vaeg running in a web browser from GitHub Pages"><br>
<em>The first Web version at <a href="https://nakatamaho.github.io/vaeg/">nakatamaho.github.io/vaeg</a>, running the PC-88VA demonstration disk in a browser</em>
</div>

## Downloads

| Platform | Package |
| --- | --- |
| Windows x64 | `vaeg-20261206-m193-windows-x64.zip` |
| Linux x86_64 | `vaeg-20261206-m193-linux-x86_64.tar.gz` |
| macOS arm64 | `vaeg-20261206-m193-macos-arm64.tar.gz` |

Each package holds the `vaeg` executable (`vaeg.exe` on Windows), these
notes, the PC-88VA guest programs `HOSTFAT.SYS`, `SQEMM98.SYS` and (new)
`HOSTDRV.COM`, the licence notices and the recording source materials.
Public builds enable recording; Linux public builds do not include MP4
compression. ROMs are not included. No download is needed for the Web
version.

### MS-DOS 4.0 for PC-88VA (va.4 プレリリースのサンプル)

`msdos4-va4-pre-b208e6d.d88` is attached to this release as a separate
file. It is not in the packages above.

PC-88VA 用 MS-DOS 4.0（日本語）preview 4 のプレリリース版のサンプルです。
正式リリース前のもので、エミュレーター（vaeg）での確認のみです。
HOSTDRV.COM を同梱しています。

Unofficial build from the MIT-licensed Microsoft MS-DOS source. Not
supported by Microsoft or NEC. Licenses: LICENSE.TXT (MIT) and
HOSTDRV.TXT (BSD-2-Clause) on the disk.

- Source: https://github.com/FreeDOS-88VA/MS-DOS, branch
  `release/msdos-va`, commit `b208e6db3638e7887991e9c3d90f835d75b846fd`
- SHA-256: `2daf5e0e3eedaea01d799e0c3a4a8c57462086c77fb0a09b27d9986976c79d81`

## Highlights

- **vaeg in your web browser (first version).** Open
  **<https://nakatamaho.github.io/vaeg/>**, choose your own ROM files and,
  if you like, FDD images, and press Start. The page runs the same vaeg
  (same emulation core and the same menus) built for WebAssembly from this
  repository; there is no separate Web fork.
  - ROMs and disks stay in your browser and are never uploaded. Nothing is
    kept after the page is closed or reloaded, including writes to disks.
  - The first two FDD images go into FDD1 and FDD2; images selected
    together can be swapped later from `/disks` in the FDD menu.
    Compressed images (`.zip`, `.7z`, `.xz`, ...) must be extracted first.
  - Not available on the Web: HOSTDRV, recording, archive support, shader
    presets (librashader) and OpenGL.
  - The page is a development build. It is rebuilt and published
    automatically from `main` with every change, so it can be newer than
    this release. Its third-party notices are linked from the page.
  - Known: the frame rate shown on the Web is about 30–40 FPS. The sound
    plays without breaking up.
- **PC-88VA3 2TD drives (9.3 MB).** vaeg now emulates the 2TD hardware that
  the VA2/VA3 ROM drives, so the ROM setup, PC-Engine and MS-DOS can use
  2TD disks. The VA2 model with 2TD drives is the PC-88VA3 (shown as
  "PC-88VA2/3").
  - 模擬 > 詳細設定 > 2TD ドライブ数: なし / 1 台（内蔵）/
    2 台（内蔵＋外付け）. The default is two drives; a change takes effect
    at the next reset. With "BIOS 設定へ強制反映" (on by default) the count
    is written into the ROM setup's 大容量FDのドライブ数 at each reset.
  - FDD menu: 2TD1 (内蔵) and 2TD2 (外付け) open, history and eject, and
    FDD > 新しい FDD/2TD イメージ > 2TD... opens a dialog that creates
    a blank 2TD image.
    Command line: `--2td-drives 0|1|2`, `--2td1 PATH`, `--2td2 PATH`.
  - 2TD images are extended D88 files (`.2td` or `.d88`, 480 tracks).
    A new image is like a new disk from the factory. Under PC-Engine 1.1,
    `FORMAT C: /S` formats it (9,297,920 bytes of disk space, as FORMAT
    reports; the image file itself is larger), and after the system is
    transferred the machine boots from the 2TD without a floppy.
  - The front panel has 2TD1 and 2TD2 access lamps.
  - Only VA2-ROM sessions have 2TD drives. 3.5-inch 2DD/2HD D88 images in
    a 2TD drive are read-only. Command timings are estimates.

<div align="center">
<table align="center" width="100%">
<tr>
<td align="center" width="33%"><img width="100%" src="https://raw.githubusercontent.com/nakatamaho/vaeg/rel-20261206/docs/images/rel-20261206-2td-rom-setup.png" alt="ROM setup screen with the large-capacity FD drive count"><br><em>ROM setup: 大容量FDのドライブ数 (2TD drives) set to 2台</em></td>
<td align="center" width="33%"><img width="100%" src="https://raw.githubusercontent.com/nakatamaho/vaeg/rel-20261206/docs/images/rel-20261206-2td-format-progress.png" alt="FORMAT C: /S in progress on a 2TD drive under PC-Engine 1.1"><br><em>PC-Engine 1.1: <code>FORMAT C: /S</code> on the 2TD</em></td>
<td align="center" width="33%"><img width="100%" src="https://raw.githubusercontent.com/nakatamaho/vaeg/rel-20261206/docs/images/rel-20261206-2td-format-done.png" alt="FORMAT finished with 9297920 bytes total"><br><em>Formatted: 9,297,920 bytes of disk space</em></td>
</tr>
</table>
</div>

- **HOSTDRV: a host folder as an MS-DOS drive (Windows and Linux).**
  In 模擬 > 詳細設定 > HOSTDRV…, choose a folder with フォルダーを選択… and
  press 接続, then run `HOSTDRV /VAEG [X:]` under MS-DOS 4.0 VA;
  `HOSTDRV /VAEG /U` removes it. The folder is read-only unless
  書き込みを許可 is ticked and confirmed for that connection. vaeg remembers
  the folder but never connects by itself; press 接続 in each session. The
  command-line options `--hostdrv-dir PATH` and `--hostdrv-write` do the
  same.
  - On Windows, give an absolute path with a drive letter to a folder on a
    fixed NTFS drive; on Linux, the folder must be on ext4, XFS or tmpfs.
    Not available on macOS or the Web.
  - If no drive letter is free, raise `LASTDRIVE` in the guest's `CONFIG.SYS` (for example, `LASTDRIVE=Z`) and reboot the guest.
  - A GUI connection survives guest and machine resets until DOS installs
    HOSTDRV. Once installed, reset revokes access. A guest warm reset keeps
    the resident guard and blocks save/load; a full machine reset clears it.
    Press 接続 again and reinstall `HOSTDRV.COM` without quitting vaeg.
  - `HOSTDRV.COM` is included in every package; its source is
    `tools/pc88va/hostdrv/hostdrv.asm`.

<div align="center">
<img width="50%" src="https://raw.githubusercontent.com/nakatamaho/vaeg/rel-20261206/docs/images/rel-20261206-hostdrv.png" alt="HOSTDRV under MS-DOS 4.0 VA: drive E: shows a file of the host folder"><br>
<em>HOSTDRV under MS-DOS 4.0 VA: the host folder becomes drive E:</em>
</div>

- **One EMS board, NEC- or EMJ-compatible.** 模擬 > 詳細設定 >
  EMS ボード... selects the capacity and either the NEC-compatible
  (08E1H–08E9H) or the EMJ-compatible (6nEEH–7nEFH, such as the Melco
  EMJ-4000) I/O ports with the board number. The guest needs the matching
  EMS driver.

## Sound and timing

- The VA's OPN (YM2203) no longer reads back like the OPNA at register FFh
  and the FM registers, so software no longer mistakes it for an OPNA.
- OPN CSM mode works with ymfm and the NP2 generator.
- The sound stream is locked between the audio device and the emulation,
  and underruns are filled with silence. This fixes sound that broke up
  after playing for a while.
- PC-8801 family at S mode (not the VA): bus waits for text DMA and GVRAM,
  so CPU-timed beeps and music tempo are closer to the machine; band-limited
  port sound; PC-8001mkII/SR take the same waits. The wait values are
  estimates, not measurements.
- PC-8801 states can be saved at the 24 kHz monitor setting, and BEEP keeps
  its pitch after a state is loaded.
- 音 > テープ音 turns the cassette tape sound on or off (on by default).
- FDD seek, head load and disk rotation are timed in the FDC. The bundled
  demo's scene copies are no longer cut by its disk loader.
- CPU/SGP contention, SGP source timing and TVRAM waits are corrected to
  measurements on the VA and VA2 (`demos/sprite-bench`, `demos/sgp-contention`,
  `demos/cpu-timing`).

## Other changes

- 模擬 > 機種の構成 is renamed 模擬 > 詳細設定. The settings of the former
  詳細設定… dialog moved into it (8087…, N モード（N-BASIC）を使う,
  SGP 速度…, ホストの待ち時間…, HOSTFAT…), together with the new HOSTDRV…,
  and the separate dialog is gone.
- Keyboard: on a JIS keyboard, 無変換 is 決定, 変換 is 変換 and Right Alt is
  全角; on a US keyboard, Right Ctrl is 全角.
- VA CPU (uPD9002): block instructions in the compatible mode set the
  direction flag as the machine does, and an interrupt during an SS:SP
  switch no longer corrupts the stack.
- TSP: false sprite-pattern aliases are removed (matches the VA and VA2).
- Printer and serial output to files for a session: `--printer-out`,
  `--printer-busy-frames`, `--serial-in`, `--serial-out` (raw bytes).
- New sample programs: an MS-DOS 4.0 sprite demo and benchmark
  (`demos/sprite-demo`), the FDD subsystem benchmark (`demos/fdd-subsystem`).
- `tools/pc88va/build-sasi-multiboot-disk.py` builds a SASI disk with a
  PC-Engine 1.05 / 1.1 / MS-DOS 4.0 boot menu from your own disks.
- Front-panel lamps are named FDD1/FDD2, and the menu font's licence
  (Proggy fonts) is listed in About.

## Known issues and checks not run

- After switching disks and resetting, a disk is sometimes not read until
  vaeg is restarted (being investigated).
- Emulated boot from disk is still faster than on the machine.
- On the VA2 model, the number of TVRAM writes in vertical blanking is still
  too large (issue #75, open).
- The flags of the block I/O instructions (INI/OUTI and others) are
  unchanged until measured.
- Speed-text OCR and the approval of the visual layout references were
  deferred; macOS Cocoa, physical-GPU and HiDPI desktop checks were not run.

See the [permanent correctness ledger](docs/modernization/bug-fixes.md) for
every fix. Private ROMs, system media, states, captures and personal
codec-enabled binaries are not included in the release or on the Web page.
