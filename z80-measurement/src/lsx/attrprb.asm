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
; Every row carries the run's conditions, so any readable row names it; the
; screens that may show no text name themselves in the graphics too.
    org 0b000h
    di
    ld sp,0aff0h
    call detect
    ld hl,ident
    ld de,row_ident
    ld bc,38
    ldir
    ld hl,ident
    ld de,title_ident
    ld bc,38
    ldir
restart:
    ld hl,phases
next:
    ld a,(hl)
    or a
    jr z,restart
    ld (number),a
    ld (title_number),a
    inc hl
    ld a,(hl)
    ld (test30),a
    inc hl
    ld a,(hl)
    ld (test5),a
    inc hl
    ld a,(hl)
    ld (kind),a
    inc hl
    push hl
    ld hl,text30
    ld a,(test30)
    call hex
    ld hl,text5
    ld a,(test5)
    call hex
    ld hl,text30
    ld de,title30
    ld bc,10
    ldir
    ld a,22h            ; graphics off
    out (31h),a
    call label_setup
    xor a
    ld (testing),a
    ld ix,fill
    call both_rams
    call show
    call space
    jr z,skipped
    ld a,1
    ld (testing),a
    ld ix,fill
    call both_rams
    ld a,(test30)
    ld (port30),a
    ld a,(test5)
    ld (crtc5),a
    ld a,(kind)
    cp 3
    jr c,shown
    call graphics_clear
    ld a,(kind)         ; kind 5 has text in row 12
    cp 5
    ld hl,title
    ld de,0c000h+80*96
    call nz,draw
    ld hl,title
    ld de,0c000h+80*192
    call draw
    xor a
    call palette
    ld a,3bh            ; colour graphics, 200 lines
    out (31h),a
shown:
    call show
    call space
skipped:
    pop hl
    jp next

fill:
    ld ix,attributes
    ld de,1
    ld a,(kind)
    cp 1
    jr nz,forward
    ld ix,attributes_end-1
    ld de,-1
forward:
    ld (step),de
    xor a
    ld (row),a
    ld hl,0f3c8h
fill_row:
    push hl
    ld a,(testing)
    or a
    ld a,(label_attr)
    jr z,have_attr
    ld a,(kind)
    cp 2
    ld a,0e8h
    jr z,have_attr      ; the condition rows of the column screen
    ld a,(kind)
    cp 4
    jr nc,blank_attr
    ld a,(ix+0)
    jr have_attr
blank_attr:             ; all 00h; kind 5: row 12 yellow
    ld c,0
    cp 4
    jr z,attr_c
    ld a,(row)
    cp 12
    jr nz,attr_c
    ld c,0c8h
attr_c:
    ld a,c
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
    cp 21               ; "PRESS SPACE" in place of the sample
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
    push hl
    ld a,(testing)
    or a
    call nz,special_row
    pop hl
    ld de,(step)
    add ix,de
    ld a,(row)
    inc a
    ld (row),a
    cp 25
    jp nz,fill_row
    ret

; The row at DE in the screens that are not one attribute a row.
special_row:
    ld a,(kind)
    cp 3
    jr nc,title_row
    cp 2
    ret nz
    ld a,(row)          ; odd rows: a ruler with case (row-1)/2's pairs
    rra
    ret nc
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl           ; 16 bytes a case
    ld bc,cases
    add hl,bc
    push hl
    ld h,d
    ld l,e
    add a,'A'
    ld c,a              ; the case letter starts the row
    ld b,8
ruler_ten:
    ld (hl),c
    inc hl
    ld a,'1'
ruler_unit:
    ld (hl),a
    inc hl
    inc a
    cp ':'
    jr nz,ruler_unit
    djnz ruler_ten
    pop de
    ex de,hl            ; DE = the pairs
    ld bc,16
    ldir
    ld b,12
ruler_pad:
    ld a,50h
    ld (de),a
    inc de
    ld a,0e8h
    ld (de),a
    inc de
    djnz ruler_pad
    ret
title_row:              ; blank text over the names in the graphics
    ld a,(row)
    cp 24
    jr z,title_blank
    cp 12
    ret nz
    ld a,(kind)
    cp 5
    ret z               ; the yellow row is read as text
title_blank:
    ld h,d
    ld l,e
    ld b,80
title_next:
    ld (hl),' '
    inc hl
    djnz title_next
    ret

; Screen, port 30h, attribute parameter, contents: 0 one attribute a row,
; 1 the same reversed, 2 start columns, 3 as 0 with the name in the graphics,
; 4 every attribute 00h, 5 the same but row 12.
phases:
    db '1',01h,13h,0
    db '2',01h,13h,1
    db '3',01h,53h,0
    db '4',01h,53h,1
    db '5',03h,13h,0
    db '6',03h,53h,0
    db '7',01h,53h,2
    db '8',01h,13h,2
    db '9',01h,53h,5
    db 'A',01h,53h,4
    db 'B',01h,93h,3
    db 'C',01h,0b3h,3
    db 'D',03h,93h,3
    db 0
attributes:             ; the M203 probe's 22, then 18h, 0Ch, 00h
    db 0e8h,080h,0c0h,0a0h,090h,088h,048h,028h,008h,000h,001h,002h
    db 004h,010h,020h,040h,0e0h,0f8h,098h,0c8h,068h,0b8h,018h,00ch,000h
attributes_end:
cases:                  ; eight pairs each, then 50h E8h
    db 0,28h,10,48h,20,68h,30,88h,40,0a8h,50,0c8h,60,28h,70,48h
    db 0,28h,70,48h,60,68h,50,88h,40,0a8h,30,0c8h,20,28h,10,48h
    db 10,28h,20,48h,30,68h,40,88h,50,0a8h,60,0c8h,70,28h,80,48h
    db 50,28h,10,48h,30,68h,70,88h,80,0e8h,80,0e8h,80,0e8h,80,0e8h
    db 0,28h,20,48h,20,68h,40,88h,60,0a8h,80,0e8h,80,0e8h,80,0e8h
    db 0,28h,0,48h,20,68h,40,88h,60,0a8h,80,0e8h,80,0e8h,80,0e8h
    db 0,28h,8ah,48h,94h,68h,9eh,88h,0a8h,0a8h,80,0e8h,80,0e8h,80,0e8h
    db 0,28h,20,48h,80,68h,90,88h,40,0a8h,80,0e8h,80,0e8h,80,0e8h
    db 0,28h,20,48h,0,68h,40,88h,60,0a8h,80,0e8h,80,0e8h,80,0e8h
    db 1,28h,20,48h,40,68h,60,88h,80,0e8h,80,0e8h,80,0e8h,80,0e8h
    db 80h,28h,20,48h,40,68h,60,88h,80,0e8h,80,0e8h,80,0e8h,80,0e8h
    db 0,48h,10,04h,20,0a8h,30,00h,40,20h,50,0c8h,60,18h,70,0e8h
kind: db 0
test30: db 0
test5: db 0
testing: db 0
row: db 0
step: dw 0
title: db 'M199 S'
title_number: db '1 30H='
title30: db '00 CRTC=00 '
title_ident: ds 38,' '
    db 0
row_text:               ; 80 bytes
row_attr: db '00 S'
number: db '1 30H='
text30: db '00 CRTC='
text5: db '00 '
row_ident: ds 38,' '
    db ' ABCabc012 ',87h,8fh,0ffh,' M199'
row_end:
row_pad: equ 80-(row_end-row_text)
    ds row_pad,' '
press: db 'PRESS SPACE FOR TEST'
press_end:
    include "probelib.asm"
