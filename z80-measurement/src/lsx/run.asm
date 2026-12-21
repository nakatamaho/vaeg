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

    ; 0100h..7FFFh child (stock ZEX uses SP from (0006h));
    ; 8000h..A3FFh record, A800h launch stack, AF00h BDOS trampoline
    ; and stack below it, B000h resident; the patched LSX 1.64 TPA ends
    ; at C155h without high-speed text RAM (V1S), else at CD0Dh.
    org 0b000h
log: equ 8000h
log_size: equ 2400h
log_limit: equ log+log_size-2
limit_hi: equ log_limit/256
limit_lo: equ log_limit&255
; M203: log+31 stop kind, +32 code, +33 SP, +35 word at SP (version 8).
stop: equ log+31
text_start: equ log+37
text_prefix_size: equ text_start-log-8
stack: equ 0af00h
    ld sp,stack
    or a
    jp nz,automatic
    ; The OS has already parsed the first operand into its default FCB.
    ; Only the two ADR-approved stock program names are accepted.
    ld a,(5ch)
    or a
    jp nz,usage
    ; The OS keeps the operand's case, so fold it to upper case here.
    ld hl,5dh
    ld b,8
fold_next:
    ld a,(hl)
    cp 'a'
    jr c,fold_done
    cp 'z'+1
    jr nc,fold_done
    sub 20h
    ld (hl),a
fold_done:
    inc hl
    djnz fold_next
    ld hl,all_name
    call match
    ld a,1
    jr z,selected
    ld hl,doc_name
    call match
    jp nz,usage
    ld a,2
selected:
    ld (program),a
start_run:
    xor a
    ld (done),a
    ld (late_stop),a
    ld a,2
    ld (open_tries),a
open_again:
    ; Reset the mutable FCBs before each child.
    ld hl,fcb_templates
    ld de,input
    ld bc,111
    ldir
    ld a,(program)
    ld hl,all_name
    dec a
    jr z,input_name
    ld hl,doc_name
input_name:
    ld de,input+1
    ld bc,8
    ldir
    ld de,input
    ld c,0fh
    call 5
    or a
    jr z,opened
    ; One more attempt after a disk reset, which makes the OS read the
    ; directory from the disk again.
    ld hl,open_tries
    dec (hl)
    jp z,load_error
    ld c,0dh
    call 5
    jr open_again
opened:
    ld hl,(input+18)
    ld a,h
    or l
    jp nz,load_error
    ld hl,(input+16)
    ld a,h
    or l
    jp z,load_error
    ld de,7f00h          ; 0100h + size must not cross the LOG buffer
    or a
    sbc hl,de
    jp nc,load_error
    ld de,100h
    ld c,1ah
    call 5
    ld de,input
    ld hl,(input+16)
    call byte_records
    ld c,27h
    call 5
    or a
    jp nz,load_error
    ld de,input
    ld c,10h
    call 5
    or a
    jp nz,load_error
    call reserve
    jp nz,finish
    ld hl,header
    ld de,log
    ld bc,8
    ldir
    ld a,(program)
    ld (log+8),a
    ld a,1
    ld (log+9),a
    ld hl,0
    ld (stop),hl
    ld (stop+2),hl
    ld (stop+4),hl
    xor a
    ld (term_via),a
    ld a,2
    ld (snapshot),a
    call capture
    ld hl,text_start
    ld (end_text),hl
    ; M203: the identification heads the transcript (screen and ZDnn.LOG).
    ld a,1
    ld (emit_log),a
    call show_ident
    xor a
    ld (emit_log),a
    ld hl,(1)
    ld (old_warm+1),hl
    ld hl,(6)
    ld (os+1),hl
    ld hl,terminated
    ld (1),hl
    ld a,0c3h
    ld (stack),a
    ld hl,dispatch
    ld (stack+1),hl
    ld hl,stack
    ld (6),hl
    ; A plain RET uses a separate launch stack. Stock ZEX switches to
    ; the stack under the BDOS trampoline and terminates via JP 0.
    ld sp,0a800h
    call 100h
    ld a,2
    ld (term_via),a
    jp terminated

