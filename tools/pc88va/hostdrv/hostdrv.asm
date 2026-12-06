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
; IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
; OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
; IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
; SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
; TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
; PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
; LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
; NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
; SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

cpu 8086
bits 16
org 100h

%define HD_MUX 0d7a0h
%define HD_TAG 4448h
%define HD_ABI 4
%define HD_VECTOR (2fh * 4)
%define HD_VALIDATE_RW_QUERY
%define HD_RESIDENT_RW
%define HD_INSTALL_DIAGNOSTICS

%ifdef HD_SYNTHETIC_FIXTURE
    jmp hd_fixture_entry
%else
    jmp transient
%endif

%include "hdresident.inc"

; The classifier only reads memory on the caller stack.
hd_classify:
    mov ax, [es:bp+HD_R_AX]
    cmp ax, 1100h
    je .owned
    cmp ax, HD_MUX
    jne .path_verb
    cmp word [es:bp+HD_R_BX], HD_TAG
    jne .chain
    jmp .owned
.path_verb:
    cmp ax, 1105h
    je .cds
    cmp ax, 110fh
    je .cds
    cmp ax, 110ch
    je .cds
    cmp ax, 1101h
    je .cds
    cmp ax, 1103h
    je .cds
    cmp ax, 110eh
    je .cds
    cmp ax, 1111h
    je .cds
    cmp ax, 1113h
    je .cds
    cmp ax, 1117h
    je .cds
    cmp ax, 1116h
    je .cds
    cmp ax, 112eh
    je .cds
    cmp ax, 111bh
    je .cds
    cmp ax, 111ch
    je hd_classify_search
    cmp ax, 111dh
    je .owned
    cmp ax, 1120h
    jne hd_classify_file
    cmp byte [hd_writable], 0
    jne .owned
    jmp .chain
.cds:
    les di, [hd_sda]
    mov bx, [hd_cds]
    cmp [es:di+282h], bx          ; THISCDS, never direct/UNC
    jne .chain
    mov bx, [hd_cds+2]
    cmp [es:di+284h], bx
    jne .chain
.owned:
    clc
    ret
.chain:
    stc
    ret

hd_dispatch:
    cmp ax, 1100h
    jne .other
    mov byte [es:bp+HD_R_AX], 0ffh
    jmp .done
.other:
    cmp ax, 1120h
    je hd_disk_reset
    cmp ax, HD_MUX
    jne hd_search_dispatch
.identify:
    mov word [es:bp+HD_R_AX], HD_MUX+1
    mov word [es:bp+HD_R_CX], HD_ABI
    mov [es:bp+HD_R_ES], cs
    mov word [es:bp+HD_R_DI], hd_identity
.done:
    and word [es:bp+HD_R_FLAGS], 0fffeh
    clc
    ret

; AX is the owned verb, ES:BP the immutable caller frame except for outputs.
hd_path_dispatch:
    cmp ax, 110ch
    je hd_disk_space
    cmp ax, 1105h
    je .stat
    cmp ax, 110fh
    je .stat
    cmp byte [hd_writable], 0
    je hd_open_denied
    jmp hd_mutate_path
.stat:
    cmp byte [hd_latched], 0
    jne .latched
    call hd_verify_tables
    jc .latched
    mov al, 1                     ; STAT
    mov cx, [hd_generation]
    mov dx, [hd_generation+2]
    call hd_prepare
    call hd_copy_path
    jc hd_return_error
    call hd_submit
    jc hd_return_error
    cmp word [es:bp+HD_R_AX], 1105h
    jne .attrs
    cmp ax, 2                     ; absent final component is a missing dir
    je .not_dir
    test ax, ax
    jnz hd_return_error
    test byte [hd_packet+44], 10h
    jz .not_dir
    jmp hd_dispatch.done
