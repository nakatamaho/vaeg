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
; SPRDEMO.COM (M178): moving characters and letters drawn four ways on a
; PC-88VA, VA2 or VA3 (and vaeg), as a demo and a benchmark (README.md).
; Synthetic images only (gen_data.py). MS-DOS 4.0.
;
; Ways (M): TSP  the TSP's hardware sprites (at most 31);
;           CPU  compiled sprites drawn by the CPU (SPRn.DAT);
;           SGP  one SGP list a frame (BITBLT, sources in main RAM);
;           MIX  the SGP draws half the objects while the CPU draws the
;                other half;
;           HYB  the first 31 as TSP sprites, the rest by the CPU (16
;                colours only: the TSP's sprites take the palette).
; Screens (V): 320x200 and 320x224, 16, 256 and 65536 colours (G0, one
; plane). Sizes (Z): 8, 16, 32, 64. D: double buffer (two pages, the drawn
; one shown at the next VRTC) or one page. P: the motion. T: the moving
; text. G: a shooter-like frame (a 10x4 formation of 16x16 objects and 8
; more moving). UP/DOWN: one object more or less (SHIFT: ten). ESC: back
; to MS-DOS.
;
; A frame starts at a VRTC. Lines 0 to TOP - 1 show the settings, the
; frames a second and the frame budget: the CPU clocks a frame took (from
; an idle loop calibrated on an empty frame) against the clocks between
; two VRTCs.

		cpu	186
		org	100h

		jmp	start
%include "data.inc"	; PAL4/8/16, FONT, N_IMG, IMG_OFS, IMG_SIZE, TEXT_IMG,
			; SINTAB, IMAGES

DAT_PARA	equ	1000h		; SPRn.DAT at CS + 1000h,
DAT_PARAS	equ	2000h		; 128 KB of room
SRC_PARA	equ	3000h		; the SGP's sources (and 8 KB of zeros)
ZERO_OFS	equ	0e000h
LIST_PARA	equ	4000h		; the SGP lists, 64 KB a page
MEM_PARAS	equ	6000h
WORK		equ	0fe00h		; the SGP's work area (this segment)
NMAX		equ	500		; objects at most
NOBJ		equ	NMAX + TEXT_LEN	; with the letters
TOP		equ	20		; lines 0-19: the two status lines
TSP_MAX		equ	31		; sprite 31: the BIOS's cursor
TV_IMG		equ	1000h		; TVRAM: the TSP's images,
TV_TABLE	equ	7e00h		; the descriptors
WHITE		equ	2		; colour indices (gen_data.py)
YELLOW		equ	9
ORANGE		equ	10
N_METHODS	equ	5
M_TSP		equ	0
M_HYB		equ	4
N_MOTIONS	equ	7
M_FORMATION	equ	5
M_MIXED		equ	6

; ---------------------------------------------------------------------------
start:		cld
		mov	sp,0fffeh
		mov	ax,cs
		add	ax,MEM_PARAS
		cmp	[0002h],ax
		jae	.room
		mov	dx,s_memory
		call	dos_print
		mov	ax,4c01h
		int	21h
.room:		push	es			; the machine: F000:FFFE
		mov	ax,0f000h
		mov	es,ax
		mov	ax,[es:0fffeh]
		pop	es
		mov	si,s_va
		cmp	ax,0ffffh
		je	.machine
		mov	si,s_va2
		cmp	ax,0fffeh
		je	.machine
		mov	si,s_va91
		cmp	ax,0fffdh
		je	.machine
		mov	si,s_unknown
.machine:	mov	[machine],si
		mov	dx,01cbh		; port 1CBh bit 3: 24.8 kHz
		in	al,dx
		and	al,08h
		mov	[khz24],al
		mov	ax,cs
		mov	dx,ax
		shl	ax,4
		shr	dx,12
		mov	[cs_lo],ax
		mov	[cs_hi],dx
		mov	ax,cs
		add	ax,LIST_PARA
		mov	[list_seg],ax
		mov	dx,ax
		shl	ax,4
		shr	dx,12
		mov	[list_lo],ax
		mov	[list_hi],dx
		mov	dx,s_help		; the keys, then a key to start
		call	dos_print
		mov	ah,07h
		int	21h
		cmp	al,1bh
		jne	.go
		mov	ax,4c00h
		int	21h
.go:		mov	ax,1702h		; the text screen erased (Erascn)
		int	83h
		push	cs
		pop	ds
		push	cs
		pop	es
		call	save_video
		mov	byte [depth_i],0
		mov	byte [res_i],1
		cmp	byte [khz24],0
		je	.res
		mov	byte [res_i],0		; 224 lines need 15 kHz
.res:		mov	byte [method],1		; CPU
		mov	byte [size_i],1		; 16x16
		mov	byte [dbl],1
		mov	byte [text_on],1
		mov	word [n_obj],32
		mov	byte [loaded],0ffh	; no SPRn.DAT yet
		call	setup
		jc	quit_fail
		jmp	main_loop

quit_fail:	call	vrtc_off
		call	tsp_off
		call	restore_video
		mov	dx,[fail_msg]
		call	dos_print
		mov	ax,4c02h
		int	21h

quit:		call	vrtc_off
		call	tsp_off
		call	restore_video
		mov	ax,1702h		; the text screen again (Erascn)
		int	83h
		push	cs
		pop	ds
		mov	ax,0c00h		; the keys typed meanwhile dropped
		int	21h
		mov	dx,s_bye
		call	dos_print
		mov	ax,4c00h
		int	21h

dos_print:	mov	ah,09h
		int	21h
		ret

; ---------------------------------------------------------------------------
; The screen, depth, way and size set up: the mode, SPRn.DAT and the SGP's
; sources for the depth, the pages, the TSP, the objects, the idle loop
; calibrated, the status. CF: SPRn.DAT not read.
setup:		call	vrtc_off		; DOS reads need the other IRQs
		call	select_mode
		call	tsp_off
		call	set_mode
		mov	al,[depth_i]
		cmp	al,[loaded]
		je	.loaded
		call	load_dat
		jc	.r
		call	sgp_sources
		mov	al,[depth_i]
		mov	[loaded],al
.loaded:	call	vrtc_on
		mov	ax,[pitch]		; a page: pitch * height bytes
		mul	word [height]
		mov	cx,4
.para:		shr	dx,1
		rcr	ax,1
		loop	.para
		mov	[page_para],ax
		mov	byte [can_dbl],1	; two pages must fit 256 KB
		cmp	ax,2000h
		jbe	.fits
		mov	byte [can_dbl],0
.fits:		mov	al,[dbl]
		and	al,[can_dbl]
		cmp	byte [method],M_TSP	; the TSP alone: no pages of ours
		jne	.pages
		xor	al,al
.pages:		mov	[two],al
		xor	ax,ax
		mov	[shown],al
		mov	[rec_n],ax
		mov	[rec_n + 2],ax
		mov	byte [drawn_p],0
		cmp	byte [two],0
		je	.one
		mov	byte [drawn_p],1
.one:		xor	ax,ax			; page 0 shown
		call	show_page
		cmp	byte [method],M_TSP
		je	.tsp
		cmp	byte [method],M_HYB
		jne	.objects
.tsp:		call	tsp_on
.objects:	call	init_objects
		call	calibrate
		call	stats_reset
		call	status
		clc
.r:		ret

; ---------------------------------------------------------------------------
; The loop: a frame a VRTC (or more when it takes longer).
main_loop:	mov	ax,[ticks]		; wait for a VRTC
.w:		cmp	ax,[ticks]
		je	.w
		mov	ax,[ticks]
		mov	[t_start],ax
		cmp	byte [two],0		; the page drawn last frame shown
		je	.draw
		xor	ax,ax
		mov	al,[drawn_p]
		mov	[shown],al
		call	show_page
		xor	byte [drawn_p],1
.draw:		mov	al,[method]
		or	al,al
		jnz	.pages
		call	tsp_frame
		jmp	.drawn
.pages:		cmp	al,1
		jne	.sgp
		call	cpu_frame
		jmp	.drawn
.sgp:		cmp	al,2
		jne	.mix
		call	sgp_frame
		jmp	.drawn
.mix:		cmp	al,3
		jne	.hyb
		call	mix_frame
		jmp	.drawn
.hyb:		call	hyb_frame
.drawn:		call	move_objects
		inc	word [t]
		call	keys
		jc	quit
		cmp	byte [changed],0
		je	.idle
		mov	byte [changed],0
		cmp	byte [resetup],0
		je	.status
		mov	byte [resetup],0
		call	setup
		jc	quit_fail
		jmp	main_loop
.status:	call	status
		mov	byte [skip_stat],1
.idle:		mov	ax,[ticks]		; idle until the next VRTC: the
		mov	bx,ax			; VRTCs this frame took and the
		sub	bx,[t_start]		; loop's count of the last one
		xor	cx,cx
.count:		inc	cx
		cmp	ax,[ticks]
		je	.count
		call	account
		jmp	main_loop

; ---------------------------------------------------------------------------
; Statistics. BX VRTCs passed during the frame's work, CX the idle count
; until the next VRTC. Every second (vrtc_hz VRTCs) the status shows the
; frames a second and the mean budget.
stats_reset:	xor	ax,ax
		mov	[st_frames],ax
		mov	[st_vrtcs],ax
		mov	[st_units],ax
		mov	[st_units + 2],ax
		mov	[st_counted],ax
		mov	byte [skip_stat],0
		ret

account:	inc	word [st_frames]
		inc	bx			; VRTCs the frame lasted
		add	[st_vrtcs],bx
		cmp	byte [skip_stat],0
		jne	.skip
		mov	ax,[idle_max]		; busy = VRTCs * idle_max - idle
		mul	bx
		sub	ax,cx
		sbb	dx,0
		jnc	.pos
		xor	ax,ax
		xor	dx,dx
.pos:		add	[st_units],ax
		adc	[st_units + 2],dx
		inc	word [st_counted]
.skip:		mov	byte [skip_stat],0
		mov	ax,[st_vrtcs]
		cmp	ax,[vrtc_hz]
		jb	.r
		call	stats_show
		call	stats_reset
		mov	byte [skip_stat],1	; the status drawn: not counted
.r:		ret

; fps10 = frames * vrtc_hz10 / vrtcs; units = st_units / counted;
; budget % = units * 100 / idle_max; clocks = units * clk16 / idle_max * 16.
stats_show:	mov	ax,[st_frames]
		mul	word [vrtc_hz10]
		div	word [st_vrtcs]
		mov	[fps10],ax
		mov	cx,[st_counted]
		jcxz	.none
		mov	ax,[st_units]
		mov	dx,[st_units + 2]
		cmp	dx,cx			; the quotient must fit 16 bits
		jb	.div
		mov	ax,0ffffh
		jmp	.units
.div:		div	cx
.units:		mov	[units],ax
		mul	word [hundred]
		div	word [idle_max]
		mov	[budget],ax
		mov	ax,[units]
		mul	word [clk16]
		cmp	dx,[idle_max]
		jb	.cl
		mov	ax,0ffffh
		jmp	.cls
.cl:		div	word [idle_max]
.cls:		mov	[clocks16],ax
		jmp	status
.none:		mov	word [budget],0
		mov	word [clocks16],0
		jmp	status

; The idle loop's count over an empty VRTC period (the most of four).
calibrate:	mov	word [idle_max],1
		mov	bp,4
.again:		mov	ax,[ticks]
.w:		cmp	ax,[ticks]
		je	.w
		mov	ax,[ticks]
		xor	cx,cx
.count:		inc	cx
		cmp	ax,[ticks]
		je	.count
		cmp	cx,[idle_max]
		jbe	.n
		mov	[idle_max],cx
.n:		dec	bp
		jnz	.again
		ret

; ---------------------------------------------------------------------------
; Keys (the key matrix, active low), once a frame. CF: ESC. Sets
; [changed] (and [resetup] when the screen, way, size or double buffer
; changed). UP/DOWN repeat while held.
REPEAT_FIRST	equ	20
REPEAT_NEXT	equ	3
keys:		call	scan_keys		; AX: keys held (K_*)
		mov	bx,[k_held]
		mov	[k_held],ax
		cmp	ax,bx
		jne	.change
		inc	word [k_count]
		jmp	.edges
.change:	mov	word [k_count],0
.edges:		not	bx
		and	bx,ax			; BX: newly pressed
		test	ax,K_ESC
		jz	.updown
		stc
		ret
.updown:	mov	dx,ax			; arrows held: repeat
		and	dx,K_UP | K_DOWN
		jz	.u
		cmp	word [k_count],REPEAT_FIRST
		jb	.u
		push	ax
		mov	ax,[k_count]
		sub	ax,REPEAT_FIRST
		xor	dx,dx
		mov	cx,REPEAT_NEXT
		div	cx
		pop	ax
		or	dx,dx
		jnz	.u
		mov	dx,ax
		and	dx,K_UP | K_DOWN
		or	bx,dx
.u:		mov	cx,1			; the step: 1, SHIFT 10
		test	ax,K_SHIFT
		jz	.step
		mov	cx,10
.step:		test	bx,K_UP
		jz	.down
		mov	ax,[n_obj]
		add	ax,cx
		cmp	ax,NMAX
		jbe	.setn
		mov	ax,NMAX
.setn:		mov	[n_obj],ax
		mov	byte [changed],1
.down:		test	bx,K_DOWN
		jz	.m
		mov	ax,[n_obj]
		sub	ax,cx
		jg	.setd
		mov	ax,1
.setd:		mov	[n_obj],ax
		mov	byte [changed],1
.m:		test	bx,K_M
		jz	.v
		inc	byte [method]		; HYB only at 16 colours
		cmp	byte [method],M_HYB
		jb	.mset
		ja	.mwrap
		cmp	byte [depth_i],0
		je	.mset
.mwrap:		mov	byte [method],0
.mset:		call	reset_later
.v:		test	bx,K_V
		jz	.z
		call	next_screen
		cmp	byte [method],M_HYB	; HYB needs 16 colours: CPU
		jne	.vset
		cmp	byte [depth_i],0
		je	.vset
		mov	byte [method],1
.vset:		call	reset_later
.z:		test	bx,K_Z
		jz	.d
		inc	byte [size_i]
		and	byte [size_i],3
		call	reset_later
.d:		test	bx,K_D
		jz	.p
		xor	byte [dbl],1
		call	reset_later
.p:		test	bx,K_P
		jz	.t
		inc	byte [motion]
		cmp	byte [motion],N_MOTIONS
		jb	.pinit
		mov	byte [motion],0
.pinit:		call	init_objects
		mov	byte [changed],1
.t:		test	bx,K_T
		jz	.g
		xor	byte [text_on],1
		mov	byte [changed],1
.g:		test	bx,K_G
		jz	.r
		mov	byte [size_i],1		; the shooter-like frame
		mov	byte [motion],M_FORMATION
		mov	word [n_obj],48
		call	reset_later
.r:		clc
		ret

reset_later:	mov	byte [changed],1
		mov	byte [resetup],1
		ret

; V: 200 lines 16, 256, 65536, then 224 lines (15 kHz only) the same.
next_screen:	inc	byte [depth_i]
		cmp	byte [depth_i],3
		jb	.r
		mov	byte [depth_i],0
		xor	byte [res_i],1
		cmp	byte [khz24],0
		je	.r
		mov	byte [res_i],0
.r:		ret

K_UP		equ	0001h
K_DOWN		equ	0002h
K_SHIFT		equ	0004h
K_ESC		equ	0008h
K_M		equ	0010h
K_V		equ	0020h
K_Z		equ	0040h
K_D		equ	0080h
K_P		equ	0100h
K_T		equ	0200h
K_G		equ	0400h
; Row and bit of each key (PC-8801 matrix: row 2 @ A-G, 3 H-O, 4 P-W,
; 5 X-Z..., 8 bit 1 up, bit 6 SHIFT; 9 bit 7 ESC; 10 bit 1 down).
key_map		db	08h, 02h	; UP
		db	0ah, 02h	; DOWN
		db	08h, 40h	; SHIFT
		db	09h, 80h	; ESC
		db	03h, 20h	; M
		db	04h, 40h	; V
		db	05h, 04h	; Z
		db	02h, 10h	; D
		db	04h, 01h	; P
		db	04h, 10h	; T
		db	02h, 80h	; G
		db	0

scan_keys:	xor	bx,bx			; AX: the keys held
		mov	si,key_map
		mov	cx,1
.k:		mov	dl,[si]
		or	dl,dl
		jz	.done
		xor	dh,dh
		in	al,dx
		test	al,[si + 1]
		jnz	.up
		or	bx,cx
.up:		shl	cx,1
		add	si,2
		jmp	.k
.done:		mov	ax,bx
		ret

; ---------------------------------------------------------------------------
; Objects: positions (dots, lines), steps and phases, from the seed; the
; letters from TEXT_IMG. After select_mode (the area).
init_objects:	call	area
		mov	word [seed],1234
		xor	bp,bp
		mov	word [scroll],320
.o:		call	random
		mul	word [area_w]
		mov	[obj_x + bp],dx
		call	random
		mul	word [area_h]
		add	dx,TOP
		mov	[obj_y + bp],dx
		mov	[obj_bx + bp],dx	; the rain's and formation's base
		call	random			; steps 1-3, either sign
		mov	al,ah
		and	ax,3
		jnz	.vx
		inc	ax
.vx:		test	dh,1
		jz	.vxs
		neg	ax
.vxs:		mov	[obj_vx + bp],ax
		call	random
		mov	al,ah
		and	ax,3
		jnz	.vy
		inc	ax
.vy:		test	dh,2
		jz	.vys
		neg	ax
.vys:		mov	[obj_vy + bp],ax
		call	random
		mov	[obj_ph + bp],ax
		add	bp,2
		cmp	bp,NMAX * 2
		jb	.o
		ret

; area_w = 320 - size + 1 (x 0..area_w-1), area_h = height - TOP - size + 1.
area:		mov	ax,321
		sub	ax,[size]
		mov	[area_w],ax
		mov	ax,[height]
		sub	ax,TOP - 1
		sub	ax,[size]
		mov	[area_h],ax
		ret

random:		mov	ax,[seed]
		mov	dx,25173
		mul	dx
		add	ax,13849
		mov	[seed],ax
		ret

; AL = angle: AX = sin * 127 (signed).
sine:		push	bx
		xor	bh,bh
		mov	bl,al
		mov	al,[SINTAB + bx]
		cbw
		pop	bx
		ret

; AX = AX (sin, signed) * CX / 128.
scale:		imul	cx
		sar	ax,7
		ret

; Every object one step, then the letters.
move_objects:	mov	cx,[n_obj]
		xor	bp,bp
.o:		push	cx
		mov	al,[motion]
		cmp	al,M_MIXED
		jne	.one
		mov	ax,bp			; mixed: object i moves as i mod 5
		shr	ax,1
		xor	dx,dx
		mov	cx,5
		div	cx
		mov	al,dl
.one:		xor	ah,ah
		mov	bx,ax
		shl	bx,1
		call	[motions + bx]
		call	clamp
		pop	cx
		add	bp,2
		loop	.o
		ret

motions		dw	m_bounce, m_wave, m_circle, m_lissajous, m_rain, m_formation

; Object BP (byte offset 2i) inside the area.
clamp:		mov	ax,[obj_x + bp]
		or	ax,ax
		jge	.x0
		xor	ax,ax
.x0:		mov	dx,[area_w]
		dec	dx
		cmp	ax,dx
		jle	.x1
		mov	ax,dx
.x1:		mov	[obj_x + bp],ax
		mov	ax,[obj_y + bp]
		cmp	ax,TOP
		jge	.y0
		mov	ax,TOP
.y0:		mov	dx,[area_h]
		add	dx,TOP - 1
		cmp	ax,dx
		jle	.y1
		mov	ax,dx
.y1:		mov	[obj_y + bp],ax
		ret

m_bounce:	mov	ax,[obj_x + bp]
		add	ax,[obj_vx + bp]
		js	.fx
		mov	dx,[area_w]
		cmp	ax,dx
		jl	.x
.fx:		neg	word [obj_vx + bp]
		add	ax,[obj_vx + bp]
		add	ax,[obj_vx + bp]
.x:		mov	[obj_x + bp],ax
		mov	ax,[obj_y + bp]
		add	ax,[obj_vy + bp]
		cmp	ax,TOP
		jl	.fy
		mov	dx,[area_h]
		add	dx,TOP
		cmp	ax,dx
		jl	.y
.fy:		neg	word [obj_vy + bp]
		add	ax,[obj_vy + bp]
		add	ax,[obj_vy + bp]
.y:		mov	[obj_y + bp],ax
		ret

; Left at 1-3 dots a frame, wrapping; y on a sine of x.
m_wave:		mov	ax,[obj_vx + bp]
		or	ax,ax
		jns	.abs
		neg	ax
.abs:		mov	dx,[obj_x + bp]
		sub	dx,ax
		jns	.x
		add	dx,[area_w]
.x:		mov	[obj_x + bp],dx
		mov	al,dl
		add	al,[obj_ph + bp]
		call	sine
		mov	cx,[area_h]
		shr	cx,1
		call	scale
		add	ax,[area_h]
		sar	ax,1
		add	ax,TOP
		mov	[obj_y + bp],ax
		ret

; Around the middle; radius by i mod 8, speed by the step.
m_circle:	mov	ax,bp
		shr	ax,1
		and	ax,7
		add	ax,8			; 8-15 sixteenths of the half size
		mov	[rad],ax
		mov	al,[t]
		mul	byte [obj_vx + bp]	; the angle: t * step + phase
		add	al,[obj_ph + bp]
		mov	[ang],al
		add	al,64			; cos
		call	sine
		push	ax
		mov	ax,[area_w]
		shr	ax,1
		mul	word [rad]
		shr	ax,4
		mov	cx,ax
		pop	ax
		call	scale
		mov	dx,[area_w]
		shr	dx,1
		add	ax,dx
		mov	[obj_x + bp],ax
		mov	al,[ang]
		call	sine
		push	ax
		mov	ax,[area_h]
		shr	ax,1
		mul	word [rad]
		shr	ax,4
		mov	cx,ax
		pop	ax
		call	scale
		mov	dx,[area_h]
		shr	dx,1
		add	ax,dx
		add	ax,TOP
		mov	[obj_y + bp],ax
		ret

m_lissajous:	mov	al,[t]
		shl	al,1
		add	al,[obj_ph + bp]
		call	sine
		mov	cx,[area_w]
		shr	cx,1
		call	scale
		mov	dx,[area_w]
		shr	dx,1
		add	ax,dx
		mov	[obj_x + bp],ax
		mov	al,[t]
		mov	ah,3
		mul	ah
		add	al,[obj_ph + bp + 1]
		call	sine
		mov	cx,[area_h]
		shr	cx,1
		call	scale
		mov	dx,[area_h]
		shr	dx,1
		add	ax,dx
		add	ax,TOP
		mov	[obj_y + bp],ax
		ret

; Down at 1-3 lines a frame, back to the top; a small sway.
m_rain:		mov	ax,[obj_vy + bp]
		or	ax,ax
		jns	.abs
		neg	ax
.abs:		add	ax,[obj_bx + bp]
		mov	dx,[area_h]
		add	dx,TOP
		cmp	ax,dx
		jl	.y
		mov	ax,TOP
.y:		mov	[obj_bx + bp],ax
		mov	[obj_y + bp],ax
		mov	al,[t]
		shl	al,2
		add	al,[obj_ph + bp]
		call	sine
		sar	ax,4			; +-8 dots
		mov	dx,[obj_ph + bp]	; the column from the phase
		mov	cx,ax
		mov	ax,dx
		xor	dx,dx
		div	word [area_w]
		add	dx,cx
		mov	[obj_x + bp],dx
		ret

; Objects 0-39: a 10x4 formation swaying; the others dive on loops.
m_formation:	cmp	bp,40 * 2
		jae	.dive
		mov	ax,bp
		shr	ax,1
		xor	dx,dx
		mov	cx,10
		div	cx			; AX row, DX column
		push	ax
		mov	ax,[size]		; columns: size * 3 / 2 apart
		mov	cx,ax
		shr	cx,1
		add	cx,ax
		mov	ax,dx
		mul	cx
		push	ax
		mov	al,[t]
		call	sine
		mov	cx,24
		call	scale
		pop	dx
		add	ax,dx
		add	ax,40
		mov	[obj_x + bp],ax
		pop	ax
		mov	cx,[size]
		add	cx,4
		mul	cx
		add	ax,TOP + 8
		mov	[obj_y + bp],ax
		ret
.dive:		jmp	m_lissajous

; The letters: TEXT_LEN of them 18 dots apart, scrolling left on a sine.
; Letter j's x in let_x (-1: not shown) and y in let_y.
move_text:	sub	word [scroll],2
		mov	ax,[scroll]
		add	ax,TEXT_LEN * 18
		jg	.ok
		mov	word [scroll],320
.ok:		xor	bx,bx
.l:		mov	ax,bx
		mov	cx,18
		mul	cx
		add	ax,[scroll]
		mov	dx,-1
		cmp	ax,0
		jl	.x
		cmp	ax,320 - 16
		jg	.x
		mov	dx,ax
.x:		shl	bx,1
		mov	[let_x + bx],dx
		shr	bx,1
		mov	al,[t]
		shl	al,2
		mov	ah,bl
		shl	ah,4
		add	al,ah
		call	sine
		mov	cx,[height]
		sub	cx,TOP + 16
		shr	cx,2
		call	scale
		mov	dx,[height]
		sub	dx,TOP + 16
		shr	dx,1
		add	ax,dx
		add	ax,TOP
		shl	bx,1
		mov	[let_y + bx],ax
		shr	bx,1
		inc	bx
		cmp	bx,TEXT_LEN
		jb	.l
		ret

; ---------------------------------------------------------------------------
; The frame's draw list: obj_n entries of image, x, y (draw_img, draw_x,
; draw_y), the letters first (when shown), then the objects.
make_list:	xor	di,di
		cmp	byte [text_on],0
		je	.objects
		call	move_text
		xor	bx,bx
