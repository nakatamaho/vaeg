; Copyright (c) 2026 UME-3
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
; SGPROP2.COM: the old destination in SGP transfers with transparency.
;
; SGPROP showed that a 1-bpp source expanded with TP=1 takes the old
; destination as zero in every operation. This program asks the same of
; the other cases, in main RAM. Each cell is one operation, 0 to F from the
; left; each column of sixteen is one pair of source S and destination D,
; four 16-bit words wide in all: S=3 D=5, S=3 D=0, S=0 D=5, S=0 D=0.
;   B   BITBLT, source and destination of the same format
;   P   PATBLT, the same
;   X3  BITBLT from 1 bpp, colour 3333h, S=0 being a zero source bit
;   X0  the same with colour 0
;   L3  LINE, colour 3333h (S is always the colour)
;   L0  LINE, colour 0
; "." marks a word whose digits differ. The text is written to SGPROP2.TXT
; on the current drive. Based on SGPROP.COM by ume-3 (vaeg issue #99).
; Build: nasm -f bin -o SGPROP2.COM sgprop2.asm

bits 16
cpu 186
org 0x100

%define WORK    0x4000                 ; SGP work area
%define LIST    0x4040                 ; command list
%define SRC     0x4100
%define BUF     0x4200                 ; destination
%define TEXT    0x4400                 ; copy of the text shown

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
        mov     word [kind], kinds
.kind:  mov     bx, [kind]
        mov     al, [bx + 3]
        xor     ah, ah
        mov     [depth], ax
.depth: mov     word [tp], 0
.tp:    call    row
        add     word [tp], 0x100
        cmp     word [tp], 0x300
        jb      .tp
        inc     word [depth]
        cmp     word [depth], 4
        jb      .depth
        add     word [kind], 8
        cmp     word [kind], kinds_end
        jb      .kind
        jmp     save_text

row:
        mov     word [op], 0
.op:    call    one
        inc     word [op]
        cmp     word [op], 16
        jb      .op
        mov     si, [kind]             ; label
        lodsb
        call    putc
        lodsb
        call    putc
        mov     bx, [depth]
        shl     bx, 1
        mov     si, [depth_text + bx]
        call    puts
        mov     al, [tp + 1]
        add     al, '0'
        call    putc
        mov     bx, res
        mov     cx, 4
.col:   push    cx
        mov     al, ' '
        call    putc
        mov     si, bx
        call    put16
        add     bx, 16
        pop     cx
        loop    .col
        mov     si, crlf
        jmp     puts

; One command; four digits go to res, one in each column.
one:
        mov     di, SRC                ; same-format source words
        mov     bx, [kind]
        cmp     byte [bx + 2], 1
        je      .bits
        mov     ax, 0x3333
        stosw
        stosw
        xor     ax, ax
        stosw
        stosw
        jmp     .dest
; 1 bpp: a word covers 16 / bpp pixels, so the first two words are the
; first 32 / bpp pixels: 8, 4 or 2 ones.
.bits:  mov     bx, [depth]
        shl     bx, 1
        mov     ax, [one_bits + bx]
        stosw
        xor     ax, ax
        stosw
.dest:  mov     di, BUF
        mov     ax, 0x5555
        stosw
        xor     ax, ax
        stosw
        mov     ax, 0x5555
        stosw
        xor     ax, ax
        stosw

        mov     bx, [depth]
        shl     bx, 1
        mov     ax, [four_words + bx]
        mov     [pixels], ax

        call    list_begin
        mov     bx, [kind]
        mov     ax, 6
        stosw
        mov     ax, [bx + 4]           ; colour
        stosw
        mov     al, [bx + 2]
        cmp     al, 2
        je      .line
        cmp     al, 1
        mov     ax, 0                  ; source format
        je      .src
        mov     ax, [depth]
.src:   push    ax
        mov     ax, 4
        stosw
        pop     ax
        call    stos_block
        mov     ax, SRC
        call    stos_phys
        mov     ax, 5
        stosw
        mov     ax, [depth]
        call    stos_block
        mov     ax, BUF
        call    stos_phys
        mov     bx, [kind]
        mov     ax, [bx + 6]
        stosw
        call    stos_mode
        jmp     .go
.line:  mov     ax, 9                  ; the block follows the mode word
        stosw
        call    stos_mode
        mov     ax, [depth]
        call    stos_block
        mov     ax, BUF
        call    stos_phys
.go:    call    list_run

        mov     si, BUF
        mov     bx, [op]
        mov     cx, 4
.read:  lodsw
        call    digit
        mov     [res + bx], al
        add     bx, 16
        loop    .read
        ret

stos_mode:
        mov     ax, [tp]
        or      ax, [op]
        stosw
        ret

; AX = format: the format, width, height and pitch words of a block.
stos_block:
        stosw
        mov     ax, [pixels]
        stosw
        mov     ax, 1
        stosw
        mov     ax, 8
        stosw
        ret

; AX -> hex digit, or "." when its four digits differ.
digit:
        push    cx
        mov     cx, ax
        rol     cx, 4
        cmp     ax, cx
        pop     cx
        jne     .no
        and     al, 15
        jmp     hexdig
.no:    mov     al, '.'
        ret

; ---- command lists
list_begin:
        mov     di, LIST
        mov     ax, 3
        stosw
        mov     ax, WORK
        jmp     stos_phys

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

file_name:      db 'SGPROP2.TXT', 0
saved_text:     db 'SAVED: SGPROP2.TXT', 13, 10, 0
error_text:     db 'SAVE ERROR: please photograph this screen', 13, 10, 0
text_end:       dw TEXT
text_size:      dw 0
title:          db 'SGPROP2: SGP transparency   F000:FFFE=', 0
head:           db 13, 10, '   bpp TP S=3 D=5          S=3 D=0          '
                db 'S=0 D=5          S=0 D=0', 13, 10, 0
; label, way (0 same format, 1 from 1 bpp, 2 LINE), first format, colour, command
kinds:
                db 'B '
                db 0, 0
                dw 0x3333, 7
                db 'P '
                db 0, 3
                dw 0x3333, 8
                db 'X3'
                db 1, 1
                dw 0x3333, 7
                db 'X0'
                db 1, 1
                dw 0, 7
                db 'L3'
                db 2, 1
                dw 0x3333, 9
                db 'L0'
                db 2, 1
                dw 0, 9
kinds_end:
depth_text:     dw t1, t4, t8, t16
t1:             db '  1  ', 0
t4:             db '  4  ', 0
t8:             db '  8  ', 0
t16:            db ' 16  ', 0
four_words:     dw 64, 16, 8, 4        ; pixels
one_bits:       dw 0, 0x00ff, 0x00f0, 0x00c0 ; stored high byte first
crlf:           db 13, 10, 0
res:            times 64 db 0
kind:           dw 0
depth:          dw 0
tp:             dw 0
op:             dw 0
pixels:         dw 0
saved_map:      db 0
