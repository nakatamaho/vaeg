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

88VA Eternal Grafx distribution README
====================================

This archive contains the portable SDL2/Dear ImGui build of 88VA
Eternal Grafx. Source archives are attached automatically by GitHub
Releases for the release tag; this archive contains one platform binary
package.

Disk images and guest WAV payloads are not included. The ROMs of the
machines are not included and must be extracted from hardware you own.
The free PC-8801 compatible ROM set PC88Behavior is included in
extra/PC88Behavior with its licenses; keep that directory beside vaeg.
Without the ROMs of a PC-88VA, vaeg starts it as 88Behavior.

Files supplied by the release package
-------------------------------------

Setup guides
------------

The release notes are in the packaged `CHANGES.<release>.md`. User setup guides are
available in the tagged source tree:

- SCSI support: https://github.com/nakatamaho/vaeg/blob/rel-20260814/docs/modernization/scsi-support.md
- HOSTFAT: https://github.com/nakatamaho/vaeg/blob/rel-20260814/docs/modernization/hostfat.md
- PC-88VA EMS and utility media: https://github.com/nakatamaho/vaeg/blob/main/docs/modernization/pc88va-utility-media.md
- CP/MVA: https://github.com/nakatamaho/vaeg/blob/rel-20260814/docs/cpmva-setup.md

The SCSI guide covers support-D88 preparation, target IDs, image attachment,
and SCFORM. The HOSTFAT guide covers `DEVICE=HOSTFAT.SYS`, the
`--hostfat-dir` option, GUI rebuild/reset, and read-only behavior.


Keep this relative layout after unpacking:

- vaeg or vaeg.exe
- HOSTFAT.SYS
- HOSTDRV.COM
- SQEMM98.SYS
- README-PC88VA-drivers.txt
- SHA256SUMS
- CHANGES.<release>.md
- assets/OFL.txt
- assets/NOTICE.md
- extra/PC88Behavior/
- licenses/HOSTFAT.txt
- licenses/SQEMM98.txt
- licenses/suzukiplan-z80.txt
- README-dist.txt

The Dear ImGui Japanese font, historical VAEG startup graphic, historical
VAEG application icon, and MIT-licensed suzukiplan compatibility core are embedded in
the executable. OFL.txt, NOTICE.md, and licenses/suzukiplan-z80.txt document
their licenses and provenance and must stay with the package.

HOSTFAT.SYS is the PC-Engine read-only host-folder block driver generated
from the clean-room source in the VAEG repository. Configure it with
`DEVICE=HOSTFAT.SYS`; the emulator must be started with `--hostfat-dir` or
the equivalent GUI setting under 模擬 > 詳細設定 > HOSTFAT… for a
host-folder snapshot to be available.

HOSTDRV.COM: In native VA mode, choose a folder under 模擬 > 詳細設定 >
HOSTDRV… and press 接続, or start vaeg with `--hostdrv-dir <folder>`. Then
run `HOSTDRV /VAEG` in the MS-DOS 4.0 VA guest. On Windows, use an absolute
path on a fixed local NTFS drive (for example, `C:\share`); on Linux, use a
folder on ext4, XFS, or tmpfs. HOSTDRV is unavailable on macOS and the Web.
On success HOSTDRV prints the assigned drive letter and whether it is
read-only or writable. If no letter is free or the requested letter is
beyond LASTDRIVE, raise LASTDRIVE in the guest's CONFIG.SYS and reboot.
If the requested letter is in use or reserved, choose a different letter.

The GUI remembers only the folder in the local INI, not permission to share
it. Each connection is read-only unless you opt into and confirm writes.
Before guest installation a GUI connection survives boot or reset, and you
can still disconnect it in the GUI. Once installed, use `HOSTDRV /VAEG /U`
in the guest. A guest warm reset revokes installed access but keeps the
resident-state guard; a full machine reset also clears that guard. State
save/load is refused while guarded. After a full machine reset, press 接続
again and reinstall in the guest without quitting vaeg.

MINIX: Use a guest with the matching HOSTDRV filesystem driver. Start
vaeg with `--hostdrv-dir <folder> --hostdrv-minix`, then run
`mount -r /dev/host /host` in MINIX. This mode preserves case and accepts
1 to 14 UTF-8 bytes per component. Longer names are hidden without aliases.
Host filesystem restrictions still apply. Omit --hostdrv-minix for DOS.
For write access, add --hostdrv-write and omit -r from the guest command.
The guest can then create and change files; removing or renaming them and
making directories is refused in this mode.
The independent --hostdrv-remount option keeps the selected folder and
access mode available after a clean guest unmount for another mount
during the same session. Leave it off for one-time access.

