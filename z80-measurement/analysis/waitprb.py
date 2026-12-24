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
"""Validate WAITPRB diagnostic volumes and render raw, never qualified, counts."""

import argparse
from binascii import crc_hqx
from fractions import Fraction
from itertools import product
from pathlib import Path
import re
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from lsx_fat import Disk
from waitplan import R2_BUILD, R2_DISKS, R2_ID, r2_books
from waitplan import R1_DISKS, R1_ID, r1_books, CLOCKS, DIRECT, DISPLAYS, INTERVALS, REASONS, ROWS, books, placement


class Invalid(ValueError):
    def __init__(self, code):
        self.code = 'WPRB_' + code
        super().__init__(self.code)


def require(condition, code):
    if not condition:
        raise Invalid(code)


def word(buf, offset):
    return struct.unpack_from('<H', buf, offset)[0]


def crc(buf):
    return crc_hqx(buf, 0xffff)


def stats(runs, group, interval, timer=False):
    batch, attempt, valid = 1, 0, []
    wide = False
    for index, run in enumerate(runs, 1):
        if len(valid) == 5:
            require(wide and batch == 1, 'EXTRA_TRIAL')
            batch, attempt, valid = 2, 0, []
        attempt += 1
        require(attempt <= 7 and run[:5] == bytes([2 if timer else 1, group, interval, batch, attempt])
                and word(run, 14) == index, 'TRIAL_ORDER')
        reason = word(run, 6)
        if timer:
            require(reason in (0, 1, 5, 6, 8) and run[5] == int(not reason), 'TIMER_STATE')
            if reason in (1, 5, 6):
                require(not any(run[8:14]+run[16:]), 'TIMER_ABORT')
                continue
            require(run[8:14] == bytes.fromhex('1f0300002020') and
                    struct.unpack_from('<III', run, 16) == (64, 64, 64), 'TIMER_EDGES')
            start, end = struct.unpack_from('<II', run, 28)
            require(word(run, 48) and word(run, 52) and not any(run[36:48]+run[50:52]+run[54:])
                    and (start < end <= 65535) == (not reason), 'TIMER_SAMPLE')
            if not reason:
                valid.append(end-start)
                if len(valid) == 5:
                    valid.sort()
                    wide = 20 * (valid[4] - valid[0]) > valid[2]
            continue
        require(reason in (0, 1, 2, 5, 8) and run[5] == int(not reason), 'TRIAL_STATE')
        frames, sync, v, xv, pv, d, xd, pd = struct.unpack_from('<8I', run, 16)
        require(max(sync, v, d) <= 65535 and (pv, pd) == (v, d) and
                (xv, xd) == (int(bool(v)), int(bool(d))), 'BOUNDARY')
        presence = 2 * bool(sync) + 28 * bool(v) + 224 * bool(d) + int(reason not in (1, 2))
        require(int.from_bytes(run[8:12], 'little') == presence, 'PRESENCE')
        if not reason:
            require(sync and (bool(v), bool(d)) == (interval != 3, interval != 2) and
                    (frames, run[12], run[13]) == (int(interval == 1), 0 if interval == 3 else 32,
                                                  0 if interval == 2 else 32), 'PHASE')
            count = v - xv + d - xd
            require(0 < count <= 65535, 'COUNT')
            valid.append(count)
            if len(valid) == 5:
                valid.sort()
                wide = 20 * (valid[4] - valid[0]) > valid[2]
    require(not runs or len(valid) == 5 or attempt == 7 or (not timer and reason in (5, 8)), 'INCOMPLETE_SET')
    require(not (len(valid) == 5 and wide and batch == 1), 'MISSING_REPEAT')
    return valid, wide


def clock_counts(g, runs, group):
    """Check emulator fixture RUNs. Even completed samples lack a poll bound."""
    reg = (0xf8, 0xf0, 0xe0)[group]
    ports = bytes([0x44, 0x27, 0x45, 0x30, 0x44, 0x24, 0x45, reg,
                   0x44, 0x25, 0x45, 0, 0x44, 0x27, 0x45, 5])
    require(g[29:47] == b'\x01\x08' + ports and word(g, 4) == 0x9000, 'TIMER_SETUP')
    counts = []
    for n, run in enumerate(runs, 1):
        require(run[:6] == bytes([2, group, 0, 1, n, 0]) and word(run, 14) == n, 'TIMER_ORDER')
        reason = word(run, 6)
        if not word(run, 8):
            require(n == len(runs) and reason == g[11] and reason in (1, 5, 6)
                    and not any(run[16:]), 'TIMER_ABORT')
            counts.append(f'error:{REASONS[reason]}')
            break
        require(reason == 6 and run[8:14] == bytes.fromhex('1f0300002020') and
                struct.unpack_from('<III', run, 16) == (64, 64, 64), 'TIMER_EDGES')
        start, end = struct.unpack_from('<II', run, 28)
        require(start <= end and word(run, 48) and word(run, 52) and
                not any(run[36:48] + run[50:52] + run[54:]), 'TIMER_SAMPLE')
        counts.append(str(end-start))
    else:
        require(len(runs) == 5 and g[11] == 6, 'TIMER_COUNT')
    return 'A/64 frames: ' + ', '.join(counts)


