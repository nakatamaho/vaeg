/*
 * memctrlva.c: PC-88VA memory control/memory switch
 */

#include "compiler.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "iocoreva.h"
#include "memoryva.h"
#include "sgp.h"
#include "va91.h"
#include "cpu/upd9002/memory.h"
#include "bkupmemva.h"
#include "sound.h"
#include "fmboard.h"
#include "cmt.h"
#include "n88boot.h"

// ---- I/O

static void IOOUTCALL memctrlva_o05c(UINT port, REG8 dat) {
	memoryva_88_plane = (UINT8)(port - 0x5c);
	(void)dat;
}

static REG8 IOINPCALL memctrlva_i05c(UINT port) {
	(void)port;
	return 0xf8 | (memoryva_88_plane < 3 ? (1 << memoryva_88_plane) : 0);
}

static void IOOUTCALL memctrlva_o034(UINT port, REG8 dat) {
	memoryva_88_alu.port034 = (UINT8)dat;
	(void)port;
}

static void IOOUTCALL memctrlva_o035(UINT port, REG8 dat) {
	memoryva_88_alu.port035 = (UINT8)dat;
	(void)port;
}

/*
 * The manuals list 34h/35h as output ports, but the VA ROM's text trap
 * handler saves them with IN and restores them with OUT around its V3-mode
 * work, so they must read back the last value written.
 */
static REG8 IOINPCALL memctrlva_i034(UINT port) {
	(void)port;
	return memoryva_88_alu.port034;
}

static REG8 IOINPCALL memctrlva_i035(UINT port) {
	(void)port;
	return memoryva_88_alu.port035;
}

/*
 * Extended RAM. The BNN manual and the technical manual print the page/bank
 * layout under E2h and WE/RE under E3h; PC-8801 software (X88000, and a
 * PC-8801MA2 loader traced here: E3h = 03h, then E2h = 11h) writes the bank
 * to E3h and RE/WE to E2h, so the port numbers follow the PC-8801. The read
 * of the RE/WE port is inverted, as both sources state. With more RAM than
 * the hardware takes (M216), E3h's further bits are bank bits too.
 */
static void IOOUTCALL memctrlva_o0e2(UINT port, REG8 dat) {
	memoryva_88_eram.mode = (UINT8)(dat & 0x11);
	(void)port;
}

static REG8 IOINPCALL memctrlva_i0e2(UINT port) {
	(void)port;
	if (memoryva_88_eram_banks == 0 && !np2cfg.vab_enable) {
		return 0xff; /* M216: no extended RAM */
	}
	return (REG8)(~memoryva_88_eram.mode);
}

static void IOOUTCALL memctrlva_o0e3(UINT port, REG8 dat) {
	memoryva_88_eram.bank = (UINT8)(dat & memoryva_88_eram_bank_mask());
	(void)port;
}

static REG8 IOINPCALL memctrlva_i0e3(UINT port) {
	(void)port;
	if (memoryva_88_eram_banks == 0 && !np2cfg.vab_enable) {
		return 0xff; /* M216: no extended RAM */
	}
	return (REG8)((~memoryva_88_eram_bank_mask() & 0xff) | memoryva_88_eram.bank);
}

/*
 * Dictionary ROM window. Not documented for the VA; a PC-8801MA2 loader
 * selects bank 0 with F0h, maps it with F1h = 00h and checks for 44h 10h at
 * C000h, which is how the VA2 dictionary ROM image begins.
 */
static void IOOUTCALL memctrlva_o0f0(UINT port, REG8 dat) {
	memoryva_88_dic.bank = (UINT8)(dat & 0x1f);
	(void)port;
}

static void IOOUTCALL memctrlva_o0f1(UINT port, REG8 dat) {
	memoryva_88_dic.enable = (UINT8)(dat & 0x01);
	(void)port;
}

static void IOOUTCALL memctrlva_o070(UINT port, REG8 dat) {
	memoryva_88_window = (UINT8)dat;
	(void)port;
}

static REG8 IOINPCALL memctrlva_i070(UINT port) {
	(void)port;
	return memoryva_88_window;
}

static void IOOUTCALL memctrlva_o078(UINT port, REG8 dat) {
	memoryva_88_window++;
	(void)port;
	(void)dat;
}

