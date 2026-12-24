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

; All BDOS calls made with the normal mapping, SP and interrupts restored.
reserve:
    ld e,0
    ld c,1bh
    call 5
    cp 2
    ret nz
    ld a,b
    cp 2
    ret nz
    ld a,c
    or a
    ret nz
    ld de,7
    or a
    sbc hl,de
    jp c,io_error
    ld de,buf
    ld c,1ah
    call 5
    ld hl,media
    call init_fcb
    ld c,0fh
    call 5
    or a
    ret nz
    ld hl,(fcb+16)
    ld de,20+4*r1
    or a
    sbc hl,de
    jr nz,bad_ticket
    ld hl,(fcb+18)
    ld a,h
    or l
    jr nz,bad_ticket
    ld hl,20+4*r1
    call read_chunk
    jr z,close_ticket
bad_ticket:
    ld de,fcb
    call close_file
    jp io_error
close_ticket:
    ld de,fcb
    call close_file
    or a
    ret nz
    ld hl,buf
    ld de,ticket
    ld b,12
check_id:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    djnz check_id
if r1
    ; Group labels are not resend credentials. Require a zero nonce.
    ld b,8
    xor a
check_zero:
    or (hl)
    inc hl
    djnz check_zero
    ret nz
    ld de,rec+80
    ld b,4
    ld a,(locked)
    or a
    jr nz,nonce_check
    inc a
    ld (locked),a
    ld c,4
    ld b,0
    ldir
    ld hl,rec+80
    ld de,disk_name
    ld bc,4
    ldir
    jr slot_start
endif
    ; A provisioned copy uses its 64-bit ticket as the session key. Zero
    ; keeps the untrusted date and is never sufficient to permit a resend.
    ld a,(locked)
    or a
    jr nz,verify_nonce
    ld a,1
    ld (locked),a
    ld de,nonce
    ld bc,8
    ldir
    ld hl,nonce
    ld b,8
    xor a
nonce_bits:
    or (hl)
    inc hl
    djnz nonce_bits
    ld (provisioned),a
    jr z,slot_start
    ld hl,nonce
    ld de,rec+8
    ld bc,8
    ldir
    jr slot_start
verify_nonce:
    ld de,nonce
    ld b,8
nonce_check:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    djnz nonce_check
slot_start:
    ld a,(physical)
find_slot:
    cp 100
    jr nc,io_error
    ld (physical),a
    ld b,'0'
tens:
    cp 10
    jr c,ones
    inc b
    sub 10
    jr tens
ones:
    add a,'0'
    ld c,b
    ld b,a
    ld (rec_name+3),bc
    ld (log_name+3),bc
    ld hl,rec_name
    call free_name
    jr nz,occupied
    ld hl,log_name
    call free_name
    ret z
occupied:
    ld a,(physical)
    inc a
    cp 100
    jr c,find_slot
io_error:
    ld a,1
    or a
    ret
free_name:
    call init_fcb
    ld c,11h
    call 5
    cp 0ffh
    ret
init_fcb:
    push hl
    ld hl,fcb
    ld bc,37
    call zero
    pop hl
    ld de,fcb
    ld bc,12
    ldir
    ld de,fcb
    ret
save_pair:
    xor a
    ld (resend_ok),a
    ld hl,log_name
    ld de,log
    ld bc,1024
    call persist
    ret nz
    ld hl,rec_name
    ld de,rec
    ld bc,6144
persist:
    ld (original),de
    ld (amount),bc
    ld (filename),hl
    call init_fcb
    ld c,16h
    call 5
    or a
    ret nz
    ld de,(original)
    ld c,1ah
    call 5
    ld hl,(amount)
    ld de,fcb
    call byte_records
    ld c,26h
    call 5
    ld de,(amount)
    or a
    sbc hl,de
    or h
    or l
    push af
    ld de,fcb
    call close_file
    pop bc
    or a
    ret nz
    ld a,b
    or a
    jr z,flush
    ; A transfer error with a successful close may be retried, never a
    ; close/flush error or an unexplained readback mismatch.
    ld a,(provisioned)
    ld (resend_ok),a
    jp io_error
flush:
    ld bc,5fh
    ld d,0
    call 5
    or a
    ret nz
    ld hl,(filename)
    call init_fcb
    ld c,0fh
    call 5
    or a
    ret nz
    ld hl,(fcb+16)
    ld de,(amount)
    or a
    sbc hl,de
    jr nz,bad_read
    ld hl,(fcb+18)
    ld a,h
    or l
    jr nz,bad_read
    ld de,buf
    ld c,1ah
    call 5
read_again:
    ld hl,1024
    call read_chunk
    jr nz,bad_read
    ld hl,(original)
    ld de,buf
    ld bc,1024
