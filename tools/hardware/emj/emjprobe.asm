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
; EMJPROBE.COM (M176): a Melco/Buffalo EMJ-series EMS board in a PC-88VA
; bus slot. Plain 8086/V30 code, synthetic data only, no EMS driver needed.
; Every result goes to the screen and is appended to EMJPROBE.TXT.
;
;   EMJPROBE                 reads only: ports 152h/153h, the bank byte at
;                            0000:0470h, and 6nEEh 6nEFh 7nEEh 7nEFh for
;                            the sixteen board slots n = 0..F
;   EMJPROBE ID n            board n: the reads and writes a vendor driver
;                            uses to tell the capacity and the variant
;   EMJPROBE WIN n [ss] [pp] board n: put window 0 at segment ss00h
;                            (default C0, so C0000h) with 153h's bank set
;                            to the bus slot, map page pp (default 40) and
;                            pp+1 there in turn, write, read back, unmap;
;                            the original bytes are written back
;   EMJPROBE BANK [b]        reads only, interrupts off: 4 bytes at
;                            9000:0000 before, with bank b selected through
;                            10ECh/00ECh (default 8), and after bank 0
;   EMJPROBE TBANK [b]       v2, writes, interrupts off: put a marker at
;                            9000:0000 in bank b, read it in bank 0 and in
;                            bank b again; the original bytes of both
;                            banks are written back
;   EMJPROBE REG n           v2: what 6nEEh reads back after selecting each
;                            window 0..7 and after a set of 7nEEh writes to
;                            window 0, put at C0000h with 153h untouched
;                            (left unmapped at the end)
;   EMJPROBE XMAP [b]        v3, writes, interrupts off: markers at bank b's
;                            8000:0000 and 8400:0000 (default b = 8), then
;                            every page 0..3FF through window 0 at C0000h
;                            (153h to the bus slot): which pages show them;
;                            the bank bytes are written back
;   EMJPROBE EWIN n [pp]     v4: as WIN with window 0 at E0000h, opened to
;                            the bus slot through port 152h (ROM0 bank F)
;                            instead of 153h: does the VA route E0000h to
;                            the slot?
;   EMJPROBE PAGES           v3, writes, interrupts off: a tag in each page
;                            3FF..0 through window 0 at C0000h, read back
;                            0..3FF: the ranges of pages that keep their own
;                            tag (capacity, aliasing); the bytes are restored
;
; Register model being tested (a working hypothesis that this probe is
; meant to confirm or refute): board slot n
; answers at 6nEEh (window select), 6nEFh (read: switch byte, FFh = no
; board; write: window segment high byte), 7nEEh (16-bit: page | 8000h
; maps, 0 unmaps), 7nEFh (variant test); 128 KB banks at 80000h-9FFFFh
; through 00ECh (bank) and 10ECh (FFh on, 00h off).

		cpu	8086
		org	100h

		jmp	start

PORT_MAP	equ	0152h
PORT_SMBC	equ	0153h

; ---------------------------------------------------------------------------
start:		cld
		mov	di, outbuf
		mov	si, title
		call	copystr
		call	machine
		call	parse
		mov	al, [mode]
		cmp	al, 1
		jne	.m2
		call	do_scan
		jmp	finish
.m2:		cmp	al, 2
		jne	.m3
		call	do_id
		jmp	finish
.m3:		cmp	al, 3
		jne	.m4
		call	do_win
		jmp	finish
.m4:		cmp	al, 4
		jne	.m5
		call	do_bank
		jmp	finish
.m5:		cmp	al, 5
		jne	.m6
		call	do_tbank
		jmp	finish
.m6:		cmp	al, 6
		jne	.m7
		call	do_reg
		jmp	finish
.m7:		cmp	al, 7
		jne	.m8
		call	do_xmap
		jmp	finish
.m8:		cmp	al, 8
		jne	.m9
		call	do_pages
		jmp	finish
.m9:		cmp	al, 9
		jne	.usage
		call	do_ewin
		jmp	finish
.usage:		mov	si, s_usage
		call	copystr

finish:		mov	byte [di], 0
		mov	cx, di
		sub	cx, outbuf
		push	cx
		mov	ah, 40h			; screen
		mov	bx, 1
		mov	dx, outbuf
		int	21h
		pop	cx
		push	cx
		mov	ax, 3D02h		; append to EMJPROBE.TXT
		mov	dx, fname
		int	21h
		jnc	.opened
		mov	ah, 3Ch
		xor	cx, cx
		mov	dx, fname
		int	21h
		jc	.nofile
