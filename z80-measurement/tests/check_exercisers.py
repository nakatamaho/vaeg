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

"""Run the disk's stock ZEX program bytes against existing role tables."""

import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

sys.dont_write_bytecode = True
from test_format import HERE, builder

sys.path.insert(0, str(HERE.parent / 'tools/cpmva/zex'))
from probe_results import ResultError, group_signature, load_expectation_file, parse_zex

TABLES = {
    ('upd70008', 'zexall'): 'upd9002_zexall_expected.txt',
    ('upd70008', 'zexdoc'): 'upd9002_zexdoc_expected.txt',
    ('upd780', 'zexall'): 'upd780_zexall_expected.txt',
}


def program_from_image(disk, name, stock):
    cylinder = builder.PROGRAM_CYLINDERS[name]
    data = b''.join(builder.track_sectors(disk, t, builder.PAYLOAD_SECTORS)
                    for t in builder.head_zero_tracks(cylinder, builder.PROGRAM_TRACK_COUNT))
    if data != stock.ljust(len(data), b'\0'):
        raise ValueError(f'Z80DIAG_PROGRAM_BYTES: {name} disk payload differs from stock image')
    return data[:len(stock)]


def compare(text, role, name):
    expected = load_expectation_file(HERE.parent / 'tests/z80_compat' / TABLES[role, name])
    actual = [group_signature(group) for group in parse_zex(text)]
    differences = [(i, want, got) for i, (want, got) in enumerate(zip(expected, actual), 1)
                   if want != got]
    if differences or len(actual) != len(expected):
        raise ValueError(f'Z80DIAG_ZEX_TABLE: {role}/{name}: groups {len(actual)}/{len(expected)}; '
                         f'differences (group, expected, actual): {differences}')
    return len(actual)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assembler', required=True)
    parser.add_argument('--runner', required=True, type=Path)
    parser.add_argument('--image', required=True, type=Path)
    parser.add_argument('--output-dir', required=True, type=Path)
    parser.add_argument('--role', choices=('upd70008', 'upd780'))
    parser.add_argument('--program', choices=builder.PROGRAM_CYLINDERS)
    args = parser.parse_args()
    stock = builder.components(args.assembler)[2]
    disk = args.image.read_bytes()
    cases = [(role, name) for role, name in TABLES
             if args.role in (None, role) and args.program in (None, name)]
    if not cases:
        parser.error('no existing expectation table for this role/program')
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    failed = False
    for role, name in cases:
        stem = output / f'{role}-{name}'
        program = stem.with_suffix('.com')
        console = stem.with_suffix('.console')
        data = program_from_image(disk, name, stock[name])
        program.write_bytes(data)
        print(f'{role}/{name} SHA-256 {hashlib.sha256(data).hexdigest()}', flush=True)
        command = [str(args.runner.resolve()), '--role', role, '--dir', str(output),
                   '--console', str(console), str(program)]
        with stem.with_suffix('.log').open('wb') as log:
            result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=False)
        print(f'{role}/{name} runner exit={result.returncode}', flush=True)
        try:
            if result.returncode:
                raise ValueError('Z80DIAG_RUNNER_FAILED')
            groups = compare(console.read_text(encoding='ascii'), role, name)
            print(f'PASS {role}/{name}: {groups} groups')
        except (ValueError, ResultError) as error:
            print(f'FAIL {role}/{name}: {error}', file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
