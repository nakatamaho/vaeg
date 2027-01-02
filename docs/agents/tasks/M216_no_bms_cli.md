<!-- SPDX-License-Identifier: BSD-2-Clause
     Copyright (c) 2026 Nakata Maho -->

# M216 — Reproduce a VA configuration without I/O bank memory

Add `--no-bms` to the SDL CLI so a run can use a machine without an I/O
bank memory board even when its saved configuration enables the board.
Apply the override to the active device on each reset. Keep the stored
preference and configuration saves independent of the override.

The gate is machine-verifiable. Build the SDL target, check the CLI help
and run `vaeg --selftest`. Verify parsing with the VA2 model, application
over a configuration that enables the board, preservation of the stored
preference and normal startup configuration after the override is cleared.
The option leaves the defaults and the emulated BMS interface as they are.