LEGACY_TEXT_BUILDS = ('d9283151', '12d365c9')
PRE_V2_BUILDS = LEGACY_TEXT_BUILDS + ('96f21f56', 'd9e4d49d')


def basic_v2(rec):
    # REC +58..59 and +111 straddle the existing identity and J samples.
    raw = rec[58:60] + rec[111:112]
    present = (rec[43] != 2 and not rec[62] & 0x80 and
               not (rec[112:128] == R1_ID and rec[16:20].hex() in PRE_V2_BUILDS))
    expected = b'2.3' if rec[43] == 1 else b'2.4'
    require(raw == (expected if present else bytes(3)), 'V2_REVISION')
    return raw.decode('ascii') if present else ''


def text_ram(rec):
    if rec[43] == 2:
        return 'N/A'
    if rec[16:20].hex() in LEGACY_TEXT_BUILDS:
        return 'main (legacy, inferred)' if not rec[50] or rec[63] & 16 else 'unknown (legacy)'
    return 'high-speed' if rec[50] else 'main'


def row_address(rec, name):
    if rec[112:128] == R1_ID and name in ('TR', 'TW') and rec[43] != 2:
        relocated = not rec[50] and rec[16:20].hex() == 'd9283151'
        return 0x9000, 0xc158 if relocated else 0xf3c8
    return placement(name)


def j_samples(rec):
    return list(struct.iter_unpack('<HH', rec[86:106]))


def count_range(row):
    lo, _, hi = map(int, row[5].split()[0].split('/'))
    return lo-1, hi+1


def ratio_range(a, b):
    return Fraction(a[0], b[1]), Fraction(a[1], b[0])


def band(interval, center, tolerance):
    lo, hi = interval
    if center-tolerance <= lo and hi <= center+tolerance:
        return 'WITHIN'
    if hi < center-tolerance or lo > center+tolerance:
        return 'OUTSIDE'
    return 'STRADDLES'


def j_summary(rec, rows):
    """Keep a failed clock diagnostic distinct from corrupt media."""
    yield from j_checks(rec, rows)
    yield 'Q1 INCONCLUSIVE: INT2_INDEPENDENCE_UNPROVEN (conditional diagnostics only)'


def j_checks(rec, rows):
    samples = j_samples(rec)
    yield 'INT2 J/H (128 frames each): ' + ', '.join(f'{j}/{h}' for j, h in samples)
    if rec[85]:
        yield 'INT2 INCONCLUSIVE: ' + ('TIMEOUT' if rec[85] == 1 else 'UNEXPECTED_VECTOR')
        return
    if not all(1100 <= j <= 1500 and 0 < h < j for j, h in samples):
        yield 'INT2 INCONCLUSIVE: RANGE'
        return
    for column in zip(*samples):
        if 20 * (max(column) - min(column)) > sorted(column)[2]:
            yield 'INT2 INCONCLUSIVE: SPREAD'
            return
    total, high = map(sum, zip(*samples))
    ms = 1000 / (600 * 128 * len(samples))
    yield 'INT2 H/J: ' + ', '.join(f'{100*h/j:.3f}%' for j, h in samples)
    yield f'INT2 conditional F={total*ms:.4f} ms V={high*ms:.4f} ms V/F={100*high/total:.3f}%'
    # Check every group, not just aggregate occupancy. A wide phase mask
    # can rule out some locks but cannot establish independent oscillators.
    masks = rec[106:111]
    yield 'INT2 High phase masks: ' + masks.hex(' ')
    if any(bin(m).count('1') < 4 or not m & 1 for m in masks):
        yield 'INT2 INCONCLUSIVE: PHASE_LOCK_SUSPECTED'
    (jl, jh), (hl, hh) = [(min(c)-1, max(c)+1) for c in zip(*samples)]
    if rec[43] == 1:
        a64 = rows[0]
        if a64[1] != 'A64' or a64[-1] != 'POLL_BOUND' or not a64[4].startswith('5/'):
            yield 'INT2 INCONCLUSIVE: A64_MISSING'
        else:
            # A64: 64 ticks per overflow over 64 frames, 144/7987200 s per tick.
            scale = Fraction(144*600*128, 7987200)
            bounds = tuple(v*scale for v in ratio_range(count_range(a64), (jl, jh)))
            status = band(bounds, 1, Fraction(3, 100))
            yield f'A64/INT2 F: {float(bounds[0]):.4f}…{float(bounds[1]):.4f} {status}'
            if status != 'WITHIN':
                yield 'INT2 INCONCLUSIVE: A64_' + ('MISMATCH' if status == 'OUTSIDE' else status)
    b = {r[2]: count_range(r) for r in rows if r[:2] == ('no-dma', 'B') and
         r[4].startswith('5/') and r[6] == 'NO_INDEPENDENT_REF'}
    if set(b) != {'F', 'V', 'D'} or min(lo for lo, _ in b.values()) <= 0:
        yield 'INT2 INCONCLUSIVE: DMA_B_MISSING'
        return
    closure = ratio_range(b['F'], tuple(v+d for v, d in zip(b['V'], b['D'])))
    status = band(closure, 1, Fraction(3, 100))
    if status != 'WITHIN':
        yield 'INT2 INCONCLUSIVE: DMA_B_CLOSURE_' + status
    low, high = ratio_range(b['V'], b['F'])
    delta = Fraction(hl, jh)-high, Fraction(hh, jl)-low
    status = band(delta, 0, Fraction(1, 100))
    yield (f'DMA stopped B V/F={float(low)*100:.3f}…{float(high)*100:.3f}% '
           f'H/J minus B={float(delta[0])*100:+.3f}…{float(delta[1])*100:+.3f} pp {status}')
    if status != 'WITHIN':
        yield 'INT2 INCONCLUSIVE: DMA_B_RATIO_' + status


def dma_summary(rows):
    counts = {r[:3]: count_range(r) for r in rows
              if r[4].startswith('5/') and r[6] == 'NO_INDEPENDENT_REF'}
    for name in ('B', 'R', 'W'):
        values = []
        for phase in ('V', 'D'):
            off = counts.get(('no-dma', name, phase))
            on = counts.get(('base', name, phase))
            if not off or not on or min(off[0], on[0]) <= 0:
                values.append(f'{phase}=INCONCLUSIVE')
                continue
            bounds = ratio_range(off, on)
            status = band(bounds, 1, Fraction(5, 100))
            values.append(f'{phase}={float(bounds[0]):.4f}…{float(bounds[1]):.4f} {status}')
        yield f'{name} DMA off/on throughput (vs 1±5%): ' + ' '.join(values)


def r2_costs(rows):
    """D-only effective waits. Reuse the same N count in both differences."""
    counts = {}
    for display, name, phase, _, valid, result, reason in rows:
        if display == 'no-dma' and phase == 'D' and valid.startswith('5/') and reason == 'NO_INDEPENDENT_REF':
            lo, med, hi = map(int, result.split()[0].split('/'))
            if lo > 1:
                counts[name] = (lo-1, med, hi+1)
    if not {'N', 'A'} <= counts.keys() or counts['A'][2] >= counts['N'][0]:
        return {}
    estimates = {}
    for name, ref, nominal in [('N', 'B', 4), ('P', 'N', 3), ('R', 'N', 3), ('W', 'N', 3),
                               ('RH', 'N', 3), ('WH', 'N', 3), ('I40', 'P', 4), ('I31', 'P', 4)]:
        keys = sorted({'A', 'N', name, ref})
        if not counts.keys() >= set(keys):
            continue

        def cost(n):
            return 7 * (1/n[name] - 1/n[ref]) / (1/n['A'] - 1/n['N']) - nominal

        central = cost({k: counts[k][1] for k in keys})
        corners = [cost(dict(zip(keys, values))) for values in product(*(counts[k][::2] for k in keys))]
        estimates['M1' if name == 'N' else name] = (min(corners), central, max(corners))
    return estimates


def r2_pairs(parts):
    """Switch pairs on a single validated disk, regardless of physical slot order."""
    for cell in sorted(parts):
        if not cell % 2 or cell+1 not in parts:
            continue
        rec, off_rows = session(parts[cell])
        if rec[112:128] != R2_ID:
            continue
        on_rec, on_rows = session(parts[cell+1])
        require(on_rec[112:128] == R2_ID, 'COMPARISON_KEY')
        off, on = r2_costs(off_rows), r2_costs(on_rows)
        yield f'\nCells {cell:02}/{cell+1:02}: conditional effective T (no-dma D); not absolute bus timings.'
        yield '| Access | OFF | ON | ON−OFF | Range | Nearest T |'
        yield '|---|---:|---:|---:|---|---|'
        for key in ('M1', 'P', 'R', 'W', 'RH', 'WH', 'I40', 'I31'):
            if key not in off or key not in on:
                yield f'| {key} | — | — | — | — | INCONCLUSIVE |'
                continue
            a, b = off[key], on[key]
            lo, delta, hi = b[0]-a[2], b[1]-a[1], b[2]-a[0]
            nearest = round(delta)
            verdict = nearest if nearest-0.5 < lo and hi < nearest+0.5 else 'INCONCLUSIVE'
            yield f'| {key} | {a[1]:.3f} | {b[1]:.3f} | {delta:+.3f} | {lo:+.3f}…{hi:+.3f} | {verdict} |'


def has_crtc_status(rec):
    return rec[112:128] == R2_ID and rec[16:20] == bytes.fromhex(R2_BUILD)


