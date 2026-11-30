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

; video.inc: SPRDEMO.COM's screens, from demos/sprite-bench/common.inc: G0
; only, one plane, 320 dots, 200 or 224 lines, 16, 256 or 65536 colours;
; the BIOS's screen saved and restored; 6x8 text.

; The depth's, screen's and size's values from depth_i, res_i, size_i;
; the VRTC rate (vrtc_hz, vrtc_hz10) and the CPU clocks between two
; VRTCs at 8 MHz in 16-clock units (clk16).
select_mode:	xor	bx,bx
		mov	bl,[depth_i]
		mov	al,[bpp_tab + bx]
		mov	[bpp],al
		inc	bl
		mov	[code],bl		; SGP and GRRES: 1, 2, 3
		dec	bl
		mov	[shift],bl		; 4-bpp bytes to this depth's: << 0-2
		mov	al,2
		sub	al,bl
		mov	[dshift],al		; dots a word: x >> 2-0
		shl	bx,1
		mov	ax,[pitch_tab + bx]
		mov	[pitch],ax
		mov	cl,[size_i]
		mov	ax,8
		shl	ax,cl
		mov	[size],ax
		mov	bx,0			; rates: 200 lines, 224 lines, 24.8 kHz
		mov	ax,200
		cmp	byte [res_i],0
		je	.h
		mov	bx,2
		mov	ax,224
.h:		mov	[height],ax
		cmp	byte [khz24],0
		je	.rate
		mov	bx,4
.rate:		mov	ax,[hz_tab + bx]
		mov	[vrtc_hz],ax
		mov	ax,[hz10_tab + bx]
		mov	[vrtc_hz10],ax
		mov	ax,[clk16_tab + bx]
		mov	[clk16],ax
		ret

; The BIOS's mode and pixel size, the memory map, restored at the end.
save_video:	push	es
		mov	ax,0338h
		mov	es,ax
		mov	ax,[es:000fh]
		mov	[saved_mode],ax
		mov	ax,[es:0011h]
		mov	[saved_bpp],ax
		pop	es
		mov	dx,0153h
		in	al,dx
		mov	[saved_map],al
		ret

; One screen, G0, single plane, 320 dots, [bpp] at [height] lines; then
; the frame buffer, composition and (16 colours) the palette set
; directly, the 224-line SYNC or the 24.8 kHz line doubling, GVRAM cleared.
set_mode:	call	doubling_off
		xor	ah,ah			; ScnMode: G0 only, 320x200
		mov	bx,0a00eh
		mov	cl,[bpp]
		xor	ch,ch
		xor	dx,dx
		int	8fh
		push	cs
		pop	ds
		push	cs
		pop	es
		xor	ax,ax
		mov	al,[bpp]
		mov	[fbdesc],ax
		mov	ax,[height]
		mov	[fbdesc + 4],ax
		mov	[windesc + 4],ax
		mov	ax,0100h		; DefBuf: screen 0, one buffer
		mov	cx,1
		mov	di,fbdesc
		int	8fh
		push	cs
		pop	es
		mov	ax,0200h		; DefWin
		mov	cx,1
		mov	di,windesc
		int	8fh
		mov	ax,0b01h		; ScnDsp: on
		int	8fh
		push	cs
		pop	ds
		push	cs
		pop	es
		mov	dx,0153h		; GVRAM single plane at A0000h
		mov	al,54h
		out	dx,al
		mov	dx,0580h		; CPU data write
		mov	al,10h
		out	dx,al
		mov	dx,0102h		; GRRES: 320 dots, the depth
		mov	al,[code]
		or	al,10h
		mov	ah,al
		out	dx,ax
		mov	ax,[pitch]		; FB0: pitch, lines - 1, height
		mov	[fb0 + 4],ax
		mov	ax,[height]
		mov	[fb0 + 18],ax
		dec	ax
		mov	[fb0 + 6],ax
		mov	dx,0200h
		mov	si,fb0
		mov	cx,16
.fb:		lodsw
		out	dx,ax
		add	dx,2
		loop	.fb
		cmp	byte [code],1
		jne	.direct
		mov	dx,0106h		; palette screens: G0 only
		mov	ax,000ah
		out	dx,ax
		mov	dx,0108h
		xor	ax,ax
		out	dx,ax
		cli
		mov	cx,2			; twice: vaeg settles DAC low bits
