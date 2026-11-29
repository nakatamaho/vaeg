; Copyright (c) 2026 Nakata Maho
;
; Redistribution and use in source and binary forms, with or without
; modification, are permitted provided that the following conditions are met:
; 1. Redistributions of source code must retain the above copyright notice,
;    this list of conditions and the following disclaimer.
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

; Runs the product resident entry, reply validator and workers against a
; deterministic packet peer. No vector installation or port I/O.
%define HD_SYNTHETIC_FIXTURE
%include "hostdrv.asm"

%macro fixture_sft 5
    mov bx, hd_files+(%1)*HD_FILE_ROW
    mov di, fixture_sfts+(%1)*HD_SFT_SIZE
    mov word [bx], di
    mov word [bx+2], cs
    mov word [bx+4], (%1)+1
    mov word [bx+8], (%1)+9
    mov word [di], %2
    mov word [di+2], 2
    mov word [di+5], 8017h
    mov word [di+0bh], (%1)+9
    mov word [di+19h], (%1)+1
    mov word [di+1dh], HD_TAG
    mov word [di+2fh], %3
    mov word [di+31h], %4
    mov word [di+37h], hd_ifs
    mov word [di+39h], cs
    mov word [di+15h], %5
%endmacro

; Set the DOS user frame separately from the redirector interrupt frame.
%macro fixture_xa 2
    mov bx, %1
    mov ax, 5700h+%1
    mov [fixture_sda+1ah], ax
    mov [fixture_user], ax
    mov word [fixture_user+4], %2
    mov word [fixture_xa_list], 0a55ah
    mov ax, 112dh
    call fixture_interrupt
%endmacro

