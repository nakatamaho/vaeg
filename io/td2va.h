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
#ifndef VAEG_IO_TD2VA_H
#define VAEG_IO_TD2VA_H

/* M174: 2TD drives in the VA2/VA3 machine.
 *
 * Slot 0 is the VA3's internal drive (controller at 1E0h, IR5, DMA
 * channel 1); slot 1 is the external drive (1F0h, IR3, DMA channel 3).
 * TD2_Drives = 1 attaches slot 0 only (the VA3), 2 attaches both; with
 * both, the ROM makes the 1E0h unit BD0 (its only 2TD boot drive) and the
 * 1F0h unit BD1, so the internal drive stays BD0 when an external one is
 * added. Which unit is internal is a guess (docs/modernization/2td.md).
 * Only the VA2/VA3 ROM has the driver (INT B9h). */

#include "compiler.h"
#include "td2.h"

#ifndef DMACCALL
#define DMACCALL
#endif

enum {
	TD2VA_SLOTS = 2,
	TD2VA_SLOT_INTERNAL = 0,
	TD2VA_SLOT_EXTERNAL = 1
};

#ifdef __cplusplus
extern "C" {
#endif

/* controller state (a state-file section) */
extern TD2CTL td2va_ctl[TD2VA_SLOTS];

void td2va_reset(void);
void td2va_bind(void);

/* timer callbacks (registered for state files) */
struct _neventitem;
void td2va_event_int(struct _neventitem *item);
void td2va_event_ext(struct _neventitem *item);

/* number of attached drives in the current session (0-2) */
UINT td2va_drives(void);

/* media: TRUE on success; the image stays open for writing */
BOOL td2va_insert(UINT slot, const OEMCHAR *path);
void td2va_eject(UINT slot);
const OEMCHAR *td2va_path(UINT slot);
const char *td2va_media_name(UINT slot);
BOOL td2va_protected(UINT slot);

/* creates a blank (factory-state) 2TD image; FALSE if path exists */
BOOL td2va_create_blank(const OEMCHAR *path);

/* access lamp: non-zero while the drive is busy (decays per frame) */
UINT td2va_lamp(UINT slot);
void td2va_frame(void);

/* DMA glue (io/dmac.c) */
void DMACCALL td2va_dmaout_int(REG8 data);
REG8 DMACCALL td2va_dmain_int(void);
REG8 DMACCALL td2va_dmafunc_int(REG8 func);
void DMACCALL td2va_dmaout_ext(REG8 data);
REG8 DMACCALL td2va_dmain_ext(void);
REG8 DMACCALL td2va_dmafunc_ext(REG8 func);

#ifdef __cplusplus
}
#endif

#endif
