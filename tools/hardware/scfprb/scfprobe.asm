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
;
; SCFPRB (M208): F bits 5 and 3 after SCF/CCF/CPL on the main CPU.
; Loaded by N88-BASIC at C000h; mode at C1FFh (0 = DI, 1 = EI).
; For each of 9 routines and 16 (A, F) pairs, runs 64 times:
; result F of the first run at C300h + 16*routine + pair,
; 1 at C400h + ... when any run differed from the first.
; Routines 7 and 8 repeat ZEXALL's sequence: POP AF, LD SP,(nn), then
; SCF or CCF.
; Pair k: A = atab[k / 4], F = ftab[k mod 4].
mode:   equ 0c1ffh
        org 0c000h
        ld a,(mode)
        or a
        jr nz,useei
        di
        jr go
useei:  ei
go:     ld ix,0c300h
        ld iy,0c400h
        ld e,0
iloop:  ld d,0
cloop:  ld a,d
        rrca
        rrca
        and 3
        ld hl,atab
        call index
        ld (aval),a
        ld a,d
        and 3
        ld hl,ftab
        call index
        ld (fval),a
        call once
        ld a,c
        ld (ix+0),a
        ld (iy+0),0
        ld a,63
rep:    ld (count),a
        call once
        ld a,c
        cp (ix+0)
        jr z,same
        ld (iy+0),1
same:   ld a,(count)
        dec a
        jr nz,rep
        inc ix
        inc iy
        inc d
        ld a,d
        cp 16
        jr nz,cloop
        inc e
        ld a,e
        cp 9
        jr nz,iloop
        ei
        ret
; A = (HL + A)
index:  add a,l
        ld l,a
        ld a,h
        adc a,0
        ld h,a
        ld a,(hl)
        ret
; one run of routine E with (aval, fval); result F in C
once:   push de
        ld a,e
        add a,a
        ld hl,rtab
        add a,l
        ld l,a
        ld a,h
        adc a,0
        ld h,a
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld a,(aval)
        ld b,a
        ld a,(fval)
        ld c,a
        call jphl
        pop de
        ret
jphl:   jp (hl)
r0:     push bc
        pop af
        scf
        push af
        pop bc
        ret
r1:     push bc
        pop af
        ccf
        push af
        pop bc
        ret
r2:     push bc
        pop af
        scf
        scf
        push af
        pop bc
        ret
r3:     push bc
        pop af
        ccf
        ccf
        push af
        pop bc
        ret
r4:     push bc
        pop af
        cpl
        push af
        pop bc
        ret
r5:     push bc
        pop af
        nop
        scf
        push af
        pop bc
        ret
r6:     push bc
        pop af
        nop
        ccf
        push af
        pop bc
        ret
r7:     ld (spv),sp
        push bc
        pop af
        ld sp,(spv)
        scf
        push af
        pop bc
        ret
r8:     ld (spv),sp
        push bc
        pop af
        ld sp,(spv)
        ccf
        push af
        pop bc
        ret
rtab:   dw r0,r1,r2,r3,r4,r5,r6,r7,r8
atab:   db 00h,08h,20h,28h
ftab:   db 00h,08h,20h,28h
aval:   db 0
fval:   db 0
count:  db 0
spv:    dw 0
