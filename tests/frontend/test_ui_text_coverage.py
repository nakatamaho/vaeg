#!/usr/bin/env python3
# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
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
"""Every Japanese text of the GUI has an entry in ui_text.cpp."""

import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
JAPANESE = re.compile("[\u3040-\u30ff\u4e00-\u9fff\uff61-\uff9f]")
LITERAL = r'"(?:\\.|[^"\\\n])*"'
LITERALS = LITERAL + r"(?:\s*" + LITERAL + ")*"
STATIC_TABLE = re.compile(r"static const (?:char|struct|CpuClockPreset)\b[^;]*?=\s*\{.*?\};", re.S)


def read(path):
    text = (ROOT / path).read_text(encoding="utf-8")
    return re.sub(r"/\*.*?\*/|(?m:^\s*//[^\n]*$)", "", text, flags=re.S).replace("\\\n", "\n")


def join(literals):
    return "".join(part[1:-1] for part in re.findall(LITERAL, literals))


def entries():
    pattern = r"\{(" + LITERALS + r"),\s*" + LITERALS + r"\}"
    return {join(key) for key in re.findall(pattern, read("sdl2/gui/ui_text.cpp"))}


def japanese(texts):
    return {text for text in map(join, texts) if JAPANESE.search(text)}


def functions(source, names):
    for name in names:
        match = re.search(r"^static [^\n;]*\b" + name + r"\([^;{}]*\)\s*\{\n.*?^\}", source,
                          re.S | re.M)
        if match is None:
            raise AssertionError("UI_TEXT_FUNCTION_MISSING: " + name)
        yield name, match.group(0)


class Coverage(unittest.TestCase):
    def setUp(self):
        self.entries = entries()
        self.gui = read("sdl2/gui/gui.cpp")

    def check(self, texts):
        self.assertTrue(texts, "UI_TEXT_NOTHING_FOUND")
        self.assertEqual(sorted(texts - self.entries), [], "UI_TEXT_MISSING_ENTRY")

    def test_looked_up_literals(self):
        self.check(japanese(re.findall(r"\bTR\(\s*(" + LITERALS + r")\s*\)", self.gui)))

    def test_dip_switches(self):
        self.check(japanese(re.findall(LITERALS, read("sdl2/dipsw.c"))))

    def test_menu_functions(self):
        """No menu text bypasses the lookup; static tables are looked up later."""
        names = set(re.findall(r"^static [^\n;]*\b(draw_\w*menu)\(", self.gui, re.M))
        names -= {"draw_language_menu"}  # deliberately in both languages
        self.assertGreater(len(names), 20, "UI_TEXT_NOTHING_FOUND")
        for name, body in functions(self.gui, sorted(names)):
            tables = "\n".join(STATIC_TABLE.findall(body))
            texts = japanese(re.findall(LITERALS, tables))
            self.assertEqual(sorted(texts - self.entries), [], "UI_TEXT_MISSING_ENTRY " + name)
            rest = re.sub(r"\bTR\(\s*" + LITERALS + r"\s*\)", "", STATIC_TABLE.sub("", body))
            self.assertEqual(sorted(japanese(re.findall(LITERALS, rest))), [],
                             "UI_TEXT_NOT_LOOKED_UP " + name)

    def test_whole_gui(self):
        """Dialogs and status texts too; self-tests keep the Japanese ones."""
        excluded = (r"^[a-zA-Z][^\n;=]*?\b(?:\w*_selftest|draw_language_menu|load_gui_font)"
                    r"\([^;{}]*\)\s*\{\n.*?^\}")
        for path in ("sdl2/gui/gui.cpp", "sdl2/dropmedia.cpp", "sdl2/machine_status.c",
                     "sdl2/kbdmap.c", "sdl2/mode_label.c"):
            source = re.sub(excluded, "", read(path), flags=re.S | re.M)
            source = re.sub(r"fprintf\(stderr.*?;", "", source, flags=re.S)
            texts = japanese(re.findall(LITERALS, source))
            if path.endswith("mode_label.c"):  # only the parts of "V1 標準" and so on
                self.assertEqual(texts, {"標準", "ﾊｲｽﾋﾟｰﾄﾞ"})
                texts = {mode + " " + text for mode in ("V1", "V2") for text in texts}
            self.check(texts)
            looked_up = STATIC_TABLE.sub("", source)
            looked_up = re.sub(r"static constexpr char \w+\[\] =[^;]*;|"
                               r"for \(const char \*label : \{.*?\}\)", "", looked_up, flags=re.S)
            looked_up = re.sub(r"\b(?:TR|ui_text)\(\s*" + LITERALS + r"\s*\)", "", looked_up)
            if path.endswith(("gui.cpp", "dropmedia.cpp", "machine_status.c")):
                self.assertEqual(sorted(japanese(re.findall(LITERALS, looked_up))), [],
                                 "UI_TEXT_NOT_LOOKED_UP " + path)


if __name__ == "__main__":
    unittest.main()