.l:		mov	al,[TEXT_IMG + bx]
		cmp	al,0ffh
		je	.next
		shl	bx,1
		mov	dx,[let_x + bx]
		cmp	dx,-1
		je	.skip
		mov	[draw_x + di],dx
		mov	dx,[let_y + bx]
		mov	[draw_y + di],dx
		shr	bx,1
		xor	ah,ah
		mov	[draw_img + di],ax
		add	di,2
		jmp	.next
.skip:		shr	bx,1
.next:		inc	bx
		cmp	bx,TEXT_LEN
		jb	.l
.objects:	mov	cx,[n_obj]
		xor	bp,bp
		mov	al,[size_i]
		shl	al,2
		mov	[img_base],al
.o:		mov	ax,[obj_x + bp]
		mov	[draw_x + di],ax
		mov	ax,[obj_y + bp]
		mov	[draw_y + di],ax
		mov	ax,bp
		shr	ax,1
		and	ax,3
		add	al,[img_base]
		mov	[draw_img + di],ax
		add	di,2
		add	bp,2
		loop	.o
		shr	di,1
		mov	[obj_n],di
		ret

; ---------------------------------------------------------------------------
; CPU: the drawn page's last rectangles erased, the list drawn, recorded.
cpu_frame:	call	make_list
		call	page_base
		call	cpu_erase
		mov	bx,0
		mov	cx,[obj_n]
		call	cpu_draw_range
		jmp	record

