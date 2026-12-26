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

; Called with DI, SP in 96xx-97xx. No access to the return address until
; after restoring WK31. The mkII path never selects an extension bank.
    org 8400h
if r1
    jr capture
    jr capture_v2         ; 8402h, confirmed MA/VA family in V2 only
capture:
    ; B selects only the CPU-family path: 2 = common, 3 = VA family.
    ld a,b
else
    ld a,(0a82bh)
    ld b,a
endif
    cp 2
    jr z,basic
    in a,(32h)
    ld (0a83fh),a
    ld a,b
    cp 3
    jr c,basic
    in a,(71h)
    push af
    ld a,0ffh
    out (71h),a
basic:
    ld a,22h             ; both pinned INITs set WK31 to 22h
    nop                   ; preserve overlay length and timed code addresses
    push af
    and 0f9h
    out (31h),a
    ld hl,(79d5h)
    ld (0a842h),hl
    ld hl,(79d7h)
    ld (0a844h),hl
    ld a,b
    cp 3
    jr c,restore
    ld a,(0a83fh)
    and 0fch
    out (32h),a
    ld a,0feh
    out (71h),a
    ld a,(7377h)
    ld (0a846h),a
    ld a,0ffh
    out (71h),a
    ld a,(0a83fh)
    out (32h),a
restore:
    pop af
    out (31h),a
    ld a,b
    cp 3
    ret c
    pop af
    out (71h),a
    ret
if r1
capture_v2:
    ; Original 32h already saved at REC+63. Disable before changing banks.
    in a,(71h)
    push af
    ld a,0ffh
    out (71h),a
    ld a,20h
    out (31h),a
    ld a,(0a83fh)
    and 0fch
    or 2
    out (32h),a
    ld a,0feh
    out (71h),a
    ld hl,(6fa5h)
    ld (0a83ah),hl        ; REC+58..59, unused high half of presence
    ld a,(6fa7h)
    ld (0a86fh),a         ; REC+111, just past R2 J masks
    ld a,0ffh
    out (71h),a
    ld a,(0a83fh)
    out (32h),a
    ld a,22h
    out (31h),a
    pop af
    out (71h),a
    ret
endif