hd_fixture_entry:
    mov sp, fixture_stack_top
    push cs
    pop ds
    push cs
    pop es
    mov word [hd_sda], fixture_sda
    mov word [hd_sda+2], cs
    mov word [fixture_entry+2], cs
    mov word [hd_previous], fixture_chain
    mov word [hd_previous+2], cs
    mov word [hd_generation], 1
    mov byte [hd_writable], 1
    mov byte [hd_file_count], 3
    fixture_sft 0, 2, 0, 1234h, 7
    fixture_sft 1, 1, 0, 2345h, 9
    fixture_sft 2, 1, 1, 1234h, 11
    call fixture_check_xa
    mov word [hd_search_used], 3*HD_SEARCH_ROW
    mov word [hd_searches], 101
    mov word [hd_searches+4], 3456h
    mov word [hd_searches+HD_SEARCH_ROW], 102
    mov word [hd_searches+HD_SEARCH_ROW+4], 1234h
    mov word [hd_searches+2*HD_SEARCH_ROW], 103
    mov word [hd_searches+2*HD_SEARCH_ROW+4], 2345h
    mov byte [fixture_case], 1    ; child closes inherited JFN and exits
    mov word [fixture_sda+10h], 3456h
    mov word [fixture_sda+1ch], 3456h
    mov di, fixture_sfts
    mov ax, 1106h
    call fixture_interrupt
    jc fixture_fail
    cmp word [di], 1
    jne fixture_fail
    call fixture_abort
    cmp byte [fixture_chains], 1
    jne fixture_fail
    cmp byte [fixture_tokens], 7 ; survives dirty, opener's lock survives
    jne fixture_fail
    cmp word [di], 1
    jne fixture_fail
    cmp byte [fixture_child_lock], 0
    jne fixture_fail
    cmp word [hd_search_used], 2*HD_SEARCH_ROW
    jne fixture_fail
    cmp byte [fixture_released_searches], 1
    jne fixture_fail

    mov byte [fixture_case], 2    ; opener can still use and commit it
    mov word [fixture_sda+10h], 1234h
    mov word [fixture_sda+1ch], 1234h
    mov word [di+5], 0c057h      ; pretend DOS previously set an explicit time
    xor cx, cx
    mov ax, 1109h
    call fixture_interrupt
    jc fixture_fail
    test cx, cx
    jnz fixture_fail
    cmp word [di+5], 8017h
    jne fixture_fail
    cmp word [di+11h], 7
    jne fixture_fail
    cmp word [di+15h], 7
    jne fixture_fail
    mov ax, 1107h
    call fixture_interrupt
    jc fixture_fail
    cmp word [di+5], 8057h
    jne fixture_fail
    cmp byte [fixture_tokens], 5
    jne fixture_fail

    mov byte [fixture_case], 3    ; another change, another PSP retains a JFN
    mov word [di+15h], 2
    xor cx, cx
    mov ax, 1109h
    call fixture_interrupt
    jc fixture_fail
    mov word [di], 2
    mov ax, 1106h
    call fixture_interrupt
    jc fixture_fail
    mov ax, 111dh
    call fixture_interrupt
    cmp word [di], 1             ; TSR must not edit the SFT
    jne fixture_fail
    cmp word [di+19h], 1
    jne fixture_fail
    cmp word [di+5], 8017h
    jne fixture_fail
    cmp byte [fixture_tokens], 0 ; close committed data and dropped all token locks
    jne fixture_fail
    cmp byte [fixture_syncs], 2
    jne fixture_fail
    cmp byte [hd_file_count], 2
    jne fixture_fail
    cmp word [hd_search_used], HD_SEARCH_ROW
    jne fixture_fail
    cmp word [hd_searches], 103
    jne fixture_fail
    cmp byte [fixture_released_searches], 3
    jne fixture_fail
    call fixture_dos_scan
    xor bx, bx
    mov bl, [fixture_other_jfn]  ; still points to the DOS SFT, which is free
    mov ax, HD_SFT_SIZE
    mul bx
    mov di, fixture_sfts
    add di, ax
    cmp word [di], 0
    jne fixture_fail
    mov ax, 1108h
    mov cx, 1
    call fixture_interrupt
    jnc fixture_fail
    cmp ax, 6
    jne fixture_fail
    test cx, cx
    jnz fixture_fail
    mov byte [fixture_case], 18   ; same SET call, now on a retired SFT
    fixture_xa 4, 0
    jnc fixture_fail
    cmp ax, 6
    jne fixture_fail

    mov byte [fixture_case], 4    ; different PID and different UID untouched
    cmp byte [fixture_tokens+1], 7
    jne fixture_fail
    cmp byte [fixture_tokens+2], 7
    jne fixture_fail
    cmp word [fixture_sfts+HD_SFT_SIZE], 1
    jne fixture_fail
    cmp word [fixture_sfts+2*HD_SFT_SIZE], 1
    jne fixture_fail
    cmp byte [fixture_chains], 2
    jne fixture_fail
    mov dx, fixture_pass
    mov ah, 9
    int 21h
    xor al, al
    jmp fixture_exit
fixture_fail:
    mov al, [fixture_case]
fixture_exit:
    mov ah, 4ch
    int 21h

fixture_check_xa:
    mov di, fixture_sfts
    mov word [fixture_sda+264h], fixture_user
    mov word [fixture_sda+266h], cs
    mov word [fixture_user+10], fixture_xa_list
    mov word [fixture_user+16], cs
    mov byte [fixture_case], 10   ; writable get values, size only
    fixture_xa 2, 0
    jc fixture_fail
    cmp word [fixture_user+4], 2
    jne fixture_fail
    cmp word [fixture_xa_list], 0a55ah
    jne fixture_fail
    inc byte [fixture_case]      ; writable get names, empty list
    fixture_xa 3, 4
    jc fixture_fail
    cmp word [fixture_user+4], 2
    jne fixture_fail
    cmp word [fixture_xa_list], 0
    jne fixture_fail
    cmp word [fixture_xa_list+2], 05aa5h
    jne fixture_fail
    inc byte [fixture_case]      ; only capacity changes from the passing list case
    fixture_xa 3, 1
    jc fixture_fail
    cmp word [fixture_user+4], 1
    jne fixture_fail
    cmp word [fixture_xa_list], 0a55ah
    jne fixture_fail
    inc byte [fixture_case]      ; writable set ignores even an out-of-span pointer
    mov word [fixture_user+16], 0a000h
    fixture_xa 4, 0
    jc fixture_fail
    cmp word [di+5], 8017h
    jne fixture_fail
    cmp word [fixture_xa_list], 0a55ah
    jne fixture_fail
    inc byte [fixture_case]      ; same request, read-only policy
    mov byte [hd_writable], 0
    fixture_xa 4, 0
    jnc fixture_fail
    cmp ax, 5
    jne fixture_fail
    mov word [fixture_user+16], cs
    inc byte [fixture_case]      ; read-only get values remains supported
    fixture_xa 2, 4
    jc fixture_fail
    cmp word [fixture_user+4], 2
    jne fixture_fail
    cmp word [fixture_xa_list], 0
    jne fixture_fail
    inc byte [fixture_case]      ; only capacity changes: legacy short-buffer error
    fixture_xa 2, 1
    jnc fixture_fail
    cmp ax, 8
    jne fixture_fail
    cmp word [fixture_xa_list], 0a55ah
    jne fixture_fail
    inc byte [fixture_case]      ; only subfunction changes from the list case
    fixture_xa 3, 4
    jnc fixture_fail
    cmp ax, 1
    jne fixture_fail
    mov byte [hd_writable], 1
    ret

