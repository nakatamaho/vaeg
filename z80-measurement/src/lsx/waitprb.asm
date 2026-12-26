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

    org 100h
rec: equ 0a800h
log: equ 6100h
fcb: equ 0a100h
buf: equ 0a400h
machine: equ rec+43
mode: equ rec+44
speed: equ rec+45
book: equ rec+20
ident: equ rec+60
counts: equ 8f00h
    ; Never RET to the old loader (which lies inside REC).
    ld sp,7ff0h
    ld hl,(6)
    ld de,0c906h
    or a
    sbc hl,de
    jp c,0
    ld hl,rec
    ld bc,1800h
    call zero
    ld hl,header
    ld de,rec
    ld bc,56
    ldir
    ld hl,plan_id
    ld de,rec+112
    ld bc,16
    ldir
if r1
    call reserve
    jp nz,save_error
    jr selected
else
    ld de,choose
    call print
    call key
    sub '0'
    cp 1
    jp c,0
    cp 5
    jp nc,0
    ld (machine),a
    cp 3
    jr nc,selected
endif
read_setting:
    ld de,setting
if r1
    ld a,(machine)
    cp 2
    jr nz,prompt
    ld de,dip_setting
prompt:
endif
    call print
    call key
    sub '0'
    cp 2
    jp nc,0
    inc a
    ld hl,rec+46
    ld b,a
    ld a,(machine)
    cp 2
    jr nz,mw
    inc hl
if r1
    ld a,7
else
    ld a,88
endif
    ld (rec+22),a
mw:
    ld (hl),b
    inc hl
    inc hl
    ld (hl),1
if r1
    ret
endif
selected:
    ; Untrusted date is an identifier component only, not a time base.
    ld c,2ah
    call 5
    ld (rec+32),hl
    ld (rec+34),de
    ld c,2ch
    call 5
    ld (rec+36),hl
    ld (rec+38),de
    ld hl,rec+32
    ld de,rec+8
    ld bc,8
    ldir
    ld hl,mapper
    ld de,8400h
    ld bc,map_end-mapper
    ldir
    include "flags.asm"
    ld (ident),a
    in a,(30h)
    ld (ident+1),a
    in a,(31h)
    ld (ident+2),a
    in a,(40h)
    ld (ident+4),a
    in a,(6eh)
    ld (ident+5),a
if r1
    ; No machine or disk hint enters the mapper. Only VA banks before BASIC identification.
    ld a,(ident)
    and 28h
    ld b,3
    jr z,capture_family
    cp 28h
    jp nz,ident_error
    dec b
capture_family:
    di
    ld sp,97f0h
    call 8400h
    ld sp,7ff0h
    ei
    ld hl,basic_reason
    ld (reason),hl
    ld hl,(ident+6)
    ld de,2e31h
    or a
    sbc hl,de
    jp nz,ident_error
    ld hl,(ident+8)
    ld a,h
    cp 13
    jp nz,ident_error
    ld a,(ident)
    and 28h
    jr z,detect_va
    ld a,l
    cp '3'
    ld a,2
    jr z,detected
    ld a,l
    cp '9'
    jp nz,ident_error
    in a,(32h)
    ld (ident+3),a
    ld a,1
    jr detected
detect_va:
    ld a,l
    cp '9'
    jp nz,ident_error
    ld hl,bank_reason
    ld (reason),hl
    ld a,(ident+10)
    cp 29h
    ld a,3
    jr z,detected
    ld a,(ident+10)
    cp 19h
    jp nz,ident_error
    ld a,4
detected:
    ld (machine),a
    call capture_extension
    nop                   ; keep downstream timed entry points fixed
    nop
    ld hl,mode_reason
    ld (reason),hl
endif
    ld hl,37h
    ld (rec+56),hl
    ld a,(ident+2)
    and 0c0h
    ld b,3
    cp 80h
    jr c,mode_ok
    ld b,1
    jr z,mode_ok
    inc b
mode_ok:
    ld a,b
    ld (mode),a
    ld a,(ident+5)
    rlca
    and 1
    xor 1
    ld (speed),a
    ld a,(ident)
    and 28h
    ld b,a
    ld a,(machine)
    cp 3
    jr nc,va
if r1
    ld a,(ident+1)
    and 1
    jp z,conflict
endif
    ld a,b
    cp 28h
    jp nz,conflict
    ld a,(machine)
    cp 2
    jr nz,ma
    ld a,(mode)
    cp 3
    jp z,conflict
    ld a,1
    ld (mode),a
    xor a
    ld (speed),a
if r1
    ld a,1
else
    ld a,(rec+47)
endif
    add a,12
    jr cell
ma:
    ld a,(mode)
    dec a
    add a,a
    ld b,a
    ld a,(speed)
    add a,b
    add a,a
    ld b,a
if r1
    ld a,1
else
    ld a,(rec+46)
endif
    add a,b
    jr cell
va:
    ld a,b
    or a
    jp nz,conflict
    ld a,(machine)
    sub 3
    add a,a
    add a,a
    add a,15
    ld b,a
    ld a,(mode)
    cp 3
    jr nz,va_v1
    inc b
    inc b
    jr va_speed
va_v1:
    ld a,1
    ld (mode),a
va_speed:
    ld a,(speed)
    add a,b
cell:
    ld (rec+42),a
if r1
    ld hl,disk_reason
    ld (reason),hl
    ld hl,disk_cells-4
    ld de,4
cell_label:
    add hl,de
    dec a
    jr nz,cell_label
    ld de,rec+80
    ld b,4
check_label:
    ld a,(de)
    cp (hl)
    jp nz,conflict
    inc hl
    inc de
    djnz check_label
    ld de,detect_title
    call panel
    ; Both switch positions share a label. Check the OFF cell first.
    ld a,(machine)
    cp 3
    jr nc,label_ok
    call read_setting          ; B = 1 (OFF) or 2 (ON)
    dec b
    ld a,(rec+42)
    add a,b
    ld (rec+42),a
label_ok:
    call run_status
    ld hl,lsx_reason
    ld (reason),hl
endif
    ld hl,(6)
    ld de,0c906h
    or a
    sbc hl,de
    ld a,0
    jr z,hs
    ld de,0d906h-0c906h
    or a
    sbc hl,de
    jp nz,conflict
    inc a
hs:
    ld (ident+11),a
    ld (rec+50),a
    ld b,a
    ld hl,rec+57
    set 3,(hl)
    ld a,(machine)
    cp 3
    jr nc,va_gate
    ld hl,1
    ld (rec+74),hl
    ld hl,0900h
    ld de,003dh
    ld a,(speed)
    or a
    jr z,nominal
    add hl,hl
    sla e
nominal:
    ld (rec+76),hl
    ld (rec+78),de
    ld a,(machine)
    cp 2
    jr z,slow
    ld a,(mode)
    cp 1
    jr z,slow
    dec b
    jp nz,conflict
    jr map
slow:
    ld a,b
    or a
    jp nz,conflict
    jr map
va_gate:
    ; M203 snapshot sequence only. Do not infer MW from the speed bit.
    dec b
    jp nz,conflict
map:
if 1-r1
    di
    ld sp,97f0h
    call 8400h
    ld sp,7ff0h
    ei
endif
    ld hl,0bcfh
    ld a,(machine)
    cp 2
    jr nz,has32
    res 3,l
has32:
    set 4,l
    set 5,l
    cp 3
    jr c,no_extension
    set 2,h
no_extension:
    ld (rec+56),hl
if 1-r1
    ld a,(machine)
    cp 3
    jr c,version
    ld b,29h
    jr z,check_ext
    ld b,19h
check_ext:
    ld a,(ident+10)
    cp b
    jr nz,conflict
version:
    ; Fixed diagnostic profiles, including the trailing CR. A different
    ; version needs a new profile, not a guess from a printable first byte.
    ld hl,(ident+6)
    ld de,2e31h
    or a
    sbc hl,de
    jp nz,conflict
    ld hl,(ident+8)
    ld de,0d39h
    ld a,(machine)
    cp 2
    jr nz,check_revision
    ld e,33h
check_revision:
    or a
    sbc hl,de
    jp nz,conflict
endif
if r1
    ld hl,changed_reason
    ld (reason),hl