.attrs:
    test ax, ax
    jnz hd_return_error
    mov ax, [hd_packet+44]
    mov [es:bp+HD_R_AX], ax
    mov ax, [hd_packet+46]
    mov [es:bp+HD_R_CX], ax
    mov ax, [hd_packet+48]
    mov [es:bp+HD_R_DX], ax
    mov ax, [hd_packet+42]
    mov [es:bp+HD_R_BX], ax
    mov ax, [hd_packet+40]
    mov [es:bp+HD_R_DI], ax
    jmp hd_dispatch.done
.not_dir:
    mov ax, 3
    jmp hd_return_error
.latched:
    mov ax, 31
hd_return_error:
    mov [es:bp+HD_R_AX], ax
    or word [es:bp+HD_R_FLAGS], 1
    clc                           ; consume the interrupt, not the DOS CF
    ret

hd_mutate_path:
    cmp byte [hd_latched], 0
    jne hd_file_fault
    call hd_verify_tables
    jc hd_file_fault
    mov ax, [es:bp+HD_R_AX]
    cmp ax, 1101h
    je .rmdir
    cmp ax, 1103h
    je .mkdir
    cmp ax, 110eh
    je .attr
    cmp ax, 1111h
    je .rename
    mov al, 16h                  ; UNLINK
    jmp .path
.rmdir:
    mov al, 15h
    jmp .path
.mkdir:
    mov al, 14h
    jmp .path
.attr:
    mov al, 18h
    jmp .path
.rename:
    mov al, 17h
.path:
    call hd_session_prepare
    call hd_copy_path
    jc hd_return_error
    test bx, bx
    jz hd_open_denied            ; mutations never target the root itself
    mov al, [hd_packet+5]
    cmp al, 16h
    je .unlink_packet
    cmp al, 17h
    je .rename_packet
    cmp al, 15h
    je .check_cwd
    cmp al, 18h
    jne hd_submit_status
    xor ax, ax
    mov al, [es:bp+HD_R_ARG]
    mov [hd_packet+44], ax
    jmp hd_submit_status
.check_cwd:
    push es
    les di, [hd_cds]
    add di, 3
    mov si, hd_packet+64
    mov cx, bx
    repe cmpsb
    jne .not_cwd
    cmp byte [es:di], 0
    jne .not_cwd
    pop es
    mov ax, 16                   ; cannot remove the drive's active directory
    jmp hd_return_error
.not_cwd:
    pop es
    jmp hd_submit_status
.rename_packet:
    mov si, hd_packet+64
    mov cx, bx
    call hd_path_has_meta
    jc hd_open_denied
    add bx, hd_packet+64
    push es
    les di, [hd_sda]
    mov di, [es:di+294h]          ; REN_WFP
    mov cx, 3
    call hd_dos_span
    jc .bad_rename
    cmp word [es:di+1], 5c3ah
    jne .bad_rename
    mov al, [hd_cds_image]
    cmp [es:di], al
    jne .cross_drive
    call hd_copy_relative
    pop es
    jc hd_return_error
    test bx, bx
    jz hd_open_denied
    mov si, [hd_packet+22]
    add si, hd_packet+64
    mov cx, bx
    call hd_path_has_meta
    jc hd_open_denied
    mov [hd_packet+24], bx
    add [hd_packet+26], bx
    jmp hd_submit_status
.bad_rename:
    pop es
    mov ax, 3
    jmp hd_return_error
.cross_drive:
    pop es
    mov ax, 17
    jmp hd_return_error
.unlink_packet:
    push es
    les di, [hd_sda]
    xor ax, ax
    mov al, [es:di+24dh]          ; SATTRIB (handle or normal/extended FCB)
    pop es
    and al, 3fh
    mov [hd_packet+44], ax
    mov si, hd_packet+64
    mov cx, bx
    call hd_path_has_meta
    jnc hd_submit_status
    call hd_make_sft_name        ; padded 8+3, BX = start of final component
    jc hd_return_error
    sub bx, hd_packet+64
    jz .pattern_root
    dec bx
.pattern_root:
    mov si, hd_packet+64
    mov cx, bx
    call hd_path_has_meta
    jc hd_open_denied
    mov [hd_packet+22], bx
    lea ax, [bx+11]
    mov [hd_packet+26], ax
    mov word [hd_packet+20], 11
    mov word [hd_packet+30], 1
    push es
    push ds
    pop es
    lea di, [bx+hd_packet+64]
    mov si, hd_open_name
    mov cx, 11
    rep movsb
    pop es
    jmp hd_submit_status

