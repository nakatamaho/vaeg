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

; Collect IDENT payload and select the machine label.
identify:
    ld hl,00ffh
    push hl
    pop af                   ; no flag writes before PUSH AF
    push af
    pop hl
    ld a,l
    ld (flags),a
    and 28h
    cp 28h
    jr z,z80
    or a
    jr nz,unknown
    ; Native byte read: A=0, address HL:DE, result in C.
    ld hl,0f000h
    ld de,0fffeh
    xor a
    db 0edh,0edh,91h         ; uPD9002 CALLN 91h
    di
    ld a,c
    ld (machine),a
    ld hl,0f000h
    ld de,0ffffh
    xor a
    db 0edh,0edh,91h         ; uPD9002 CALLN 91h
    di
    ld a,c
    ld (machine_high),a
    ld b,a
    ld a,(machine)
    ld c,a
    ld hl,0
    ld (0be03h),hl           ; N88 sample not applicable
    ld hl,va_unknown
    ld a,b
    cp 0ffh
    jr nz,identified
    ld a,c
    cp 0ffh
    jr z,va
    cp 0feh
    jr z,va2
    cp 0fdh
    jr nz,identified
    ld hl,va91_label
    jr identified
va:
    ld hl,va_label
    jr identified
va2:
    ld hl,va2_label
    jr identified
z80:
    ; Read data through N88 overlay with code and stack above it.
    ld a,1
    out (31h),a
    ld hl,(0)
    ld a,3
    out (31h),a
    ld (0be03h),hl
    ld hl,z80_label
    jr no_word
unknown:
    ld hl,0
    ld (0be03h),hl
    ld hl,unknown_label
no_word:
    xor a
    ld (machine),a
    ld (machine_high),a
identified:
    ld de,0f440h
    call line
    ld hl,0be00h
    ld de,port_values
    ld bc,5
    ldir
    ld a,(port40_snapshot)
    ld (port40),a
    ; Display payload bytes in on-disk order.
    ld hl,flags
    ld de,raw_values
    ld b,record_crc-flags
show_byte:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    call nibble
    ld a,(hl)
    call nibble
    ld a,20h
    ld (de),a
    inc de
    inc hl
    djnz show_byte
    ret
nibble:
    and 0fh
    add a,30h
    cp 3ah
    jr c,digit
    add a,7
digit:
    ld (de),a
    inc de
    ret

va_label:       db "uPD9002 / PC-88VA",0
va2_label:      db "uPD9002 / PC-88VA2 or VA3",0
va91_label:     db "uPD9002 / PC-88VA + PC-88VA-91",0
va_unknown:     db "uPD9002 / UNKNOWN MACHINE WORD",0
z80_label:      db "Z80 FAMILY / PC-8801 (MODEL NOT DECODED)",0
unknown_label:  db "UNKNOWN CPU / MACHINE",0