.opened:	mov	bx, ax
		mov	ax, 4202h
		xor	cx, cx
		xor	dx, dx
		int	21h
		pop	cx
		mov	ah, 40h
		mov	dx, outbuf
		int	21h
		mov	ah, 3Eh
		int	21h
		jmp	.exit
.nofile:	pop	cx
.exit:		mov	ax, 4C00h
		int	21h

; ---------------------------------------------------------------------------
; Command line: mode word, then up to three hex numbers.
parse:		mov	si, 81h
		call	skipsp
		mov	byte [mode], 1
		cmp	byte [si], 13
		je	.done
		lodsb
		and	al, 0DFh
		cmp	al, 'I'
		jne	.notid
		mov	byte [mode], 2
		jmp	.args
.notid:		cmp	al, 'W'
		jne	.notwin
		mov	byte [mode], 3
		jmp	.args
.notwin:	cmp	al, 'B'
		jne	.notbank
		mov	byte [mode], 4
		jmp	.args
.notbank:	cmp	al, 'T'
		jne	.nott
		mov	byte [mode], 5
		jmp	.args
.nott:		cmp	al, 'R'
		jne	.notr
		mov	byte [mode], 6
		jmp	.args
.notr:		cmp	al, 'X'
		jne	.notx
		mov	byte [mode], 7
		jmp	.args
.notx:		cmp	al, 'P'
		jne	.notp
		mov	byte [mode], 8
		jmp	.args
.notp:		cmp	al, 'E'
		jne	.bad
		mov	byte [mode], 9
.args:		lodsb				; rest of the mode word
		cmp	al, ' '
		je	.nums
		cmp	al, 13
		je	.back
		jmp	.args
.back:		dec	si
.nums:		mov	bx, arg0
		mov	cx, 3
.next:		call	skipsp
		cmp	byte [si], 13
		je	.done
		call	gethex
		mov	[bx], al
		inc	byte [nargs]
		inc	bx
		loop	.next
.done:		ret
.bad:		mov	byte [mode], 0
		ret

skipsp:		cmp	byte [si], ' '
		jne	.r
		inc	si
		jmp	skipsp
.r:		ret

gethex:		xor	ah, ah
.loop:		mov	al, [si]
		cmp	al, '0'
		jb	.end
		cmp	al, '9'
		jbe	.dig
		and	al, 0DFh
		cmp	al, 'A'
		jb	.end
		cmp	al, 'F'
		ja	.end
		sub	al, 7
.dig:		sub	al, '0'
		shl	ah, 1
		shl	ah, 1
		shl	ah, 1
		shl	ah, 1
		or	ah, al
		inc	si
		jmp	.loop
.end:		mov	al, ah
		ret

; Board slot n (arg0) -> [base] = 60EEh + n * 100h.
setbase:	mov	al, [arg0]
		and	al, 0Fh
		mov	ah, al
		xor	al, al
		add	ax, 60EEh
		mov	[base], ax
		ret

; ---------------------------------------------------------------------------
do_scan:	mov	si, s_scan
		call	copystr
		mov	si, s_152
		call	copystr
		mov	dx, PORT_MAP
		in	al, dx
		call	hexbyte
		mov	si, s_153
		call	copystr
		mov	dx, PORT_SMBC
		in	al, dx
		call	hexbyte
		mov	si, s_470
		call	copystr
		push	es
		xor	ax, ax
		mov	es, ax
		mov	al, [es:0470h]
		pop	es
		call	hexbyte
		mov	si, s_crlf
		call	copystr
		mov	si, s_scanhead
		call	copystr
		xor	bl, bl
.slot:		mov	al, bl
		call	hexnib
		mov	al, ':'
		stosb
		mov	dh, bl
		or	dh, 60h
		mov	dl, 0EEh
		call	rd_sp
		inc	dx			; 6nEFh
		call	rd_sp
		add	dx, 0FFFh		; 7nEEh
		call	rd_sp
		inc	dx			; 7nEFh
		call	rd_sp
		mov	si, s_crlf
		call	copystr
		inc	bl
		cmp	bl, 10h
		jb	.slot
		ret