endif
    ; Repeat the switch and clock reads after returning from the mapper.
    ld hl,ident+2
    in a,(31h)
    xor (hl)
    and 0c0h
    jp nz,conflict
if r1
    ld a,(machine)
    cp 2
    jr z,clock_checked
endif
    ld hl,ident+5
    in a,(6eh)
    xor (hl)
    and 80h
    jp nz,conflict
clock_checked:
    di
    ld hl,0
    ld b,0
    call vrtc_phase
    jr c,no_loop
    ld b,20h
    call vrtc_phase
    jr c,no_loop
    ld hl,0
    ld b,0
    call vrtc_phase
    jr c,no_loop
    ld b,20h
    call vrtc_phase
    jr c,no_loop
    ld (ident+12),hl
    ld hl,rec+57
    set 4,(hl)
if r2
    call sample_j
endif
    ei
    jr begin
no_loop:
    ei
if r1
    ld hl,vrtc_reason
    ld (reason),hl
endif
    ld a,1
    jr stop_ident
conflict:
    ld a,3
stop_ident:
    ld (stop_code),a
begin:
    ld hl,guard
    ld (9600h),hl
    ld (8d00h),hl
    ld (7000h),hl
    ld hl,plan
    ld (entry),hl
next_book:
    call reserve
    jp nz,save_error
    ld a,(physical)
    ld (rec+26),a
    call clear_log
    ld hl,rec+128
    ld bc,1800h-128
    call zero
    ld hl,rec+512
    ld (cursor),hl
    ld hl,0
    ld (rec+28),hl
    ld ix,rec+128
    xor a
    ld (rec+27),a
if r1
    ld a,(stop_code)
    or a
    jp nz,ident_error
    ld a,(machine)
    cp 2
    jr z,ordinary
    ld a,(book)
    cp 1
    jr nz,ordinary
    ld (ix+0),129
    ld (ix+63),2
    call group_start
    call clock_qa
    call group_end
    jp seal
else
    ld a,(book)
    cp 3
    jr nc,ordinary
    cp 2
    jr z,irq
    ld b,4
    ld c,128
    ld a,(machine)
    cp 2
    jr nz,clock_group
    ld b,2
    ld c,132
clock_group:
    ld (ix+0),c
    ld a,c
    sub 127
    ld (ix+63),a
    ld a,(stop_code)
    or a
    jr nz,clock_reason
    ld a,10
clock_reason:
    ld (ix+11),a
    push bc
    call group_start
    include "clock_qa.asm"
    call group_end
    pop bc
    inc c
    djnz clock_group
    include "qa_end.asm"
    jp seal
irq:
    ld a,(machine)
    cp 2
    ld a,136
    jr nz,irq_id
    inc a
irq_id:
    ld (ix+0),a
    ld (ix+1),2
    ld (ix+11),12
    call group_start
    call group_end
    jp seal
endif
ordinary:
    ld hl,(entry)
    push ix
    pop de
    ld bc,8
    ldir
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld (source),de
    inc hl
    ld a,(hl)
    ld (length),a
    inc hl
    ld a,(hl)
    ld (ix+11),a
    inc hl
    ld (entry),hl
    call group_start
if r1
if 1-r2
    ; TR/TW have a zero placeholder. Use only the pinned LSX screen.
    ld a,(ix+7)
    or a
    jr nz,not_text
    ld a,(machine)
    cp 2
    ld (ix+11),15
    jr z,skip_row
    ld a,(rec+50)        ; detected HS, never reached on mkII
    inc a
    ld (ix+60),a         ; TR/TW backing: 1 main, 2 high-speed
    ld hl,0f3c8h
    ld (ix+6),l
    ld (ix+7),h
not_text:
    ld a,(ix+2)
    or a
    jr z,row_ready
    ld (ix+11),9
    ld a,(ident+3)
    and 40h
    jr nz,skip_row
    in a,(5ch)
    and 7
    jr nz,skip_row
row_ready:
endif
endif
    ld a,(length)
    or a
    jr z,skip_row
    ; Raw diagnostic only. No display or time-base qualification implied.
    ld (ix+11),10
    ld hl,(source)
    ld e,(ix+4)
    ld d,(ix+5)
    ld c,a
    ld b,0
    ldir
    call series