compare:
    ld a,(de)
    cp (hl)
    jr nz,bad_read
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jr nz,compare
    ld (original),hl
    ld hl,(amount)
    ld de,1024
    or a
    sbc hl,de
    ld (amount),hl
    jr nz,read_again
    ld de,fcb
    ld hl,1
    ld c,27h
    call 5
    cp 1
    jr nz,bad_read
    ld a,h
    or l
    jr nz,bad_read
    ld de,fcb
    jp close_file
bad_read:
    ld de,fcb
    call close_file
    jp io_error
read_chunk:
    push hl
    ld de,fcb
    call byte_records
    ld c,27h
    call 5
    pop de
    or a
    ret nz
    sbc hl,de
    ret

clear_log:
    ld hl,log
    ld c,16
line:
    ld b,62
fill:
    ld (hl),' '
    inc hl
    djnz fill
    ld (hl),13
    inc hl
    ld (hl),10
    inc hl
    dec c
    jr nz,line
    ld hl,log+128
    ld (line_ptr),hl
    ret
log_group:
    ld de,(line_ptr)
    ld hl,row_text
    call copy_text
    ld a,(ix+0)
    call hex
    call space
    ld a,(ix+3)
    call hex
    call space
    ld a,(ix+4)
    ld l,a
    ld h,(ix+5)
    call word_hex
    call space
    ld l,(ix+6)
    ld h,(ix+7)
    call word_hex
    call space
    ld a,(valid)
    call hex
    ld a,'/'
    call put
    ld a,(ix+14)
    call hex
    ld hl,reason_text
    call copy_text
    ld a,(ix+11)
    call hex
if r2
    ld a,(ix+2)
    or a
    jr z,no_crtc_log
    ld hl,crtc_text
    call copy_text
    ld a,(ix+16)
    call hex
    ld a,'/'
    call put
    ld a,(ix+17)
    call hex
no_crtc_log:
endif
    ld hl,(line_ptr)
    ld de,64
    add hl,de
    ex de,hl
    ld a,(valid)
    cp 5
    jr nz,no_stats
    ld hl,stats_text
    call copy_text
    ld hl,(values)
    call word_hex
    call space
    ld hl,(values+4)
    call word_hex
    call space
    ld hl,(values+8)
    call word_hex
    ld hl,spread_text
    call copy_text
    ld hl,(values+8)
    ld bc,(values)
    or a
    sbc hl,bc
    call word_hex
    ld a,'/'
    call put
    ld hl,(values+4)
    call word_hex
no_stats:
    ld hl,(line_ptr)
    ld de,128
    add hl,de
    ld (line_ptr),hl
    ret
summary:
    ld de,log
    ld hl,banner
    call copy_text
    ld hl,rec+16
    ld b,4
    call dump
    call space
    ld hl,rec+8
    ld b,8
    call dump
    ld a,':'
    call put
    ld hl,rec_name+3
    ld bc,2
    ldir
    ld hl,where
    call copy_text
    ld a,(book)
    call hex
    ld a,'/'
    call put
    ld a,(rec+24)
    call hex
if r1
    call space
    ld hl,rec+80
    ld bc,4
    ldir
endif
    ld hl,rec+28
    ld de,log+64
    ld b,2
    call dump
    call space
    ld hl,rec+42
    ld b,9
    call dump
    call space
    ld hl,ident
    ld b,14
    call dump
if r1
    ld hl,auto_log
    call copy_text
endif
    ld hl,blocked_text
    ld de,log+896
    call copy_text
    ld a,(book)
    inc a
    call hex
    ld hl,end_text
    ld de,log+960
if r1
    call copy_text
    ld a,(mode)
    cp 3
    ret nz
    ld hl,log_evidence
    call copy_text
    ld hl,basic_text
    ld bc,3
    ldir
    ld hl,v2_label
    ld bc,v2_end-v2_label
    ldir
    ret
else
    jp copy_text
endif
show:
if r1
    ; At most eight lines below the fixed panel. Use actual FCB slots,
    ; not the book index (a prior run may have occupied some slots).
    ld hl,(rec_name+3)
    ld (last_wp),hl
    ld (progress_wp),hl
    ld a,(book)
    cp 1
    jr nz,progress
    ld (first_wp),hl
progress:
    add a,'0'
    ld (completed),a
    ld de,progress_text
    jp print
run_status:
    ld a,(rec+42)
    ld b,'0'
cell_tens:
    cp 10
    jr c,cell_units
    sub 10
    inc b
    jr cell_tens
cell_units:
    add a,'0'
    ld (cell_id+1),a
    ld a,b
    ld (cell_id),a
    ld a,(rec+22)
    add a,'0'
    ld (book_total),a
    ld de,running
    call print
    jp show_switch
