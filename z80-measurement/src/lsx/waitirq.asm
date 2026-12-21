; Copyright (c) 2026 Nakata Maho
;
; Redistribution and use in source and binary forms, with or without
; modification, are permitted provided that the following conditions
; are met:
; 1. Redistributions of source code must retain the above copyright
;    notice, this list of conditions and the following disclaimer.
; 2. Redistributions in binary form must reproduce the above copyright
;    notice, this list of conditions and the following disclaimer in the
;    documentation and/or other materials provided with the distribution.
;
; THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
; IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
; WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
; DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
; INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
; (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
; SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
; HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
; STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
; IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
; POSSIBILITY OF SUCH DAMAGE.

; HOLD-OUT primitives only. No default vector, mask or pending IRQ assumption.
; Caller must supply ownership, cleared/armed source, IM2 and bound proofs.
    org 9000h
; Single point: patch target to 9FFEh-n; fill 9800..9FFD with zero and
; 9FFE..9FFF with DB 44. Put the readout at A000. Enter via JP, not CALL.
single:
    di
    ld sp,97f0h
    ld b,0
    ld de,0
wait_low:
    inc de
    ld a,d
    or e
    jp z,failed
    in a,(40h)
    and 20h
    jr nz,wait_low
    ld de,0
wait_high:
    inc de
    ld a,d
    or e
    jp z,failed
    in a,(40h)
    and 20h
    jr z,wait_high
    ld a,05h
    out (45h),a
    ei
    nop
resume:
    di
target:
    jp 9ffeh
failed:
    ld a,1
    ld (8f0fh),a
    jp 0a000h+readout_end-readout
readout:
    ld (8f00h),a
    ld a,b
    ld (8f01h),a
    ld hl,(97eeh)
    ld (8f02h),hl
    in a,(40h)
    ld (8f04h),a
readout_end:
; Copy the selected ISR, including RETI, to 8A00.
j0:
    inc b
    reti
j8:
    inc b
    defs 8,0
    reti
; mkII continuous poll. Enter immediately after a confirmed rising edge.
; C32 replaces the jump to poll with a jump to the 32 NOPs before poll,
; and enters there on the first iteration as well. Same JP cost on all arms.
cumulative:
    ld bc,512
    ld de,0
    ld hl,0
    ld (8f10h),hl
    ld (8f12h),hl
    ld (8f14h),hl
    ld (8f16h),hl
    ld a,0c2h
    ld (polarity),a
    ei
first:
    jp poll
pad:
    defs 32,0
poll:
    inc de
    ld a,d
    or e
    jp z,expired
    in a,(40h)
    and 20h
polarity:
    jp nz,poll
    ld hl,(8f10h)
    add hl,de
    ld (8f10h),hl
    ld hl,(8f12h)
    ld de,0
    adc hl,de
    ld (8f12h),hl
    jp c,expired
    dec bc
    ld a,b
    or c
    jr z,finish
    ld a,(polarity)
    xor 8
    ld (polarity),a
next:
    jp poll
expired:
    di
    ld a,5
    ret
finish:
    di
    ld a,(8f16h)
    ret
; Requires the independently verified E4 value and source-clear protocol.
; Patch the tail at extend to POP HL; POP AF; EI; RETI for Q0.
handler:
    push af
    push hl
    ld hl,(8f14h)
    inc hl
    ld (8f14h),hl
    ld a,h
    or l
    jr nz,rearm
    ld a,5
    ld (8f16h),a
rearm:
    ld a,(8c00h)
    out (0e4h),a
extend:
    defs 32,0
restore:
    pop hl
    pop af
    ei
    reti
