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

; Shared by the text display probes (M199 ATTRPRB2, M213 CRTCPRB): machine
; identification, the uPD3301 and text DMA setup, keys, and a small font for
; naming a run in the graphics planes, where the text cannot be relied on.
; Keep everything below C000h: the graphics planes cover the rest.
detect:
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
    in a,(40h)
    bit 1,a             ; 1 = 15 kHz monitor
    ld hl,3531h        ; "15"
    jr nz,put_monitor
    ld hl,3432h        ; "24"
put_monitor:
    ld (monitor),hl
    ret

; Port 30h, uPD3301 formats and DMA from the variables below. The order is
; LSX-Dodgers INIT_CRTC's. Format 3 = 0: 25 rows for the monitor in use.
show:
    call vblank
    xor a
    out (51h),a
    ld a,0a0h
    out (68h),a
    ld hl,(dma_base)
    ld a,l
    out (64h),a
    ld a,h
    out (64h),a
    ld hl,(dma_count)
    dec hl
    ld a,l
    out (65h),a
    ld a,h
    or 80h              ; read
    out (65h),a
    ld a,0ceh
    out (50h),a
    ld a,(format2)
    out (50h),a
    ld hl,(format34)
    ld a,h
    or a
    jr nz,scan
    ld hl,6f58h
    ld a,(monitor)
    cp '2'
    jr z,scan
    ld hl,67deh
scan:
    ld a,h
    out (50h),a
    ld a,l
    out (50h),a
    ld a,(crtc5)
    out (50h),a
    ld a,(port30)
    out (30h),a
    ld a,43h
    out (51h),a
    ld a,0e4h
    out (68h),a
    ld a,20h
    out (51h),a
    ret

; The label screen in a setup known to be readable: the BASIC monochrome one
; on the PC-8801 family, colour on the VA and VA2. Leaves its attribute in A.
label_setup:
    ld hl,0f3c8h
    ld (dma_base),hl
    ld hl,3000
    ld (dma_count),hl
    ld hl,0
    ld (format34),hl
    ld a,98h
    ld (format2),a
    ld a,(flags)
    cp 28h
    ld hl,0313h
    ld a,0
    jr z,label_store
    ld hl,0153h
    ld a,0e8h
label_store:
    ld (label_attr),a
    ld a,l
    ld (crtc5),a
    ld a,h
    ld (port30),a
    ld a,(label_attr)
    ret

; Call IX with each text RAM mapped, so the choice of the displayed one is moot.
both_rams:
    ld a,(banked)
    or a
    jr z,call_ix
    in a,(32h)
    or 10h
    out (32h),a
    push ix
    call call_ix
    pop ix
    in a,(32h)
    and 0efh
    out (32h),a
call_ix:
    jp (ix)

vblank:
    in a,(40h)
    and 20h
    jr nz,vblank
vblank_start:
    in a,(40h)
    and 20h
    jr z,vblank_start
    ret

; Wait for a new press and its release. SPACE (port 09h bit 6) or A (02h bit
; 1) returns NZ, N (03h bit 6) returns Z.
space:
    call released
pressed:
    call vblank
    call key
    jr z,pressed
    push af
    call released
    pop af
    cp 2
    ret
released:
    ld b,6
released_next:
    call vblank
    call key
    jr nz,released
    djnz released_next
    ret
key:                    ; 0 none, 1 go, 2 skip
    in a,(9)
    and 40h
    jr z,key_go
    in a,(2)
    and 2
    jr z,key_go
    in a,(3)
    and 40h
    ld a,2
    jr z,key_done
    xor a
    ret
key_go:
    ld a,1
key_done:
    or a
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

; Clear the three graphics planes. Leaves main RAM mapped.
graphics_clear:
    ld c,5ch
clear_plane:
    out (c),a
    ld hl,0c000h
    ld de,0c001h
    push bc
    ld bc,15999
    ld (hl),0
    ldir
    pop bc
    inc c
    ld a,c
    cp 5fh
    jr nz,clear_plane
    out (5fh),a
    ret

; Digital palette: 0 = A, the others white. All planes shown.
palette:
    ld b,a
    ld a,(banked)
    or a
    jr z,palette_out
    in a,(32h)
    and 09fh            ; digital colours, no ALU
    out (32h),a
palette_out:
    ld a,b
    out (54h),a
    ld a,7
    ld bc,0755h
palette_next:
    out (c),a
    inc c
    djnz palette_next
    xor a
    out (53h),a
    ret

