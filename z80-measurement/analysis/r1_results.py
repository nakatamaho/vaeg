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
"""Render the M209 R1 diagnostic tables, joining by cell, not acquisition slot."""

import argparse
from pathlib import Path

import waitprb as w


def load(paths):
    cells = {}
    for path in paths:
        parts = w.split_sessions(w.read_return(path.read_bytes()))
        for cell, part in parts.items():
            rec, rows = w.session(part)
            w.require(rec[112:128] == w.R1_ID and rec[16:20].hex() == '96f21f56', 'R1_BUILD')
            w.require(cell not in cells, 'DUPLICATE_CELL')
            cells[cell] = rec, rows
    w.require(set(cells) == set(range(1, 23)), 'R1_CELLS')
    return cells


def sample(row):
    if row[5] == '-':
        return None, row[6]
    counts, spread = row[5].split()
    median = int(counts.split('/')[1])
    return median, f'{median} ({spread[1:-2]})'


def condition(rec):
    model = ('MA', 'mkII', 'VA', 'VA2')[rec[43]-1]
    if rec[43] < 3:
        mode = ('V1S', 'V1H', 'V2')[rec[44]-1]
        switch = 'MW' if rec[43] == 1 else 'SW1-7'
        setting = ('?', 'OFF', 'ON')[max(rec[46:48])]
        return f'{model} {mode} {4 << rec[45]} MHz {switch} {setting}'
    return f"{model} V{2 if rec[44] == 3 else 1} {('standard', 'high')[rec[45]]}"


def tables(hw, vaeg):
    summary = ['|Cell|Condition|B F H/E|B V/F % H/E|N F H/E|R F H/E|W F H/E|A64 H/E|',
               '|---|---|---:|---:|---:|---:|---:|---:|']
    effects = ['', '### MW / SW1-7: H F, 100 × (ON/OFF − 1)', '',
               '|Cells|B %|N %|R %|W %|', '|---|---:|---:|---:|---:|']
    detail = []
    for cell in sorted(hw):
        rec, rows = hw[cell]
        ref, other = vaeg[cell]
        w.require(rec[41:56] == ref[41:56] and [r[:4] for r in rows] == [r[:4] for r in other],
                  'COMPARISON_KEY')
        title = condition(rec)
        detail.extend(['', f'### {cell:02} {title}', '',
                       '|Row|F: H (S) / E (S) / E÷H|V: H (S) / E (S) / E÷H|D: H (S) / E (S) / E÷H|',
                       '|---|---|---|---|'])
        counts = {}
        for a, b in zip(rows, other):
            display, name, phase = a[:3]
            key = name if display == 'base' else '5C:' + name
            h, hs = sample(a)
            e, es = sample(b)
            counts[key, phase] = (h, e)
            ratio = f'{e/h:.4f}' if h and e else '—'
            text = f'{hs} / {es} / {ratio}'
            if phase == '-':
                detail.append(f'|A64 (64 frames)|{text}|—|—|')
            elif phase == 'F':
                detail.append(f'|{key}|{text}|')
            else:
                detail[-1] += text + '|'
        pairs = ['/'.join(map(str, counts[k, 'F'])) for k in ('B', 'N', 'R', 'W')]
        if cell <= 14:
            values = [counts[k, 'F'][0] for k in ('B', 'N', 'R', 'W')]
            if cell % 2:
                off = values
            else:
                changes = [f'{100*(y/x-1):.2f}' for x, y in zip(off, values)]
                effects.append(f'|{cell-1:02}→{cell:02}|' + '|'.join(changes) + '|')
        share = '/'.join(f'{100*v/f:.2f}' for v, f in zip(counts['B', 'V'], counts['B', 'F']))
        timer = '/'.join(str(x or '—') for x in counts.get(('A64', '-'), (None, None)))
        summary.append(f'|{cell:02}|{title}|{pairs[0]}|{share}|' + '|'.join(pairs[1:]) + f'|{timer}|')
    return '\n'.join(summary + effects + detail)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--hw', nargs=6, type=Path, required=True)
    parser.add_argument('--vaeg', nargs=6, type=Path, required=True)
    args = parser.parse_args()
    print(tables(load(args.hw), load(args.vaeg)))
