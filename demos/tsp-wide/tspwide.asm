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
; TSPWIDE.COM: does the TSP show a sprite 96 dots wide, and how many sprite
; bytes does a raster line take with it? PC-88VA/VA2/VA3, MS-DOS 4.0, 15 kHz
; display. Synthetic images only. See README.md.
;
; Keys: SPACE next page, BS previous page, ESC back to DOS.
;
; The display is that of a 15 kHz game: two 8-bpp 320-dot
; graphics screens, palette mode 3, 224 lines (SYNC), order G1, TSP sprites,
; G0; the descriptor tables at TSP pages 7Bh/7Ch, exchanged by a SPRON in the
; VRTC interrupt; HSPN 31; the 96x96 image at TVRAM 8000h. All text is in G1
; and all marks are in G0: neither costs the sprites a byte.
;
; A 16-colour image has two TSP dots a byte and a TSP dot is half a graphics
; dot, so in this mode a sprite costs one byte a graphics dot: 96 dots are 96
; bytes a line, 16 are 16, 8 are 8.

		cpu	186
		org	100h

BIG_SIZE	equ	96
LIMIT		equ	300		; vaeg: SPRVA_LINE_BYTES
COST		equ	4		; vaeg: SPRVA_LINE_COST
BY		equ	56		; the test block's first line
FOOT		equ	158		; the text below it
NPAGES		equ	10
G0_SEG		equ	0a000h		; 512-byte lines
G1_SEG		equ	0c000h		; 384-byte lines
TABLES		equ	7bh		; and 7Ch
CONTROL		equ	7fh
; TVRAM images (CPU offsets; below 7A00h or from 8000h)
I_BIG2		equ	1000h
I_COL16		equ	3400h		; 16x96, two colours, 600h each
I_NAR16		equ	4000h		; the same, only the left 6 dots opaque
I_COL8		equ	4c00h		; 8x96, two colours, 300h each
I_FILL		equ	5200h		; 4, 8 ... 48 dots x 8 lines
I_BOX16		equ	5c00h		; 16x16, two colours, 100h each
I_BIG		equ	8000h
; TSP colours (palette words 1-10)
C_BAND1		equ	1
C_BAND2		equ	2
C_GRID		equ	3
C_WHITE		equ	4
C_YELLOW	equ	5
C_A		equ	6
C_ALINE		equ	7
C_B		equ	8
C_BLINE		equ	9
C_ORANGE	equ	10
; graphics pens
P_BLACK		equ	16
P_TEXT		equ	17
P_GREEN		equ	18
P_BAD		equ	19
P_GREY		equ	20
P_YELLOW	equ	21
P_RED		equ	22
; keys
K_SPACE		equ	1
K_BS		equ	2
K_ESC		equ	4

%macro SETP 2				; port, value
		mov	dx,%1
		mov	ax,%2
		out	dx,ax
%endmacro
%macro SPR 6				; x, y, w, h, image, opaque width
		mov	word [a_x],%1
		mov	word [a_y],%2
		mov	word [a_w],%3
		mov	word [a_h],%4
		mov	word [a_img],%5
		mov	word [a_ow],%6
		call	add_spr
%endmacro

start:		cld
		mov	sp,0fffeh
		mov	bx,1000h
		mov	ah,4ah
		int	21h
		mov	dx,01cbh		; bit 3: a 24.8 kHz display
		in	al,dx
		test	al,08h
		jz	.khz15
		mov	dx,m_24khz
		jmp	fail
.khz15:		mov	bx,1000h		; 64 KB: the TVRAM as it was
		mov	ah,48h
		int	21h
		jnc	.mem
		mov	dx,m_memory
		jmp	fail
.mem:		mov	[save_seg],ax
		call	model_id
		call	video_save
		call	screen_init
		or	ax,ax
		jz	.mode
		call	video_restore
		mov	dx,m_mode
		jmp	fail
.mode:		call	irq_on
		call	scan_keys
		mov	[keys],al

.page:		call	page_show
.loop:
.wait:		mov	ax,[tick]
		mov	bx,ax
		sub	bx,[last]
		jz	.wait
		mov	[last],ax
		cmp	byte [moving],0
		je	.still
		dec	bx			; frames without a move: counted
		add	[missed],bx
		call	move_big
		call	motion_status
		jmp	.keys
.still:		test	byte [tick],7
		jnz	.keys
		call	status_draw
.keys:		call	scan_keys
		mov	ah,[keys]
		mov	[keys],al
		not	ah
		and	al,ah
		test	al,K_ESC
		jnz	leave
		test	al,K_SPACE
		jz	.bs
		inc	word [page]
		cmp	word [page],NPAGES
		jb	.page
		mov	word [page],0
		jmp	.page
.bs:		test	al,K_BS
		jz	.loop
		dec	word [page]
		jns	.page
		mov	word [page],NPAGES - 1
		jmp	.page

leave:		call	scan_keys		; until ESC is released
		or	al,al
		jnz	leave
		call	irq_off
		call	video_restore
		mov	cx,3000			; the keys the BIOS still had to take
.drain:		push	cx
		mov	ah,06h
		mov	dl,0ffh
		int	21h
		pop	cx
		loop	.drain
		mov	dx,m_end
		mov	ah,09h
		int	21h
		mov	ax,4c00h
		int	21h
fail:		mov	ah,09h
		int	21h
		mov	ax,4c01h
		int	21h

; ---------------------------------------------------------------------------
; Machine: the ROM word at F000:FFFE.
model_id:	push	es
		mov	ax,0f000h
		mov	es,ax
		mov	ax,[es:0fffeh]
		pop	es
		mov	[model],ax
		mov	si,s_va
		cmp	ax,0ffffh
		je	.r
		mov	si,s_va2
		cmp	ax,0fffeh
		je	.r
		mov	si,s_va91
		cmp	ax,0fffdh
		je	.r
		mov	si,s_unknown
.r:		mov	[model_str],si
		ret

; ---------------------------------------------------------------------------
; The BIOS's screen: mode, memory map, readable ports and all 64 KB of TVRAM.
video_save:	push	es
		mov	ax,0338h
		mov	es,ax
		mov	ax,[es:000fh]
		mov	[old_mode],ax
		mov	ax,[es:0011h]
		mov	[old_bpp],ax
		mov	dx,0153h
		in	al,dx
		mov	[old_map],al
		cli
		call	map_tvram
		push	ds
		mov	es,[save_seg]
		mov	ax,0a000h
		mov	ds,ax
		xor	si,si
		xor	di,di
		mov	cx,8000h
		rep	movsw
		pop	ds
		mov	al,[old_map]
		mov	dx,0153h
		out	dx,al
		sti
		pop	es
		ret

