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

; Keyboard menu and fixed-sector result I/O.
read_buf: equ 0ce00h
result_sector: equ 14
monitor_origin: equ 0c100h
monitor_stack_top: equ 0be00h
text_origin: equ 0f3c8h
port40_snapshot: equ 0be05h
raw_values: equ 0f54ah           ; row below raw_labels, starting at column 26

    org monitor_origin
    ; 80x20 text. Disable DMA while initializing character/attribute cells.
    xor a
    out (0e6h),a
entry_pic_state:
    out (0e4h),a
    out (68h),a              ; 8257 mode set clears the first/last flip-flop
    out (51h),a
    in a,(40h)
    ld (port40_snapshot),a
    bit 1,a
    ld hl,crtc_24k
    jr z,set_crtc
    ld hl,crtc_15k
set_crtc:
    ld b,5
crtc_byte:
    ld a,(hl)
    out (50h),a
    inc hl
    djnz crtc_byte
    ld a,3
    out (30h),a
    ld hl,0f3c8h
    ld b,20
clear_row:
    push bc
    ld b,80
    ld a,20h
clear_char:
    ld (hl),a
    inc hl
    djnz clear_char
    ld (hl),0                ; white at column zero, no effects
    inc hl
    ld (hl),0e8h
    inc hl
    xor a
    ld b,38
clear_attr:
    ld (hl),a
    inc hl
    djnz clear_attr
    pop bc
    djnz clear_row
    ; Channel 2 and reload: address F3C8h, 2400 bytes to device.
    ld a,0c8h
    out (64h),a
    ld a,0f3h
    out (64h),a
    ld a,5fh
    out (65h),a
    ld a,89h
    out (65h),a
    ld a,0c8h
    out (66h),a
    ld a,0f3h
    out (66h),a
    ld a,5fh
    out (67h),a
    ld a,89h
    out (67h),a
    ld a,84h
    out (68h),a              ; DMA autoload/enable
    ld a,20h
    out (51h),a              ; start display
    ld hl,title
    ld de,0f3c8h
    call line
    ld a,(port40_snapshot)
    bit 1,a
    ld hl,crt_24k_label
    jr z,show_crt
    ld hl,crt_15k_label
show_crt:
    ld de,0f800h
    call line
    ld hl,raw_labels
    ld de,0f4b8h
    call line
    ld hl,menu
    ld de,0f5a8h
    call line
    ld hl,absent
    ld de,0f620h
    call line
    ; Exercise the same CRC routine used by WRITE and READ before enabling the menu.
    ld hl,crc_vector
    call checksum
    ld a,e
    cp (hl)
    jp nz,crc_failure
    inc hl
    ld a,d
    cp (hl)
    jp nz,crc_failure
    call identify
    ld hl,ident_done
    ld de,0f698h
    call line
    jr press                 ; accept a key already held when the menu becomes ready

menu_loop:
    ld sp,monitor_stack_top
release:
    xor a                    ; IN A,(n) puts A on the upper address byte
    in a,(6)
    and 3fh
    cp 3fh
    jr nz,release
press:
    xor a
    in a,(6)
    and 3fh
    cp 3fh
    jr z,press
    cp 3dh
    jr z,ident_key
    cp 3bh
    jr z,write_key
    cp 37h
    jp z,read_key
    cp 2fh
    jp z,zexall_key
    cp 1fh
    jp z,zexdoc_key
    ld hl,key_invalid
    ld de,0f788h
    call line
    jr release
ident_key:
    ld hl,ident_work
    ld de,0f698h
    call line
    call identify
    ld hl,ident_done
    ld de,0f698h
    call line
    jr menu_loop

write_key:
    ld hl,write_work
    ld de,0f710h
    call line
    ld hl,0f710h
    ld (progress),hl
    call detect_addressing
    ld hl,record
    call checksum
    ld (hl),e
    inc hl
    ld (hl),d
    ld a,1
    call command
    ld a,1
    call send
    ld a,0
    call send
    ld a,0
    call send
    ld a,result_sector
    call send
    ld hl,record
    ld b,record_size
write_byte:
    ld a,(hl)
    call send
    inc hl
    djnz write_byte
    ld b,256-record_size
write_padding:
    xor a
    call send
    djnz write_padding
    call status
    ld hl,write_done
    ld de,0f710h
    call line
    jp menu_loop

read_key:
    ld hl,read_work
    ld de,0f788h
    call line
    ld hl,0f788h
    ld (progress),hl
    ld a,2
    call command
    ld a,1
    call send
    ld a,0
    call send
    ld a,0
    call send
    ld a,result_sector
    call send
    call status
    call receive_sector
    ld hl,read_buf
    ld de,record
    ld b,flags-record
    jr check_header
receive_sector:
    ld a,3
    call command
    ld hl,read_buf
    ld b,0
