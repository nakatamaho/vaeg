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

; Write exactly BC bytes at HL to an already created FCB at DE, then
; close it. LSX byte records avoid rounding console text to 128 bytes.
write_close:
    ld a,b
    or c
    jr z,close_file
    push de
    push bc
    ex de,hl
    ld c,1ah
    call 5
    pop hl
    pop de
    push de
    call byte_records
    ld c,26h
    call 5
    pop de
    push af
    call close_file
    pop bc
    or b
    ret
close_file:
    ld c,10h
    jp 5

; The FCB's random offset is zeroed at allocation; set record length to 1.
byte_records:
    push hl
    ld hl,14
    add hl,de
    ld (hl),1
    inc hl
    ld (hl),0
    pop hl
    ret

; CRC-16/CCITT, initial FFFFh. HL = bytes, BC = nonzero size, DE = CRC.
crc:
    ld de,0ffffh
crc_byte:
    ld a,(hl)
    xor d
    ld d,a
    inc hl
    push bc
    ld b,8
crc_bit:
    sla e
    rl d
    jr nc,crc_next
    ld a,e
    xor 21h
    ld e,a
    ld a,d
    xor 10h
    ld d,a
crc_next:
    djnz crc_bit
    pop bc
    dec bc
    ld a,b
    or c
    jr nz,crc_byte
    ret
