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

; CRTCPRB (M213): text display apart from the attributes: monochrome graphics
; while the uPD3301 or its DMA is stopped, a DMA count of two screens, and 32
; and 50 rows. LSX AUTOEXEC resident; it never returns to the system, so it
; may overwrite D000h-FFFFh and 0000h-0003h. The graphics name each screen.
    org 0b000h
    di
    ld sp,0aff0h
    call detect
restart:
    ld ix,phases
next:
    ld a,(ix+0)
    or a
    jr z,restart
    ld (number),a
    ld a,(ix+1)
    ld (options),a
    rra
    jr nc,run
    ld a,(monitor)      ; the row counts are set for 24 kHz only
    cp '2'
    jp nz,after
run:
    push ix
    ld l,(ix+12)
    ld h,(ix+13)
    ld (description),hl
    ld a,22h            ; graphics off
    out (31h),a
    call label_setup
    ld ix,label_fill
    call both_rams
    call show
    call space
    pop ix
    jp z,after
    push ix
    ld hl,dma_base      ; base, count, format 2
    ld b,5
setup:
    ld a,(ix+2)
    ld (hl),a
    inc ix
    inc hl
    djnz setup
    pop ix
    push ix
    ld l,(ix+8)
    ld h,(ix+7)
    ld (format34),hl
    ld a,(ix+9)
    ld (crtc5),a
    ld a,(ix+10)
    ld (rows),a
    ld a,(ix+11)
    ld (row_pairs),a
    ld a,1
    ld (port30),a
    ld ix,fill
    call both_rams
    call graphics_clear
    ld hl,title
    ld de,0c000h+80*8+42
    call draw
    ld hl,ident
    ld de,0c000h+80*24+42
    call draw
    ld hl,(description)
    ld de,0c000h+80*40+42
    call draw
    ld a,(options)
    and 2
    ld a,0
    ld c,3bh            ; colour graphics, 200 lines
    jr z,graphics_on
    call boxes
    ld a,2              ; graphics palette 0 red
    ld c,2bh            ; monochrome graphics, 200 lines
graphics_on:
    push bc
    call palette
    pop bc
    ld a,c
    out (31h),a
    ld a,9              ; CRT interface synchronization on
    out (40h),a
    call show
    call vblank
sync_wait:
    in a,(40h)
    and 20h
    jr nz,sync_wait
    ld a,1
    out (40h),a
    ld a,(options)
    and 0ch
    jr z,shown
    push af
    call vblank
    pop af
    and 4
    jr z,stop_dma
    xor a
    out (51h),a
    jr shown
stop_dma:
    ld a,0a0h
    out (68h),a
shown:
    call space
    pop ix
after:
    ld de,14
    add ix,de
    jp next

; A solid and a striped box, 80 dots each.
boxes:
    out (5ch),a
    ld hl,0c000h+80*80+5
    ld c,40
box_line:
    ld b,10
box_solid:
    ld (hl),0ffh
    inc hl
    djnz box_solid
    ld b,10
box_stripe:
    ld (hl),0aah
    inc hl
    djnz box_stripe
    ld de,60
    add hl,de
    dec c
    jr nz,box_line
    out (5fh),a
    ret

label_fill:
    ld hl,0f3c8h
    ld c,25
label_row:
    ld b,80
label_blank:
    ld (hl),' '
    inc hl
    djnz label_blank
    ld b,20
    ld a,(label_attr)
label_pair:
    ld (hl),80h
    inc hl
    ld (hl),a
    inc hl
    djnz label_pair
    dec c
    jr nz,label_row
    ld hl,title
    ld de,0f3c8h+120*3+10
    call label_text
    ld hl,ident
    ld de,0f3c8h+120*5+10
    call label_text
    ld hl,(description)
    ld de,0f3c8h+120*7+10
    call label_text
    ld hl,press
    ld de,0f3c8h+120*11+10
    call label_text
    ld a,(options)
    ld hl,may_be_black
    bit 2,a
    jr nz,label_warning
    bit 3,a
    jr nz,label_warning
    rra
    ret nc
    ld hl,may_lose_sync
label_warning:
    ld de,0f3c8h+120*13+10
label_text:
    ld a,(hl)
    or a
    ret z
    ld (de),a
    inc hl
    inc de
    jr label_text

; ROWS rows of 80 characters and ROW_PAIRS attribute pairs from DMA_BASE.
fill:
    xor a
    ld (row),a
    ld hl,(dma_base)
fill_row:
    push hl
    call choose         ; HL = 40 characters, C = attribute, B = padding
    pop de
    push de
    push bc
    ld bc,40
    ldir
    pop bc
    ld a,40