skip_row:
    call group_end
    ld hl,(entry)
if r1
    ld de,plan+r1_size
else
    ld de,plan+1188
endif
    or a
    sbc hl,de
    jr z,seal
    ld a,(rec+27)
    cp 6
if r1
    jp c,ordinary
else
    jr c,ordinary
endif
seal:
    ld hl,(cursor)
    ld de,rec
    or a
    sbc hl,de
    ld (rec+6),hl
    call summary
    ld hl,log
    ld bc,1024
    call crc
    ld (rec+30),de
    ld hl,rec
    ld bc,6142
    call crc
    ld (rec+6142),de
persist_book:
    call save_pair
    jr z,persisted
    ld a,(resend_ok)
    or a
    jp z,save_error
    ld a,(retries)
    or a
    jp z,save_error
    dec a
    ld (retries),a
    ld bc,5fh
    ld d,0
    call 5
    or a
    jp nz,save_error
    ld hl,(rec_name+3)
    ld (old_slot),hl
    ld de,retry_msg
    call print
    call key
    cp 'R'
    jp nz,save_error
    ld hl,physical
    inc (hl)
    call reserve
    jp nz,save_error
    ; Only the FCB names change. Do not reseal the log or the REC.
    jr persist_book
persisted:
    ld hl,physical
    inc (hl)
    call show
    ld a,(stop_code)
    or a
    jr nz,finish
    ld hl,book
    ld a,(hl)
if r1
    ld b,a
    ld a,(rec+22)
    cp b
else
    cp 19
endif
    jr z,finish
    inc (hl)
    jp next_book
finish:
if r1
    ld de,done_title
    call panel
    ld de,saved_range
    call print
    jr show_stop
else
    ld de,final_msg
    call print
    call key
    jp 0
endif
if r1
ident_error:
    ld de,ident_title
    call panel
    ld de,(reason)
    call print
    jp show_stop
endif
save_error:
if r1
    ld de,save_title
    call panel
endif
    ld de,failed
    call print
show_stop:
    ; Never fall back to the prompt with the only copy still in RAM.
    di
    halt
if r1
    jr show_stop           ; Preserve the terminal panel even after a wake-up.
else
    jr save_error
endif

group_start:
    ld hl,(cursor)
    ld de,rec
    or a
    sbc hl,de
    ld (ix+12),l
    ld (ix+13),h
    ld (ix+8),0f0h
    ld (ix+9),97h
    xor a
    ld (valid),a
    ld hl,values
    ld bc,10
    jp zero
group_end:
    ld hl,rec+27
    inc (hl)
    call log_group
    ld de,64
    add ix,de
    ret

series:
    ld a,1
    ld (batch),a
retry_set:
    xor a
    ld (attempt),a
    ld (valid),a
trial:
    ld hl,attempt
    inc (hl)
    ld iy,(cursor)
    ld (iy+0),1
    ld a,(rec+27)
    ld (iy+1),a
    ld a,(ix+3)
    ld (iy+2),a
    ld a,(batch)
    ld (iy+3),a
    ld a,(attempt)
    ld (iy+4),a
    inc (ix+14)
    ld a,(ix+14)
    ld (iy+14),a
    ld hl,(rec+28)
    inc hl
    ld (rec+28),hl
    ld hl,(cursor)
    ld de,48
    add hl,de
    ld (cursor),hl
    di
    ld (old_sp),sp
    ld sp,97f0h
    ld hl,counts
    ld bc,6
    call zero
if r1
    ld a,(ix+2)
    or a
if r2
    jr z,map_ready
    call blank
    jp z,timeout_before_sample
    ld a,0e0h
    out (68h),a
else
    jr z,main_map
    xor a
    out (5ch),a
    in a,(5ch)
    and 7
    cp 1
    jp nz,map_failed
main_map:
    ; LD88 returns from BDOS with main RAM mapped. Switch only under
    ; DI, before touching the displayed byte and before synchronization.
    ld a,(ix+60)
    cp 2
    jr nz,map_ready
    in a,(32h)
    ld (ix+61),a
    and 0efh
    out (32h),a
