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
#ifndef VAEG_IO_EMJ_H
#define VAEG_IO_EMJ_H

/* M176: the Melco/Buffalo EMJ-4000 EMS board in a PC-88VA bus slot.
 * Register model and decoding: docs/modernization/emj.md, where the
 * parts not yet confirmed are marked as guesses. Plain C99, no emulator
 * headers, so that the unit test links it alone. */

#include <stdint.h>

enum {
	EMJ_PAGE_BYTES = 0x4000,
	EMJ_PAGES = 256, /* EMJ-4000: 4 MB */
	EMJ_BYTES = EMJ_PAGES * EMJ_PAGE_BYTES,
	EMJ_WINDOWS = 8,
	EMJ_PAGE_DECODE = 0x1ff, /* page bit 9 is not decoded */
	EMJ_MAP_ON = 0x8000,
	EMJ_PORT_BASE = 0x60ee, /* + board number (SW1) * 100h */
	EMJ_PORT_BANK = 0x00ec,
	EMJ_PORT_BANKON = 0x10ec,
	EMJ_BANK_BASE = 0x80000,
	EMJ_BANK_BYTES = 0x20000,
	EMJ_BANK_PAGES = EMJ_BANK_BYTES / EMJ_PAGE_BYTES,
	EMJ_SYSM_BASE = 0xa0000,
	EMJ_SYSM_END = 0xe0000
};

/* Live registers; saved with the board memory. */
typedef struct {
	uint8_t sw1;    /* SW1 BOARD NO. */
	uint8_t sw2;    /* SW2 FUNCTION SEL. */
	uint8_t sel;    /* window selected through 6nEEh */
	uint8_t bankon; /* last 10ECh write */
	uint8_t bank;   /* last 00ECh write */
	uint8_t pad[3];
	uint8_t winseg[EMJ_WINDOWS]; /* 6nEFh: segment high byte */
	uint16_t map[EMJ_WINDOWS];   /* 7nEEh (low) / 7nEFh (high) */
} EMJREGS;

typedef struct {
	EMJREGS r;
	uint8_t *mem; /* EMJ_BYTES, owned by the caller */
} EMJ;

#ifdef __cplusplus
extern "C" {
#endif

void emj_reset(EMJ *emj, uint8_t sw1, uint8_t sw2);
uint16_t emj_port_base(const EMJ *emj);
/* 1 if the switch setting gives bank memory at 80000h-9FFFFh. */
int emj_bank_mode(const EMJ *emj);
/* Lowest address the board fills up to A0000h in bank + EMS mode, or 0. */
uint32_t emj_fill_start(const EMJ *emj);
/* Ports 6nEEh, 6nEFh, 7nEEh, 7nEFh, 00ECh, 10ECh. */
void emj_out(EMJ *emj, uint16_t port, uint8_t dat);
/* Returns 1 and stores the byte if the board answers the port. */
int emj_inp(const EMJ *emj, uint16_t port, uint8_t *dat);
/* A0000h-DFFFFh as seen from the bus slot: returns 1 if a mapped window
 * covers the address; *ptr is the board byte or NULL (no memory there). */
int emj_window(const EMJ *emj, uint32_t address, uint8_t **ptr);
/* 80000h-9FFFFh with a board bank selected: as emj_window. */
int emj_bank(const EMJ *emj, uint32_t address, uint8_t **ptr);
/* Board memory behind fill address (bank 0, above main RAM), or NULL. */
uint8_t *emj_fill(const EMJ *emj, uint32_t address);

#ifdef __cplusplus
}
#endif

#endif
