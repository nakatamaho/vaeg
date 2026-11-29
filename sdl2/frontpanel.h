/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef VAEG_SDL2_FRONTPANEL_H
#define VAEG_SDL2_FRONTPANEL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
	FRONTPANEL_OFF = 0,
	FRONTPANEL_SIMPLE = 1 /* a slim bar of lamps (default) */
};

enum {
	FRONTPANEL_LOCK_KANA = 0,
	FRONTPANEL_LOCK_CAPS = 1
};

void frontpanel_set_modeled(UINT num, BOOL on);
void frontpanel_fdd_access(UINT drv);
/* M146: a SASI/SCSI block access; sxsi drives 0x00/0x01 are SASI1/SASI2. */
void frontpanel_hdd_access(UINT drv);
BOOL frontpanel_sasi_lit(UINT unit, UINT32 now);
void frontpanel_td2_access(UINT slot);
BOOL frontpanel_td2_lit(UINT slot, UINT32 now);
/* Raw latch for the shared mode classifier; renderers use mode_lit. */
BOOL frontpanel_raw_mode_lit(UINT num);
BOOL frontpanel_mode_lit(UINT num);
BOOL frontpanel_lock_lit(UINT lock);
BOOL frontpanel_drive_lit(UINT drv, UINT32 now);
BOOL frontpanel_drive_is_2hd(UINT drv);
enum {
	FRONTPANEL_SIMPLE_ROWS = 2,       /* M146: the SASI lamps on the second row */
	FRONTPANEL_SIMPLE_ROW_HEIGHT = 12 /* dots at scale 1 */
};

/* Height of the panel drawn across width pixels; 0 when it is turned off. */
int frontpanel_height(int width);
/* Scale of the simple bar for a window width (1 at 640). */
int frontpanel_simple_scale(int width);
/* Movie time, not host wall time. Minutes continue past 59/99. */
void frontpanel_recording_time(char *text, size_t size, uint64_t ticks, uint64_t clock);

#ifdef __cplusplus
}
#endif

#endif
