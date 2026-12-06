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

; Track 0 sector 1. Both C000h and C003h are entry points.
monitor_sectors: equ 8

    org 0c000h
    jp entry
entry:
    di
    xor a
    out (53h),a             ; unmask text before any IPL error
    ld sp,0be00h
    ; Snapshot inputs before changing memory mapping.
    in a,(30h)
    ld (0be00h),a
    in a,(31h)
    ld (0be01h),a
    in a,(6eh)
    ld (0be02h),a
    xor a
    out (0e2h),a
    out (35h),a
    out (5fh),a
    ld a,3
    out (31h),a
    in a,(32h)
    and 0efh
    out (32h),a
    ld a,91h
    out (0ffh),a
    ld a,2
    call command
    ; Count, drive, linear track, first sector.
    ld a,monitor_sectors
    call send
    ld a,0
    call send
    ld a,0
    call send
    ld a,2
    call send
    call status
    ld a,3
    call command
    ld hl,0c100h
    ld bc,monitor_sectors*256
load:
    call recv
    ld (hl),a
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,load
    jp 0c100h
status_error:
io_error:
    ld a,91h
    out (0ffh),a
    ld hl,error_text
    ld de,0f3c8h
    ld bc,error_end-error_text
    ldir
stop:
    jr stop
error_text:
    db "IPL ERROR"
error_end:
    include "ppi.asm"
