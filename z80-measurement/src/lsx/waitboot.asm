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

    ld sp,0bff0h
if r1
    jr wp_boot
else
    ld de,wp_menu
    call print
    ld hl,180
wp_wait:
    push hl
    ld de,00ffh
    ld c,6
    call 5
    pop hl
    or a
    jr nz,wp_key
    ld b,0
    call retrace
    jr nz,wp_boot
    ld b,20h
    call retrace
    jr nz,wp_boot
    dec hl
    ld a,h
    or l
    jr nz,wp_wait
    jr wp_boot
wp_key:
    cp 13
    jr z,wp_boot
    ld sp,stack
    jp menu_key
wp_menu: db 'Enter/default: WAITPRB  1: ZEXALL  2: ZEXDOC  A: both',13,10,'$'
endif
wp_name: db 0,'WAITPRB COM'
wp_boot:
    ld hl,(6)
    ld de,0c155h
    or a
    sbc hl,de
    jp c,load_error
    ld hl,wp_name
    ld de,input
    ld bc,12
    ldir
    ld de,input
    ld c,0fh
    call 5
    or a
    jp nz,load_error
    ld hl,(input+18)
    ld a,h
    or l
    jp nz,load_error
    ld hl,(input+16)
    ld de,wp_length
    or a
    sbc hl,de
    jp nz,load_error
    ld de,100h
    ld c,1ah
    call 5
    ld de,input
    ld hl,wp_length
    call byte_records
    ld c,27h
    call 5
    push af
    ld de,wp_length
    or a
    sbc hl,de
    jp nz,load_error
    pop af
    or a
    jp nz,load_error
    ld de,input
    call close_file
    or a
    jp nz,load_error
    jp 100h
