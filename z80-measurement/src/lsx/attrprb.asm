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

; ATTRPRB2 (M199): text attributes for port 30h bit 1 and the uPD3301's
; attribute mode, set independently. LSX AUTOEXEC resident; it never
; returns to the system, so it may overwrite the F3C8h screen area.
; Every row carries the run's conditions, so any readable row names it.
    org 0b000h
    di
    ld sp,0aff0h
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
    ld (flags),a
    cp 28h
    jr z,z80
    ; uPD9002: extension ROM bank 0 at 7377h is 29h on the VA, 19h on the
    ; VA2 (as in snapshot.asm). Never map an extension on a PC-8801mkII.
    in a,(71h)
    push af
    ld a,0ffh
    out (71h),a
    ld a,20h
    out (31h),a
    in a,(32h)
    push af
    and 0fch
    out (32h),a
    ld a,0feh
    out (71h),a
    ld a,(7377h)
    ld c,a
    ld a,0ffh
    out (71h),a
    pop af
    out (32h),a
    ld a,22h
    out (31h),a
    pop af
    out (71h),a
    ld hl,name_va
    ld a,c
    cp 29h
    jr z,named_va
    ld hl,name_va2
    cp 19h
    jr z,named_va
    ld hl,name_unknown
named_va:
    ld de,machine
    ld bc,8
    ldir
    ld hl,mode_v2
    ld a,(switches)
    rlca
    jr nc,va_mode
    ld hl,mode_v1
va_mode:
    ld de,mode
    ld bc,3
    ldir
    ld hl,speed_high
    ld a,(speed)
    rlca
    jr nc,put_speed
    ld hl,speed_std
    jr put_speed
z80:
    ld a,20h
    out (31h),a
    ld a,(79d7h)
    ld (version),a
    ld (banked),a
    ld a,22h
    out (31h),a
    ld a,(version)
    cp '4'
    jr nc,sr
    xor a               ; before the mkIISR: no high-speed text RAM
    ld (banked),a
    jr v1s
sr:
    ld hl,mode_v2
    ld a,(switches)
    rlca
    jr nc,z80_mode
    ld hl,mode_v1h
    rlca
    jr c,z80_mode
v1s:
    ld hl,mode_v1s
z80_mode:
    ld de,mode
    ld bc,3
    ldir
    ld hl,speed_4
    ld a,(speed)
    rlca
    jr c,put_speed
    ld a,(banked)
    or a
    jr z,put_speed
    ld hl,speed_8
put_speed:
    ld de,clock
    ld bc,4
    ldir
restart:
    ld hl,phases
next:
    ld a,(hl)
    or a
    jr z,restart
    ld (number),a
    inc hl
    ld a,(hl)
    ld (port30),a
    inc hl
    ld a,(hl)
    ld (crtc5),a
    inc hl
    ld a,(hl)
    ld (reversed),a
    inc hl
    push hl
    ld hl,text30
    ld a,(port30)
    call hex
    ld hl,text5
    ld a,(crtc5)
    call hex
    ; Label screen in a setup known to be readable: the BASIC monochrome
    ; one on the PC-8801 family, colour on the VA and VA2.
    ld a,(flags)
    cp 28h
    ld bc,0313h
    ld a,0
    jr z,label_ready
    ld bc,0153h
    ld a,0e8h
label_ready:
    ld (label_attr),a
    push bc
    xor a
    ld (testing),a
    call fill_both
    pop bc
    call show
    call space
    ld a,1
    ld (testing),a
    call fill_both
    ld a,(port30)
    ld b,a
    ld a,(crtc5)
    ld c,a
    call show
    call space
    pop hl
    jr next

; Rows into both text RAMs, so the choice of the displayed one is moot.
fill_both:
    ld a,(banked)
    or a
    jr z,fill
    in a,(32h)
    or 10h
    out (32h),a
    call fill
    in a,(32h)
    and 0efh
    out (32h),a
fill:
    ld ix,attributes
    ld de,1
    ld a,(reversed)
    or a
    jr z,forward
    ld ix,attributes_end-1
    ld de,-1
forward:
    ld (step),de
    ld hl,0f3c8h
    ld b,25
fill_row:
    push bc
    push hl
    ld a,(testing)
    or a
    ld a,(label_attr)
    jr z,have_attr
    ld a,(ix+0)
have_attr:
    ld c,a
    ld hl,row_attr
    call hex_c
    pop de
    push de
    ld hl,row_text
    ld b,80
