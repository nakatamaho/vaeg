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
# Build

The portable frontend is built with CMake and SDL2. The legacy Visual
Studio projects remain as reference artifacts and are not part of these
instructions.

The active main-CPU instruction core is under `cpu/upd9002/`; its public
entry points use `upd9002_core_*` and `upd9002_dispatch_*`. The separate
built-in register/port model is `io/upd9002_regs.*` and uses
`upd9002_regs_*`. The VA memory header is `memoryva/memoryva.h`.

## Web (local build and GitHub Pages)

With Emscripten 7.0.0, CMake and Ninja, run from the checkout:

```sh
(source /path/to/emsdk/emsdk_env.sh && emcmake cmake --preset wasm && cmake --build --preset wasm -j8)
python3 -m http.server 8000 --bind 127.0.0.1 --directory build/wasm/sdl2
```

For a candidate build, add `-DVAEG_BUILD_TRACK=<track>` to the configure
command (replace `<track>` with the candidate label, e.g. `emcmake cmake
--preset wasm -DVAEG_BUILD_TRACK=m190`). The generic preset does not set a
track; a fresh milestone checkout otherwise defaults to the declared source
milestone, which can differ from the branch name.

On HiDPI browsers the window scale menu selects a logical size, not a
physical pixel count. The canvas shrinks proportionally if space below the
file selectors is limited; increasing the window scale beyond that limit
will not enlarge the visible canvas further.

Open `http://127.0.0.1:8000/`, select the model's ROM files together with
unchanged filenames, and optionally select floppy images. Check the displayed
FDD1/FDD2 assignments before clicking Start. To swap disks later, open the
ImGui FDD browser and navigate to `/disks` (use Up to reach `/` if needed).
Rename dot-prefixed images before selecting them: the FDD browser hides these
names even in its all-files view. Use the all-files filter for extensions other
than `.d88` and `.88d`.
Direct paths support D88 (`.d88`, `.88d`, `.d98`, `.98d`), FDI, and raw
images of supported geometries (e.g. XDF, HDM or IMG). Extract compressed
files such as `.d88.xz` or `.zip` first: the web build has no LibArchive.
Disk writes affect the in-memory copy only and disappear on reload. Do not place
ROMs or disks in the build or served directory. The SDL2 port is fetched by
Emscripten on first use. This target is not a release package.

For Pages, set **Settings → Pages → Build and deployment → Source** to
**GitHub Actions**. In **Settings → Environments → github-pages**, restrict
 deployments to the `main` branch only (no tags). `.github/workflows/pages.yml` builds on branch pushes
and manual dispatch. Only `refs/heads/main` can deploy, to
<https://nakatamaho.github.io/vaeg/>. Other branches produce the same
`github-pages` artifact for inspection without publishing: unpack its
`artifact.tar` in an empty directory and serve that directory with the
local HTTP server above. The site contains only `index.html`, `vaeg.js`,
`vaeg.wasm`, `vaeg.data` (the bundled PC88Behavior ROM set) and
`notices.html`; it follows development, not release tags.
The wasm build generates the same UTF-8 HTML notices for local serving and
Pages, including the SDL2 port notices. The text intermediate is not published.

## Linux

Install CMake 3.20 or newer, Ninja, a C/C++ compiler, NASM, and SDL2
development files. On Debian-like systems:

```sh
sudo apt install cmake ninja-build gcc g++ clang nasm libsdl2-dev pkg-config
cmake --preset linux-release
cmake --build --preset linux-release
```

When NASM is present, the normal build also produces the independently built
PC-Engine read-only HOSTFAT driver at
`build/linux-release/guest/hostfat.sys`. It is a generated integration
artifact and is not committed.

The Linux sanitizer smoke preset is:

```sh
cmake --preset linux-asan
cmake --build --preset linux-asan
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ASAN_OPTIONS=detect_leaks=0 \
  ./build/asan/sdl2/vaeg --smoke
```

## Windows (MSYS2 / MinGW-w64)

Use the MSYS2 MinGW64 shell. Install:

```sh
pacman -S --needed mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja \
  mingw-w64-x86_64-gcc mingw-w64-x86_64-pkgconf python git
```

MSYS2 does not install the `rustup` command by default. The build checks for
exactly Rust 1.88.0, which MSYS2's own Rust package does not provide, so
remove that package if it is installed, then install MSYS2's rustup:

```sh
pacman -R mingw-w64-x86_64-rust   # only if it is installed
pacman -S --needed mingw-w64-x86_64-rustup
```

Install and select the GNU-host Rust 1.88.0 toolchain by its full name, then
prepare the pinned static librashader library and its third-party notices:

```sh
rustup toolchain install 1.88.0-x86_64-pc-windows-gnu --profile minimal
rustup default 1.88.0-x86_64-pc-windows-gnu
rustc --version   # rustc 1.88.0 ...
tools/release/build-mingw-static-librashader.sh
```

Build:

```sh
cmake --preset mingw-release
cmake --build --preset mingw-release
```

`mingw-release` builds a GUI subsystem executable and statically links SDL2,
LibArchive, zlib, lzma, librashader, and the MinGW GCC/C++/pthread runtimes.
Only Windows system DLLs remain as runtime imports. For a console debug build,
configure manually with `-DVAEG_WINDOWS_CONSOLE=ON`.

Linux cross-checks use:

```sh
cmake --preset mingw-cross
cmake --build --preset mingw-cross
```

The MinGW presets download the pinned SDL2 release recorded in ADR-0006
and build static third-party libraries. Windows release artifacts therefore
require only `vaeg.exe` at runtime, and `extra/PC88Behavior/` beside it for
88Behavior. The import audit is:

```sh
python3 tools/release/check-static-windows-imports.py \
  --binary build/mingw-release/sdl2/vaeg.exe
```

MinGW ASan is not enabled in this tree;
sanitizer availability depends on the MinGW runtime/package set, so G11
keeps sanitizer acceptance on Linux and macOS.

## Windows cross-build on macOS (MacPorts; no Colima)

The standard static Windows handoff on macOS uses the installed
MacPorts `x86_64-w64-mingw32-gcc` and `g++`, not Docker or Colima. A stopped
container daemon is not a blocker for this path. Prerequisites: MacPorts MinGW-w64
GCC/binutils, CMake, Ninja, pkgconfig, Python 3, Git, make and tar. No port is
installed or modified by the helper. Do not use host SDL2/FFmpeg packages as
Windows dependencies.

```sh
# Bind MINGW_SDK to the existing reviewed target SDK under ~/work.
# Choose main or the canonical lowercase milestone for <track>.
PATH="/opt/local/bin:$PATH" \
  python3 tools/release/build-mingw-macports.py --commit <full-sha> \
  --work-dir ../vaeg-mingw-<short-sha> --sdk-dir "$MINGW_SDK" \
  --build-track <track> --jobs 4
```

`--work-dir` must not exist. The helper creates a clean source clone, installs
checksum-pinned Rust 1.88.0 components into the isolated SDK, and builds pinned
librashader and minimal LGPL FFmpeg 8.1.2 there. Only audited dependency SDKs
are reused, never application objects. Cargo/downloads stay in the specified
SDK; no global rustup/default toolchain or container configuration is changed.
The `mingw-macports` preset uses a target-only toolchain and pkg-config search
path; inherited host package paths cannot supply Windows libraries.

Recording, native Windows Media Foundation MP4, static shaders and archive
support are retained. Bundled H.264/AAC encoders are explicitly OFF. Encoder
archive and Windows-system-DLL import audits must pass. Output is
`output/vaeg.exe`, `output/BUILD-REPORT.md` and detailed logs/identities under
the new work directory. Cross-compilation is not Windows runtime validation.
A missing dependency or failed build stops the helper; it never falls back
to Colima, a shared daemon, encoder-OFF recording, or shader-OFF builds.