; [pp] = the drawn page's paragraph from A000h.
page_base:	xor	ax,ax
		mov	al,[drawn_p]
		mul	word [page_para]
		mov	[pp],ax
		mov	ax,[pp]
		mov	cx,16
		mul	cx
		mov	[page_lo],ax
		mov	[page_hi],dx
		ret

; Image AX (0..N_IMG-1) at dot CX, line DX on page [pp]: DS:DI = the
; place and BX the entry (image * 2 + parity) * 2. Keeps CX.
place:		push	cx
		mov	bx,ax
		shl	bx,1			; image * 2
		mov	ax,dx
		mul	word [pitch]
		mov	si,cx
		cmp	byte [code],1
		jne	.x8
		test	cl,1
		jz	.even
		inc	bx			; parity 1
.even:		shr	si,1
		jmp	.addr
.x8:		cmp	byte [code],2
		je	.addr
		shl	si,1
.addr:		add	ax,si
		adc	dx,0
		mov	di,ax
		and	di,0fh
		shr	ax,4
		shl	dx,12
		or	ax,dx
		add	ax,0a000h
		add	ax,[pp]
		shl	bx,1
		pop	cx
		ret

; Draw list entries BX..BX+CX-1 with the compiled routines.
cpu_draw_range:	jcxz	.r
		shl	bx,1
