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

cpu 186
org 100h
%include "layout.asm"

start:
    cld
    mov ax,[0002h]          ; PSP segment immediately past the allocation
    mov dx,cs
    sub ax,dx
    mov bx,(stack_top-$$+100h+15)/16
    cmp ax,bx
    jb no_memory
    mov sp,stack_top
    mov ah,4ah
    int 21h
    jc no_memory
    mov bx,0800h
    mov ah,48h
    int 21h
    jc no_memory
    mov [zseg],ax
    mov dx,ignore_break
    mov ax,2523h
    int 21h
    mov dx,fail_critical
    mov ax,2524h
    int 21h
    call guard_md

    push ds
    pop es
    call read_setup
    mov ax,0f000h
    mov es,ax
    mov ax,[es:0fffeh]
    mov [ident+9],ax
    mov dx,unknown
    cmp ax,0ffffh
    jne .va2
    mov dx,va
.va2:
    cmp ax,0fffeh
    jne .va91
    mov dx,va2
.va91:
    cmp ax,0fffdh
    jne .named
    mov dx,va91
.named:
    push dx
    mov dx,title
    call puts
    pop dx
    call puts
    mov ax,[ident+9]
    mov di,word_hex
    call hex_word
    mov dx,word_msg
    call puts
    ; M203: the setup menu's V1/V2 and H/S (the PC-8801 clock flag of the
    ; V1/V2 modes) from the memory switch record, for the next V1/V2 boot.
    mov ax,[ident+21]
    mov di,setup_hex
    call hex_word
    mov dx,setup_msg
    call puts
    mov dx,no_setup
    cmp word [ident+24],'KZ'
    jne .setup_shown
    cmp byte [ident+26],'M'
    jne .setup_shown
    mov bl,[ident+21]
    and bx,3
    shl bx,1
    mov dx,[setup_modes+bx]
.setup_shown:
    call puts
    mov dx,guard_msg
    call puts

menu:
    mov dx,choices
    call puts
    mov ah,07h             ; no DOS Ctrl-C check during menu input
    int 21h
    cmp al,'1'
    je do_ident
    cmp al,'2'
    je do_all
    cmp al,'3'
    je do_doc
    or al,20h
    cmp al,'q'
    jne menu
    mov ax,4c00h           ; DOS frees the allocated block
    int 21h
no_memory:
    mov dx,memory_error
    call puts
    mov ax,4c01h
    int 21h

; After a BRKEM session the uPD9002 keeps the mode flag (PSW bit 15)
; writable: a later POPF of a word with bit 15 clear enters compatible
; mode. The MS-DOS 4.0 disk driver for the VA loads such a constant
; before each ROM floppy call (PUSH CS:[w] / POPF / INT 80h), so DOS
; disk I/O stops after the first run. Set bit 15 in those words of the
; block-device drivers; while the flag is protected the bit is ignored.
; The machine stays in this state until reset.
guard_md:
    push es
    xor bp,bp
    mov ah,52h
    int 21h                 ; ES:BX = DOS list of lists
    les bx,[es:bx+22h]      ; first driver after NUL
.device:
    cmp bx,0ffffh
    je .done
    test byte [es:bx+5],80h ; attribute bit 15 set: character device
    jnz .next_device
    xor di,di
.scan:
    cmp word [es:di],0ff2eh ; 2E FF 36 lo hi 9D CD 80
    jne .next
    cmp byte [es:di+2],36h
    jne .next
    cmp word [es:di+5],0cd9dh
    jne .next
    cmp byte [es:di+7],80h
    jne .next
    mov si,[es:di+3]
    test byte [es:si+1],80h
    jnz .next
    or byte [es:si+1],80h
    inc bp
.next:
    inc di
    cmp di,0fff8h
    jb .scan
.next_device:
    les bx,[es:bx]
    jmp .device
.done:
    mov ax,bp
    mov di,guard_hex
    call hex_word
    pop es
    ret

; M203: copy the memory switch record B1FC0h-B1FCAh (setup values and
; the BIOS signature KZM) to ident+16. Backup RAM is at B0000h in system
; memory bank 9 (port 153h SMBC); the bank is restored at once.
read_setup:
    pushf
    cli
    mov dx,153h
    in al,dx
    mov ah,al
    and al,0f0h
    or al,09h
    out dx,al
    push ds
    mov bx,0b1fch
    mov ds,bx
    xor si,si
    mov di,ident+16
    mov cx,11
    rep movsb
    pop ds
    mov al,ah
    out dx,al
    popf
    ret