pad:
    ex af,af'
    ld a,b
    ld (de),a
    inc de
    ex af,af'
    dec a
    jr nz,pad
    ld a,(row_pairs)
    ld b,a
    xor a
pair:
    ld (de),a
    inc de
    ld a,c
    ld (de),a
    inc de
    ld a,80h
    djnz pair
    ex de,hl
    pop de
    bit 4,c             ; the row number, not in a semigraphic row
    jr nz,numbered
    ld a,(row)
    push hl
    ld h,d
    ld l,e
    ld de,4
    add hl,de
    ld c,'0'
tens:
    cp 10
    jr c,units
    sub 10
    inc c
    jr tens
units:
    ld (hl),c
    inc hl
    add a,'0'
    ld (hl),a
    pop hl
numbered:
    ld a,(row)
    inc a
    ld (row),a
    ld b,a
    ld a,(rows)
    cp b
    jr nz,fill_row
    ld a,(row_pairs)
    dec a
    ret nz
    ; 50 rows of 82 bytes from F000h end at 0003h in main RAM; high-speed
    ; text RAM repeats every 4 KiB, so show the same bytes there.
    ld hl,0
    ld de,0f000h
    ld bc,4
    ldir
    ret

choose:
    ld a,(options)
    ld b,' '
    ld hl,text_plain
    ld c,0c8h           ; yellow
    bit 1,a
    ret nz
    bit 4,a
    jr nz,two_screens
    ld a,(row)
    ld e,a
    rra
    and 1fh
colour:
    sub 7
    jr nc,colour
    add a,8             ; 1 to 7
    rrca
    rrca
    rrca
    or 8
    ld c,a
    bit 0,e
    ret z
    set 4,c             ; semigraphics: each of the eight blocks
    ld b,0
    ld hl,text_blocks
    ret
two_screens:
    ld hl,text_a
    ld a,(row)
    ld c,28h
    cp 25
    ret c
    ld hl,text_b
    cp 37
    ret nc
    ld c,48h
    ret

; Screen, options (1 = 24 kHz only, 2 = monochrome graphics, 4 = uPD3301
; stopped, 8 = DMA off, 16 = two screens), address, count, formats 2 to 5,
; rows and pairs written, description.
phases:
    db '1',2
    dw 0f3c8h,3000
    db 98h,0,0,53h,25,20
    dw text1
    db '2',6
    dw 0f3c8h,3000
    db 98h,0,0,53h,25,20
    dw text2
    db '3',10
    dw 0f3c8h,3000
    db 98h,0,0,53h,25,20
    dw text3
    db '4',16
    dw 0d000h,6000
    db 98h,0,0,53h,50,20
    dw text4
    db '5',16
    dw 0f000h,4100
    db 98h,0,0,40h,50,1
    dw text5
    db '6',1
    dw 0f000h,3840
    db 9fh,6bh,98h,53h,32,20
    dw text6
    db '7',1
    dw 0f000h,4100
    db 0b1h,67h,0b8h,40h,50,1
    dw text7
    db '8',1
    dw 0d000h,6000
    db 0b1h,67h,0b8h,53h,50,20
    dw text8
    db 0
text1: db 'MONO GRAPHICS TEXT YELLOW PALETTE0 RED',0
text2: db 'AS S1 THEN OUT 51H=00H',0
text3: db 'AS S1 THEN OUT 68H=A0H',0
text4: db '2 SCREENS DMA 6000 BYTES AT D000H',0
text5: db '2 SCREENS DMA 4100 BYTES AT F000H',0
text6: db '32 ROWS 12 LINES AT F000H',0
text7: db '50 ROWS 8 LINES AT F000H',0
text8: db '50 ROWS 8 LINES AT D000H',0
title: db 'M213 S'
number: db '1',0
press: db 'SPACE = TEST   N = SKIP',0
may_be_black: db 'THE TEST SCREEN MAY BE BLACK',0
may_lose_sync: db 'THE MONITOR MAY LOSE SYNC. PRESS SPACE AGAIN TO RETURN',0
text_plain: db '    00 ABCDEFGHIJKLMNOPQRSTUVWXYZ 012345'
text_a: db '    00 SCREEN A                         '
text_b: db '    00                 SCREEN B         '
text_blocks: db 0,0,0,0,1,0,2,0,4,0,8,0,16,0,32,0,64,0,128,0
    db 0ffh,0,0fh,0,0f0h,0,33h,0,0cch,0,55h,0,0aah,0,0ffh,0ffh,0ffh,0,0,0
options: db 0
description: dw 0
rows: db 0
row_pairs: db 0
row: db 0
    include "probelib.asm"
