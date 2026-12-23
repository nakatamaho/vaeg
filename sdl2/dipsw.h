/*
 * Copyright (c) 2026 Nakata Maho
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
#ifndef VAEG_DIPSW_H
#define VAEG_DIPSW_H

/*
 * M207: DIP switches of the models that have them (PC-8001mkII/SR,
 * PC-8801 to mkIIMR, PC-88VA). Settings are kept per model as a bit mask:
 * bit n-1 is SW n (single-bank models) or SW1-n, and bit 16+n-1 is SW2-n;
 * a set bit is ON. DIPSW_UNSET selects the factory positions.
 */

#include "compiler.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DIPSW_UNSET 0xffffffffUL
#define DIPSW_MKII_SW17 (1u << 6)

enum {
	DIPSW_LIVE = 0,    /* read by the guest (IN 30h/31h), latched at reset */
	DIPSW_MONITOR,     /* the CRT 24/15 kHz switch: the モニタ setting */
	DIPSW_MODE,        /* chosen with the 起動 mode entries */
	DIPSW_UNSUPPORTED, /* not emulated yet */
	DIPSW_RESERVED     /* reserved by the maker */
};

enum {
	DIPSW_FACTORY_OFF = 0,
	DIPSW_FACTORY_ON,
	DIPSW_FACTORY_UNKNOWN
};

typedef struct {
	UINT8 bank;   /* 0: single bank (SWn), 1: SW1-n, 2: SW2-n */
	UINT8 number; /* n */
	UINT8 kind;
	UINT8 factory;
	SINT8 port_bit; /* DIPSW_LIVE: IN 30h/31h bit, or -1 for a non-port switch */
	const char *function;
	const char *on;
	const char *off;
	const char *note; /* shown with the ON/OFF meanings, or NULL */
} DIPSW_ITEM;

/* A jumper or selector with several positions (RS-232C baud rate, ...). */
#define DIPSW_JUMPER_UNKNOWN 0xff
typedef struct {
	const char *name;
	UINT8 kind;    /* DIPSW_MONITOR (options 15 kHz, 24 kHz) or DIPSW_UNSUPPORTED */
	UINT8 factory; /* option index, or DIPSW_JUMPER_UNKNOWN */
	UINT8 count;
	const char *const *options;
	const char *note;
} DIPSW_JUMPER;

typedef struct {
	const char *machine; /* extra/ machine name, or "PC-88VA" for the VA */
	const DIPSW_ITEM *items;
	UINT count;
	const DIPSW_JUMPER *jumpers;
	UINT jumper_count;
} DIPSW_MODEL;

const DIPSW_MODEL *dipsw_model(const char *machine);
UINT dipsw_model_count(void);
const DIPSW_MODEL *dipsw_model_at(UINT index);
UINT32 dipsw_item_mask(const DIPSW_ITEM *item);
UINT32 dipsw_factory(const DIPSW_MODEL *model);
/* The stored positions, or the factory ones; the モニタ setting decides a
 * DIPSW_MONITOR switch. */
UINT32 dipsw_stored(const DIPSW_MODEL *model); /* includes DIPSW_UNSET */
UINT32 dipsw_get(const DIPSW_MODEL *model);
void dipsw_set(const DIPSW_MODEL *model, UINT32 bits);
/* Jumper positions, 4 bits each in np2cfg.model_jumper[] (F = factory);
 * DIPSW_JUMPER_UNKNOWN when unset and the factory position is not known.
 * A DIPSW_MONITOR jumper follows the モニタ setting. */
UINT dipsw_jumper_get(const DIPSW_MODEL *model, UINT jumper);
void dipsw_jumper_set(const DIPSW_MODEL *model, UINT jumper, UINT position);
void dipsw_reset_factory(const DIPSW_MODEL *model);
/* Called at reset by the PC-8801 machine hook: the guest-visible switch
 * bits of IN 30h and IN 31h (applicable FALSE for models without them). */
void dipsw_apply_88(const char *machine);

#ifdef __cplusplus
}
#endif

#endif
