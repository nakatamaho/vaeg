; Copyright (c) 2026 Nakata Maho
;
; Redistribution and use in source and binary forms, with or without
; modification, are permitted provided that the following conditions are met:
; 1. Redistributions of source code must retain the above copyright notice,
;    this list of conditions and the following disclaimer.
; 2. Redistributions in binary form must reproduce the above copyright notice,
;    this list of conditions and the following disclaimer in the documentation
;    and/or other materials provided with the distribution.
;
; THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
; IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
; OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
; IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
; SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
; TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
; PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
; LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
; NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
; EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

%define HD_FILE_MAX 64
%define HD_FILE_ROW 11             ; SFT pointer, token, serial, state byte
%define HD_FILE_RETIRED 80h        ; low 7 bits: deferred auto-commit status

hd_classify_file:
    cmp ax, 1106h
    jb .chain
    cmp ax, 110ah
    jbe .lookup
    cmp ax, 1121h
    je .lookup
    cmp ax, 112dh
    jne .chain
.lookup:
    call hd_find_file
    mov ax, [es:bp+HD_R_AX]
    ret
.chain:
    stc
    ret

; Frame -> BX registry row. Check exact far address before dereferencing.
hd_find_file:
    push es
    mov di, [es:bp+HD_R_DI]
    mov dx, [es:bp+HD_R_ES]
    mov bx, hd_files
    mov cx, HD_FILE_MAX
.next:
    cmp word [bx+8], 0
    je .skip
    cmp [bx], di
    jne .skip
    cmp [bx+2], dx
    je .verify
.skip:
    add bx, HD_FILE_ROW
    loop .next
    jmp .bad
.verify:
    mov es, dx
    call hd_file_identity
    pop es
    ret
.bad:
    pop es
    stc
    ret

; ES:DI points to the SFT recorded in occupied registry row BX.
hd_file_identity:
    mov ax, [bx+8]
    cmp [es:di+0bh], ax
    jne .bad
    mov ax, [bx+4]
    cmp [es:di+19h], ax
    jne .bad
    mov ax, [bx+6]
    cmp [es:di+1bh], ax
    jne .bad
    cmp word [es:di+1dh], HD_TAG
    jne .bad
    cmp word [es:di+37h], hd_ifs
    jne .bad
    mov ax, cs
    cmp [es:di+39h], ax
    jne .bad
    clc
    ret
.bad:
    stc
    ret

hd_file_dispatch:
    cmp ax, 1116h
    je hd_open_file
    cmp ax, 112eh
    je hd_extopen
    cmp ax, 1117h
    je hd_create_file
    cmp ax, 1106h
    jb hd_path_dispatch
    cmp ax, 110ah
    jbe .owned
    cmp ax, 1121h
    je .owned
    cmp ax, 112dh
    jne hd_path_dispatch
.owned:
    call hd_find_file
    jc .invalid
    test byte [bx+10], HD_FILE_RETIRED
    jnz .stale
    mov [hd_file_row], bx
    mov ax, [es:bp+HD_R_AX]
    cmp ax, 1106h
    je hd_close_file
    cmp ax, 1108h
    je hd_read_file
    cmp ax, 1107h
    je hd_file_commit
    cmp ax, 1121h
    je hd_seek_end
    cmp ax, 112dh
    je hd_file_xa
    cmp ax, 1109h
    je hd_write_file
    jmp hd_lock_file
.stale:
    mov ax, [es:bp+HD_R_AX]
    cmp ax, 1108h
    je .no_progress
    cmp ax, 1109h
    jne .invalid
.no_progress:
    mov word [es:bp+HD_R_CX], 0
.invalid:
    mov ax, 6
    jmp hd_return_error

; HANDLE.ASM passes the subfunction in BL and the owned SFT in ES:DI.
; The original result pointer and capacity are in the saved INT 21h frame.
; Do not publish either output until both destinations are validated.
hd_file_xa:
    mov al, [es:bp+HD_R_BX]
    cmp al, 4
    je .denied
    cmp al, 2
    je .get
    cmp al, 3
    jne .unsupported
    cmp byte [hd_writable], 0
    je .unsupported