fixture_interrupt:
    pushf
    call far [fixture_entry]
    ret
fixture_chain:
    inc byte [cs:fixture_chains]
    iret

fixture_abort:
    mov ax, 111dh
    call fixture_interrupt
fixture_dos_scan:
    ; DOS/ABORT.ASM:106-132, after JFN closes, 111Dh and the FCB scan.
    push di
    mov di, fixture_sfts
    mov cx, 3
    mov ax, [fixture_sda+1ch]
    mov dx, [fixture_sda+1eh]
.next:
    cmp [di+31h], ax
    jne .skip
    cmp [di+2fh], dx
    jne .skip
    mov word [di], 0
.skip:
    add di, HD_SFT_SIZE
    loop .next
    pop di
    ret

; CX/DX/SI/DI and BX may be clobbered like the real exchange. Token
; state bits: live, dirty, lock. A completed close flushes before release.
hd_fixture_exchange:
    mov al, [hd_packet+5]
    cmp al, 1bh
    je .reap
    cmp al, 9
    je .release_search
    cmp word [hd_packet+12], 1
    jne .unexpected
    test byte [fixture_tokens], 1
    jz .unexpected
    cmp al, 11h
    je .length
    cmp al, 12h
    je .flush
    cmp al, 5
    jne .unexpected
    call .sync
    mov byte [fixture_tokens], 0
    jmp .reply
.flush:
    call .sync
    jmp .reply
.sync:
    test byte [fixture_tokens], 2
    jz .return
    inc byte [fixture_syncs]
    and byte [fixture_tokens], ~2
.return:
    ret
.reap:
    cmp word [hd_packet+64], 3456h
    jne .reply
    mov byte [fixture_child_lock], 0
    jmp .reply
.release_search:
    cmp word [hd_packet+12], 101
    jne .opener_search
    or byte [fixture_released_searches], 1
    jmp .reply
.opener_search:
    cmp word [hd_packet+12], 102
    jne .unexpected
    or byte [fixture_released_searches], 2
    jmp .reply
.length:
    or byte [fixture_tokens], 2
    mov ax, [hd_packet+16]
    mov [hd_packet+40], ax
    mov ax, [hd_packet+18]
    mov [hd_packet+42], ax
.reply:
    mov byte [hd_packet+2], 'S'
    jmp bx
.unexpected:
    mov byte [fixture_case], 90   ; unexpected call or use of retired token
    jmp fixture_fail

align 16, db 0
fixture_sda times 268h db 0
fixture_user times 24 db 0
fixture_xa_list dw 0, 05aa5h
fixture_released_searches db 0
fixture_sfts times 3*HD_SFT_SIZE db 0
fixture_tokens db 7, 7, 7
fixture_child_lock db 1
fixture_other_jfn db 0
fixture_syncs db 0
fixture_chains db 0
fixture_case db 0
fixture_entry dw hd_interrupt, 0
fixture_pass db 'HDTEARDOWN PASS',13,10,'$'
fixture_stack times 512 db 0
fixture_stack_top:
