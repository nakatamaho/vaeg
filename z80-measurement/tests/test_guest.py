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

"""Execute the IPL and monitor with an isolated synthetic Z80 bus."""

import argparse
import binascii
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
from test_format import IDENT_VECTOR, HERE, builder


def flat_disk(image):
    return b''.join(builder.track_sectors(image, track, range(1, 17))
                    for track in range(builder.TRACKS))


def tiny_program(exit_bdos):
    # Cross the LOG track boundary as well as scrolling the 10-row console.
    message = b'FIRST\r\n' + (b'.' * 66 + b'\r\n') * 65 + b'END\r\n'
    # EI/NOP like the stock sweep; then LD E,'X'; LD C,2; CALL 5;
    # LD DE,msg; LD C,9; CALL 5; exit.
    exit_code = bytes.fromhex('0e 00 cd 05 00') if exit_bdos else bytes.fromhex('c3 00 00')
    prefix = bytes.fromhex('fb 00 1e 58 0e 02 cd 05 00 11')
    bdos9 = bytes.fromhex('0e 09 cd 05 00')
    address = 0x100 + len(prefix) + 2 + len(bdos9) + len(exit_code)
    return prefix + struct.pack('<H', address) + bdos9 + exit_code + message + b'$', b'X' + message


class GuestTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.flat = flat_disk(builder.build(ARGS.assembler))

    def run_guest(self, case, disk=None, role='z80', record=None, failure=None, screen=None):
        with tempfile.TemporaryDirectory(prefix='z80diag-guest-') as temp:
            path = Path(temp)
            (path / 'input').write_bytes(self.flat if disk is None else disk)
            result = subprocess.run([ARGS.guest, str(path / 'input'), str(path / 'output'),
                                     role, case], capture_output=True, text=True, check=False)
            if failure is not None:
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stderr.strip().split(':', 1)[0], failure)
                if screen is not None:
                    self.assertEqual(result.stdout.strip(), screen)
                return
            self.assertEqual(result.returncode, 0, result.stderr)
            if record is None:
                return result.stdout.strip()
            image = path / 'result.d88'
            output = (path / 'output').read_bytes()
            if record == 'log':
                target = builder.head_zero_tracks(builder.LOG_CYLINDER, builder.LOG_TRACKS)
                before = self.flat if disk is None else disk
                for track in range(builder.TRACKS):
                    base = track * builder.TRACK_SIZE
                    start = base + (builder.PAYLOAD_SIZE if track in target else 0)
                    end = base + builder.TRACK_SIZE
                    self.assertEqual(output[start:end], before[start:end],
                                     f'LOG write changed untargeted bytes on track {track}')
            image.write_bytes(builder.make_disk(output))
            result = subprocess.run([sys.executable, str(HERE / 'build.py'), 'extract',
                                     str(image), '--record', record], capture_output=True,
                                    text=True, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            return json.loads(result.stdout)

    def test_write_and_ident(self):
        for role in ('native', 'z80'):
            with self.subTest(role=role):
                result = self.run_guest('write', role=role, record='ident')
                self.assertEqual(result['flags'] & 0x28, 0 if role == 'native' else 0x28)
                self.assertEqual(result['machine_word'], 0xfffe if role == 'native' else None)
                self.assertEqual(result['rom_window'], None if role == 'native' else [0xc3, 0x61])
                self.assertEqual(result['track_mapping'], 'linear' if role == 'native' else 'cylinder')
                self.assertEqual([result[key] for key in ('port_30', 'port_31', 'port_6e', 'port_40')],
                                 [0x12, 0x34, 0x56, 2])

    def test_read_parity(self):
        for offset, code, repair in ((None, None, False), (255, 'Z80DIAG_SCHEMA', False),
                                     (14, 'Z80DIAG_SCHEMA', True), (9, 'Z80DIAG_SCHEMA', True),
                                     (18, 'Z80DIAG_BAD_CRC', False), (17, 'Z80DIAG_SCHEMA', True)):
            with self.subTest(offset=offset):
                wire = bytearray(IDENT_VECTOR.ljust(256, b'\0'))
                if offset == 9:  # inapplicable machine word requires a Z80 fixture
                    wire[8:11] = b'\x29\0\0'
                    struct.pack_into('<H', wire, 18, binascii.crc_hqx(wire[:18], 0xffff))
                builder.decode_record(wire)
                if offset is not None:
                    wire[offset] ^= 2 if offset == 17 else 1
                    if repair:
                        struct.pack_into('<H', wire, 18, binascii.crc_hqx(wire[:18], 0xffff))
                    with self.assertRaises(builder.FormatError) as err:
                        builder.decode_record(wire)
                    self.assertEqual(err.exception.code, code)
                self.assertEqual(self.run_guest('read', self.ident_disk(wire)),
                                 'READ [COMPLETE]' if code is None else 'READ [ABORTED: INVALID RECORD]')

    def ident_disk(self, wire):
        disk = bytearray(self.flat)
        start = (builder.RESULT_SECTOR - 1) * builder.SECTOR_SIZE
        disk[start:start + builder.SECTOR_SIZE] = wire
        return disk

    def test_timeout(self):
        wire = IDENT_VECTOR.ljust(builder.SECTOR_SIZE, b'\0')
        builder.decode_record(wire)
        disk = self.ident_disk(wire)
        self.assertEqual(self.run_guest('read', disk), 'READ [COMPLETE]')
        self.run_guest('timeout', disk, failure='Z80DIAG_READ_TIMEOUT', screen='[ABORTED: 8255 TIMEOUT]')

    def test_ipl_failure_messages(self):
        for case, code, screen in (('ipl-status', 'Z80DIAG_IPL_STATUS', 'IPL IO S'),
                                   ('ipl-timeout', 'Z80DIAG_IPL_TIMEOUT', 'IPL IO T')):
            with self.subTest(case=case):
                self.run_guest('boot', self.flat)
                self.run_guest(case, self.flat, failure=code, screen=screen)

    def test_stock_loads(self):
        for role in ('z80', 'linear'):
            for program in ('all', 'doc'):
                self.run_guest(f'load-{program}', role=role)

    def test_held_key_at_menu_entry(self):
        self.run_guest('held-doc')

    @staticmethod
    def track_id(track):
        return track * builder.TRACK_SIZE + (builder.ADDRESS_SECTOR - 1) * builder.SECTOR_SIZE

    @staticmethod
    def repair_track_crc(disk, offset):
        struct.pack_into('<H', disk, offset + 14, binascii.crc_hqx(disk[offset:offset + 14], 0xffff))

    def test_misleading_probe(self):
        self.run_guest('load-all', role='linear')
        mutated = bytearray(self.flat)
        offset = self.track_id(builder.ADDRESS_PROBE)
        self.assertEqual(mutated[offset + 8], 1)
        mutated[offset + 8] = 2
        self.repair_track_crc(mutated, offset)
        self.assertEqual(self.run_guest('bad-address', mutated, role='linear'),
                         'Z80DIAG_DISK_ADDRESSING')

    def test_ident_write_read_without_mapping(self):
        self.assertEqual(self.run_guest('write', role='linear', record='ident')['track_mapping'], 'linear')
        mutated = bytearray(self.flat)
        mutated[self.track_id(builder.ADDRESS_PROBE)] ^= 1
        result = self.run_guest('write-unknown', mutated, role='linear', record='ident')
        self.assertEqual(result['track_mapping'], 'undetermined')
        self.assertEqual(self.run_guest('bad-address', mutated, role='linear'),
                         'Z80DIAG_DISK_ADDRESSING')
        for case in ('write-probe-status', 'write-probe-timeout'):
            with self.subTest(case=case):
                result = self.run_guest(case, role='linear', record='ident')
                self.assertEqual(result['track_mapping'], 'undetermined')

    def test_probe_role(self):
        self.assertEqual(self.run_guest('write', role='linear', record='ident')['track_mapping'], 'linear')
        self.run_guest('load-all', role='linear')
        mutated = bytearray(self.flat)
        offset = self.track_id(builder.ADDRESS_PROBE)
        self.assertEqual(mutated[offset + 10], 1)
        mutated[offset + 10] = 2
        self.repair_track_crc(mutated, offset)
        result = self.run_guest('write-unknown', mutated, role='linear', record='ident')
        self.assertEqual(result['track_mapping'], 'undetermined')
        self.assertEqual(self.run_guest('bad-address', mutated, role='linear'),
                         'Z80DIAG_DISK_ADDRESSING')

    def test_payload_crc(self):
        self.run_guest('load-all')
        mutated = bytearray(self.flat)
        mutated[4 * builder.TRACK_SIZE] ^= 1
        self.assertEqual(self.run_guest('bad-program', mutated), 'Z80DIAG_PROGRAM_CRC')

    def test_log_preflight(self):
        program, _ = tiny_program(False)
        passing = self.program_disk('zexall', program)
        self.run_guest('jp0', passing, record='log')
        for track in (14, 16, 18):
            with self.subTest(track=track):
                mutated = bytearray(passing)
                offset = self.track_id(track)
                mutated[offset + 11] ^= 1
                self.repair_track_crc(mutated, offset)
                self.assertEqual(self.run_guest('bad-log', mutated), 'Z80DIAG_DISK_ADDRESSING')

    def test_log_track_program_crc(self):
        program, _ = tiny_program(False)
        passing = self.program_disk('zexall', program)
        self.run_guest('jp0', passing, record='log')
        offset = self.track_id(2 * builder.LOG_CYLINDER)
        self.assertEqual(passing[offset + 12:offset + 14], b'\0\0')
        mutated = bytearray(passing)
        mutated[offset + 12] = 1
        self.repair_track_crc(mutated, offset)
        self.assertEqual(self.run_guest('bad-log', mutated), 'Z80DIAG_DISK_ADDRESSING')

    def program_disk(self, name, program):
        disk = bytearray(self.flat)
        tracks = builder.head_zero_tracks(builder.PROGRAM_CYLINDERS[name],
                                          builder.PROGRAM_TRACK_COUNT)
        size = builder.PAYLOAD_SIZE
        payload = program.ljust(len(tracks) * size, b'\0')
        for i, track in enumerate(tracks):
            offset = track * builder.TRACK_SIZE
            disk[offset:offset + size] = payload[i * size:(i + 1) * size]
        offset = self.track_id(tracks[0])
        struct.pack_into('<H', disk, offset + 12, binascii.crc_hqx(payload, 0xffff))
        self.repair_track_crc(disk, offset)
        return disk

    def patch_region(self, disk, start, end, signature, offset, new):
        region = disk[start:end]
        self.assertEqual(region.count(signature), 1, signature.hex(' '))
        target = start + region.index(signature) + offset
        self.assertNotEqual(disk[target:target + len(new)], new)
        mutated = bytearray(disk)
        mutated[target:target + len(new)] = new
        return mutated

    def patch_monitor(self, disk, signature, offset, new):
        return self.patch_region(disk, 256, 13 * 256, signature, offset, new)

    def test_monochrome_attributes(self):
        self.run_guest('boot')
        # Change only the attribute value, not the column byte, in the pair loop.
        mutated = self.patch_monitor(self.flat, bytes.fromhex('06 14 36 80 23 36 00 23 10 f8'), 6, b'\xe8')
        self.run_guest('boot', mutated, failure='Z80DIAG_TEXT_ATTRIBUTES')

    def test_display_restart(self):
        self.run_guest('boot')
        changed = self.patch_monitor(self.flat, bytes.fromhex('3e e4 d3 68 3e 20 d3 51'), 1, b'\x84')
        self.run_guest('boot', changed, failure='Z80DIAG_DISPLAY_RESTART')

    def test_display_vrtc(self):
        for case in ('boot', 'boot-15-high', 'boot-15-fast', 'boot-24-low', 'boot-24-high',
                     'boot-24-fast', 'boot-stuck-high', 'boot-stuck-low'):
            with self.subTest(case=case):
                self.run_guest(case)

    def test_display_wait_mutations(self):
        wait_high = bytes.fromhex('01 00 20 db 40 e6 20 c0')
        for case in ('boot', 'boot-15-fast', 'boot-24-low', 'boot-24-fast'):
            self.run_guest(case)
            for offset, value in ((0, 0xc9), (7, 0xc8), (2, 0x01)):
                with self.subTest(case=case, offset=offset, value=value):
                    changed = self.patch_monitor(self.flat, wait_high, offset, bytes([value]))
                    self.run_guest(case, changed, failure='Z80DIAG_DISPLAY_RESTART')

    def test_ipl_display_ports(self):
        self.run_guest('boot')
        for signature, offset, value in (('3e 03 d3 31', 1, 0x23), ('f3 af d3 53', 3, 0x52)):
            with self.subTest(signature=signature):
                changed = self.patch_region(self.flat, 0, 256, bytes.fromhex(signature),
                                            offset, bytes([value]))
                self.run_guest('boot', changed, failure='Z80DIAG_DISPLAY_RESTART')

    def test_display_characters_at_start(self):
        self.run_guest('boot')
        changed = self.patch_monitor(self.flat, bytes.fromhex('06 50 3e 20 77 23 10 fc'), 3, b'!')
        self.run_guest('boot', changed, failure='Z80DIAG_DISPLAY_RESTART')

    def test_shim_cannot_reset_display(self):
        self.run_guest('load-all')
        # The second shim PIC mask sequence runs after the menu, before 0100h.
        changed = self.patch_monitor(self.flat, bytes.fromhex('af d3 e6 d3 e4 3a'), 2, b'\x51')
        self.run_guest('load-all', changed, failure='Z80DIAG_DISPLAY_RESTART')

    def test_pic_and_interrupt_guard(self):
        program, _ = tiny_program(False)
        disk = self.program_disk('zexall', program)
        self.run_guest('jp0', disk, record='log')
        masked = self.patch_monitor(disk, bytes.fromhex('af d3 e6 d3 e4 db 40 32 05 be'), 3, b'\0\0')
        self.run_guest('jp0', masked, failure='Z80DIAG_EXERCISER_INTERRUPT')
        result = self.run_guest('pending', disk, record='log')
        self.assertEqual(result['state'], 'aborted')
        self.assertEqual(result['text'], '\r\n[INTERRUPT AT 0102h]\r\n')
        no_im1 = self.patch_monitor(disk, bytes.fromhex('ed 56 31 00 bc c3 00 01'), 0, b'\0\0')
        self.run_guest('pending', no_im1, failure='Z80DIAG_FIRMWARE_VECTOR')
        self.run_guest('jp0', disk, role='native', record='log')

    def test_fdd_protocol_negatives(self):
        self.run_guest('load-all')
        atn = self.patch_monitor(self.flat, bytes.fromhex('3e 0e d3 ff f1'), 2, b'\0\0')
        self.run_guest('load-all', atn, failure='Z80DIAG_PPI_PROTOCOL')
        no_wait = self.patch_monitor(self.flat, bytes.fromhex('3e 0d d3 ff 0e 00 cd'), 6, b'\0\0\0')
        self.run_guest('load-all', no_wait, failure='Z80DIAG_PPI_PROTOCOL')
        eot = self.patch_monitor(self.flat, bytes.fromhex('16 0c 1e 01 79'), 1, b'\x10')
        self.run_guest('load-all', eot, failure='Z80DIAG_FDD_EOT')

    def test_fdd_send_wait_negatives(self):
        # Each signature ends at the CALL opcode in the assembled monitor.
        for wait, signature in (
            ('ATN RFD', '3e 0f d3 ff c5 01 02 02 cd'),
            ('send RFD', 'f1 c5 f5 01 02 02 cd'),
            ('DAC rise', '3e 09 d3 ff 01 04 04 cd'),
            ('DAC fall', '3e 08 d3 ff 0e 00 cd'),
        ):
            with self.subTest(wait=wait):
                self.run_guest('load-all', self.flat)
                signature = bytes.fromhex(signature)
                mutated = self.patch_monitor(self.flat, signature, len(signature) - 1, b'\0\0\0')
                self.run_guest('load-all', mutated, failure='Z80DIAG_PPI_PROTOCOL')

    def test_system_port_write_forbidden(self):
        self.run_guest('load-all')
        sync_off = bytes.fromhex('3e 11 d3 40')
        for offset, value in ((3, 0x10), (1, 0x10), (1, 0x13), (1, 0x15), (1, 0x31), (1, 0x01)):
            with self.subTest(offset=offset, value=value):
                changed = self.patch_monitor(self.flat, sync_off, offset, bytes([value]))
                self.run_guest('load-all', changed, failure='Z80DIAG_SYSTEM_PORT_WRITE')

    def test_shim(self):
        for case in ('jp0', 'bdos0', 'abort', 'early-abort'):
            with self.subTest(case=case):
                bdos0 = case == 'bdos0'
                name = 'zexdoc' if bdos0 else 'zexall'
                program, expected = tiny_program(bdos0)
                disk = self.program_disk(name, program)
                result = self.run_guest(case, disk, role='linear' if bdos0 else 'z80', record='log')
                aborted = case in ('abort', 'early-abort')
                if aborted:
                    expected = b'X'
                self.assertEqual(result, dict(version=2, type='LOG', program=name.upper(),
                                              state='aborted' if aborted else 'complete',
                                              length=len(expected), text=expected.decode('ascii')))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assembler', required=True)
    parser.add_argument('--guest', required=True)
    ARGS = parser.parse_args()
    unittest.main(argv=[sys.argv[0]])
