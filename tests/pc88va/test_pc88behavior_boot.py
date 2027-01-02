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
import shutil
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

    def run_vaeg(self, name, script, *options, fdd1="none", code=0):
        out = self.dir / name
        out.mkdir()
        (out / "script").write_text("debug-script 1\nlimit-frame 4000\n" + script,
                                    encoding="utf-8", newline="\n")
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", HOME=str(out))
        done = subprocess.run(
            [str(VAEG), "--roms", str(self.dir / "roms"), "--cfg", str(out / "vaeg.ini"),
             "--bkupmem", str(out / "bkupmem.bin"), "--nowait", "--mute", "--windowed",
             "--fdd1", fdd1, "--fdd2", str(self.disk), "--debug-script", str(out / "script"),
             "--debug-output-dir", str(out), *options],
            env=env, cwd=out, capture_output=True, timeout=300, check=False)
        log = done.stderr.decode("utf-8", "replace")
        self.assertEqual(done.returncode, code, log)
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

    def test_basic_on_va_model(self):
        """88Behavior on the PC-88VA model, without its ROMs."""
        picture = self.dir / "va.png"
        self.run_vaeg("va", """wait-frame 600
input-line 10 screen 0:line(420,60)-(600,150),2,b
input-line 20 for i=1 to 3:line(i*6*7,100)-(i*6*7,120),2:next
input-line 30 circle(510,105),50,4
input-line run
wait-frame 2020
exit
""", "--model", "va", "--extra-machine", "88Behavior", "--n88-mode", "v2",
                      "--n88-clock", "8", "--screenshot", f"2000:{picture}")
        self.check_picture(picture)

    def pbios_folder(self):
        folder = self.dir / "roms" / "extra" / "pbios"
        folder.mkdir(parents=True)
        return folder

    def stand_in(self, folder):
        bundled = VAEG.parent / "extra" / "88Behavior"
        for name in ("n88", "n88_0", "n88_1", "n88_2", "n88_3", "n80", "disk"):
            shutil.copy(bundled / f"{name}.rom", folder)

    def test_state_while_motors_start(self):
        """The drive motors start at reset; a state from then is complete, and
        belongs to the VA model that saved it."""
        self.stand_in(self.pbios_folder())
        options = ("--extra-machine", "pbios", "--n88-mode", "v2", "--n88-clock", "8")
        out, _ = self.run_vaeg("save", "wait-frame 5\nsave-state early\nwait-frame 10\nexit\n",
                               "--model", "va2", *options)
        load = (f"resource early {out / 'early.state'}\nwait-frame 60\nload-state early\n"
                "wait-frame 90\nexit\n")
        self.run_vaeg("same", load, "--model", "va2", *options)
        _, log = self.run_vaeg("other", load, "--model", "va", *options, code=1)
        self.assertIn("M216_COMPATIBLE_ROM_MODEL_MISMATCH", log)

    def test_pbios_needs_disk_rom(self):
        folder = self.pbios_folder()
        self.stand_in(folder)
        (folder / "disk.rom").unlink()
        _, log = self.run_vaeg("nodisk", "wait-frame 10\nexit\n", "--extra-machine", "pbios")
        self.assertIn("WARNING: pbios:", log)

    def test_pbios_borrows_characters(self):
        """extra/pbios without characters gets those of the bundled set. The
        bundled BASIC stands in for pbios, which is not distributed here."""
        folder = self.pbios_folder()
        self.stand_in(folder)
        rows = []
        for machine in ("88Behavior", "pbios"):
            picture = self.dir / f"{machine}.png"
            self.run_vaeg(machine, "wait-frame 620\nexit\n", "--extra-machine", machine,
                          "--n88-mode", "v2", "--n88-clock", "8",
                          "--screenshot", f"600:{picture}")
            rows.append(read_png(picture)[-400:])
        self.assertGreater(sum(min(p) > 200 for row in rows[0] for p in row), 1000)
        self.assertEqual(rows[0], rows[1])

    @unittest.skipUnless(os.environ.get("VAEG_PBIOS_DIR"), "VAEG_PBIOS_DIR is not set")
    def test_pbios_boots_lsx(self):
        """LSX-Dodgers, from the repository's free disk, prints its prompt."""
        folder = self.pbios_folder()
        for name in ("n88.rom", "disk.rom"):
            shutil.copy(Path(os.environ["VAEG_PBIOS_DIR"]) / name, folder)
        disk = self.dir / "lsx.d88"
        shutil.copy(Path(__file__).resolve().parents[2] / "z80-measurement" / "images" /
                    "waitprb-lsx.d88", disk)
        for model, mode, clock in (("va2", "v2", "8"), ("va2", "v1s", "4"), ("va", "v2", "8")):
            with self.subTest(model=model, mode=mode):
                picture = self.dir / f"{model}-{mode}.png"
                self.run_vaeg(f"{model}-{mode}", "wait-frame 2420\nexit\n",
                              "--model", model, "--extra-machine", "pbios",
                              "--n88-mode", mode, "--n88-clock", clock,
                              "--screenshot", f"2400:{picture}", fdd1=str(disk))
                rows = read_png(picture)[-400:]
                white = [sum(min(p) > 200 for p in row) for row in rows]
                # Title, menu, a blank line and the two lines of the prompt.
                used = [any(white[y:y + 16]) for y in range(0, 96, 16)]
                self.assertEqual(used, [True, True, False, True, True, False])


if __name__ == "__main__":
    unittest.main()
