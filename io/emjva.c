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

_EMJVACFG emjvacfg = {EMSVA_IO_NEC, EMJVA_DEFAULT_SW1};
UINT8 emsva_io;
EMJ emjva;

/* The EMS memory may be reallocated (reset, state load): follow it. */
static void follow_memory(void) {
	emjva.mem = CPU_EXTMEM;
	emjva.pages = (CPU_EXTMEM != NULL) ? (CPU_EXTMEMSIZE / EMJ_PAGE_BYTES) : 0;
}

BOOL emjva_active(void) {
	return (emsva_io == EMSVA_IO_EMJ) && (pccore.extmem != 0) && (CPU_EXTMEM != NULL);
}

static void IOOUTCALL emjva_out(UINT port, REG8 dat) {
	emj_out(&emjva, (uint16_t)port, (uint8_t)dat);
}

static REG8 IOINPCALL emjva_inp(UINT port) {
	uint8_t dat = 0xff;

	emj_inp(&emjva, (uint16_t)port, &dat);
	return dat;
}

void emjva_set(void) {
	emsva_io = (emjvacfg.io == EMSVA_IO_EMJ) ? EMSVA_IO_EMJ : EMSVA_IO_NEC;
	emjva.r.sw1 = emjvacfg.sw1 & 0x0f;
}

void emjva_reset(void) {
	emj_reset(&emjva, emjva.r.sw1);
	follow_memory();
}

void emjva_bind(void) {
	UINT base;

	follow_memory();
	if (!emjva_active()) {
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
}

BOOL emjva_sysm(UINT32 address, BYTE **ptr) {
	uint8_t *p = NULL;

	if (!emjva_active()) {
		return FALSE;
	}
	follow_memory();
	if (!emj_window(&emjva, address, &p)) {
		return FALSE;
	}
	*ptr = p;
	return TRUE;
}