def decode(rec, log, number):
    require(len(rec) == 6144 and len(log) == 1024, 'LENGTH')
    require(crc(rec[:-2]) == word(rec, 6142), 'REC_CRC')
    require(crc(log) == word(rec, 30), 'LOG_CRC')
    require(rec[:6] == b'WPRB\x01\x00' and rec[53:56] == b'\x01\x01\x01', 'VERSION')
    require(rec[26] == number and word(rec, 24) == 1, 'NUMBER')
    machine = rec[43]
    require(1 <= machine <= 4 and rec[44] in (1, 2, 3) and rec[45] <= 1 and
            rec[46:48] in (b'\x01\0', b'\x02\0', b'\0\x01', b'\0\x02', b'\0\0'), 'IDENT')
    qa = rec[112:128] == b'WAITPRB1-VAQA-01'
    r2 = rec[112:128] == R2_ID
    if r2:
        require(rec[16:20] == bytes.fromhex('CF8BD840') or has_crtc_status(rec), 'R2_BUILD')
        require(rec[85] in (0, 1, 2) and
                all(h <= j for j, h in j_samples(rec)), 'INT2_SAMPLE')
    r1 = r2 or rec[112:128] == R1_ID
    require(r1 or qa or rec[112:128] in (b'WAITPRB1-DIAG-01', b'WAITPRB1-DIAG-02'), 'PLAN_ID')
    plan = (r2_books if r2 else r1_books if r1 else books)(machine == 2)
    book = word(rec, 20)
    require(1 <= book <= (len(plan) if r1 else 1 if qa else 19) and word(rec, 22) == len(plan), 'PLAN')
    display, groups = plan[book-1]
    require(rec[27] == len(groups), 'GROUP_COUNT')
    lines = [f'WAITPRB 1 {rec[16:20].hex().upper()} {rec[8:16].hex().upper()}:{number:02} BOOK/MEDIA {book:02X}/01',
             ' '.join(data.hex().upper() for data in (rec[28:30], rec[42:51], rec[60:74]))]
    if r1:
        require(rec[80:84] in {k.encode().ljust(4) for k in (R2_DISKS if r2 else R1_DISKS)}, 'DISK_LABEL')
        require(rec[84] == 1, 'AUTO')
        lines[0] = lines[0].replace('WAITPRB 1 ', rec[112:128].decode().strip() + ' ') + ' ' + rec[80:84].decode()
        lines[1] += ' AUTO'
        v2 = basic_v2(rec)
    cursor, total, rows = 512, 0, []
    for i, (row, profile) in enumerate(groups):
        g = rec[128+64*i:192+64*i]
        pc, hl, sp = struct.unpack_from('<HHH', g, 4)
        require(g[0] == row and g[2] == display and sp == 0x97f0 and not g[10], 'GROUP')
        require(word(g, 12) == cursor, 'OFFSET')
        size = word(g, 14)
        timer = (qa or r1) and 128 <= row < 131 and size > 0
        stride = 96 if timer else 48
        require(size <= (5 if timer and qa else 14) and cursor + size * stride <= 6142, 'RUN_COUNT')
        if row < 128:
            name = ROWS[row-1]
            text = r1 and name in ('TR', 'TW')
            addr = row_address(rec, name)
            if text and rec[16:20].hex() not in LEGACY_TEXT_BUILDS:
                backing = 0 if machine == 2 else 1 + rec[50]
                require(g[60] == backing and g[61] == (rec[63] if backing == 2 else 0), 'TEXT_RAM')
            require(g[3] == profile and g[1] == (2 if name.startswith(('C', 'H')) else 1)
                    and (pc, hl) == addr, 'PLACEMENT')
            if text and machine == 2:
                require(not size and g[11] == 15, 'APPLICABILITY')
            elif r1 and not r2 and display and not size:
                require(g[11] == 9, 'MAP_GATE')
            elif r1 or name in DIRECT:
                require(size and g[11] in (5, 8, 10, 14), 'APPLICABILITY')
            else:
                require(not size and g[11] == 9, 'APPLICABILITY')
        else:
            name = CLOCKS[row-128] if row < 136 else ('single' if row == 136 else 'cumulative')
            stopped = (1, 3, 5, 6, 10, 12, 14) if qa else (1, 3, 10, 12, 14)
            require(g[63] == profile and (timer or (not size and g[11] in stopped)), 'CLOCK_GATE')
        runs = [rec[k:k+stride] for k in range(cursor, cursor+stride*size, stride)]
        if r1 and row == 129:
            require(timer and (pc, hl) == (0x9000, 0) and g[3] == 0 and
                    g[29:47] == bytes.fromhex('010844274530442445f04425450044274505'), 'TIMER_SETUP')
            valid, wide = stats(runs, i, 0, timer=True)
            require(g[11] == (14 if len(valid) < 5 else 8 if wide else 6), 'TIMER_RESULT')
        else:
            valid, wide = ([], False) if timer else stats(runs, i, profile)
            if r1 and size:
                reason = word(runs[-1], 6)
                expected = (8 if wide else 10) if len(valid) == 5 else (reason if reason in (5, 8) else 14)
                require(g[11] == expected, 'ROW_RESULT')
                require(r2 or not display or not rec[63] & 0x40, 'MAP_GATE')
        cursor += stride*size
        total += size
        lines.append(f'ROW {row:02X} {g[3]:02X} {pc:04X} {hl:04X} {len(valid):02X}/{size:02X} REASON {g[11]:02X}')
        if display and has_crtc_status(rec):
            require(sum(word(run, 6) != 1 for run in runs) <= g[17] <= size
                    and (g[17] or not g[16]), 'CRTC_RESUMES')
            lines[-1] += f' LAST51/N {g[16]:02X}/{g[17]:02X}'
        result = clock_counts(g, runs, i) if timer and qa else '-'
        if len(valid) == 5:
            lo, _, med, _, hi = valid
            require(not wide or g[11] == 8, 'SPREAD')
            lines.append(f'MIN MED MAX {lo:04X} {med:04X} {hi:04X} S%=100*{hi-lo:04X}/{med:04X}')
            result = f'{lo}/{med}/{hi} ({100*(hi-lo)/med:.3f}%)'
        else:
            lines.append('')
        rows.append((DISPLAYS[display], name, INTERVALS[g[3]], f'{pc:04X}/{hl:04X}',
                     f'{len(valid)}/{size}', result, REASONS[g[11]]))
    if qa and total:
        require(machine != 2, 'TIMER_MODEL')
        active = True
        for i in range(3):
            g = rec[128+64*i:192+64*i]
            require(bool(word(g, 14)) == active, 'TIMER_SEQUENCE')
            if active:
                last = word(g, 12) + 96 * (word(g, 14)-1)
                active = bool(word(rec, last+8))
    require(total == word(rec, 28) and cursor == word(rec, 6), 'END')
    require(not any(rec[cursor:6142]) and not any(rec[128+64*len(groups):512]), 'PADDING')
    lines += [''] * (14-len(lines)) + [f'BLOCKED TIME BASE / INCOMPLETE NEXT {book+1:02X}',
                                      'DIAGNOSTIC ONLY - NOT B1']
    if r1:
        lines[-2] = f'CONDITIONAL / NEXT {book+1:02X}'
        if v2:
            require(rec[66:70] == b'1.9\r', 'REVISION')
            lines[-1] += f' EVIDENCE BASIC={rec[66:69].decode()} V2={v2} ({v2.encode().hex().upper()})'
    require(log == ''.join(line.ljust(62) + '\r\n' for line in lines).encode('ascii'), 'SUMMARY')
    return book, rows