.get:
    mov ah, 57h
    mov dx, ax                 ; expected INT 21h function (5702h or 5703h)
    cmp byte [hd_latched], 0
    jne hd_file_fault
    push es
    les di, [hd_sda]
    cmp [es:di+1ah], dx        ; USER_IN_AX
    jne .bad_frame
    les di, [es:di+264h]        ; user_SP:user_SS
    mov cx, 24                  ; user_environ
    push dx
    call hd_output_span
    pop dx
    jc .bad_frame
    cmp [es:di], dx            ; user_AX
    jne .bad_frame
    mov si, di
    mov bx, es
    cmp word [es:di+4], 0       ; user_CX: size-only query
    je .publish_size
    cmp word [es:di+4], 1
    je .short
    mov ax, [es:di+16]          ; user_ES, not the SFT segment
    mov di, [es:di+10]          ; user_DI
    mov es, ax
    mov cx, 2
    call hd_output_span
    jc .bad_frame
    mov word [es:di], 0         ; empty entry count
.publish_size:
    mov es, bx
    mov word [es:si+4], 2
    pop es
    jmp hd_dispatch.done
.short:
    pop es
    ; Local GetSet_XA returns with CF clear from CMP CX,1. The
    ; insufficient-space label does not set carry or update the frame.
    cmp byte [hd_writable], 0
    jne hd_dispatch.done
    mov ax, 8
    jmp hd_return_error
.bad_frame:
    pop es
    jmp hd_file_fault
.denied:
    ; DOS's local set stub never reads the list or changes the SFT.
    cmp byte [hd_writable], 0
    jne hd_dispatch.done
    mov ax, 5
    jmp hd_return_error
.unsupported:
    mov ax, 1
    jmp hd_return_error

; DOS clears EXTOPEN_ON after our return, bypassing its own USER_CX
; update. Validate the saved INT 21h frame before allocating a handle.
hd_extopen:
    cmp byte [hd_latched], 0
    jne hd_file_fault
    call hd_verify_tables
    jc hd_file_fault
    push es
    les di, [hd_sda]
    cmp word [es:di+1ah], 6c00h  ; USER_IN_AX
    jne .bad_frame
    test byte [es:di+2d6h], 1    ; EXTOPEN_ON
    jz .bad_frame
    mov ax, [es:di+2d4h]
    mov [hd_ext_action], ax
    les di, [es:di+264h]         ; user_SP:user_SS, as in get_user_stack
    mov cx, 24                  ; user_environ
    call hd_output_span
    jc .bad_frame
    cmp word [es:di], 6c00h      ; user_AX
    jne .bad_frame
    mov [hd_ext_frame], di
    mov [hd_ext_frame+2], es
    pop es
    mov ax, [hd_ext_action]
    cmp byte [hd_writable], 0
    jne .rw
    cmp ax, 1
    je hd_open_file.checked
    cmp ax, 11h
    je hd_open_file.checked
    cmp ax, 2
    je .probe
    cmp ax, 10h
    je .probe
    cmp ax, 12h
    jne .invalid
.probe:
    mov al, 1                   ; STAT, never allocate for a mutation
    call hd_session_prepare
    call hd_copy_path
    jc hd_return_error
    call hd_submit
    jc hd_return_error
    cmp ax, 2
    je .missing
    test ax, ax
    jnz hd_return_error
    mov ax, 5                   ; replace requested
    cmp word [hd_ext_action], 10h
    jne hd_return_error
    mov ax, 80                  ; existing file with fail-if-exists
    jmp hd_return_error
.missing:
    cmp word [hd_ext_action], 2
    je hd_return_error
    mov ax, 5                   ; create requested
    jmp hd_return_error
.rw:
    cmp ax, 1
    je .action
    cmp ax, 2
    je .action
    cmp ax, 10h
    jb .invalid
    cmp ax, 12h
    ja .invalid
.action:
    mov [hd_open_action], al
    mov al, [es:bp+HD_R_ARG]
    mov [hd_open_attr], al
    jmp hd_open_file.checked
.invalid:
    mov ax, 1
    jmp hd_return_error
.bad_frame:
    pop es
    jmp hd_file_fault

hd_create_file:
    cmp byte [hd_writable], 0
    je hd_open_denied
    push es
    les di, [hd_sda]
    mov al, [es:di+1bh]           ; USER_IN_AX high byte
    pop es
    cmp al, 3ch
    je .handle
    cmp al, 5ah
    je .handle
    cmp al, 5bh
    jne hd_open_denied            ; including FCB make (16h)
