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
    mov byte [cs:fixture_case], 99 ; initialization failure before the first case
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
    call fixture_check_mutations
    call fixture_check_open_actions
    call fixture_check_time
    call fixture_check_install_notice
    call fixture_check_presence_notice
    mov dx, fixture_pass
    mov ah, 9
    int 21h
    xor al, al
    jmp fixture_exit
fixture_fail:
    push cs
    pop ds
    mov al, [fixture_case]
    aam
    add ax, 3030h
    mov [fixture_fail_case], ah
    mov [fixture_fail_case+1], al
    mov dx, fixture_fail_msg
    mov ah, 9
    int 21h
    mov al, [fixture_case]
fixture_exit:
    mov ah, 4ch
    int 21h

fixture_check_install_notice:
    ; Drive the same QUERY-to-stdout path as the installer. The peer
    ; accepts only QUERY in these cases, even when DOS output returns.
    mov byte [fixture_case], 50
    mov byte [hd_drive], 4
    call query_and_show_install_notice
    jc fixture_fail
    cmp byte [fixture_install_queries], 1
    jne fixture_fail
    cmp byte [hd_writable], 0
    jne fixture_fail
    mov byte [fixture_case], 51
    mov byte [hd_drive], 6
    call query_and_show_install_notice
    jc fixture_fail
    cmp byte [fixture_install_queries], 2
    jne fixture_fail
    cmp byte [hd_writable], 6
    jne fixture_fail
    cmp word [hd_generation], 42
    jne fixture_fail

    ; A:-C: are physical; D: is the sole free slot in the synthetic table.
    mov byte [fixture_case], 52
    mov word [hd_cds_base], fixture_install_cds
    mov [hd_cds_base+2], cs
    mov byte [hd_cds_count], 4
    mov byte [hd_physical], 3
    mov byte [hd_default], 0
    mov al, 0ffh
    call pick_install_cds
    jc fixture_fail
    cmp al, 3
    jne fixture_fail
    mov al, 3
    call pick_install_cds
    jc fixture_fail
    cmp al, 3
    jne fixture_fail
    mov byte [hd_drive], 3
    mov [hd_cds], di
    mov [hd_cds+2], es
    call recheck_install_cds
    jc fixture_fail
    mov byte [fixture_case], 59  ; unused D: is reserved once it is the default
    mov byte [hd_default], 3
    mov al, 3
    call pick_install_cds
    jnc fixture_fail
    cmp dx, drive_in_use
    jne fixture_fail
    call print_message
    mov byte [hd_default], 0
    mov byte [fixture_case], 55  ; same free slot, but the DOS table moved
    inc word [hd_cds_base]
    call recheck_install_cds
    jnc fixture_fail
    cmp dx, refused_cds_changed
    jne fixture_fail
    dec word [hd_cds_base]
    mov byte [fixture_case], 53
    mov al, 4
    call pick_install_cds
    jnc fixture_fail
    cmp dx, beyond_lastdrive
    jne fixture_fail
    call print_message
    mov byte [fixture_case], 54
    mov word [fixture_install_cds+3*HD_CDS_SIZE+43h], 4000h
    mov al, 3
    call pick_install_cds
    jnc fixture_fail
    cmp dx, drive_in_use
    jne fixture_fail
    call recheck_install_cds
    jnc fixture_fail
    cmp dx, drive_in_use
    jne fixture_fail
    call print_message
    mov byte [fixture_case], 56
    mov al, 0ffh
    call pick_install_cds
    jnc fixture_fail
    cmp dx, no_free_drive
    jne fixture_fail
    call print_message
    cmp byte [fixture_install_queries], 2  ; none of the refusals queried or attached
    jne fixture_fail
    ret

fixture_check_presence_notice:
    mov byte [fixture_case], 57
    mov byte [remove], 0
    mov ax, HD_MUX
    call check_install_presence
    jc fixture_fail
    mov ax, HD_MUX+1
    call check_install_presence
    jnc fixture_fail
    cmp dx, already_installed
    jne fixture_fail
    call print_message
    mov byte [fixture_case], 58
    mov byte [remove], 1
    mov ax, HD_MUX+1
    call check_install_presence
    jc fixture_fail
    mov ax, HD_MUX
    call check_install_presence
    jnc fixture_fail
    cmp dx, not_installed
    jne fixture_fail
    jmp print_message

