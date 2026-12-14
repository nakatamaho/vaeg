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


; Patch for the pinned LSX-Dodgers 1.64 system (LD88.BIN), assembled into
; the zero padding of its INIT area (D87Fh-D905h), which runs once at boot
; and becomes TPA afterwards. build.py places it and redirects INIT here.
newscr: equ 0c158h              ; screen without high-speed RAM, 25 x 120 bytes
newcode: equ 0cd10h             ; console code (2F0h bytes), every mode;
                                ; the stack from D107h grows below D100h
bdos: equ 0d906h
    org 0d87fh
; Replaces IN A,(32h) / AND 0EFh / OUT (32h),A at the start of INIT.
; Writes the complement of main RAM F3C8h through the TMODE=0 view: if
; main RAM changes, there is no high-speed text RAM (fast = 0).
detect:
    in a,(32h)
    or 10h
    out (32h),a
    ld hl,0f3c8h
    ld b,(hl)
    and 0efh
    out (32h),a
    ld a,b
    cpl
    ld (hl),a
    ld c,a
    in a,(32h)
    or 10h
    out (32h),a
    ld a,(hl)
    ld (hl),b
    sub c                       ; 0 with one RAM; 2B+1, never 0, with two
    ld (fast),a
    in a,(32h)
    and 0efh
    out (32h),a
    ret
; HL = the new TPA end: below the console code, or below the screen.
tpatop:
    ld hl,newcode-3
    ld a,(fast)
    or a
    ret nz
    ld hl,newscr-3
    ret
; Replaces LD HL,0F3C8H (screen clear, DMA address and TVRAMTOP).
scrtop:
    ld hl,0f3c8h
    ld a,(fast)
    or a
    ret nz
    ld hl,newscr
    ret
; Replaces LD HL,BDOS with A = C3h (JP). Writes JP BDOS at the new TPA end.
bdostop:
    push af
    call tpatop
    pop af
    push hl
    ld (hl),a
    inc hl
    ld (hl),bdos&255
    inc hl
    ld (hl),bdos/256
    pop hl
    ret
fast: db 0
