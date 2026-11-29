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

/*
 * Front panel lamp state (vaeg M106): the FDD access lamps, lit while a
 * drive is accessed (red for 2D/2DD media, green for 2HD), the SASI1/SASI2
 * access lamps on a second row (M146), and the V1/V2/V3 mode lamps following port 1CDh. sdl2/scrnmng.c draws them as a slim bar
 * below the guest screen.
 */

#include "compiler.h"
#include "frontpanel.h"
#include "machine_status.h"
#include "np2.h"
#include "fdd/fddfile.h"
#include "machine/pccore.h"
#include "cpucore.h"
#include "iocore.h"

#include <SDL.h>

enum {
	FRONTPANEL_DRIVES = 2,
	FRONTPANEL_MODES = 3,
	FRONTPANEL_SASI = 2, /* SASI1 and SASI2 (sxsi drives 0x00, 0x01) */
	FRONTPANEL_TD2 = 2,  /* M174: 2TD internal and external */
	/* how long one sector access keeps the lamp lit */
	FRONTPANEL_ACCESS_MS = 120
};

static struct {
	BOOL mode_on[FRONTPANEL_MODES];
	UINT32 access_tick[FRONTPANEL_DRIVES];
	BOOL accessed[FRONTPANEL_DRIVES];
	UINT32 sasi_tick[FRONTPANEL_SASI];
	BOOL sasi_accessed[FRONTPANEL_SASI];
	UINT32 td2_tick[FRONTPANEL_TD2];
	BOOL td2_accessed[FRONTPANEL_TD2];
} panel;

void frontpanel_set_modeled(UINT num, BOOL on) {
	if (num < FRONTPANEL_MODES) {
		panel.mode_on[num] = on;
	}
}

void frontpanel_fdd_access(UINT drv) {
	if (drv < FRONTPANEL_DRIVES) {
		panel.access_tick[drv] = SDL_GetTicks();
		panel.accessed[drv] = TRUE;
	}
}

void frontpanel_hdd_access(UINT drv) {
	if (drv < FRONTPANEL_SASI) {
		panel.sasi_tick[drv] = SDL_GetTicks();
		panel.sasi_accessed[drv] = TRUE;
	}
}

BOOL frontpanel_sasi_lit(UINT unit, UINT32 now) {
	if ((unit >= FRONTPANEL_SASI) || !panel.sasi_accessed[unit]) {
		return FALSE;
	}
	return ((UINT32)(now - panel.sasi_tick[unit]) < FRONTPANEL_ACCESS_MS) ? TRUE : FALSE;
}

void frontpanel_td2_access(UINT slot) {
	if (slot < FRONTPANEL_TD2) {
		panel.td2_tick[slot] = SDL_GetTicks();
		panel.td2_accessed[slot] = TRUE;
	}
}

BOOL frontpanel_td2_lit(UINT slot, UINT32 now) {
	if ((slot >= FRONTPANEL_TD2) || !panel.td2_accessed[slot]) {
		return FALSE;
	}
	return ((UINT32)(now - panel.td2_tick[slot]) < FRONTPANEL_ACCESS_MS) ? TRUE : FALSE;
}

BOOL frontpanel_raw_mode_lit(UINT num) {
	return (num < FRONTPANEL_MODES) ? panel.mode_on[num] : FALSE;
}

BOOL frontpanel_mode_lit(UINT num) {
	const VAEG_MACHINE_MODE mode = machine_status_mode();

	return (num == 0 && mode == VAEG_MODE_V1) ||
	       (num == 1 && mode == VAEG_MODE_V2) ||
	       (num == 2 && mode == VAEG_MODE_V3);
}

/* M109: the KANA and CAPS lamps follow the guest's own lock state. In V3 the
 * BIOS keeps it in its shift-state byte 0040:06B0h (physical 00AB0h; bit 3
 * KANA, bit 2 CAPS; INT 82h AH=0Bh returns it). In V1/V2 that byte is not
 * used and the PC-8801 key matrix holds the locked key down: port 08h bit 5
 * (KANA) and port 0Ah bit 7 (CAPS), active low. Both checked in vaeg. */
BOOL frontpanel_lock_lit(UINT lock) {
	const BOOL v1v2 = machine_status_n_selected() || frontpanel_mode_lit(0) ||
	                  frontpanel_mode_lit(1);

	if (lock == FRONTPANEL_LOCK_KANA) {
		return v1v2 ? !(keybrd.keymap[0x08] & 0x20) : ((mem[0xab0] & 0x08) != 0);
	}
	if (lock == FRONTPANEL_LOCK_CAPS) {
		return v1v2 ? !(keybrd.keymap[0x0a] & 0x80) : ((mem[0xab0] & 0x04) != 0);
	}
	return FALSE;
}

BOOL frontpanel_drive_lit(UINT drv, UINT32 now) {
	if ((drv >= FRONTPANEL_DRIVES) || !panel.accessed[drv]) {
		return FALSE;
	}
	return ((UINT32)(now - panel.access_tick[drv]) < FRONTPANEL_ACCESS_MS) ? TRUE : FALSE;
}

BOOL frontpanel_drive_is_2hd(UINT drv) {
	const _FDDFILE *fdd;

	if (drv >= MAX_FDDFILE) {
		return FALSE;
	}
	fdd = &fddfile[drv];
	if (fdd->type == DISKTYPE_D88) {
		return (fdd->inf.d88.fdtype_major == DISKTYPE_2HD) ? TRUE : FALSE;
	}
	if (fdd->type == DISKTYPE_BETA) {
		return (fdd->inf.xdf.disktype == DISKTYPE_2HD) ? TRUE : FALSE;
	}
	return FALSE;
}

void frontpanel_recording_time(char *text, size_t size, uint64_t ticks, uint64_t clock) {
	const uint64_t seconds = (clock != 0u) ? ticks / clock : 0u;

	if (text == NULL || size == 0u) {
		return;
	}
	snprintf(text, size, "%02llu:%02u", (unsigned long long)(seconds / 60u),
	         (unsigned)(seconds % 60u));
}

int frontpanel_simple_scale(int width) {
	const int scale = (width + 320) / 640;

	return (scale < 1) ? 1 : scale;
}

int frontpanel_height(int width) {
	if ((np2oscfg.front_panel == FRONTPANEL_OFF) || (width <= 0)) {
		return 0;
	}
	/* two rows: drives/modes/REC/locks, then SASI1/SASI2 (M146) */
	return FRONTPANEL_SIMPLE_ROWS * FRONTPANEL_SIMPLE_ROW_HEIGHT * frontpanel_simple_scale(width) +
	       2 * frontpanel_simple_scale(width);
}
