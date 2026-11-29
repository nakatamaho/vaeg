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

/* M176: the EMJ-4000 register and decoding model (io/emj.c) against the
 * values recorded in docs/modernization/emj.md. Synthetic data only. */

#include "emj.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond)                                                                   \
	do {                                                                              \
		if (!(cond)) {                                                                \
			fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                                               \
		}                                                                             \
	} while (0)

static uint8_t inb(const EMJ *emj, uint16_t port) {
	uint8_t dat = 0xff;
	CHECK(emj_inp(emj, port, &dat));
	return dat;
}

static void outw(EMJ *emj, uint16_t port, uint16_t dat) {
	emj_out(emj, port, (uint8_t)dat);
	emj_out(emj, (uint16_t)(port + 1), (uint8_t)(dat >> 8));
}

static void test_ports(EMJ *emj) {
	uint8_t dat;
	static const uint16_t maps[] = {0x0000, 0x8000, 0x8001, 0x8002, 0x8004, 0x8007, 0x8008, 0x8010,
	                                0x8040, 0x8080, 0x8100, 0x8200, 0x80ff, 0x0001, 0x0007, 0x01ff,
	                                0x4000};
	static const uint8_t reads[] = {0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x48, 0x50,
	                                0x40, 0x40, 0x40, 0x40, 0x78, 0x40, 0x40, 0x78, 0x40};
	static const uint16_t power_on[8] = {0x0000, 0x00ff, 0x00ff, 0x00ff,
	                                     0x0018, 0x00ff, 0x0018, 0x0018};
	static const uint8_t select_reads[8] = {0x40, 0x79, 0x7a, 0x7b, 0x5c, 0x7d, 0x5e, 0x5f};
	unsigned i;

	emj_reset(emj, 0, 5);
	CHECK(emj_port_base(emj) == 0x60ee);
	CHECK(inb(emj, 0x60ef) == 0x05);
	CHECK(!emj_inp(emj, 0x61ef, &dat));
	CHECK(!emj_inp(emj, 0x00ec, &dat));
	emj_reset(emj, 3, 4);
	CHECK(emj_port_base(emj) == 0x63ee);
	CHECK(inb(emj, 0x63ef) == 0x34);

	/* 6nEEh after selecting each window, from arbitrary map contents. */
	emj_reset(emj, 0, 5);
	memcpy(emj->r.map, power_on, sizeof(power_on));
	for (i = 0; i < 8; i++) {
		emj_out(emj, 0x60ee, (uint8_t)i);
		CHECK(inb(emj, 0x60ee) == select_reads[i]);
	}
	/* 7nEEh words on window 0: read back whole, 6nEEh follows bits 5-3. */
	emj_out(emj, 0x60ee, 0);
	for (i = 0; i < sizeof(maps) / sizeof(maps[0]); i++) {
		outw(emj, 0x70ee, maps[i]);
		CHECK(inb(emj, 0x70ee) == (uint8_t)maps[i]);
		CHECK(inb(emj, 0x70ef) == (uint8_t)(maps[i] >> 8));
		CHECK(inb(emj, 0x60ee) == reads[i]);
	}
	/* 7nEFh alone is a byte latch (00h/FFh read back). */
	emj_out(emj, 0x70ef, 0x00);
	CHECK(inb(emj, 0x70ef) == 0x00);
	emj_out(emj, 0x70ef, 0xff);
	CHECK(inb(emj, 0x70ef) == 0xff);
}

static void test_windows(EMJ *emj) {
	uint8_t *p = NULL;

	emj_reset(emj, 0, 5);
	emj_out(emj, 0x60ee, 0);
	emj_out(emj, 0x60ef, 0xc0);
	CHECK(!emj_window(emj, 0xc0000, &p)); /* unmapped */
	outw(emj, 0x70ee, 0x8040);
	CHECK(emj_window(emj, 0xc0000, &p) && p == emj->mem + 0x40 * EMJ_PAGE_BYTES);
	CHECK(emj_window(emj, 0xc3fff, &p) && p == emj->mem + 0x41 * EMJ_PAGE_BYTES - 1);
	CHECK(!emj_window(emj, 0xc4000, &p));
	CHECK(!emj_window(emj, 0xbffff, &p));
	outw(emj, 0x70ee, 0x8240); /* page bit 9 not decoded */
	CHECK(emj_window(emj, 0xc0000, &p) && p == emj->mem + 0x40 * EMJ_PAGE_BYTES);
	outw(emj, 0x70ee, 0x8100); /* beyond 4 MB: no memory */
	CHECK(emj_window(emj, 0xc0000, &p) && p == NULL);
	outw(emj, 0x70ee, 0x80ff);
	CHECK(emj_window(emj, 0xc0000, &p) && p == emj->mem + 0xff * EMJ_PAGE_BYTES);
	/* Window 3 at D4000h. */
	emj_out(emj, 0x60ee, 3);
	emj_out(emj, 0x60ef, 0xd4);
	outw(emj, 0x70ee, 0x8001);
	CHECK(emj_window(emj, 0xd5000, &p) && p == emj->mem + EMJ_PAGE_BYTES + 0x1000);
	/* Outside A0000h-DFFFFh nothing is decoded. */
	emj_out(emj, 0x60ef, 0x90);
	CHECK(!emj_window(emj, 0x90000, &p));
	/* Two pages hold distinct data. */
	emj_out(emj, 0x60ee, 0);
	outw(emj, 0x70ee, 0x8040);
	CHECK(emj_window(emj, 0xc0000, &p) && p);
	memcpy(p, "EMJa", 4);
	outw(emj, 0x70ee, 0x8041);
	CHECK(emj_window(emj, 0xc0000, &p) && p);
	memcpy(p, "EMJb", 4);
	outw(emj, 0x70ee, 0x8040);
	CHECK(emj_window(emj, 0xc0000, &p) && p && !memcmp(p, "EMJa", 4));
}

static void test_banks(EMJ *emj) {
	uint8_t *p = NULL;

	emj_reset(emj, 0, 5);
	CHECK(emj_bank_mode(emj));
	CHECK(!emj_bank(emj, 0x80000, &p));
	emj_out(emj, 0x10ec, 0xff);
	emj_out(emj, 0x00ec, 0x08);
	/* Bank 8: 8000:0000 is page 40h, 8400:0000 page 41h. */
	CHECK(emj_bank(emj, 0x80000, &p) && p == emj->mem + 0x40 * EMJ_PAGE_BYTES);
	CHECK(emj_bank(emj, 0x84000, &p) && p == emj->mem + 0x41 * EMJ_PAGE_BYTES);
	CHECK(emj_bank(emj, 0x9ffff, &p) && p == emj->mem + 0x48 * EMJ_PAGE_BYTES - 1);
	CHECK(!emj_bank(emj, 0x7ffff, &p));
	CHECK(!emj_bank(emj, 0xa0000, &p));
	emj_out(emj, 0x00ec, 0x48); /* bank 48h = page 240h = page 40h */
	CHECK(emj_bank(emj, 0x80000, &p) && p == emj->mem + 0x40 * EMJ_PAGE_BYTES);
	emj_out(emj, 0x00ec, 0x20); /* page 100h: no memory */
	CHECK(emj_bank(emj, 0x80000, &p) && p == NULL);
	emj_out(emj, 0x10ec, 0x00);
	emj_out(emj, 0x00ec, 0x00);
	CHECK(!emj_bank(emj, 0x80000, &p));
	/* Fill: bank 0, the board's own address. */
	CHECK(emj_fill(emj, 0x80000) == emj->mem + 0x80000);
	CHECK(emj_fill(emj, 0x9ffff) == emj->mem + 0x9ffff);
	CHECK(emj_fill(emj, 0x7ffff) == NULL);
	CHECK(emj_fill(emj, 0xa0000) == NULL);
	/* EMS only: no bank, no fill. */
	emj_reset(emj, 1, 4);
	CHECK(!emj_bank_mode(emj));
	emj_out(emj, 0x10ec, 0xff);
	emj_out(emj, 0x00ec, 0x08);
	CHECK(!emj_bank(emj, 0x80000, &p));
	CHECK(emj_fill(emj, 0x80000) == NULL);
}

int main(void) {
	EMJ emj;

	memset(&emj, 0, sizeof(emj));
	emj.mem = (uint8_t *)calloc(1, EMJ_BYTES);
	if (emj.mem == NULL) {
		return 2;
	}
	test_ports(&emj);
	test_windows(&emj);
	test_banks(&emj);
	free(emj.mem);
	if (failures) {
		fprintf(stderr, "vaeg_emj: %d failure(s)\n", failures);
		return 1;
	}
	puts("vaeg_emj: ok");
	return 0;
}