; String at HL (0 ends it) into plane 0 at DE.
draw:
    out (5ch),a
draw_next:
    ld a,(hl)
    or a
    jr z,draw_done
    inc hl
    sub '-'
    jr c,draw_blank
    push hl
    push de
    ld l,a
    ld h,0
    ld c,a
    ld b,h
    add hl,hl
    add hl,hl
    add hl,hl
    or a
    sbc hl,bc           ; times 7
    ld bc,font
    add hl,bc
    ld b,7
draw_row:
    ld a,(hl)
    ld (de),a
    inc hl
    push hl
    ld hl,80
    add hl,de
    ex de,hl
    pop hl
    djnz draw_row
    pop de
    pop hl
draw_blank:
    inc de
    jr draw_next
draw_done:
    out (5fh),a
    ret

font:                   ; 5x7, '-' to 'Z'
    db 000h,000h,000h,07ch,000h,000h,000h ; -
    db 000h,000h,000h,000h,000h,030h,030h ; .
    db 004h,004h,008h,010h,020h,040h,040h ; /
    db 038h,044h,04ch,054h,064h,044h,038h ; 0
    db 010h,030h,010h,010h,010h,010h,038h ; 1
    db 038h,044h,004h,018h,020h,040h,07ch ; 2
    db 07ch,008h,010h,018h,004h,044h,038h ; 3
    db 008h,018h,028h,048h,07ch,008h,008h ; 4
    db 07ch,040h,078h,004h,004h,044h,038h ; 5
    db 018h,020h,040h,078h,044h,044h,038h ; 6
    db 07ch,004h,008h,010h,020h,020h,020h ; 7
    db 038h,044h,044h,038h,044h,044h,038h ; 8
    db 038h,044h,044h,03ch,004h,008h,030h ; 9
    db 000h,000h,000h,000h,000h,000h,000h ; :
    db 000h,000h,000h,000h,000h,000h,000h ; ;
    db 000h,000h,000h,000h,000h,000h,000h ; <
    db 000h,000h,07ch,000h,07ch,000h,000h ; =
    db 000h,000h,000h,000h,000h,000h,000h ; >
    db 000h,000h,000h,000h,000h,000h,000h ; ?
    db 000h,000h,000h,000h,000h,000h,000h ; @
    db 038h,044h,044h,07ch,044h,044h,044h ; A
    db 078h,044h,044h,078h,044h,044h,078h ; B
    db 038h,044h,040h,040h,040h,044h,038h ; C
    db 078h,044h,044h,044h,044h,044h,078h ; D
    db 07ch,040h,040h,078h,040h,040h,07ch ; E
    db 07ch,040h,040h,078h,040h,040h,040h ; F
    db 038h,044h,040h,05ch,044h,044h,03ch ; G
    db 044h,044h,044h,07ch,044h,044h,044h ; H
    db 038h,010h,010h,010h,010h,010h,038h ; I
    db 01ch,008h,008h,008h,008h,048h,030h ; J
    db 044h,048h,050h,060h,050h,048h,044h ; K
    db 040h,040h,040h,040h,040h,040h,07ch ; L
    db 044h,06ch,054h,054h,044h,044h,044h ; M
    db 044h,064h,054h,04ch,044h,044h,044h ; N
    db 038h,044h,044h,044h,044h,044h,038h ; O
    db 078h,044h,044h,078h,040h,040h,040h ; P
    db 038h,044h,044h,044h,054h,048h,034h ; Q
    db 078h,044h,044h,078h,050h,048h,044h ; R
    db 03ch,040h,040h,038h,004h,004h,078h ; S
    db 07ch,010h,010h,010h,010h,010h,010h ; T
    db 044h,044h,044h,044h,044h,044h,038h ; U
    db 044h,044h,044h,044h,044h,028h,010h ; V
    db 044h,044h,044h,054h,054h,06ch,044h ; W
    db 044h,044h,028h,010h,028h,044h,044h ; X
    db 044h,044h,028h,010h,010h,010h,010h ; Y
    db 07ch,004h,008h,010h,020h,040h,07ch ; Z
flags: db 0
switches: db 0
speed: db 0
banked: db 1
label_attr: db 0
dma_base: dw 0
dma_count: dw 0
format2: db 0
format34: dw 0
crtc5: db 0
port30: db 0
ident:                  ; 38 characters
machine: db 'PC-8801 '
    db ' V1.'
version: db '- '
mode: db '    '
clock: db '     31='
raw31: db '00 6E='
raw6e: db '00 '
monitor: db '24K'
    db 0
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
