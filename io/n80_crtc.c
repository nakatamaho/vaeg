/*
 * Board adapter for the independent uPD3301 (PC-8001mkII/SR route).
 * Port mapping follows Manuke's X88000 1.5.3 PC88Z80Main.cpp
 * ReadIO_50/WriteIO_50/WriteIO_51/WriteIO_68 (public domain), adapted to C.
 *
 * Copyright (c) 2026 Nakata Maho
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
#include "machine/pccore.h"
#include "iocore.h"
#include "memoryva.h"
#include "cpu/upd9002/memory.h"
#include "n80_crtc.h"
#include "vram/pc88_text.h"
#include "videova.h"

UPD3301 n80_crtc;
PC88_TEXT_DMA n80_crtc_dma;
static PC88_TEXT_MEMORY n80_crtc_text;
static uint64_t n80_crtc_time;     /* M180: device time, 4 MHz clocks x 1e6 */
static uint64_t n80_crtc_bus_last; /* n80_crtc_time at the last bus-wait charge */
static uint64_t n80_crtc_bus_carry; /* charge remainder, machine clocks x 1e6 x 4 MHz */
static uint64_t n80_crtc_gvram_carry; /* GVRAM wait remainder, machine clocks x 4 MHz */

/* X88000's text window starts in the N-BASIC main RAM area; the guest
 * firmware normally rewrites port 64h during startup, so the power-on value
 * is a source-model default, to be qualified against real machines. */
#define N80_CRTC_DMA_RESET_ADDRESS 0xf300
#define N80_CRTC_CLOCK_HZ 3993600u

BOOL n80_crtc_active(void) {
	if (!memoryva_88_mode) {
		return FALSE;
	}
	/* Independent route for the 8801/8001 family: PC-8801 selections and
	 * the PC-8001mkII/SR models. The plain PC-8001 (model 0) stays on the
	 * firmware path: its TVRAM organisation differs from the mkII's (the
	 * captured boot writes interleaved-looking text) and needs its own
	 * decoder layout before the route can render it. VA/VA2 keep the
	 * firmware/TSP emulation. */
	if (memoryva_pc8801) {
		return TRUE;
	}
	return memoryva_pc8001 && memoryn80.model >= 1 && memoryn80.model <= 2;
}

void n80_crtc_reset(void) {
	upd3301_reset(&n80_crtc);
	upd3301_clock_configure(&n80_crtc, N80_CRTC_CLOCK_HZ, 0);
	pc88_text_dma_reset(&n80_crtc_dma, N80_CRTC_DMA_RESET_ADDRESS);
	n80_crtc_time = 0;
	n80_crtc_bus_last = 0;
	n80_crtc_bus_carry = 0;
	n80_crtc_gvram_carry = 0;
	ZeroMemory(&n80_crtc_text, sizeof(n80_crtc_text));
	n80_crtc_sync_width();
}

/* The 40/80-column display follows port 30h bit 0 while the CRTC parameters
 * stay at the 80-column geometry, on the PC-8801 as on the PC-8001mkII/SR
 * (M147: the PC-8801's N88-BASIC WIDTH 40 writes 22h to port 30h and keeps
 * 80 CRTC columns, text on every other byte; the boot writes 23h). A
 * sub-80-column parameter geometry is always the doubled byte mode. */
void n80_crtc_sync_width(void) {
	if (!n80_crtc_active()) {
		return;
	}
	n80_crtc.width80 = (uint8_t)(n80_crtc.width80 && upd3301_columns(&n80_crtc) >= 80);
}

static void IOOUTCALL n80_crtc_o_param(UINT port, REG8 dat) {
	(void)port;
	if (n80_crtc_active()) {
		upd3301_parameter_write(&n80_crtc, (uint8_t)dat);
		n80_crtc_sync_width();
	}
}