.e:		push	cx
		push	bx
		mov	ax,[draw_img + bx]
		mov	cx,[draw_x + bx]
		mov	dx,[draw_y + bx]
		call	place			; AX segment, DI, BX entry
		push	ds
		mov	si,[code_segs + bx]
		mov	[far_seg],si
		mov	ds,ax
		call	far [cs:far_ofs]
		pop	ds
		pop	bx
		pop	cx
		add	bx,2
		loop	.e
.r:		ret

; The drawn page's records erased (rectangles of zeros).
cpu_erase:	xor	bx,bx
		mov	bl,[drawn_p]
		shl	bx,1
		mov	cx,[rec_n + bx]
		jcxz	.r
		mov	si,[rec_base + bx]
.e:		push	cx
		push	si
		mov	ax,[si + 4]		; the image
		mov	cx,[si]
		mov	dx,[si + 2]
		push	ax
		call	place
		mov	es,ax
		pop	bx
		shl	bx,1
		mov	dx,[IMG_SIZE + bx]	; lines
		mov	bx,dx			; bytes a line
		cmp	byte [code],1
		jne	.w8
		shr	bx,1
		test	cl,1
		jz	.w
		inc	bx
		jmp	.w
.w8:		cmp	byte [code],2
		je	.w
		shl	bx,1
.w:		mov	bp,[pitch]
		sub	bp,bx
		xor	ax,ax
.line:		mov	cx,bx
		shr	cx,1
		rep	stosw
		jnc	.even
		stosb
.even:		add	di,bp
		dec	dx
		jnz	.line
		pop	si
		pop	cx
		add	si,6
		loop	.e
		push	cs
		pop	es
.r:		ret

; The drawn page's records: this frame's list (record_range: entries
; SI..SI+CX-1).
record:		xor	si,si
		mov	cx,[obj_n]
record_range:	xor	bx,bx
		mov	bl,[drawn_p]
		shl	bx,1
		mov	[rec_n + bx],cx
		mov	di,[rec_base + bx]
		shl	si,1
		jcxz	.r
.e:		mov	ax,[draw_x + si]
		stosw
		mov	ax,[draw_y + si]
		stosw
		mov	ax,[draw_img + si]
		stosw
		add	si,2
		loop	.e
.r:		ret

; ---------------------------------------------------------------------------
; SGP: one list (the records erased, the list drawn), waited for.
sgp_frame:	call	make_list
		call	page_base
		call	sgp_list_start
		call	sgp_erase_recs
		xor	bx,bx
		mov	cx,[obj_n]
		call	sgp_draw_range
		call	sgp_list_go
		call	record
		jmp	sgp_wait

; MIX: the CPU erases, the SGP draws the first half while the CPU draws
; the second.
mix_frame:	call	make_list
		call	page_base
		call	cpu_erase
		call	sgp_list_start
		xor	bx,bx
		mov	cx,[obj_n]
		shr	cx,1
		push	cx
		call	sgp_draw_range
		call	sgp_list_go
		pop	bx
		mov	cx,[obj_n]
		sub	cx,bx
		call	cpu_draw_range
		call	record
		jmp	sgp_wait

; The drawn page's list at ES:0 (list_seg + page * 1000h): SET_WORK.
sgp_list_start:	mov	ax,[list_seg]
		mov	bh,[drawn_p]
		shl	bh,4
		xor	bl,bl
		add	ax,bx
		mov	es,ax
		xor	di,di
		mov	ax,3			; SET_WORK
		stosw
		mov	ax,WORK
		xor	dx,dx
		add	ax,[cs_lo]
		adc	dx,[cs_hi]
		stosw
		mov	ax,dx
		stosw
		ret

; END, then the list started.
sgp_list_go:	mov	ax,1
		stosw
		push	cs
		pop	es
		xor	ax,ax			; physical: list + page * 10000h
		mov	dl,[drawn_p]
		xor	dh,dh
		add	ax,[list_lo]
		adc	dx,[list_hi]
		push	ax
		push	dx
		mov	dx,0580h
		mov	al,10h
		out	dx,al
		pop	dx
		pop	ax
		push	dx
		mov	dx,0500h
		out	dx,ax
		pop	ax
		mov	dx,0502h
		out	dx,ax
		mov	dx,0504h
		xor	al,al
		out	dx,al
		mov	dx,0506h
		mov	al,1
		out	dx,al
		ret

sgp_wait:	mov	dx,0506h
		mov	bx,64
.outer:		mov	cx,0ffffh
.poll:		in	al,dx
		test	al,1
		jz	.ready
		loop	.poll
		dec	bx
		jnz	.outer
		mov	dx,0504h
		mov	al,2
		out	dx,al
.ready:		ret

; The drawn page's records as BITBLTs from the zeros.
sgp_erase_recs:	xor	bx,bx
		mov	bl,[drawn_p]
		shl	bx,1
		mov	cx,[rec_n + bx]
		jcxz	.r
		mov	si,[rec_base + bx]
		mov	byte [erasing],1
.e:		push	cx
		push	si
		mov	cx,[si]
		mov	dx,[si + 2]
		mov	ax,[si + 4]
		call	sgp_item
		pop	si
		pop	cx
		add	si,6
		loop	.e
		mov	byte [erasing],0
.r:		ret

; List entries BX..BX+CX-1 as BITBLTs.
sgp_draw_range:	jcxz	.r
		shl	bx,1
