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

#include "emj.h"

#include <string.h>

void emj_reset(EMJ *emj, uint8_t sw1) {
	memset(&emj->r, 0, sizeof(emj->r));
	emj->r.sw1 = sw1 & 0x0f;
}

uint16_t emj_port_base(const EMJ *emj) {
	return (uint16_t)(EMJ_PORT_BASE + ((unsigned)emj->r.sw1 << 8));
}

unsigned emj_page_mask(const EMJ *emj) {
	return (emj->pages > 0x200) ? 0x3ff : 0x1ff;
}

void emj_out(EMJ *emj, uint16_t port, uint8_t dat) {
	const uint16_t base = emj_port_base(emj);
	uint16_t *map = &emj->r.map[emj->r.sel];

	if (port == base) {
		emj->r.sel = dat & (EMJ_WINDOWS - 1);
	} else if (port == (uint16_t)(base + 1)) {
		emj->r.winseg[emj->r.sel] = dat;
	} else if (port == (uint16_t)(base + 0x1000)) {
		*map = (uint16_t)((*map & 0xff00) | dat);
	} else if (port == (uint16_t)(base + 0x1001)) {
		*map = (uint16_t)((*map & 0x00ff) | ((uint16_t)dat << 8));
	}
}

int emj_inp(const EMJ *emj, uint16_t port, uint8_t *dat) {
	const uint16_t base = emj_port_base(emj);
	const uint16_t map = emj->r.map[emj->r.sel];

	if (port == base) {
		*dat = (uint8_t)(0x40 | (map & 0x38) | emj->r.sel);
	} else if (port == (uint16_t)(base + 1)) {
		*dat = (uint8_t)((emj->r.sw1 << 4) | EMJ_FUNCTION);
	} else if (port == (uint16_t)(base + 0x1000)) {
		*dat = (uint8_t)map;
	} else if (port == (uint16_t)(base + 0x1001)) {
		*dat = (uint8_t)(map >> 8);
	} else {
		return 0;
	}
	return 1;
}

int emj_window(const EMJ *emj, uint32_t address, uint8_t **ptr) {
	unsigned i;

	if ((address < EMJ_SYSM_BASE) || (address >= EMJ_SYSM_END)) {
		return 0;
	}
	for (i = 0; i < EMJ_WINDOWS; i++) {
		const uint32_t start = (uint32_t)emj->r.winseg[i] << 12;
		const uint16_t map = emj->r.map[i];
		unsigned page;

		if (!(map & EMJ_MAP_ON) || (address < start) ||
		    (address - start >= EMJ_PAGE_BYTES)) {
			continue;
		}
		page = map & emj_page_mask(emj);
		*ptr = ((page < emj->pages) && (emj->mem != NULL))
		           ? emj->mem + (uint32_t)page * EMJ_PAGE_BYTES + (address - start)
		           : NULL;
		return 1;
	}
	return 0;
}