; Meta characters are single bytes only. The host validates canonical
; paths and the padded pattern before any filesystem lookup.
hd_path_has_meta:
    jcxz .literal
.next:
    lodsb
    cmp al, '*'
    je .meta
    cmp al, '?'
    je .meta
    call hd_is_lead
    jnc .advance
    dec cx
    jz .literal                  ; host will reject an incomplete pair
    inc si
.advance:
    loop .next
.literal:
    clc
    ret
.meta:
    stc
    ret

hd_submit_status:
    call hd_submit
    test ax, ax
    jnz hd_return_error
    jmp hd_dispatch.done

hd_disk_reset:
    cmp byte [hd_latched], 0
    jne .chain
    call hd_sweep_times
    cmp byte [hd_latched], 0
    jne .chain
    mov al, 12h                  ; FLUSH with token zero
    call hd_session_prepare
    call hd_submit
.chain:
    stc                          ; original register image / flags unchanged
    ret

; Convert u64 capacities to 512-byte sectors and the same DOS unit size.
hd_disk_space:
    cmp byte [hd_latched], 0
    jne hd_file_fault
    mov al, 2
    cmp byte [hd_writable], 0
    je .prepare
    mov al, 1ch
.prepare:
    call hd_session_prepare
    mov word [hd_packet+28], 16
    call hd_submit
    jc hd_return_error
    test ax, ax
    jnz hd_return_error
    mov cx, 9
.to_sectors:
    call .halve
    loop .to_sectors
    mov bx, 1
.units:
    mov ax, [hd_packet+66]
    or ax, [hd_packet+68]
    or ax, [hd_packet+70]
    jz .fits
    cmp bx, 64
    je .capped
    shl bx, 1
    call .halve
    jmp .units
.fits:
    mov dx, [hd_packet+64]
    jmp .return
.capped:
    mov dx, 0ffffh
.return:
    mov bh, 0f8h
    mov [es:bp+HD_R_AX], bx
    mov [es:bp+HD_R_BX], dx
    mov word [es:bp+HD_R_CX], 512
    mov word [es:bp+HD_R_DX], 0
    cmp byte [hd_writable], 0
    je .done
    mov ax, [hd_packet+74]
    or ax, [hd_packet+76]
    or ax, [hd_packet+78]
    mov ax, [hd_packet+72]
    jz .free
    mov ax, 0ffffh
.free:
    mov [es:bp+HD_R_DX], ax
.done:
    jmp hd_dispatch.done
.halve:
    shr word [hd_packet+78], 1
    rcr word [hd_packet+76], 1
    rcr word [hd_packet+74], 1
    rcr word [hd_packet+72], 1
    shr word [hd_packet+70], 1
    rcr word [hd_packet+68], 1
    rcr word [hd_packet+66], 1
    rcr word [hd_packet+64], 1
    ret

; Copy at most 127 canonical relative bytes from DOSGroup. Check each
; byte's span before consulting it; a path may end at a RAM boundary.
; Split only the fixed drive prefix here: the host parses CP932 components.
hd_copy_path:
    push es
    les di, [hd_sda]
    mov di, [es:di+292h]           ; WFP_START
    mov bx, hd_packet+64
    call hd_copy_relative
    pop es
    jc .done
    mov [hd_packet+22], bx
    mov [hd_packet+26], bx
.done:
    ret

; ES:DI canonical DOS path; BX destination. Return bytes in BX.
hd_copy_relative:
    mov si, bx
    add si, 127
    mov cx, 3
    call hd_dos_span
    jc .bad
    mov al, [hd_cds_image]
    cmp [es:di], al
    jne .bad
    cmp word [es:di+1], 5c3ah
    jne .bad
    add di, 3
    jz .bad
    mov cx, 1