.e:		push	cx
		push	bx
		mov	ax,[draw_img + bx]
		mov	cx,[draw_x + bx]
		mov	dx,[draw_y + bx]
		call	sgp_item
		pop	bx
		pop	cx
		add	bx,2
		loop	.e
.r:		ret

; Image AX at dot CX, line DX: SET_SOURCE, SET_DEST, BITBLT at ES:DI
; (0105h, source 0 transparent; [erasing]: 0005h from the zeros).
sgp_item:	mov	[sx],cx
		mov	[sy],dx
		mov	bx,ax
		shl	bx,1
		mov	si,[IMG_SIZE + bx]
		mov	ax,4			; SET_SOURCE
		stosw
		xor	ax,ax
		mov	al,[code]
		stosw
		mov	ax,si
		stosw
		stosw
		xor	cx,cx			; its pitch: size * bpp / 8
		mov	cl,[bpp]
		mul	cx
		shr	ax,3
		stosw
		cmp	byte [erasing],0
		je	.image
		mov	ax,[zero_lo]
		mov	dx,[zero_hi]
		jmp	.src
.image:		mov	ax,[IMG_OFS + bx]
		xor	dx,dx
		mov	cl,[shift]
		or	cl,cl
		jz	.sh0
.sh:		shl	ax,1
		rcl	dx,1
		dec	cl
		jnz	.sh
.sh0:		add	ax,[src_lo]
		adc	dx,[src_hi]
.src:		stosw
		mov	ax,dx
		stosw
		mov	cx,[sx]
		mov	dx,[sy]
		mov	ax,5			; SET_DEST
		stosw
		mov	al,cl			; the start dot in its word
		mov	ah,1
		push	cx
		mov	cl,[dshift]
		shl	ah,cl
		pop	cx
		dec	ah
		and	al,ah
		shl	al,4
		or	al,[code]
		xor	ah,ah
		stosw
		mov	ax,si
		stosw
		stosw
		mov	ax,[pitch]
		stosw
		mov	ax,dx			; y * pitch + (x >> dshift) * 2
		mul	word [pitch]
		push	cx
		mov	bx,cx
		mov	cl,[dshift]
		shr	bx,cl
		shl	bx,1
		pop	cx
		add	ax,bx
		adc	dx,0
		add	ax,[page_lo]
		adc	dx,[page_hi]
		add	dx,20h			; SGP 200000h: GVRAM
		stosw
		mov	ax,dx
		stosw
		mov	ax,7			; BITBLT
		stosw
		mov	ax,0105h
		cmp	byte [erasing],0
		je	.op
		mov	ax,0005h
.op:		stosw
		ret

; ---------------------------------------------------------------------------
; The SGP's sources: IMAGES at this depth at CS + SRC_PARA, the zeros at
; ZERO_OFS.
sgp_sources:	mov	ax,cs
		add	ax,SRC_PARA
		mov	[src_seg],ax
		mov	dx,ax
		shl	ax,4
		shr	dx,12
		mov	[src_lo],ax
		mov	[src_hi],dx
		push	es
		mov	es,[src_seg]
		mov	si,IMAGES
		xor	di,di
		mov	cx,IMG_BYTES
		cmp	byte [code],1
		jne	.wide
		rep	movsb
		jmp	.zeros
.wide:		lodsb
		mov	ah,al
		shr	al,4
		call	.dot
		mov	al,ah
		and	al,0fh
		call	.dot
		loop	.wide
.zeros:		mov	di,ZERO_OFS
		xor	ax,ax
		mov	cx,1000h
		rep	stosw
		pop	es
		mov	ax,ZERO_OFS
		xor	dx,dx
		add	ax,[src_lo]
		adc	dx,[src_hi]
		mov	[zero_lo],ax
		mov	[zero_hi],dx
		ret
.dot:		push	bx
		xor	bh,bh
		mov	bl,al
		cmp	byte [code],2
		jne	.d16
		mov	al,[PAL8 + bx]
		stosb
		pop	bx
		ret
.d16:		shl	bx,1
		push	ax
		mov	ax,[PAL16 + bx]
		stosw
		pop	ax
		pop	bx
		ret

; SPRn.DAT read to CS + DAT_PARA; its header made segments. CF: not read.
load_dat:	mov	ax,cs
		add	ax,DAT_PARA
		mov	[dat_seg],ax
		xor	bx,bx
		mov	bl,[depth_i]
		shl	bx,1
		mov	dx,[dat_names + bx]
		mov	ax,3d00h
		int	21h
		jc	.fail
		mov	bx,ax
		mov	cx,DAT_PARAS / 800h
		mov	dx,[dat_seg]
.read:		push	cx
		push	dx
		push	ds
		mov	ds,dx
		xor	dx,dx
		mov	cx,8000h
		mov	ah,3fh
		int	21h
		pop	ds
		pop	dx
		pop	cx
		jc	.close_fail
		cmp	ax,8000h
		jb	.close
		add	dx,800h
		loop	.read
.close:		mov	ah,3eh
		int	21h
		push	es
		mov	es,[dat_seg]
		xor	si,si
		xor	di,di
		mov	cx,N_IMG * 2
.entry:		mov	ax,[es:si]
		add	ax,[dat_seg]
		mov	[code_segs + di],ax
		add	si,4
		add	di,2
		loop	.entry
		pop	es
		clc
		ret
.close_fail:	mov	ah,3eh
		int	21h
.fail:		mov	word [fail_msg],s_nofile
		stc
		ret

; ---------------------------------------------------------------------------
; The TSP's sprites. tsp_on: the images to TVRAM (a byte a dot: both
; nibbles the colour), the descriptors off, DSPON, SPRON, the sprites in
; front of the graphics. tsp_frame: the list as descriptors (31 at most).
tsp_on:		call	map_tvram
		push	es
		mov	ax,0a000h
		mov	es,ax
		mov	di,TV_IMG
		xor	bx,bx
.img:		mov	ax,di			; the image's TSP word address
		shr	ax,1
		shl	bx,1
		mov	[tsp_addr + bx],ax
		mov	si,[IMG_OFS + bx]
		mov	cx,[IMG_SIZE + bx]
		shr	bx,1
		mov	ax,cx
		mul	cx
		shr	ax,1			; 4-bpp bytes
		mov	cx,ax
		add	si,IMAGES
.b:		lodsb
		mov	ah,al
		shr	al,4
		mov	dl,al
		shl	dl,4
		or	al,dl
		stosb
		mov	al,ah
		and	al,0fh
		mov	dl,al
		shl	dl,4
		or	al,dl
		stosb
		loop	.b
		inc	bx
		cmp	bx,N_IMG
		jb	.img
		mov	di,TV_TABLE		; every descriptor off
		xor	ax,ax
		mov	cx,128
		rep	stosw
		mov	di,8000h		; the text's attributes transparent:
		mov	cx,800h			; rows past the BIOS's showed at 224
		rep	stosw			; lines
		pop	es
		call	map_gvram
		mov	dx,0110h		; TSP colours 1-15: sprites
		mov	ax,0f000h
		out	dx,ax
		mov	dx,012eh		; TSP colours opaque but 0
		mov	ax,1
		out	dx,ax
		mov	dx,0300h		; the palette: the characters' colours
		mov	si,PAL4
		mov	cx,16
