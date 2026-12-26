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
    ; IN 31h reports switches, not the OUT latch: both INITs set WK31 to 22h.
    ; 32h bits 0-1 select the extension bank only when enabled by 71h;
    ; disable all active-low extension selects, except for the one read of
    ; extension bank 0 below, which also clears 32h bits 0-1 until restored.
    ; Every caller runs under the OS with interrupts enabled (its disk
    ; and keyboard services need them), so they are enabled again on
    ; return; LD A,I is not used to sample the state, because an
    ; interrupt accepted during it can report the state as disabled.
    di
    in a,(71h)
    push af
    ld a,0ffh
    out (71h),a
    ld a,22h
    nop                   ; keep the mapping sequence the same length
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
    ; M203: extension ROM bank 0 (port 71h bit 0 low, port 32h bits 0-1
    ; clear) at 7377h: 29h on the PC-88VA, 19h on the PC-88VA2 (one
    ; instruction changed, ROM image comparison). Restored at once.
    in a,(32h)
    push af
    and 0fch
    out (32h),a
    ld a,0feh
    out (71h),a
    ld a,(7377h)
    ld (rom_bytes+4),a
    ld a,0ffh
    out (71h),a
    pop af
    out (32h),a
    pop af
    out (31h),a
    pop af
    out (71h),a
    ld hl,rom_bytes
    ld de,snapshot+7
    ld bc,4
    ldir
    ld a,(rom_bytes+4)
    ld (snapshot+20),a
    ei
    ; Check the full JP BDOS operand: D906h (LD88) or C906h (LD8X).
    ld hl,(6)
    ld b,0ffh
    ld a,l
    cp 6
    jr nz,fast_known
    ld a,h
    ld b,1
    cp 0d9h
    jr z,fast_known
    dec b
    cp 0c9h
    jr z,fast_known
    dec b
fast_known:
    ld a,b
    ld (snapshot+11),a
    ; Loop count over one VRTC period with interrupts off: effective CPU
    ; speed, including the cycles the text DMA takes. FFFFh: no VRTC.
    di
    ld hl,0
    ld b,0
    call vrtc_phase
    jr c,vrtc_none
    ld b,20h
    call vrtc_phase
    jr c,vrtc_none
    ld hl,0
    ld b,0
    call vrtc_phase
    jr c,vrtc_none
    ld b,20h
    call vrtc_phase
    jr nc,vrtc_done
vrtc_none:
    ld hl,0ffffh
vrtc_done:
    ei
    ld (snapshot+12),hl
    ; Date and time from the system's calendar clock (LSX BDOS 2Ah, 2Ch):
    ; year - 2000, month, day, hour, minute, second, all binary. The VA and
    ; VA2 have no clock backup battery, so their values are not the date.
    ld c,2ah
    call 5
    ld a,d
    ld (snapshot+15),a
    ld a,e
    ld (snapshot+16),a
    ld de,-2000
    add hl,de
    ld a,l
    ld (snapshot+14),a
    ld c,2ch
    call 5
    ld a,h
    ld (snapshot+17),a
    ld a,l
    ld (snapshot+18),a
    ld a,d
    ld (snapshot+19),a
    ret
; Count HL until port 40h bit 5 equals B; carry on timeout (HL = 4000h).
vrtc_phase:
    inc hl
    ld a,h
    cp 40h
    ccf
    ret c
    in a,(40h)
    and 20h
    cp b
    jr nz,vrtc_phase
    or a
    ret
rom_bytes: defs 5,0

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
    call emit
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
    call emit_char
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
    call emit
rom_end:
    ld de,rom_eol
    call emit
    ld a,(snapshot+1)
    and 28h
    ld de,va
    jr z,kind
    cp 28h
    ld de,z80
    jr z,kind
    ld de,unknown
kind:
    call emit
    ; M203: high-speed RAM (01 yes, 00 no, FF unknown), loop count per
    ; VRTC period, and the calendar clock as yy-mm-dd hh:mm:ss.
    ld a,(snapshot+11)
    ld de,info_fast
    call hex_byte
    ld a,(snapshot+13)
    ld de,info_loop
    call hex_byte
    ld a,(snapshot+12)
    call hex_byte
    ld hl,snapshot+14
    ld de,info_clock
    ld b,6
