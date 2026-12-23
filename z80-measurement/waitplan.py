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
"""WAITPRB 1: immutable group order, code generation and layout checks."""

import hashlib
from pathlib import Path
import struct

SOURCE = Path(__file__).parent / 'src' / 'lsx'
BASE = 'B N P K R W RH WH I40 I31 O40 O5F CB CN CR H1 H2 H3 H4 H5 TR TW FR FW MR MW VR LR LW ER EW UR UW'.split()
REDUCED = 'B N P K R W H5'.split()
ROWS = BASE + 'GR GW AR AW A'.split()
DISPLAYS = ['base', '5C', '5D', '5E', 'alu', 'hidden', 'no-dma', 'no-gfx', '24k', '20row',
            'off-5C', 'off-5D', 'off-5E', 'off-alu']
CLOCKS = ['A32', 'A64', 'A128', 'A32+J', 'J', 'RTC']
INTERVALS = ['-', 'F', 'V', 'D']
REASONS = ('OK TIMEOUT OVERRUN MAP_CHANGED IRQ_COUNT OVERFLOW POLL_BOUND CLOCK_MISMATCH '
           'RESOLUTION UNSAFE NO_INDEPENDENT_REF PHASE_MISMATCH IRQ_PENDING_UNKNOWN '
           'RESTORE_ERROR NOT_RUN N/A NON_MONOTONE OUT_OF_RANGE CALIBRATION PRECISION '
           'EXTENSION_MISMATCH INCOMPLETE').split()
BODIES = {'A': '09', 'B': '', 'N': '00', 'P': '3e11', 'K': '03', 'R': '7e', 'W': '77',
          'I40': 'db40', 'I31': 'db31', 'O40': '3e11d340', 'O5F': '3e11d35f',
          'H1': '783c77', 'H2': '0134127e', 'H3': '34', 'H4': '3a0060320160', 'H5': 'db31777e'}
# No write-only latch or ownership assumptions in the diagnostic profile.
DIRECT = frozenset('B N P K R W RH WH I40 I31 CB CN CR H1 H2 H3 H4 H5 LR LW'.split())


def books(mkii):
    """Each entry is (display, [(row, profile), ...]); no adaptive renumbering."""
    out = []
    for display in range(len(DISPLAYS)):
        out.append((display, [(128 + i, i + 1) for i in (range(4, 6) if mkii else range(4))]))
        if not display:
            out.append((0, [(136 + int(mkii), 0)]))
        rows = BASE if not display else REDUCED
        if display in (1, 2, 3, 4):
            rows = rows + (['AR', 'AW'] if display == 4 else ['GR', 'GW'])
        for j in range(0, len(rows), 2):
            out.append((display, [(ROWS.index(row) + 1, p) for row in rows[j:j + 2] for p in (1, 2, 3)]))
    if not mkii:
        out.extend((0, [(136, 0)]) for _ in range(6))
    return out


def placement(row):
    pc = 0x5000 if row in ('CB', 'CN', 'CR') else 0x9000
    hl = {'H': 0xa000, 'T': 0, 'F': 0xf100, 'M': 0xf100, 'V': 0x4000,
          'L': 0x4000, 'E': 0x4000, 'U': 0xc000, 'G': 0xc000, 'A': 0xc000}
    return pc, (0xa000 if row in ('RH', 'WH') else hl.get(row[0], 0x6000)
                if len(row) == 2 and row[-1] in 'RW' else 0x6000)


def kernel(row, profile, timeout, done, *, r2=False):
    """Emit B and straight-through edge transitions at absolute target PCs."""
    pc, _ = placement(row)
    name = row if row in BODIES else row[1] if row.startswith('C') else row[0] if row.endswith('H') else row[-1]
    body = bytes.fromhex(BODIES[name])
    data = bytearray()

    def phase(mask, copies, dest):
        addr = pc + len(data)
        data.extend(body * copies)
        data.extend(struct.pack('<BBBBHBBBBBH', 0x13, 0x7a, 0xb3, 0xca, timeout,
                                0xdb, 0x40, 0xe6, 0x20, 0xc2 if mask else 0xca, addr))
        data.extend(struct.pack('<BBH', 0xed, 0x53, dest))

    phase(0x20 if profile == 3 else 0, 0, 0x8f00)
    if profile != 3:
        data.extend(b'\x11\0\0')
        phase(0x20, 4 if r2 else 1, 0x8f02)
    if profile != 2:
        data.extend(b'\x11\0\0')
        phase(0, 4, 0x8f04)
    data.extend(struct.pack('<BBBBBH', 0xdb, 0x40, 0xe6, 0x20, 0xc3, done))
    if len(data) > 255:
        raise ValueError('kernel exceeds one page')
    return data


def db(data):
    return '\n'.join('db ' + ','.join(map(str, data[i:i+24])) for i in range(0, len(data), 24))


R1_ID = b'WAITPRB1-R1     '
R1_DISKS = {'MA-1': range(1, 5), 'MA-2': range(5, 9), 'MA-3': range(9, 13),
            'MKII': range(13, 15), 'VA': range(15, 19), 'VA2': range(19, 23)}
R1_ROWS = 'B N R W I40 H1 H2 H3 TR TW GR GW R W'.split()
R1_PLANE_START = R1_ROWS.index('GR')


R2_ID = b'WAITPRB1-R2     '
R2_BUILD = '95CFB154'
R2_DISKS = {key: R1_DISKS[key] for key in ('MA-1', 'MA-2', 'MKII')}
R2_ROWS = 'B N R W B N R W A P I40 I31 RH WH'.split()
R2_DMA_START = 4