.pal:		lodsw
		out	dx,ax
		add	dx,2
		loop	.pal
		mov	dx,0106h		; sprites in front of G0
		mov	ax,00a9h
		cmp	byte [code],1
		je	.order
		mov	ax,0009h
.order:		out	dx,ax
		cli
		mov	al,12h			; DSPON (the table at 7F00h)
		call	tsp_cmd
		mov	al,7fh
		call	tsp_prm
		xor	al,al
		call	tsp_prm
		xor	al,al
		call	tsp_prm
		mov	al,15h			; the cursor off
		call	tsp_cmd
		mov	al,0f8h
		call	tsp_prm
		mov	al,82h			; SPRON: the table at 7E00h, HSPN 31
		call	tsp_cmd
		mov	al,TV_TABLE >> 8
		call	tsp_prm
		xor	al,al
		call	tsp_prm
		mov	al,31 << 3
		call	tsp_prm
		sti
		mov	byte [tsp_used],1
		ret

; Every descriptor off (when the TSP was used).
tsp_off:	cmp	byte [tsp_used],0
		je	.r
		mov	byte [tsp_used],0
		call	map_tvram
		push	es
		mov	ax,0a000h
		mov	es,ax
		mov	di,TV_TABLE
		xor	ax,ax
		mov	cx,128
		rep	stosw
		pop	es
		call	map_gvram
.r:		ret

tsp_frame:	call	make_list
; The first min(obj_n, 31) entries as descriptors; CX = how many.
tsp_descs:	mov	cx,[obj_n]
		cmp	cx,TSP_MAX
		jbe	.n
		mov	cx,TSP_MAX
.n:		push	cx
		mov	di,tsp_tab
		xor	si,si
		jcxz	.off
.d:		mov	bx,[draw_img + si]
		shl	bx,1
		mov	dx,[IMG_SIZE + bx]
		shr	dx,2
		dec	dx			; YSIZE = XSIZE = size / 4 - 1
		mov	ax,dx
		shl	ax,10
		or	ax,0200h
		or	ax,[draw_y + si]
		stosw
		mov	ax,dx
		shl	ax,11
		mov	dx,[draw_x + si]
		shl	dx,1
		or	ax,dx
		stosw
		mov	ax,[tsp_addr + bx]
		stosw
		xor	ax,ax
		stosw
		add	si,2
		loop	.d
.off:		mov	cx,tsp_tab + 32 * 8
		sub	cx,di
		shr	cx,1
		xor	ax,ax
		rep	stosw
		call	map_tvram
		push	es
		mov	ax,0a000h
		mov	es,ax
		mov	si,tsp_tab
		mov	di,TV_TABLE
		mov	cx,TSP_MAX * 4
		rep	movsw
		pop	es
		call	map_gvram
		pop	cx
		ret

; HYB: the first 31 as TSP sprites, the others by the CPU on the page.
hyb_frame:	call	make_list
		call	tsp_descs
		push	cx
		call	page_base
		call	cpu_erase
		pop	bx
		mov	cx,[obj_n]
		sub	cx,bx
		push	bx
		push	cx
		call	cpu_draw_range
		pop	cx
		pop	si
		jmp	record_range

; A0000h-AFFFFh: TVRAM (interrupts off), or GVRAM (one plane) again.
map_tvram:	cli
		mov	dx,0153h
		in	al,dx
		and	al,0f0h
		or	al,01h
		out	dx,al
		ret
map_gvram:	mov	dx,0153h
		mov	al,54h
		out	dx,al
		sti
		ret

tsp_cmd:	mov	ah,al
		mov	dx,0142h
.wait:		in	al,dx
		test	al,5
		jnz	.wait
		mov	al,ah
		out	dx,al
		ret
tsp_prm:	mov	ah,al
		mov	dx,0142h
.wait:		in	al,dx
		test	al,1
		jnz	.wait
		mov	al,ah
		mov	dx,0146h
		out	dx,al
		ret

; ---------------------------------------------------------------------------
; The VRTC interrupt counts ticks; only it is unmasked while the demo runs.
vrtc_on:	cli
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
		mov	al,0fbh
		out	dx,al
		mov	byte [vrtc_set],1
		sti
		ret

vrtc_off:	cmp	byte [vrtc_set],0
		je	.r
		mov	byte [vrtc_set],0
		cli
		push	es
		xor	ax,ax
		mov	es,ax
		mov	ax,[old_vrtc]
		mov	[es:0ah * 4],ax
		mov	ax,[old_vrtc + 2]
		mov	[es:0ah * 4 + 2],ax
		pop	es
		mov	dx,18ah
		mov	al,[old_mask]
		out	dx,al
		sti
.r:		ret

vrtc:		push	ax
		push	dx
		inc	word [cs:ticks]
		mov	al,20h
		mov	dx,188h
		out	dx,al
		pop	dx
		pop	ax
		iret

; DSA of FB0 = page AX's start.
show_page:	mul	word [page_para]
		mov	cx,4
.sh:		shl	ax,1
		rcl	dx,1
		loop	.sh
		push	dx
		mov	dx,020eh
		out	dx,ax
		pop	ax
		mov	dx,0210h
		out	dx,ax
		ret

; ---------------------------------------------------------------------------
; The status, lines 0-19 of page 0 (copied to page 1 with two pages):
; "320X224 256 CPU 16X16 N 123 DBL BOUNCE TEXT" and
; "FPS 59.9 BUDGET 72% 96K/133K PC-88VA2/VA3".
status:		push	es
		mov	ax,0a000h		; lines 0-19 of page 0 cleared
		mov	es,ax
		xor	di,di
		mov	ax,[pitch]
		mov	cx,TOP
		mul	cx
		mov	cx,ax
		shr	cx,1
		xor	ax,ax
		rep	stosw
		pop	es
		mov	di,line			; line 1
		mov	si,s_320x
		call	append
		mov	ax,[height]
		call	append_dec
		mov	al,' '
		stosb
		xor	bx,bx
		mov	bl,[depth_i]
		shl	bx,1
		mov	si,[depth_names + bx]
		call	append
		mov	al,' '
		stosb
		mov	bl,[method]
		shl	bx,1
		mov	si,[method_names + bx]
		call	append
		mov	al,' '
		stosb
		mov	bl,[size_i]
		shl	bx,1
		mov	si,[size_names + bx]
		call	append
		mov	si,s_n
		call	append
		mov	ax,[n_obj]
		call	append_dec
		mov	si,s_dbl
		cmp	byte [two],0
		jne	.d
		mov	si,s_single
		cmp	byte [method],0
		jne	.d
		mov	si,s_hw
.d:		call	append
		xor	bx,bx
		mov	bl,[motion]
		shl	bx,1
		mov	si,[motion_names + bx]
		call	append
		cmp	byte [text_on],0
		je	.l1
		mov	si,s_text
		call	append