clock_next:
    ld a,(hl)
    call dec_byte
    inc de
    inc hl
    djnz clock_next
    ld de,info_msg
    call emit
    ; M203: the mode in words. V1/V2 from 31h bit 7. On the uPD9002 (VA,
    ; VA2) as the VA setup names it: V1/V2 and speed STANDARD or HIGH SPEED
    ; from 6Eh bit 7 (clear is high speed), no MHz. On a Z80 (PC-8801):
    ; S/H from 31h bit 6, MHz from 6Eh bit 7.
    ld a,(snapshot+1)
    and 28h
    cp 28h
    jr z,mode_z80
    ld de,mode_v2
    ld a,(snapshot+3)
    rlca
    jr nc,mode_va_print
    ld de,mode_v1
mode_va_print:
    call emit
    ld de,speed_high
    ld a,(snapshot+6)
    rlca
    jr nc,mhz_print
    ld de,speed_standard
    jr mhz_print
mode_z80:
    ld de,mode_v2
    ld a,(snapshot+3)
    rlca
    jr nc,mode_print
    ; No high-speed RAM: V1S. Models before the mkIISR have no speed
    ; switch and read IN 31h bit 6 as 1 (M203 hardware, PC-8801 and mkII).
    ld de,mode_v1s
    ld a,(snapshot+11)
    or a
    jr z,mode_print
    ld a,(snapshot+3)
    and 40h
    ld de,mode_v1h
    jr nz,mode_print
    ld de,mode_v1s
mode_print:
    call emit
    ld de,mhz8
    ld a,(snapshot+6)
    rlca
    jr nc,mhz_print
    ld de,mhz4
mhz_print:
    call emit
    ; Extension ROM byte 7377h and, for the uPD9002, the machine it names.
    ld a,(snapshot+20)
    ld de,ext_hex
    call hex_byte
    ld de,ext_msg
    call emit
    ld a,(snapshot+1)
    and 28h
    ld de,eol_msg
    jr nz,machine_print
    ld a,(snapshot+20)
    ld de,name_va
    cp 29h
    jr z,machine_print
    ld de,name_va2
    cp 19h
    jr z,machine_print
    ld de,name_unknown
machine_print:
    jp emit
; M203: console output of the identification. With emit_log set (ZDRUN,
; at the start of each run) the text also goes to the saved transcript, so
; ZDnn.LOG names the machine and mode. DE = $-terminated string.
emit:
    ld a,(emit_log)
    or a
    jr z,emit_print
    push de
emit_copy:
    ld a,(de)
    cp '$'
    jr z,emit_copied
    push de
    call append
    pop de
    inc de
    jr emit_copy
emit_copied:
    pop de
emit_print:
    ld c,9
    jp 5
; E = one character (BDOS 2).
emit_char:
    ld a,(emit_log)
    or a
    jr z,emit_char_print
    ld a,e
    push de
    call append
    pop de
emit_char_print:
    ld c,2
    jp 5
hex_byte:
    push af
    rrca
    rrca
    rrca
    rrca
    call digit
    pop af
    jp digit
; Two decimal digits of A at DE; ** above 99.
dec_byte:
    cp 100
    jr c,dec_tens_start
    ld a,'*'
    ld (de),a
    inc de
    ld (de),a
    inc de
    ret
dec_tens_start:
    ld c,'0'
dec_tens:
    cp 10
    jr c,dec_ones
    sub 10
    inc c
    jr dec_tens
dec_ones:
    add a,'0'
    ex de,hl
    ld (hl),c
    inc hl
    ld (hl),a
    inc hl
    ex de,hl
    ret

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
info_msg: db 'HS RAM '
info_fast: db '00  LOOP '
info_loop: db '0000  CLOCK '
info_clock: db '00-00-00 00:00:00',13,10,'$'
mode_v2: db 'MODE V2$'
mode_v1h: db 'MODE V1H$'
mode_v1s: db 'MODE V1S$'
mode_v1: db 'MODE V1$'
speed_standard: db ' STANDARD',13,10,'$'
speed_high: db ' HIGH SPEED',13,10,'$'
mhz8: db ' 8MHz',13,10,'$'
mhz4: db ' 4MHz',13,10,'$'
ext_msg: db 'EXT0 7377h='
ext_hex: db '00$'
name_va: db '  PC-88VA'
eol_msg: db 13,10,'$'
name_va2: db '  PC-88VA2',13,10,'$'
name_unknown: db '  VA model unknown',13,10,'$'