endif
map_ready:
endif
    ld l,(ix+6)
    ld h,(ix+7)
    ld a,(hl)
    ld (saved),a
    ld (hl),55h
    ld a,(6001h)
    ld (saved+1),a
    ld a,55h
    ld (6001h),a
    ; Establish opposite phase first, then a complete B loop to the edge.
    ld b,0
    ld a,(ix+3)
    cp 3
    jr nz,sync
    ld b,20h
sync:
    ld de,0
sync_loop:
    inc de
    ld a,d
    or e
    jp z,timeout
    in a,(40h)
    and 20h
    cp b
    jr nz,sync_loop
    ld de,0
    ld bc,0
    ld a,(ix+4)
    ld (jump+1),a
    ld a,(ix+5)
    ld (jump+2),a
jump:
    jp 9000h
timeout:
    ld (iy+6),1
    jr restore_sample
sample_end:
    ld (iy+13),a
    ld b,20h
    ld a,(ix+3)
    cp 3
    jr nz,begin_phase
    ld b,0
begin_phase:
    ld (iy+12),b
    cp 2
    ld a,20h
    jr nz,end_phase
    xor a
end_phase:
    cp (iy+13)
    jr z,restore_sample
    ld (iy+6),2
restore_sample:
    ld l,(ix+6)
    ld h,(ix+7)
    ld a,(saved)
    ld (hl),a
    cp (hl)
if r1
    ; Also restore on timeout or failed byte verification, before EI.
    push af
    ld a,(ix+60)
    cp 2
    jr nz,text_restored
    ld a,(ix+61)
    out (32h),a
text_restored:
    pop af
endif
if r2
    ; Defer both verify failures until both bytes and DMA are restored.
    push af
else
    jp nz,fatal
endif
    ld a,(saved+1)
    ld (6001h),a
    ld hl,6001h
    cp (hl)
if r2
    push af
else
    jp nz,fatal
endif
if r1
    ld a,(ix+2)
    or a
    jr z,restored
if r2
    ; Restart channel 2 at the pinned LSX screen origin during blank.
    call blank
    jr nz,dma_resume
    ld (iy+6),1
dma_resume:
    ; Last pre-restart status and number of actual resumes in this group.
    in a,(51h)
    ld (ix+16),a
    inc (ix+17)
    ld a,0a0h
    out (68h),a
    ld a,0c8h
    out (64h),a
    ld a,0f3h
    out (64h),a
    call restart_display
    nop                     ; keep J entry points at their original addresses
else
    xor a
    out (5fh),a
    in a,(5ch)
    and 7
    jp nz,fatal
endif
restored:
if r2
    pop af
    jp nz,fatal
    pop af
    jp nz,fatal
endif
check_guard:
endif
    ld hl,(9600h)
    ld de,guard
    or a
    sbc hl,de
    jp nz,fatal
    ld hl,(7000h)
    or a
    sbc hl,de
    jp nz,fatal
    ld sp,(old_sp)
    ei
    ld hl,(counts)
    ld (iy+20),l
    ld (iy+21),h
    ld a,h
    or l
    jr z,failed_trial
    ld (iy+8),2
    ld bc,0
    ld hl,(counts+2)
    ld a,h
    or l
    jr z,no_v
    ld (iy+24),l
    ld (iy+25),h
    ld (iy+28),1
    ld (iy+32),l
    ld (iy+33),h
    ld (iy+8),30
    dec hl
    ld b,h
    ld c,l
no_v:
    ld hl,(counts+4)
    ld a,h
    or l
    jr z,no_d
    ld (iy+36),l
    ld (iy+37),h
    ld (iy+40),1
    ld (iy+44),l
    ld (iy+45),h
    ld a,(iy+8)
    or 0e0h
    ld (iy+8),a
    dec hl
no_d:
    ld a,(iy+6)
    or a
    jr nz,failed_trial
    set 0,(iy+8)
    ld a,(ix+3)
    cp 1
    jr nz,total
    ld (iy+16),1
total:
    add hl,bc
    jr c,overflow
    ld a,h
    or l
    jr z,short
    ld (iy+5),1
    call insert
    ld a,(valid)
    cp 5
    jr z,spread
failed_trial:
    ld a,(attempt)
    cp 7
    jp c,trial
    ld (ix+11),14
    ret
overflow:
    ld (iy+6),5
    ld (ix+11),5
    ret
short:
    ld (iy+6),8
    ld (ix+11),8
    ret
spread:
    ld hl,(values+8)
    ld de,(values)
    or a
    sbc hl,de
    ex de,hl
    ld hl,0
    ld b,20
scale:
    add hl,de
    jr c,wide
    djnz scale
    ld de,(values+4)
    or a
    sbc hl,de
    ret c
    ret z
wide:
    ld a,(batch)
    cp 2
    jr z,short_set
    inc a
    ld (batch),a
if r1
    ld a,(iy+0)
    cp 2
    jp z,qa_set
endif
    jp retry_set
short_set:
    ld (ix+11),8
    ret
insert:
    ex de,hl
    ld hl,valid
    ld b,(hl)
    inc (hl)
    ld hl,values
    inc b
    jr insert_next
insert_loop:
    inc hl
    ld a,d
    cp (hl)
    dec hl
    jr c,swap
    jr nz,advance
    ld a,e
    cp (hl)
    jr nc,advance
swap:
    ld a,(hl)
    ld (hl),e
    ld e,a
    inc hl
    ld a,(hl)
    ld (hl),d
    ld d,a
    dec hl
advance:
    inc hl
    inc hl
insert_next:
    djnz insert_loop
    ld (hl),e
    inc hl
    ld (hl),d
    ret
if r2
; Time the normal display independently of the CPU throughput rows.
; Both pinned LSX INITs select IM2. Leave IM unchanged; use a private
; vector page and snapshot both adjacent work bytes under DI.
sample_j:
    ld (old_sp),sp
    ld sp,97f0h
    ld a,i
    ld (old_i),a
    ld a,(rec+50)
    or a
    ld hl,(0e4b7h)
    jr z,j_save
    ld hl,(0eeb7h)
j_save:
    ld (old_masks),hl
    xor a
    out (0e6h),a
    ld hl,j_other
    ld de,8800h
    ld b,8
j_vectors:
    ld a,l
    ld (de),a
    inc de
    ld a,h
    ld (de),a
    inc de
    djnz j_vectors
    ld hl,j_tick
    ld (8804h),hl
    ld a,88h
    ld i,a
    ld a,1
    out (0e6h),a
    ld a,3
    out (0e4h),a
    ei
    ld ix,rec+86
    ld c,5
    call j_edge
    jr c,j_timeout
j_batch:
    di
    ld hl,0
    ld (j_total),hl
    ld (j_high),hl
    xor a
    ld (j_bins),a
    ld b,20h
    ei
    ld d,128
j_frame:
    call j_edge
    jr c,j_timeout
    dec d
    jr nz,j_frame
    di
    ld hl,(j_total)
    ld (ix+0),l
    ld (ix+1),h
    ld hl,(j_high)
    ld (ix+2),l
    ld (ix+3),h
    ld a,(j_bins)
    ld hl,rec+111
    ld b,0
    or a
    sbc hl,bc
    ld (hl),a
    ld de,4
    add ix,de
    dec c
    jr nz,j_batch
    jr j_restore
j_timeout:
    di
    ld a,1
    ld (rec+85),a
j_restore:
    xor a
    out (0e6h),a
    ld a,(old_i)
    ld i,a
    ld hl,(old_masks)
    ld a,l
    out (0e4h),a
    ld a,h
    out (0e6h),a
    ld sp,(old_sp)
    ret
j_edge:
    ld hl,0
    ld b,20h
    call vrtc_phase
    ret c
    ld hl,0              ; poll index within High until the falling edge
    ld b,0
    jp vrtc_phase
j_tick:
    push af
    in a,(40h)
    and 20h
    push hl
    jr z,j_low
    ; Only bin samples inside the falling-edge poll. Interrupts near
    ; either boundary still count towards H even if not binned.
    ld a,b
    or a
    jr nz,j_count_high
    push bc
    ld a,(speed)
    or a
    jr z,j_bin
    srl h
    rr l