match:
    ld de,5dh
    ld b,11
match_next:
    ld a,(de)
    cp (hl)
    ret nz
    inc de
    inc hl
    djnz match_next
    ret

; Stock programs use only 2, 9 and 0. Capture the call's output first,
; then check for abort. Never poll during instruction tests or disk I/O.
dispatch:
    ld a,c
    or a
    jr nz,dispatch_call
    inc a
    ld (term_via),a
    jp terminated
dispatch_call:
    xor a
    ld (done),a
    ld a,c
    cp 2
    jr z,one
    cp 9
    jp nz,stop_bdos
    ; Preflight the entire string so a full buffer cannot leave part of
    ; an unprinted string in the saved console transcript.
    ld hl,(end_text)
    push hl
    push de
string_check:
    ld a,(de)
    cp '$'
    jr z,string_ready
    call text_room
    jp nc,stop_full
    inc hl
    inc de
    jr string_check
string_ready:
    pop de
    push de
string:
    ld a,(de)
    cp '$'
    jr z,show_string
    call append
    inc de
    jr string
show_string:
    pop de
    call os
    pop hl
    push af
    ; Only an exact BDOS 9 call which returned without BREAK can arm
    ; completion. Compare the captured call, not untrusted return registers.
    ld de,text_start
    or a
    sbc hl,de
    add hl,de
    jr z,marker_length
    dec hl
    ld a,(hl)
    inc hl
    cp 10
    jr nz,marker_done
marker_length:
    ld de,marker_end-marker
    add hl,de
    ld bc,(end_text)
    or a
    sbc hl,bc
    jr nz,marker_done
    ; HL is zero: recover the start from the end and marker length.
    add hl,bc
    sbc hl,de
    ld de,marker
    ld b,marker_end-marker
marker_next:
    ld a,(de)
    cp (hl)
    jr nz,marker_done
    inc hl
    inc de
    djnz marker_next
    ld a,1
    ld (done),a
marker_done:
    pop af
    jr poll_key
one:
    ld a,e
    call append
    call os
poll_key:
    push af
    ld de,00ffh
    ld c,6
    call os
    or a
    jr z,key_checked
    ld (key_code),a
    ld a,(done)
    or a
    jr z,stop_key
    ld (late_stop),a
key_checked:
    pop af
    ret
terminated:
    ld a,(done)
    or a
    jr nz,complete
    ; M203: keep how the child ended, its SP and the word there.
    ex (sp),hl
    ld (stop+4),hl
    ex (sp),hl
    ld (stop+2),sp
    ld a,(term_via)
    ld (stop+1),a
    ld a,'T'
    jr stop_kind
stop_bdos:
    ex (sp),hl
    ld (stop+4),hl
    ex (sp),hl
    ld (stop+2),sp
    ld (stop+1),a
    ld a,'B'
    jr stop_kind
stop_full:
    ld a,'F'
    jr stop_kind
stop_key:
    ld a,(key_code)
    ld (stop+1),a
    ld a,'K'
stop_kind:
    ld (stop),a
abort:
    ld a,2
    ld (log+9),a
complete:
    ld sp,stack
    ld hl,(os+1)
    ld (6),hl
    ld hl,(old_warm+1)
    ld (1),hl
    ld hl,(end_text)
    ld de,log+8
    or a
    sbc hl,de
    ld (log+6),hl
    ld de,8
    add hl,de
    ld b,h
    ld c,l
    ld hl,log
    call crc
    ld (hl),e
    inc hl
    ld (hl),d
    ld hl,(log+6)
    ld de,text_prefix_size
    or a
    sbc hl,de
    ld b,h
    ld c,l
    ld hl,text_start
    ld de,text_fcb
    call write_close
    jr nz,close_failed_text
    ld hl,(log+6)
    ld de,10
    add hl,de
    ld b,h
    ld c,l
    ld hl,log
    ld de,rec_fcb
    call write_close
    jr nz,save_error
    ; CLOSE commits the directory entry; explicitly flush cached FAT
    ; sectors before reporting success or starting the next child.
    call flush
    ld hl,(digits)
    ld a,(written)
    or a
    jr nz,second_pair
    ld (first_digits),hl
    jr count_pair
