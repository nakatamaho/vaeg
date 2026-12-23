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

import argparse
from contextlib import redirect_stderr
from functools import lru_cache
from io import StringIO
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build
import waitplan
from analysis import waitbudget, waitirq, waitprb


ARGS = None


@lru_cache(maxsize=None)
def programs(**profile):
    return build.lsx_programs(ARGS.assembler, wait=True, **profile)


class WaitTest(unittest.TestCase):
    def setUp(self):
        if ARGS is None and self._testMethodName != 'test_plan':
            self.skipTest('use vaeg_waitprb_guest with z80asm 1.8 and the synthetic BDOS guest')

    def test_plan(self):
        for mk in (False, True):
            volumes = waitplan.books(mk)
            self.assertEqual(len(volumes), 88 if mk else 94)
            self.assertEqual(sum(row < 128 for _, groups in volumes for row, _ in groups), 132*3)
            self.assertTrue(all(1 <= len(groups) <= 6 for _, groups in volumes))
        self.assertFalse({'O40', 'O5F'} & waitplan.DIRECT)
        self.assertEqual(waitplan.placement('CN'), (0x5000, 0x6000))
        # R, mD=4; data reads before B's 13-byte counter and poll.
        d = waitplan.kernel('R', 3, 0x1234, 0x5678)
        self.assertEqual(d[20:37], bytes.fromhex('7e7e7e7e137ab3ca3412db40e620ca1490'))

    def test_clock(self):
        self.assertEqual(waitbudget.budget(ARGS.assembler), (526, 348, 207))
        asm = build.validate_assembler(ARGS.assembler)
        from zexbuild import assemble_with_symbols
        overlay, _ = assemble_with_symbols((waitplan.SOURCE/'waitclock.asm').read_text('ascii'), asm, 'clock')
        wrapper = '''org 100h
            ld sp,97f0h
            ld hl,blob
            ld de,9000h
            ld bc,end-blob
            ldir
            ld b,0f8h
            call 9000h
            ld (6000h),a
            ei
            jp 0
        blob:
        ''' + waitplan.db(overlay) + '\nend:\n'
        com, _ = assemble_with_symbols(wrapper, asm, 'clocktest')
        with tempfile.TemporaryDirectory() as tmp:
            test = Path(tmp)/'test.com'
            test.write_bytes(com)
            for case in ('clock', 'clock-sticky'):
                subprocess.run([ARGS.guest, test, tmp, case], check=True)

    def test_irq_primitives(self):
        asm = build.validate_assembler(ARGS.assembler)
        from zexbuild import assemble_with_symbols
        image, sym = assemble_with_symbols((waitplan.SOURCE/'waitirq.asm').read_text('ascii'), asm, 'irq')
        for single in (True, False):
            for arm in range(4):
                code = bytearray(image)
                if single:
                    start = sym['j8' if arm == 3 else 'j0'] - 0x9000
                    handler = code[start:start+(11 if arm == 3 else 3)]
                    readout = code[sym['readout']-0x9000:sym['readout_end']-0x9000]
                    struct.pack_into('<H', code, sym['target']-0x9000+1, 0x9ffe - (0, 2046, 1, 8)[arm])
                    action = f'''ld hl,{sym['resume']}
                        ld (6000h),hl
                        ld hl,44dbh
                        ld (9ffeh),hl
                        ld hl,readout
                        ld de,0a000h
                        ld bc,done-readout
                        ldir
                        jp 9000h
                    readout:
                        {waitplan.db(readout)}
                        ei
                        jp 0
                    done:'''
                else:
                    if arm == 1:
                        for site in ('first', 'polarity', 'next'):
                            struct.pack_into('<H', code, sym[site]-0x9000+1, sym['pad'])
                    handler = code[sym['handler']-0x9000:sym['extend' if arm != 3 else 'restore']-0x9000]
                    handler += code[sym['restore']-0x9000:]
                    action = f'''call {sym['cumulative']}
                        ld (6000h),a
                        ei
                        jp 0'''
                text = f'''org 100h
                    di
                    ld sp,97f0h
                    ld hl,blob
                    ld de,9000h
                    ld bc,{len(code)}
                    ldir
                    ld de,8a00h
                    ld bc,{len(handler)}
                    ldir
                    ld hl,8a00h
                    ld ({'8802h' if single else '8804h'}),hl
                    ld a,88h
                    ld i,a
                    im 2
                    {action}
                blob:
                    {waitplan.db(code + handler)}
                '''
                com, _ = assemble_with_symbols(text, asm, 'irqtest')
                with tempfile.TemporaryDirectory() as tmp:
                    test = Path(tmp)/'test.com'
                    test.write_bytes(com)
                    case = ('single-' if single else 'cumulative-') + ('Q' if arm >= 2 else 'C')
                    subprocess.run([ARGS.guest, test, tmp, case], check=True)

    def guest(self, case):
        fresh = programs()
        disk = build.LsxDisk((build.HERE/'images'/build.WAIT_IMAGE_NAME).read_bytes())
        files = disk.files()
        for name, data in fresh.items():
            self.assertEqual(files[name], data, name)
        if case in ('wait-resend', 'wait-swap'):
            image = waitprb.provision(bytes(disk.image), b'nonce001')
            files = build.LsxDisk(image).files()
            with self.assertRaises(waitprb.Invalid) as err:
                waitprb.provision(image, b'nonce002')
            self.assertEqual(err.exception.code, 'WPRB_NOT_FRESH')
        if case.startswith('wait-r1'):
            files = programs(r1=True).copy()
            label = {'wait-r1-mk': b'MKII', 'wait-r1-va': b'VA  ', 'wait-r1-va2': b'VA2 '}.get(
                case.partition(':')[0], b'MA-3')
            files['WPMEDIA.ID'] = files['WPMEDIA.ID'][:20] + (b'MA-1' if case.endswith(':wrong-disk') else label)
        if case.startswith('wait-r2-'):
            files = programs(r2=True).copy()
            label = {'mk': b'MKII', 's': b'MA-1', 'h': b'MA-2'}[case.partition(':')[0][8:]]
            files['WPMEDIA.ID'] = files['WPMEDIA.ID'][:20] + label
        if case == 'wait-timer':
            files = programs(clock_qa=True)
            self.assertNotEqual(files['WAITPRB.COM'], fresh['WAITPRB.COM'])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            for name in ('AUTOEXEC.COM', 'WAITPRB.COM', 'WPMEDIA.ID'):
                (path/name).write_bytes(files[name])
            result = subprocess.run([ARGS.guest, path/'AUTOEXEC.COM', path, case],
                                    check=True, capture_output=True)
            pairs = {p.name: p.read_bytes() for p in path.glob('WP[0-9][0-9].*')}
        if case.startswith(('wait-r1', 'wait-r2')):
            pairs['WPMEDIA.ID'] = files['WPMEDIA.ID']
        return disk, pairs, result.stdout

    def test_r2_restore(self):
        for machine, hs in [('mk', 0), ('s', 0), ('h', 1)]:
            for fault, status in [('', 0), (':timeout', 1), (':vector', 2)]:
                with self.subTest(machine=machine, fault=fault):
                    _, files, screen = self.guest('wait-r2-' + machine + fault)
                    self.assertIn(b'WAITPRB1-R2 DONE', screen)
                    rec, rows = waitprb.session(files)
                    self.assertEqual((rec[50], rec[85]), (hs, status))
                    if status:
                        code = ('TIMEOUT', 'UNEXPECTED_VECTOR')[status-1]
                        self.assertIn('INT2 INCONCLUSIVE: ' + code, list(waitprb.j_summary(rec, rows)))
        for fault, panel in [('unknown-version', b'IDENT ERROR'), ('save', b'SAVE_ERROR')]:
            _, _, screen = self.guest('wait-r2-mk:' + fault)
            self.assertIn(panel, screen)
        for fault in ('verify', 'verify2'):
            _, files, screen = self.guest('wait-r2-mk:' + fault)
            self.assertNotIn(b'DONE', screen)
            self.assertNotIn('WP02.REC', files)
        _, files, screen = self.guest('wait-r2-mk:dma-timeout')
        self.assertIn(b'WAITPRB1-R2 DONE', screen)
        self.assertEqual(waitprb.session(files)[1][12][4], '5/6')
        self.assertIn('WP02 B/F last IN 51h=ABh before restart; resumes=6', list(waitprb.table(files)))

    def test_r2_clock_bounds(self):
        rec = bytearray(112)
        rec[43] = 1
        rec[86:106] = struct.pack('<HH', 1361, 118) * 5
        rec[106:111] = bytes([31])*5

        def summary(*, v=870, d=9130, a=985):
            rows = [('base', 'A64', '-', '-', '5/5', f'{a}/{a}/{a}', 'POLL_BOUND')]
            rows.extend(('no-dma', 'B', phase, '-', '5/5', f'{n}/{n}/{n}', 'NO_INDEPENDENT_REF')
                        for phase, n in [('F', 10000), ('V', v), ('D', d)] if n)
            lines = list(waitprb.j_summary(rec, rows))
            self.assertIn('Q1 INCONCLUSIVE: INT2_INDEPENDENCE_UNPROVEN (conditional diagnostics only)', lines)
            return [line for line in lines if line.startswith('INT2 INCONCLUSIVE:')]

        self.assertEqual(summary(), [])
        for change, code in [({'v': 970}, 'DMA_B_RATIO_STRADDLES'),
                             ({'v': 1030}, 'DMA_B_RATIO_OUTSIDE'),
                             ({'d': 8700}, 'DMA_B_CLOSURE_OUTSIDE'), ({'d': 0}, 'DMA_B_MISSING'),
                             ({'a': 1014}, 'A64_STRADDLES'), ({'a': 1100}, 'A64_MISMATCH')]:
            self.assertEqual(summary(**change), ['INT2 INCONCLUSIVE: ' + code])
        rec[108] = 1
        self.assertEqual(summary(), ['INT2 INCONCLUSIVE: PHASE_LOCK_SUSPECTED'])

    def test_r2_dma_bounds(self):
        def summary(v):
            rows = [(display, 'B', phase, '-', '5/5', f'{n}/{n}/{n}', 'NO_INDEPENDENT_REF')
                    for display, counts in [('base', (1000, 9000)), ('no-dma', (v, 9000))]
                    for phase, n in zip(('V', 'D'), counts)]
            return next(waitprb.dma_summary(rows)).split()[-3:]

        self.assertEqual(summary(1000), ['WITHIN', 'D=0.9998…1.0002', 'WITHIN'])
        self.assertEqual(summary(1050)[0], 'STRADDLES')
        self.assertEqual(summary(1100)[0], 'OUTSIDE')

    def test_r2_costs(self):
        # Fixed poll body; four copies per iteration. One extra T on data
        # reads and port 40h, two on writes, none on immediate reads or 31h.
        times = dict(B=52, N=68, A=96, P=80, R=84, W=88, I40=100, I31=96)
        rows = []
        for name, ticks in times.items():
            n = round(600000 / ticks)
            rows.append(('no-dma', name, 'D', '-', '5/5', f'{n}/{n}/{n} (0%)', 'NO_INDEPENDENT_REF'))
        costs = waitprb.r2_costs(rows)
        for name, expected in dict(M1=0, P=0, R=1, W=2, I40=1, I31=0).items():
            lo, mid, hi = costs[name]
            self.assertLessEqual(lo, expected)
            self.assertGreaterEqual(hi, expected)
            self.assertAlmostEqual(mid, expected, delta=0.01)
        rows[2] = (*rows[2][:-1], 'RESOLUTION')
        self.assertEqual(waitprb.r2_costs(rows), {})

    def test_r2(self):
        _, files, screen = self.guest('wait-r2-mk')
        self.assertIn(b'WAITPRB1-R2 DONE', screen)
        rec, rows = waitprb.session(files)
        self.assertEqual(rec[112:128], waitplan.R2_ID)
        self.assertEqual(len(list(waitprb.crtc_summary(files))), 30)
        self.assertIn(b' LAST51/N AB/05', files['WP02.LOG'])
        self.assertEqual(files['WP02.REC'][144:146], b'\xab\x05')
        waitprb.check_orphan(files['WP02.LOG'], files['WP01.REC'], files['WP01.LOG'], 2, 3)
        bad = bytearray(files['WP02.REC'])
        bad[145] = 6  # more restarts than trials
        struct.pack_into('<H', bad, 6142, waitprb.crc(bad[:-2]))
        self.reject(files | {'WP02.REC': bytes(bad)}, 'CRTC_RESUMES')
        self.reject(self.reseal(files, change=(16, 0)), 'R2_BUILD')
        # Reconstruct the pre-restart format: no status fields or LOG suffix.
        old = bytearray(files['WP02.REC'])
        old[16:20] = bytes.fromhex('CF8BD840')
        for i in range(old[27]):
            old[144+64*i:146+64*i] = bytes(2)
        log = files['WP02.LOG'].replace(waitplan.R2_BUILD.encode(), b'CF8BD840')
        log = log.replace(b' LAST51/N AB/05', b' ' * 15)
        struct.pack_into('<H', old, 30, waitprb.crc(log))
        struct.pack_into('<H', old, 6142, waitprb.crc(old[:-2]))
        self.assertEqual(waitprb.decode(bytes(old), log, 2)[1], rows[12:18])
        self.reject(self.reseal(files, change=(111, 1)), 'V2_REVISION')
        self.assertEqual(waitprb.j_samples(rec), [(1280, 256)] * 5)
        self.assertTrue(any('V/F=20.000%' in line for line in waitprb.table(files)))
        # Exactly ten ticks/frame: H/J is rock-steady but phases repeat.
        self.assertIn('INT2 INCONCLUSIVE: PHASE_LOCK_SUSPECTED', list(waitprb.table(files)))
        bad = bytearray(files['WP00.REC'])
        struct.pack_into('<H', bad, 88, 1281)
        struct.pack_into('<H', bad, 6142, waitprb.crc(bad[:-2]))
        self.reject(files | {'WP00.REC': bytes(bad)}, 'INT2_SAMPLE')
        self.assertEqual([r[:3] for r in rows], [
            (display, name, phase) for display, names in (
                ('base', 'B N R W'), ('no-dma', 'B N R W A P I40 I31 RH WH'))
            for name in names.split() for phase in ('F', 'V', 'D')])
        changed = bytearray(files['WP02.REC'])
        changed[130] = 0  # DMA group mislabeled as base
        struct.pack_into('<H', changed, 6142, waitprb.crc(changed[:-2]))
        self.reject(files | {'WP02.REC': bytes(changed)}, 'GROUP')

    def test_r1(self):
        self.assertEqual(waitbudget.budget(ARGS.assembler, True), (718, 348, 399))
        self.assertEqual(waitbudget.budget(ARGS.assembler, True, va=True), (822, 387, 497))
        for mk in (False, True):
            _, files, screen = self.guest('wait-r1-mk' if mk else 'wait-r1')
            self.assertIn(b'WAITPRB1-R1 DONE', screen)
            rec, rows = waitprb.session(files)
            self.assertEqual(rec[112:128], waitplan.R1_ID)
            self.assertEqual(len(rows), 42 if mk else 43)
            self.assertEqual(sum(r[4] == '5/5' for r in rows), 36 if mk else 43)
            self.assertEqual([r[1] for r in rows if r[0] == '5C' and r[2] == 'F'], ['GR', 'GW', 'R', 'W'])
            self.reject({k: v for k, v in files.items() if k != 'WPMEDIA.ID'}, 'MEDIA_ID')
            if not mk:
                for pos, code in ((166, 'TIMER_SETUP'), (512+4, 'TRIAL_ORDER'), (512+12, 'TIMER_EDGES')):
                    changed = bytearray(files['WP00.REC'])
                    changed[pos] ^= 1
                    struct.pack_into('<H', changed, 6142, waitprb.crc(changed[:-2]))
                    self.reject(files | {'WP00.REC': bytes(changed)}, code)

    def test_legacy_v2_field(self):
        rec = bytearray(128)
        rec[112:128] = waitplan.R1_ID
        rec[43:45] = bytes([1, 3])  # MA, V2, no EROM2 bytes in old records
        for tag in ('96f21f56', 'd9e4d49d'):
            rec[16:20] = bytes.fromhex(tag)
            self.assertEqual(waitprb.basic_v2(rec), '')
        rec[16:20] = bytes.fromhex('1176aedd')
        with self.assertRaises(waitprb.Invalid) as err:
            waitprb.basic_v2(rec)
        self.assertEqual(err.exception.code, 'WPRB_V2_REVISION')

    def test_v2_evidence(self):
        for case, version in [('wait-r1', b'2.3'), ('wait-r1-va:v2', b'2.4'), ('wait-r1-va2:v2', b'2.4')]:
            with self.subTest(case=case):
                _, files, screen = self.guest(case)
                rec, _ = waitprb.session(files)
                self.assertEqual(rec[58:60] + rec[111:112], version)
                text = b'V2=' + version + b' (' + version.hex().upper().encode() + b')'
                self.assertIn(b'BASIC=1.9 (312E390D) ' + text, screen)
                self.assertIn(b'EVIDENCE BASIC=1.9 ' + text, files['WP00.LOG'])
                self.assertIn('V2=' + version.decode(), '\n'.join(waitprb.table(files)))
                self.reject(self.reseal(files, change=(111, ord('4' if version == b'2.3' else '3'))), 'V2_REVISION')
                self.reject(self.reseal(files, change=(58, 0)), 'V2_REVISION')
        for fault, text in [('v2', b'2.3 (322E33)'), ('bad-v2', b'??? (240D7F)')]:
            _, files, screen = self.guest('wait-r2-h:' + fault)
            self.assertIn(b'IDENT ERROR', screen)
            self.assertIn(b'BASIC=1.9 (312E390D) V2=' + text, screen)
            self.assertEqual(set(files), {'WPMEDIA.ID'})

    def test_r1_auto(self):
        for machine, suffix, name in [(1, '', b'PC-8801MA'), (2, '-mk', b'PC-8801mkII'),
                                      (3, '-va', b'PC-88VA'), (4, '-va2', b'PC-88VA2')]:
            base = 'wait-r1' + suffix
            _, normal, screen = self.guest(base)
            rec, _ = waitprb.session(normal)
            self.assertEqual((rec[43], rec[84]), (machine, 1))
            # Check each LSX page independently: earlier progress must not
            # supply a missing identity on the final photograph.
            empty, running, done = screen.split(b'\x1bE')
            self.assertEqual(empty, b'')
            mode = [b'V2  CLOCK 8MHz', b'V1S  CLOCK 4MHz', b'V1  SPEED HIGH', b'V1  SPEED HIGH'][machine-1]
            for page in (running, done):
                self.assertIn(b'DETECTED  AUTO ' + name + b' MODE ' + mode, page)
                self.assertIn(b'build ' + rec[16:20].hex().upper().encode() + b'  DISK ' + rec[80:84], page)
                self.assertIn(b'EVIDENCE  F=', page)
                self.assertLess(len(page.splitlines()), 20)
                self.assertTrue(all(len(line) < 80 and all(32 <= c < 127 for c in line)
                                    for line in page.splitlines()))
            self.assertIn(b'WAITPRB1-R1 DONE', done)
            self.assertIn(b'CELL %02d' % rec[42], done)
            self.assertIn(b'SAVED WP00-WP06   BOOKS 7/7' if machine == 2 else b'SAVED WP00-WP07   BOOKS 8/8', done)
            self.assertIn(b'CONDITIONAL / NOT B1', done)
            self.assertIn(b' AUTO', normal['WP00.LOG'][:128])
            detected = running.index(b'AUTO ' + name + b' ')
            if machine <= 2:
                self.assertLess(detected, running.index(b'MANUAL MW'))
                self.assertIn(b'MW (manual) ON' if machine == 1 else b'SW1-7 (manual) OFF', done)
            else:
                self.assertNotIn(b'MANUAL MW', screen)
            if machine != 1:
                self.assertNotIn(b'V2=', screen)
                self.reject(self.reseal(normal, change=(111, 1)), 'V2_REVISION')
            self.reject(self.reseal(normal, change=(84, 0)), 'AUTO')
            self.reject(self.reseal(normal, change=(60, rec[60] ^ 8)), 'FAMILY')
            self.reject(self.reseal(normal, change=(68, ord('7'))), 'REVISION')
            if machine >= 3:
                for bank in (0xff, rec[70] ^ 0x30):
                    self.reject(self.reseal(normal, change=(70, bank)), 'EXTENSION')
            else:
                self.reject(self.reseal(normal, change=(68, ord('9' if machine == 2 else '3'))), 'REVISION')
                self.reject(self.reseal(normal, change=(70, 0x29)), 'EVIDENCE')
        unknown = b'UNKNOWN MODE UNKNOWN'
        for case, raw, identity, reason in [
                ('wait-r1:wrong-version', b'312E330D', b'PC-8801mkII MODE V2', b'BASIC OR MODE CONFLICT'),
                ('wait-r1-mk:unknown-version', b'312E370D', unknown, b'UNKNOWN BASIC VERSION'),
                ('wait-r1-va:wrong-version', b'312E330D', unknown, b'UNKNOWN BASIC VERSION'),
                ('wait-r1-va:unknown-bank', b'BANK=FF', unknown, b'UNKNOWN VA BANK'),
                ('wait-r1-va2:wrong-bank', b'BANK=29', b'PC-88VA MODE V1', b'WRONG DISK'),
                ('wait-r1-va:wrong-disk', b'DISK MA-1', b'PC-88VA MODE V1', b'WRONG DISK')]:
            _, files, screen = self.guest(case)
            error = screen.rsplit(b'\x1bE', 1)[1]
            self.assertIn(b'IDENT ERROR', error)
            self.assertIn(b'DETECTED  AUTO ' + identity, error)
            self.assertIn(b'STOPPED: ' + reason, error)
            self.assertIn(b'EVIDENCE  F=', error)
            self.assertIn(raw, error)
            self.assertNotIn(b'MANUAL MW', screen)
            self.assertEqual(list(files), ['WPMEDIA.ID'])

    def test_r1_faults(self):
        for base in ('wait-r1', 'wait-r1-mk'):
            _, normal, _ = self.guest(base)
            original, _ = waitprb.session(normal)
            _, files, screen = self.guest(base + ':basic')
            self.assertIn(b'IDENT ERROR', screen)
            self.assertEqual(list(files), ['WPMEDIA.ID'])
            self.reject(self.reseal(normal, basic=True), 'BASIC_BOOT')
            _, files, screen = self.guest(base + ':speed')
            if original[43] == 2:
                rec, _ = waitprb.session(files)
                self.assertEqual((rec[45], rec[65]), (0, 0x3b))
            else:
                self.assertIn(b'IDENT ERROR', screen)
                self.assertEqual(list(files), ['WPMEDIA.ID'])
        for fault, reason in [('zero', 8), ('busy', 6)]:
            _, files, _ = self.guest('wait-r1:' + fault)
            _, rows = waitprb.session(files)
            self.assertEqual(rows[0][4:6], ('0/7', '-'))
            self.assertEqual(files['WP00.REC'][518:518+7*96:96], bytes([reason])*7)
        for fault, count in [('stop', 0), ('map', 12), ('short', 2)]:
            _, files, screen = self.guest('wait-r1:' + fault)
            self.assertNotIn(b'DONE', screen)
            self.assertEqual(len(files)-1, count)
            if fault == 'short':
                error = screen.rsplit(b'\x1bE', 1)[1]
                self.assertIn(b'SAVE_ERROR', error)
                self.assertIn(b'PC-8801MA MODE V2', error)
                self.assertIn(b'WRITE/VERIFY FAILED', error)
                self.assertEqual(len(files['WP00.REC']), 6143)

    @staticmethod
    def reseal(files, *, start=0, basic=False, off=False, label=None, change=None):
        ticket = files['WPMEDIA.ID']
        result = {'WPMEDIA.ID': ticket if label is None else ticket[:20] + label}
        for name, data in files.items():
            if not name.endswith('.REC'):
                continue
            rec = bytearray(data)
            log = bytearray(files[name[:4]+'.LOG'])
            if change:
                rec[change[0]] = change[1]
            if basic:
                rec[61] &= 0xfe
            if off:
                rec[42] -= 1
                rec[46] = 1
            if label:
                rec[80:84] = log[58:62] = label
            rec[26] += start
            stem = f'WP{rec[26]:02}'
            log[38:40] = stem[2:].encode()
            log[69:87] = rec[42:51].hex().upper().encode()
            log[88:116] = rec[60:74].hex().upper().encode()
            struct.pack_into('<H', rec, 30, waitprb.crc(log))
            struct.pack_into('<H', rec, 6142, waitprb.crc(rec[:-2]))
            result[stem+'.REC'] = bytes(rec)
            result[stem+'.LOG'] = bytes(log)
        return result

    def test_r1_text_ram(self):
        _, files, _ = self.guest('wait-r1')
        self.assertIn('TR/TW RAM=high-speed', '\n'.join(waitprb.table(files)))
        for offset in (60, 61):
            rec = bytearray(files['WP05.REC'])
            rec[128+offset] ^= 1
            struct.pack_into('<H', rec, 6142, waitprb.crc(rec[:-2]))
            self.reject(files | {'WP05.REC': bytes(rec)}, 'TEXT_RAM')

    def test_r1_sessions(self):
        _, on, _ = self.guest('wait-r1')
        off = self.reseal(on, off=True)
        second = self.reseal(on, start=8)
        self.assertEqual(list(waitprb.split_sessions(off | second)), [11, 12])
        self.assertEqual(list(waitprb.split_sessions(on | self.reseal(off, start=8))), [12, 11])
        for files, code in [(on | second, 'DUPLICATE_CELL'),
                            (self.reseal(on, label=b'MA-2'), 'DISK_CELL')]:
            with self.assertRaises(waitprb.Invalid) as err:
                waitprb.split_sessions(files)
            self.assertEqual(err.exception.code, 'WPRB_' + code)

    def test_r1_orphan_retry(self):
        _, files, _ = self.guest('wait-r1')
        retry = self.reseal(files, start=2)
        prefix = {k: files[k] for k in ('WP00.REC', 'WP00.LOG', 'WP01.LOG')}
        disk = build.LsxDisk((build.HERE / 'images' / build.LSX_IMAGE_NAME).read_bytes())
        image = disk.add(prefix | retry)

        def check(data):
            with redirect_stderr(StringIO()) as warnings:
                parts = waitprb.split_sessions(waitprb.read_return(data))
            self.assertEqual(parts, {12: retry})
            self.assertIn('orphan WP01.LOG', warnings.getvalue())
            return warnings.getvalue()

        self.assertNotIn('CRC', check(image))
        for slot in range(1, 8):
            partial = {k: v for k, v in files.items() if k < f'WP{slot:02}.REC'}
            complete = self.reseal(files, start=slot+1)
            with redirect_stderr(StringIO()):
                self.assertEqual(waitprb.split_sessions(partial | complete), {12: complete})
        log = prefix['WP01.LOG']

        def rejected(data, code):
            with self.assertRaises(waitprb.Invalid) as err:
                waitprb.split_sessions(data)
            self.assertEqual(err.exception.code, 'WPRB_' + code)

        for offset, code in ((0, 'HEADER'), (39, 'HEADER'), (53, 'HEADER'), (69, 'HEADER'),
                             (128, 'ROW'), (192, 'STATS'), (64, 'COUNT'), (896, 'FOOTER')):
            bad = bytearray(log)
            bad[offset] ^= 1
            rejected(prefix | retry | {'WP01.LOG': bytes(bad)}, 'ORPHAN_' + code)
        rejected(prefix | retry | {'WP01.LOG': log[:-1]}, 'ORPHAN_LENGTH')
        rejected(prefix | self.reseal(files, start=2, off=True), 'RETRY_CELL')
        bad = bytearray(retry['WP02.REC'])
        bad[20] = 2
        rejected(prefix | retry | {'WP02.REC': bytes(bad)}, 'HALF_PAIR')
        rejected({'WP00.LOG': files['WP00.LOG']} | self.reseal(files, start=1), 'ORPHAN_PREFIX')
        off = self.reseal(files, off=True)
        rejected(off | {'WP08.LOG': self.reseal(files, start=8)['WP08.LOG']} |
                 self.reseal(files, start=9), 'ORPHAN_PREFIX')
        bad = bytearray(prefix['WP00.REC'])
        bad[-1] ^= 1
        rejected(prefix | retry | {'WP00.REC': bytes(bad)}, 'REC_CRC')
        torn = bytes(512) + prefix['WP00.LOG'][512:]
        rejected(prefix | retry | {'WP01.LOG': torn}, 'ORPHAN_HEADER')
        for stem in (b'WP01', b'WP02'):
            cluster = struct.unpack_from('<H', disk.root, disk.root.index(stem + b'    LOG') + 26)[0]
            pos = disk.sectors[8 + 2 * cluster][0] - 16
            changed = bytearray(image)
            changed[pos + 8] = 0xb0
            if stem == b'WP01':
                c, h, s = image[pos:pos+3]
                self.assertIn(f'WP01.LOG: C{c} H{h} S{s} CRC B0', check(changed))
                changed[pos+16:pos+528] = torn[:512]
                changed[pos+544:pos+1056] = torn[512:]
                self.assertIn('header unverifiable', check(changed))
                changed[pos+544] ^= 1
                rejected(waitprb.read_return(changed), 'ORPHAN_HEADER')
            else:
                with self.assertRaises(build.FatError) as err:
                    waitprb.read_return(changed)
                self.assertEqual(err.exception.code, 'Z80DIAG_LSX_CRC')

    def test_r1_retry(self):
        def series(first, second=()):
            runs = []
            for batch, samples in enumerate((first, second), 1):
                for attempt, count in enumerate(samples, 1):
                    run = bytearray(96)
                    run[:5] = bytes([2, 0, 0, batch, attempt])
                    run[14] = len(runs)+1
                    if count is None:
                        run[6] = 1
                    else:
                        run[5] = 1
                        run[8:14] = bytes.fromhex('1f0300002020')
                        struct.pack_into('<IIIII', run, 16, 64, 64, 64, 1, count+1)
                        run[48] = run[52] = 1
                    runs.append(run)
            return waitprb.stats(runs, 0, 0, timer=True)

        edge = [100, None, 100, None, 100, 100, 105]
        self.assertEqual(series(edge), ([100]*4+[105], False))
        wide = edge[:-1]+[106]
        self.assertEqual(series(wide, edge), ([100]*4+[105], False))
        self.assertEqual(series(wide, wide), ([100]*4+[106], True))
        with self.assertRaises(waitprb.Invalid) as err:
            series(wide)
        self.assertEqual(err.exception.code, 'WPRB_MISSING_REPEAT')
        with self.assertRaises(waitprb.Invalid) as err:
            series(edge, edge)
        self.assertEqual(err.exception.code, 'WPRB_EXTRA_TRIAL')

    def test_session(self):
        disk, files, console = self.guest('wait')
        self.assertEqual(console.count(b'PC-8801mkII MODE V1S 4MHz MANUAL MW/SW1-7 OFF'), 19)
        self.assertEqual(len(files), 38)
        self.assertIn(b'INCOMPLETE - ALL GROUPS BLOCKED', console)
        rec, rows = waitprb.session(files)
        self.assertEqual((rec[42], len(rows)), (13, 102))
        self.assertEqual(rows[3][4:6], ('5/5', '238/238/238 (0.000%)'))
        with tempfile.TemporaryDirectory() as tmp:
            image = Path(tmp)/'out.d88'
            image.write_bytes(disk.add(files))
            out = Path(tmp)/'extracted'
            cli = subprocess.run([sys.executable, waitprb.__file__, image, '--extract', out],
                                 capture_output=True, check=True)
            self.assertIn(b'**BLOCKED**', cli.stdout)
            self.assertEqual(files, {p.name: p.read_bytes() for p in out.iterdir()})
            case = Path(tmp)/'13'
            case.mkdir()
            (case/'run.d88').write_bytes(image.read_bytes())
            (case/'exit').write_text('0')
            inventory = list(waitprb.before(Path(tmp)))
            self.assertEqual(sum(line.startswith('|13|') for line in inventory), 103)
            self.assertIn('DIAG ONLY', next(line for line in inventory if line.startswith('|13|')))
            (case/'exit').write_text('124')
            self.assertIn('TIMEOUT', next(line for line in waitprb.before(Path(tmp)) if line.startswith('|13|')))
        for key, code in (('WP02.REC', 'REC_CRC'), ('WP02.LOG', 'LOG_CRC')):
            mutated = bytearray(files[key])
            mutated[100] ^= 1
            self.reject(files | {key: mutated}, code)
        for pos, code in ((4, 'VERSION'), (140, 'OFFSET'), (512+14, 'TRIAL_ORDER'),
                          (512+28, 'BOUNDARY'), (6141, 'PADDING')):
            rec = bytearray(files['WP02.REC'])
            rec[pos] ^= 1
            struct.pack_into('<H', rec, 6142, waitprb.crc(rec[:-2]))
            self.reject(files | {'WP02.REC': bytes(rec)}, code)
        self.reject({k: v for k, v in files.items() if k != 'WP02.LOG'}, 'HALF_PAIR')
        self.reject({k: v for k, v in files.items() if not k.startswith('WP02')}, 'GAP')
        prefix = {k: v for k, v in files.items() if not k.startswith('WP18')}
        self.reject(prefix, 'TRUNCATED')
        _, volumes, expected = waitprb.diagnostic_books(prefix)
        self.assertEqual((len(volumes), expected), (18, 19))
        changed = dict(files)
        for name, data in files.items():
            if not name.endswith('.REC'):
                continue
            rec = bytearray(data)
            rec[68] = ord('9')
            log = changed[name[:-3]+'LOG'] = files[name[:-3]+'LOG'].replace(b'312E330D', b'312E390D')
            struct.pack_into('<H', rec, 30, waitprb.crc(log))
            struct.pack_into('<H', rec, 6142, waitprb.crc(rec[:-2]))
            changed[name] = bytes(rec)
        self.reject(changed, 'REVISION')

    def reject(self, files, code):
        with self.assertRaises(waitprb.Invalid) as err:
            waitprb.session(files)
        self.assertEqual(err.exception.code, 'WPRB_' + code)

    def test_ma(self):
        _, files, console = self.guest('wait-ma')
        self.assertEqual(console.count(b'PC-8801MA MODE V2 8MHz MANUAL MW/SW1-7 ON'), 19)
        rec, rows = waitprb.session(files)
        self.assertEqual((rec[42], len(rows)), (12, 104))
        self.assertIn('Other reason', '\n'.join(waitprb.table(files, files)))

    def test_irq_replay(self):
        rec = bytearray(6144)
        rec[512:520] = bytes([5, 0, 3, 1, 1, 1, 1, 1])
        start = 576
        expected = [568, 1144, 559, 551]
        for arm, n in enumerate(expected):
            history = []

            def sample(steps):
                history.append(steps)
                return steps >= n

            self.assertEqual(waitirq.threshold(2046, sample), n)
            self.assertEqual(history[:2], [0, 2046])
            self.assertEqual(history[-2:], [n-1, n])
            self.assertLessEqual(len(history), 15)
            struct.pack_into('<BBHIHBB', rec, 528+12*arm, len(history), 1, start, 0, n, 1, 0)
            for steps in history:
                rec[start:start+8] = bytes([3, 0, arm, 1, 1, 1, 0, 0])
                rec[start+12:start+14] = b'\x20\x20'
                struct.pack_into('<HHBBHI', rec, start+16, steps, 64 if arm == 1 else 32,
                                 steps >= n, arm >= 2, 0x9023, 40)
                start += 32
        self.assertEqual(waitirq.replay_single(rec, 512, 2046, 1, 0x9023), (expected, start))
        for offset, reason in ((530, 'ARM'), (592, 'POINT'), (start-12, 'NON_MONOTONE'),
                               (start-10, 'ACCEPT')):
            changed = rec.copy()
            changed[offset] ^= 1
            with self.assertRaises(ValueError) as caught:
                waitirq.replay_single(changed, 512, 2046, 1, 0x9023)
            self.assertEqual(str(caught.exception), 'WPRB_IRQ_'+reason)

    def test_cumulative(self):
        window = waitirq.Interval(4000000, 1)
        counts = [400000, 100000, 390000, 384000]
        accepted = [0, 0, 2000, 2000]
        residual = [1, 1, 1, 1]
        values = waitirq.cumulative(window, counts, accepted, residual)
        self.assertEqual([v.center for v in values], [10, 40, 30, 50, 80, 30])
        for original, index, value, reason in ((accepted, 2, 1999, 'COUNT'), (residual, 2, 12000, 'PRECISION'),
                                               (counts, 3, 383999, 'EXTENSION_MISMATCH')):
            previous = original[index]
            original[index] = value
            with self.assertRaises(ValueError) as caught:
                waitirq.cumulative(window, counts, accepted, residual)
            self.assertEqual(str(caught.exception), 'WPRB_IRQ_'+reason)
            original[index] = previous

    def test_timer_dispatch(self):
        disk, files, _ = self.guest('wait-timer')
        rec, rows = waitprb.session(files)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'12'
            path.mkdir()
            ticket = b'WPM2' + rec[16:20] + struct.pack('<HHQ', 1, 1, 0)
            image = build.LsxDisk(disk.replace('WPMEDIA.ID', ticket)).add(files)
            (path/'run.d88').write_bytes(image)
            (path/'exit').write_text('0')
            report = list(waitbudget.sample_table(Path(tmp), 526, 348, 207))
            line = next(line for line in report if line.startswith('|12|'))
            self.assertIn('17307.69–17307.69', line)
            self.assertTrue(line.endswith('|4|141.5|134.25|0.20/0.26/0.38|'))
        self.assertEqual((rec[28], len(rows)), (15, 4))
        for row in rows[:3]:
            self.assertEqual(row[4:], ('0/5', 'A/64 frames: 1920, 1920, 1920, 1920, 1920', 'POLL_BOUND'))
        for offset, code in ((128+38, 'TIMER_SETUP'), (512+8, 'TIMER_EDGES'), (512+48+1, 'TIMER_SAMPLE')):
            changed = bytearray(rec)
            if code == 'TIMER_SAMPLE':
                changed[512+48:512+50] = b'\0\0'
            else:
                changed[offset] ^= 1
            struct.pack_into('<H', changed, 6142, waitprb.crc(changed[:-2]))
            self.reject(files | {'WP00.REC': changed}, code)

    def test_resend(self):
        _, files, console = self.guest('wait-resend')
        self.assertEqual(len(files), 40)
        self.assertIn(b'SAVE_ERROR WP00', console)
        self.assertEqual(files['WP00.LOG'], files['WP01.LOG'])
        self.assertEqual(files['WP00.REC'], files['WP01.REC'][:-1])
        rec = files['WP01.REC']
        self.assertEqual(rec[8:16], b'nonce001')
        self.assertEqual(waitprb.decode(rec, files['WP01.LOG'], 0)[0], 1)
        self.reject(files, 'LENGTH')  # no automatic salvage
        _, swapped, console = self.guest('wait-swap')
        self.assertIn(b'SAVE_ERROR - STOPPED', console)
        self.assertEqual(set(swapped), {'WP00.LOG', 'WP00.REC'})

    def test_short(self):
        _, files, console = self.guest('wait-short')
        self.assertIn(b'SAVE_ERROR', console)
        self.assertEqual({k: len(v) for k, v in files.items()}, {'WP00.LOG': 1024, 'WP00.REC': 6143})
        self.reject(files, 'LENGTH')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler', required=True)
    parser.add_argument('--guest', required=True)
    ARGS = parser.parse_args()
    unittest.main(argv=[sys.argv[0]])
