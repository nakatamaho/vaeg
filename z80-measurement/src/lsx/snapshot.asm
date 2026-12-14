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

capture:
    include "flags.asm"
    ld (snapshot+1),a
    in a,(30h)
    ld (snapshot+2),a
    in a,(31h)
    ld (snapshot+2+1),a
    in a,(32h)
    ld (snapshot+2+2),a
    in a,(40h)
    ld (snapshot+2+3),a
    in a,(6eh)
    ld (snapshot+2+4),a

    ; All callers and their stacks are above the switched window.
    ; IN 31h reports switches, not the OUT latch: use LSX 1.64 WK31.
    ; 32h bits 0-1 select the extension bank only when enabled by 71h;
    ; leave 32h untouched and disable all active-low extension selects.
    ; Every caller runs under the OS with interrupts enabled (its disk
    ; and keyboard services need them), so they are enabled again on
    ; return; LD A,I is not used to sample the state, because an
    ; interrupt accepted during it can report the state as disabled.
    di
    in a,(71h)
    push af
    ld a,0ffh
    out (71h),a
    ld a,(0eebfh)
    push af
    and 0f9h
    out (31h),a
    ; While the ROM is mapped, 8000h-83FFh is the text window (port 70h)
    ; and not the RAM behind it: read into a buffer that lies with this
    ; code, above the window, and copy it once the RAM is back.
    ld hl,79d5h
    ld de,rom_bytes
    ld bc,4
    ldir
    pop af
    out (31h),a
    pop af
    out (71h),a
    ld hl,rom_bytes
    ld de,snapshot+7
    ld bc,4
    ldir
    ei
    ret
rom_bytes: defs 4,0

show_ident:
    ld hl,snapshot+1
    ld de,values
    ld b,6
show_byte:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    call digit
    ld a,(hl)
    call digit
    inc de
    inc hl
    djnz show_byte
    ld de,title
    ld c,9
    call 5
    ld hl,snapshot+7
    ld b,4
rom_check:
    ld a,(hl)
    cp 20h
    jr c,rom_stop
    cp 7fh
    jr nc,rom_hex
    inc hl
    djnz rom_check
rom_stop:
    ; The text ends at the first control character (the ROM's own line
    ; end); with no printable character before it, show the bytes.
    ld a,4
    sub b
    jr z,rom_hex
    ld b,a
    ; BDOS 2 also handles a printable dollar sign literally.
    ld hl,snapshot+7
rom_text:
    ld e,(hl)
    push bc
    push hl
    ld c,2
    call 5
    pop hl
    pop bc
    inc hl
    djnz rom_text
    jr rom_end
rom_hex:
    ld hl,snapshot+7
    ld de,rom_digits
    ld b,4
rom_byte:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    call digit
    ld a,(hl)
    call digit
    inc hl
    djnz rom_byte
    ld de,rom_hex_msg
    ld c,9
    call 5
rom_end:
    ld de,rom_eol
    ld c,9
    call 5
    ld a,(snapshot+1)
    and 28h
    ld de,va
    jr z,kind
    cp 28h
    ld de,z80
    jr z,kind
    ld de,unknown
kind:
    ld c,9
    jp 5

digit:
    and 0fh
    add a,30h
    cp 3ah
    jr c,decimal
    add a,7
decimal:
    ld (de),a
    inc de
    ret

title: db 'Z80DIAG LSX  '
title_hash: db '00000000'
    db 13,10,'F  30 31 32 40 6E ROM',13,10
values: db '00 00 00 00 00 00 $'
rom_hex_msg: db '0x'
rom_digits: db '00000000$'
rom_eol: db 13,10,'$'
va: db 'uPD9002 family? [TO VERIFY]',13,10,'$'
z80: db 'Z80 family? [TO VERIFY]',13,10,'$'
unknown: db 'CPU unknown',13,10,'$'
