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
"""Compare diagnostic medians; this is not a B1 qualification test."""

import argparse
import csv
from pathlib import Path
import sys

sys.dont_write_bytecode = True
import waitprb as wp


def rows(path, cell, build):
    parts = wp.split_sessions(wp.read_return(path.read_bytes()))
    rec, table = wp.session(parts[cell])
    if rec[16:20].hex() != build:
        raise ValueError(f'BUILD_MISMATCH: {cell:02}')
    return table


def medians(table):
    result = {}
    for bank, name, phase, address, valid, raw, reason in table:
        if raw == '-' and (reason == 'N/A' or (name == 'A64' and reason == 'NOT_RUN')):
            continue
        if not valid.startswith('5/'):
            raise ValueError(f'INCOMPLETE: {bank} {name} {phase}')
        result[bank, name, phase, address] = int(raw.split()[0].split('/')[1])
    return result


def dma(data, name, phase):
    return (data['no-dma', name, phase, '9000/6000'] /
            data['base', name, phase, '9000/6000'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('round', choices=['r1', 'r2'])
    parser.add_argument('hardware', type=Path, help='directory containing LABEL.d88')
    for arg in ('before', 'after'):
        parser.add_argument(arg, type=Path, help='directory containing NN/run.d88 per cell')
    args = parser.parse_args()
    r2 = args.round == 'r2'
    build = wp.R2_BUILD.lower() if r2 else '96f21f56'
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(['cell', 'metric', 'row', 'phase', 'address', 'hardware', 'before', 'after'])
    maxima = {}
    for label, cells in (wp.R2_DISKS if r2 else wp.R1_DISKS).items():
        machine = label.split('-')[0]
        for cell in cells:
            tables = [rows(args.hardware / (label + '.d88'), cell, build)]
            tables.extend(rows(root / f'{cell:02}/run.d88', cell, build)
                          for root in (args.before, args.after))
            data = list(map(medians, tables))
            keys = [set(d) for d in data]
            timer = {key for key in keys[1] if key[1] == 'A64'}
            if keys[1] != keys[2] or keys[0] not in (keys[1], keys[1] - timer):
                raise ValueError(f'ROW_MISMATCH: {cell:02}')
            for key in sorted(keys[1]):
                values = [d.get(key) for d in data]
                out.writerow([cell, *key, *values])
                if values[0] is None:
                    continue
                for stage, value in zip(('before', 'after'), values[1:]):
                    group = (machine, stage, key[2])
                    error = abs(value / values[0] - 1) * 100
                    maxima[group] = max(maxima.get(group, (-1,)), (error, cell, *key[:2]))
            if r2:
                costs = list(map(wp.r2_costs, tables))
                if any(len(c) != 8 for c in costs):
                    raise ValueError(f'Q2_INCOMPLETE: {cell:02}')
                for name in costs[0]:
                    out.writerow([cell, 'T', name, 'D', '', *(c[name][1] for c in costs)])
                for name in ('B', 'N', 'R', 'W'):
                    for phase in ('V', 'D'):
                        out.writerow([cell, 'off/on', name, phase, '',
                                      *(dma(d, name, phase) for d in data)])
    for group, (error, *key) in sorted(maxima.items()):
        print(*group, f'{error:.3f}%', *key, file=sys.stderr)


if __name__ == '__main__':
    main()
