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

; Separate programs use just page zero and the console entry points.
program_origin: equ 0100h
program_stack_bottom: equ 0b800h
program_stack_top: equ 0bc00h
monitor_stack_bottom: equ 0bd00h
log_buf: equ 08000h
log_cylinder: equ 7
log_tracks: equ 3
track_sectors: equ 12        ; stop before EOT, as the IPL does
log_size: equ log_tracks*track_sectors*256
log_text: equ log_buf+10
log_limit: equ log_buf+log_size-2
zexall_cylinder: equ 1
zexdoc_cylinder: equ 4
program_tracks: equ 3
address_probe: equ 2         ; even so both interpretations stay on head zero
address_sector: equ 15       ; outside the payload, before EOT
console_first: equ text_origin+10*120
console_last: equ text_origin+19*120

zexall_key:
    ld a,1
    ld b,zexall_cylinder
    jr run_program
zexdoc_key:
    ld a,2
    ld b,zexdoc_cylinder
run_program:
    ld (log_program),a
    push bc
    ld hl,0f788h
    ld (progress),hl
    ex de,hl
    ld hl,loading
    call line
    call detect_addressing
    or a
    jp z,bad_address
    pop bc
    push bc
    ld a,(log_program)
    ld c,0
    call verify_track
    ld de,(read_buf+12)
    pop bc
    push de
    ld hl,program_origin
    ld c,program_tracks
load_track:
    push bc
    ld c,2
    call track_command
    call status
    ld a,3
    call command
    ld bc,track_sectors*256
load_program_byte:
    call recv
    ld (hl),a
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,load_program_byte
    pop bc
    inc b
    dec c
    jr nz,load_track
    ld hl,program_origin
    ld bc,program_tracks*track_sectors*256
    call checksum_n
    pop hl
    or a
    sbc hl,de
    ld hl,program_crc_error
    jp nz,abort
    ld hl,0
    ld (hl),0
    ld de,1
    ld bc,255
    ldir
    ld a,0c3h
    ld (0),a
    ld (5),a
    ld (38h),a
    ld hl,irq_abort
    ld (39h),hl
    ld (program_stack_top),a
    ld hl,program_complete
    ld (1),hl
    ld hl,program_stack_top
    ld (6),hl                 ; also the initial SP read by ZEX
    ld hl,bdos
    ld (program_stack_top+1),hl
    ld hl,log_buf
    ld (hl),0
    ld de,log_buf+1
    ld bc,log_size-1
    ldir
    ld hl,log_text
    ld (log_pointer),hl
    ; Clear characters only; preserve the monitor's 80h,00h attribute pairs.
    ld de,console_first
clear_console:
    push de
    ld hl,empty
    call line
    pop hl
    ld de,120
    add hl,de
    ex de,hl
    ld a,d
    cp (console_last+120)/256
    jr nz,clear_console
    ld a,e
    cp (console_last+120)&255
    jr nz,clear_console
    ld hl,console_last
    ld (cursor),hl
    ld hl,0
    ld (line_count),hl
    call show_lines
    ld hl,running
    ld de,0f788h
    call line
    ; Stock ZEX executes EI during the sweep. Mask the legacy interrupt
    ; controller, not just the CPU, so the firmware cannot change the
    ; memory mapping or use the CP/M vectors as interrupt vectors.
    xor a
    out (0e6h),a
    out (0e4h),a
    ld a,(flags)
    and 28h
    cp 28h
    jr nz,enter_program
z80_im1:
    im 1
enter_program:
    ld sp,program_stack_top
    jp program_origin

bdos:
    push af
    xor a
    in a,(9)
    bit 7,a
    jr z,bdos_key_held
    xor a
    in a,(6)
    bit 0,a
    jr nz,bdos_dispatch
bdos_key_held:
    ; Let the first console output through even if the key was held
    ; during loading. A key abort must retain some actual program output.
    ld a,(log_pointer)
    cp log_text&255
    jp nz,program_key_abort
    ld a,(log_pointer+1)
    cp log_text/256
    jp nz,program_key_abort
bdos_dispatch:
    include "dispatch.asm"
bdos_zero:
    jp program_complete
bdos_two:
    jp bdos_char
bdos_nine:
    jp bdos_print
bdos_other:
    jp program_bdos_abort
bdos_print:
    push bc
    push de
    push hl
    ld bc,0                   ; bound even a missing '$' terminator
bdos_string:
    ld a,(de)
    cp '$'
    jr z,bdos_return
    call console_char
    inc de
    dec bc
    ld a,b
    or c
    jr nz,bdos_string
    jr program_bdos_abort