second_pair:
    ld (second_digits),hl
count_pair:
    inc a
    ld (written),a
    ld a,(log+9)
    dec a
    jp nz,finish
    ld a,(both)
    or a
    jp z,finish
    ld a,(late_stop)
    or a
    jp nz,finish
    xor a
    ld (both),a
    ld a,2
    ld (program),a
    jp start_run
close_failed_text:
    ld de,rec_fcb
    call close_file
save_error:
    ld de,rec_fcb
    call remove
    ld de,text_fcb
    call remove
    call flush
    ld de,save_msg
    jp exit
append:
    ld hl,(end_text)
    push af
    call text_room
    jp nc,stop_full
    pop af
    ld (hl),a
    inc hl
    ld (end_text),hl
    ret

; Carry iff HL can accept another text byte without touching the CRC.
text_room:
    ld a,h
limit_high_compare:
    cp limit_hi
    ret nz
    ld a,l
limit_low_compare:
    cp limit_lo
    ret
automatic:
    include "waitboot.asm"
    call capture
    call show_ident
    ld de,menu_msg
    call print
    ld hl,600
menu_period:
    push hl
    ld de,00ffh
    ld c,6
    call 5
    pop hl
    or a
    jr nz,menu_key
    ld b,0
    call retrace
    jr nz,default_run
    ld b,20h
    call retrace
    jr nz,default_run
    dec hl
    ld a,h
    or l
    jr nz,menu_period
default_run:
    ld a,1
    ld (both),a
    jr menu_select
menu_key:
    cp '1'
    jr z,menu_one
    cp '2'
    jr z,menu_two
    and 0dfh
    cp 'A'
    jr z,default_run
    jp 0
menu_one:
    ld a,1
    jr menu_select
menu_two:
    ld a,2
menu_select:
    ld (program),a
    jp start_run

; Wait for a particular bit-5 phase; timeout after 65536 reads.
retrace:
    ld de,0
phase:
    in a,(40h)
    and 20h
    cp b
    ret z
    dec de
    ld a,d
    or e
    jr nz,phase
    inc a
    ret

; This single-task OS cannot allocate concurrently. Check capacity for
; both maximum-length files (18 1 KiB clusters), then claim both root
; slots before launching. SEARCH sees an existing half-pair as occupied.
reserve:
    ld e,0
    ld c,1bh
    call 5
    cp 2
    jr nz,no_space
    ld a,b
    cp 2
    jr nz,no_space
    ld a,c
    or a
    jr nz,no_space
    ld de,18
    or a
    sbc hl,de
    jr c,no_space
    ld de,log
    ld c,1ah
    call 5
    ld hl,'0'+256*'0'
    ld (digits),hl
find_number:
    ld hl,(digits)
    ld (rec_fcb+3),hl
    ld (text_fcb+3),hl
    ld de,rec_fcb
    call search
    jr nz,next_number
    ld de,text_fcb
    call search
    jr z,claim
next_number:
    ld hl,(digits)
    inc h
    ld a,h
    cp '9'+1
    jr c,try_number
    ld h,'0'
    inc l
    ld a,l
    cp '9'+1
    jr nc,no_number
try_number:
    ld (digits),hl
    jr find_number
claim:
    ld de,text_fcb
    call create
    jr nz,no_space
    ld de,rec_fcb
    call create
    ret z
    ld de,text_fcb
    call close_file
    ld de,text_fcb
    call remove
    call flush