def r2_books(mkii):
    plan = [] if mkii else [(0, [(129, 2)])]
    for j in range(0, len(R2_ROWS), 2):
        display = DISPLAYS.index('no-dma') if j >= R2_DMA_START else 0
        plan.append((display, [(ROWS.index(row)+1, p) for row in R2_ROWS[j:j+2] for p in (1, 2, 3)]))
    return plan


def r1_books(mkii):
    plan = [] if mkii else [(0, [(129, 2)])]
    for j in range(0, len(R1_ROWS), 2):
        plan.append((int(j >= R1_PLANE_START), [(ROWS.index(row)+1, p) for row in R1_ROWS[j:j+2]
                                    for p in (1, 2, 3)]))
    return plan


def clock_source(r1):
    text = (SOURCE/'waitclock.asm').read_text('ascii')
    return text.replace('; R1_BUSY_PAD', 'defs 48,0') if r1 else text


def probe(assembler, assemble, files, flags, *, clock_qa=False, r1=False, r2=False):
    def source(name):
        return (SOURCE / (name + '.asm')).read_text('ascii')

    r1 = r1 or r2
    if r1 and clock_qa:
        raise ValueError('select only one WAITPRB profile')
    capture, _ = assemble(f'r1: equ {int(r1)}\n' + source('waitmap'), assembler, 'waitmap')
    if len(capture) > 1024:
        raise ValueError('capture exceeds 8400-87FF')
    text = f'r1: equ {int(r1)}\nr2: equ {int(r2)}\n' + source('waitprb').replace('    include "files.asm"', files).replace(
        '    include "flags.asm"', flags).replace('    include "waitmap.bin"', db(capture))
    phase = source('snapshot').split('vrtc_phase:', 1)[1].split('rom_bytes:', 1)[0]
    text = text.replace('    include "phase.asm"', 'vrtc_phase:' + phase).replace(
        '    include "waitio.asm"', source('waitio'))
    # The fixture and R1 share an overlay, but only R1 runs A64 followed
    # by ordinary groups. Neither is dispatched by the default diagnostic.
    text = text.replace('    include "clock_qa.asm"', '    call clock_qa' if clock_qa else '')
    text = text.replace('    include "qa_end.asm"', '    ld a,14\n    ld (stop_code),a' if clock_qa else '')
    disks = R2_DISKS if r2 else R1_DISKS
    labels = {cell: label.encode('ascii').ljust(4) for label, cells in disks.items() for cell in cells}
    text = text.replace('    include "disk_cells.bin"', db(b''.join(labels.get(i, bytes(4)) for i in range(1, 23))))
    rows = R2_ROWS if r2 else R1_ROWS if r1 else BASE
    if r1:
        text = text.replace('WAITPRB1-DIAG-02', R1_ID.decode())
        if r2:
            text = text.replace('WAITPRB1-R1', 'WAITPRB1-R2')
        text = f'r1_size: equ {36 * len(rows)}\n' + text
    if clock_qa or r1:
        clock, _ = assemble(clock_source(r1), assembler, 'waitclock')
        qa = source('waitclockqa') + '\nclock_code:\n' + db(clock) + '\nclock_end:\n'
        text = text.replace('plan:\n', qa + 'plan:\n')
        if clock_qa:
            text = text.replace('WAITPRB1-DIAG-02', 'WAITPRB1-VAQA-01')
            text = text.replace('WAITPRB 1 DIAGNOSTIC ONLY', 'VAEG TIMER A FIXTURE ONLY')
    # Table last: the first pass fixes all branch targets independent of its size.
    slot = '    include "plan.bin"'
    _, sym = assemble(text.replace(slot, 'db 0'), assembler, 'waitlayout')
    table = bytearray()
    code = bytearray()
    start = sym['plan'] + 12 * len(rows) * 3
    for index, row in enumerate(rows):
        pc, hl = placement(row)
        display = int(r1 and index >= R1_PLANE_START)
        if r2:
            display = DISPLAYS.index('no-dma') if index >= R2_DMA_START else 0
        for p in (1, 2, 3):
            k = kernel(row, p, sym['timeout'], sym['sample_end'], r2=r2) if r1 or row in DIRECT else b''
            table.extend(struct.pack('<BBBBHHHBB', ROWS.index(row)+1, 2 if row.startswith(('C', 'H')) else 1,
                                     display, p, pc, hl, start + len(code), len(k), 0 if k else 9))
            code.extend(k)
    # Keep separately relocated, gated primitives in the build identity. Never
    # enter them from a diagnostic session with unknown device ownership.
    overlays = bytearray()
    for name in (() if r1 else ('waitclock', 'waitirq')):
        overlay, symbols = assemble(source(name), assembler, name)
        if len(overlay) > 0x600 or (name == 'waitirq' and
                (symbols['restore'] - symbols['extend'] != 32 or
                 symbols['poll'] - symbols['pad'] != 32 or
                 symbols['readout_end'] - symbols['readout'] > 0x100)):
            raise ValueError('WAITPRB overlay bounds')
        overlays.extend(struct.pack('<H', len(overlay)) + overlay)
    com, final = assemble(text.replace(slot, db(table + code + overlays)), assembler, 'waitprb')
    if len(com) > 0x3f00 or final['plan'] != sym['plan'] or any(com.count(p) != 1 for p in (b'WP#0', b'WP#1')):
        raise ValueError('WAITPRB layout')
    tag = hashlib.sha256(com).digest()[:4]
    return com.replace(b'WP#0', tag).replace(b'WP#1', tag), b'WPM2' + tag + struct.pack('<HHQ', 1, 1, 0)