.handle:
    mov ax, [es:bp+HD_R_ARG]
    mov [hd_open_attr], al
    mov al, 12h
    test ah, ah
    jz .action
    cmp ah, 1
    jne hd_open_denied
    mov al, 10h
.action:
    mov [hd_open_action], al
    mov word [hd_ext_action], 0
    jmp hd_open_file.verify

hd_open_file:
    mov word [hd_ext_action], 0
    mov byte [hd_open_action], 0
.verify:
    cmp byte [hd_latched], 0
    jne .fault
    call hd_verify_tables
    jc .fault
.checked:
    cmp byte [hd_writable], 0
    jne .slot
    mov byte [hd_open_action], 0
.slot:
    push es
    les di, [hd_sda]
    les di, [es:di+27eh]          ; THISSFT
    mov [hd_open_sft], di
    mov [hd_open_sft+2], es
    mov ax, [hd_sft_head]
    mov dx, [hd_sft_head+2]
    call hd_validate_open_slot
    jnc .ordinary
    mov ax, [hd_fcb_head]
    mov dx, [hd_fcb_head+2]
    call hd_validate_open_slot
    jc .bad_sft
    les di, [hd_open_sft]
    cmp word [es:di], 0           ; LRUFCB blasted this slot before DOS_Open
    jne .bad_sft
    cmp word [es:di+2], 8002h     ; FCB compatibility open-for-both
    jne .bad_sft
    cmp byte [hd_open_action], 0
    jne .bad_sft
    cmp word [hd_ext_action], 0
    jne .bad_sft
    xor ax, ax                   ; effective read-only compatibility mode
    jmp .mode
.ordinary:
    les di, [hd_open_sft]
    mov ax, [es:di+2]
    test ah, 80h
    jnz .bad_sft
    cmp word [es:di], -1          ; DOS's reserved ordinary SFT
    jne .bad_sft
.mode:
    pop es
    and ax, 77h
    cmp byte [hd_writable], 0
    jne .rw_mode
    test al, 7
    jnz hd_open_denied
    jmp .save_mode
.rw_mode:
    cmp al, 47h
    ja .bad_mode
    mov ah, al
    and ah, 7
    cmp ah, 2
    ja .bad_mode
    xor ah, ah
.save_mode:
    mov [hd_open_mode], ax
    mov bx, hd_files
    mov cx, HD_FILE_MAX
    mov word [hd_file_row], 0
.scan_rows:
    cmp word [bx+8], 0
    je .free
    test byte [bx+10], HD_FILE_RETIRED
    jnz .free
    mov ax, [hd_open_sft]
    cmp [bx], ax
    jne .next_row
    mov ax, [hd_open_sft+2]
    cmp [bx+2], ax
    je .fault
    jmp .next_row
.free:
    cmp word [hd_file_row], 0
    jne .next_row
    mov [hd_file_row], bx
.next_row:
    add bx, HD_FILE_ROW
    loop .scan_rows
    cmp word [hd_file_row], 0
    jne .found
    mov ax, 4
    jmp hd_return_error
.found:
    mov al, 3
    cmp byte [hd_open_action], 0
    je .prepare
    mov al, 13h
.prepare:
    call hd_session_prepare
    call hd_copy_path
    jc hd_return_error
    call hd_make_sft_name
    jc hd_return_error
    mov ax, [hd_open_mode]
    mov [hd_packet+30], ax
    cmp byte [hd_open_action], 0
    je .send
    mov si, [hd_packet+22]
    mov al, [hd_open_action]
    mov [hd_packet+64+si], al
    inc word [hd_packet+26]
    mov word [hd_packet+28], 1
    xor ax, ax
    mov al, [hd_open_attr]
    mov [hd_packet+44], ax
.send:
    call hd_submit
    jc hd_file_ambiguous
    cmp byte [hd_writable], 0
    jne .status
    cmp ax, 2
    jne .status
    cmp word [hd_ext_action], 11h
    jne .status
    mov ax, 5                   ; missing file would require creation