static void IOOUTCALL n80_crtc_o_command(UINT port, REG8 dat) {
	(void)port;
	if (n80_crtc_active()) {
		const BOOL pending = (n80_crtc.interrupt_request & 1) != 0;
		upd3301_command(&n80_crtc, (uint8_t)dat);
		if (pending && !(n80_crtc.interrupt_request & 1)) {
			/* X88000: RESET/RESET INTERRUPT withdraw the request, so the CPU
			 * must not take a stale vector. The 8214 edge model needs an
			 * explicit withdrawal. */
			pic8214_withdraw(PIC8214_VRTC);
		}
	}
}

static REG8 IOINPCALL n80_crtc_i_param(UINT port) {
	(void)port;
	return n80_crtc_active() ? upd3301_parameter_read(&n80_crtc) : 0;
}

static REG8 IOINPCALL n80_crtc_i_status(UINT port) {
	(void)port;
	return n80_crtc_active() ? upd3301_status(&n80_crtc) : 0;
}

static void IOOUTCALL n80_crtc_o_dma_address(UINT port, REG8 dat) {
	(void)port;
	if (n80_crtc_active()) {
		pc88_text_dma_write(&n80_crtc_dma, 0x64, (uint8_t)dat);
	}
}

static void IOOUTCALL n80_crtc_o_dma_count(UINT port, REG8 dat) {
	(void)port;
	if (n80_crtc_active()) {
		pc88_text_dma_write(&n80_crtc_dma, 0x65, (uint8_t)dat);
	}
}

static void IOOUTCALL n80_crtc_o_dma_control(UINT port, REG8 dat) {
	(void)port;
	if (n80_crtc_active()) {
		/* As X88000 WriteIO_68: the control byte also gates the CRTC DMA. */
		pc88_text_dma_write(&n80_crtc_dma, 0x68, (uint8_t)dat);
		n80_crtc.dma_started = (uint8_t)pc88_text_dma_enabled(&n80_crtc_dma);
	}
}

void n80_crtc_bind(void) {
	iocore_attachout(0x50, n80_crtc_o_param);
	iocore_attachout(0x51, n80_crtc_o_command);
	iocore_attachinp(0x50, n80_crtc_i_param);
	iocore_attachinp(0x51, n80_crtc_i_status);
	iocore_attachout(0x64, n80_crtc_o_dma_address);
	iocore_attachout(0x65, n80_crtc_o_dma_count);
	iocore_attachout(0x68, n80_crtc_o_dma_control);
}

/* M180: the PC-8801's frame follows the monitor (the DIP switch and
 * Monitor15kHz): 24 kHz runs the 400-line timing. The PC-8001 family has
 * 15 kHz only. The model is known only after the reset, so this is checked
 * as the device runs. */
static void n80_crtc_sync_monitor(void) {
	const int hires = (memoryva_pc8801 && !memoryva_pc8001 && videova.crtmode) ? 1 : 0;
	if (n80_crtc.hires != hires) {
		upd3301_clock_configure(&n80_crtc, N80_CRTC_CLOCK_HZ, hires);
	}
}

/*
 * M213: at 24 kHz a frame of up to 200 lines (the 15 kHz row heights) is
 * shown with every line twice; more lines are shown as they are, as on the
 * PC-8801MA with 32 rows of 12 lines and 50 rows of 8.
 */
BOOL n80_crtc_lines_doubled(void) {
	return (videova_hsyncmode() == VIDEOVA_24_8KHZ) &&
	       (upd3301_rows(&n80_crtc) * upd3301_scanlines(&n80_crtc) <= 200);
}

