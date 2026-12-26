; Copyright (c) 2026 UME-3
;
; Redistribution and use in source and binary forms, with or without
; modification, are permitted provided that the following conditions are met:
; 1. Redistributions of source code must retain the above copyright notice,
;    this list of conditions and the following disclaimer.
; 2. Redistributions in binary form must reproduce the above copyright
;    notice, this list of conditions and the following disclaimer in the
;    documentation and/or other materials provided with the distribution.
;
; THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
; WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
; MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
; EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
; SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
; TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
; PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
; LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
; NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
; SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
;
; SGPROP.COM: Boolean operations of the SGP's 1-bpp source expansion.
;
; One BITBLT per operation expands a 16-pixel pattern (F0F0h) to 4, 8 or
; 16 bpp over a destination of 5555h words with the colour 3333h. Each
; result word is one hex digit repeated: for a set source bit S=3 and D=5,
; so 3 = S, 5 = D, 6 = S xor D, 1 = S and D, 7 = S or D; for a clear bit
; S=0. The sixteen digits of a line are operations 0 to F. "." marks a
; word whose digits differ. The destination is a buffer in main RAM (M) or
; 64 bytes at the end of graphics memory (G), read back by the SGP and
; restored afterwards.
; The rows marked P use PATBLT instead of BITBLT, for 16 bpp only.
; The same text is written to SGPROP.TXT on the current drive.
; Build: nasm -f bin -o SGPROP.COM sgprop.asm
;
; Origin: attached by ume-3 to vaeg issue #99. Changed for M211 (Nakata
; Maho, 2026): the result file, the PATBLT rows and the closing message.

bits 16
cpu 186
org 0x100

%define WORK    0x4000                 ; SGP work area
%define LIST    0x4040                 ; command list
%define SRC     0x4100                 ; 1-bpp pattern
%define FILL    0x4140                 ; 32 words 5555h
%define BUF     0x41c0                 ; destination and read-back
%define SAVE    0x4240
%define TEXT    0x4400                 ; copy of the text shown
%define GV_LO   0xffc0                 ; SGP address 23FFC0h
%define GV_HI   0x0023

start:
        push    cs
        pop     ds
        push    cs
        pop     es
        cld
        mov     si, title
        call    puts
        push    ds
        mov     ax, 0xf000
        mov     ds, ax
        mov     ax, [0xfffe]
        pop     ds
        call    puthex
        mov     si, head
        call    puts

        mov     di, SRC
        mov     ax, 0xf0f0             ; stored high byte first: 1111 0000 ...
        stosw
        mov     di, FILL
        mov     cx, 32
        mov     ax, 0x5555
        rep     stosw

        mov     byte [ingv], 0
        call    all_modes
        call    pattern_modes
        call    list_begin             ; save the graphics-memory words
        call    src_gv
        mov     ax, SAVE
        call    dst_main
        call    copy_run
        mov     byte [ingv], 1
        call    all_modes
        call    pattern_modes
        call    list_begin             ; and put them back
        mov     ax, SAVE
        call    src_main
        call    dst_gv
        call    copy_run
        jmp     save_text

pattern_modes:
        mov     word [command], 8      ; PATBLT
        mov     word [depth], 3
        jmp     all_modes.depth
all_modes:
        mov     word [command], 7      ; BITBLT
        mov     word [depth], 1        ; 1 = 4 bpp, 2 = 8 bpp, 3 = 16 bpp
.depth: mov     word [tp], 0
.tp:    mov     word [op], 0
.op:    call    one
        inc     word [op]
        cmp     word [op], 16
        jb      .op
        mov     al, 'M'
        cmp     byte [ingv], 0
        je      .m
        mov     al, 'G'
.m:     call    putc
        mov     al, ' '
        cmp     word [command], 8
        jne     .b
        mov     al, 'P'
.b:     call    putc
        mov     bx, [depth]
        dec     bx
        shl     bx, 1
        mov     si, [depth_text + bx]
        call    puts
        mov     al, [tp + 1]
        add     al, '0'
        call    putc
        mov     si, one_text
        call    puts
        mov     si, res1
        call    put16
        mov     si, zero_text
        call    puts
        mov     si, res0
        call    put16
        mov     si, crlf
        call    puts
        add     word [tp], 0x100
        cmp     word [tp], 0x200
        jb      .tp
        inc     word [depth]
        cmp     word [depth], 4
        jb      .depth
        ret

; One expansion; the digits for set and clear bits go to res1/res0.
one:
        call    list_begin             ; fill the destination
        mov     ax, FILL
        call    src_main
        call    dst_sel
        call    copy_run

        call    list_begin
        mov     ax, 6
        stosw
        mov     ax, 0x3333
        stosw
        mov     ax, 4                  ; source: 1 bpp, 16 x 1
        stosw
        xor     ax, ax
        stosw
        mov     ax, 16
        stosw
        mov     ax, 1
        stosw
        mov     ax, 4
        stosw
        mov     ax, SRC
        call    stos_phys
        mov     ax, 5                  ; destination
        stosw
        mov     ax, [depth]
        stosw
        mov     ax, 16
        stosw
        mov     ax, 1
        stosw
        mov     ax, 64
        stosw
        call    stos_dest
        mov     ax, [command]
        stosw
        mov     ax, [tp]
        or      ax, [op]
        stosw
        call    list_run

        cmp     byte [ingv], 0
        je      .read
        call    list_begin
        call    src_gv
        mov     ax, BUF
        call    dst_main
        call    copy_run