.status:
    test ax, ax
    jnz hd_return_error
    push es
    les di, [hd_open_sft]
    mov bx, [hd_file_row]
    mov [bx], di
    mov [bx+2], es
    mov ax, [hd_packet+12]
    mov [bx+4], ax
    mov [es:di+19h], ax
    mov ax, [hd_packet+14]
    mov [bx+6], ax
    mov [es:di+1bh], ax
    mov ax, [hd_packet+50]
    mov [bx+8], ax
    mov byte [bx+10], 0
    mov [es:di+0bh], ax
    mov word [es:di+1dh], HD_TAG
    mov byte [es:di+1fh], 0
    inc byte [hd_file_count]
    test byte [es:di+3], 80h
    jz .access_set
    mov byte [es:di+2], 0         ; preserve sf_IsFCB, deny writes in DOS
.access_set:
    mov al, [hd_packet+44]
    mov [es:di+4], al
    xor ax, ax
    mov al, [hd_drive]
    or ax, 8040h                 ; remote, clean, DOS drive number
    mov [es:di+5], ax
    mov word [es:di+7], hd_device
    mov [es:di+9], cs
    mov ax, [hd_packet+46]
    mov [es:di+0dh], ax
    mov ax, [hd_packet+48]
    mov [es:di+0fh], ax
    mov ax, [hd_packet+40]
    mov [es:di+11h], ax
    mov ax, [hd_packet+42]
    mov [es:di+13h], ax
    xor ax, ax
    mov [es:di+15h], ax
    mov [es:di+17h], ax
    mov [es:di+2bh], ax
    mov [es:di+2dh], ax
    mov [es:di+33h], ax
    mov [es:di+35h], ax
    push ds
    lds si, [hd_sda]
    mov ax, [si+1eh]             ; DOS USER_ID
    mov [es:di+2fh], ax
    mov ax, [si+1ch]
    mov [es:di+31h], ax
    pop ds
    mov word [es:di+37h], hd_ifs
    mov [es:di+39h], cs
    add di, 20h
    mov si, hd_open_name
    mov cx, 11
    rep movsb
    cmp word [hd_ext_action], 0
    je .published
    les di, [hd_ext_frame]
    mov ax, 1
    cmp byte [hd_writable], 0
    je .publish_action
    mov al, [hd_packet+64]
.publish_action:
    mov [es:di+4], ax          ; USER_CX in the INT 21h frame
.published:
    pop es
    jmp hd_dispatch.done
.bad_sft:
    pop es
.fault:
    mov ax, 31
    jmp hd_return_error
.bad_mode:
    mov ax, 12
    jmp hd_return_error
hd_open_denied:
    mov ax, 5
    jmp hd_return_error

; Validate THISSFT against the table at DX:AX, not just a RAM span. A
; malformed chain cannot authorize a pointer into a header or entry body.
hd_validate_open_slot:
    mov di, ax
    mov es, dx
    mov si, 256
.block:
    cmp di, -1
    je .bad
    mov cx, 6
    call hd_dos_span
    jc .bad
    mov ax, [es:di+4]
    mov cx, HD_SFT_SIZE
    mul cx
    test dx, dx
    jnz .bad
    mov bx, ax
    add ax, 6
    jc .bad
    mov cx, ax
    call hd_dos_span
    jc .bad
    mov ax, es
    cmp ax, [hd_open_sft+2]
    jne .next
    mov ax, [hd_open_sft]
    sub ax, di
    jb .next
    sub ax, 6
    jb .next
    cmp ax, bx
    jae .next
    xor dx, dx
    mov cx, HD_SFT_SIZE
    div cx
    test dx, dx
    jnz .bad
    clc
    ret
.next:
    les di, [es:di]
    dec si
    jnz .block
.bad:
    stc
    ret

; Convert the canonical final component to the padded SFT name. A trail
; byte is never a separator (including 5Ch); the host validates encoding.
hd_make_sft_name:
    push es
    push ds
    pop es
    mov di, hd_open_name
    mov al, ' '
    mov cx, 11
    rep stosb
    pop es
    mov si, hd_packet+64
    mov cx, [hd_packet+22]
    jcxz .bad
    mov bx, si
.scan:
    lodsb
    cmp al, 5ch
    jne .lead
    mov bx, si
.lead:
    call hd_is_lead
    jnc .scan_next
    dec cx
    jz .bad
    inc si
.scan_next:
    loop .scan
    mov cx, si
    sub cx, bx
    jz .bad
    mov si, bx
    mov di, hd_open_name
    mov dx, di
    add dx, 8
.copy:
    lodsb
    cmp al, '.'
    jne .store
    cmp dx, hd_open_name+8
    jne .bad
    mov di, dx
    add dx, 3
    jmp .next
.store:
    cmp di, dx
    jae .bad
    mov [di], al
    inc di
    call hd_is_lead
    jnc .next
    dec cx
    jz .bad
    cmp di, dx
    jae .bad
    lodsb
    mov [di], al
    inc di
.next:
    loop .copy
    clc
    ret
.bad:
    mov ax, 2
    stc
    ret

hd_is_lead:
    cmp al, 81h
    jb .no
    cmp al, 9fh
    jbe .yes
    cmp al, 0e0h
    jb .no
    cmp al, 0fch
    jbe .yes
.no:
    clc
    ret
.yes:
    stc
    ret

; Final reference retirement is local, even with no usable transport.
hd_close_file:
    xor si, si
hd_close_reference:
    push es
    test byte [bx+10], HD_FILE_RETIRED
    jnz .invalid
    les di, [bx]
    cmp word [es:di], 0
    je .invalid
    cmp word [es:di], -1
    je .invalid
    dec word [es:di]
    jnz .nonfinal
    mov al, [es:di+3]
    call hd_retire_slot
    pop es
    mov ah, [bx+10]             ; deferred status from positive progress
    push ax
    test si, si                  ; refused entry: do not touch the ports
    jz .send
    call hd_close_ambiguous
    jmp .status
.send:
    call hd_send_close
.status:
    pop dx
    test dh, dh
    jz .test_status
    xor ax, ax
    mov al, dh
.test_status:
    test ax, ax
    jz hd_dispatch.done
    test dl, 80h                 ; FCB eviction tolerates invalid handle
    jz hd_return_error
    mov ax, 6
    jmp hd_return_error
.nonfinal:
    pop es
    test si, si
    jnz hd_file_fault
    jmp hd_dispatch.done
.invalid:
    pop es
    mov ax, 6
    jmp hd_return_error

; ES:DI is the SFT, BX is its row. Leave the consumed host token in the
; now-free row until the one CLOSE attempt completes.
hd_retire_slot:
    mov word [bx+8], 0
    dec byte [hd_file_count]
    mov word [es:di+19h], 0
    mov word [es:di+1bh], 0
    mov word [es:di+1dh], 0
    ret

hd_send_close:
    cmp byte [hd_latched], 0
    jne hd_close_ambiguous
    call hd_apply_time
    cmp byte [hd_latched], 0
    jne hd_close_ambiguous
    mov al, 5                    ; CLOSE flushes and consumes the token
    call hd_prepare_file
    call hd_submit
    jc hd_close_ambiguous
    ret
hd_close_ambiguous:
    mov byte [hd_latched], 1
    mov ax, 31
    ret

; Busy or single-step entry: use only local registry/SFT state and caller
; stack, never the shared row scratch, private stack, packet or ports.
hd_local_cleanup:
    mov si, 1
    cmp word [es:bp+HD_R_AX], 111dh
    je hd_reap_fcb_rows
    call hd_find_file
    jc .unowned
    jmp hd_close_reference
.unowned:
    ret

; DOS_ABORT closes JFNs, broadcasts 111Dh, then scans FCB and ordinary
; SFTs. Reap our matching ordinary RW tokens before DOS clears their refs.
; An inherited token whose opener is not exiting stays live.
; SI is nonzero if transport is forbidden. The abort frame is untouched.
hd_reap_fcbs:
    xor si, si
hd_reap_fcb_rows:
    push es
    les di, [hd_sda]
    mov cx, [es:di+1ch]          ; PROC_ID
    mov dx, [es:di+1eh]          ; USER_ID
    mov bx, hd_files
.next:
    cmp word [bx+8], 0
    je .skip
    test byte [bx+10], HD_FILE_RETIRED
    jnz .skip
    les di, [bx]
    cmp [es:di+31h], cx
    jne .skip
    test byte [es:di+3], 80h
    jnz .identity
    cmp byte [hd_writable], 0
    je .skip
    cmp word [es:di], 0
    jle .skip
    cmp [es:di+2fh], dx
    jne .skip
.identity:
    call hd_file_identity
    jc .skip
    test byte [es:di+3], 80h
    jz .retire_row               ; DOS owns all ordinary SFT edits here
    call hd_retire_slot          ; preserve M173 FCB cleanup
    jmp .close
.retire_row:
    mov byte [bx+10], HD_FILE_RETIRED ; DOS owns SFT edits after a broadcast
    dec byte [hd_file_count]
.close:
    test si, si
    jnz .ambiguous
    mov [hd_file_row], bx
    push bx
    push cx
    push dx
    call hd_send_close           ; RW CLOSE syncs then releases token/locks
    xor si, si                   ; continuations still permit transport
    pop dx
    pop cx
    pop bx
    jmp .skip
.ambiguous:
    mov byte [hd_latched], 1
.skip:
    add bx, HD_FILE_ROW
    cmp bx, hd_files+HD_FILE_MAX*HD_FILE_ROW
    jb .next
    pop es
    stc                          ; chain the broadcast
    ret

hd_file_ambiguous:
    mov byte [hd_latched], 1
hd_file_fault:
    mov ax, 31
    jmp hd_return_error

; Write-capable commit flushes only this token. Read-only commit checks
; generation via QUERY without touching the opened host object.
hd_file_commit:
    cmp byte [hd_latched], 0
    jne hd_file_fault
    cmp byte [hd_writable], 0
    je .readonly
    call hd_flush_file
    mov bx, [hd_file_row]
    xor dx, dx
    xchg dl, [bx+10]
    test dx, dx
    jz .commit_status
    mov ax, dx
.commit_status:
    test ax, ax
    jnz hd_return_error
    jmp hd_dispatch.done
.readonly:
    xor ax, ax                   ; QUERY
    xor cx, cx
    xor dx, dx
    call hd_prepare
    call hd_submit
    jc hd_return_error
    test ax, ax
    jnz hd_return_error
    mov ax, [hd_packet+8]
    cmp ax, [hd_generation]
    jne .detached
    mov ax, [hd_packet+10]
    cmp ax, [hd_generation+2]
    je hd_dispatch.done
.detached:
    mov ax, 21
    jmp hd_return_error

; Read the explicitly marked pair, never infer intent from its value.
; The caller has checked SFT identity. Any definite reply consumes the
; best-effort time, independently of the subsequent sync. At DOS_ABORT
; the retired row denotes an SFT whose fields must be left to DOS.
hd_apply_time:
    xor ax, ax
    test byte [hd_writable], 4
    jz .done
    push es
    mov bx, [hd_file_row]
    les di, [bx]
    test byte [es:di+3], 80h
    jnz .restore
    test word [es:di+5], 4000h
    jz .restore
    mov al, 19h
    call hd_prepare_file
    les di, [bx]
    mov ax, [es:di+0dh]
    mov [hd_packet+46], ax
    mov ax, [es:di+0fh]
    mov [hd_packet+48], ax
    call hd_submit
    jc .restore
    mov bx, [hd_file_row]
    test byte [bx+10], HD_FILE_RETIRED
    jnz .restore
    les di, [bx]
    and word [es:di+5], 0bfffh
.restore:
    pop es
.done:
    ret

; Disk reset has no result. Continue after definite time replies; abandon
; the sweep on ambiguous transport failure.
hd_sweep_times:
    test byte [hd_writable], 4
    jz .done
    push es
    mov bx, hd_files
.next:
    cmp word [bx+8], 0
    je .skip
    test byte [bx+10], HD_FILE_RETIRED
    jnz .skip
    les di, [bx]
    cmp word [es:di], 0
    jle .skip
    call hd_file_identity
    jc .skip
    mov [hd_file_row], bx
    push bx
    call hd_apply_time
    pop bx
    cmp byte [hd_latched], 0
    jne .restore
.skip:
    add bx, HD_FILE_ROW
    cmp bx, hd_files+HD_FILE_MAX*HD_FILE_ROW
    jb .next
.restore:
    pop es
.done:
    ret

hd_flush_file:
    call hd_apply_time
    cmp byte [hd_latched], 0     ; ambiguous transport already revoked the session
    jne .fault
    mov al, 12h
    call hd_prepare_file
    call hd_submit
    test ax, ax
    jnz .done
    push es
    mov bx, [hd_file_row]
    les di, [bx]
    test word [es:di+5], 4000h
    jnz .restore
    cmp byte [bx+10], 0          ; DOS must still reach 1107h for saved errors
    jne .restore
    or word [es:di+5], 40h
.restore:
    pop es
.done:
    ret
.fault:
    mov ax, 31
    ret

hd_submit_fstat:
    cmp byte [hd_latched], 0
    jne .blocked
    mov al, 8
    call hd_prepare_file
    call hd_submit
    jc .error
    test ax, ax
    jz .ok
.error:
    stc
.ok:
    ret
.blocked:
    mov ax, 31
    stc
    ret

hd_seek_end:
    call hd_submit_fstat
    jc hd_return_error
    mov ax, [hd_packet+40]
    mov dx, [hd_packet+42]
    add ax, [es:bp+HD_R_DX]
    adc dx, [es:bp+HD_R_CX]
    js hd_file_fault
    mov [es:bp+HD_R_AX], ax
    mov [es:bp+HD_R_DX], dx
    jmp hd_dispatch.done

hd_read_file:
    mov ax, [es:bp+HD_R_CX]
    mov [hd_read_left], ax
    mov word [es:bp+HD_R_CX], 0
    test ax, ax
    jnz .nonempty
    jmp hd_dispatch.done
.nonempty:
    cmp byte [hd_latched], 0
    jne hd_file_fault
    push es
    mov cx, [hd_read_left]
    call hd_dma_span
    jc .bad_range
    mov [hd_read_dma], di
    mov [hd_read_dma+2], es
    pop es
.next:
    mov al, 4
    call hd_prepare_file
    push es
    les di, [bx]
    mov ax, [es:di+15h]
    mov dx, [es:di+17h]
    pop es
    test dx, 8000h
    jnz .range
    mov [hd_packet+16], ax
    mov [hd_packet+18], dx
    mov cx, [hd_read_left]
    cmp cx, 4096
    jbe .count
    mov cx, 4096
.count:
    mov [hd_packet+20], cx
    mov [hd_packet+28], cx
    call hd_submit
    jc .error
    test ax, ax
    jnz .error
    mov cx, [hd_packet+34]
    jcxz .success
    push es
    les di, [hd_read_dma]
    mov si, hd_packet+64
    mov dx, cx
    rep movsb
    mov [hd_read_dma], di
    mov bx, [hd_file_row]
    les di, [bx]
    add [es:di+15h], dx
    adc word [es:di+17h], 0
    pop es
    add [es:bp+HD_R_CX], dx
    sub [hd_read_left], dx
    jz .success
    cmp dx, [hd_packet+20]
    je .next
.success:
    jmp hd_dispatch.done
.bad_range:
    pop es
.range:
    mov ax, 31
.error:
    cmp word [es:bp+HD_R_CX], 0
    jne .success
    jmp hd_return_error

hd_write_file:
    cmp byte [hd_writable], 0
    je hd_open_denied
    mov cx, [es:bp+HD_R_CX]
    mov word [es:bp+HD_R_CX], 0
    cmp byte [hd_latched], 0
    jne hd_file_fault
    push es
    les di, [bx]
    test byte [es:di+3], 80h
    jnz .denied
    test byte [es:di+2], 7
    jz .denied
    mov ax, [es:di+15h]
    mov dx, [es:di+17h]
    test dx, 8000h
    jnz .bad_range
    add ax, cx
    adc dx, 0
    test dx, 8000h
    jnz .bad_range
    mov [hd_read_left], cx
    jcxz .first
    call hd_dma_span
    jc .bad_range
    mov [hd_read_dma], di
    mov [hd_read_dma+2], es
.first:
    pop es
.next:
    mov al, 10h
    cmp word [hd_read_left], 0
    jne .prepare
    mov al, 11h                 ; zero-count DOS write changes length
.prepare:
    call hd_prepare_file
    push es
    les di, [bx]
    mov ax, [es:di+15h]
    mov dx, [es:di+17h]
    pop es
    mov [hd_packet+16], ax
    mov [hd_packet+18], dx
    mov cx, [hd_read_left]
    jcxz .send
    cmp cx, 4096
    jbe .count
    mov cx, 4096
.count:
    mov [hd_packet+20], cx
    mov [hd_packet+26], cx
    mov word [hd_packet+28], 2
    push ds
    push es
    push ds
    pop es
    lds si, [hd_read_dma]
    mov di, hd_packet+64
    rep movsb
    pop es
    pop ds
    mov [hd_read_dma], si