## Windows cross-build on Linux (host MinGW-w64; no container)

The standard static Windows handoff on Linux x86_64 uses the same helper with
the distribution's `x86_64-w64-mingw32-gcc` and `g++` under `/usr/bin`; Docker
is not required. Prerequisites: MinGW-w64 GCC/binutils with the **posix**
thread model (on Debian/Ubuntu, `gcc-mingw-w64-x86-64-posix` and
`g++-mingw-w64-x86-64-posix`, selected with
`update-alternatives --set x86_64-w64-mingw32-gcc /usr/bin/x86_64-w64-mingw32-gcc-posix`
and likewise for `g++`), CMake, Ninja, pkg-config, Python 3, Git, make, tar.
The win32 thread model lacks `std::thread`, which recording uses; the helper
stops with `MACPORTS_THREAD_MODEL` rather than building with it.

```sh
# Bind MINGW_SDK to the isolated Linux target SDK under ~/work.
python3 tools/release/build-mingw-macports.py --commit <full-sha> \
  --work-dir ../vaeg-mingw-<short-sha> --sdk-dir "$MINGW_SDK" \
  --build-track <track> --jobs 8
```

The toolchain prefix defaults to `/usr` (override with `--ports-prefix`).
Rust 1.88.0 for `x86_64-unknown-linux-gnu` is installed from checksum-pinned
official components into the SDK. Everything else (clean clone, pinned
librashader and FFmpeg, encoder and import audits, outputs) is as described
for macOS above. The container helper
`tools/release/build-mingw-static-container.sh` remains available as an
alternative.

## Maintainer Local Handoff

For the maintainer, "the usual place" means:

`/mnt/c/Users/maho/Dropbox/Documents/Emulators/PASOCON/NEC PC-88VA/vaeg_new/`

Copy `build/linux-release/sdl2/vaeg` to `vaeg` in that directory. Copy
`build/mingw-release/sdl2/vaeg.exe`, or
`build/mingw-cross/sdl2/vaeg.exe` when cross-building on Linux, to
`vaeg.exe`. Verify both copies byte-for-byte or with SHA-256. Do not copy or
modify any other files in this maintainer-local integration directory unless
the maintainer explicitly requests it.

## macOS Release

The release preset downloads pinned SDL2 and links it statically:

```sh
cmake --preset macos-release
cmake --build --preset macos-release
```

## macOS Development (MacPorts)

The M11 baseline is MacPorts, not Homebrew. Install:

```sh
sudo port install cmake ninja libsdl2 pkgconfig
```

Build:

```sh
cmake --preset macos-macports
cmake --build --preset macos-macports
```

The MacPorts presets set `CMAKE_PREFIX_PATH=/opt/local` and
`PKG_CONFIG_PATH=/opt/local/lib/pkgconfig`. The sanitizer preset is:

```sh
cmake --preset macos-asan
cmake --build --preset macos-asan
```

## Release display and archive identity

`cmake/release_identity.cmake` explicitly declares the source milestone;
accepted scope and build track are separate. CMake generates a shared header
and `generated/release-identity.json`. The window title, About, `--version`
and clean-build reports always include the track and eight-digit source SHA:
`Rel.20261101 (main, 8f24e727)` or `Rel.20261101 (m142, 2bad38ce)`.
Use `-DVAEG_BUILD_TRACK=main` or `-DVAEG_BUILD_TRACK=m142` for explicit selection,
particularly with detached checkouts. The MacPorts clean-clone helper accepts
`--build-track`; both clean-clone helpers carry current main HEAD's track
across detachment. The date remains the release number, and the SHA always
comes from the actual built source, not a branch label or commit message.