; Everything back: GVRAM cleared, the TVRAM, the BIOS's 200-line SYNC, the
; text and sprites on, then the BIOS's own mode set and cursor.
video_restore:	push	cs
		pop	ds
		cli
		call	map_gvram
		call	clear_gvram
		call	map_tvram
		push	ds
		mov	ax,0a000h
		mov	es,ax
		mov	ds,[save_seg]
		xor	si,si
		xor	di,di
		mov	cx,8000h
		rep	movsw
		pop	ds
		push	cs
		pop	es
		mov	al,[old_map]
		mov	dx,0153h
		out	dx,al
		mov	si,sync200
		call	send_sync
		mov	al,CONTROL
		call	dspon
		mov	al,7eh
		call	spron
		mov	dx,0148h		; text shown again
		mov	al,03h
		out	dx,al
		sti
		xor	ah,ah
		mov	bx,[old_mode]
		mov	cx,[old_bpp]
		xor	dx,dx
		int	8fh
		mov	ax,0a00h
		int	8fh
		push	cs
		pop	ds
		mov	si,ports_dos		; what the mode set leaves
		call	set_ports
		mov	bx,2			; mode 2's palette, for both screens
		mov	dx,300h
.pal:		mov	si,palette_dos
		mov	cx,16
.word:		lodsw
		out	dx,ax
		add	dx,2
		loop	.word
		dec	bx
		jnz	.pal
		mov	ah,17h			; sprite BIOS: go on
		int	84h
		mov	ax,2503h		; cursor shown, blinking
		int	83h
		push	cs
		pop	ds
		push	cs
		pop	es
		mov	al,[old_map]
		mov	dx,0153h
		out	dx,al
		ret

; The test's display mode. AX = 0, or the BIOS's error.
screen_init:	mov	ax,1702h		; text erased
		int	83h
		mov	ah,0			; single plane, two screens, 320 dots,
		mov	bx,0e00eh		; 200-line raster, 8 bits a pixel
		mov	cx,0808h
		xor	dx,dx
		int	8fh
		or	ax,ax
		jz	.ok
		push	cs
		pop	ds
		push	cs
		pop	es
		ret
.ok:		mov	ax,0b01h
		int	8fh
		mov	ah,16h			; sprite BIOS: pause
		int	84h
		push	cs
		pop	ds
		push	cs
		pop	es
		cli
		call	map_gvram
		mov	dx,580h
		mov	al,10h
		out	dx,al
		mov	dx,100h			; two-screen mode
		in	ax,dx
		or	ax,0800h
		out	dx,ax
		mov	dx,102h			; both 8 bits a pixel
		in	ax,dx
		and	ax,0fcfch
		or	ax,0202h
		out	dx,ax
		mov	si,ports_port
		call	set_ports
		call	clear_gvram
		mov	bx,2			; the palette, twice
.pal:		mov	si,palette
		mov	dx,300h
		mov	cx,32
.word:		lodsw
		out	dx,ax
		add	dx,2
		loop	.word
		dec	bx
		jnz	.pal
		mov	si,sync224
		call	send_sync
		mov	dx,0148h		; the text off, sprites kept
		mov	al,83h
		out	dx,al
		call	map_tvram
		mov	ax,0a000h
		mov	es,ax
		xor	di,di
		xor	ax,ax
		mov	cx,8000h
		rep	stosw
		mov	di,CONTROL << 8		; each split 0 dots wide at 3F0h
		mov	cx,4
.split:		mov	word [es:di + 1ah],03f0h
		add	di,32
		loop	.split
		call	images
		call	map_gvram
		push	cs
		pop	es
		mov	al,15h			; CURDEF: sprite 31, cursor off
		call	t_cmd
		mov	al,0f8h
		call	t_prm
		mov	al,CONTROL
		call	dspon
		mov	al,TABLES
		mov	[shown],al
		call	spron
		sti
		xor	ax,ax
		ret

set_ports:	lodsw				; port, value pairs, 0 ends
		or	ax,ax
		jz	.r
		mov	dx,ax
		lodsw
		out	dx,ax
		jmp	set_ports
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

; Port 153h: TVRAM or GVRAM at A0000h (interrupts off while TVRAM is mapped).
map_tvram:	mov	ah,1
		jmp	map_set
map_gvram:	mov	ah,4
map_set:	mov	dx,0153h
		in	al,dx
		and	al,0f0h
		or	al,ah
		out	dx,al
		ret

; ---------------------------------------------------------------------------
; TSP commands. The waits are bounded: a TSP that stays busy cannot hang us.
t_cmd:		push	cx
		mov	ah,al
		mov	dx,0142h
		xor	cx,cx
.w:		in	al,dx
		test	al,05h
		loopnz	.w
		mov	al,ah
		out	dx,al
		pop	cx
		ret
t_prm:		push	cx
		mov	ah,al
		mov	dx,0142h
		xor	cx,cx
.w:		in	al,dx
		test	al,01h
		loopnz	.w
		mov	al,ah
		mov	dx,0146h
		out	dx,al
		pop	cx
		ret
send_sync:	mov	al,10h
		call	t_cmd
		mov	cx,14
.b:		lodsb
		call	t_prm
		loop	.b
		ret
dspon:		push	ax			; DSPON, control table page AL
		mov	al,12h
		call	t_cmd
		pop	ax
		call	t_prm
		xor	al,al
		call	t_prm
		xor	al,al
		jmp	t_prm
spron:		push	ax			; SPRON, descriptor page AL, HSPN 31
		mov	al,82h
		call	t_cmd
		pop	ax
		call	t_prm
		xor	al,al
		call	t_prm
		mov	al,0f8h
		jmp	t_prm

; ---------------------------------------------------------------------------
irq_on:		cli
		push	es
		xor	ax,ax
		mov	es,ax
		mov	ax,[es:0ah * 4]
		mov	[old_vrtc],ax
		mov	ax,[es:0ah * 4 + 2]
		mov	[old_vrtc + 2],ax
		mov	word [es:0ah * 4],vrtc
		mov	[es:0ah * 4 + 2],cs
		pop	es
		mov	dx,18ah
		in	al,dx
		mov	[old_mask],al
		mov	al,0fbh			; only VRTC (IR2)
		out	dx,al
		sti
		ret
irq_off:	cli
		push	es
		xor	ax,ax
		mov	es,ax
		mov	ax,[old_vrtc]
		mov	[es:0ah * 4],ax
		mov	ax,[old_vrtc + 2]
		mov	[es:0ah * 4 + 2],ax
		pop	es
		mov	al,[old_mask]
		mov	dx,18ah
		out	dx,al
		sti
		ret