ignore_break:
    iret
fail_critical:
    mov al,3               ; Fail, never Abort
    iret

do_ident:
    mov byte [selection],0
    call prepare_result
    jc preflight_failure
    call load_compat
    mov bx,Z_PROBE
    call enter_compat
    mov [ident+8],al
    in al,30h
    mov [ident+11],al
    in al,31h
    mov [ident+12],al
    in al,6eh
    mov [ident+13],al
    in al,40h
    mov [ident+14],al
    mov si,ident
    mov cx,27
    call crc16
    mov [si],dx
    xor ax,ax
    mov al,[ident+8]
    mov di,flags_hex
    call hex_word
    mov dx,flags_msg
    call puts
save_ident:
    mov dx,ident_name
    mov si,ident
    mov cx,256
    call save_file
    jc file_failure
    mov dx,ident_done
    call puts
    jmp menu

do_all:
    mov al,1
    mov si,zexall_info
    jmp exercise
do_doc:
    mov al,2
    mov si,zexdoc_info
exercise:
    mov [selection],al
    push si
    call prepare_result
    pop si
    jc preflight_failure
    push si
    call load_compat
    pop si
    call load_program
    jc program_failure
    xor ax,ax
    mov di,log_record
    mov cx,LOG_SIZE/2
    rep stosw
    mov word [log_record],'ZD'
    mov word [log_record+2],'80'
    mov word [log_record+4],0202h
    ; Last selection survives the zero-fill.
    mov al,[selection]
    mov [log_record+8],al
    mov word [log_pos],log_record+10
    mov byte [log_record+9],0
    mov dx,running
    call puts
    mov bx,Z_START
    call enter_compat
    mov cx,[log_pos]
    sub cx,log_record+8
    mov [log_record+6],cx
    add cx,8
    mov si,log_record
    call crc16
    mov [si],dx
save_log:
    mov dx,text_name
    mov si,log_record+10
    mov cx,[log_pos]
    sub cx,si
    call save_file
    jc file_failure
    mov dx,log_name         ; Publish the authoritative record last.
    mov si,log_record
    mov cx,LOG_SIZE
    call save_file
    jc file_failure
    mov dx,aborted
    cmp byte [log_record+9],1
    jne .show
    mov dx,complete
.show:
    call puts
    jmp menu
file_failure:
    mov dx,write_error
    call puts
    mov ah,07h
    int 21h
    or al,20h
    cmp al,'m'
    je menu
    cmp al,'r'
    jne file_failure
    call discard_results
    jc file_failure
    cmp byte [selection],0
    je save_ident
    jmp save_log
preflight_failure:
    mov dx,preflight_error
    call puts
    jmp menu
program_failure:
    mov dx,program_error
    call puts
    jmp menu

; Deleting a missing file need not touch the disk. Probe creation and
; close as well, so a fresh write-protected disk cannot start a long run.
prepare_result:
    call discard_results
    jc .return
    call record_name
    xor cx,cx
    mov ah,3ch
    int 21h
    jc .return
    mov bx,ax
    mov ah,3eh
    int 21h
    jc .return
    call record_name
    jmp delete_file
.return:
    ret
record_name:
    mov dx,ident_name
    cmp byte [selection],0
    je .return
    mov dx,log_name
.return:
    ret
discard_results:
    call record_name
    call delete_file
    jc .return
    cmp byte [selection],0
    je .return
    mov dx,text_name
    jmp delete_file
.return:
    ret
delete_file:
    mov ah,41h
    int 21h
    jnc .return
    cmp ax,2
    je .return             ; CMP cleared carry for file not found.
    stc
.return:
    ret