bdos_char:
    push bc
    push de
    push hl
    ld a,e
    call console_char
bdos_return:
    pop hl
    pop de
    pop bc
    pop af
    ret

console_char:
    push bc
    push de
    push hl
    ld c,a
    ld hl,(log_pointer)
    ld de,log_limit-(irq_end-irq_text)
    or a
    sbc hl,de
    jp nc,program_full_abort   ; preserve the full prefix, never wrap
    add hl,de
    ld (hl),c
    inc hl
    ld (log_pointer),hl
    ld hl,(cursor)
    ld a,c
    cp 13
    jr z,carriage_return
    cp 10
    jr z,scroll
    ld a,l
    cp (console_last+80)&255  ; last row does not cross an address page
    jr nz,screen_char
    push bc
    call scroll_rows
    pop bc
screen_char:
    ld (hl),c
    inc hl
    jr save_cursor
scroll:
    ld hl,(line_count)
    inc hl
    ld a,h
    or l
    jr nz,count_line
    dec hl
count_line:
    ld (line_count),hl
    call show_lines
    call scroll_rows
    jr save_cursor
carriage_return:
    ld hl,console_last
save_cursor:
    ld (cursor),hl
    pop hl
    pop de
    pop bc
    ret

scroll_rows:
    ; Move complete rows (including monochrome attribute pairs); line clears only characters.
    ld hl,console_first+120
    ld de,console_first
    ld bc,9*120
    ldir
    ld hl,empty
    call line                 ; DE is now at the last row
    ld hl,console_last
    ret

program_complete:
    ld a,1
    jr save_log
program_key_abort:
    ld hl,log_aborted
    jr program_aborted
program_bdos_abort:
    ld hl,log_bad_bdos
    jr program_aborted
program_full_abort:
    ld hl,log_full
program_aborted:
    ld (log_abort_text),hl
    ld a,2
save_log:
    di
    ld sp,monitor_stack_top
    ld (log_buf+9),a
    ld hl,log_header
    ld de,log_buf
    ld bc,6
    ldir
    ld a,(log_program)
    ld (log_buf+8),a
    ld hl,(log_pointer)
    ld de,log_buf+8
    or a
    sbc hl,de
    ld (log_buf+6),hl
    ld de,8
    add hl,de
    ld b,h
    ld c,l
    ld hl,log_buf
    call checksum_n
    ld (hl),e
    inc hl
    ld (hl),d
    ld b,log_cylinder
    ld c,0
check_log_track:
    push bc
    ld a,3
    call verify_track
    pop bc
    inc b
    inc c
    ld a,c
    cp log_tracks
    jr nz,check_log_track
    ; Write the tail first and the track with the header last.
    ld b,log_cylinder+log_tracks-1
save_track:
    push bc
    ld a,b
    sub log_cylinder
    ld hl,log_buf
    ld de,track_sectors*256
    jr z,save_track_ready
save_track_offset:
    add hl,de
    dec a
    jr nz,save_track_offset
save_track_ready:
    call write_log_track
    pop bc
    dec b
    ld a,b
    cp log_cylinder
    jr nc,save_track
    ld hl,log_complete
    ld a,(log_buf+9)
    cp 1
    jr z,show_log_state
    ld hl,(log_abort_text)
show_log_state:
    ld de,(progress)
    call line
    jp menu_loop

write_log_track:
    ld c,1
    call track_command
    ld bc,track_sectors*256
write_log_byte:
    ld a,(hl)
    call send
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,write_log_byte
    jp status

; Probe raw address 2. IDENT may still use address zero if it fails.
detect_addressing:
    xor a
    ld (mapping),a
    ld (probe_sp),sp          ; recover only this optional probe on PPI timeout
    ld b,address_probe
    call read_track_id
    jr nz,probe_failed
    ld a,(read_buf+8)
    ld hl,address_cylinder
    ld c,1
    cp 2
    jr z,probe_fields
    ld hl,address_linear
    dec c
    cp 1
    jr nz,probe_failed
probe_fields:
    push hl
    ld a,1                    ; both possibilities are ZEXALL tracks
    call check_track_fields
    pop hl
    ld a,(read_buf+8)
    jr z,set_mapping
probe_failed:
    ld hl,address_unknown
    jr show_address
set_mapping:
    xor 3
    ld (mapping),a
show_address:
    ld de,0
    ld (probe_sp),de
    ld de,0f800h
    call line
    ld a,(mapping)
    ret

