#!/usr/bin/env python3
# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
# 1. Redistributions of source code must retain the above copyright notice,
#    this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
# WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
# IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
# OF THE POSSIBILITY OF SUCH DAMAGE.

import argparse
import hashlib
from pathlib import Path

# NASM 2.16.01; byte-identical with Ubuntu 24.04 and 26.04 NASM packages.
HOSTDRV_SHA256 = "b0db68658a2dbe3475916d835efc6aee5972080847dc5399a535c0e33264d2ad"


def main():
    parser = argparse.ArgumentParser(description="Validate and stage HOSTDRV.COM for the guest-driver bundle")
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    try:
        if not args.input.is_file():
            raise FileNotFoundError(args.input)
        data = args.input.read_bytes()
    except FileNotFoundError:
        raise SystemExit("HOSTDRV_INPUT_MISSING: HOSTDRV input does not exist")

    actual = hashlib.sha256(data).hexdigest()
    if actual != HOSTDRV_SHA256:
        raise SystemExit(f"HOSTDRV_SHA256_MISMATCH: HOSTDRV.COM SHA-256 changed: {actual}")

    # Stage only the bytes just checked, without reopening the input.
    args.output.write_bytes(data)


if __name__ == "__main__":
    main()
