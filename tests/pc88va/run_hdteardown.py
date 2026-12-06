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

"""Check DOS fixture output and HOSTDRV's syntax/profile refusals in DOSBox."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main(fixture, hostdrv):
    dosbox = shutil.which("dosbox")
    if dosbox is None:
        print("HDTEARDOWN_SKIP: DOSBox not found")
        return 77
    with tempfile.TemporaryDirectory(prefix="hdteardown-", dir=fixture.parent) as tmp:
        work = Path(tmp)
        shutil.copyfile(fixture, work / "HDTEAR.COM")
        shutil.copyfile(hostdrv, work / "HOSTDRV.COM")
        (work / "TEST.BAT").write_bytes(
            b"@echo off\r\nHDTEAR > RESULT.TXT\r\nif errorlevel 1 goto fail\r\n"
            b"HOSTDRV /VAEG Q > SYNTAX.TXT\r\n"
            b"if errorlevel 2 goto fail\r\nif not errorlevel 1 goto fail\r\n"
            b"ver set 5 0\r\nHOSTDRV /VAEG Q: > PROFILE.TXT\r\n"
            b"if errorlevel 2 goto fail\r\nif not errorlevel 1 goto fail\r\n"
            b"echo PASS>STATUS.TXT\r\ngoto end\r\n"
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
                    b"HOSTDRV: D: is in use or reserved\r\n"
                    b"HOSTDRV: E: is beyond LASTDRIVE; raise LASTDRIVE in CONFIG.SYS\r\n"
                    b"HOSTDRV: D: is in use or reserved\r\n"
                    b"HOSTDRV: no free drive letter; raise LASTDRIVE in CONFIG.SYS\r\n"
                    b"HOSTDRV: already installed\r\n"
                    b"HOSTDRV: not installed\r\n"
                    b"HDTEARDOWN PASS\r\n")
        print(text.decode("ascii", errors="replace").strip() or "HDTEARDOWN_NO_RESULT")
        if text != expected:
            print("HDTEARDOWN_FIXTURE_OUTPUT_MISMATCH")
            return 1
        for name, message in (
            ("SYNTAX", b"Usage: HOSTDRV /VAEG [X:] or HOSTDRV /VAEG /U\r\n"),
            ("PROFILE", b"HOSTDRV: unsupported DOS profile; MS-DOS 4.0 VA is required\r\n"),
        ):
            output = work / (name + ".TXT")
            if not output.is_file() or output.read_bytes() != message:
                print(f"HDTEARDOWN_{name}_OUTPUT_MISMATCH")
                return 1
        if proc.returncode or not status.is_file() or status.read_bytes().strip() != b"PASS":
            print("HDTEARDOWN_EXIT_STATUS_MISMATCH")
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()))