; SI names the file and its expected length/CRC; ES is the Z80 block.
load_program:
    mov dx,[si]
    mov ax,3d00h
    int 21h
    jc .return
    mov bx,ax
    mov cx,[si+2]
    inc cx                 ; detect trailing bytes, even by just one byte
    mov dx,Z_LOAD
    push ds
    push es
    pop ds
    mov ah,3fh
    int 21h
    pop ds
    pushf
    push ax
    mov ah,3eh
    int 21h
    pop ax
    jc .close_error
    popf
    jc .return
    cmp ax,[si+2]
    jne .bad
    mov cx,ax
    mov ax,[si+4]
    push ds
    push es
    pop ds
    mov si,Z_LOAD
    push ax
    call crc16
    pop ax
    pop ds
    cmp ax,dx
    jne .bad
    push ds
    pop es
.return:
    ret
.close_error:
    popf
.bad:
    stc
    ret

load_compat:
    mov es,[zseg]
    xor di,di
    mov si,compat_image
    mov cx,compat_end-compat_image
    rep movsb
    mov byte [es:Z_STACK],0c3h
    mov word [es:Z_STACK+1],Z_BDOS
    ret

; Native SS:SP remains in the PSP block. The compatible stack is BP and
; the two CALLN/BRKEM frames are on the native stack, not on the Z80 stack.
enter_compat:
    pushf
    cli
    xor ax,ax
    mov es,ax
    mov si,BRK_VECTOR*4
    mov di,old_brk
    call save_vector
    mov si,DOS_VECTOR*4
    mov di,old_call
    call save_vector
    mov ax,[zseg]
    mov [es:BRK_VECTOR*4],bx
    mov [es:BRK_VECTOR*4+2],ax
    mov word [es:DOS_VECTOR*4],native_console
    mov [es:DOS_VECTOR*4+2],cs
    mov dx,18ah
    in al,dx
    mov [master_mask],al
    mov dx,186h
    in al,dx
    mov [slave_mask],al
    call mask_pic
    mov ds,[zseg]
    db 0fh,0ffh,BRK_VECTOR
    cli
    push cs
    pop ds
    push ax
    xor ax,ax
    mov es,ax
    mov si,BRK_VECTOR*4
    mov di,old_brk
    call restore_vector
    mov si,DOS_VECTOR*4
    mov di,old_call
    call restore_vector
    call unmask_pic
    push ds
    pop es
    pop ax
    popf
    ret
save_vector:
    mov ax,[es:si]
    mov [di],ax
    mov ax,[es:si+2]
    mov [di+2],ax
    ret
restore_vector:
    mov ax,[di]
    mov [es:si],ax
    mov ax,[di+2]
    mov [es:si+2],ax
    ret
mask_pic:
    mov al,0ffh
    mov dx,18ah
    out dx,al
    mov dx,186h
    out dx,al
    ret
unmask_pic:
    mov dx,186h
    mov al,[slave_mask]
    out dx,al
    mov dx,18ah
    mov al,[master_mask]
    out dx,al
    ret

native_console:
    cli
    pusha
    push ds
    push es
    push ds
    pop es                 ; Z80 source segment
    push cs
    pop ds
    cld
    cmp cl,0
    je .done
    mov bx,dx
    mov di,[log_pos]
    cmp di,log_record+10
    je .dispatch           ; always retain the first console message
    in al,9
    test al,1              ; STOP (09h bit 0); bit 7 is ESC
    jz .abort
    in al,6
    test al,1              ; or 0 held
    jz .abort
.dispatch:
    cmp cl,2
    jne .string
    mov al,dl
    call .append
    jmp .print
.string:
    cmp cl,9
    jne .abort
.next:
    cmp bx,8000h
    jae .abort
    mov al,[es:bx]
    inc bx
    cmp al,'$'
    je .print
    call .append
    jmp .next
.append:
    cmp di,log_record+LOG_SIZE-2
    jae .full
    mov [di],al
    inc di
    ret
.full:
    pop ax                 ; discard the local return address
    mov byte [log_record+9],2
    jmp .print
.print:
    mov si,[log_pos]
    mov [log_pos],di
    cmp si,di
    je .resume
.show_byte:
    xor dx,dx
    lodsb
    mov dl,al
    xor ah,ah              ; Text BIOS Chput: DH=0, DL=character.
    pusha
    push ds
    push es
    int 83h                ; Both PICs stay masked; no DOS in CALLN.
    cli
    pop es
    pop ds
    popa
    cld
    cmp si,di
    jb .show_byte
.resume:
    cmp byte [log_record+9],0
    je .return
    jmp .leave