.palette:	push	cx
		mov	dx,0300h
		mov	si,PAL4
		mov	cx,16
.entry:		lodsw
		out	dx,ax
		add	dx,2
		loop	.entry
		pop	cx
		loop	.palette
		sti
		jmp	.composed
.direct:	mov	dx,0106h		; direct colour: G0 only
		xor	ax,ax
		out	dx,ax
		mov	dx,0108h
		mov	ax,0008h
		out	dx,ax
.composed:	mov	dx,0124h		; G0 opaque
		xor	ax,ax
		out	dx,ax
		cmp	word [height],224
		jne	.lines200
		cli
		mov	si,sync224
		call	send_sync
		sti
		mov	byte [sync_sent],1
		jmp	clear_gvram
.lines200:	cmp	byte [sync_sent],0	; after 224 lines: the BIOS's SYNC
		je	.doubling
		cli
		mov	si,sync200
		call	send_sync
		sti
.doubling:	call	doubling_on
		jmp	clear_gvram

send_sync:	mov	al,10h			; SYNC, 14 bytes at SI
		call	tsp_cmd
		mov	cx,14
.b:		lodsb
		call	tsp_prm
		loop	.b
		ret

; At 24.8 kHz, 200-line graphics with each line on two rasters (port 100h
; RSM = 01), as demos/sgp-pseudo-sprite (M109).
doubling_on:	cmp	byte [khz24],0
		je	.r
		mov	dx,0100h
		in	ax,dx
		test	al,02h
		jz	.r
		test	al,0c0h
		jnz	.r
		or	al,40h
		out	dx,ax
		mov	byte [doubled],1
.r:		ret
doubling_off:	cmp	byte [doubled],0
		je	.r
		mov	dx,0100h
		in	ax,dx
		and	al,3fh
		out	dx,ax
		mov	byte [doubled],0
.r:		ret

clear_gvram:	push	es
		mov	bx,0a000h
.bank:		mov	es,bx
		xor	di,di
		xor	ax,ax
		mov	cx,8000h
		rep	stosw
		add	bx,1000h
		cmp	bx,0e000h
		jb	.bank
		pop	es
		ret

; The BIOS screen back: the BIOS's 200-line SYNC and DSPON if the 224-line
; one was sent, RSM, the mode, the palette and the memory map.
restore_video:	push	cs
		pop	ds
		call	doubling_off
		cmp	byte [sync_sent],0
		je	.mode
		cli
		mov	si,sync200
		call	send_sync
		mov	al,12h			; DSPON (SYNC stops the text)
		call	tsp_cmd
		mov	al,7fh
		call	tsp_prm
		xor	al,al
		call	tsp_prm
		xor	al,al
		call	tsp_prm
		sti
.mode:		xor	ah,ah
		mov	bx,[saved_mode]
		mov	cx,[saved_bpp]
		xor	dx,dx
		int	8fh
		mov	ax,0a00h
		int	8fh
		push	cs
		pop	ds
		push	cs
		pop	es
		mov	dx,0153h
		mov	al,[saved_map]
		out	dx,al
		ret

; ---------------------------------------------------------------------------
; Text on page 0: string SI from dot CX, line DX, colour index AL; 6x8
; cells.
draw_text:	mov	[ink],al
.char:		lodsb
		or	al,al
		jz	.r
		cmp	al,'a'
		jb	.upper
		sub	al,20h
.upper:		sub	al,20h
		cmp	al,64
		jb	.glyph
		xor	al,al
.glyph:		xor	ah,ah
		mov	bx,ax
		shl	ax,3
		sub	ax,bx			; * 7
		add	ax,FONT
		mov	bx,ax
		push	si
		xor	si,si			; row
.row:		mov	ah,[bx + si]
		shl	ah,3
		push	cx
		mov	bp,5
.dot:		shl	ah,1
		jnc	.next
		push	ax
		push	dx
		add	dx,si
		mov	al,[ink]
		call	put_dot
		pop	dx
		pop	ax