rd_sp:		mov	al, ' '
		stosb
		in	al, dx
		jmp	hexbyte

; ---------------------------------------------------------------------------
do_id:		call	setbase
		mov	si, s_id
		call	copystr
		mov	ax, [base]
		call	hexword
		mov	si, s_crlf
		call	copystr
		mov	dx, [base]
		inc	dx
		mov	si, s_sw
		call	copystr
		in	al, dx			; 6nEFh: switch byte
		call	hexbyte
		mov	dx, [base]
		add	dx, 1000h		; 7nEEh: unmap
		xor	ax, ax
		out	dx, ax
		mov	dx, [base]
		mov	si, s_w08
		call	copystr
		mov	al, 08h
		out	dx, al
		call	delay
		in	al, dx
		call	hexbyte
		mov	si, s_w00
		call	copystr
		xor	al, al
		out	dx, al
		call	delay
		in	al, dx
		call	hexbyte
		mov	dx, [base]
		add	dx, 1000h
		mov	si, s_m1ff
		call	copystr
		mov	ax, 01FFh
		out	dx, ax
		call	delay
		mov	dx, [base]
		in	al, dx
		call	hexbyte
		mov	dx, [base]
		add	dx, 1000h
		mov	si, s_m000
		call	copystr
		xor	ax, ax
		out	dx, ax
		call	delay
		mov	dx, [base]
		in	al, dx
		call	hexbyte
		mov	dx, [base]
		add	dx, 1001h		; 7nEFh
		mov	si, s_v00
		call	copystr
		xor	al, al
		out	dx, al
		in	al, dx
		call	hexbyte
		mov	si, s_vff
		call	copystr
		mov	al, 0FFh
		out	dx, al
		in	al, dx
		call	hexbyte
		xor	al, al
		out	dx, al
		mov	si, s_crlf
		jmp	copystr

delay:		push	cx
		mov	cx, 8
.l:		loop	.l
		pop	cx
		ret

; ---------------------------------------------------------------------------
; WIN: window 0 at seg ss00h, pages pp and pp+1.
do_win:		call	setbase
		mov	al, 0C0h
		cmp	byte [nargs], 2
		jb	.seg
		mov	al, [arg1]
.seg:		mov	[wseg], al
		mov	al, 40h
		cmp	byte [nargs], 3
		jb	.page
		mov	al, [arg2]
.page:		mov	[wpage], al
		mov	si, s_win
		call	copystr
		mov	ax, [base]
		call	hexword
		mov	si, s_wseg
		call	copystr
		mov	al, [wseg]
		call	hexbyte
		mov	si, s_wpage
		call	copystr
		mov	al, [wpage]
		call	hexbyte
		mov	si, s_crlf
		call	copystr

		push	es
		mov	ah, [wseg]
		xor	al, al
		mov	es, ax
		cli
		mov	dx, [winport]
		in	al, dx
		mov	[smbc_orig], al
		cmp	dx, PORT_MAP
		je	.rom
		and	al, 0F0h		; system memory bank 0: the bus slot
		jmp	.set
.rom:		or	al, 0Fh			; ROM0 bank F: E0000h on the bus slot
.set:		out	dx, al
		mov	dx, [base]
		xor	al, al
		out	dx, al			; window 0
		inc	dx
		mov	al, [wseg]
		out	dx, al			; window address
		; page pp: save, write, read
		mov	al, [wpage]
		call	map
		mov	bx, save_a
		call	save4
		mov	si, pat_a
		call	put4
		mov	bx, rd_a0
		call	save4
		; page pp+1
		mov	al, [wpage]
		inc	al
		call	map
		mov	bx, save_b
		call	save4
		mov	si, pat_b
		call	put4
		mov	bx, rd_b0
		call	save4
		; back to pp, then pp+1
		mov	al, [wpage]
		call	map
		mov	bx, rd_a1
		call	save4
		mov	al, [wpage]
		inc	al
		call	map
		mov	bx, rd_b1
		call	save4
		; unmapped
		call	unmap
		mov	bx, rd_u
		call	save4
		; write the original bytes back
		mov	al, [wpage]
		call	map
		mov	si, save_a
		call	put4
		mov	al, [wpage]
		inc	al
		call	map
		mov	si, save_b
		call	put4
		call	unmap
		mov	dx, [winport]
		mov	al, [smbc_orig]
		out	dx, al
		sti
		pop	es

		mov	si, s_153o
		cmp	word [winport], PORT_MAP
		jne	.lbl
		mov	si, s_152o