After explicit gate acceptance, release preparation changes the declaration
to the accepted milestone, for example `M142`. This acceptance marker remains
in metadata and package names independently of the displayed track. An official
Windows archive is `vaeg-20261101-m142-windows-x64.zip`; the executable inside
remains `vaeg.exe`. Even an accepted main build displays `main` and its SHA.
Development archive stems additionally contain the short SHA. The release
workflow validates this generated identity and rejects `-dev` before expensive
builds/publication. Date-only `rel-*` tags and `CHANGES.<date>.md` remain as
before. Published historical releases/tags/assets are not renamed or replaced.
The fixed-size legacy operation-record version remains date-only; this is a
presentation/packaging change, not a state-format version change.

## Runtime State And Config

The SDL2 frontend reads and writes `vaeg.cfg` in the **process working
directory**, not automatically beside the executable or in a user directory.
VA backup memory defaults to `vabkupmem.dat`; VA2/VA3 defaults to
`va2bkupmem.dat`, also relative to the working directory. `--cfg path` and
`--bkupmem path` select explicit files. Relative media paths remain relative
to the working directory, not to the selected config file.

ROM discovery is different: it tries beside the executable, then the working
directory (unless `--roms` is explicit). Thus an absolute EXE invocation from
another directory can find ROMs but miss the usual configuration, backup
memory and HDD paths, starting with defaults and no configured HDD.

For the same portable installation behavior as starting in its folder, first
change to that folder. In PowerShell, for example:

```powershell
Set-Location 'D:\Emulators\vaeg'
& .\vaeg.exe
```

No settings reset or media migration is needed. Merely specifying `--cfg`
does not relocate relative media paths or the default backup-memory file.
See [configuration details](sdl2/README.md#configuration).

Managed `states`, `screenshots`, `recordings` and `vaeg-cache` directories
prefer the executable directory when writable, falling back to the user
directory (`%APPDATA%\vaeg` on Windows, the XDG config directory on Linux,
or `~/Library/Application Support/vaeg` on macOS). That managed-directory
policy is not the config/backup-memory search policy.

ROMs are read beside the active executable. VA uses unsuffixed names, while
VA2/VA3 uses MAME-compatible suffixed names:

```text
VA:       vadic.rom, vafont.rom, varom00.rom, varom08.rom, varom1.rom
VA2/VA3:  vadic_va2.rom, vafont_va2.rom, varom00_va2.rom,
          varom08_va2.rom, varom1_va2.rom
Extra:    vasubsys.rom
```

ROMs are not distributed and must be extracted from hardware you own. The
VA2 names follow MAME's `pc88va2` ROM declaration and do not fall back to VA
names. The current working directory is accepted only as a development
fallback. The frontend compares ROM size, CRC32, and SHA-1 with MAME and
warns without aborting when a file differs.

For VA booting, `vaeg.cfg` must use:

```ini
pc_model=88VA1
SNDboard=100
clk_base=3993600
clk_mult=2
sgp_mode=0
sgp_mult=1
```

For a VA with Sound Board II, use `SNDboard=200`. `88VA2` is also valid
for `pc_model` and uses `SNDboard=200` for its YM2608/OPNA. Stale configs
can cause a V2 halt, a silent FM-timer hang, or an invalid execution setting.
CPU x2 is standard; x1-x32 changes V30 execution capacity without changing
the fixed machine/peripheral clock. `sgp_mode=0|1|2` selects Model default,
Follow CPU, or Custom, and `sgp_mult=1..16` supplies the Custom scale. Startup
logs warn about invalid model/sound/clock settings but do not rewrite the
user's configuration.

Configuration files are UTF-8 only in the portable frontend. Obsolete
`np2.ini`, `np2.cfg`, and `vaeg.ini` files are not read.

## Known Issue

Short-term pacing jitter has been observed under WSLg: over a longer
sample the average tempo matches the v141 reference, but note timing may
briefly stretch and compress when WSLg presents stall. Native Windows is
the G11 measurement platform for deciding whether this is environmental.
