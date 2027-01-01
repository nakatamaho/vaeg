/*
 * Copyright (c) 2027 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
 * OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "compiler.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "iocoreva.h"
#include "bkupmemva.h"
#include "memoryva.h"
#include "n88boot.h"

UINT8 n88boot_on = 0;

void n88boot_select(UINT8 kind) {
	n88boot_on = kind;
}

BOOL n88boot_selected(void) {
	return n88boot_on != 0;
}

static void tsp_command(REG8 command, const UINT8 *parameter, UINT count) {
	iocore_out8(0x142, command);
	while (count--) {
		iocore_out8(0x146, *parameter++);
	}
}

/* 3-bit levels as the 5-bit blue and red and the 6-bit green: the low bits
 * are set except for level 0. */
static WORD color_br(UINT blue, UINT red) {
	return (WORD)((blue ? ((blue << 2) | 3) : 0) | ((red ? ((red << 2) | 3) : 0) << 5));
}

static WORD color_g(UINT green) {
	return (WORD)((green ? ((green << 3) | 7) : 0) << 10);
}

/* The eight colours of the PC-8801: bit 0 blue, bit 1 red, bit 2 green. */
static WORD color_digital(UINT color) {
	return (WORD)(color_br((color & 1) ? 7 : 0, (color & 2) ? 7 : 0) |
	              color_g((color & 4) ? 7 : 0));
}

/* High byte first: the hardware fills a level's low bits at each byte write,
 * so the old high byte would leave its red in a new low byte. */
static void out_color(UINT port, WORD value) {
	iocore_out8(port + 1, (REG8)(value >> 8));
	iocore_out8(port, (REG8)value);
}

/* A colour in both halves of its palette set. */
static void set_palette(UINT color, WORD value) {
	out_color(0x300 + color * 2, value);
	out_color(0x310 + color * 2, value);
}

static void start_display(void) {
	/* uPD72022 SYNC: 24.8 kHz, 400 lines (the ROM set drives no other). */
	static const UINT8 sync[14] = {0x01, 0x57, 0x10, 0x00, 0x9f, 0x00, 0x10,
	                               0x0f, 0x19, 0x00, 0x90, 0x40, 0x07, 0x08};
	static const UINT8 dspdef[6] = {0x00, 0x00, 0x21, 15, 0x00, 3 << 3};
	static const UINT8 dspon[3] = {0, 0, 0};
	UINT i;

	/* The characters come from the uPD3301 (n80_crtc); the TSP gives the
	 * timing and one split screen of 640 dots after two hidden cells over
	 * the whole height, white (15), rows of 16 lines. */
	ZeroMemory(textmem, 0x80);
	STOREINTELWORD(textmem + 0x0a, 0xf002);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 640 + 16);
	STOREINTELWORD(textmem + 0x1a, (UINT16)-16 & 0x03ff);
	tsp_command(0x10, sync, 14);
	tsp_command(0x14, dspdef, 6);
	tsp_command(0x12, dspon, 3);

	/* Graphics screen 0: 640 dots, 4 bits/pixel over planes 0-2, from plane
	 * offset 4000h (4 x 4000h in the frame buffer's addresses). */
	iocore_out16(0x100, 0x3062);
	iocore_out16(0x102, 0x0001);
	for (i = 0x200; i <= 0x240; i += 0x40) {
		iocore_out16(i + 0x00, 0x0000); /* start address */
		iocore_out16(i + 0x02, 0x0001);
		iocore_out16(i + 0x04, 640 / 2); /* bytes a line */
		iocore_out16(i + 0x06, 400);     /* lines */
		iocore_out16(i + 0x08, 0);       /* dot offset */
		iocore_out16(i + 0x0a, 0);       /* offsets */
		iocore_out16(i + 0x0c, 0);
		iocore_out16(i + 0x0e, 0x0000); /* display address */
		iocore_out16(i + 0x10, 0x0001);
		iocore_out16(i + 0x12, 200); /* display height and position */
		iocore_out16(i + 0x16, (i == 0x200) ? 0 : 200);
	}

	/* Text over graphics 0 over the backdrop; no screen mask; the palette
	 * mode follows ports 31h and 32h. */
	iocore_out16(0x106, 0x0a89);
	iocore_out16(0x10a, 0x0000);
	iocore_out16(0x10c, 0x0000);
	iocore_out16(0x124, 0xff00);
	iocore_out16(0x126, 0x0000);
	iocore_out16(0x12e, 0x0001);
	for (i = 0x130; i <= 0x136; i += 2) {
		iocore_out16(i, 0x0000);
	}
	iocore_out16(0x110, 0x7f40);
	for (i = 0; i < 8; i++) {
		/* Set 1 (16-31) is the fixed one: digital screens and, on colour
		 * screens, the text take it. */
		set_palette(i, color_digital(i));
		set_palette(i + 16, color_digital(i));
	}
	n88boot_video_out(0x52, 0);
	n88boot_video_out(0x53, 0);
}

