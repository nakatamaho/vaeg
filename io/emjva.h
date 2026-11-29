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
#ifndef VAEG_IO_EMJVA_H
#define VAEG_IO_EMJVA_H

/* M176: the EMS board's EMJ-compatible ports (io/emj.c) in the PC-88VA I/O
 * and memory maps. vaeg has one EMS board: its memory is the EMS memory
 * of the configured size (np2cfg.EXTMEM), and its I/O is either the
 * NEC-style ports 08E1h-08E9h (io/emsio.c) or these EMJ-style ports. */

#include "emj.h"

enum {
	EMSVA_IO_NEC = 0, /* 08E1h-08E9h, frame C0000h-CFFFFh */
	EMSVA_IO_EMJ = 1, /* 6nEEh-7nEFh, eight windows */
	EMJVA_DEFAULT_SW1 = 0x0
};

typedef struct {
	UINT8 io;  /* EMSVA_IO_*, applied at reset */
	UINT8 sw1; /* EMJ board number, applied at reset */
} _EMJVACFG;

#ifdef __cplusplus
extern "C" {
#endif

extern _EMJVACFG emjvacfg;
extern UINT8 emsva_io; /* the live board's I/O style */
extern EMJ emjva;

void emjva_set(void);
void emjva_reset(void);
void emjva_bind(void);
BOOL emjva_active(void);
/* A0000h-DFFFFh in the bus slot: TRUE if a window answers the address;
 * *ptr is then the board byte or NULL (reads FFh, writes are lost). */
BOOL emjva_sysm(UINT32 address, BYTE **ptr);

#ifdef __cplusplus
}
#endif

#endif