SQEMM98.SYS is the Open Watcom-built PC-88VA EMS manager for vaeg's EMS
Board. It loads between EMMVA01.SYS and EMMVA02.SYS; those adapter drivers
and the optional RDEMS.SYS RAM-disk driver are supplied through the separate
supplemental-disk workflow. README-PC88VA-drivers.txt gives the exact
CONFIG.SYS order. The paired HOSTFAT and SQEMM98 licenses are under
`licenses/`, and SHA256SUMS covers the complete guest-driver subset.

Recording
---------

Public builds enable lossless FFV1 video and PCM audio recording in MKV.
Native records the guest picture; Displayed records the composed client.
Windows/macOS optionally convert the saved MKV to MP4 through OS encoders.
Linux public builds do not provide MP4 compression. The MKV is preserved.
No H.264/AAC encoder implementation is bundled.

FFmpeg is statically linked from a minimal LGPL-2.1-or-later configuration.
Keep licenses/ffmpeg-lgpl-2.1.txt and recording-source/ with this package.
That directory supplies the exact FFmpeg source, generated configuration,
application source and rebuilding/relinking instructions. Source checksums
are in recording-source/SHA256SUMS. Additional recording documentation is
under docs/recording-v1/ in the supplied application source.

Additional platform runtime files:

- Windows: SDL2, LibArchive, compression libraries, and the MinGW GCC,
  libstdc++, and winpthread runtimes are statically linked into vaeg.exe.
  The GUI font, startup image, and application icon are embedded. No
  companion DLL or frontend asset file is required.
- Linux: SDL2 and LibArchive are system dependencies. Install your
  distribution's SDL2 and LibArchive runtime packages. Rel.20260814 is built
  and tested on the GitHub Actions ubuntu-latest runner using the
  linux-ci-gcc preset, libsdl2-dev, and libarchive-dev. Frontend assets are
  embedded; no system-wide desktop entry is installed.
- macOS: the release preset statically links pinned FetchContent SDL2,
  LibArchive, and compression libraries. macOS system frameworks remain
  operating-system dependencies. Frontend assets are embedded. This release
  is a plain executable rather than an app bundle, so it has no Finder
  bundle icon.

Files you must supply
---------------------

Place ROMs beside vaeg or vaeg.exe. The model ROM sets are separate:

- VA: vadic.rom, vafont.rom, varom00.rom, varom08.rom, varom1.rom
- VA2/VA3: vadic_va2.rom, vafont_va2.rom, varom00_va2.rom,
  varom08_va2.rom, varom1_va2.rom
- Shared extra FDD subsystem ROM: vasubsys.rom

VA2/VA3 does not fall back to the unsuffixed VA names. The _va2.rom files
have model-specific contents and checksums; do not create them by renaming
or copying the VA ROMs. The frontend warns about size, CRC32, or SHA-1
differences but does not block startup solely for a checksum mismatch.

Supply your own disk images. You can mount floppy images from the GUI or
pass up to two image paths on the command line:

    ./vaeg disk1.d88 disk2.d88

On Windows:

    vaeg.exe disk1.d88 disk2.d88

VA configuration prerequisites
------------------------------

For VA booting, vaeg.cfg must select the VA machine, matching sound
hardware, and the VA clock domain:

    pc_model=88VA1
    SNDboard=100
    clk_base=3993600
    clk_mult=2

SNDboard=100 is the VA built-in YM2203/OPN. Use SNDboard=200 for a VA
with Sound Board II, or with pc_model=88VA2 for YM2608/OPNA. The GUI
selects these defaults when the boot model changes. If you reuse an
existing config, invalid combinations can stop at a V2 screen, leave
sound hardware unbound, or run in the wrong clock domain.

Config and state file locations
-------------------------------

The portable frontend normally stores writable files outside the unpacked
distribution directory:

- Linux: $XDG_CONFIG_HOME/vaeg or $HOME/.config/vaeg
- Windows: %APPDATA%\vaeg
- macOS: ~/Library/Application Support/vaeg

vaeg.cfg, vabkupmem.dat, and fixed GUI save-state slots normally live
there. An executable-local vaeg.cfg or existing vabkupmem.dat takes
priority over its user-state counterpart and is saved in place. Save
states and keyboard sidecars remain in the user directory.
Save-state files are tied to the architecture and build family that
created them; do not move them between old Win32 builds, portable
builds, different CPU architectures, or different operating systems.

macOS unsigned binary note
--------------------------

The macOS command-line binary is not code-signed. If Finder or Gatekeeper
adds quarantine metadata after download, remove it from the unpacked
release directory before running:

    xattr -dr com.apple.quarantine vaeg-rel260805-macos-arm64

You can also remove it from just the binary:

    xattr -d com.apple.quarantine ./vaeg