verify_track:                 ; A=role, B=cylinder, C=part
    push af
    push bc
    call read_track_id
    jp nz,bad_address
    pop bc
    pop af
    call check_track_fields
    jr nz,bad_address
    ld a,(read_buf+8)
    cp b
    ret z
bad_address:
    ld hl,address_error
    jp abort

check_track_fields:           ; A=expected role, C=expected part
    ld hl,read_buf+10
    cp (hl)
    ret nz
    inc hl
    ld a,c
    cp (hl)
    ret nz
    cp 0
    jr nz,require_zero_crc
    dec hl
    ld a,(hl)
    inc hl
    cp 3
    jr z,require_zero_crc
    xor a                     ; first program track carries its payload CRC
    ret
require_zero_crc:
    inc hl
    ld a,(hl)
    inc hl
    or (hl)
    ret

read_track_id:
    ld c,2
    ld d,1
    ld e,address_sector
    call disk_command
    ld a,6
    call command
    call recv
    bit 0,a
    ret nz
    call receive_sector
    ld hl,track_header
    ld de,read_buf
    ld b,8
check_track_header:
    ld a,(de)
    cp (hl)
    ret nz
    inc de
    inc hl
    djnz check_track_header
    ld hl,read_buf
    ld bc,14
    call checksum_n
    ld a,e
    cp (hl)
    ret nz
    inc hl
    ld a,d
    cp (hl)
    ret nz
    ld b,240
check_track_padding:
    inc hl
    ld a,(hl)
    or a
    ret nz
    djnz check_track_padding
    ld a,(read_buf+9)
    or a
    ret

track_command:               ; B=cylinder, C=command (drive 0, head 0)
    ld d,track_sectors
    ld e,1
disk_command:                ; D=sector count, starts at sector 1
    ld a,c
    call command
    ld a,d
    call send
    xor a
    call send
    ld a,(mapping)
    cp 2
    ld a,b
    jr nz,send_address
    add a,a
send_address:
    call send
    ld a,e
    jp send

; Divide by successive powers of ten, emitting five decimal digits.
show_lines:
    ld hl,lines_label
    ld de,0f82ah
    ld bc,6
    ldir
    ld b,d
    ld c,e
    ld hl,(line_count)
    ld de,10000
    call decimal_digit
    ld de,1000
    call decimal_digit
    ld de,100
    call decimal_digit
    ld de,10
    call decimal_digit
    ld a,l
    add a,'0'
    ld (bc),a
    ret
decimal_digit:
    ld a,'0'-1
subtract_digit:
    inc a
    or a
    sbc hl,de
    jr nc,subtract_digit
    add hl,de
    ld (bc),a
    inc bc
    ret

irq_abort:
    di
    pop hl
    xor a
    out (0e6h),a
    out (0e4h),a
    ld sp,monitor_stack_top
    push hl
    ld hl,irq_text
    ld de,(log_pointer)
    ld bc,irq_digits-irq_text
    ldir
    pop hl
    ld a,h
    call hex_pair
    ld a,l
    call hex_pair
    ld hl,irq_suffix
    ld bc,irq_end-irq_suffix
    ldir
    ld (log_pointer),de
    ld hl,log_irq
    jp program_aborted
hex_pair:
    push af
    rrca
    rrca
    rrca
    rrca
    call nibble
    pop af
    jp nibble

empty: db 0
track_header: db "ZD80",2,3,6,0
program_crc_error: db "[ABORTED: PROGRAM CRC]",0
address_unknown: db "2D: UNDETERMINED",0
address_error: db "[ABORTED: DISK ADDRESSING]",0
address_cylinder: db "2D: CYLINDER NUMBER [TO VERIFY]",0
address_linear: db "2D: LINEAR TRACK NUMBER [TO VERIFY]",0
log_header: db "ZD80",2,2
loading: db "LOADING EXERCISER ...",0
running: db "EXERCISER RUNNING",0
lines_label: db "LINES "
irq_text: db 13,10,"[INTERRUPT AT "
irq_digits: ds 4
irq_suffix: db "h]",13,10
irq_end:
log_irq: db "EXERCISER [ABORTED: LOG SAVED] (INTERRUPT)",0
log_complete: db "EXERCISER [COMPLETE: LOG SAVED]",0
log_aborted: db "EXERCISER [ABORTED: LOG SAVED] (KEY)",0
log_bad_bdos: db "EXERCISER [ABORTED: LOG SAVED] (BDOS)",0
log_full: db "EXERCISER [ABORTED: LOG SAVED] (LOG FULL)",0
log_abort_text: dw 0
log_pointer: dw 0
log_program: db 0
cursor: dw 0
line_count: dw 0
probe_sp: dw 0

