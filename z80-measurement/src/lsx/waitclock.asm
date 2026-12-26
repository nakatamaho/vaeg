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

; Qualified use requires independent Fref, device ownership, established
; prescale, IRQ isolation and bounded service. R1 dispatches this DI kernel
; for unqualified diagnostics only, as does the QA fixture. B=24h value.
; Return A=0/1/5/6/13. A=13 forbids reentry to the OS.
    org 9000h
    di
    call ready
    ret nz
    ld a,27h
    out (44h),a
    call ready
    ret nz
    ld a,30h
    out (45h),a
    call ready
    jp nz,restore_failed
    ld a,24h
    out (44h),a
    call ready
    jp nz,restore_failed
    ld a,b
    out (45h),a
    call ready
    jp nz,restore_failed
    ld a,25h
    out (44h),a
    call ready
    jp nz,restore_failed
    xor a
    out (45h),a
    call ready
    jp nz,restore_failed
    ld a,27h
    out (44h),a
    call ready
    jp nz,restore_failed
    ld de,0
seek_low:
    inc de
    ld a,d
    or e
    jp z,timeout
    in a,(40h)
    and 20h
    jr nz,seek_low
    ld ix,6500h
    ld bc,129
    ld hl,0
    ld de,0
    exx
    ld de,0
    exx
    ld a,0cah
    ld (polarity),a
    ld a,5
    out (45h),a
sample:
    in a,(44h)
    bit 0,a
    jp z,vpoll
    inc de
    ld a,d
    or e
    jp nz,clear
    inc hl
    ld a,h
    or l
    jp z,overflow
clear:
    in a,(44h)
    and 80h
    jp z,send
    in a,(44h)
    and 80h
    jp nz,late
send:
    ld a,15h
    out (45h),a
    ; R1_BUSY_PAD
    in a,(44h)
    and 81h
    jp z,vpoll
    in a,(44h)
    and 81h
    jp nz,late
vpoll:
    exx
    inc de
    ld a,d
    or e
    jp z,watchdog
    exx
    in a,(40h)
    and 20h
polarity:
    jp z,sample
    ld (ix+0),e
    ld (ix+1),d
    ld (ix+2),l
    ld (ix+3),h
    exx
    ld (ix+4),e
    ld (ix+5),d
    ld de,0
    exx
    inc ix
    inc ix
    inc ix
    inc ix
    inc ix
    inc ix
    dec bc
    ld a,b
    or c
    jp z,stop
    ld a,(polarity)
    xor 8
    ld (polarity),a
    jp sample
watchdog:
    exx
timeout:
    ld a,1
    jr stop
overflow:
    ld a,5
    jr stop
late:
    ld a,6
stop:
    push af
    call ready
    jr nz,failed
    ld a,30h
    out (45h),a
    call ready
    jr nz,failed
    in a,(44h)
    and 83h
    jr nz,failed
    pop af
    ret
failed:
    pop af
restore_failed:
    ld a,13
    ret
ready:
    ld c,0
again:
    in a,(44h)
    and 80h
    ret z
    dec c
    jr nz,again
    ld a,6
    or a
    ret
