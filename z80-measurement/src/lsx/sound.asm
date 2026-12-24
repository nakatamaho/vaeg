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

; LSX AUTOEXEC resident. Like WAITPRB R2, never map an extension on mkII.
    org 0b000h
    di
    ld sp,0aff0h
    ld hl,0e4b9h        ; LD8X WK40, immediately after WKE6
    ld a,(7)
    cp 0c9h
    jr z,shadow
    ld h,0eeh           ; LD88
shadow:
    ld a,(hl)
    and 5fh             ; SING and BEEP off. IN 40h is NOT the latch.
    ld (hl),a
    ld (quiet),a
    out (40h),a
    in a,(31h)
    ld (switches),a
    ld hl,raw31
    call hex
    in a,(6eh)
    ld (speed),a
    ld hl,raw6e
    call hex
    include "flags.asm"
    and 28h
    cp 28h
    jp nz,unknown
    in a,(30h)
    and 1
    jp z,unknown
    ld a,20h
    out (31h),a
    ld hl,(79d5h)
    ld de,(79d7h)
    ld a,22h            ; pinned LD88 / LD8X WK31
    out (31h),a
    ld a,d
    cp 13
    jp nz,unknown
    ld bc,2e31h
    or a
    sbc hl,bc
    jp nz,unknown
    ld a,e
    ld (version),a
    cp '9'
    jr z,ma
    cp '3'
    jp nz,unknown
    ld a,(switches)
    bit 7,a
    jp z,unknown
    ld de,mkii          ; no H or 8 MHz on mkII
    jr show
ma:
    ld a,(speed)
    bit 7,a
    jr nz,mode
    ld a,'8'
    ld (mhz),a
    ld hl,10000
    ld (first),hl
    ld hl,12800
    ld (second),hl
mode:
    ld a,(switches)
    and 0c0h
    ld de,model_ma
    cp 80h
    jr z,show
    ld hl,7400
    ld a,(mhz)
    cp '4'
    jr z,control
    ld hl,12800
control:
    ld (first),hl
    ld a,(switches)
    bit 7,a
    ld hl,'H' * 256 + '1'
    jr nz,save_mode
    ld hl,' ' * 256 + '2'
save_mode:
    ld (mode_text),hl
show:
    ei
    push de
    ld de,title
    call print
    pop de
    call print
    ld de,settings
    call print
    ld a,'1'
next_pair:
    ld (round),a
    ld de,line1
    call print
    call pause
    ld hl,(first)
    call tone
    ei
    ld a,(mode_text+1)
    cp 'S'
    jr nz,advance
    ld de,line2
    call print
    call pause
    di
    call blank
    jp nz,failed
    ld a,0e0h
    out (68h),a
    ld hl,(second)
    call tone
    call blank
    ; B51EC800: always restore, even if the blank wait timed out.
    ld a,0a0h
    out (68h),a
    ld a,0c8h
    out (64h),a
    ld a,0f3h
    out (64h),a
    ld a,0b7h
    out (65h),a
    ld a,08bh
    out (65h),a
    ld a,43h
    out (51h),a
    ld a,0e4h
    out (68h),a
    ld a,20h
    out (51h),a
    jp nz,failed
    ei
advance:
    ld a,(round)
    inc a
    cp '4'
    jr nz,next_pair
    ld de,done
    call print
key:
    ld c,6              ; direct console input, no echo or Ctrl-C exit
    ld e,0ffh
    call 5
    or a
    jr z,key
    jp 0b000h
unknown:
    ld de,title
    ei
    call print
    ld de,bad
    jr stop
failed:
    ld de,timeout
stop:
    ei
    call print
halted:
    halt
    jr halted

; Both tones use this one counted loop, including its final low edge.
; C holds the latch; neither interrupts nor beam position pace the edges.
tone:
    di
    ld a,(quiet)
    ld c,a
edge:
    ld a,c
    xor 80h
    out (40h),a
    ld c,a
    ld b,160
delay:
    djnz delay
    dec hl
    ld a,h
    or l
    jr nz,edge
    ret
pause:
    ld hl,(first)
    srl h
    rr l
    srl h
    rr l
silent:
    ld b,160
wait_loop:
    djnz wait_loop
    dec hl
    ld a,h
    or l
    jr nz,silent
    ret
blank:
    ld c,0
    call phase
    ret nz
    ld c,20h
phase:
    ld hl,0ffffh
poll:
    in a,(40h)
    and 20h
    cp c
    ret z
    dec hl
    ld a,h
    or l
    jr nz,poll
    inc a               ; NZ: timeout
    ret
hex:
    push af
    rrca
    rrca
    rrca
    rrca
    call digit
    pop af
digit:
    and 15
    add a,'0'
    cp ':'
    jr c,store
    add a,7
store:
    ld (hl),a
    inc hl
    ret
print:
    ld c,9
    jp 5
quiet: db 0
switches: db 0
speed: db 0
first: dw 5100
second: dw 6900
title: db 1ah,'M209 SOUND 00000000  $'
mkii: db 'PC-8801mkII$'
model_ma: db 'PC-8801MA$'
settings: db '  V'
mode_text: db '1S  '
mhz: db '4 MHz',13,10,'N88-BASIC 1.'
version: db '?  IN 31h='
raw31: db '??  IN 6Eh='
raw6e: db '??',13,10,13,10,'$'
line1: db 'ROUND '
round: db '1/3  TONE 1: TEXT DMA ON',13,10,'$'
line2: db '           TONE 2: TEXT DMA OFF (BLANK SCREEN)',13,10,13,10,'$'
done: db 13,10,'DONE - PRESS SPACE TO REPEAT',13,10,'$'
bad: db 'UNKNOWN MACHINE - STOPPED',13,10,'$'
timeout: db 'VRTC TIMEOUT - STOPPED',13,10,'$'