.lbl:
		call	copystr
		mov	al, [smbc_orig]
		call	hexbyte
		mov	si, s_crlf
		call	copystr
		mov	si, s_a0
		mov	bx, rd_a0
		call	line4
		mov	si, s_b0
		mov	bx, rd_b0
		call	line4
		mov	si, s_a1
		mov	bx, rd_a1
		call	line4
		mov	si, s_b1
		mov	bx, rd_b1
		call	line4
		mov	si, s_u
		mov	bx, rd_u
		call	line4
		; verdict: page pp kept A, page pp+1 kept B, unmapped is neither
		mov	si, rd_a1
		mov	bx, pat_a
		call	eq4
		jne	.fail
		mov	si, rd_b1
		mov	bx, pat_b
		call	eq4
		jne	.fail
		mov	si, rd_u
		mov	bx, pat_a
		call	eq4
		je	.fail
		mov	si, rd_u
		mov	bx, pat_b
		call	eq4
		je	.fail
		mov	si, s_wpass
		jmp	copystr
.fail:		mov	si, s_wfail
		jmp	copystr

; EWIN n [pp]: WIN n E0 [pp] with port 152h instead of 153h.
do_ewin:	mov	word [winport], PORT_MAP
		mov	al, [arg1]
		mov	[arg2], al
		mov	byte [arg1], 0E0h
		cmp	byte [nargs], 2
		jb	.one
		mov	byte [nargs], 3
		jmp	do_win
.one:		mov	byte [nargs], 2
		jmp	do_win

; AL = page: 7nEEh <- page | 8000h (16-bit)
map:		push	dx
		mov	dx, [base]
		add	dx, 1000h
		xor	ah, ah
		or	ah, 80h
		out	dx, ax
		pop	dx
		ret

unmap:		push	dx
		mov	dx, [base]
		add	dx, 1000h
		xor	ax, ax
		out	dx, ax
		pop	dx
		ret

save4:		mov	ax, [es:0]		; ES:0000 -> [BX]
		mov	[bx], ax
		mov	ax, [es:2]
		mov	[bx+2], ax
		ret

put4:		mov	ax, [si]		; [SI] -> ES:0000
		mov	[es:0], ax
		mov	ax, [si+2]
		mov	[es:2], ax
		ret

eq4:		mov	ax, [si]		; ZF = 4 bytes at SI equal BX
		cmp	ax, [bx]
		jne	.r
		mov	ax, [si+2]
		cmp	ax, [bx+2]
.r:		ret

line4:		call	copystr			; label at SI, 4 bytes at BX
		mov	si, bx
		mov	cx, 4
.l:		lodsb
		call	hexbyte
		mov	al, ' '
		stosb
		loop	.l
		mov	si, s_crlf
		jmp	copystr

; ---------------------------------------------------------------------------
; BANK: reads only.
do_bank:	mov	al, 8
		cmp	byte [nargs], 1
		jb	.b
		mov	al, [arg0]
.b:		mov	[bank], al
		mov	si, s_bank
		call	copystr
		mov	al, [bank]
		call	hexbyte
		mov	si, s_470
		call	copystr
		push	es
		xor	ax, ax
		mov	es, ax
		mov	al, [es:0470h]
		pop	es
		call	hexbyte
		mov	si, s_crlf
		call	copystr
		push	es
		mov	ax, 9000h
		mov	es, ax
		cli
		mov	bx, rd_a0
		call	save4
		mov	dx, 10ECh
		mov	al, 0FFh
		out	dx, al
		mov	dx, 00ECh
		mov	al, [bank]
		out	dx, al
		mov	bx, rd_b0
		call	save4
		mov	dx, 10ECh
		xor	al, al
		out	dx, al
		mov	dx, 00ECh
		out	dx, al
		mov	bx, rd_a1
		call	save4
		sti
		pop	es
		mov	si, s_k0
		mov	bx, rd_a0
		call	line4
		mov	si, s_kb
		mov	bx, rd_b0
		call	line4
		mov	si, s_k1
		mov	bx, rd_a1
		call	line4
		mov	si, rd_a0
		mov	bx, rd_a1
		call	eq4
		mov	si, s_brest
		je	.rest
		mov	si, s_bnorest