copy:
    ld a,(testing)
    or a
    jr nz,copy_byte
    ld a,b
    cp 78               ; label screen: no attribute number
    jr nc,blank_byte
    cp 24               ; "PRESS SPACE" in place of the sample
    jr nc,copy_byte
    push hl
    push de
    ld hl,press_end
    ld e,b
    ld d,0
    or a
    sbc hl,de
    ld a,(hl)
    pop de
    pop hl
    jr store_byte
blank_byte:
    ld a,' '
    jr store_byte
copy_byte:
    ld a,(hl)
store_byte:
    ld (de),a
    inc hl
    inc de
    djnz copy
    ex de,hl
    ld (hl),0           ; whole row in one attribute
    inc hl
    ld (hl),c
    inc hl
    ld b,19
pairs:
    ld (hl),80h
    inc hl
    ld (hl),c
    inc hl
    djnz pairs
    pop de
    ld de,(step)
    add ix,de
    pop bc
    djnz fill_row
    ret

; Port 30h = B, uPD3301 attribute parameter = C. The restart is the one
; of LSX-Dodgers INIT_CRTC.
show:
    push bc
    call vblank
    xor a
    out (51h),a
    ld a,0a0h
    out (68h),a
    ld a,0c8h
    out (64h),a
    ld a,0f3h
    out (64h),a
    ld a,0b7h           ; 3000 bytes, read
    out (65h),a
    ld a,08bh
    out (65h),a
    ld a,0ceh
    out (50h),a
    ld a,98h
    out (50h),a
    in a,(40h)
    bit 1,a
    ld hl,67deh
    jr nz,scan
    ld hl,6f58h
scan:
    ld a,h
    out (50h),a
    ld a,l
    out (50h),a
    pop bc
    ld a,c
    out (50h),a
    ld a,b
    out (30h),a
    ld a,43h
    out (51h),a
    ld a,0e4h
    out (68h),a
    ld a,20h
    out (51h),a
    ret

vblank:
    in a,(40h)
    and 20h
    jr nz,vblank
vblank_start:
    in a,(40h)
    and 20h
    jr z,vblank_start
    ret

; Space (port 09h bit 6, 0 = pressed): released, pressed, released.
space:
    call released
pressed:
    call vblank
    in a,(9)
    and 40h
    jr nz,pressed
released:
    ld b,6
released_next:
    call vblank
    in a,(9)
    and 40h
    jr z,released
    djnz released_next
    ret

hex:
    ld c,a
hex_c:
    ld a,c
    rrca
    rrca
    rrca
    rrca
    call digit
    ld a,c
digit:
    and 15
    add a,'0'
    cp ':'
    jr c,digit_store
    add a,7
digit_store:
    ld (hl),a
    inc hl
    ret

; Screen, port 30h, attribute parameter, order of the rows.
phases:
    db '1',01h,13h,0
    db '2',01h,13h,1
    db '3',01h,53h,0
    db '4',01h,53h,1
    db '5',03h,13h,0
    db '6',03h,53h,0
    db 0
attributes:             ; the M203 probe's 22, then 18h, 0Ch, 00h
    db 0e8h,080h,0c0h,0a0h,090h,088h,048h,028h,008h,000h,001h,002h
    db 004h,010h,020h,040h,0e0h,0f8h,098h,0c8h,068h,0b8h,018h,00ch,000h
attributes_end:
flags: db 0
switches: db 0
speed: db 0
banked: db 1
port30: db 0
crtc5: db 0
reversed: db 0
testing: db 0
label_attr: db 0
step: dw 0
row_text:               ; 80 bytes
row_attr: db '00 S'
number: db '1 30H='
text30: db '00 CRTC='
text5: db '00 '
machine: db 'PC-8801 '
version_label: db ' V1.'
version: db '- '
mode: db '    '
clock: db '     31='
raw31: db '00 6E='
raw6e: db '00 '
sample: db 'ABCabc012 ',87h,8fh,0ffh,' M199'
row_end:
row_pad: equ 80-(row_end-row_text)
    ds row_pad,' '
name_va: db 'PC-88VA '
name_va2: db 'PC-88VA2'
name_unknown: db 'UNKNOWN '
mode_v1: db 'V1 '
mode_v2: db 'V2 '
mode_v1s: db 'V1S'
mode_v1h: db 'V1H'
speed_high: db 'HIGH'
speed_std: db 'STD '
speed_4: db '4MHZ'
speed_8: db '8MHZ'
press: db ' PRESS SPACE FOR TEST  '
press_end:
