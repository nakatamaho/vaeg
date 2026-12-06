# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
# 1. Redistributions of source code must retain the above copyright notice,
#    this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
# INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
# STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
# IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.

"""Run the port-free COM fixture and check its DOS result, not DOSBox's exit alone."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main(fixture):
    dosbox = shutil.which("dosbox")
    if dosbox is None:
        print("HDTEARDOWN_SKIP: DOSBox not found")
        return 77
    with tempfile.TemporaryDirectory(prefix="hdteardown-", dir=fixture.parent) as tmp:
        work = Path(tmp)
        shutil.copyfile(fixture, work / "HDTEAR.COM")
        (work / "TEST.BAT").write_bytes(
            b"@echo off\r\nHDTEAR > RESULT.TXT\r\n"
            b"if errorlevel 1 goto fail\r\necho PASS>STATUS.TXT\r\ngoto end\r\n"
            b":fail\r\necho FAIL>STATUS.TXT\r\n:end\r\n"
        )
        (work / "dosbox.conf").write_text(
            "[sdl]\nusescancodes=false\n[mixer]\nnosound=true\n"
            "[autoexec]\nmount c .\nc:\nloadfix -128\ncall test.bat\nexit\n",
            encoding="ascii",
        )
        env = dict(os.environ, HOME=tmp, XDG_CONFIG_HOME=tmp,
                   SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        proc = subprocess.run([dosbox, "-conf", "dosbox.conf"], cwd=work, env=env, timeout=20)
        result, status = work / "RESULT.TXT", work / "STATUS.TXT"
        text = result.read_bytes() if result.is_file() else b""
        expected = (b"HOSTDRV: E: is the host folder (read-only)\r\n"
                    b"HOSTDRV: G: is the host folder (writable)\r\n"
                    b"HDTEARDOWN PASS\r\n")
        print(text.decode("ascii", errors="replace").strip() or "HDTEARDOWN_NO_RESULT")
        if (proc.returncode or not status.is_file() or status.read_bytes().strip() != b"PASS"
                or text != expected):
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]).resolve()))
