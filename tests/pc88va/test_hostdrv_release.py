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
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]


def check_assembly(args):
    with tempfile.TemporaryDirectory(prefix="hostdrv-assembly-", dir=Path.cwd()) as tmp:
        fresh = Path(tmp) / "hostdrv.com"
        subprocess.run([args.nasm, "-w+error", "-f", "bin", "-I",
                        args.source_dir.as_posix() + "/", "-o", str(fresh),
                        str(args.source_dir / "hostdrv.asm")], check=True)
        if fresh.read_bytes() != args.hostdrv.read_bytes():
            raise SystemExit("HOSTDRV_BUILD_MISMATCH: fresh assembly differs from guest/hostdrv.com")
    print("Fresh HOSTDRV assembly matches the CMake target")


def check_bundle(args):
    with tempfile.TemporaryDirectory(prefix="hostdrv-bundle-", dir=Path.cwd()) as tmp:
        root = Path(tmp)
        command = [sys.executable, str(ROOT / "tools/pc88va/hostdrv/stage_bundle_program.py")]

        def stage(source, output):
            return subprocess.run([*command, "--input", str(source), "--output", str(output)],
                                  capture_output=True, text=True)

        good = args.hostdrv.read_bytes()
        output = root / "HOSTDRV.COM"
        result = stage(args.hostdrv, output)
        if result.returncode != 0:
            raise SystemExit(f"Valid HOSTDRV input rejected: {result.stderr}")
        if output.read_bytes() != good:
            raise SystemExit("Staged HOSTDRV.COM differs from the validated input")
        print("Valid HOSTDRV.COM staged successfully")

        def expect_rejected(source, code):
            rejected = root / "rejected.com"
            result = stage(source, rejected)
            error_code, _, _ = result.stderr.strip().partition(": ")
            if (result.returncode, error_code, rejected.exists()) != (1, code, False):
                raise SystemExit(f"Expected {code} and no staged file, got exit {result.returncode}:\n"
                                 f"{result.stdout}{result.stderr}")
            print(f"Observed {code} as expected")

        data = bytearray(good)
        data[-1] ^= 1
        mutant = root / "mutant.com"
        mutant.write_bytes(data)
        expect_rejected(mutant, "HOSTDRV_SHA256_MISMATCH")
        expect_rejected(root / "absent.com", "HOSTDRV_INPUT_MISSING")


def check_script_policy(args):
    env = dict(os.environ)
    env.pop("VAEG_PUBLIC_PRESET", None)
    policy = ROOT / "cmake/hostdrv_script_policy.cmake"
    baseline = ["-DVAEG_ENABLE_TESTS=ON", "-DCMAKE_SYSTEM_NAME=Linux"]
    opt_in = "-DVAEG_ENABLE_HOSTDRV_SCRIPT_QA=ON"

    def run(flags, code=None, preset=None):
        child_env = env if preset is None else dict(env, VAEG_PUBLIC_PRESET=preset)
        result = subprocess.run([args.cmake, *flags, "-P", str(policy)], env=child_env,
                                capture_output=True, text=True, check=False)
        if code is None:
            if result.returncode or "HOSTDRV_SCRIPT_QA_" in result.stderr:
                raise SystemExit(f"HOSTDRV_SCRIPT_QA_UNEXPECTED_REJECTION: {result.stderr}")
        elif result.returncode == 0 or [line.strip() for line in result.stderr.splitlines()
                                        if line.strip().startswith("HOSTDRV_SCRIPT_QA_")] != [code]:
            raise SystemExit(f"Expected {code}, got exit {result.returncode}:\n{result.stderr}")

    run([*baseline, "-DVAEG_PUBLIC_BUILD=ON"])
    run([*baseline, opt_in])
    run([*baseline, opt_in, "-DVAEG_PUBLIC_BUILD=ON"], "HOSTDRV_SCRIPT_QA_PUBLIC_FORBIDDEN")
    run([*baseline, opt_in], "HOSTDRV_SCRIPT_QA_PRESET_FORBIDDEN", preset="linux-release")
    run(["-DVAEG_ENABLE_TESTS=OFF", baseline[1], opt_in], "HOSTDRV_SCRIPT_QA_TESTS_REQUIRED")
    run([baseline[0], "-DCMAKE_SYSTEM_NAME=Windows", opt_in], "HOSTDRV_SCRIPT_QA_LINUX_ONLY")
    print("HOSTDRV_SCRIPT_QA_POLICY_OK")


def check_script_hook(args):
    binary = args.worker.read_bytes()
    markers = (b"HOSTDRV_SCRIPT_INVALID_ACTION", b"HOSTDRV_SCRIPT_CONNECT_FAILED",
               b"HOSTDRV_SCRIPT_STATUS_OK")
    expected = args.expected == "present"
    if any((marker in binary) != expected for marker in markers):
        raise SystemExit(f"HOSTDRV_SCRIPT_HOOK_MISMATCH: expected {args.expected}")
    print(f"HOSTDRV_SCRIPT_HOOK_OK: {args.expected}")


def main():
    parser = argparse.ArgumentParser(description="Check the HOSTDRV COM bundle and scripted-grant boundary")
    subparsers = parser.add_subparsers(required=True)
    assembly = subparsers.add_parser("assembly")
    assembly.add_argument("nasm")
    assembly.add_argument("source_dir", type=Path)
    assembly.add_argument("hostdrv", type=Path)
    assembly.set_defaults(check=check_assembly)
    bundle = subparsers.add_parser("bundle")
    bundle.add_argument("hostdrv", type=Path)
    bundle.set_defaults(check=check_bundle)
    policy = subparsers.add_parser("script-policy")
    policy.add_argument("cmake")
    policy.set_defaults(check=check_script_policy)
    hook = subparsers.add_parser("script-hook")
    hook.add_argument("worker", type=Path)
    hook.add_argument("expected", choices=("present", "absent"))
    hook.set_defaults(check=check_script_hook)
    args = parser.parse_args()
    args.check(args)


if __name__ == "__main__":
    main()