.send:
    call hd_submit
    test ax, ax
    jnz .error
    mov dx, [hd_packet+34]
    push es
    mov bx, [hd_file_row]
    les di, [bx]
    and word [es:di+5], 0bfbfh   ; clear clean + explicit DOS time
    mov ax, [hd_packet+40]
    mov [es:di+11h], ax
    mov ax, [hd_packet+42]
    mov [es:di+13h], ax
    add [es:di+15h], dx
    adc word [es:di+17h], 0
    pop es
    add [es:bp+HD_R_CX], dx
    sub [hd_read_left], dx
    jz .complete
    cmp dx, [hd_packet+20]
    je .next
.complete:
    cmp byte [hd_latched], 0
    jne hd_dispatch.done
    push es
    mov bx, [hd_file_row]
    les di, [bx]
    test word [es:di+2], 4000h   ; auto_commit_write (INC/FILEMODE.INC)
    pop es
    jz hd_dispatch.done
    call hd_flush_file
    test ax, ax
    jz hd_dispatch.done
    cmp word [es:bp+HD_R_CX], 0
    je hd_return_error
    mov bx, [hd_file_row]
    cmp byte [bx+10], 0
    jne .progress
    mov [bx+10], al             ; report first auto-commit fault later
.progress:
    jmp hd_dispatch.done        ; preserve acknowledged progress
.error:
    cmp word [es:bp+HD_R_CX], 0
    jne .complete
    jmp hd_return_error
.denied:
    pop es
    jmp hd_open_denied
.bad_range:
    pop es
    jmp hd_file_fault

hd_lock_file:
    cmp byte [hd_writable], 0
    je hd_open_denied
    cmp byte [hd_latched], 0
    jne hd_file_fault
    cmp word [es:bp+HD_R_CX], 1
    jne .invalid
    mov al, [es:bp+HD_R_BX]
    cmp al, 1
    ja .invalid
    mov al, 1ah
    call hd_prepare_file
    xor ax, ax
    mov al, [es:bp+HD_R_BX]
    mov [hd_packet+30], ax
    mov dx, [es:bp+HD_R_DS]
    mov di, [es:bp+HD_R_DX]
    push es
    mov es, dx
    mov cx, 8
    call hd_dos_span
    jc .bad_span
    mov ax, [es:di]
    mov [hd_packet+64], ax
    mov ax, [es:di+2]
    mov [hd_packet+66], ax
    mov ax, [es:di+4]
    mov [hd_packet+68], ax
    mov ax, [es:di+6]
    mov [hd_packet+70], ax
    les di, [hd_sda]
    mov ax, [es:di+1ch]
    pop es
    mov [hd_packet+72], ax
    mov word [hd_packet+26], 10
    jmp hd_submit_status
.bad_span:
    pop es
    jmp hd_file_fault
.invalid:
    mov ax, 1
    jmp hd_return_error

; CX = transfer size, return ES:DI = DMAADD on success.
hd_dma_span:
    les di, [hd_sda]
    les di, [es:di+0ch]
    ; Fall through.

; ES:DI and CX describe a DOS-supplied output. CPU stores follow the same
; active mapping as DOS. This is not a direct host-memory authorization.
; Exclude the resident image (including bounce buffer and private stack).
; Preserves all registers except AX/DX and flags.
hd_output_span:
    call hd_span_paragraphs
    jc .bad
    cmp dx, 0a000h
    jae .bad
    push bx
    mov bx, cs
    cmp dx, bx
    jb .outside
    add bx, (hd_resident_end-$$+100h+15)/16
    cmp ax, bx
    jae .outside
    pop bx
    jmp .bad
.outside:
    pop bx
    clc
    ret
.bad:
    stc
    ret

hd_session_prepare:
    mov cx, [hd_generation]
    mov dx, [hd_generation+2]
    jmp hd_prepare

; Return BX at the selected registry row, reusable across packet builds.
hd_prepare_file:
    call hd_session_prepare
    mov bx, [hd_file_row]
    mov ax, [bx+4]
    mov [hd_packet+12], ax
    mov ax, [bx+6]
    mov [hd_packet+14], ax
    ret

hd_files times HD_FILE_MAX*HD_FILE_ROW db 0
hd_file_count db 0
hd_file_row dw 0
hd_open_sft dd 0
hd_open_mode dw 0
hd_open_action db 0
hd_open_attr db 0
hd_ext_action dw 0
hd_ext_frame dd 0
hd_open_name times 11 db 0
hd_read_left dw 0
hd_read_dma dd 0