.done:
    mov byte [log_record+9],1
    jmp .leave
.abort:
    mov byte [log_record+9],2
.leave:
    ; IRET restores compatible mode and the Z80 flags, but resumes at
    ; RETEM instead of returning into the exerciser. No DOS calls there.
    mov bp,sp
    mov word [bp+20],Z_RETEM ; 16 bytes PUSHA + two segment registers
.return:
    pop es
    pop ds
    popa
    iret

; DS:SI and CX bytes -> DX, CRC-16/CCITT-FALSE; SI ends after the data.
crc16:
    mov dx,0ffffh
.byte:
    lodsb
    xor dh,al
    mov bl,8
.bit:
    shl dx,1
    jnc .next
    xor dx,1021h
.next:
    dec bl
    jnz .bit
    loop .byte
    ret

save_file:                 ; DS:DX name, DS:SI data, CX length
    push cx
    xor cx,cx
    mov ah,3ch
    int 21h
    pop cx
    jc .return
    mov bx,ax
    mov dx,si
    mov ah,40h
    int 21h
    jc .short
    cmp ax,cx
    je .close
.short:
    mov ah,3eh
    int 21h
    stc
    ret
.close:
    mov ah,3eh
    int 21h
.return:
    ret
puts:
    mov ah,09h
    int 21h
    ret
hex_word:
    push ds
    pop es
    mov bx,ax
    mov cx,4
.digit:
    rol bx,4
    mov al,bl
    and al,0fh
    cmp al,10
    sbb al,69h
    das
    stosb
    loop .digit
    ret

title db 13,10,'Z80DIAG V1  '
    incbin "hash.bin"
    db '  $'
va db 'PC-88VA$'
va2 db 'PC-88VA2 or VA3$'
va91 db 'PC-88VA + PC-88VA-91$'
unknown db 'UNKNOWN MACHINE$'
word_msg db ' ROM='
word_hex db '0000',13,10,'$'
setup_msg db 'SETUP B1FC6/5='
setup_hex db '0000  NEXT V1/V2 BOOT: $'
setup_modes dw mode_v2s,mode_v1s,mode_v2h,mode_v1h
mode_v2s db 'V2 4MHz',13,10,'$'
mode_v1s db 'V1S 4MHz',13,10,'$'
mode_v2h db 'V2 8MHz',13,10,'$'
mode_v1h db 'V1H 8MHz',13,10,'$'
no_setup db 'NO SETUP RECORD',13,10,'$'
guard_msg db 'DOS DRIVER MD GUARD='
guard_hex db '0000',13,10,'$'
choices db 13,10,'1 IDENT  2 ZEXALL  3 ZEXDOC  Q QUIT',13,10,'$'
flags_msg db 13,10,'BRKEM from V3  FLAGS='
flags_hex db '0000',13,10,'$'
running db 13,10,'RUNNING (hold STOP or 0 to abort at console output)',13,10,'$'
ident_done db 'IDENT [COMPLETE]',13,10,'$'
complete db 13,10,'LOG [COMPLETE]',13,10,'$'
aborted db 13,10,'LOG [ABORTED]',13,10,'$'
memory_error db 'Z80DIAG: insufficient DOS memory',13,10,'$'
write_error db 'Z80DIAG: result file write failed  R=retry  M=menu',13,10,'$'
preflight_error db 'Z80DIAG: result disk not writable',13,10,'$'
program_error db 'Z80DIAG: exerciser missing, unreadable or invalid',13,10,'$'
ident_name db 'IDENT.REC',0
log_name db 'LOG.REC',0
text_name db 'ZEX.LOG',0
zexall_name db 'ZEXALL.CIM',0
zexdoc_name db 'ZEXDOC.CIM',0
zexall_info dw zexall_name
    incbin "zexall.meta"
zexdoc_info dw zexdoc_name
    incbin "zexdoc.meta"
zseg dw 0
old_brk dd 0
old_call dd 0
master_mask db 0
slave_mask db 0
selection db 0
log_pos dw 0
ident db 'ZD80',5,1,19,0,0,0,0,0,0,0,0,1
    times 256-($-ident) db 0
compat_image: incbin "compat.bin"
compat_end:
align 16, db 0
log_record equ $
stack_top equ log_record+LOG_SIZE+2048