/*
 * Ports 52h-5Bh of the PC-8801: background colour, screen overlay and
 * palette. With port 32h bit 5 (analog palette) a palette write sets blue
 * and red (bits 0-2 and 3-5) or, with bit 6, green (bits 0-2); bit 7 at 54h
 * addresses the background instead, which port 52h then does not change.
 */
void n88boot_video_out(UINT port, REG8 dat) {
	if (port == 0x52) {
		if (!(sysportva.port032 & 0x20)) {
			out_color(0x10e, color_digital((dat >> 4) & 7));
		}
	} else if (port == 0x53) {
		iocore_out8(0x148, (REG8)(0x01 | ((dat & 1) ? 0x80 : 0)));
		iocore_out16(0x110, (REG16)((videova.pagemsk & ~7) | (~(dat >> 1) & 7)));
	} else if (port >= 0x54 && port <= 0x5b) {
		const UINT color = port - 0x54;
		const BOOL background = (dat & 0x80) != 0 && color == 0;
		WORD value;

		if (!(sysportva.port032 & 0x20)) {
			set_palette(color, color_digital(dat & 7));
			return;
		}
		value = background ? videova.dropcol : videova.palette[color];
		if (dat & 0x40) {
			value = (WORD)((value & 0x03ff) | color_g(dat & 7));
		} else {
			value = (WORD)((value & 0xfc00) | color_br(dat & 7, (dat >> 3) & 7));
		}
		if (background) {
			out_color(0x10e, value);
		} else {
			set_palette(color, value);
		}
	}
}

void n88boot_start(void) {
	const BOOL v1 = bkupmemva_get_88v1();
	const SINT32 remclock = CPU_REMCLOCK;
	const SINT32 baseclock = CPU_BASECLOCK;

	if (!n88boot_on) {
		return;
	}
	/* IN 31h bit 7 reports V1; a record the VA has not made yet also gets
	 * plain switches (80 x 25, its signature stays absent). */
	if (backupmem[0x1fc2] == 0 && backupmem[0x1fc6] == 0) {
		backupmem[0x1fc2] = 0xdb;
		backupmem[0x1fc6] = 0x79;
	}
	backupmem[0x1fc6] = (BYTE)((backupmem[0x1fc6] & 0x7f) | (v1 ? 0x80 : 0));

	/* CPU-internal units: timer clock undivided, the memory waits every
	 * V1/V2 program runs with. */
	iocore_out8(0xfff0, 0x00);
	iocore_out8(0xfff4, 0x53);
	iocore_out8(0xfff5, 0x80);
	iocore_out8(0xfff6, 0x08);
	/* Square waves from 3.9936 MHz: the 2400 Hz beep, and the serial clock
	 * of 300 baud x 16. */
	iocore_out8(0x1a6, 0x76);
	iocore_out8(0x1a2, 1666 & 0xff);
	iocore_out8(0x1a2, 1666 >> 8);
	iocore_out8(0x1a6, 0xb6);
	iocore_out8(0x1a4, 832 & 0xff);
	iocore_out8(0x1a4, 832 >> 8);

	/* The ROM set always programs the 24.8 kHz screen, whatever the monitor
	 * setting says. */
	videova.crtmode = 1;

	/* Mode, clock input and the lamp on the panel. */
	iocore_out8(0x1c6, (REG8)(v1 ? 0x05 : 0x06));
	iocore_out8(0x1cd, (REG8)(v1 ? 0xe8 : 0xd8));
	iocore_out8(0x190, 0x19); /* beeps on */
	start_display();
	iocore_out8(0x197, 0x81); /* release every key */

	/* The ROM set uses the main side's 8255 to the FDD unit without writing
	 * its mode word: A and low C are inputs, B and high C outputs. */
	iocore_out8(0xff, 0x91);

	/* pbios leaves the drive motors alone, and the FDC's interrupts run only
	 * while they turn; 88Behavior's FDD unit starts them itself (port F8h). */
	fdcsubsys_o_mtrctl(0x03);

	/* The uPD8214 reaches the CPU through IR7 of the master uPD8259, which
	 * must end its interrupts itself: a PC-8801 program sends no EOI. */
	iocore_out8(0x188, 0x11);
	iocore_out8(0x18a, 0x00);
	iocore_out8(0x18a, 0x80);
	iocore_out8(0x18a, 0x03);
	iocore_out8(0x18a, 0x7f);

	/* The PC-8801 memory map at 10000h-1FFFFh, and the Z80 at its 0000h. */
	iocore_out16(0x152, 0x0100);
	STOREINTELWORD(mem + 0x90 * 4, 0x0000);
	STOREINTELWORD(mem + 0x90 * 4 + 2, 0x1000);
	CPU_DS = 0x1000;
	CPU_ES = 0;
	CPU_SS = 0;
	SS_BASE = 0;
	CPU_SP = 0x7c00;
	upd9002_core_brkem(0x90);
	/* No guest time passes here; the uPD8259 writes also move the base. */
	CPU_BASECLOCK = baseclock;
	CPU_REMCLOCK = remclock;
}