.next:		inc	cx
		dec	bp
		jnz	.dot
		pop	cx
		inc	si
		cmp	si,7
		jb	.row
		pop	si
		add	cx,6
		jmp	.char
.r:		ret

; Dot CX, line DX, colour index AL, at this depth (all registers kept).
put_dot:	push	es
		push	ax
		push	bx
		push	cx
		push	dx
		push	di
		mov	[pd_x],cx
		mov	[pd_c],al
		mov	ax,dx
		mul	word [pitch]		; DX:AX line offset
		mov	bx,cx
		mov	cl,[code]
		cmp	cl,1
		jne	.not4
		shr	bx,1
		jmp	.addr
.not4:		cmp	cl,2
		je	.addr
		shl	bx,1
.addr:		add	ax,bx
		adc	dx,0
		mov	di,ax			; segment A000h + offset / 16
		and	di,0fh
		shr	ax,4
		shl	dx,12
		or	ax,dx
		add	ax,0a000h
		mov	es,ax
		xor	bh,bh
		mov	bl,[pd_c]
		cmp	cl,1
		jne	.b8
		mov	al,[es:di]		; 4 bpp: the left dot high
		test	byte [pd_x],1
		jnz	.low
		and	al,0fh
		shl	bl,4
		or	al,bl
		jmp	.st
.low:		and	al,0f0h
		or	al,bl
.st:		mov	[es:di],al
		jmp	.done
.b8:		cmp	cl,2
		jne	.b16
		mov	al,[PAL8 + bx]
		mov	[es:di],al
		jmp	.done
.b16:		shl	bx,1
		mov	ax,[PAL16 + bx]
		mov	[es:di],ax
.done:		pop	di
		pop	dx
		pop	cx
		pop	bx
		pop	ax
		pop	es
		ret

; ---------------------------------------------------------------------------
bpp_tab		db	4, 8, 16
		align	2
pitch_tab	dw	160, 320, 640
hz_tab		dw	61, 60, 56		; VRTCs a second (whole): a window
hz10_tab	dw	615, 599, 564		; tenths: 200 lines, 224, 24.8 kHz
clk16_tab	dw	8130, 8347, 8865	; 8 MHz / rate / 16
depth_names	dw	s_d16, s_d256, s_d64k
size_names	dw	s_8, s_16, s_32, s_64
sync224		db	0c1h,57h,1ch,0,9fh,0,10h,0fh,25h,0,0e0h,0,2,4
sync200		db	0c1h,57h,1ch,0,9fh,0,10h,0fh,25h,0,0c8h,0,0fh,8	; the BIOS's
		align	2
fbdesc		dw	0, 320, 200
windesc		dw	0, 0, 200, 0, 0
fb0		dw	0, 0, 160, 199, 0, 0, 0, 0, 0, 200, 0, 0, 0, 0, 0, 0
s_va		db	'PC-88VA', 0
s_va2		db	'PC-88VA2/VA3', 0
s_va91		db	'PC-88VA+VA-91', 0
s_unknown	db	'MACHINE ?', 0
s_320x		db	'320X', 0
s_d16		db	'16', 0
s_d256		db	'256', 0
s_d64k		db	'65536', 0
s_8		db	'8X8', 0
s_16		db	'16X16', 0
s_32		db	'32X32', 0
s_64		db	'64X64', 0
s_n		db	' N', 0
		align	2
machine		dw	0
saved_mode	dw	0
saved_bpp	dw	0
cs_lo		dw	0
cs_hi		dw	0
pitch		dw	0
height		dw	0
size		dw	0
seed		dw	0
ticks		dw	0
pd_x		dw	0
vrtc_hz		dw	60
vrtc_hz10	dw	600
clk16		dw	8347
src_seg		dw	0
src_lo		dw	0
src_hi		dw	0
zero_lo		dw	0
zero_hi		dw	0
page_lo		dw	0
page_hi		dw	0
sx		dw	0
sy		dw	0
saved_map	db	0
khz24		db	0
res_i		db	0
depth_i		db	0
size_i		db	0
bpp		db	0
code		db	0
shift		db	0
dshift		db	0
doubled		db	0
sync_sent	db	0
ink		db	0
pd_c		db	0
line		times	96 db 0
		align	2