.next:
    call hd_dos_span
    jc .bad
    mov al, [es:di]
    test al, al
    jz .complete
    cmp bx, si
    jae .bad
    mov [bx], al
    inc bx
    inc di
    jnz .next
.bad:
    mov ax, 3
    stc
    ret
.complete:
    sub bx, si
    add bx, 127
    clc
    ret

; Cached DOSGroup addresses were established with the public 65xx calls.
; Recheck the bytes before any path use; do not call DOS recursively.
hd_verify_tables:
    push es
    les di, [hd_file_case]
    cmp word [es:di], 128
    jne .bad
    add di, 2
    mov al, 80h
.case_byte:
    scasb
    jne .bad
    inc al
    jnz .case_byte
    les di, [hd_dbcs]
    cmp word [es:di], 6
    jne .bad
    cmp word [es:di+2], 9f81h
    jne .bad
    cmp word [es:di+4], 0fce0h
    jne .bad
    cmp word [es:di+6], 0
    jne .bad
    pop es
    clc
    ret
.bad:
    pop es
    stc
    ret

%include "hdwire.inc"
%include "hdpacket.inc"
%define HD_PROFILE_DEFER_TRANSIENT
%include "hdprofile.inc"
%include "hdfiles.inc"
%include "hdsearch.inc"

hd_identity db "HOSTDRV", HD_ABI
hd_generation dd 0
hd_cds dd 0
hd_drive db 0
hd_latched db 0
hd_writable db 0
hd_file_case dd 0
hd_dbcs dd 0
hd_saved_cds times 58h db 0
hd_cds_image:
    db "X:", 5ch, 0
    times 43h-4 db 0
    dw 0c000h
    dw hd_device, 0
    dd 0
    dw 0, 2
    db 4
    dw hd_ifs, 0
    dw 0
hd_ifs:
    dd -1
    db "HOSTDRV "
    dw 4800h, 0
    dd 0
    dw 0
hd_device:
    dd -1
    dw 0

hd_packet times 4160 db 0
hd_resident_end:
HD_RESIDENT_PARAGRAPHS equ (hd_resident_end-$$+100h+15)/16

; Exact opt-in (also required for uninstall). Optional single drive or /U.
transient:
    cld
    xor cx, cx
    mov cl, [80h]
    cmp cx, 127
    ja syntax_error
    mov si, 81h
    mov di, optin
    call skip_spaces
    mov bx, 5
.optin:
    jcxz refuse_near
    lodsb
    cmp al, [di]
    jne refuse_near
    inc di
    dec cx
    dec bx
    jnz .optin
    mov byte [requested], 0ffh
    jcxz options_done
    cmp byte [si], " "
    jne refuse_near
    call skip_spaces
    jcxz options_done
    cmp cx, 2
    jb refuse_near
    lodsw
    sub cx, 2
    cmp ax, "/U"
    jne .drive
    mov byte [remove], 1
    jmp .trailing
.drive:
    cmp ah, ":"
    jne refuse_near
    and al, 0dfh
    sub al, "A"
    cmp al, 26
    jae refuse_near
    mov [requested], al
.trailing:
    call skip_spaces
    jcxz options_done
refuse_near:
    jmp syntax_error

skip_spaces:
    jcxz .done
    cmp byte [si], " "
    jne .done
    inc si
    dec cx
    jmp skip_spaces
.done:
    ret

options_done:
    mov byte [diagnostic_stage], 9  ; accepted /VAEG; check BMS overlap
    cmp byte [remove], 0
    jne .profile
    ; Include the PSP and all paragraphs kept by INT 21h/31h. The
    ; exclusive end may touch 8000h, but no retained byte may enter BMS.
    mov ax, cs
    cmp ax, 0a000h
    jae .profile
    add ax, HD_RESIDENT_PARAGRAPHS
    cmp ax, 8000h
    jbe .profile
    mov dx, refused_bms
    mov al, 1
    jmp emit