read_byte:
    call recv
    ld (hl),a
    inc hl
    djnz read_byte
    ret
check_header:
    ld a,(de)
    cp (hl)
    jr nz,bad_record
    inc de
    inc hl
    djnz check_header
    ld hl,read_buf
    call checksum
    ld a,e
    cp (hl)
    jr nz,bad_record
    inc hl
    ld a,d
    cp (hl)
    jr nz,bad_record
    ; Match the host schema: inapplicable fields and reserved bytes are zero.
    ld a,(read_buf+(flags-record))
    and 28h
    ld c,a
    jr z,check_window
    ld a,(read_buf+(machine-record))
    ld hl,read_buf+(machine_high-record)
    or (hl)
    jr nz,bad_record
check_window:
    ld a,c
    cp 28h
    jr z,check_padding
    ld hl,read_buf+(port_values-record)+3
    ld a,(hl)
    inc hl
    or (hl)
    jr nz,bad_record
check_padding:
    ld a,(read_buf+(mapping-record))
    cp 3
    jr nc,bad_record
    ld hl,read_buf+(record_crc-record)+2
    ld b,256-(record_crc-record)-2
check_padding_byte:
    ld a,(hl)
    or a
    jr nz,bad_record
    inc hl
    djnz check_padding_byte
    ld hl,read_done
    ld de,0f788h
    call line
    jp menu_loop
bad_record:
    ld hl,read_bad
    ld de,0f788h
    call line
    jp menu_loop

status_error:
    ld hl,disk_error
    jr abort
io_error:
    ld hl,(probe_sp)
    ld a,h
    or l
    jr z,io_fatal
    ld sp,hl
    ld a,91h
    out (0ffh),a
    jp probe_failed
io_fatal:
    ld hl,timeout
abort:
    ld a,91h
    out (0ffh),a             ; return PPI outputs to idle
    ld de,(progress)
    call line
    jp menu_loop             ; resets SP after non-local abort
progress: dw 0

crc_failure:
    ld hl,crc_bad
    ld de,0f698h
    call line
crc_stop:
    jr crc_stop

checksum:                    ; HL = header; returns DE = CRC, HL = CRC field
    ld bc,record_crc-record
checksum_n:                  ; BC = nonzero byte count
    ld de,0ffffh
crc_byte:
    push bc
    ld a,(hl)
    inc hl
    xor d
    ld d,a
    ld c,8
crc_bit:
    sla e
    rl d
    jr nc,crc_next_bit
    ld a,e
    xor 21h
    ld e,a
    ld a,d
    xor 10h
    ld d,a
crc_next_bit:
    dec c
    jr nz,crc_bit
    pop bc
    dec bc
    ld a,b
    or c
    jr nz,crc_byte
    ret

line:                        ; HL=NUL-terminated string, DE=row start
    ld b,80
put:
    ld a,(hl)
    or a
    jr z,pad
    ld (de),a
    inc hl
    inc de
    djnz put
    ret
pad:
    ld a,20h
pad_cell:
    ld (de),a
    inc de
    djnz pad_cell
    ret

    include "ident.asm"
    include "ppi.asm"

title:      db "Z80DIAG V1  MONITOR "
title_hash: db "00000000",0
crtc_15k:   db 0ceh,93h,69h,0beh,13h
crtc_24k:   db 0ceh,93h,73h,38h,13h
crt_15k_label: db "CRT 15K",0
crt_24k_label: db "CRT 24K",0
raw_labels: db "                          F  LO HI 30 31 6E 00 01 40 2D",0
menu:       db "1 IDENT   2 WRITE RESULT   3 READ RESULT   4 ZEXALL   5 ZEXDOC",0
absent:     db "ESC OR 0: ABORT AT NEXT CONSOLE CALL (HOLD)",0
ident_work: db "IDENT ...",0
ident_done: db "IDENT [COMPLETE]",0
write_work: db "WRITE ...",0
write_done: db "WRITE [COMPLETE]",0
read_work:  db "READ ...",0
read_done:  db "READ [COMPLETE]",0
read_bad:   db "READ [ABORTED: INVALID RECORD]",0
disk_error: db "[ABORTED: DISK STATUS]",0
timeout:    db "[ABORTED: 8255 TIMEOUT]",0

crc_bad: db "IDENT [ABORTED: CRC SELF-TEST]",0
; Shared expected vector, also checked by the host format/build tests.
crc_vector: db "ZD80",2,1,10,0,01h,34h,12h,12h,34h,56h,0,0,02h,1
            dw 1a76h

key_invalid: db "[IGNORED: SELECT ONE KEY 1-5]",0
record:       db "ZD80",2,1,record_crc-flags,0
flags:        db 0
machine:      db 0
machine_high: db 0
port_values:  ds 5,0
port40:       db 0
mapping:      db 0
record_crc:   dw 0
record_size:  equ $-record

    include "shim.asm"