j_bin:
    ld a,h
    or a
    jr nz,j_last
    ld a,l
    cp 128
    jr nc,j_last
    rrca
    rrca
    rrca
    rrca
    and 7
    ld b,a
    inc b
    ld a,80h
j_bit:
    rlca
    djnz j_bit
    jr j_mark
j_last:
    ld a,80h
j_mark:
    ld hl,j_bins
    or (hl)
    ld (hl),a
    pop bc
j_count_high:
    ld hl,(j_high)
    inc hl
    ld (j_high),hl
j_low:
    ld hl,(j_total)
    inc hl
    ld (j_total),hl
    pop hl
    jr j_ack
j_other:
    push af
    ld a,2
    ld (rec+85),a
j_ack:
    ld a,3
    out (0e4h),a
    pop af
    ei
    reti
old_i: db 0
old_masks: dw 0
j_bins: db 0
j_total: dw 0
j_high: dw 0

blank:
    ld de,0
blank_poll:
    in a,(40h)
    and 20h
    ret nz
    dec de
    ld a,d
    or e
    jr nz,blank_poll
    ret
timeout_before_sample:
    ld (iy+6),1
    jp check_guard
endif
if r1
map_failed:
    xor a
    out (5fh),a
endif
fatal:
    ld sp,8ef0h
    di
    halt
    jr fatal

zero:
    xor a
    ld (hl),a
    ld d,h
    ld e,l
    inc de
    dec bc
    ldir
    ret
print:
    ld c,9
    jp 5
key:
    ld c,1
    jp 5
    include "phase.asm"
if r2
restart_display:
    ; Finish channel 2 setup, then follow the LSX 88INIT mask/enable/start
    ; sequence. Keep the running CRTC timing and attribute parameters.
    ld a,0b7h
    out (65h),a
    ld a,08bh
    out (65h),a
    ld a,43h
    out (51h),a
    ld a,0e4h
    out (68h),a
    ld a,20h
    out (51h),a
    ret
endif
    include "files.asm"
    include "waitio.asm"
if r1
capture_extension:
    cp 2
    jr z,auto_done
    ld a,(ident+2)
    rlca
    jr c,auto_done
    di
    ld (old_sp),sp
    ld sp,97f0h
    call 8402h
    ld sp,(old_sp)
    ei
auto_done:
    ld a,1
    ld (rec+84),a
    ret
endif
mapper:
    include "waitmap.bin"
map_end:
header: db 'WPRB',1,0
    dw 512
    defs 8,0
    db 'WP#0'
if r1
    dw 1,8,1
else
    dw 1,94,1
endif
    defs 14,0
    db 0,1,0,0,0,0,0,0,0,0,0,0,0,1,1,1
if r1
disk_cells:
    include "disk_cells.bin"
setting: db 13,10,'MANUAL MW      0 OFF  1 ON ? $'
dip_setting: db 13,10,'MANUAL MW (mkII SW1-7)  0 OFF  1 ON ? $'
else
choose: db 13,10,'WAITPRB 1 DIAGNOSTIC ONLY - NOT FOR HARDWARE',13,10,'1 MA  2 mkII  3 VA  4 VA2 ? $'
setting: db 13,10,'MANUAL MW (mkII SW1-7)  0 OFF  1 ON ? $'
endif
retry_msg: db 13,10,'SAVE_ERROR WP'
old_slot: db '00 - NOTE SLOT, KEEP SAME DISK. R: RESEND $'
if r1
failed: db 13,10,'MEDIA CHECK OR WRITE/VERIFY FAILED - STOPPED; KEEP RAM AND DISK$'
else
failed: db 13,10,'SAVE_ERROR - STOPPED; KEEP RAM AND BOTH FILES',13,10,'$'
final_msg: db 'INCOMPLETE - ALL GROUPS BLOCKED. Key: prompt',13,10,'$'
endif
plan_id: db 'WAITPRB1-DIAG-02'
guard: equ 0a55ah
entry: dw 0
cursor: dw 0
source: dw 0
length: db 0
stop_code: db 0
batch: db 0
attempt: db 0
valid: db 0
values: defs 10,0
old_sp: dw 0
saved: dw 0
plan:
    include "plan.bin"
