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
from pathlib import Path
import re
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from lsx_fat import Disk
from waitplan import CLOCKS, DIRECT, DISPLAYS, INTERVALS, REASONS, ROWS, books, placement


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


def stats(runs, group, interval):
    batch, attempt, valid = 1, 0, []
    wide = False
    for index, run in enumerate(runs, 1):
        if len(valid) == 5:
            require(wide and batch == 1, 'EXTRA_TRIAL')
            batch, attempt, valid = 2, 0, []
        attempt += 1
        require(attempt <= 7 and run[:5] == bytes([1, group, interval, batch, attempt])
                and word(run, 14) == index, 'TRIAL_ORDER')
        reason = word(run, 6)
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
    require(not runs or len(valid) == 5 or attempt == 7 or reason in (5, 8), 'INCOMPLETE_SET')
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
    require(qa or rec[112:128] in (b'WAITPRB1-DIAG-01', b'WAITPRB1-DIAG-02'), 'PLAN_ID')
    plan = books(machine == 2)
    book = word(rec, 20)
    require(1 <= book <= (1 if qa else 19) and word(rec, 22) == len(plan), 'PLAN')
    display, groups = plan[book-1]
    require(rec[27] == len(groups), 'GROUP_COUNT')
    lines = [f'WAITPRB 1 {rec[16:20].hex().upper()} {rec[8:16].hex().upper()}:{number:02} BOOK/MEDIA {book:02X}/01',
             ' '.join(data.hex().upper() for data in (rec[28:30], rec[42:51], rec[60:74]))]
    cursor, total, rows = 512, 0, []
    for i, (row, profile) in enumerate(groups):
        g = rec[128+64*i:192+64*i]
        pc, hl, sp = struct.unpack_from('<HHH', g, 4)
        require(g[0] == row and g[2] == display and sp == 0x97f0 and not g[10], 'GROUP')
        require(word(g, 12) == cursor, 'OFFSET')
        size = word(g, 14)
        timer = qa and 128 <= row < 131 and size > 0
        stride = 96 if timer else 48
        require(size <= (5 if timer else 14) and cursor + size * stride <= 6142, 'RUN_COUNT')
        if row < 128:
            name = ROWS[row-1]
            require(g[3] == profile and g[1] == (2 if name.startswith(('C', 'H')) else 1)
                    and (pc, hl) == placement(name), 'PLACEMENT')
            require((name in DIRECT and size and g[11] in (5, 8, 10, 14)) or
                    (name not in DIRECT and not size and g[11] == 9), 'APPLICABILITY')
        else:
            name = CLOCKS[row-128] if row < 136 else ('single' if row == 136 else 'cumulative')
            stopped = (1, 3, 5, 6, 10, 12, 14) if qa else (1, 3, 10, 12, 14)
            require(g[63] == profile and (timer or (not size and g[11] in stopped)), 'CLOCK_GATE')
        runs = [rec[k:k+stride] for k in range(cursor, cursor+stride*size, stride)]
        valid, wide = ([], False) if timer else stats(runs, i, profile)
        cursor += stride*size
        total += size
        lines.append(f'ROW {row:02X} {g[3]:02X} {pc:04X} {hl:04X} {len(valid):02X}/{size:02X} REASON {g[11]:02X}')
        result = clock_counts(g, runs, i) if timer else '-'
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
    require(log == ''.join(line.ljust(62) + '\r\n' for line in lines).encode('ascii'), 'SUMMARY')
    return book, rows


def diagnostic_books(files):
    pairs = sorted({int(m[1]) for key in files if (m := re.fullmatch(r'WP(\d\d)\.(REC|LOG)', key))})
    require(pairs, 'NO_RESULTS')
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
    started = volumes[1][0][-1] == 'NO_INDEPENDENT_REF' or (qa and word(rec, 28) > 0)
    require(started or len(volumes) == 1, 'STOPPED')
    if 'WPMEDIA.ID' in files:
        ticket = files['WPMEDIA.ID']
        suffix = rec[16:20] + b'\x01\0\x01\0'
        require(ticket == b'WPM1' + suffix or (len(ticket) == 20 and ticket[:12] == b'WPM2' + suffix
                and ticket[12:] in (bytes(8), rec[8:16])), 'MEDIA_ID')
    if started:
        ma, va = rec[43] == 1, rec[43] >= 3
        require(rec[60] & 0x28 == (0 if va else 0x28), 'FAMILY')
        mode = 3 if not rec[62] & 128 else 2 if ma and rec[62] & 64 else 1
        speed = int(rec[43] != 2 and not rec[65] & 128)
        require(rec[44] == mode and rec[45] == speed and rec[50] == rec[71] == int(va or mode > 1), 'SWITCH')
        if qa or rec[112:128] == b'WAITPRB1-DIAG-02':
            require(rec[66:70] == (b'1.3\r' if rec[43] == 2 else b'1.9\r'), 'REVISION')
        if va:
            require((qa or rec[112:128] == b'WAITPRB1-DIAG-02') and rec[70] == (0x29 if rec[43] == 3 else 0x19)
                    and not any(rec[46:50]) and word(rec, 56) & 0x400, 'EXTENSION')
            cell = 15 + 4 * (rec[43]-3) + mode-1 + speed
        else:
            require(ma or mode == 1, 'SWITCH')
            require(rec[48:50] == (b'\x01\0' if ma else b'\0\x01') and rec[46+int(not ma)] in (1, 2), 'MANUAL')
            cell = 4 * (mode-1) + 2 * speed + rec[46] if ma else 12 + rec[47]
        require(rec[42] == cell, 'CELL')
    return rec, volumes, 19 if started and not qa else 1


def session(files):
    rec, volumes, expected = diagnostic_books(files)
    require(len(volumes) == expected, 'TRUNCATED')
    return rec, [row for k in sorted(volumes) for row in volumes[k]]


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
    yield ''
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


def before(directory):
    """Inventory a single build. Report sealed prefixes, never compare them."""
    yield '# WAITPRB before — BLOCKED (diagnostic counts only)'
    yield ''
    yield '|Cell|Build|Exit|Books|31/6E|LOOP|Status|'
    yield '|---|---|---|---|---|---|---|'
    details = []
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
            files = Disk((path/'run.d88').read_bytes(), readback=True).files()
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
        if status:
            state = ('TIMEOUT' if status == 124 else 'WORKER ERROR') + ' / ' + state
        loop = word(rec, 72) if rec[57] & 16 else '-'
        yield (f'|{cell:02}|{tag}|{status}|{len(volumes)}/{expected}|{rec[62]:02X}/{rec[65]:02X}|'
               f'{loop}|{state}|')
        for book in sorted(volumes):
            for row in volumes[book]:
                details.append(f'|{cell:02}|{book}|' + '|'.join(row) + '|')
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
        files = Disk(args.image.read_bytes(), readback=True).files()
        other = Disk(args.compare.read_bytes(), readback=True).files() if args.compare else None
        report = '\n'.join(table(files, other))
        if args.extract:
            require(not args.extract.resolve().is_relative_to(Path(__file__).resolve().parents[2]), 'OUTPUT')
            args.extract.mkdir(parents=True, exist_ok=False)
            for name, data in files.items():
                if re.fullmatch(r'WP\d\d\.(REC|LOG)', name):
                    (args.extract / name).write_bytes(data)
        print(report)
    except (ValueError, OSError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