no_space:
    ld de,space_msg
    jr reserve_error
no_number:
    ld de,number_msg
reserve_error:
    call print
    ld a,1
    or a
    ret
search:
    ld c,11h
    call 5
    cp 0ffh
    ret
create:
    ld c,16h
    call 5
    or a
    ret
remove:
    ld c,13h
    jp 5
flush:
    ld bc,005fh
    ld d,0
    jp 5
usage:
    ld de,usage_msg
    jr exit
load_error:
    ld de,load_msg
exit:
    call print
finish:
    ld a,(written)
    or a
    jp z,0
    ld de,saved
    call print
    ld hl,(first_digits)
    call pair_names
    ld a,(written)
    cp 2
    jr nz,newline
    ld de,separator
    call print
    ld hl,(second_digits)
    call pair_names
newline:
    ld a,(late_stop)
    or a
    jr z,summary_end
    ld a,(both)
    or a
    jr z,summary_end
    ld de,stopped_msg
    call print
summary_end:
    ld a,(stop)
    or a
    jr z,stop_shown
    ld (stop_msg_kind),a
    ld de,stop_msg_code
    ld a,(stop+1)
    call hex_byte
    ld de,stop_msg_sp
    ld a,(stop+3)
    call hex_byte
    ld a,(stop+2)
    call hex_byte
    ld de,stop_msg_top
    ld a,(stop+5)
    call hex_byte
    ld a,(stop+4)
    call hex_byte
    ld de,stop_msg
    call print
stop_shown:
    ld de,eol
    call print
    jp 0
pair_names:
    ld (pair_rec),hl
    ld (pair_log),hl
    ld de,pair_msg
print:
    ld c,9
    jp 5
os: jp 0
old_warm: jp 0
    include "files.asm"
    include "snapshot.asm"
header: db 'ZD80',8,2,0,0
marker: db 'Tests complete',13,10
marker_end:
emit_log: db 0
done: db 0
late_stop: db 0
key_code: db 0
term_via: db 0
program: db 0
both: db 0
written: db 0
digits: dw 0
first_digits: dw 0
second_digits: dw 0
end_text: dw 0
snapshot: equ log+10
all_name: db 'ZEXALL     '
doc_name: db 'ZEXDOC     '
fcb_templates:
    db 0,'        COM'
    defs 25,0
    db 0,'ZD00    LOG'
    defs 25,0
    db 0,'ZD00    REC'
    defs 25,0
open_tries: db 0
input: defs 37,0
text_fcb: defs 37,0
rec_fcb: defs 37,0
usage_msg: db 'Usage: ZDRUN ZEXALL or ZDRUN ZEXDOC',13,10,'$'
load_msg: db 'ZDRUN: cannot load program (file or TPA size)',13,10,'$'
space_msg: db 'ZDRUN: no disk space for result pair',13,10,'$'
number_msg: db 'ZDRUN: no free result number (00-99)',13,10,'$'
save_msg: db 13,10,'ZDRUN: result write failed',13,10,'$'
menu_msg: db 'A/default: both; 1: ZEXALL; 2: ZEXDOC; other: prompt (~10 s)',13,10,'$'
saved: db 13,10,'Saved: $'
separator: db '; $'
stopped_msg: db ' (key: second program not started)$'
pair_msg: db 'ZD'
pair_rec: db '00.REC ZD'
pair_log: db '00.LOG$'
eol: db 13,10,'$'
; M203: K key (code), B other BDOS call (function), T child ended before
; the completion line (0 JP 0, 1 BDOS 0, 2 RET), F transcript full.
stop_msg: db 13,10,'Stop: '
stop_msg_kind: db 'K '
stop_msg_code: db '00  SP '
stop_msg_sp: db '0000  (SP) '
stop_msg_top: db '0000$'