def pair_numbers(files):
    pairs = sorted({int(m[1]) for key in files if (m := re.fullmatch(r'WP(\d\d)\.(REC|LOG)', key))})
    require(pairs, 'NO_RESULTS')
    return pairs


def diagnostic_books(files):
    pairs = pair_numbers(files)
    volumes = {}
    identity = None
    for n in pairs:
        stem = f'WP{n:02}'
        require(stem+'.REC' in files and stem+'.LOG' in files, 'HALF_PAIR')
        rec = files[stem+'.REC']
        book, rows = decode(rec, files[stem+'.LOG'], n)
        require(book not in volumes, 'DUPLICATE')
        key = rec[8:20] + rec[32:128]
        require(identity in (None, key), 'SESSION')
        identity = key
        volumes[book] = rows
    require(set(volumes) == set(range(1, max(volumes)+1)), 'GAP')
    qa = rec[112:128] == b'WAITPRB1-VAQA-01'
    r1 = rec[112:128] in (R1_ID, R2_ID)
    started = r1 or volumes[1][0][-1] == 'NO_INDEPENDENT_REF' or (qa and word(rec, 28) > 0)
    require(started or len(volumes) == 1, 'STOPPED')
    if r1:
        require('WPMEDIA.ID' in files, 'MEDIA_ID')
    if 'WPMEDIA.ID' in files:
        ticket = files['WPMEDIA.ID']
        suffix = rec[16:20] + b'\x01\0\x01\0'
        if r1:
            require(ticket == b'WPM2' + suffix + bytes(8) + rec[80:84], 'MEDIA_ID')
        else:
            require(ticket == b'WPM1' + suffix or (len(ticket) == 20 and ticket[:12] == b'WPM2' + suffix
                    and ticket[12:] in (bytes(8), rec[8:16])), 'MEDIA_ID')
    if started:
        ma, va = rec[43] == 1, rec[43] >= 3
        require(rec[60] & 0x28 == (0 if va else 0x28), 'FAMILY')
        mode = 3 if not rec[62] & 128 else 2 if ma and rec[62] & 64 else 1
        speed = int(rec[43] != 2 and not rec[65] & 128)
        require(rec[44] == mode and rec[45] == speed and rec[50] == rec[71] == int(va or mode > 1), 'SWITCH')
        if r1 or qa or rec[112:128] == b'WAITPRB1-DIAG-02':
            require(rec[66:70] == (b'1.3\r' if rec[43] == 2 else b'1.9\r'), 'REVISION')
        if va:
            require((r1 or qa or rec[112:128] == b'WAITPRB1-DIAG-02') and rec[70] == (0x29 if rec[43] == 3 else 0x19)
                    and not any(rec[46:50]) and word(rec, 56) & 0x400, 'EXTENSION')
            cell = 15 + 4 * (rec[43]-3) + mode-1 + speed
        else:
            require(not r1 or rec[61] & 1, 'BASIC_BOOT')
            require(ma or mode == 1, 'SWITCH')
            require(rec[48:50] == (b'\x01\0' if ma else b'\0\x01') and rec[46+int(not ma)] in (1, 2), 'MANUAL')
            cell = 4 * (mode-1) + 2 * speed + rec[46] if ma else 12 + rec[47]
        require(rec[42] == cell, 'CELL')
        if r1:
            require(rec[57] & 16 and word(rec, 72), 'LOOP')
            require(word(rec, 56) == (0x1fff if va else 0x1bff if ma else 0x1bf7)
                    and (va or not rec[70]) and (ma or va or not rec[63]), 'EVIDENCE')
            disks = R2_DISKS if rec[112:128] == R2_ID else R1_DISKS
            require(cell in disks[rec[80:84].decode().rstrip()], 'DISK_CELL')
            require(list(volumes) == list(range(1, len(pairs)+1)), 'BOOK_ORDER')
    return rec, volumes, word(rec, 22) if r1 else 19 if started and not qa else 1


def session(files):
    rec, volumes, expected = diagnostic_books(files)
    require(len(volumes) == expected, 'TRUNCATED')
    return rec, [row for k in sorted(volumes) for row in volumes[k]]


class TornLog(bytes):
    """First sector has a physical data CRC error, not just malformed text."""


def check_orphan(log, last, previous, slot, book):
    require(len(log) == 1024, 'ORPHAN_LENGTH')
    # A torn first write can leave no header and the preceding book's
    # stale second sector. Never interpret such data as a valid summary.
    if (isinstance(log, TornLog) and book == 2 and log[:64] == bytes(64)
            and log[512:] == previous[512:]):
        print('WARNING: torn LOG, header unverifiable; discarding stale tail', file=sys.stderr)
        return
    lines = [log[i:i+64] for i in range(0, 1024, 64)]
    header = (f'{last[112:128].decode().strip()} {last[16:20].hex().upper()} {last[8:16].hex().upper()}:{slot:02} '
              f'BOOK/MEDIA {book:02X}/01 ').encode() + last[80:84] + b'\r\n'
    require(lines[0] == header and lines[1][4:] == previous[68:128], 'ORPHAN_HEADER')
    display, groups = (r2_books if last[112:128] == R2_ID else r1_books)(last[43] == 2)[book-1]
    total = 0
    crtc = display and has_crtc_status(last)
    suffix = rb' LAST51/N ([0-9A-F]{2})/([0-9A-F]{2})' if crtc else b''
    for i, (row, profile) in enumerate(groups):
        pc, hl = row_address(last, ROWS[row-1])
        prefix = f'ROW {row:02X} {profile:02X} {pc:04X} {hl:04X} '
        entry, stats_line = lines[2+2*i:4+2*i]
        m = re.fullmatch(prefix.encode() + rb'([0-9A-F]{2})/([0-9A-F]{2}) REASON ([0-9A-F]{2})'
                         + suffix + rb' *\r\n', entry)
        require(m, 'ORPHAN_ROW')
        valid, count, reason = (int(x, 16) for x in m.groups()[:3])
        if crtc:
            status, resumes = (int(x, 16) for x in m.groups()[3:])
            require(valid <= resumes <= count and (resumes or not status), 'ORPHAN_CRTC')
        total += count
        require(valid <= min(count, 5) and count <= 14, 'ORPHAN_COUNT')
        no_text = last[43] == 2 and ROWS[row-1] in ('TR', 'TW')
        if no_text or (display and last[63] & 0x40):
            require(not count, 'ORPHAN_ROW')
        if valid == 5:
            require(count <= 7 or count >= 10, 'ORPHAN_COUNT')
            m = re.fullmatch(rb'MIN MED MAX ([0-9A-F]{4}) ([0-9A-F]{4}) ([0-9A-F]{4}) S%=.*\r\n', stats_line)
            require(m, 'ORPHAN_STATS')
            lo, med, hi = (int(x, 16) for x in m.groups())
            summary = f'MIN MED MAX {lo:04X} {med:04X} {hi:04X} S%=100*{hi-lo:04X}/{med:04X}'
            wide = 20*(hi-lo) > med
            require(0 < lo <= med <= hi and reason == (8 if wide else 10)
                    and (not wide or count >= 10), 'ORPHAN_STATS')
        else:
            summary = ''
            if not count:
                require((no_text and reason == 15) or (display and reason == 9), 'ORPHAN_ROW')
            else:
                require(valid < count and (reason in (5, 8) or
                        (reason == 14 and (count == 7 or count >= 12))), 'ORPHAN_ROW')
        require(stats_line == (summary.ljust(62) + '\r\n').encode(), 'ORPHAN_STATS')
    require(lines[1][:4] == struct.pack('<H', total).hex().upper().encode(), 'ORPHAN_COUNT')
    require(lines[14] == (f'CONDITIONAL / NEXT {book+1:02X}'.ljust(62) + '\r\n').encode()
            and lines[15] == previous[-64:], 'ORPHAN_FOOTER')


def split_sessions(files):
    """Validate a whole return in physical order. Dates can repeat across boots."""
    ticket = files.get('WPMEDIA.ID', b'')
    if len(ticket) != 24:
        rec, _ = session(files)
        return {rec[42]: files}
    pairs = pair_numbers(files)
    require(pairs == list(range(len(pairs))), 'SLOT_GAP')
    sessions = {}
    current = None
    for n in pairs:
        stem = f'WP{n:02}'
        if stem+'.REC' not in files:
            # SAVE_ERROR can leave a LOG after a sealed prefix. Only a
            # restart at book 1 can delimit it; never stitch two boots.
            require(current is not None, 'ORPHAN_PREFIX')
            last, volumes, expected = diagnostic_books(current)
            require(len(volumes) < expected, 'ORPHAN_PREFIX')
            check_orphan(files[stem+'.LOG'], last, current[f'WP{n-1:02}.LOG'], n, len(volumes)+1)
            retry = files.get(f'WP{n+1:02}.REC', b'')
            require(len(retry) == 6144 and word(retry, 20) == 1, 'HALF_PAIR')
            require(last[42] == retry[42], 'RETRY_CELL')
            del sessions[last[42]]
            print(f'WARNING: discarded incomplete cell {last[42]:02} '
                  f'({len(volumes)}/{expected} books)', file=sys.stderr)
            print(f'WARNING: orphan {stem}.LOG before retry WP{n+1:02}', file=sys.stderr)
            current = None
            continue
        require(stem+'.LOG' in files, 'HALF_PAIR')
        rec = files[stem+'.REC']
        require(len(rec) == 6144, 'LENGTH')
        require(rec[112:128] in (R1_ID, R2_ID), 'PLAN_ID')
        if word(rec, 20) == 1:
            cell = rec[42]
            require(cell not in sessions, 'DUPLICATE_CELL')
            current = sessions[cell] = {'WPMEDIA.ID': ticket}
        require(sessions, 'BOOK_ORDER')
        for ext in ('.REC', '.LOG'):
            current[stem+ext] = files[stem+ext]
    for part in sessions.values():
        session(part)
    return sessions