; VRTC: the status first and SPROV at once (the manual: within 160 us), then
; the finished descriptor table, shown by a SPRON. SPROV is left out on
; the motion page so that its SPRON comes early in the blanking.
vrtc:		pusha
		push	ds
		push	cs
		pop	ds
		mov	dx,0142h
		in	al,dx
		mov	[st_now],al
		or	[st_all],al
		cmp	byte [moving],0
		jne	.pend
		mov	al,81h
		call	t_cmd
		mov	dx,0142h
		mov	cx,500
.obf:		in	al,dx
		test	al,02h
		jnz	.read
		loop	.obf
		jmp	.pend
.read:		mov	dx,0146h
		in	al,dx
		mov	byte [sp_ok],1
		mov	[sp_now],al
		or	[sp_all],al
.pend:		cmp	byte [pend],0
		je	.eoi
		mov	al,[shown]
		xor	al,7bh ^ 7ch
		mov	[shown],al
		call	spron
		mov	byte [pend],0
.eoi:		inc	word [tick]
		mov	dx,188h
		mov	al,20h
		out	dx,al
		pop	ds
		popa
		iret

; AL = the keys held.
scan_keys:	xor	bl,bl
		in	al,09h			; SPACE bit 6, ESC bit 7
		test	al,40h
		jnz	.e
		or	bl,K_SPACE
.e:		test	al,80h
		jnz	.b
		or	bl,K_ESC
.b:		in	al,0ch			; BS bit 5 (own key)
		test	al,20h
		jz	.bs
		in	al,08h			; INS/DEL bit 3 (the PC-8801's)
		test	al,08h
		jnz	.r
.bs:		or	bl,K_BS
.r:		mov	al,bl
		ret

; ---------------------------------------------------------------------------
; Images (ES = TVRAM). A byte is one graphics dot: the colour in both nibbles.
images:		mov	di,I_BIG
		mov	word [i_c1],(C_BAND1 * 11h) | (C_BAND2 * 1100h)
		call	big_image
		mov	di,I_BIG2
		mov	word [i_c1],(C_ORANGE * 11h) | (C_BAND1 * 1100h)
		call	big_image
		mov	bp,96			; 16-dot columns
		mov	di,I_COL16
		mov	word [i_w],16
		mov	word [i_ow],15
		call	.two
		mov	di,I_NAR16
		mov	word [i_ow],6
		call	.two
		mov	di,I_COL8
		mov	word [i_w],8
		mov	word [i_ow],7
		call	.two
		mov	bp,16
		mov	di,I_BOX16
		mov	word [i_w],16
		mov	word [i_ow],16
		call	.two
		mov	bp,8			; the fillers
		mov	di,I_FILL
		mov	word [i_w],4
.fill:		mov	ax,[i_w]
		mov	[i_ow],ax
		mov	ax,(C_B * 11h) | (C_WHITE * 1100h)
		call	column
		add	word [i_w],4
		cmp	word [i_w],48
		jbe	.fill
		ret
.two:		mov	ax,(C_A * 11h) | (C_ALINE * 1100h)
		call	column
		mov	ax,(C_B * 11h) | (C_BLINE * 1100h)
; An image of BP lines, [i_w] dots wide, [i_ow] of them opaque: colour AL, the
; first dot, the last opaque dot and every 8th line AH.
column:		xor	dx,dx
.line:		xor	bx,bx
.dot:		mov	cl,ah
		test	dl,7
		jz	.w
		or	bx,bx
		jz	.w
		mov	si,[i_ow]
		dec	si
		cmp	bx,si
		je	.w
		mov	cl,al
.w:		cmp	bx,[i_ow]
		jb	.o
		xor	cl,cl
.o:		mov	[es:di],cl
		inc	di
		inc	bx
		cmp	bx,[i_w]
		jb	.dot
		inc	dx
		cmp	dx,bp
		jb	.line
		ret

; The 96x96 image at DI: bands of 8 lines in two colours, a grid every 8
; dots, a white border, a yellow diagonal, the line numbers 00-88 twice.
big_image:	mov	[i_base],di
		xor	dx,dx			; DL line, BL dot
.line:		xor	bx,bx
.dot:		mov	al,C_WHITE * 11h
		or	bl,bl
		jz	.w
		or	dl,dl
		jz	.w
		cmp	bl,BIG_SIZE - 1
		je	.w
		cmp	dl,BIG_SIZE - 1
		je	.w
		mov	al,C_YELLOW * 11h
		cmp	bl,dl
		je	.w
		mov	al,C_GRID * 11h
		test	bl,7
		jz	.w
		test	dl,7
		jz	.w
		mov	al,[i_c1]
		test	dl,8
		jz	.w
		mov	al,[i_c2]
.w:		stosb
		inc	bx
		cmp	bl,BIG_SIZE
		jb	.dot
		inc	dx
		cmp	dl,BIG_SIZE
		jb	.line
		xor	dx,dx			; the numbers
.num:		mov	ax,dx
		mov	cl,10
		div	cl
		push	ax
		mov	di,18
		call	.digit
		pop	ax
		push	ax
		mov	al,ah
		mov	di,26
		call	.digit
		pop	ax
		push	ax
		mov	di,66
		call	.digit
		pop	ax
		mov	al,ah
		mov	di,74
		call	.digit
		add	dx,8
		cmp	dx,BIG_SIZE
		jb	.num
		ret
.digit:		xor	ah,ah			; digit AL at dot DI of line DX + 1
		mov	si,ax
		shl	si,3
		sub	si,ax
		add	si,FONT + 7 * 16
		mov	ax,dx
		inc	ax
		imul	ax,ax,BIG_SIZE
		add	di,ax
		add	di,[i_base]
		mov	cx,7
.row:		lodsb
		shl	al,3
		mov	bx,5
.d:		shl	al,1
		jnc	.n
		mov	byte [es:di],C_WHITE * 11h
.n:		inc	di
		dec	bx
		jnz	.d
		add	di,BIG_SIZE - 5
		loop	.row
		ret

; ---------------------------------------------------------------------------
; The sprite list: 32 slots of x, y, width, height, image, opaque width.
L_X		equ	0
L_Y		equ	2
L_W		equ	4
L_H		equ	6			; 0: slot not used
L_IMG		equ	8
L_OW		equ	10
L_SIZE		equ	12

list_clear:	mov	di,list
		mov	cx,32 * L_SIZE / 2
		xor	ax,ax
		rep	stosw
		mov	[slot],ax
		ret
; a_x .. a_ow into slot [slot], which goes on.
add_spr:	push	si
		push	di
		push	cx
		imul	di,[slot],L_SIZE
		add	di,list
		mov	si,a_x
		mov	cx,L_SIZE / 2
		rep	movsw
		inc	word [slot]
		pop	cx
		pop	di
		pop	si
		ret

; The list as descriptors into the table not shown; then VRTC exchanges them.
commit:		mov	si,list
		mov	di,desc
		mov	cx,32
.d:		cmp	word [si + L_H],0
		jne	.on
		xor	ax,ax
		stosw
		stosw
		stosw
		jmp	.next
.on:		mov	ax,[si + L_H]		; YSIZE, SW, YP
		shr	ax,2
		dec	ax
		shl	ax,10
		or	ax,[si + L_Y]
		or	ax,0200h
		stosw
		mov	ax,[si + L_W]		; XSIZE (4 bytes = 4 graphics dots), XP
		shr	ax,2
		dec	ax
		shl	ax,11
		mov	bx,[si + L_X]
		shl	bx,1
		and	bx,3ffh
		or	ax,bx
		stosw
		mov	ax,[si + L_IMG]		; SPDA: 0000-3FFFh, 8000-BFFFh
		shr	ax,1
		test	ah,40h
		jz	.a
		add	ax,4000h
.a:		stosw
.next:		xor	ax,ax
		stosw
		add	si,L_SIZE
		loop	.d
		push	es
		cli
		call	map_tvram
		mov	ax,0a000h
		mov	es,ax
		xor	di,di
		mov	ah,[shown]
		xor	ah,7bh ^ 7ch
		xor	al,al
		mov	di,ax
		mov	si,desc
		mov	cx,128
		rep	movsw
		call	map_gvram
		mov	byte [pend],1
		sti
		pop	es
		ret
commit_wait:	call	commit
.w:		cmp	byte [pend],0
		jne	.w
		ret

; AX = vaeg's sum over the list on line DX: width + 4 bytes a sprite, hidden
; parts included.
line_sum:	xor	ax,ax
		mov	si,list
		mov	cx,32
.s:		mov	bx,dx
		sub	bx,[si + L_Y]
		cmp	bx,[si + L_H]
		jae	.n
		add	ax,[si + L_W]
		add	ax,COST
.n:		add	si,L_SIZE
		loop	.s
		ret

; ---------------------------------------------------------------------------
; Page [page]: the sprites off, G0 and G1 cleared, everything drawn, then
; the new list.
page_show:	mov	byte [moving],0
		call	list_clear
		call	commit_wait
		call	clear_gvram
		mov	word [lab_x],-1
		mov	byte [backs],1
		mov	bx,[page]
		shl	bx,2
		mov	si,[pages + bx]
		push	bx
		mov	cx,1
		mov	dx,4
		mov	al,P_YELLOW
		call	text
		mov	si,[model_str]
		mov	cx,1
		mov	dx,13
		mov	al,P_TEXT
		call	text
		mov	si,s_word
		mov	al,P_TEXT
		call	text
		mov	ax,[model]
		mov	bl,P_TEXT
		call	hex4
		pop	bx
		call	[pages + bx + 2]
		cmp	byte [backs],0
		je	.nb
		call	backs_draw
.nb:		cmp	word [lab_x],-1
		je	.nl
		call	labels
.nl:		xor	ax,ax
		mov	[missed],ax
		mov	[st_all],al
		mov	[sp_all],al
		mov	[sp_ok],al
		mov	al,[page]
		cmp	al,NPAGES - 1
		jne	.go
		mov	byte [moving],1
.go:		call	commit_wait
		call	status_draw
		mov	ax,[tick]
		mov	[last],ax
		ret

; The opaque part of every sprite in red on G0, behind the sprites: red is
; seen only where a listed sprite is not shown.
backs_draw:	push	es
		mov	si,list
		mov	cx,32
.s:		push	cx
		mov	bp,[si + L_H]
		or	bp,bp
		jz	.next
		cmp	word [si + L_OW],0
		je	.next
		mov	dx,[si + L_Y]
.line:		mov	ax,dx
		shl	ax,5
		add	ax,G0_SEG
		mov	es,ax
		mov	di,[si + L_X]
		mov	cx,[si + L_OW]
.dot:		cmp	di,320
		jae	.out
		mov	byte [es:di],P_RED
.out:		inc	di
		loop	.dot
		inc	dx
		dec	bp
		jnz	.line
.next:		pop	cx
		add	si,L_SIZE
		loop	.s
		pop	es
		ret

; Twelve steps of 8 lines at [lab_x]: the step's count ([lab_n], + [lab_i]),
; the sum on its lines, and O if the rule shows all of it, X if not.
labels:		mov	si,s_labels
		mov	cx,[lab_x]
		mov	dx,BY - 8
		mov	al,P_GREY
		call	text
		mov	dx,BY
		mov	ax,[lab_n]
		mov	[l_n],ax
.step:		mov	cx,[lab_x]
		mov	ax,[l_n]
		mov	bl,P_TEXT
		push	dx
		mov	di,2
		call	number
		add	cx,6
		push	cx
		call	line_sum
		pop	cx
		mov	bl,P_GREEN
		mov	si,s_o
		cmp	ax,LIMIT
		jbe	.fits
		mov	bl,P_BAD
		mov	si,s_x
.fits:		mov	di,3
		push	si
		call	number
		pop	si
		mov	al,bl
		call	text
		pop	dx
		mov	ax,[lab_i]
		add	[l_n],ax
		add	dx,8
		cmp	dx,BY + BIG_SIZE
		jb	.step
		ret

; A staircase from slot [slot] on: [s_n] sprites [s_w] wide at [s_x0], one
; column each, sprite k (from 1) on the steps whose count is k or more; the
; steps count [lab_n], [lab_n] + 1 ... Images [s_img] and [s_img] + [s_isz] in
; turn. From sprite [s_wrap] on again from [s_x0] + 8.
stairs:		mov	word [s_k],1
.k:		mov	ax,[s_k]
		mov	bx,ax
		dec	bx
		mov	dx,[s_x0]
		cmp	ax,[s_wrap]
		jb	.x
		sub	bx,[s_wrap]
		inc	bx
		add	dx,8
.x:		push	ax
		push	dx
		mov	ax,bx
		mul	word [s_w]
		mov	bx,ax
		pop	dx
		pop	ax
		add	bx,dx
		mov	[a_x],bx
		sub	ax,[lab_n]		; first step
		jns	.f
		xor	ax,ax
.f:		shl	ax,3
		mov	bx,BIG_SIZE
		sub	bx,ax
		mov	[a_h],bx
		add	ax,BY
		mov	[a_y],ax
		mov	ax,[s_w]
		mov	[a_w],ax
		mov	ax,[s_ow]
		mov	[a_ow],ax
		mov	ax,[s_img]
		test	byte [s_k],1
		jnz	.i
		add	ax,[s_isz]
.i:		mov	[a_img],ax
		call	add_spr
		mov	ax,[s_k]		; its number above the block (mod 10)
		cmp	ax,[s_wrap]
		jae	.nn
		mov	cx,[a_x]
		mov	dx,[s_w]
		sub	dx,5
		shr	dx,1
		add	cx,dx
		mov	bl,10
		div	bl
		mov	al,ah
		add	al,'0'
		mov	[s_digit],al
		mov	si,s_digit
		mov	dx,BY - 8
		mov	al,P_GREY
		call	text
.nn:		inc	word [s_k]
		mov	ax,[s_k]
		cmp	ax,[s_n]
		jbe	.k
		ret

; Parameters: x0, count, first step's count, label x, wrap
%macro STAIR16 5
		mov	word [s_img],I_COL16
		mov	word [s_isz],600h
		mov	word [s_w],16
		mov	word [s_ow],15
		STAIR %1,%2,%3,%4,%5
%endmacro
%macro STAIR8 5
		mov	word [s_img],I_COL8
		mov	word [s_isz],300h
		mov	word [s_w],8
		mov	word [s_ow],7
		STAIR %1,%2,%3,%4,%5
%endmacro
%macro STAIR 5
		mov	word [s_x0],%1
		mov	word [s_n],%2
		mov	word [lab_n],%3
		mov	word [lab_i],1
		mov	word [lab_x],%4
		mov	word [s_wrap],%5
		call	stairs
%endmacro

body_text:	mov	cx,1			; SI: lines from 28; 1 = the footer
		mov	dx,32
		mov	al,P_TEXT
		jmp	text

; ---------------------------------------------------------------------------
pg_1:		mov	word [slot],30
		SPR	112, BY, 96, 96, I_BIG, 96
		xor	bp,bp			; line numbers beside it
.n:		mov	dx,bp
		add	dx,BY
		mov	cx,88
		mov	ax,bp
		mov	di,2
		mov	bl,P_GREY
		call	number
		mov	cx,214
		mov	ax,bp
		mov	di,2
		call	number
		add	bp,8
		cmp	bp,96
		jb	.n
		mov	si,t_1
		jmp	body_text

pg_2a:		STAIR16	48, 11, 0, 0, 99
		mov	word [slot],30
		SPR	224, BY, 96, 96, I_BIG, 96
		mov	si,t_2a
		jmp	body_text

pg_2b:		mov	word [s_img],I_NAR16
		mov	word [s_isz],600h
		mov	word [s_w],16
		mov	word [s_ow],6
		STAIR	48, 19, 8, 0, 12
		mov	word [slot],30
		SPR	224, BY, 96, 96, I_BIG, 96
		mov	si,t_2b
		jmp	body_text

pg_3a:		STAIR8	54, 21, 10, 0, 99
		mov	word [slot],30
		SPR	224, BY, 96, 96, I_BIG, 96
		mov	si,t_3a
		jmp	body_text

; Eight 16-dot sprites (160) and the large one (100); each step a filler 4
; bytes wider: 268, 272 ... 312.
pg_3b:		mov	word [lab_x],0
		mov	word [lab_n],4
		mov	word [lab_i],4
		mov	bp,48
		mov	word [a_img],I_COL16
.eight:		mov	[a_x],bp
		mov	word [a_y],BY
		mov	word [a_w],16
		mov	word [a_h],96
		mov	word [a_ow],15
		call	add_spr
		xor	word [a_img],I_COL16 ^ (I_COL16 + 600h)
		add	bp,16
		cmp	bp,48 + 128
		jb	.eight
		mov	word [a_x],176
		mov	word [a_h],8
		mov	word [a_img],I_FILL
		mov	word [a_w],4
.fill:		mov	ax,[a_w]
		mov	[a_ow],ax
		call	add_spr
		mov	ax,[a_w]
		shl	ax,3
		add	[a_img],ax
		add	word [a_y],8
		add	word [a_w],4
		cmp	word [a_w],48
		jbe	.fill
		mov	word [slot],30
		SPR	224, BY, 96, 96, I_BIG, 96
		mov	si,t_3b
		jmp	body_text

pg_4:		SPR	224, BY, 96, 96, I_BIG, 96
		STAIR8	54, 21, 10, 0, 99
		mov	si,t_4
		jmp	body_text

pg_5a:		STAIR8	48, 10, 0, 0, 99
		mov	word [slot],29
		SPR	128, BY, 96, 96, I_BIG2, 96
		SPR	224, BY, 96, 96, I_BIG, 96
		mov	si,t_5a
		jmp	body_text

pg_5b:		STAIR16	48, 14, 3, 272, 99
		mov	word [slot],30
		SPR	-48, BY, 96, 96, I_BIG, 96
		mov	si,t_5b
		jmp	body_text

pg_5c:		STAIR16	48, 14, 3, 0, 99
		mov	word [slot],30
		SPR	272, BY, 96, 96, I_BIG, 96
		mov	si,t_5c
		jmp	body_text

; Three rows of ten 16x16 sprites (descriptors 0-29), the large one behind.
pg_6:		mov	word [a_w],16
		mov	word [a_h],16
		mov	word [a_ow],16
		mov	word [a_img],I_BOX16
		mov	word [a_y],BY + 8
.row:		mov	word [a_x],8
.ten:		call	add_spr
		xor	word [a_img],100h
		add	word [a_x],32
		cmp	word [a_x],320
		jb	.ten
		add	word [a_y],32
		cmp	word [a_y],BY + 96
		jb	.row
		call	backs_draw		; red behind the small ones only
		mov	byte [backs],0
		mov	word [a_y],BY
		SPR	-48, BY, 96, 96, I_BIG, 0
		mov	word [step],1
		mov	si,t_6
		jmp	body_text

; One dot a frame between -48 and 272, shown at the next VRTC.
move_big:	cmp	byte [pend],0
		jne	.r
		mov	ax,[list + 30 * L_SIZE + L_X]
		add	ax,[step]
		mov	[list + 30 * L_SIZE + L_X],ax
		cmp	ax,-48
		je	.turn
		cmp	ax,272
		jne	.go
.turn:		neg	word [step]
.go:		jmp	commit
.r:		ret

status_draw:	mov	cx,1
		mov	dx,22
		mov	si,s_st
		mov	al,P_TEXT
		call	text
		mov	al,[st_now]
		call	.hex
		mov	si,s_all
		call	.str
		mov	al,[st_all]
		call	.hex
		mov	si,s_sprov
		call	.str
		cmp	byte [moving],0
		jne	.motion
		mov	si,s_none
		cmp	byte [sp_ok],0
		je	.str
		mov	al,[sp_now]
		call	.hex
		mov	si,s_all
		call	.str
		mov	al,[sp_all]
.hex:		mov	bl,P_TEXT
		jmp	hex2
.str:		mov	al,P_TEXT
		jmp	text
.motion:	mov	si,s_missed
		call	.str
		mov	ax,[missed]
		mov	di,5
		mov	bl,P_TEXT
		jmp	number

; The motion page's figures, one a frame, so that drawing never costs a move.
motion_status:	mov	dx,22
		mov	bl,P_TEXT
		mov	al,[tick]
		and	al,7
		jz	.now
		dec	al
		jz	.all
		dec	al
		jnz	.r
		mov	ax,[missed]
		mov	cx,1 + 43 * 6
		mov	di,5
		jmp	number
.now:		mov	al,[st_now]
		mov	cx,1 + 11 * 6
		jmp	hex2
.all:		mov	al,[st_all]
		mov	cx,1 + 18 * 6
		jmp	hex2
.r:		ret

; ---------------------------------------------------------------------------
; Text on G1, 6x8 cells on opaque black: string SI, dot CX, line DX, pen AL.
; 10 = next line (dot 1, 9 lines down), 1 = to the footer. CX goes on; DX, BX
; and DI are kept.
text:		mov	[t_pen],al
		push	bx
		push	di
.c:		lodsb
		or	al,al
		jz	.r
		cmp	al,10
		jne	.f
		mov	cx,1
		add	dx,9
		jmp	.c
.f:		cmp	al,1
		jne	.g
		mov	cx,1
		mov	dx,FOOT
		jmp	.c
.g:		call	glyph
		jmp	.c
.r:		pop	di
		pop	bx
		ret
glyph:		push	es
		push	si
		push	dx
		xor	ah,ah
		sub	al,32
		mov	si,ax
		shl	si,3
		sub	si,ax
		add	si,FONT
		imul	ax,dx,24
		add	ax,G1_SEG
		mov	es,ax
		mov	di,cx
		mov	dh,8
.row:		xor	al,al
		cmp	dh,1
		je	.b
		lodsb
.b:		shl	al,3
		mov	dl,6
.dot:		mov	ah,P_BLACK
		shl	al,1
		jnc	.p
		mov	ah,[t_pen]
.p:		mov	[es:di],ah
		inc	di
		dec	dl
		jnz	.dot
		add	di,384 - 6
		dec	dh
		jnz	.row
		add	cx,6
		pop	dx
		pop	si
		pop	es
		ret
; AX in DI digits, right-aligned, pen BL.
number:		push	si
		push	dx
		mov	si,numbuf + 5
		mov	byte [si],0
.d:		xor	dx,dx
		push	cx
		mov	cx,10
		div	cx
		pop	cx
		add	dl,'0'
		dec	si
		mov	[si],dl
		dec	di
		jz	.go
		or	ax,ax
		jnz	.d
.sp:		dec	si
		mov	byte [si],' '
		dec	di
		jnz	.sp
.go:		pop	dx
		mov	al,bl
		call	text
		pop	si
		ret
hex4:		push	ax
		mov	al,ah
		call	hex2
		pop	ax
hex2:		push	si
		push	ax			; AL in hexadecimal, pen BL
		shr	al,4
		call	.n
		mov	[numbuf],al
		pop	ax
		and	al,15
		call	.n
		mov	[numbuf + 1],al
		mov	byte [numbuf + 2],0
		mov	si,numbuf
		mov	al,bl
		call	text
		pop	si
		ret
.n:		add	al,'0'
		cmp	al,'9'
		jbe	.r
		add	al,7
.r:		ret

; ---------------------------------------------------------------------------
pages		dw	h_1, pg_1, h_2a, pg_2a, h_2b, pg_2b, h_3a, pg_3a, h_3b, pg_3b
		dw	h_4, pg_4, h_5a, pg_5a, h_5b, pg_5b, h_5c, pg_5c, h_6, pg_6

; At most 53 characters a line (build.py checks).
h_1		db	'TSPWIDE 1: ONE 96X96 SPRITE ALONE', 0
h_2a		db	'TSPWIDE 2A: 16-DOT STAIRCASE, 96X96 LAST', 0
h_2b		db	'TSPWIDE 2B: 16-DOT STAIRCASE GOES ON, 96X96 LAST', 0
h_3a		db	'TSPWIDE 3A: 8-DOT STAIRCASE, 96X96 LAST', 0
h_3b		db	'TSPWIDE 3B: FINE SEARCH, 4 BYTES A STEP', 0
h_4		db	'TSPWIDE 4: 96X96 FIRST, 8-DOT STAIRCASE BEHIND', 0
h_5a		db	'TSPWIDE 5A: TWO 96X96 LAST, 8-DOT STAIRCASE', 0
h_5b		db	'TSPWIDE 5B: 96X96 HALF OUTSIDE ON THE LEFT', 0
h_5c		db	'TSPWIDE 5C: 96X96 HALF OUTSIDE ON THE RIGHT', 0
h_6		db	'TSPWIDE 6: 96X96 MOVES 1 DOT A FRAME', 0

t_1		db	'SPRITE 30 ONLY. SUM 96+4 = 100 BYTES A LINE.', 1
		db	'RULE: SHOWN WHOLE, NO RED ANYWHERE.', 10
		db	'LOOK FOR: WHITE BORDER ON 4 SIDES, GRID EVERY 8', 10
		db	'DOTS, STRAIGHT YELLOW DIAGONAL, NUMBERS 00-88', 10
		db	'LEVEL WITH THE GREY ONES OUTSIDE.', 10
		db	'RED = A LISTED SPRITE IS NOT SHOWN THERE.', 10
		db	'SPACE NEXT   BS PREVIOUS   ESC DOS', 0
t_2a		db	'N SPRITES OF 16+4 BYTES, THEN 96+4 (SPRITE 30).', 1
		db	'RULE (300 A LINE): 96X96 SHOWN TO N=10, LOST AT 11.', 10
		db	'O = ALL SHOWN, X = SUM OVER 300, 96X96 LINES RED.', 10
		db	'THE SMALL SPRITES ARE ALL SHOWN. NO OVERLAP.', 10
		db	'NOTE THE FIRST N WITH RED IN THE 96X96 PLACE, AND', 10
		db	'WHETHER ITS LINES ARE MISSING WHOLE OR CUT.', 0
t_2b		db	'N SPRITES OF 16+4 BYTES, THEN 96+4 (SPRITE 30).', 1
		db	'RULE: 96X96 SHOWN FOR N=8,9,10, LOST FROM 11.', 10
		db	'SMALL ONES SHOWN TO N=15 (300), 16-19 LOST.', 10
		db	'OVERLAP: 12-19 LIE 8 DOTS RIGHT OF 1-8, ONLY THE', 10
		db	'LEFT 6 DOTS OF EACH ARE OPAQUE, SO NONE HIDES', 10
		db	'ANOTHER. RED = A LISTED SPRITE NOT SHOWN.', 0
t_3a		db	'N SPRITES OF 8+4 BYTES, THEN 96+4 (SPRITE 30).', 1
		db	'RULE: 96X96 SHOWN TO N=16 (292), LOST AT 17 (304).', 10
		db	'THE SMALL SPRITES ARE ALL SHOWN. NO OVERLAP.', 10
		db	'WITH 2A THIS TELLS THE COST OF A SPRITE FROM THE', 10
		db	'COST OF ITS BYTES. RED = NOT SHOWN.', 0
t_3b		db	'8 OF 16+4, ONE OF N+4 (N = 4-48), THEN 96+4.', 1
		db	'RULE: 96X96 SHOWN TO N=36 (300), LOST AT 40 (304).', 10
		db	'EACH STEP ADDS 4 BYTES, THE NUMBER OF SPRITES ON A', 10
		db	'LINE STAYS 10. NO OVERLAP.', 10
		db	'NOTE THE FIRST N WITH RED IN THE 96X96 PLACE.', 0
t_4		db	'SPRITE 0 IS 96+4 BYTES, THEN N OF 8+4.', 1
		db	'RULE: 96X96 ALWAYS SHOWN. SMALL ONES 1-16 SHOWN,', 10
		db	'17-21 LOST: RED IN THE 5 RIGHTMOST COLUMNS.', 10
		db	'THE FIRST LOST SPRITE IS AT N=17 (304). NO OVERLAP.', 10
		db	'NOTE WHICH COLUMNS ARE RED, AND IF THE 96X96 HAS', 10
		db	'ANY RED.', 0
t_5a		db	'N OF 8+4, 96+4 (SPRITE 29), 96+4 (SPRITE 30).', 1
		db	'RULE: BOTH SHOWN TO N=8 (296). FROM N=9 (308) THE', 10
		db	'RIGHT ONE IS LOST, THE LEFT ONE STAYS.', 10
		db	'NO OVERLAP. THE LAST STEP HAS ONLY 10 (SUM 320).', 0
t_5b		db	'N OF 16+4, THEN 96+4 AT X=-48 (48 DOTS SEEN).', 1
		db	'RULE: HIDDEN DOTS COST TOO. 96X96 SHOWN TO N=10,', 10
		db	'LOST AT 11 (SUM 320).', 10
		db	'IF HIDDEN DOTS WERE FREE (52): LOST AT N=13.', 10
		db	'NO OVERLAP. SMALL SPRITES ALL SHOWN.', 10
		db	'THE LEFT HALF OF THE PICTURE IS OUTSIDE.', 0
t_5c		db	'N OF 16+4, THEN 96+4 AT X=272 (48 DOTS SEEN).', 1
		db	'RULE: HIDDEN DOTS COST TOO. 96X96 SHOWN TO N=10,', 10
		db	'LOST AT 11 (SUM 320).', 10
		db	'IF HIDDEN DOTS WERE FREE (52): LOST AT N=13.', 10
		db	'NO OVERLAP. SMALL SPRITES ALL SHOWN.', 10
		db	'THE RIGHT HALF OF THE PICTURE IS OUTSIDE.', 0
t_6		db	'3 ROWS OF 10 (16X16, 16+4), THEN 96+4: SUM 300.', 1
		db	'RULE: ALL SHOWN ALWAYS, THE 96X96 BEHIND THE SMALL', 10
		db	'ONES. X -48 TO 272 AND BACK, SET BY SPRON IN VRTC.', 10
		db	'LOOK FOR: LINES OF THE 96X96 MISSING WHERE THE 10', 10
		db	'ARE, A STEP IN ITS EDGE OR DIAGONAL (TEARING),', 10
		db	'FLICKER, RED IN A SMALL PLACE (NOT SHOWN).', 10
		db	'LATE = FRAMES WITHOUT A MOVE.', 0

s_labels	db	' N SUM', 0
s_o		db	' O', 0
s_x		db	' X', 0
s_digit		db	'0', 0
s_va		db	'PC-88VA', 0
s_va2		db	'PC-88VA2/VA3', 0
s_va91		db	'PC-88VA + VA-91 BOARD', 0
s_unknown	db	'MACHINE NOT KNOWN', 0
s_word		db	'  F000:FFFE = ', 0
s_st		db	'TSP STATUS ', 0
s_all		db	' ALL ', 0
s_sprov		db	'  SPROV ', 0
s_none		db	'NO ANSWER', 0
s_missed	db	'NOT READ  LATE ', 0
m_24khz		db	'TSPWIDE: set the machine to a 15 kHz display.', 13, 10, '$'
m_memory	db	'TSPWIDE: not enough memory.', 13, 10, '$'
m_mode		db	'TSPWIDE: the graphics BIOS refused the mode.', 13, 10, '$'
m_end		db	13, 10, 'TSPWIDE: end. Type TSPWIDE to start again.', 13, 10, '$'

sync224		db	0c1h,57h,1ch,0,9fh,0,10h,0fh,25h,0,0e0h,0,2,4
sync200		db	0c1h,57h,1ch,0,9fh,0,10h,0fh,25h,0,0c8h,0,0fh,8	; the BIOS's

		align	2
ports_port	dw	106h, 0a9b8h		; text, G1, sprites, G0
		dw	108h, 0, 124h, 0, 126h, 1, 10ch, 1c0h
		dw	110h, 0a000h		; TSP colours 1-10 the sprite class
		dw	12eh, 1			; opaque but 0
		dw	10eh, 0, 10ah, 38h
		dw	130h, 0, 132h, 639, 134h, 0, 136h, 223	; the graphics window
		dw	200h, 0, 202h, 0, 204h, 512, 206h, 255, 208h, 0, 20ah, 0, 20ch, 0
		dw	20eh, 0, 210h, 0, 212h, 224, 216h, 0
		dw	220h, 0, 222h, 2, 224h, 384, 228h, 0, 22ch, 0, 22eh, 0, 230h, 2
		dw	232h, 224, 236h, 0
		dw	0
; The values MS-DOS starts with (read in vaeg, VA and VA2 the same).
ports_dos	dw	10ah, 0, 10ch, 180h, 110h, 7f8fh
		dw	130h, 0, 132h, 639, 134h, 0, 136h, 199
		dw	224h, 0, 22eh, 0, 230h, 0, 232h, 0
		dw	0
palette_dos	dw	0000h, 001fh, 03e0h, 03ffh, 0fc00h, 0fc1fh, 0ffe0h, 0ffffh
		dw	7defh, 0015h, 02a0h, 02b5h, 0ac00h, 0ac15h, 0aea0h, 0aeb5h

; G at bits 15-10, R 9-5, B 4-0; here from 4 bits each.
%define RGB(g,r,b) ((g) << 12) | (((g) != 0) * 0c00h) | ((r) << 6) | (((r) != 0) * 20h) | ((b) << 1) | ((b) != 0)
palette		dw	0, RGB(0,0,9), RGB(5,0,12), RGB(9,6,12), RGB(15,15,15), RGB(15,15,0)
		dw	RGB(10,0,0), RGB(15,9,9), RGB(10,0,14), RGB(15,12,15), RGB(6,12,0)
		dw	0, 0, 0, 0, 0
		dw	0, RGB(15,15,15), RGB(15,4,4), RGB(5,15,5), RGB(10,10,10), RGB(15,15,0), RGB(0,14,0)
		dw	0, 0, 0, 0, 0, 0, 0, 0, 0

; 5x7 glyphs, codes 32-95 (from vaeg demos/tsp-sprites, same author).
FONT:
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	;
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; !
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; "
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; #
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; $
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; %
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; &
		db	04h, 04h, 00h, 00h, 00h, 00h, 00h	; '
		db	02h, 04h, 08h, 08h, 08h, 04h, 02h	; (
		db	08h, 04h, 02h, 02h, 02h, 04h, 08h	; )
		db	00h, 15h, 0eh, 1fh, 0eh, 15h, 00h	; *
		db	00h, 04h, 04h, 1fh, 04h, 04h, 00h	; +
		db	00h, 00h, 00h, 00h, 0ch, 04h, 08h	; ,
		db	00h, 00h, 00h, 1fh, 00h, 00h, 00h	; -
		db	00h, 00h, 00h, 00h, 00h, 0ch, 0ch	; .
		db	00h, 01h, 02h, 04h, 08h, 10h, 00h	; /
		db	0eh, 11h, 13h, 15h, 19h, 11h, 0eh	; 0
		db	04h, 0ch, 04h, 04h, 04h, 04h, 0eh	; 1
		db	0eh, 11h, 01h, 02h, 04h, 08h, 1fh	; 2
		db	1fh, 02h, 04h, 02h, 01h, 11h, 0eh	; 3
		db	02h, 06h, 0ah, 12h, 1fh, 02h, 02h	; 4
		db	1fh, 10h, 1eh, 01h, 01h, 11h, 0eh	; 5
		db	06h, 08h, 10h, 1eh, 11h, 11h, 0eh	; 6
		db	1fh, 01h, 02h, 04h, 08h, 08h, 08h	; 7
		db	0eh, 11h, 11h, 0eh, 11h, 11h, 0eh	; 8
		db	0eh, 11h, 11h, 0fh, 01h, 02h, 0ch	; 9
		db	00h, 0ch, 0ch, 00h, 0ch, 0ch, 00h	; :
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; ;
		db	02h, 04h, 08h, 10h, 08h, 04h, 02h	; <
		db	00h, 00h, 1fh, 00h, 1fh, 00h, 00h	; =
		db	08h, 04h, 02h, 01h, 02h, 04h, 08h	; >
		db	0eh, 11h, 01h, 06h, 04h, 00h, 04h	; ?
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; @
		db	0eh, 11h, 11h, 1fh, 11h, 11h, 11h	; A
		db	1eh, 11h, 11h, 1eh, 11h, 11h, 1eh	; B
		db	0eh, 11h, 10h, 10h, 10h, 11h, 0eh	; C
		db	1ch, 12h, 11h, 11h, 11h, 12h, 1ch	; D
		db	1fh, 10h, 10h, 1eh, 10h, 10h, 1fh	; E
		db	1fh, 10h, 10h, 1eh, 10h, 10h, 10h	; F
		db	0eh, 11h, 10h, 17h, 11h, 11h, 0fh	; G
		db	11h, 11h, 11h, 1fh, 11h, 11h, 11h	; H
		db	0eh, 04h, 04h, 04h, 04h, 04h, 0eh	; I
		db	07h, 02h, 02h, 02h, 02h, 12h, 0ch	; J
		db	11h, 12h, 14h, 18h, 14h, 12h, 11h	; K
		db	10h, 10h, 10h, 10h, 10h, 10h, 1fh	; L
		db	11h, 1bh, 15h, 15h, 11h, 11h, 11h	; M
		db	11h, 11h, 19h, 15h, 13h, 11h, 11h	; N
		db	0eh, 11h, 11h, 11h, 11h, 11h, 0eh	; O
		db	1eh, 11h, 11h, 1eh, 10h, 10h, 10h	; P
		db	0eh, 11h, 11h, 11h, 15h, 12h, 0dh	; Q
		db	1eh, 11h, 11h, 1eh, 14h, 12h, 11h	; R
		db	0fh, 10h, 10h, 0eh, 01h, 01h, 1eh	; S
		db	1fh, 04h, 04h, 04h, 04h, 04h, 04h	; T
		db	11h, 11h, 11h, 11h, 11h, 11h, 0eh	; U
		db	11h, 11h, 11h, 11h, 11h, 0ah, 04h	; V
		db	11h, 11h, 11h, 15h, 15h, 15h, 0ah	; W
		db	11h, 11h, 0ah, 04h, 0ah, 11h, 11h	; X
		db	11h, 11h, 0ah, 04h, 04h, 04h, 04h	; Y
		db	1fh, 01h, 02h, 04h, 08h, 10h, 1fh	; Z
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; [
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; backslash
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; ]
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; ^
		db	00h, 00h, 00h, 00h, 00h, 00h, 00h	; _

		align	2
model		dw	0
model_str	dw	0
page		dw	0
save_seg	dw	0
old_mode	dw	0
old_bpp		dw	0
old_vrtc	dw	0, 0
tick		dw	0
missed		dw	0
last		dw	0
step		dw	1
keys		db	0
old_map		db	0
old_mask	db	0
shown		db	TABLES
pend		db	0
moving		db	0
backs		db	0
st_now		db	0
st_all		db	0
sp_now		db	0
sp_all		db	0
sp_ok		db	0
t_pen		db	0
i_c1		db	0
i_c2		db	0
		align	2

		section	.bss
		alignb	2
list		resb	32 * L_SIZE
desc		resb	256
slot		resw	1
a_x		resw	1			; add_spr's: the order of a slot
a_y		resw	1
a_w		resw	1
a_h		resw	1
a_img		resw	1
a_ow		resw	1
i_w		resw	1
i_ow		resw	1
i_base		resw	1
lab_x		resw	1
lab_n		resw	1
lab_i		resw	1
l_n		resw	1
s_x0		resw	1
s_n		resw	1
s_w		resw	1
s_ow		resw	1
s_img		resw	1
s_isz		resw	1
s_wrap		resw	1
s_k		resw	1
numbuf		resb	8