panel:
    push de
    ld de,frame
    call print
    pop de
    call print
    ld hl,rec+16
    ld de,build_id
    ld b,4
    call dump
    ld hl,disk_name
    ld b,4
    call sanitize
    ld de,details
    call print
    ld a,(machine)
    or a
    jr z,unidentified
    ld hl,models
    call label
    ld a,(machine)
    cp 3
    jr nc,panel_va
    ld hl,modes
    ld a,(mode)
    call label
    ld de,clock_text
    call print
    ld hl,speeds
    jr panel_speed
panel_va:
    ld hl,va_modes
    ld a,(mode)
    call label
    ld de,speed_text
    call print
    ld hl,va_speeds
panel_speed:
    ld a,(speed)
    inc a
    call label
    call show_switch
    jr evidence
unidentified:
    ld de,no_model
    call print
evidence:
    ld a,(ident)
    ld de,f_hex
    call hex
    ld a,(ident+10)
    ld de,bank_hex
    call hex
    ld hl,ident+6
    ld de,basic_text
    ld bc,3
    ldir
    ld hl,basic_text
    ld b,3
    call sanitize
    ld hl,ident+6
    ld de,basic_hex
    ld b,4
    call dump
    ld a,(ident+1)
    ld de,p30_hex
    call hex
    ld a,(ident+2)
    ld de,p31_hex
    call hex
    ld a,(ident+5)
    ld de,p6e_hex
    call hex
    ld de,raw_text
    call print
    ld a,(mode)
    cp 3
    jr nz,show_ports
    ld hl,(rec+58)
    ld (v2_text),hl
    ld a,(rec+111)
    ld (v2_text+2),a
    ld hl,v2_text
    ld de,v2_hex
    ld b,3
    call dump
    ld hl,v2_text
    ld b,3
    call sanitize
    ld de,v2_label
    call print
show_ports:
    ld de,port_text
    jp print
sanitize:
    ld a,(hl)
    cp 20h
    jr c,replace_char
    cp 7fh
    jr nc,replace_char
    cp '$'
    jr nz,next_char
replace_char:
    ld (hl),'?'
next_char:
    inc hl
    djnz sanitize
    ret
show_switch:
    ld hl,rec+46
    ld de,mw_text
    ld a,(hl)
    or a
    jr nz,switch_value
    inc hl
    ld de,dip_text
    ld a,(hl)
    or a
    ret z
switch_value:
    push af
    call print
    pop af
    ld de,off
    cp 1
    jr z,print_switch
    ld de,on_text
print_switch:
    jp print
else
    ld a,'$'
    ld (log+1024),a
    ld (log+128),a
    ld de,log
    call print
    ld a,(machine)
    ld hl,models
    call label
    ld hl,modes
    ld a,(machine)
    cp 3
    jr c,show_mode
    ld hl,va_modes
show_mode:
    ld a,(mode)
    call label
    ld a,(machine)
    cp 3
    jr nc,show_va
    ld a,(speed)
    inc a
    ld hl,speeds
    call label
    ld de,manual
    call print
    ld a,(rec+46)
    ld b,a
    ld a,(rec+47)
    or b
    ld de,off
    cp 1
    jr z,setting_ok
    ld de,on_text
    jr setting_ok
show_va:
    ld a,(speed)
    inc a
    ld hl,va_speeds
    call label
    ld de,unknown
setting_ok:
    call print
    ld de,raw_text
    call print
    ld de,screen
    ld a,(ident+2)
    call hex
    call space
    ld a,(ident+5)
    call hex
    call space
    ld hl,ident+6
    ld b,4
    call dump
    call space
    ld hl,ident+6
    ld b,4
printable:
    ld a,(hl)
    cp 20h
    jr c,substitute
    cp 7fh
    jr nc,substitute
    cp '$'
    jr nz,display_char
substitute:
    ld a,'.'
display_char:
    call put
    inc hl
    djnz printable
    call space
    ld a,(rec+50)
    call hex
    ld a,'$'
    ld (de),a
    ld de,screen
    call print
    ld hl,(rec_name+3)
    ld (saved_digits),hl
    ld de,legend
    call print
    ld a,(rec+27)
    ld b,a
    ld hl,log+128
show_rows:
    ld (hl),'R'
    ld de,128
    add hl,de
    djnz show_rows
    ld de,log+128
    jp print
endif
label:
    or a
    jr z,bad_label
    dec a
    add a,a
    ld e,a
    ld d,0
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    jp print
bad_label:
    ld de,unknown
    jp print
copy_text:
    ld a,(hl)
    or a
    ret z
    ldi
    jr copy_text
dump:
    ld a,(hl)
    call hex
    inc hl
    djnz dump
    ret
word_hex:
    ld a,h
    call hex
    ld a,l
hex:
    push af
    rrca
    rrca
    rrca
    rrca
    call digit
    pop af
digit:
    and 15
    cp 10
    jr c,decimal
    add a,7
decimal:
    add a,'0'
put:
    ld (de),a
    inc de
    ret
space:
    ld a,' '
    jr put
original: dw 0
amount: dw 0
filename: dw 0
line_ptr: dw 0
rec_name: db 0,'WP00    REC'
log_name: db 0,'WP00    LOG'
media: db 0,'WPMEDIA ID '
ticket: db 'WPM2','WP#1',1,0,1,0
nonce: defs 8,0
locked: db 0
provisioned: db 0
physical: db 0
resend_ok: db 0
retries: db 2
if r2
crtc_text: db ' LAST51/N ',0
endif
row_text: db 'ROW ',0
reason_text: db ' REASON ',0
stats_text: db 'MIN MED MAX ',0
spread_text: db ' S%=100*',0
if r1
banner: db 'WAITPRB1-R1 ',0
else
banner: db 'WAITPRB 1 ',0
endif
where: db ' BOOK/MEDIA ',0
if r1
blocked_text: db 'CONDITIONAL / NEXT ',0
else
blocked_text: db 'BLOCKED TIME BASE / INCOMPLETE NEXT ',0
endif
end_text: db 'DIAGNOSTIC ONLY - NOT B1',0
models: dw ma_name,mk_name,va_name,va2_name
ma_name: db 'PC-8801MA $'
mk_name: db 'PC-8801mkII $'
va_name: db 'PC-88VA $'
va2_name: db 'PC-88VA2 $'
va_modes: dw v1,v1,v2
v1: db 'MODE V1 $'
modes: dw v1s,v1h,v2
v1s: db 'MODE V1S $'
v1h: db 'MODE V1H $'
v2: db 'MODE V2 $'
speeds: dw mhz4,mhz8
mhz4: db '4MHz $'
mhz8: db '8MHz $'
va_speeds: dw standard,high
standard: db 'STANDARD $'
if r1
high: db 'HIGH $'
else
high: db 'HIGH SPEED $'
manual: db 'MANUAL MW/SW1-7 $'
endif
off: db 'OFF$'
on_text: db 'ON$'
unknown: db 'MW/MHz UNKNOWN$'
if r1
auto_log: db ' AUTO',0
frame: db 27,'E==== WAITPRB1-R1 $'
detect_title: db 'DIAGNOSTIC$'
done_title: db 'DONE$'
ident_title: db 'IDENT ERROR$'
save_title: db 'SAVE_ERROR$'
details: db '  build '
build_id: db '........  DISK '
disk_name: db '----  CELL '
cell_id: db '-- ====',13,10,13,10,'DETECTED  AUTO $'
no_model: db 'UNKNOWN MODE UNKNOWN$'
clock_text: db ' CLOCK $'
speed_text: db ' SPEED $'
mw_text: db ' MW (manual) $'
dip_text: db ' SW1-7 (manual) $'
raw_text: db 13,10,'EVIDENCE  F='
f_hex: db '.. BANK='
bank_hex: db '.. BASIC='
basic_text: db '... ('
basic_hex: db '........)$'
log_evidence: db ' EVIDENCE BASIC=',0
v2_label: db ' V2='
v2_text: db '... ('
v2_hex: db '......)'
v2_end: db '$'
port_text: db ' 30='
p30_hex: db '.. 31='
p31_hex: db '.. 6E='
p6e_hex: db '..',13,10,'====================================================================',13,10,'$'
running: db 13,10,'RUNNING  2-4 MIN  $'
progress_text: db 13,10,'SAVED WP'
progress_wp: db '--$'
saved_range: db 13,10,'SAVED WP'
first_wp: db '---WP'
last_wp: db '--   BOOKS '
completed: db '0/'
book_total: db '8',13,10,'CONDITIONAL / NOT B1',13,10,'$'
reason: dw family_reason
family_reason: db 'STOPPED: UNKNOWN CPU FAMILY$'
basic_reason: db 'STOPPED: UNKNOWN BASIC VERSION$'
bank_reason: db 'STOPPED: UNKNOWN VA BANK SIGNATURE$'
mode_reason: db 'STOPPED: BASIC OR MODE CONFLICT$'
disk_reason: db 'STOPPED: WRONG DISK FOR MACHINE OR MODE$'
lsx_reason: db 'STOPPED: LSX PROFILE CONFLICT$'
changed_reason: db 'STOPPED: MODE OR CLOCK CHANGED$'
vrtc_reason: db 'STOPPED: VRTC TIMEOUT$'
else
raw_text: db 13,10,'31 6E BASIC HEX/TEXT HS: $'
legend: db 13,10,'DISPLAY AS FOUND 1=F 2=V 3=D PC HL VALID/TOTAL (HEX) SAVED WP'
saved_digits: db '00',13,10,'$'
screen: defs 32,0
endif