def crtc_summary(files):
    for n in pair_numbers(files):
        rec = files[f'WP{n:02}.REC']
        if not has_crtc_status(rec):
            continue
        for i in range(rec[27]):
            g = rec[128+64*i:192+64*i]
            if g[2]:
                status = f'{g[16]:02X}h' if g[17] else 'not sampled'
                yield (f'WP{n:02} {ROWS[g[0]-1]}/{INTERVALS[g[3]]} '
                       f'last IN 51h={status} before restart; resumes={g[17]}')


def table(files, other=None):
    rec, rows = session(files)
    if other is not None:
        ref, reference = session(other)
        require(rec[16:20] == ref[16:20] and rec[41:56] == ref[41:56]
                and [r[:4] for r in rows] == [r[:4] for r in reference], 'COMPARISON_KEY')
    model = ('MA', 'mkII', 'VA', 'VA2')[rec[43]-1]
    mode = ('V1S', 'V1H', 'V2')[rec[44]-1] if rec[43] == 1 else ('V2' if rec[44] == 3 else 'V1')
    speed = (('4MHz', '8MHz') if rec[43] < 3 else ('standard', 'high'))[rec[45]]
    setting = ('UNKNOWN', 'manual OFF', 'manual ON')[max(rec[46:48])]
    yield f'WAITPRB 1 `{rec[16:20].hex()}` session `{rec[8:16].hex()}` cell {rec[42]:02} {model} {mode} {speed} MW/SW {setting}'
    if rec[112:128] in (R1_ID, R2_ID):
        v2 = basic_v2(rec)
        basic = rec[66:70].hex().upper()
        if v2:
            basic = f'{rec[66:69].decode()} ({basic}) V2={v2}'
        yield (f'AUTO {model} F={rec[60]:02X} BANK={rec[70]:02X} BASIC={basic} '
               f'30={rec[61]:02X} 31={rec[62]:02X} 6E={rec[65]:02X}' +
               (f' TR/TW RAM={text_ram(rec)}' if rec[112:128] == R1_ID else ''))
    yield ''
    if rec[112:128] == R2_ID:
        yield f'**WAITPRB1-R2 CONDITIONAL** disk {rec[80:84].decode().rstrip()} — base vs no-dma. Not B1.'
        yield from j_summary(rec, rows)
        yield from dma_summary(rows)
        yield from crtc_summary(files)
        if other is not None:
            yield 'Other:'
            yield from j_summary(ref, reference)
            yield from dma_summary(reference)
            yield from crtc_summary(other)
    elif rec[112:128] == R1_ID:
        yield f'**WAITPRB1-R1 CONDITIONAL** disk {rec[80:84].decode().rstrip()} — LSX display; A64 counts per 64 frames. Not B1.'
    else:
        yield '**BLOCKED** — incomplete diagnostic; display as found, no qualified clock or comparison.'
    yield ''
    columns = ['Display', 'Row', 'Phase', 'PC/HL', 'Valid/all', 'Raw min/median/max (S)', 'Reason']
    if other is not None:
        columns.extend(['Other valid/all', 'Other raw min/median/max (S)', 'Other reason'])
    yield '| ' + ' | '.join(columns) + ' |'
    yield '|' + '---|' * len(columns)
    for i, row in enumerate(rows):
        if other is not None:
            row += reference[i][4:]
        yield '| ' + ' | '.join(row) + ' |'


def provision(image, nonce):
    disk = Disk(image)
    files = disk.files()
    ticket = files.get('WPMEDIA.ID', b'')
    require(len(nonce) == 8 and any(nonce), 'NONCE')
    require(len(ticket) == 20 and ticket[:4] == b'WPM2' and ticket[8:] == struct.pack('<HHQ', 1, 1, 0)
            and not any(re.fullmatch(r'WP\d\d\.(REC|LOG)', name) for name in files), 'NOT_FRESH')
    return disk.replace('WPMEDIA.ID', ticket[:12] + nonce)


def read_return(image):
    warnings = []
    files = Disk(image, readback=True, orphan_warnings=warnings).files()
    for name, sector, warning in warnings:
        if sector == 0 and warning.endswith('CRC B0') and len(warnings) == 1:
            files[name] = TornLog(files[name])
        print(f'WARNING: {name}: {warning}', file=sys.stderr)
    return files