static void IOOUTCALL memctrlva_o071(UINT port, REG8 dat) {
	if (memoryva_pc8001 && memoryn80.model) {
		memoryn80.port71 = (UINT8)(dat & 1);
	}
	memoryva_88_xerom = dat & 1;
	(void)port;
}

static REG8 IOINPCALL memctrlva_i071(UINT port) {
	(void)port;
	return 0xfe | ((memoryva_pc8001 && memoryn80.model) ? memoryn80.port71 : memoryva_88_xerom);
}

static WORD n80_digital_color(REG8 color) {
	return (WORD)(((color & 1) ? 0x001f : 0) | ((color & 2) ? 0x03e0 : 0) |
	              ((color & 4) ? 0xfc00 : 0));
}

static void n80_mode_palette(void) {
	unsigned i;
	if (!memoryva_pc8001 || !memoryn80.model ||
	    (memoryn80.model == 2 && (memoryn80.port33 & 0x80)))
		return;
	/* N80 320-dot mode assigns three fixed colours and the 31h colour. */
	if (memoryn80.port31 & 0x10) {
		for (i = 0; i < 8; i++) {
			unsigned color = (i & 3) == 3 ? memoryn80.port31 >> 5 :
			                 ((i & 3) * 2 + ((memoryn80.port31 & 4) ? 1 : 0));
			videova.palette[i] = n80_digital_color(color);
		}
	} else if (memoryn80.port31 & 4) {
		for (i = 0; i < 8; i++)
			videova.palette[i] = n80_digital_color(i & 1 ? memoryn80.port31 >> 5 : 0);
	}
}

static void IOOUTCALL memctrlva_o_n80video(UINT port, REG8 dat) {
	if (n88boot_selected()) {
		n88boot_video_out(port, dat);
		return;
	}
	if (!memoryva_pc8001 || !memoryn80.model)
		return;
	if (port == 0x52 || port == 0x53)
		memoryn80_video[port - 0x52] = (UINT8)dat;
	else if (port >= 0x54 && port <= 0x5b)
		videova.palette[port - 0x54] = n80_digital_color(dat);
}

static void IOOUTCALL memctrlva_o033(UINT port, REG8 dat) {
	if (memoryva_pc8001 && memoryn80.model == 2) {
		const UINT8 changed = memoryn80.port33 ^ (UINT8)dat;
		const BYTE previous_mask = fmboard_getintmask();
		memoryn80.port33 = (UINT8)dat;
		fmboard_updateintmask(previous_mask);
		if (changed & 0x80)
			n80_mode_palette();
	}
	(void)port;
}

static REG8 IOINPCALL memctrlva_i033(UINT port) {
	(void)port;
	return memoryva_pc8001 && memoryn80.model == 2 ? (memoryn80.port33 & 0xde) : 0xff;
}

static void IOOUTCALL memctrlva_o031(UINT port, REG8 dat) {
	/*
	 * M114: on a PC-8001mkII bit 1 selects all RAM, bit 3 enables graphics,
	 * and bits 0, 2 and 4 are its own bank and graphics bits (X88000
	 * WriteIO_31_N80), not the 200-line, N/N88 ROM and colour bits of a
	 * PC-8801: keep N-BASIC and the 200-line display the PC-8001 family
	 * always has. M144a keeps the raw value for the independent N80 colour
	 * raster path; the translated value still serves the VA bootstrap bridge.
	 */
	if (memoryva_pc8001) {
		const UINT8 changed = memoryn80.port31 ^ (UINT8)dat;
		memoryn80.port31 = (UINT8)dat;
		if (changed & 0xf4)
			n80_mode_palette();
		dat = (REG8)((dat & 0x0a) | 0x05);
	}
	/* Retain all bits; only MMODE/RMODE affect the initial ROM overlay. */
	memoryva_88_port31 = (UINT8)dat;
	if (memoryva_88_mode) {
		/*
		 * BNN manual: port 31h bits PM00, GDEN0 and VW1 carry the names of
		 * GrRes (102h) bit 0 and GrMode (100h) bits 15 and 1, and BASIC
		 * writes them directly; treat them as aliases of those VA bits.
		 */
		/*
		 * Colour is always 200 lines on the PC-8801 and in the VA's V1/V2
		 * mode (maintainer decision, M206); only monochrome supports 400.
		 */
		videova.grmode = (WORD)((videova.grmode & ~0x8002) | ((dat & 0x08) ? 0x8000 : 0) |
		                        (((dat & 0x01) || (dat & 0x10)) ? 0x0002 : 0));
		videova.grres = (WORD)((videova.grres & ~0x0001) | ((dat & 0x10) ? 0x0001 : 0));
	}
	(void)port;
}