.read:  mov     bx, [op]
        mov     al, [BUF]              ; first pixels: set bits
        call    digit
        mov     [res1 + bx], al
        ; first clear bit: pixel 4, byte 2, 4 or 8
        mov     cx, [depth]
        mov     si, 1
        shl     si, cl
        mov     al, [BUF + si]
        call    digit
        mov     [res0 + bx], al
        ret

; AL = byte -> hex digit, or "." when its two digits differ.
digit:
        mov     ah, al
        shr     ah, 4
        and     al, 15
        cmp     al, ah
        mov     al, '.'
        jne     .r
        mov     al, ah
        call    hexdig
.r:     ret

; ---- command lists
list_begin:
        mov     di, LIST
        mov     ax, 3
        stosw
        mov     ax, WORK
        jmp     stos_phys

; 32 words as 16 bpp, one line.
stos_area:
        stosw
        mov     ax, 3
        stosw
        mov     ax, 32
        stosw
        mov     ax, 1
        stosw
        mov     ax, 64
        stosw
        ret
src_main:
        push    ax
        mov     ax, 4
        call    stos_area
        pop     ax
        jmp     stos_phys
src_gv: mov     ax, 4
        call    stos_area
        jmp     stos_gv
dst_main:
        push    ax
        mov     ax, 5
        call    stos_area
        pop     ax
        jmp     stos_phys
dst_gv: mov     ax, 5
        call    stos_area
        jmp     stos_gv
dst_sel:
        mov     ax, 5
        call    stos_area
stos_dest:
        cmp     byte [ingv], 0
        jne     stos_gv
        mov     ax, BUF
; AX = offset in this segment: store its physical address.
stos_phys:
        push    dx
        push    bx
        mov     bx, ax
        mov     ax, cs
        mov     dx, ax
        shr     dx, 12
        shl     ax, 4
        add     ax, bx
        adc     dx, 0
        stosw
        mov     ax, dx
        stosw
        pop     bx
        pop     dx
        ret
stos_gv:
        mov     ax, GV_LO
        stosw
        mov     ax, GV_HI
        stosw
        ret

copy_run:
        mov     ax, 7
        stosw
        mov     ax, 5
        stosw
list_run:
        mov     ax, 1
        stosw
        cli
        mov     dx, 0x153              ; SGP on (single-plane access)
        in      al, dx
        mov     [saved_map], al
        or      al, 0x10
        out     dx, al
        sti
        mov     ax, cs
        mov     bx, ax
        shr     bx, 12
        shl     ax, 4
        add     ax, LIST
        adc     bx, 0
        mov     dx, 0x500
        out     dx, ax
        add     dx, 2
        mov     ax, bx
        out     dx, ax
        mov     dx, 0x504
        xor     al, al
        out     dx, al
        mov     dx, 0x506
        mov     al, 1
        out     dx, al
        xor     cx, cx
.poll:  in      al, dx
        test    al, 1
        jz      .idle
        loop    .poll
.idle:  cli
        mov     dx, 0x153
        mov     al, [saved_map]
        out     dx, al
        sti
        ret

; ---- text output (INT 83h)
put16:
        mov     cx, 16
.c:     lodsb
        call    putc
        loop    .c
        ret
puthex:
        mov     cx, 4
.n:     rol     ax, 4
        push    ax
        and     al, 15
        call    hexdig
        call    putc
        pop     ax
        loop    .n
        ret
hexdig:
        cmp     al, 10
        jb      .d
        add     al, 7
.d:     add     al, '0'
        ret
puts:
        lodsb
        test    al, al
        jz      .r
        call    putc
        jmp     puts
.r:     ret
putc:
        push    ax
        push    dx
        push    bx
        mov     bx, [text_end]
        mov     [bx], al
        inc     word [text_end]
        pop     bx
        xor     ah, ah
        mov     dx, ax
        int     0x83
        pop     dx
        pop     ax
        ret

; Write everything shown so far to SGPROP.TXT and say whether it worked.
save_text:
        mov     dx, [text_end]
        sub     dx, TEXT
        mov     [text_size], dx
        mov     ah, 0x3c
        xor     cx, cx
        mov     dx, file_name
        int     0x21
        jc      .bad
        mov     bx, ax
        mov     ah, 0x40
        mov     cx, [text_size]
        mov     dx, TEXT
        int     0x21
        jc      .bad
        cmp     ax, [text_size]
        jne     .bad
        mov     ah, 0x3e
        int     0x21
        jc      .bad
        mov     si, saved_text
        jmp     .say
.bad:   mov     si, error_text
.say:   call    puts
        mov     ax, 0x4c00
        int     0x21

file_name:      db 'SGPROP.TXT', 0
saved_text:     db 'SAVED: SGPROP.TXT', 13, 10, 0
error_text:     db 'SAVE ERROR: please photograph this screen', 13, 10, 0
text_end:       dw TEXT
text_size:      dw 0
command:        dw 7
title:          db 'SGPROP: 1bpp expansion, S=3 D=5   F000:FFFE=', 0
head:           db 13, 10, 'dest bpp TP  bit=1 op0..F         bit=0 op0..F', 13, 10, 0
depth_text:     dw t4, t8, t16
t4:             db '   4   ', 0
t8:             db '   8   ', 0
t16:            db '  16   ', 0
one_text:       db '  ', 0
zero_text:      db '  ', 0
crlf:           db 13, 10, 0
res1:           times 16 db 0
res0:           times 16 db 0
depth:          dw 0
tp:             dw 0
op:             dw 0
ingv:           db 0
saved_map:      db 0