.profile:
    mov byte [diagnostic_stage], 2
    call hd_profile
    mov dx, refused_profile
    jc refuse_with_notice
    mov byte [diagnostic_stage], 3
    push ds
    pop es
    mov di, hd_packet
    mov cx, 4160
    call hd_dos_span
    mov dx, refused_packet_memory
    jc refuse_with_notice
    mov ax, HD_MUX
    mov bx, HD_TAG
    int 2fh
    mov byte [diagnostic_stage], 4
    cmp byte [remove], 0
    je .presence
    mov byte [diagnostic_stage], 10
.presence:
    call check_install_presence
    jc refuse_with_notice
    cmp byte [remove], 0
    jne uninstall
    call check_install_redirector
    mov dx, refused_redirector
    jc refuse_with_notice
    mov byte [diagnostic_stage], 5
    call check_install_nls
    mov dx, refused_nls
    jc refuse_with_notice
    mov byte [diagnostic_stage], 6
    mov al, [requested]
    call pick_install_cds
    jc refuse_with_notice
    mov [hd_cds], di
    mov [hd_cds+2], es
    mov [hd_drive], al
    add al, "A"
    mov [hd_cds_image], al
    mov [hd_cds_image+47h], cs
    mov [hd_cds_image+54h], cs

    mov byte [diagnostic_stage], 7
    mov ax, [2ch]
    test ax, ax
    jz .environment_done
    mov es, ax
    mov ah, 49h
    int 21h
    mov dx, refused_environment
    jc refuse_with_notice
    mov word [2ch], 0
.environment_done:
    pushf
    cli
    call recheck_install_cds
    jc .drive_failed
    call hd_discover
    jc .host_failed
    xor ax, ax
    mov es, ax
    mov ax, [es:HD_VECTOR]
    mov [hd_previous], ax
    mov ax, [es:HD_VECTOR+2]
    mov [hd_previous+2], ax
    popf

    ; QUERY supplies both the generation and immutable access mode. The
    ; DOS stdout call may abort via INT 23h/24h, so no ATTACH or guest
    ; publication is allowed until it returns and we revalidate the slot.
    call query_and_show_install_notice
    jc query_refused

    pushf
    cli
    mov byte [diagnostic_stage], 8
    ; DOS/redirector probes can run code themselves. Refresh their results
    ; first, then do the final CDS and vector checks without further DOS calls.
    call hd_profile
    jc .failed
    call check_install_nls
    jc .failed
    mov ax, HD_MUX
    mov bx, HD_TAG
    int 2fh
    call check_install_presence
    jc .presence_failed
    call check_install_redirector
    jc .failed
    cli
    cld
    call recheck_install_cds
    jc .drive_failed
    xor ax, ax
    mov es, ax
    mov ax, [es:HD_VECTOR]
    cmp ax, [hd_previous]
    jne .failed
    mov ax, [es:HD_VECTOR+2]
    cmp ax, [hd_previous+2]
    jne .failed
    call hd_discover
    jc .host_failed
    mov cx, [hd_generation]
    mov dx, [hd_generation+2]
    mov al, 0ah
    call hd_prepare
    call hd_submit
    jc .attach_ambiguous
    test ax, ax
    jnz .host_failed

    ; No DOS calls or other fallible operations between ATTACH and publication.
    push ds
    lds si, [hd_cds]
    push cs
    pop es
    mov di, hd_saved_cds
    mov cx, HD_CDS_SIZE
    rep movsb
    pop ds
    les di, [hd_cds]
    mov si, hd_cds_image
    mov cx, HD_CDS_SIZE
    rep movsb
    xor ax, ax
    mov es, ax
    mov word [es:HD_VECTOR], hd_interrupt
    mov [es:HD_VECTOR+2], cs
    popf
    mov ax, 3100h
    mov dx, HD_RESIDENT_PARAGRAPHS
    int 21h                       ; this DOS profile does not return
    ; Unexpected return: do not leave the hook pointing into this block
    ; when DOS frees it. Leave the host guard in place for a full reset.
    push cs
    pop ds
    pushf
    cli
    cld
    call restore_publication
    popf
    mov byte [diagnostic_stage], 12
    jmp recovery
.attach_ambiguous:
    popf
    mov byte [diagnostic_stage], 0
    cmp byte [hd_host_denied], 0
    jne recovery
    mov byte [diagnostic_stage], 11  ; missing or invalid ATTACH reply
    jmp recovery
.failed:
    mov dx, refused_recheck
.presence_failed:
    popf
    jmp refuse_with_notice
.drive_failed:
    popf
    mov byte [diagnostic_stage], 6
    jmp refuse_with_notice
.host_failed:
    popf
host_refused:
    ; The host already recorded the channel or request refusal. Don't
    ; overwrite it with a guest preflight stage.
    mov byte [diagnostic_stage], 0
host_refused_notice:
    mov dx, host_refused_message
    jmp refuse_with_notice
query_refused:
    cmp byte [diagnostic_stage], 1
    je host_refused_notice
    jmp host_refused

; AX is the multiplex probe result. Preserve it and the identity registers
; for uninstall. On CF=1, DX names the message for the requested operation.
check_install_presence:
    cmp byte [remove], 0
    jne .remove
    cmp ax, HD_MUX+1
    mov dx, already_installed
    je .failed
    clc
    ret
.remove:
    cmp ax, HD_MUX+1
    mov dx, not_installed
    jne .failed
    clc
    ret
.failed:
    stc
    ret

; Same CDS safety checks for either selection mode. Report exhaustion or
; include the requested letter in the specific refusal for an explicit drive.
pick_install_cds:
    mov dx, no_free_drive
    cmp al, 0ffh
    jne .explicit
    jmp hd_pick_cds
.explicit:
    mov ah, al
    add ah, 'A'
    mov [beyond_lastdrive_letter], ah
    mov [drive_in_use_letter], ah
    mov dx, beyond_lastdrive
    cmp al, [hd_cds_count]
    jae .out_of_range
    call hd_pick_cds
    mov dx, drive_in_use
    ret
.out_of_range:
    stc
    ret

check_install_redirector:
    mov ax, 1100h
    int 2fh
    test al, al
    jnz .bad
    clc
    ret
.bad:
    stc
    ret

; The original letter must still be available at the original address.
; CF=1 and DX=refusal notice on failure.
recheck_install_cds:
    mov al, [hd_drive]
    call pick_install_cds
    jc .done
    mov dx, refused_cds_changed
    cmp di, [hd_cds]
    jne .bad
    mov ax, es
    cmp ax, [hd_cds+2]
    jne .bad
.done:
    ret
.bad:
    stc
    ret

query_and_show_install_notice:
    pushf
    cli
    xor ax, ax
    xor cx, cx
    xor dx, dx
    call hd_prepare
    call hd_submit_once           ; QUERY only, no attachment or rollback
    jnc .status
    cmp byte [hd_host_denied], 0
    jne .failed
    mov byte [diagnostic_stage], 1  ; missing or invalid QUERY reply
    jmp .failed
.status:
    test ax, ax
    jnz .failed
    mov ax, [hd_packet+8]
    mov [hd_generation], ax
    mov ax, [hd_packet+10]
    mov [hd_generation+2], ax
    mov al, [hd_packet+38]
    and al, 6
    mov [hd_writable], al
    popf
    call show_install_notice
    clc
    ret
.failed:
    popf
    stc
    ret

show_install_notice:
    mov al, [hd_drive]
    add al, 'A'
    mov dx, installed_ro
    mov [installed_ro_letter], al
    cmp byte [hd_writable], 0
    je .print
    mov dx, installed_rw
    mov [installed_rw_letter], al
.print:
    jmp print_message

uninstall:
    mov byte [diagnostic_stage], 10
    cmp cx, HD_ABI
    jne uninstall_refused
    cmp di, hd_identity
    jne uninstall_refused
    mov di, 100h
    mov cx, hd_resident_end-$$
    call hd_dos_span
    jc uninstall_refused
    mov di, hd_identity
    mov si, hd_identity
    mov cx, 8
    repe cmpsb
    jne uninstall_refused
    mov [tsr_segment], es
    mov al, [es:hd_drive]
    cmp al, [hd_default]
    je uninstall_refused
    cmp al, [hd_physical]
    jb uninstall_refused
    cmp al, [hd_cds_count]
    jae uninstall_refused
    call hd_check_dependencies
    jc uninstall_refused
    mov cl, HD_CDS_SIZE
    mul cl
    add ax, [hd_cds_base]
    cmp ax, [es:hd_cds]
    jne uninstall_refused
    mov ax, [hd_cds_base+2]
    cmp ax, [es:hd_cds+2]
    jne uninstall_refused

    pushf
    cli
    xor ax, ax
    mov es, ax
    cmp word [es:HD_VECTOR], hd_interrupt
    jne .not_top
    mov ax, [tsr_segment]
    cmp [es:HD_VECTOR+2], ax
    jne .not_top
    push ds
    mov ds, ax
    cmp byte [hd_resident_busy], 0
    jne .restore_ds
    cmp byte [hd_busy], 0
    jne .restore_ds
    cmp byte [hd_latched], 0
    jne .restore_ds
    cmp byte [hd_file_count], 0
    jne .restore_ds
    les di, [hd_cds]
    mov al, [hd_cds_image]
    cmp [es:di], al
    jne .restore_ds
    cmp word [es:di+1], 5c3ah
    jne .restore_ds
    add di, 43h
    mov si, hd_cds_image+43h
    mov cx, HD_CDS_SIZE-43h
    repe cmpsb
    jne .restore_ds
    call hd_drain_searches
    jc .restore_ds
    mov cx, [hd_generation]
    mov dx, [hd_generation+2]
    pop ds
    mov [hd_generation], cx
    mov [hd_generation+2], dx
    mov al, 0bh
    call hd_prepare
    call hd_submit
    jc .detach_ambiguous
    test ax, ax
    jz .revoked
    ; This host's validated DETACH for our former generation returns 21
    ; if there is no live attachment (e.g. after a warm reset).
    cmp ax, 21
    jne .blocked
.revoked:
    push ds
    mov ds, [tsr_segment]
    call restore_publication
    pop ds
    popf
    mov es, [tsr_segment]
    mov ah, 49h
    int 21h
    jc recovery
    mov al, 0ch
    mov cx, [hd_generation]
    mov dx, [hd_generation+2]
    call hd_prepare
    call hd_submit
    jc recovery
    test ax, ax
    jnz recovery
    mov dx, removed
    xor al, al
    jmp emit
.detach_ambiguous:
    mov es, [tsr_segment]
    mov byte [es:hd_latched], 1
    jmp .blocked
.restore_ds:
    pop ds
.blocked:
    popf
    jmp recovery
.not_top:
    popf
uninstall_refused:
    mov dx, refused_uninstall
    jmp refuse_with_notice

; Use DOS's public profile queries only in transient context. The installed
; tables must live in the profile's DOSGroup, not an external provider.
check_install_nls:
    mov ax, 6601h
    int 21h
    jc .bad
    cmp bx, 932
    jne .bad
    cmp dx, 932
    jne .bad
    mov ax, 6504h
    call .query
    jc .bad
    mov cx, 130
    call hd_dos_span
    jc .bad
    mov [hd_file_case], di
    mov [hd_file_case+2], es
    mov ax, 6507h
    call .query
    jc .bad
    mov cx, 8
    call hd_dos_span
    jc .bad
    mov [hd_dbcs], di
    mov [hd_dbcs+2], es
    cld
    jmp hd_verify_tables
.query:
    push ds
    pop es
    mov di, nls_reply
    mov [di], byte 0
    mov bl, al
    push bx
    mov bx, 0ffffh
    mov dx, bx
    mov cx, 5
    int 21h
    pop bx
    jc .bad
    cmp cx, 5
    jne .bad
    cmp [nls_reply], bl
    jne .bad
    les di, [nls_reply+1]
    mov ax, es
    cmp ax, [hd_sda+2]
    jne .bad
    clc
    ret
.bad:
    stc
    ret

; DS=resident segment, IF masked. Restore the saved image and old vector.
restore_publication:
    les di, [hd_cds]
    mov si, hd_saved_cds
    mov cx, HD_CDS_SIZE
    rep movsb
    xor ax, ax
    mov es, ax
    mov ax, [hd_previous]
    mov [es:HD_VECTOR], ax
    mov ax, [hd_previous+2]
    mov [es:HD_VECTOR+2], ax
    ret

syntax_error:
    mov dx, usage
refuse_with_notice:
    mov al, 1
    jmp emit
recovery:
    mov dx, reset_required
    mov al, 2
emit:
    push ax
    test al, al
    jz .print
    cmp byte [diagnostic_stage], 0
    je .print
    push dx
    call report_dos_refusal
    pop dx
.print:
    call print_message
    pop ax
    mov ah, 4ch
    int 21h

; DOS stdout, also used by the pre-ATTACH success notice.
print_message:
    push ds
    mov ah, 09h
    int 21h
    pop ds
    ret

; Called only after accepting /VAEG, and send the stage only to vaeg's
; recognized NP2 channel. Preserve the status and message in emit.
report_dos_refusal:
    pushf
    cli
    cld
    mov si, hd_np2
    call hd_command
    mov si, hd_np2
    mov cx, 4
    call hd_expect
    jc .done
    mov dx, 07edh
    mov al, [diagnostic_stage]
    out dx, al
    xor al, al
    out dx, al
    out dx, al
    out dx, al
    mov si, diagnostic_command
    call hd_command
.done:
    popf
    ret

optin db '/VAEG'
diagnostic_command db 'hostdrv.d1',0
diagnostic_stage db 0
requested db 0
remove db 0
tsr_segment dw 0
nls_reply times 5 db 0
installed_ro db 'HOSTDRV: '
installed_ro_letter db '?: is the host folder (read-only)',13,10,'$'
installed_rw db 'HOSTDRV: '
installed_rw_letter db '?: is the host folder (writable)',13,10,'$'
removed db 'HOSTDRV removed',13,10,'$'
usage db 'Usage: HOSTDRV /VAEG [X:] or HOSTDRV /VAEG /U',13,10,'$'
host_refused_message db 'HOSTDRV: host refused the folder (see vaeg HOSTDRV dialog)',13,10,'$'
no_free_drive db 'HOSTDRV: no free drive letter; raise LASTDRIVE in CONFIG.SYS',13,10,'$'
beyond_lastdrive db 'HOSTDRV: '
beyond_lastdrive_letter db '?: is beyond LASTDRIVE; raise LASTDRIVE in CONFIG.SYS',13,10,'$'
drive_in_use db 'HOSTDRV: '
drive_in_use_letter db '?: is in use or reserved',13,10,'$'
already_installed db 'HOSTDRV: already installed',13,10,'$'
not_installed db 'HOSTDRV: not installed',13,10,'$'
refused_profile db 'HOSTDRV: unsupported DOS profile; MS-DOS 4.0 VA is required',13,10,'$'
refused_packet_memory db 'HOSTDRV: packet buffer is outside supported DOS memory',13,10,'$'
refused_redirector db 'HOSTDRV: DOS redirector is unavailable',13,10,'$'
refused_nls db 'HOSTDRV: DOS filename character tables are incompatible',13,10,'$'
refused_environment db 'HOSTDRV: could not release its DOS environment',13,10,'$'
refused_recheck db 'HOSTDRV: DOS redirector or tables changed during installation',13,10,'$'
refused_cds_changed db 'HOSTDRV: DOS drive table changed during installation',13,10,'$'
refused_uninstall db 'HOSTDRV: cannot safely uninstall the resident driver',13,10,'$'
refused_bms db 'HOSTDRV refused: resident image overlaps BMS; free low memory or load HOSTDRV earlier',13,10,'$'
reset_required db 'HOSTDRV transaction or cleanup not confirmed; full reset required',13,10,'$'

hd_emit_profile_probe
hd_emit_profile_install

%if hd_resident_end-$$+100h > 12288
    %error HOSTDRV resident footprint exceeds 12 KiB
%endif
