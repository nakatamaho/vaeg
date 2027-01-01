#!/usr/bin/env python3
# Copyright (c) 2027 Nakata Maho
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
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
# EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
# EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
# OF THE POSSIBILITY OF SUCH DAMAGE.
"""88Behavior started without any other ROM: BASIC, graphics, disk and state.

Usage: test_pc88behavior_boot.py VAEG
"""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

VAEG = Path(sys.argv.pop(1)).resolve()


def blank_disk():
    """An empty N88-BASIC 2D data disk (the format is in PC88Behavior's
    docs/spec/l3-disk-format.md)."""
    tracks = []
    for c in range(40):
        for h in range(2):
            track = b""
            for r in range(1, 17):
                data = b"\xff" * 256
                if (c, h, r) == (18, 1, 13):
                    data = bytes(256)
                elif (c, h) == (18, 1) and r >= 14:
                    data = b"\xff" * 74 + b"\xa0" * 2 + b"\xff" * 180
                track += struct.pack("<BBBBHBBB5xH", c, h, r, 1, 16, 0, 0, 0, 256) + data
            tracks.append(track)
    offsets = [0x2B0 + i * len(tracks[0]) for i in range(len(tracks))]
    offsets += [0] * (164 - len(tracks))
    size = 0x2B0 + sum(map(len, tracks))
    return bytes(28) + struct.pack("<165I", size, *offsets) + b"".join(tracks)


def read_png(path):
    """Rows of RGB tuples of an 8-bit RGB or RGBA PNG."""
    data = path.read_bytes()
    pos, idat = 8, b""
    while pos < len(data):
        size, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + size]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
        elif kind == b"IDAT":
            idat += body
        pos += size + 12
    step = {2: 3, 6: 4}[color]
    assert depth == 8
    raw, rows, above = zlib.decompress(idat), [], bytes(width * step)
    for y in range(height):
        start = y * (width * step + 1)
        line = bytearray(raw[start + 1:start + 1 + width * step])
        for i in range(len(line)):
            a = line[i - step] if i >= step else 0
            b = above[i]
            c = above[i - step] if i >= step else 0
            p = a + b - c
            nearest = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
            line[i] = (line[i] + (0, a, b, (a + b) // 2, nearest)[raw[start]]) & 255
        rows.append([tuple(line[i:i + 3]) for i in range(0, len(line), step)])
        above = line
    return rows


class Boot(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name)
        (self.dir / "roms").mkdir()
        self.disk = self.dir / "data.d88"
        self.disk.write_bytes(blank_disk())

    def run_vaeg(self, name, script, *options):
        out = self.dir / name
        out.mkdir()
        (out / "script").write_text("debug-script 1\nlimit-frame 4000\n" + script,
                                    encoding="utf-8", newline="\n")
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", HOME=str(out))
        done = subprocess.run(
            [str(VAEG), "--roms", str(self.dir / "roms"), "--cfg", str(out / "vaeg.ini"),
             "--bkupmem", str(out / "bkupmem.bin"), "--nowait", "--mute", "--windowed",
             "--fdd1", "none", "--fdd2", str(self.disk), "--debug-script", str(out / "script"),
             "--debug-output-dir", str(out), *options],
            env=env, cwd=out, capture_output=True, timeout=300, check=False)
        log = done.stderr.decode("utf-8", "replace")
        self.assertEqual(done.returncode, 0, log)
        return out, log

    def check_picture(self, path):
        """What the program draws: a red box, three red lines at multiples of
        6*7 and a green circle."""
        rows = read_png(path)
        # 640 x 400 below the menu bar; a 200-line dot is on the even raster.
        red, green = set(), set()
        for y, row in enumerate(rows[len(rows) - 400:]):
            for x, (r, g, b) in enumerate(row):
                if r > 200 and g < 40 and b < 40:
                    red.add((x, y))
                elif g > 200 and r < 40 and b < 40:
                    green.add((x, y))
        box = {(x, y) for y in (120, 300) for x in range(420, 601)}
        box |= {(x, y) for x in (420, 600) for y in range(120, 301, 2)}
        box |= {(x, y) for x in (42, 84, 126) for y in range(200, 241, 2)}
        self.assertEqual(red, box)
        self.assertEqual((min(x for x, y in green), max(x for x, y in green)), (460, 560))
        self.assertTrue({(460, 210), (560, 210)} <= green)
        self.assertFalse(any(490 < x < 530 and 190 < y < 230 for x, y in green))

    def test_basic_graphics_disk_state(self):
        out, log = self.run_vaeg("first", """wait-frame 600
input-line 10 screen 0:line(420,60)-(600,150),2,b
input-line 20 for i=1 to 3:line(i*6*7,100)-(i*6*7,120),2:next
input-line 30 circle(510,105),50,4
input-line save"2:test",a
wait-frame 2400
save-state mid
wait-frame 2410
exit
""")
        self.assertIn("starting the bundled 88Behavior", log)

        # The program is in the restored memory only.
        picture = self.dir / "state.png"
        self.run_vaeg("second", f"""resource mid {out / 'mid.state'}
wait-frame 30
load-state mid
wait-frame 60
input-line run
wait-frame 1020
exit
""", "--screenshot", f"1000:{picture}")
        self.check_picture(picture)

        # A new machine has it from the disk only.
        picture = self.dir / "load.png"
        self.run_vaeg("third", """wait-frame 600
input-line load"2:test",a
wait-frame 1200
input-line run
wait-frame 2020
exit
""", "--screenshot", f"2000:{picture}")
        self.check_picture(picture)

if __name__ == "__main__":
    unittest.main()
