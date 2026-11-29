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

/* M176: the EMJ-4000 (io/emj.c) in the PC-88VA I/O and memory maps. */

#include "emj.h"

enum {
	EMJVA_DEFAULT_SW1 = 0x0,
	EMJVA_DEFAULT_SW2 = 0x5 /* bank + EMS for 512 KB of main memory */
};

typedef struct {
	BOOL enabled;
	UINT8 sw1;
	UINT8 sw2;
} _EMJVACFG;

#ifdef __cplusplus
extern "C" {
#endif

extern _EMJVACFG emjvacfg; /* the user's setting, applied at reset */
extern BOOL emjva_enabled; /* the live board */
extern EMJ emjva;

BOOL emjva_valid_sw2(UINT8 sw2);
void emjva_set(void);
void emjva_reset(void);
void emjva_bind(void);
/* Memory decoding. Each returns TRUE if the board answers the address;
 * *ptr is then the board byte or NULL (reads FFh, writes are lost). */
BOOL emjva_sysm(UINT32 address, BYTE **ptr);  /* A0000h-DFFFFh, bus slot */
BOOL emjva_bms(UINT32 address, BYTE **ptr);   /* 80000h-9FFFFh */
/* State save: the memory is allocated by emjva_reset/emjva_restore. */
BOOL emjva_restore(BOOL enabled, const EMJREGS *regs, BYTE *memory);

#ifdef __cplusplus
}
#endif

#endif