fixture_install_queries db 0
fixture_install_cds times 4*HD_CDS_SIZE db 0

fixture_check_time:
    mov byte [hd_writable], 6
    mov byte [fixture_case], 40
.next:
    fixture_sft 0, 1, 0, 1234h, 7
    mov byte [bx+10], 0
    mov byte [hd_file_count], 1
    mov byte [fixture_tokens], 7
    mov byte [fixture_time_calls], 0
    mov byte [fixture_syncs], 0
    mov word [di+5], 0c017h
    mov word [di+0dh], 0842h
    mov word [di+0fh], 28e1h
    mov ax, 1106h
    cmp byte [fixture_case], 41
    jne .not_abort
    mov ax, 111dh
.not_abort:
    cmp byte [fixture_case], 42
    jne .submit
    mov ax, 1107h
.submit:
    clc
    call fixture_interrupt
    jc fixture_fail
    cmp byte [fixture_time_calls], 1
    jne fixture_fail
    cmp byte [fixture_syncs], 1
    jne fixture_fail
    cmp byte [fixture_case], 42
    je .commit
    cmp byte [fixture_tokens], 0
    jne fixture_fail
    cmp byte [fixture_case], 41
    je .abort
    cmp word [di], 0
    jne fixture_fail
    cmp word [di+5], 8017h
    jne fixture_fail
    jmp .advance
.abort:
    cmp word [di], 1
    jne fixture_fail
    cmp word [di+19h], 1
    jne fixture_fail
    cmp word [di+5], 0c017h
    jne fixture_fail
.advance:
    inc byte [fixture_case]
    jmp .next
.commit:
    cmp byte [fixture_tokens], 5
    jne fixture_fail
    cmp word [di+5], 8057h
    jne fixture_fail
    ret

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

fixture_check_mutations:
    ; FCB write through an otherwise live and writable ordinary SFT:
    ; adding only the FCB discriminator must fail before packet exchange.
    mov byte [fixture_case], 20
    mov di, fixture_sfts+HD_SFT_SIZE
    or byte [di+3], 80h
    mov ax, 1109h
    xor cx, cx
    call fixture_interrupt
    jnc fixture_fail
    cmp ax, 5
    jne fixture_fail
    cmp word [di+15h], 9
    jne fixture_fail
    and byte [di+3], 7fh

    ; A disk reset chains its original frame even on a definite sync fault.
    ; The first sweep must apply the marker before the session-wide flush.
    mov byte [fixture_case], 21
    mov byte [hd_writable], 6
    or word [di+5], 4000h
    mov word [di+0dh], 0842h
    mov word [di+0fh], 28e1h
    mov byte [fixture_sweep_status], 0
    call fixture_sweep
    cmp word [di+5], 8017h        ; marker consumed, not marked clean
    jne fixture_fail
    cmp byte [fixture_time_calls], 1
    jne fixture_fail
    mov byte [fixture_case], 22
    mov byte [fixture_sweep_status], 31
    call fixture_sweep
    cmp byte [fixture_time_calls], 1 ; don't replay the applied time
    jne fixture_fail
    cmp byte [fixture_sweep_calls], 2
    jne fixture_fail
    cmp byte [fixture_chains], 4
    jne fixture_fail
    ret

; The peer verifies the wire request and supplies the outcome for an
; existing or missing path. The Linux test independently covers namespace
; effects. Here DOS owns the reserved SFT and saved INT 21h frame.
fixture_check_open_actions:
    mov word [hd_cds], 1234h
    mov word [hd_cds+2], cs
    mov word [fixture_sda+282h], 1234h
    mov word [fixture_sda+284h], cs
    mov word [fixture_sda+292h], fixture_path
    mov byte [hd_cds_image], 'X'
    mov word [hd_file_case], fixture_case_table
    mov word [hd_file_case+2], cs
    mov word [hd_dbcs], fixture_dbcs_table
    mov word [hd_dbcs+2], cs
    mov word [hd_sft_head], fixture_open_block
    mov word [hd_sft_head+2], cs
    mov word [fixture_sda+27eh], fixture_open_sft
    mov word [fixture_sda+280h], cs

    mov byte [fixture_case], 23
    mov word [fixture_sda+1ah], 1600h ; DOS FCB make, no wire request
    mov ax, 1117h
    call fixture_interrupt
    jnc fixture_fail
    cmp ax, 5
    jne fixture_fail

    mov byte [fixture_case], 24
    mov ax, 110eh
    mov dx, 0ff21h              ; AH is not part of the requested attributes
    push dx
    pushf
    call far [fixture_entry]
    pop dx
    jc fixture_fail
    cmp byte [fixture_attr_calls], 1
    jne fixture_fail

    mov word [fixture_action_row], fixture_actions
.next:
    inc byte [fixture_case]
    mov si, [fixture_action_row]
    mov ax, [si]
    mov [fixture_sda+2d4h], ax
    mov word [fixture_sda+1ah], 6c00h
    mov word [fixture_user], 6c00h
    mov word [fixture_user+4], 0abcdh
    mov byte [fixture_sda+2d6h], 1
    mov word [fixture_open_sft], -1
    mov word [fixture_open_sft+2], 4042h ; auto-commit, deny-none read/write
    mov ax, 112eh
    mov dx, 0ff20h
    push dx
    pushf
    call far [fixture_entry]
    pop dx
    mov si, [fixture_action_row]
    jc .error
    cmp byte [si+2], 0
    jne fixture_fail
    xor ax, ax
    mov al, [si+3]
    cmp [fixture_user+4], ax
    jne fixture_fail
    cmp word [fixture_open_sft], -1 ; the redirector does not finalize DOS refs
    jne fixture_fail
    mov word [fixture_open_sft], 1  ; DOS publishes the first handle
    cmp word [fixture_open_sft+2], 4042h
    jne fixture_fail
    cmp word [fixture_open_sft+11h], 7
    jne fixture_fail
    cmp word [fixture_open_sft+15h], 0
    jne fixture_fail
    mov di, fixture_open_sft
    and word [di+5], 0ffbfh
    or word [di+5], 4000h
    mov ax, 1109h
    xor cx, cx                   ; truncate at position zero and auto-commit
    call fixture_interrupt
    jc fixture_fail
    test cx, cx
    jnz fixture_fail
    cmp word [di+5], 8040h       ; no SET_TIME; clean after the flush
    jne fixture_fail
    cmp word [di+11h], 0
    jne fixture_fail
    cmp byte [fixture_tokens], 5 ; peer must have flushed the dirty token
    jne fixture_fail
    mov ax, 1106h
    call fixture_interrupt
    jc fixture_fail
    cmp word [fixture_open_sft], 0
    jne fixture_fail
    jmp .advance
.error:
    cmp al, [si+2]
    jne fixture_fail
    cmp word [fixture_open_sft], -1
    jne fixture_fail
    cmp word [fixture_user+4], 0abcdh
    jne fixture_fail
.advance:
    add word [fixture_action_row], 4
    cmp word [fixture_action_row], fixture_actions_end
    jb .next
    cmp byte [fixture_action_calls], 10 ; invalid action never reached peer
    jne fixture_fail
    ret

fixture_sweep:
    mov ax, 1120h
    mov bx, 2468h
    mov cx, 1357h
    stc
    call fixture_interrupt
    jnc fixture_fail
    cmp ax, 1120h
    jne fixture_fail
    cmp bx, 2468h
    jne fixture_fail
    cmp cx, 1357h
    jne fixture_fail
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
    cmp byte [fixture_case], 50
    je .install_query
    cmp byte [fixture_case], 51
    je .install_query
    cmp al, 1bh
    je .reap
    cmp al, 9
    je .release_search
    cmp al, 13h
    je .action
    cmp al, 18h
    je .attr
    cmp al, 19h
    je .time
    cmp al, 12h
    jne .file
    cmp word [hd_packet+12], 0
    je .sweep
.file:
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
    call .time_before_sync
    call .sync
    mov byte [fixture_tokens], 0
    jmp .reply
.install_query:
    test al, al                   ; ATTACH or any other verb fails the fixture
    jnz .unexpected
    inc byte [fixture_install_queries]
    mov word [hd_packet+8], 42
    mov word [hd_packet+38], 1
    cmp byte [fixture_case], 50
    je .reply
    mov word [hd_packet+38], 6
    jmp .reply
.flush:
    call .time_before_sync
    call .sync
    jmp .reply
.attr:
    cmp word [hd_packet+44], 21h
    jne .unexpected
    mov word [hd_packet+44], 0
    inc byte [fixture_attr_calls]
    jmp .reply
.action:
    cmp word [hd_packet+30], 42h
    jne .unexpected
    cmp word [hd_packet+44], 20h
    jne .unexpected
    mov word [hd_packet+44], 0
    mov si, [fixture_action_row]
    mov ax, [si]
    cmp [hd_packet+64+5], al       ; X:\A.BIN, no drive prefix on wire
    jne .unexpected
    inc byte [fixture_action_calls]
    xor ax, ax
    mov al, [si+2]
    mov [hd_packet+32], ax
    test ax, ax
    jnz .reply
    mov al, [si+3]
    mov [hd_packet+64], al
    mov word [hd_packet+36], 1
    mov word [hd_packet+40], 7
    mov word [hd_packet+50], 13
    mov word [hd_packet+12], 1
    mov byte [fixture_tokens], 5
    jmp .reply
.time:
    mov ax, 2
    cmp byte [fixture_case], 40
    jb .time_token
    dec ax
    cmp byte [fixture_tokens], 7
    jne .unexpected
.time_token:
    cmp [hd_packet+12], ax
    jne .unexpected
    cmp word [hd_packet+46], 0842h
    jne .unexpected
    cmp word [hd_packet+48], 28e1h
    jne .unexpected
    mov word [hd_packet+46], 0
    mov word [hd_packet+48], 0
    inc byte [fixture_time_calls]
    cmp byte [fixture_case], 42
    jne .reply
    mov word [hd_packet+32], 5 ; even a definite time error must not skip FLUSH
    jmp .reply
.time_before_sync:
    cmp byte [fixture_case], 40
    jb .return
    cmp byte [fixture_time_calls], 1
    jne .unexpected
    ret
.sweep:
    cmp byte [fixture_time_calls], 1
    jne .unexpected
    inc byte [fixture_sweep_calls]
    mov al, [fixture_sweep_status]
    mov [hd_packet+32], al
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
    jmp fixture_fail             ; report the active case

align 16, db 0
fixture_sda times 2d7h db 0
fixture_case_table dw 128
%assign fixture_byte 80h
%rep 128
    db fixture_byte
%assign fixture_byte fixture_byte+1
%endrep
fixture_dbcs_table dw 6, 9f81h, 0fce0h, 0
fixture_path db 'X:\A.BIN',0
fixture_open_block dw -1, 0, 1
fixture_open_sft times HD_SFT_SIZE db 0
fixture_action_row dw 0
fixture_attr_calls db 0
fixture_action_calls db 0
fixture_actions:
    dw 1
    db 2, 0                     ; missing
    dw 1
    db 0, 1                     ; present
    dw 2
    db 2, 0
    dw 2
    db 0, 3
    dw 10h
    db 0, 2
    dw 10h
    db 80, 0
    dw 11h
    db 0, 2
    dw 11h
    db 0, 1
    dw 12h
    db 0, 2
    dw 12h
    db 0, 3
    dw 13h
    db 1, 0
fixture_actions_end:
fixture_user times 24 db 0
fixture_xa_list dw 0, 05aa5h
fixture_released_searches db 0
fixture_sfts times 3*HD_SFT_SIZE db 0
fixture_tokens db 7, 7, 7
fixture_child_lock db 1
fixture_other_jfn db 0
fixture_syncs db 0
fixture_chains db 0
fixture_time_calls db 0
fixture_sweep_calls db 0
fixture_sweep_status db 0
fixture_case db 0
fixture_entry dw hd_interrupt, 0
fixture_pass db 'HDTEARDOWN PASS',13,10,'$'
fixture_fail_msg db 'HDTEARDOWN FAIL case '
fixture_fail_case db '00',13,10,'$'
fixture_stack times 512 db 0
fixture_stack_top:
