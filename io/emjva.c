/* Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "compiler.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "emjva.h"

_EMJVACFG emjvacfg = {FALSE, EMJVA_DEFAULT_SW1, EMJVA_DEFAULT_SW2};
BOOL emjva_enabled;
EMJ emjva;

/* 00ECh is also the VA's second-level kanji ROM address port (io/cgromva.c):
 * the board sees the write as well, so the earlier handler is chained. */
static IOOUT chained_00ec;

BOOL emjva_valid_sw2(UINT8 sw2) {
	switch (sw2) {
	case 0x4: /* EMS only */
	case 0x5: /* bank + EMS, 512 KB of main memory */
	case 0x6: /* bank + EMS, 384 KB */
	case 0x7: /* bank + EMS, 128 KB */
	case 0xc: /* EMS only, lever on */
	case 0xd:
		return TRUE;
	default:
		return FALSE;
	}
}

static void free_memory(void) {
	if (emjva.mem != NULL) {
		_MFREE(emjva.mem);
		emjva.mem = NULL;
	}
}

static void IOOUTCALL emjva_out(UINT port, REG8 dat) {
	emj_out(&emjva, (uint16_t)port, (uint8_t)dat);
}

static void IOOUTCALL emjva_out_00ec(UINT port, REG8 dat) {
	if (chained_00ec != NULL) {
		chained_00ec(port, dat);
	}
	emj_out(&emjva, (uint16_t)port, (uint8_t)dat);
}

static REG8 IOINPCALL emjva_inp(UINT port) {
	uint8_t dat = 0xff;

	emj_inp(&emjva, (uint16_t)port, &dat);
	return dat;
}

void emjva_set(void) {
	emjva_enabled = emjvacfg.enabled && emjva_valid_sw2(emjvacfg.sw2);
	emjva.r.sw1 = emjvacfg.sw1 & 0x0f;
	emjva.r.sw2 = emjvacfg.sw2 & 0x0f;
}

void emjva_reset(void) {
	emj_reset(&emjva, emjva.r.sw1, emjva.r.sw2);
	if (!emjva_enabled) {
		free_memory();
		return;
	}
	if (emjva.mem == NULL) {
		emjva.mem = (BYTE *)_MALLOC(EMJ_BYTES, "EMJ-4000");
		if (emjva.mem == NULL) {
			emjva_enabled = FALSE;
			return;
		}
		/* Power-on DRAM contents are undefined; start from zero. */
		ZeroMemory(emjva.mem, EMJ_BYTES);
	}
}

void emjva_bind(void) {
	UINT base;

	chained_00ec = NULL;
	if (!emjva_enabled) {
		return;
	}
	base = emj_port_base(&emjva);
	iocore_attachout(base, emjva_out);
	iocore_attachout(base + 1, emjva_out);
	iocore_attachout(base + 0x1000, emjva_out);
	iocore_attachout(base + 0x1001, emjva_out);
	iocore_attachinp(base, emjva_inp);
	iocore_attachinp(base + 1, emjva_inp);
	iocore_attachinp(base + 0x1000, emjva_inp);
	iocore_attachinp(base + 0x1001, emjva_inp);
	if (emj_bank_mode(&emjva)) {
		chained_00ec = iocore_getout(EMJ_PORT_BANK);
		iocore_attachout(EMJ_PORT_BANK, emjva_out_00ec);
		iocore_attachout(EMJ_PORT_BANKON, emjva_out);
	}
}

BOOL emjva_sysm(UINT32 address, BYTE **ptr) {
	uint8_t *p = NULL;

	if (!emjva_enabled || !emj_window(&emjva, address, &p)) {
		return FALSE;
	}
	*ptr = p;
	return TRUE;
}

BOOL emjva_bms(UINT32 address, BYTE **ptr) {
	uint8_t *p = NULL;

	if (!emjva_enabled) {
		return FALSE;
	}
	if (emj_bank(&emjva, address, &p)) {
		*ptr = p;
		return TRUE;
	}
	if (address >= pccore_mainram_limit()) {
		p = emj_fill(&emjva, address);
		if (p != NULL) {
			*ptr = p;
			return TRUE;
		}
	}
	return FALSE;
}

BOOL emjva_restore(BOOL enabled, const EMJREGS *regs, BYTE *memory) {
	free_memory();
	emjva_enabled = enabled;
	emjva.r = *regs;
	emjva.mem = memory;
	return TRUE;
}