static void IOOUTCALL memctrlva_o152(UINT port, REG8 dat) {
	if (pccore.model_va == PCMODEL_VA1) {
		memoryva.rom0_bank = (dat & 0x0f);
		memoryva.rom1_bank = ((dat & 0xf0) >> 4);
	} else {
		memoryva.rom0_bank = ((dat & 0x40) >> 2) | (dat & 0x0f);
		memoryva.rom1_bank = ((dat & 0xb0) >> 4);
	}
	(void)port;
}

static void IOOUTCALL memctrlva_o153(UINT port, REG8 dat) {
	if ((dat & 0x0f) == 0x0f)
		TRACEOUT(("memctrlva: out %x %x %.4x:%.4x", port, dat, CPU_CS, CPU_IP));
	memoryva.sysm_bank = dat & 0x0f;
	memoryva_88_mode = (dat & 0x40) ? 0 : 1;
	cmt_mode_changed();
	fdc_trace_text("banktrace port=%03x val=%02x sysm_bank=%02x", port, dat, memoryva.sysm_bank);
	if ((dat ^ gactrlva.gmsp) & 0x10) {
		// Reset access state when GMSP changes between multi- and single-plane modes.
		gactrlva_reset();
		if (dat & 0x10) {
			sgp_reset();
		}
	}
	gactrlva.gmsp = dat & 0x10;
	(void)port;
}

static REG8 IOINPCALL memctrlva_i152(UINT port) {
	(void)port;
	if (pccore.model_va == PCMODEL_VA1) {
		return (memoryva.rom0_bank & 0x0f) | ((memoryva.rom1_bank & 0x0f) << 4);
	} else {
		return (memoryva.rom0_bank & 0x0f) | ((memoryva.rom0_bank & 0x10) << 2) |
		       ((memoryva.rom1_bank & 0x0b) << 4);
	}
}

static REG8 IOINPCALL memctrlva_i153(UINT port) {
	(void)port;
	return (memoryva.sysm_bank & 0x0f) | gactrlva.gmsp | (memoryva_88_mode ? 0 : 0x40);
}

static REG8 IOINPCALL memctrlva_i156(UINT port) {
	// Return the VA91 ROM-bank presence status on the shared bank-status port.
	REG8 dat = 0xff;
	dat = ~(~dat | ~va91_rombankstatus());
	return dat;
}

static void IOOUTCALL memctrlva_o180(UINT port, REG8 dat) {
	memoryva.dma_sysm_bank = dat & 0x8f;
}

static REG8 IOINPCALL memctrlva_i180(UINT port) {
	return memoryva.dma_sysm_bank;
}

static void IOOUTCALL memctrlva_o198(UINT port, REG8 dat) {
	memoryva.backupmem_wp = 1;
	(void)port;
}

static void IOOUTCALL memctrlva_o19a(UINT port, REG8 dat) {
	memoryva.backupmem_wp = 0;
	(void)port;
}

/*
 * M208: the DIP switches are what the PC-8801 code reads. The VA ROM that
 * runs beneath it (native mode, F000:1DE3 and F000:1E1A in 88 mode) reads
 * IN 30h/31h as the VA memory switches, so it keeps seeing them: with the
 * PC-8801 SW1-6 (DEL code) off, IN 30h bit 5 set gave it the wrong
 * colours (ZENON and DOOR DOOR without red).
 */
static BOOL dip_reader(void) {
	return (CPU_COMPAT_MODE == UPD9002_COMPAT_UPD70008) ? TRUE : FALSE;
}

static REG8 IOINPCALL memctrlva_i030(UINT port) {
	REG8 value = backupmem[0x1fc2];
	(void)port;
	if (memoryva_88_mode && memoryva_pc8001 && (memoryn80.model == 1 || memoryn80.model == 2)) {
		/* Startup switches are independent of live 33h mapping and of a
		 * pending frontend choice: bit 0 = non-N, bit 1 = non-SR. */
		const UINT8 mode = memoryva_n80_boot_selection();
		value = (value & 0xfc) | (mode == N80_BOOT_N ? 2 : mode == N80_BOOT_SR ? 1 : 3);
	}
	if (memoryva_pc8801 && !memoryva_pc8001 && dip_reader()) {
		value = pccore_88_dip_port(0x30, value); /* M207: DIP SW1 */
	}
	return value;
}

/*
 * IN 31h reads memory switch B1FC6h. M131 VA/VA2 hardware returns F9h in V1
 * and 79h in V2 for both H and S, so H/S must not mask it on the VA and the
 * stored switch is never changed. The PC-8801 family reports H in bit 6
 * (M203 PC-8801MA hardware: V1H F9h, V1S B9h); N88-BASIC sets port 32h to
 * 98h (S) or 88h (H) from it (ROM 3BF2h).
 */
static REG8 IOINPCALL memctrlva_i031(UINT port) {
	REG8 value = backupmem[0x1fc6];

	if (memoryva_pc8801 && !memoryva_pc8001 && pccore_88_standard() && !pccore_88_v1_only()) {
		value &= (REG8)~0x40;
	}
	if (memoryva_pc8801 && !memoryva_pc8001 && dip_reader()) {
		value = pccore_88_dip_port(0x31, value); /* M207: DIP SW2 */
	}
	return value;
}

/*
 * N mode (vaeg extension; see docs/modernization/v1v2-n-basic-mode.md).
 * With a user-supplied N-BASIC ROM and the N setting, the machine starts as
 * a PC-8801 in N mode: RMODE is set before the VA ROM hands off to
 * compatible code at 0000h, port 40h bit 3 lets the ROM enter V1/V2 without
 * a disk, and at the first compatible-mode entry the VA ROM's emulated port
 * 53h is put into the PC-8801 reset state (text on).
 */
static BOOL nmode_entry_pending;
static BOOL boot_search_skip_pending;
static BOOL speed_record_pending;
static BOOL pc_key_hidden;

BOOL memctrlva_nmode_active(void) {
	return ((np2cfg.boot_mode == BOOTMODE_N) && memoryva_n80_exist) ? TRUE : FALSE;
}

/*
 * TRUE from reset until the first compatible-mode entry when the boot mode
 * chooses V1/V2 or N (M111): port 40h bit 3 then reads 1, the original VA's
 * SW7 OFF, so the ROM skips its V3 boot search and enters V1/V2 (also the
 * VA2, which otherwise asks for a disk). N-88 BASIC still boots a disk in
 * drive 1. N-BASIC reads the same bit as "no disk unit" (00CBh) and then
 * skips its disk boot, so it must read 0 afterwards.
 */
BOOL memctrlva_nmode_boot_search(void) {
	return boot_search_skip_pending;
}

/*
 * M203: TRUE from reset until the first compatible-mode entry when a
 * PC-8801 model runs: the PC key (port 0Dh bit 2) then reads released.
 * The VA ROM reads it once at power-on (VA2 F000:13EA) and with it held
 * starts the VA's own setup in V3; a PC-8801 has no such setup there, so
 * the key must reach the PC-8801 instead.
 */
BOOL memctrlva_pc_key_hidden(void) {
	return pc_key_hidden;
}

/* Called after the ROMs are loaded (romva_initialize) at every reset. */
void memctrlva_nmode_reset(void) {
	speed_record_pending = TRUE;
	pc_key_hidden = memoryva_pc8801;
	nmode_entry_pending = memctrlva_nmode_active();
	boot_search_skip_pending = nmode_entry_pending || (np2cfg.boot_mode == BOOTMODE_V1V2);
	if (nmode_entry_pending) {
		memoryva_88_port31 = 0x04; /* RMODE: N-BASIC at 0000h-7FFFh */
	}
}

/*
 * Both VA ROMs start V1/V2 with port 148h bit 7 set (text off), keep that
 * value at 0040:00E8h, and clear bit 7 only when compatible code writes
 * port 53h with bit 0 clear (VA2 F000:1D9D, VA F000:1459). N-88 BASIC does;
 * N-BASIC, written for the PC-8001, never writes 53h, and a PC-8801 resets
 * 53h to 0. Clear bit 7 in both places once, as that reset would.
 */
void memctrlva_nmode_compat_entry(void) {
	/* Manual-RAM first boot can create a BIOS record after reset; the
	 * original VA never writes 1C6h. Reconcile it when entering 88 code,
	 * not on V3 BRKEM, and use the live/restored input rather than a pending
	 * menu choice. If firmware has not made a record yet, keep waiting. */
	if (speed_record_pending && memoryva_88_mode && backupmem[0x1fc8] == 0x4b &&
	    backupmem[0x1fc9] == 0x5a && backupmem[0x1fca] == 0x4d) {
		bkupmemva_sync_88speed(pccore_88_clock4());
		speed_record_pending = FALSE;
	}
	boot_search_skip_pending = FALSE;
	pc_key_hidden = FALSE;
	if (!nmode_entry_pending) {
		return;
	}
	nmode_entry_pending = FALSE;
	upd9002_mainram_write(0x4e8, (REG8)(upd9002_mainram_read(0x4e8) & 0x7f));
	iocore_out8(0x148, (REG8)(videova.txtmode & 0x7f));
	/* M114: a PC-8001 never writes port 31h; start at 200 lines. */
	if (memoryva_pc8001) {
		/* Select SR only at the one-shot bootstrap handoff and only with
		 * its complete ROM input. Later trap returns must not reset banks. */
		if (memoryn80.model == 2 && memoryn80_sr_present &&
		    memoryva_n80_boot_selection() == N80_BOOT_SR)
			memctrlva_o033(0x33, 0x80);
		memctrlva_o031(0x31, 0x00);
	}
}

// ---- I/F

void memctrlva_reset(void) {
	memoryva_88_port31 = 0;
	memoryva_88_xerom = 1;
	/* M144: 00h, as read in V3 mode after power-on on PC-88VA and PC-88VA2
	 * hardware (decision M2); V1/V2 N88-BASIC also reads 00h. */
	memoryva_88_window = 0x00;
	memoryva_88_plane = 3;
	ZeroMemory(&memoryva_88_alu, sizeof(memoryva_88_alu));
	ZeroMemory(&memoryva_88_eram, sizeof(memoryva_88_eram));
	(void)memoryva_88_eram_install(np2cfg.v1v2_eram_kb);
	memoryva_88_dic.bank = 0;
	memoryva_88_dic.enable = 1;
	memctrlva_o152(0, 0);
	memctrlva_o153(0, 0x41);
	memctrlva_o198(0, 0);
}

void memctrlva_bind(void) {
	UINT port;
	for (port = 0x52; port <= 0x5b; port++)
		iocore_attachout(port, memctrlva_o_n80video);
	iocore_attachout(0x031, memctrlva_o031);
	iocore_attachout(0x033, memctrlva_o033);
	iocore_attachinp(0x033, memctrlva_i033);
	iocore_attachout(0x05c, memctrlva_o05c);
	iocore_attachout(0x05d, memctrlva_o05c);
	iocore_attachout(0x05e, memctrlva_o05c);
	iocore_attachout(0x05f, memctrlva_o05c);
	iocore_attachinp(0x05c, memctrlva_i05c);
	iocore_attachout(0x034, memctrlva_o034);
	iocore_attachout(0x035, memctrlva_o035);
	iocore_attachinp(0x034, memctrlva_i034);
	iocore_attachinp(0x035, memctrlva_i035);
	iocore_attachout(0x0f0, memctrlva_o0f0);
	iocore_attachout(0x0f1, memctrlva_o0f1);
	iocore_attachout(0x0e2, memctrlva_o0e2);
	iocore_attachinp(0x0e2, memctrlva_i0e2);
	iocore_attachout(0x0e3, memctrlva_o0e3);
	iocore_attachinp(0x0e3, memctrlva_i0e3);
	iocore_attachout(0x070, memctrlva_o070);
	iocore_attachinp(0x070, memctrlva_i070);
	iocore_attachout(0x078, memctrlva_o078);
	iocore_attachout(0x071, memctrlva_o071);
	iocore_attachinp(0x071, memctrlva_i071);
	iocore_attachout(0x152, memctrlva_o152);
	iocore_attachout(0x153, memctrlva_o153);
	iocore_attachout(0x180, memctrlva_o180);
	iocore_attachout(0x198, memctrlva_o198);
	iocore_attachout(0x19a, memctrlva_o19a);

	iocore_attachinp(0x152, memctrlva_i152);
	iocore_attachinp(0x153, memctrlva_i153);
	iocore_attachinp(0x156, memctrlva_i156);
	iocore_attachinp(0x180, memctrlva_i180);

	iocore_attachinp(0x030, memctrlva_i030);
	iocore_attachinp(0x031, memctrlva_i031);
}
