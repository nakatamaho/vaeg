#!/usr/bin/env python3
# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
# 1. Redistributions of source code must retain the above copyright notice,
#    this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
# WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
# IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
# OF THE POSSIBILITY OF SUCH DAMAGE.

"""Local Linux DOS/GUI-entry checks; configure with VAEG_ENABLE_TESTS=ON
and VAEG_ENABLE_HOSTDRV_SCRIPT_QA=ON in a non-public build tree.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

from m75_scsi_harness import decode_screen


FILE_MARKER = "SYNTHETIC HOSTDRV GUI QA"


def require(condition, code):
    if not condition:
        raise ValueError(code)


def script_for(case, folder):
    def connect(mode):
        return f"@hostdrv connect-{mode} {folder}\n@hostdrv expect offered-{mode}\n"

    def install(mode):
        return f"@text HOSTDRV /VAEG\n@enter\n@wait 300\n@hostdrv expect installed-{mode}\n"

    script = "@wait 900\n@hostdrv expect disconnected\n"
    if case == "prompt":
        script += connect("ro") + install("ro")
    else:
        # Hold the same selected offer across boot, but do not regrant an
        # installed mapping on reset. A fresh GUI connection is required.
        script += connect("rw") + "@hostdrv reset\n@wait 900\n@hostdrv expect offered-rw\n" + install("rw")
        script += "@hostdrv reset\n@wait 900\n@hostdrv expect disconnected\n"
        script += connect("ro") + install("ro")
    return script + ("@text DIR E:\n@enter\n@wait 300\n"
                     "@text TYPE E:G193TEST.TXT\n@enter\n@wait 300\n@hostdrv exit\n")


def run_case(args, case, out):
    out.mkdir()
    share = out / "share"
    share.mkdir()
    (share / "G193TEST.TXT").write_bytes(FILE_MARKER.encode("ascii") + b"\r\n")
    shutil.copyfile(args.boot_d88, out / "boot.d88")
    (out / "config.ini").write_text("[NekoProjectII]\nMain_RAM=640\nMain_RAM_Auto=false\nBootMode=0\n")
    (out / "input.txt").write_text(script_for(case, share), encoding="utf-8")
    command = [str(args.worker), "--cfg", "config.ini", "--model", "va2", "--roms", str(args.rom_dir),
               "--fdd1", "boot.d88", "--bkupmem", "bkup.bin", "--nowait", "--mute", "--windowed",
               "--headless-input-script", "input.txt", "--screen-tvram-dump", "tvram.bin"]
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", HOME=str(out),
               XDG_CONFIG_HOME=str(out), XDG_DATA_HOME=str(out), XDG_CACHE_HOME=str(out))
    with (out / "worker.log").open("wb") as log:
        proc = subprocess.run(command, cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT,
                              timeout=args.timeout)
    (out / "run.json").write_text(json.dumps({"command": command, "exit_status": proc.returncode,
                                             "worker_sha256": hashlib.sha256(args.worker.read_bytes()).hexdigest()},
                                            indent=2) + "\n")
    require(proc.returncode == 0, "G193_GUI_WORKER_FAILED")
    log = (out / "worker.log").read_text(encoding="utf-8", errors="replace")
    statuses = re.findall(r"^HOSTDRV_SCRIPT_STATUS_OK (\S+) frame=\d+$", log, re.M)
    expected = ["disconnected", "offered-ro", "installed-ro"]
    if case == "reset":
        expected[1:1] = ["offered-rw", "offered-rw", "installed-rw", "disconnected"]
    require(statuses == expected, "G193_GUI_STATUS_SEQUENCE")
    lines = decode_screen(out / "tvram.bin")["lines"]
    (out / "screen.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    require(any("HOSTDRV: E: is the host folder (read-only)" in row for row in lines), "G193_GUI_INSTALL_NOTICE")
    require(any(re.match(r"\s*G193TEST\s+TXT\b", row) for row in lines), "G193_GUI_DIRECTORY_RESULT")
    require(any(row.startswith(FILE_MARKER) for row in lines), "G193_GUI_FILE_RESULT")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--worker", required=True, type=lambda s: Path(s).resolve())
    parser.add_argument("--rom-dir", required=True, type=lambda s: Path(s).resolve())
    parser.add_argument("--boot-d88", required=True, type=lambda s: Path(s).resolve(),
                        help="DOS boot disk with the matching HOSTDRV.COM, copied before use")
    parser.add_argument("--work-dir", required=True, type=lambda s: Path(s).resolve(),
                        help="new local output directory, outside tracked paths")
    parser.add_argument("--case", choices=("prompt", "reset", "all"), default="all")
    parser.add_argument("--timeout", type=int, default=240, help="wall-clock watchdog in seconds per case")
    args = parser.parse_args()
    args.work_dir.mkdir(parents=True)
    for case in ("prompt", "reset") if args.case == "all" else (args.case,):
        out = args.work_dir / case
        try:
            run_case(args, case, out)
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            parser.exit(1, f"{case}: FAIL: {error}; evidence: {out}\n")
        print(f"{case}: PASS", flush=True)


if __name__ == "__main__":
    main()