.l1:		mov	al,0
		stosb
		mov	si,line
		mov	cx,1
		mov	dx,1
		mov	al,WHITE
		call	draw_text
		mov	di,line			; line 2
		mov	si,s_fps
		call	append
		mov	ax,[fps10]
		call	append_tenths
		mov	si,s_budget
		call	append
		mov	ax,[budget]
		call	append_dec
		mov	si,s_pct
		call	append
		mov	ax,[clocks16]		; K clocks: x 16 / 1000
		call	append_k
		mov	al,'/'
		stosb
		mov	ax,[clk16]
		call	append_k
		cmp	byte [method],0
		jne	.mach
		mov	ax,[obj_n]
		cmp	ax,TSP_MAX
		jbe	.mach
		mov	si,s_max31
		call	append
.mach:		mov	al,' '
		stosb
		mov	si,[machine]
		call	append
		mov	al,0
		stosb
		mov	si,line
		mov	cx,1
		mov	dx,11
		mov	al,YELLOW
		call	draw_text
		cmp	byte [two],0		; to page 1
		je	.r
		push	ds
		push	es
		mov	ax,0a000h
		mov	ds,ax
		add	ax,[cs:page_para]
		mov	es,ax
		xor	si,si
		xor	di,di
		mov	ax,[cs:pitch]
		mov	cx,TOP
		mul	cx
		mov	cx,ax
		shr	cx,1
		rep	movsw
		pop	es
		pop	ds
.r:		ret

; AX (16-clock units) as K clocks.
append_k:	mov	cx,16
		mul	cx
		mov	cx,1000
		div	cx
		call	append_dec
		mov	al,'K'
		stosb
		ret

; AX tenths as "n.n".
append_tenths:	xor	dx,dx
		mov	cx,10
		div	cx
		push	dx
		call	append_dec
		mov	al,'.'
		stosb
		pop	ax
		add	al,'0'
		stosb
		ret

append:		lodsb
		or	al,al
		jz	.r
		stosb
		jmp	append
.r:		ret

append_dec:	xor	cx,cx
		mov	bx,10
.div:		xor	dx,dx
		div	bx
		push	dx
		inc	cx
		or	ax,ax
		jnz	.div
.put:		pop	ax
		add	al,'0'
		stosb
		loop	.put
		ret

%include "video.inc"

; ---------------------------------------------------------------------------
s_help		db	'SPRDEMO: sprites drawn by the TSP, the CPU and the SGP.',13,10
		db	'  M  way: TSP, CPU, SGP, MIX (SGP and CPU together),',13,10
		db	'     HYB (31 TSP sprites, the rest by the CPU; 16 colours)',13,10
		db	'  V  screen: 320x200 / 320x224, 16 / 256 / 65536 colours',13,10
		db	'  Z  size: 8, 16, 32, 64      D  double buffer on/off',13,10
		db	'  P  motion                   T  the moving text on/off',13,10
		db	'  G  a shooter-like frame (40 in formation, 8 diving)',13,10
		db	'  UP/DOWN  one object more/less (SHIFT: ten)',13,10
		db	'  ESC  back to MS-DOS',13,10
		db	'Line 2: frames a second, and the CPU clocks a frame took',13,10
		db	'against the clocks between two VRTCs.',13,10
		db	'A key to start (ESC: quit).',13,10,'$'
s_bye		db	'SPRDEMO ended.',13,10,'$'
s_memory	db	'Not enough memory (needs 384 KB after the program).',13,10,'$'
s_nofile	db	'SPR4.DAT, SPR8.DAT or SPR16.DAT not found or not read',13,10
		db	'(run SPRDEMO where they are).',13,10,'$'
dat_names	dw	s_f4, s_f8, s_f16
s_f4		db	'SPR4.DAT', 0
s_f8		db	'SPR8.DAT', 0
s_f16		db	'SPR16.DAT', 0
method_names	dw	s_tsp, s_cpu, s_sgp, s_mix, s_hyb
s_tsp		db	'TSP', 0
s_cpu		db	'CPU', 0
s_sgp		db	'SGP', 0
s_mix		db	'MIX', 0
s_hyb		db	'HYB', 0
motion_names	dw	s_m0, s_m1, s_m2, s_m3, s_m4, s_m5, s_m6
s_m0		db	' BOUNCE', 0
s_m1		db	' WAVE', 0
s_m2		db	' CIRCLE', 0
s_m3		db	' LISSAJOUS', 0
s_m4		db	' RAIN', 0
s_m5		db	' FORMATION', 0
s_m6		db	' MIXED', 0
s_dbl		db	' DBL', 0
s_single	db	' ONE', 0
s_hw		db	' HW', 0
s_text		db	' TEXT', 0
s_fps		db	'FPS ', 0
s_budget	db	' BUDGET ', 0
s_pct		db	'% ', 0
s_max31		db	' (31 SHOWN)', 0
		align	2
hundred		dw	100
fail_msg	dw	0
list_seg	dw	0
list_lo		dw	0
list_hi		dw	0
dat_seg		dw	0
page_para	dw	0
pp		dw	0
far_ofs		dw	0		; call far [far_ofs]: offset 0,
far_seg		dw	0		; the image's code segment
n_obj		dw	0
obj_n		dw	0
t		dw	0
t_start		dw	0
scroll		dw	0
area_w		dw	0
area_h		dw	0
rad		dw	0
idle_max	dw	1
st_frames	dw	0
st_vrtcs	dw	0
st_units	dd	0
st_counted	dw	0
units		dw	0
fps10		dw	0
budget		dw	0
clocks16	dw	0
k_held		dw	0
k_count		dw	0
rec_n		dw	0, 0
rec_base	dw	rec0, rec1
method		db	0
motion		db	0
dbl		db	0
can_dbl		db	0
two		db	0
text_on		db	0
loaded		db	0
changed		db	0
resetup		db	0
skip_stat	db	0
drawn_p		db	0
shown		db	0
erasing		db	0
img_base	db	0
ang		db	0
tsp_used	db	0
vrtc_set	db	0
old_mask	db	0
		align	2
old_vrtc	dd	0
code_segs	times	N_IMG * 2 dw 0
tsp_addr	times	N_IMG dw 0
let_x		times	TEXT_LEN dw 0
let_y		times	TEXT_LEN dw 0
tsp_tab		times	32 * 4 dw 0
obj_x		times	NMAX dw 0
obj_y		times	NMAX dw 0
obj_bx		times	NMAX dw 0
obj_vx		times	NMAX dw 0
obj_vy		times	NMAX dw 0
obj_ph		times	NMAX dw 0
draw_x		times	NOBJ dw 0
draw_y		times	NOBJ dw 0
draw_img	times	NOBJ dw 0
rec0		times	NOBJ * 3 dw 0
rec1		times	NOBJ * 3 dw 0
image_end:
%if image_end - $$ + 100h > WORK
%error the program reaches the SGP's work area
%endif
