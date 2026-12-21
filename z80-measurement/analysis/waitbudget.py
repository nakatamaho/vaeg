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
"""Enumerate the assembled Timer A loop, NOT a hardware service guarantee."""

import argparse
from fractions import Fraction
from math import ceil
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build
from waitplan import SOURCE


def paths(data, symbols):
    # (bytes,T); JP cc has equal cost on both edges. A changed or unknown
    # opcode, loop or branch target must invalidate the budget, not cost 0.
    costs = {x: (1, 4) for x in (0x78, 0x7a, 0x7c, 0xb1, 0xb3, 0xb5, 0xd9)}
    costs.update({x: (1, 6) for x in (0x0b, 0x13, 0x23)})
    costs.update({0xdb: (2, 11), 0xd3: (2, 11), 0x3e: (2, 7), 0xe6: (2, 7),
                  0xee: (2, 7), 0x11: (3, 10), 0x3a: (3, 13), 0x32: (3, 13),
                  0xcb47: (2, 8), 0xdd23: (2, 10)})
    costs.update({x: (3, 19) for x in (0xdd71, 0xdd72, 0xdd73, 0xdd74, 0xdd75)})
    start = symbols['sample']
    failures = {symbols[k] for k in ('overflow', 'late', 'watchdog')}
    pending = [(start, 0, None)]
    while pending:
        pc, t, confirm = pending.pop()
        if pc in failures:
            continue
        if (pc == start and t) or pc == symbols['stop']:
            yield t, confirm
            continue
        if not start <= pc < symbols['watchdog']:
            raise ValueError('WAIT_CLOCK_PC')
        i = pc - 0x9000
        op = data[i]
        if op in (0xca, 0xc2, 0xc3):
            target = int.from_bytes(data[i+1:i+3], 'little')
            if target <= pc and target != start:
                raise ValueError('WAIT_CLOCK_BRANCH')
            pending.append((target, t+10, confirm))
            if op != 0xc3:
                pending.append((pc+3, t+10, confirm))
        else:
            if op in (0xdd, 0xcb):
                op = op * 256 + data[i+1]
            size, cost = costs[op]
            if op == 0xdb and symbols['send'] <= pc < symbols['vpoll']:
                # Include the subsequent AND/JP in confirmation latency.
                confirm = t + cost + 17
            pending.append((pc+size, t+cost, confirm))


def budget(assembler):
    asm = build.validate_assembler(assembler)
    from zexbuild import assemble_with_symbols
    data, sym = assemble_with_symbols((SOURCE/'waitclock.asm').read_text('ascii'), asm, 'waitclock')
    routes = list(paths(data, sym))
    longest = max(t for t, _ in routes)
    empty = max(t for t, c in routes if c is None)
    verify = max(c for _, c in routes if c is not None)
    return longest, empty, verify


def tolerance(ticks, path_t, rate):
    q = Fraction(144000000, 7987200)
    # One whole IN of slack for the position of a sample within its instruction.
    p = Fraction(path_t+11, rate)
    percent = Fraction(1, 10) + 100 * ((ticks+2)*q+2*p) / 960000
    return ceil(100 * percent) / 100


def sample_table(directory, longest, empty, verify):
    """Do not use apparent frame durations to estimate a worst-case local rate."""
    from analysis.waitprb import Disk, require, session, word
    yield '# Timer A — BLOCKED, not a hardware tolerance'
    yield ''
    yield 'A/64 in us uses the nominal oscillator hypothesis; it is not Fref.'
    yield 'The conditional percentages require r T/us on every short path, including stalls.'
    yield ''
    yield '|Cell|Exit|A32/64 us|A64/64 us|A128/64 us|IF r ≥|Service us|p us|Conditional % 32/64/128|'
    yield '|' + '---|'*9
    tag = None
    for cell in range(1, 23):
        path = directory/f'{cell:02}'
        if cell in (13, 14) or not (path/'run.d88').exists():
            state = 'J/RTC required' if cell in (13, 14) else 'NOT_RUN'
            yield f'|{cell:02}|-|-|-|-|-|-|-|{state}|'
            continue
        status = int((path/'exit').read_text('ascii'))
        rec, _ = session(Disk((path/'run.d88').read_bytes(), readback=True).files())
        require(rec[112:128] == b'WAITPRB1-VAQA-01' and rec[42] == cell, 'TIMER_CASE')
        require(tag in (None, rec[16:20]), 'MIXED_BUILD')
        tag = rec[16:20]
        estimates = []
        for group, ticks in enumerate((32, 64, 128)):
            start, size = (word(rec, 128+64*group+i) for i in (12, 14))
            samples = []
            for offset in range(start, start+96*size, 96):
                if not word(rec, offset+8):
                    break
                first = int.from_bytes(rec[offset+28:offset+32], 'little')
                last = int.from_bytes(rec[offset+32:offset+36], 'little')
                samples.append((last-first)*ticks*Fraction(144000000, 7987200*64))
            estimates.append(f'{float(min(samples)):.2f}–{float(max(samples)):.2f}'
                             if len(samples) == 5 else 'INCOMPLETE')
        line = f'|{cell:02}|{status}|' + '|'.join(estimates)
        if rec[43] == 1:
            rate = (2, 4)[rec[45]]
            pct = '/'.join(f'{tolerance(t, longest, rate):.2f}' for t in (32, 64, 128))
            yield line + f'|{rate}|{(empty+verify+11)/rate}|{(longest+11)/rate}|{pct}|'
        else:
            yield line + '|-|∞|∞|compatibility and trap bounds missing|'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assembler')
    parser.add_argument('--clock-dir', type=Path, help='NN/{run.d88,exit} from a single vaeg-clock-qa build')
    args = parser.parse_args()
    longest, empty, verify = budget(args.assembler)
    if args.clock_dir:
        print('\n'.join(sample_table(args.clock_dir, longest, empty, verify)))
        sys.exit(0)
    print(f'poll={longest}T no-flag={empty}T clear={verify}T')
    for rate in (2, 4):
        print(f'IF >= {rate} T/us locally: service <= {(empty+verify+11)/rate} us; '
              f'p <= {(longest+11)/rate} us; 32/64/128 tick conditional %:',
              *(tolerance(n, longest, rate) for n in (32, 64, 128)))
    print('BLOCKED: device, DMA, frequency and independent reference bounds not established')
