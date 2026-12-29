<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# Native μPD9002 I/O traps in V3 mode

A V3 guest can intercept selected port accesses while executing native
instructions. In vaeg the CPU takes a trap **before** dispatching the
access to the device. A guest handler can therefore supply the result
of an IN or consume an OUT without changing the program that issued it.

This note describes the native path in vaeg and a small cursor
readback experiment. For the historical evidence, including CoBit's
1992 98IOE example, see [the CPU notes, §9](upd9002-upd70008-mode.md).
The register names in that account are experimental. The results below
were observed in vaeg, with no physical-machine verification.

## Select two ports

The register block is output-only in [upd9002_regs.c](../../io/upd9002_regs.c).
Reset clears the ranges and control byte. The following table gives
the byte writes for a guest that needs only ports 0060h and 0062h.

| Register ports | Bytes in increasing port order | Meaning |
| --- | --- | --- |
| FFE0h–FFE1h | 60 00 | First range, inclusive start |
| FFE2h–FFE3h | 60 00 | First range, inclusive end |
| FFE4h–FFE5h | 62 00 | Second range, inclusive start |
| FFE6h–FFE7h | 62 00 | Second range, inclusive end |
| FFEFh | 03 | Enable IN and OUT after the handlers are installed |

Two single-port ranges leave 0061h alone. An all-zero range still
matches port zero when the direction is enabled.

[The native matcher](../../cpu/upd9002/upd9002_mn.c) tests FFEFh bit 0
for IN and bit 1 for OUT. It exempts FFE0h–FFFFh before comparing
addresses. Bit 4 selects the address comparison independently of the
transfer width.

| FFEFh | Address compared by native_iotrap | Example with the ranges above |
| --- | --- | --- |
| 00h | Neither direction enabled | Both ports go to normal device dispatch |
| 03h | Full 16-bit port | 0062h matches, 0162h does not |
| 13h | Low eight bits of the port | 0062h and 0162h both match |

These are the comparisons implemented by vaeg. The historic term
*word-port trapping* can be misleading here. With bit 4 set, check the
original DX in the handler if high-byte aliases matter. For the separate
μPD70008-compatible path see [the adapter](../../cpu/upd9002_upd70008.cpp).

## Resume at the next instruction

The native scalar IN and OUT handlers call `native_iotrap` with the
resolved port. On a match the CPU raises vector 7Ch for IN or 7Dh for
OUT. [The exception entry](../../cpu/upd9002/upd9002_core.c) pushes
the flags image, CS and the instruction's starting IP in that order,
then clears IF and TF. At entry, before any handler pushes, the stack
contains saved IP at SP, CS at SP+2 and flags at SP+4.

Decode at the saved CS:IP. For unprefixed scalar instructions the
handler can use this table.

| Opcodes | Port source | Data register | Bytes to advance |
| --- | --- | --- | --- |
| E4h / E6h | Following byte | AL | 2 |
| E5h / E7h | Following byte | AX | 2 |
| ECh / EEh | DX | AL | 1 |
| EDh / EFh | DX | AX | 1 |

In each pair the first opcode reads and the second writes. Count any
prefix bytes separately. The table covers scalar transfers only. For
a byte read replace AL and preserve AH. For a write consume the guest
value. Preserve unrelated registers, advance the **saved** IP past the
instruction and return with IRET. An unchanged IP repeats the trap.
The CPU has issued no device operation that needs to be undone.

## Worked example — GDC cursor readback

The guest supplied a small state machine for a text cursor. The vaeg
device map stayed unchanged. A guest INT 18h handler recorded the
byte offset in DX on AH=13h. Dividing by two gives the display cell
index. The port handlers used that index as follows.

1. With no pending reply, IN from 0060h returned 04h.
2. OUT of E0h to 0062h captured the current cell index and reset the
   reply position. IN from 0060h then returned 05h.
3. Five byte reads from 0062h returned the low and high index bytes,
   followed by three zero bytes. After the fifth read, status returned
   to 04h.

For a reproducible check, use zero-based row 12 and column 23 with
80 columns. Set DX to 07AEh, twice the cell index 03D7h. The reply
must be `D7 03 00 00 00`. A synthetic DOS probe on emulated VA and
VA2 exercised both immediate and DX addressing, checked all five
bytes and verified the data-ready bit cleared. The trailing zeros
and simplified status are properties of this guest handler. Other GDC
commands, graphics state and hardware timing remain outside the test.

A useful failure signature is a cursor value of FFFFh. On a VA2 run
without the handler, both address reads returned FFh. Converting that
index to a row with an 8-bit DIV by 80 yields a quotient of 819, which
does not fit in AL. The resulting divide exception can look like a
zero divisor even though the divisor is nonzero.

## Ownership and removal

Start with trapping disabled and exclusive access to the registers.
Save the old vectors and install both handlers before enabling either
direction. Keep interrupts masked during the transition. The example
handler uses only memory while servicing the trap. A handler that
forwards a matching port access must disable trapping first to avoid
recursion. Account for interrupt handlers that might access those
ports before enabling interrupts.

On removal verify ownership of the vectors, disable trapping with
00h at FFEFh, restore the vectors and only then release the handler
memory. There is no register readback to recover a previous owner's
ranges. Restoring the interrupt vectors alone cannot restore its
configuration.