def before(directory):
    """Inventory a single build. Report sealed prefixes, never compare them."""
    yield '# WAITPRB before — BLOCKED (diagnostic counts only)'
    yield ''
    yield '|Cell|Build|Exit|Books|31/6E|LOOP|Status|'
    yield '|---|---|---|---|---|---|---|'
    details, r1_summary = [], []
    build = None
    for cell in range(1, 23):
        path = directory / f'{cell:02}'
        if cell == 14:
            yield '|14|-|-|-|-|-|SW1-7 not selectable; 13 is the common baseline|'
            continue
        if not (path/'run.d88').exists():
            yield f'|{cell:02}|-|-|-|-|-|NOT_RUN|'
            continue
        status = int((path/'exit').read_text('ascii'))
        try:
            files = read_return((path/'run.d88').read_bytes())
            if len(files.get('WPMEDIA.ID', b'')) == 24:
                parts = split_sessions(files)
                require(max(parts) == cell, 'CELL')
                files = parts[cell]
            rec, volumes, expected = diagnostic_books(files)
            require(rec[42] == cell, 'CELL')
        except ValueError as exc:
            yield f'|{cell:02}|-|{status}|-|-|-|{exc}|'
            continue
        tag = rec[16:20].hex()
        require(build in (None, tag), 'MIXED_BUILD')
        build = tag
        state = 'IDENT STOP' if expected == 1 else 'PREFIX' if len(volumes) != expected else 'DIAG ONLY'
        if rec[112:128] == b'WAITPRB1-VAQA-01' and word(rec, 28):
            state = 'TIMER QA ONLY'
        if rec[112:128] == R1_ID and len(volumes) == expected:
            state = f'R1 CONDITIONAL; TR/TW RAM={text_ram(rec)}'
            rows = [row for group in volumes.values() for row in group]
            baseline = next(row for row in rows if row[:3] == ('base', 'B', 'F'))
            clock = rows[0][5] if rec[43] != 2 else 'VRTC only'
            r1_summary.append(f'|{cell:02}|{baseline[5]}|{clock}|')
        if status:
            state = ('TIMEOUT' if status == 124 else 'WORKER ERROR') + ' / ' + state
        loop = word(rec, 72) if rec[57] & 16 else '-'
        yield (f'|{cell:02}|{tag}|{status}|{len(volumes)}/{expected}|{rec[62]:02X}/{rec[65]:02X}|'
               f'{loop}|{state}|')
        for book in sorted(volumes):
            for row in volumes[book]:
                details.append(f'|{cell:02}|{book}|' + '|'.join(row) + '|')
    yield ''
    if r1_summary:
        yield '|Cell|B/F min/median/max (S)|A64 per 64 frames min/median/max (S)|'
        yield '|---|---|---|'
        yield from r1_summary
        yield ''
    yield '|Cell|Book|Display|Row|Phase|PC/HL|Valid/all|Raw min/median/max (S)|Reason|'
    yield '|' + '---|' * 9
    yield from details


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--extract', type=Path, help='new directory outside the repository')
    parser.add_argument('--compare', type=Path, help='second image, same build and conditions')
    parser.add_argument('--before', action='store_true', help='inventory NN/{run.d88,exit} in a directory')
    parser.add_argument('--ticket', nargs=2, metavar=('HEX16', 'NEW_IMAGE'), help='personalize a fresh copy')
    args = parser.parse_args()
    try:
        if args.ticket:
            if args.extract or args.compare or args.before:
                parser.error('ticket provisioning is a separate operation')
            nonce, dest = args.ticket
            require(re.fullmatch('[0-9a-fA-F]{16}', nonce), 'NONCE')
            require(not Path(dest).resolve().is_relative_to(Path(__file__).resolve().parents[2]), 'OUTPUT')
            data = provision(args.image.read_bytes(), bytes.fromhex(nonce))
            with Path(dest).open('xb') as out:
                out.write(data)
            return
        if args.before:
            if args.extract or args.compare:
                parser.error('before tables cannot extract or compare incomplete sessions')
            print('\n'.join(before(args.image)))
            return
        files = read_return(args.image.read_bytes())
        other = read_return(args.compare.read_bytes()) if args.compare else None
        parts = split_sessions(files)
        refs = split_sessions(other) if other is not None else {}
        require(not refs or refs.keys() == parts.keys(), 'COMPARISON_KEY')
        ticket = files.get('WPMEDIA.ID', b'')
        if len(ticket) == 24:
            label = ticket[20:].decode().rstrip()
            missing = [f'{c:02}' for c in R1_DISKS[label] if c not in parts]
            if missing:
                print(f'{label} NOT_RUN: {", ".join(missing)}', file=sys.stderr)
        report = '\n\n'.join('\n'.join(table(part, refs.get(cell))) for cell, part in parts.items())
        if args.extract:
            require(not args.extract.resolve().is_relative_to(Path(__file__).resolve().parents[2]), 'OUTPUT')
            args.extract.mkdir(parents=True, exist_ok=False)
            for cell, part in parts.items():
                r1 = len(part.get('WPMEDIA.ID', b'')) == 24
                dest = args.extract / f'{cell:02}' if r1 else args.extract
                if r1:
                    dest.mkdir()
                for name, data in part.items():
                    if re.fullmatch(r'WP\d\d\.(REC|LOG)', name) or (r1 and name == 'WPMEDIA.ID'):
                        (dest / name).write_bytes(data)
        print(report)
        for line in r2_pairs(parts):
            print(line)
    except (ValueError, OSError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