.rest:		call	copystr
		mov	si, rd_a0
		mov	bx, rd_b0
		call	eq4
		mov	si, s_bsame
		je	.same
		mov	si, s_bdiff
.same:		jmp	copystr

; ---------------------------------------------------------------------------
; Bank selection as a vendor driver does it: AL = bank (0 = off).
selbank:	push	dx
		push	ax
		mov	dx, 10ECh
		or	al, al
		jz	.off
		mov	al, 0FFh
.off:		out	dx, al
		pop	ax
		mov	dx, 00ECh
		out	dx, al
		pop	dx
		ret

; TBANK: marker in bank b at 9000:0000, seen from bank 0 and bank b.
do_tbank:	mov	al, 8
		cmp	byte [nargs], 1
		jb	.b
		mov	al, [arg0]
.b:		mov	[bank], al
		mov	si, s_tbank
		call	copystr
		mov	al, [bank]
		call	hexbyte
		mov	si, s_crlf
		call	copystr
		push	es
		mov	ax, 9000h
		mov	es, ax
		cli
		mov	bx, save_a		; bank 0 original
		call	save4
		mov	al, [bank]
		call	selbank
		mov	bx, save_b		; bank b original
		call	save4
		mov	si, pat_k
		call	put4
		mov	bx, rd_b0		; bank b after the write
		call	save4
		xor	al, al
		call	selbank
		mov	bx, rd_a0		; bank 0 now
		call	save4
		mov	al, [bank]
		call	selbank
		mov	bx, rd_b1		; bank b again
		call	save4
		; write back: bank b first, then bank 0 (the same cell if the
		; bank did not switch, so bank 0's bytes win)
		mov	si, save_b
		call	put4
		xor	al, al
		call	selbank
		mov	si, save_a
		call	put4
		mov	bx, rd_a1
		call	save4
		sti
		pop	es
		mov	si, s_t0
		mov	bx, save_a
		call	line4
		mov	si, s_tb
		mov	bx, save_b
		call	line4
		mov	si, s_tw
		mov	bx, rd_b0
		call	line4
		mov	si, s_ta
		mov	bx, rd_a0
		call	line4
		mov	si, s_tb2
		mov	bx, rd_b1
		call	line4
		mov	si, s_tr
		mov	bx, rd_a1
		call	line4
		mov	si, rd_a1		; bank 0 restored?
		mov	bx, save_a
		call	eq4
		mov	si, s_brest
		je	.rest
		mov	si, s_bnorest
.rest:		call	copystr
		mov	si, rd_b0		; marker written at all?
		mov	bx, pat_k
		call	eq4
		jne	.nowrite
		mov	si, rd_a0		; bank 0 shows the marker: no switch
		mov	bx, pat_k
		call	eq4
		je	.noswitch
		mov	si, rd_b1		; bank b kept it: switched
		mov	bx, pat_k
		call	eq4
		jne	.lost
		mov	si, s_tsw
		jmp	copystr
.noswitch:	mov	si, s_tnosw
		jmp	copystr
.nowrite:	mov	si, s_tnowr
		jmp	copystr
.lost:		mov	si, s_tlost
		jmp	copystr

; REG: 6nEEh read back after window selects and 7nEEh writes.
do_reg:		call	setbase
		mov	si, s_reg
		call	copystr
		mov	ax, [base]
		call	hexword
		mov	si, s_crlf
		call	copystr
		mov	si, s_rsel
		call	copystr
		cli
		xor	bl, bl
.sel:		mov	dx, [base]
		mov	al, bl
		out	dx, al
		call	delay
		in	al, dx
		call	hexbyte
		mov	al, ' '
		stosb
		inc	bl
		cmp	bl, 8
		jb	.sel
		mov	si, s_crlf
		call	copystr
		mov	dx, [base]
		xor	al, al
		out	dx, al			; window 0
		inc	dx
		mov	al, 0C0h		; at C0000h, the internal bank
		out	dx, al			; stays selected in 153h
		mov	si, regvals
.val:		lodsw
		cmp	ax, 0FFFFh
		je	.end
		push	si
		push	ax
		mov	dx, [base]
		add	dx, 1000h
		out	dx, ax
		call	delay
		pop	ax
		call	hexword
		mov	al, ':'
		stosb
		mov	dx, [base]
		in	al, dx			; 6nEEh
		call	hexbyte
		mov	al, '/'
		stosb
		add	dx, 1000h
		in	ax, dx			; 7nEEh word
		call	hexword
		mov	al, ' '
		stosb
		pop	si
		jmp	.val
.end:		call	unmap
		sti
		mov	si, s_crlf
		jmp	copystr

; ---------------------------------------------------------------------------
; Window 0 of board 0 at C0000h with 153h on the bus slot (interrupts must
; be off); winoff puts 153h back.
winon:		mov	byte [arg0], 0
		call	setbase
		mov	dx, PORT_SMBC
		in	al, dx
		mov	[smbc_orig], al
		and	al, 0F0h
		out	dx, al
		mov	dx, [base]
		xor	al, al
		out	dx, al
		inc	dx
		mov	al, 0C0h
		out	dx, al
		ret

winoff:		call	unmap
		mov	dx, PORT_SMBC
		mov	al, [smbc_orig]
		out	dx, al
		ret

; AX = page (0..3FFh): 7nEEh <- AX | 8000h
mapw:		push	dx
		push	ax
		mov	dx, [base]
		add	dx, 1000h
		or	ah, 80h
		out	dx, ax
		pop	ax
		pop	dx
		ret

; XMAP: where bank b's first two 16 KB pieces appear in the EMS page space.
do_xmap:	mov	al, 8
		cmp	byte [nargs], 1
		jb	.b
		mov	al, [arg0]
.b:		mov	[bank], al
		mov	[pat_x+3], al
		mov	[pat_y+3], al
		mov	si, s_xmap
		call	copystr
		mov	al, [bank]
		call	hexbyte
		mov	si, s_crlf
		call	copystr
		mov	word [nx], 0
		mov	word [ny], 0
		push	es
		cli
		call	winon
		mov	al, [bank]
		call	selbank
		mov	ax, 8000h
		mov	es, ax
		mov	bx, save_a
		call	save4
		mov	si, pat_x
		call	put4
		mov	ax, 8400h
		mov	es, ax
		mov	bx, save_b
		call	save4
		mov	si, pat_y
		call	put4
		mov	ax, 0C000h
		mov	es, ax
		xor	cx, cx
.page:		mov	ax, cx
		call	mapw
		mov	bx, rd_u
		call	save4
		mov	si, rd_u
		mov	bx, pat_x
		call	eq4
		jne	.noty
		mov	bx, [nx]
		cmp	bx, 8
		jae	.cnt_x
		shl	bx, 1
		mov	[lx+bx], cx
.cnt_x:		inc	word [nx]
.noty:		mov	si, rd_u
		mov	bx, pat_y
		call	eq4
		jne	.next
		mov	bx, [ny]
		cmp	bx, 8
		jae	.cnt_y
		shl	bx, 1
		mov	[ly+bx], cx
.cnt_y:		inc	word [ny]
.next:		inc	cx
		cmp	cx, 400h
		jb	.page
		call	winoff
		mov	ax, 8000h
		mov	es, ax
		mov	si, save_a
		call	put4
		mov	ax, 8400h
		mov	es, ax
		mov	si, save_b
		call	put4
		xor	al, al
		call	selbank
		sti
		pop	es
		mov	si, s_x0
		mov	bx, lx
		mov	cx, [nx]
		call	plist
		mov	si, s_x1
		mov	bx, ly
		mov	cx, [ny]
		jmp	plist

; label SI, count CX, up to 8 words at BX
plist:		call	copystr
		mov	ax, cx
		call	hexword
		mov	si, s_at
		call	copystr
		cmp	cx, 8
		jbe	.l0
		mov	cx, 8
.l0:		jcxz	.end
.l:		mov	ax, [bx]
		call	hexword
		mov	al, ' '
		stosb
		add	bx, 2
		loop	.l
.end:		mov	si, s_crlf
		jmp	copystr

; PAGES: tag(p) = p xor 0A5C3h at C000:0000 of page p, written 3FF..0 so
; that an aliased page ends with the lowest page's tag.
do_pages:	mov	si, s_pages
		call	copystr
		push	es
		cli
		call	winon
		mov	ax, 0C000h
		mov	es, ax
		mov	cx, 3FFh
.w:		mov	ax, cx
		call	mapw
		mov	bx, cx
		shl	bx, 1
		mov	ax, [es:0]
		mov	[pbuf+bx], ax
		mov	ax, cx
		xor	ax, 0A5C3h
		mov	[es:0], ax
		dec	cx
		jns	.w
		xor	cx, cx			; read back: bit per page in pbits
.r:		mov	ax, cx
		call	mapw
		mov	ax, cx
		xor	ax, 0A5C3h
		cmp	ax, [es:0]
		jne	.rn
		mov	bx, cx
		push	cx
		and	cl, 7
		mov	al, 1
		shl	al, cl
		pop	cx
		push	cx
		mov	cl, 3
		shr	bx, cl
		pop	cx
		or	[pbits+bx], al
.rn:		inc	cx
		cmp	cx, 400h
		jb	.r
		xor	cx, cx			; restore ascending
.rs:		mov	ax, cx
		call	mapw
		mov	bx, cx
		shl	bx, 1
		mov	ax, [pbuf+bx]
		mov	[es:0], ax
		inc	cx
		cmp	cx, 400h
		jb	.rs
		call	winoff
		sti
		pop	es
		; ranges of good pages
		xor	cx, cx
		xor	dx, dx			; count
		mov	byte [inrun], 0
.g:		cmp	cx, 400h
		je	.gend
		call	pbit
		jz	.bad
		inc	dx
		cmp	byte [inrun], 0
		jne	.gn
		mov	byte [inrun], 1
		mov	ax, cx
		call	hexword
		mov	al, '-'
		stosb
		jmp	.gn
.bad:		cmp	byte [inrun], 0
		je	.gn
		mov	byte [inrun], 0
		mov	ax, cx
		dec	ax
		call	hexword
		mov	al, ' '
		stosb
.gn:		inc	cx
		jmp	.g
.gend:		cmp	byte [inrun], 0
		je	.cnt
		mov	ax, 3FFh
		call	hexword
.cnt:		mov	si, s_pgood
		call	copystr
		mov	ax, dx
		call	hexword
		mov	si, s_crlf
		jmp	copystr

; ZF clear if page CX kept its tag
pbit:		push	bx
		push	cx
		mov	bx, cx
		and	cl, 7
		mov	al, 1
		shl	al, cl
		pop	cx
		push	cx
		mov	cl, 3
		shr	bx, cl
		pop	cx
		test	[pbits+bx], al
		pop	bx
		ret

; ---------------------------------------------------------------------------
; F000:FFFE: FFFFh PC-88VA, FFFEh PC-88VA2/VA3, FFFDh PC-88VA + VA-91
machine:	push	es
		mov	ax, 0F000h
		mov	es, ax
		mov	ax, [es:0FFFEh]
		pop	es
		mov	si, m_va
		cmp	ax, 0FFFFh
		je	.name
		mov	si, m_va2
		cmp	ax, 0FFFEh
		je	.name
		mov	si, m_va91
		cmp	ax, 0FFFDh
		je	.name
		mov	si, m_unknown
.name:		push	ax
		call	copystr
		pop	ax
		call	hexword
		mov	si, s_crlf
		jmp	copystr

copystr:	lodsb
		or	al, al
		jz	.done
		stosb
		jmp	copystr
.done:		ret

hexword:	push	ax
		mov	al, ah
		call	hexbyte
		pop	ax
hexbyte:	push	ax
		push	cx
		mov	cl, 4
		shr	al, cl
		call	hexnib
		pop	cx
		pop	ax
hexnib:		and	al, 0Fh
		add	al, '0'
		cmp	al, '9'
		jbe	.put
		add	al, 7
.put:		stosb
		ret

; ---------------------------------------------------------------------------
title		db	'EMJPROBE (M176) v4: EMJ-series EMS board in the bus slot', 13, 10, 0
m_va		db	'PC-88VA ', 0
m_va2		db	'PC-88VA2/VA3 ', 0
m_va91		db	'PC-88VA + PC-88VA-91 ', 0
m_unknown	db	'unknown machine ', 0
s_usage		db	'usage: EMJPROBE | EMJPROBE ID n | EMJPROBE WIN n [ss] [pp] | EMJPROBE BANK [b] | EMJPROBE TBANK [b] | EMJPROBE REG n | EMJPROBE XMAP [b] | EMJPROBE PAGES | EMJPROBE EWIN n [pp]', 13, 10, 0
s_scan		db	'SCAN (reads only)', 13, 10, 0
s_152		db	'152h=', 0
s_153		db	' 153h=', 0
s_470		db	' 0000:0470=', 0
s_scanhead	db	'n: 6nEE 6nEF 7nEE 7nEF', 13, 10, 0
s_id		db	'ID base=', 0
s_sw		db	'6nEF(switch)=', 0
s_w08		db	' 6nEE<-08:', 0
s_w00		db	' 6nEE<-00:', 0
s_m1ff		db	' 7nEE<-01FF,6nEE:', 0
s_m000		db	' 7nEE<-0000,6nEE:', 0
s_v00		db	' 7nEF<-00:', 0
s_vff		db	' 7nEF<-FF:', 0
s_win		db	'WIN base=', 0
s_wseg		db	' window=', 0
s_wpage		db	'00h page=', 0
s_153o		db	'153h(before)=', 0
s_152o		db	'152h(before)=', 0
s_a0		db	'page pp   written: ', 0
s_b0		db	'page pp+1 written: ', 0
s_a1		db	'page pp   again:   ', 0
s_b1		db	'page pp+1 again:   ', 0
s_u		db	'unmapped:          ', 0
s_wpass		db	'PASS window maps the two pages', 13, 10, 0
s_wfail		db	'FAIL window does not map the pages as expected', 13, 10, 0
s_bank		db	'BANK b=', 0
s_k0		db	'9000:0000 before:  ', 0
s_kb		db	'9000:0000 bank b:  ', 0
s_k1		db	'9000:0000 after 0: ', 0
s_brest		db	'restored ', 0
s_bnorest	db	'NOT-restored ', 0
s_bsame		db	'bank-b-same', 13, 10, 0
s_bdiff		db	'bank-b-differs', 13, 10, 0
s_tbank	db	'TBANK b=', 0
s_t0		db	'bank 0 original:   ', 0
s_tb		db	'bank b original:   ', 0
s_tw		db	'bank b written:    ', 0
s_ta		db	'bank 0 then:       ', 0
s_tb2		db	'bank b again:      ', 0
s_tr		db	'bank 0 at the end: ', 0
s_tsw		db	'PASS bank b switched (marker only in bank b)', 13, 10, 0
s_tnosw		db	'NO-SWITCH bank 0 shows the marker', 13, 10, 0
s_tnowr		db	'NO-WRITE the marker did not stay', 13, 10, 0
s_tlost		db	'LOST bank b lost the marker', 13, 10, 0
s_reg		db	'REG base=', 0
s_rsel		db	'6nEE after select 0..7: ', 0
s_xmap		db	'XMAP b=', 0
s_x0		db	'8000:0000 of bank b in pages, count ', 0
s_x1		db	'8400:0000 of bank b in pages, count ', 0
s_at		db	': ', 0
s_pages		db	'PAGES good ranges: ', 0
s_pgood		db	' count ', 0
s_crlf		db	13, 10, 0
fname		db	'EMJPROBE.TXT', 0
pat_a		db	'EMJa'
pat_b		db	'EMJb'
pat_k		db	'EMJk'
pat_x		db	'EMx', 0
pat_y		db	'EMy', 0
regvals		dw	0000h, 8000h, 8001h, 8002h, 8004h, 8007h, 8008h, 8010h
		dw	8040h, 8080h, 8100h, 8200h, 80FFh, 0001h, 0007h, 01FFh
		dw	4000h, 0000h, 0FFFFh

mode		db	0
nargs		db	0
arg0		db	0
arg1		db	0
arg2		db	0
wseg		db	0
wpage		db	0
bank		db	0
smbc_orig	db	0
		align	2
base		dw	0
winport		dw	PORT_SMBC
save_a		times 4 db 0
save_b		times 4 db 0
rd_a0		times 4 db 0
rd_b0		times 4 db 0
rd_a1		times 4 db 0
rd_b1		times 4 db 0
rd_u		times 4 db 0
nx		dw	0
ny		dw	0
lx		times 8 dw 0
ly		times 8 dw 0
inrun		db	0
		align	2
pbits		times 128 db 0
pbuf		times 1024 dw 0
outbuf:
