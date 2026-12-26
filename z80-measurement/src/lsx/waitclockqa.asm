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

; Cold boot only. No mkII, IDENT failure or combined IRQ profile.
; Fixture RUNs remain invalid. R1 valid means local acquisition only:
; both profiles retain POLL_BOUND because service is unqualified.
clock_qa:
    ld a,(stop_code)
    or a
    ret nz
    ld a,(ix+0)
    cp 131
    ret nc
    ld (ix+5),90h
    ld (ix+11),6
    ld (ix+29),1
    ld (ix+30),8
    sub 128
    ld b,a
    ld a,0f8h
    jr z,qa_setting
qa_shift:
    add a,a
    djnz qa_shift
qa_setting:
    ld (qa_ports+7),a
    push ix
    pop hl
    ld de,31
    add hl,de
    ex de,hl
    ld hl,qa_ports
    ld bc,16
    ldir
if r1
    ld a,1
    ld (batch),a
qa_set:
    xor a
    ld (valid),a
    ld (attempt),a
endif
qa_trial:
    ld iy,(cursor)
    inc (ix+14)
    ld a,(ix+14)
if r1
    ld (iy+14),a
    ld hl,attempt
    inc (hl)
    ld a,(hl)
    ld (iy+4),a
else
    ld (iy+4),a
    ld (iy+14),a
endif
    ld (iy+0),2
    ld a,(rec+27)
    ld (iy+1),a
if r1
    ld a,(batch)
    ld (iy+3),a
else
    ld (iy+3),1
endif
    ld hl,(rec+28)
    inc hl
    ld (rec+28),hl
    ld hl,(cursor)
    ld de,96
    add hl,de
    ld (cursor),hl
    ld hl,clock_code
    ld de,9000h
    ld bc,clock_end-clock_code
    ldir
    ld a,(qa_ports+7)
    ld b,a
    di
    push ix
    ld (old_sp),sp
    ld sp,97f0h
    call 9000h
    cp 13
    jp z,fatal
    ld sp,(old_sp)
    pop ix
    ei
    or a
    jr z,qa_snapshot
    ld (iy+6),a
if r1
    jp qa_invalid
else
    ld (ix+11),a
    ld (stop_code),a
    ret
endif
qa_snapshot:
if r1
    ld (iy+5),1
else
    ld (iy+6),6
endif
    ld (iy+8),1fh
    ld (iy+9),3
    ld (iy+12),20h
    ld (iy+13),20h
    ld (iy+16),64
    ld (iy+20),64
    ld (iy+24),64
    push iy
    pop hl
    ld de,28
    add hl,de
    ex de,hl
    ld hl,6500h
    ld bc,4
    ldir
    ld hl,6800h
    ld bc,4
    ldir
    ld hl,(6504h)
    ld (iy+48),l
    ld (iy+49),h
    ld hl,(6804h)
    ld (iy+52),l
    ld (iy+53),h
if r1
    ld hl,(6800h)
    ld de,(6500h)
    or a
    sbc hl,de
    jr c,qa_bad
    ld a,h
    or l
    jr z,qa_bad
    ld de,(6802h)
    ld a,d
    or e
    jr nz,qa_bad
    call insert
    ld a,(valid)
    cp 5
    jp z,spread
    jr qa_invalid
qa_bad:
    ld (iy+5),0
    ld (iy+6),8
qa_invalid:
    ld a,(attempt)
    cp 7
    jp c,qa_trial
    ld (ix+11),14
else
    ld a,(ix+14)
    cp 5
    jp c,qa_trial
endif
    ret
qa_ports: db 44h,27h,45h,30h,44h,24h,45h,0f8h,44h,25h,45h,0,44h,27h,45h,5