void n80_crtc_advance_machine(SINT32 machine_clocks) {
	uint64_t crossed;
	if (!n80_crtc_active() || machine_clocks <= 0 || pccore.realclock == 0) {
		return;
	}
	n80_crtc_sync_monitor();
	/* Machine clocks run at pccore.realclock per second; the device counts
	 * cycles at its own crystal. The absolute domain mapping (the 8801/8001
	 * crystal versus the VA-derived machine clock) is pending qualification. */
	n80_crtc_time += (UINT64)machine_clocks * N80_CRTC_CLOCK_HZ / pccore.realclock * 1000000u;
	if (upd3301_advance(&n80_crtc,
	                    (uint32_t)((UINT64)machine_clocks * N80_CRTC_CLOCK_HZ / pccore.realclock),
	                    &crossed) &&
	    crossed > 0) {
		if (upd3301_display_active(&n80_crtc)) {
			pc88_text_dma_advance(&n80_crtc_dma, crossed,
			                      upd3301_rows(&n80_crtc) * pc88_text_row_pitch(&n80_crtc));
		}
		pic_setirq(2);
	}
}

/*
 * M180: at S the main CPU of a PC-8801 family machine loses a share of the
 * time to bus waits, whatever it executes: CPU-timed loops in main RAM and
 * GVRAM drawing slow alike. The waits are spread evenly over the frame, one
 * slot per text byte (rows x (columns + 2 x attribute pairs)), so that
 * CPU-timed tones keep a steady pitch; a pause in VRTC would make them
 * warble at the frame rate. The CPU is charged, at its next bus cycle, for
 * the slots that started since its last one.
 *
 * M181: the share depends on whether the CRTC displays text with its DMA
 * (upd3301_display_active): N80_CRTC_BUS_SHARE (27%, a loop 1.37 times as
 * long) while it does, N80_CRTC_BUS_SHARE_STOPPED (16%, 1.19 times) after
 * software has stopped it, as games and demos drawing only graphics do
 * (a CRTC reset left unrestarted). Both are reference values, the same at
 * 15 kHz and 24 kHz; see docs/modernization/pc8801-s-mode-waits.md.
 */
#define N80_CRTC_BUS_SHARE 270u
#define N80_CRTC_BUS_SHARE_STOPPED 160u

/* Slots started in the frame up to phase (device time). */
static uint64_t bus_slots(uint64_t phase, uint64_t slot, uint64_t count) {
	const uint64_t n = (phase + slot - 1) / slot;
	return (n < count) ? n : count;
}

/* M210: the PC-8001mkII/SR borrow the measured PC-8801mkII timing
 * (inferred: no PC-8001 was measured). They have no H/S or clock input. */
/* M210: text DMA time per byte in 0.1 ns. 4 MHz: 6 clocks, which gives all four
 * losses measured on a PC-8801FH at 4 MHz in N and V1S (24.98 and 28.13% for
 * 25 rows, 20.35 and 22.16% for 20 rows, at 24 and 15 kHz) and M209's mkII
 * and MA display share (24 kHz, 25 rows). 8 MHz: M209's MA share. */
#define N80_CRTC_DMA_BYTE_4MHZ 15024u
#define N80_CRTC_DMA_BYTE_8MHZ 13000u

UINT32 n80_crtc_text_dma_share(UINT bytes, UINT display_us, BOOL clock4) {
	/* 1/10000 of the display time: bytes x 0.1 ns / (us x 10000) x 10000. */
	const UINT32 per_byte = clock4 ? N80_CRTC_DMA_BYTE_4MHZ : N80_CRTC_DMA_BYTE_8MHZ;
	return display_us ? (UINT32)((UINT64)bytes * per_byte / display_us) : 0;
}

void n80_crtc_follow_out(UINT8 port, UINT8 dat) {
	switch (port) {
	case 0x50:
		upd3301_parameter_write(&n80_crtc, dat);
		break;
	case 0x51:
		upd3301_command(&n80_crtc, dat);
		break;
	case 0x64:
		pc88_text_dma_write(&n80_crtc_dma, 0x64, dat);
		break;
	case 0x68:
		pc88_text_dma_write(&n80_crtc_dma, 0x68, dat);
		n80_crtc.dma_started = (uint8_t)pc88_text_dma_enabled(&n80_crtc_dma);
		break;
	default:
		break;
	}
}

UINT32 n80_crtc_followed_share(void) {
	const UPD3301 *c = &n80_crtc;
	if (!upd3301_display_active(c)) {
		return 0;
	}
	return n80_crtc_text_dma_share(
	    upd3301_rows(c) * (upd3301_columns(c) + 2 * upd3301_attribute_pairs(c)),
	    upd3301_cycle_us(c) - upd3301_sync_us(c), TRUE);
}

BOOL n80_crtc_r2_timing(void) {
	if (memoryva_pc8001) {
		return n80_crtc_active();
	}
	return memoryva_88_mode && memoryva_pc8801 &&
	       (pccore_mkii_timing() || pccore_ma_timing());
}

/* Use the same leading VRTC interval for IN 40h and DMA. */
static uint64_t frame_phase(uint64_t pending, uint64_t cycle) {
	return (pending + cycle - n80_crtc.clock_remaining % cycle) % cycle;
}

BOOL n80_crtc_vrtc(SINT32 pending_machine_clocks) {
	uint64_t pending, cycle;
	if (!upd3301_clock_valid(&n80_crtc) || !pccore.realclock)
		return FALSE;
	pending = pending_machine_clocks > 0 ? (uint64_t)pending_machine_clocks * N80_CRTC_CLOCK_HZ /
	                                           pccore.realclock * 1000000u
	                                     : 0;
	cycle = (uint64_t)n80_crtc.clock_hz * upd3301_cycle_us(&n80_crtc);
	return frame_phase(pending, cycle) < (uint64_t)n80_crtc.clock_hz * upd3301_sync_us(&n80_crtc);
}

/* Display time in [0,t), including whole frames. */
static uint64_t display_time(uint64_t t, uint64_t cycle, uint64_t sync) {
	return (t / cycle) * (cycle - sync) + (t % cycle > sync ? t % cycle - sync : 0);
}

UINT32 n80_crtc_bus_stall(SINT32 pending_machine_clocks) {
	const UPD3301 *c = &n80_crtc;
	uint64_t cycle;
	uint64_t slot;
	uint64_t count;
	uint64_t pending;
	uint64_t now;
	uint64_t delta;
	uint64_t phase;
	uint64_t slots;

	if (!n80_crtc_active() || !upd3301_clock_valid(c) || (pccore.realclock == 0)) {
		return 0;
	}
	pending = (pending_machine_clocks > 0)
	              ? (uint64_t)pending_machine_clocks * N80_CRTC_CLOCK_HZ / pccore.realclock * 1000000u
	              : 0;
	now = n80_crtc_time + pending;
	delta = (now > n80_crtc_bus_last) ? (now - n80_crtc_bus_last) : 0;
	n80_crtc_bus_last = now;
	count = (uint64_t)upd3301_rows(c) * (upd3301_columns(c) + 2 * upd3301_attribute_pairs(c));
	cycle = (uint64_t)c->clock_hz * upd3301_cycle_us(c);
	if (!delta || !count || (cycle < count)) {
		return 0;
	}
	if (n80_crtc_r2_timing()) {
		/* The DMA's bytes are the same in every frame, so its share of the
		 * display time depends on the monitor and the rows. No stopped share. */
		const unsigned share =
		    n80_crtc_text_dma_share((UINT)count, upd3301_cycle_us(c) - upd3301_sync_us(c),
		                            memoryva_pc8001 || pccore_88_clock4());
		const uint64_t sync = (uint64_t)c->clock_hz * upd3301_sync_us(c);
		uint64_t end, active;
		if (!upd3301_display_active(c) || (!memoryva_pc8001 && !pccore_88_standard()))
			return 0;
		end = (delta / cycle + 1) * cycle + frame_phase(pending, cycle);
		active = display_time(end, cycle, sync) - display_time(end - delta, cycle, sync);
		n80_crtc_bus_carry += (active / 1000u) * share * pccore.realclock;
		slots = n80_crtc_bus_carry / (10000000u * (uint64_t)N80_CRTC_CLOCK_HZ);
		n80_crtc_bus_carry %= 10000000u * (uint64_t)N80_CRTC_CLOCK_HZ;
		return (UINT32)slots;
	}
	slot = cycle / count;
	/* The frame phase now; the device was advanced to the slice's start. */
	pending %= cycle;
	phase = cycle - ((pending < c->clock_remaining) ? (c->clock_remaining - pending)
	                                                 : (cycle - (pending - c->clock_remaining) % cycle));
	slots = (delta / cycle) * count;
	delta %= cycle;
	if (delta <= phase) {
		slots += bus_slots(phase, slot, count) - bus_slots(phase - delta, slot, count);
	} else {
		slots += count - bus_slots(cycle - (delta - phase), slot, count) + bus_slots(phase, slot, count);
	}
	/* Device time (4 MHz clocks x 1e6, here x 1e3) to machine clocks, the
	 * remainder carried. */
	n80_crtc_bus_carry += slots * (slot / 1000u) *
	                      (upd3301_display_active(c) ? N80_CRTC_BUS_SHARE : N80_CRTC_BUS_SHARE_STOPPED) *
	                      pccore.realclock;
	slots = n80_crtc_bus_carry / (1000000u * (uint64_t)N80_CRTC_CLOCK_HZ);
	n80_crtc_bus_carry %= 1000000u * (uint64_t)N80_CRTC_CLOCK_HZ;
	return (UINT32)slots;
}

/*
 * M180: while the graphics are displayed (port 31h bit 3) and GVRAM is
 * selected in place of main RAM (a plane or the ALU), every memory access
 * of the CPU waits, GVRAM or not: N80_CRTC_GVRAM_WAIT_DISPLAY 4 MHz clocks
 * in the display period, N80_CRTC_GVRAM_WAIT_VRTC in VRTC. With the 24 kHz
 * monitor the 200-line graphics are read on every other raster only, so
 * the display period waits N80_CRTC_GVRAM_WAIT_HIRES on average.
 */
#define N80_CRTC_GVRAM_WAIT_DISPLAY 30u
#define N80_CRTC_GVRAM_WAIT_HIRES 16u
#define N80_CRTC_GVRAM_WAIT_VRTC 3u

UINT32 n80_crtc_gvram_wait(SINT32 pending_machine_clocks) {
	const UPD3301 *c = &n80_crtc;
	uint64_t cycle;
	uint64_t sync;
	uint64_t pending;
	uint64_t phase;
	unsigned wait;

	if (!n80_crtc_active() || !(memoryva_88_port31 & 0x08) || !upd3301_clock_valid(c) ||
	    (pccore.realclock == 0)) {
		return 0;
	}
	cycle = (uint64_t)c->clock_hz * upd3301_cycle_us(c);
	sync = (uint64_t)c->clock_hz * upd3301_sync_us(c);
	pending = (pending_machine_clocks > 0)
	              ? (uint64_t)pending_machine_clocks * N80_CRTC_CLOCK_HZ / pccore.realclock * 1000000u
	              : 0;
	pending %= cycle;
	phase = cycle - ((pending < c->clock_remaining) ? (c->clock_remaining - pending)
	                                                 : (cycle - (pending - c->clock_remaining) % cycle));
	if (phase < sync) {
		wait = N80_CRTC_GVRAM_WAIT_VRTC;
	} else {
		wait = c->hires ? N80_CRTC_GVRAM_WAIT_HIRES : N80_CRTC_GVRAM_WAIT_DISPLAY;
	}
	n80_crtc_gvram_carry += (uint64_t)wait * pccore.realclock;
	wait = (unsigned)(n80_crtc_gvram_carry / N80_CRTC_CLOCK_HZ);
	n80_crtc_gvram_carry %= N80_CRTC_CLOCK_HZ;
	return wait;
}

void n80_crtc_notify_port30(BYTE dat) {
	if (n80_crtc_active()) {
		/* X88000 WriteIO_30 bit 0: the 80/40-column switch, PC-8801 and
		 * PC-8001mkII/SR alike (M147). The port stays owned by the VA
		 * video/cassette handler; the device is notified. */
		n80_crtc.width80 = (uint8_t)(dat & 1);
		n80_crtc_sync_width();
	}
}

void n80_crtc_irq_acknowledge(void) {
	if (n80_crtc_active()) {
		n80_crtc.interrupt_request &= (uint8_t)~1;
	}
}

/* The N80 model maps the guest F000h-FFFFh text window into the TVRAM
 * image (textmem 6000h-6FFFh); the real device DMA reads that memory.
 * Addresses below F000h read the main-RAM backing without side effects.
 * M203: a PC-8801 at S has no high-speed text RAM; the DMA reads main RAM.
 * M213: otherwise a PC-8801's DMA reads the 4 KiB high-speed text RAM at
 * every address, repeating (PC-8801MA in V2, DMA from D000h). */
static uint8_t n80_crtc_text_peek(void *opaque, uint32_t address) {
	(void)opaque;
	if ((address >= 0xf000 || (memoryva_pc8801 && !memoryva_pc8001)) && memoryva_n88_fast_text()) {
		return textmem[0x6000 + (address & 0x0fff)];
	}
	return upd9002_mainram_read(0x10000 + address);
}

const PC88_TEXT_MEMORY *n80_crtc_memory(void) {
	n80_crtc_text.main_ram = NULL;
	n80_crtc_text.main_size = 0;
	n80_crtc_text.fast_ram = NULL;
	n80_crtc_text.fast_size = 0;
	n80_crtc_text.fast_active = 0;
	n80_crtc_text.peek = n80_crtc_text_peek;
	n80_crtc_text.peek_opaque = NULL;
	return &n80_crtc_text;
}

/*
 * M185: the CRTC frame follows the monitor (n80_crtc_sync_monitor): the
 * PC-8801 at 24 kHz runs hires = 1. The state binds the crystal frequency
 * and carries the frame profile (flag bit 5, 0 = 15 kHz, 1 = 24 kHz); a
 * fixed hires = 0 made every save at 24 kHz fail (M144A_N80_DISP_STATE).
 * The next slice re-asserts the profile of the monitor in use.
 */
int n80_crtc_state_encode(uint8_t *output, size_t size) {
	PC88_DISPLAY_CLOCK_BINDING binding = {N80_CRTC_CLOCK_HZ, 0};
	binding.hires = n80_crtc.hires;
	return pc88_display_state_encode(&n80_crtc, &n80_crtc_dma, &binding, output, size);
}

static int n80_crtc_state_binding(const uint8_t *input, size_t size,
                                  PC88_DISPLAY_CLOCK_BINDING *binding) {
	if (!input || size != N80_DISP_STATE_SIZE) {
		return 0;
	}
	binding->clock_hz = N80_CRTC_CLOCK_HZ;
	binding->hires = (input[10] >> 5) & 1;
	return 1;
}

int n80_crtc_state_decode(const uint8_t *input, size_t size) {
	PC88_DISPLAY_CLOCK_BINDING binding;
	if (!n80_crtc_state_binding(input, size, &binding)) {
		return PC88_STATE_SIZE;
	}
	return pc88_display_state_decode(&n80_crtc, &n80_crtc_dma, &binding, input, size);
}

BOOL n80_crtc_disp_state_save(BYTE *out, UINT size) {
	return n80_crtc_state_encode(out, size) == PC88_STATE_OK;
}

BOOL n80_crtc_disp_state_valid(const BYTE *in, UINT size) {
	UPD3301 candidate;
	PC88_TEXT_DMA dma;
	PC88_DISPLAY_CLOCK_BINDING binding;

	if (!n80_crtc_state_binding(in, size, &binding)) {
		return FALSE;
	}
	/* Validate without committing. */
	return pc88_display_state_decode(&candidate, &dma, &binding, in, size) == PC88_STATE_OK;
}

BOOL n80_crtc_disp_state_load(const BYTE *in, UINT size) {
	return n80_crtc_state_decode(in, size) == PC88_STATE_OK;
}
