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
#include "compiler.h"
#include "machine_status.h"
#include "mode_label.h"
#include "gui/ui_text.h"
#include "np2info.h"
#include "bkupmemva.h"
#include "np2.h"
#include "extrarom.h"
#include "frontpanel.h"
#include "machine/pccore.h"
#include "memoryva.h"
#include "sysportva.h"
#include "sgp.h"
#include "io/videova.h"

#include <stdarg.h>

BOOL machine_status_n_selected(void) {
	/* This is the live N-ROM selector used by the VA memory mapping, not
	 * BOOTMODE_N (an internal startup route, also used for N80-family ROMs). */
	EXTRAROM_PROFILE profile;

	/* M216: PC88Behavior's BASIC calls into this bank; it is not N mode. */
	if (np2cfg.extra_machine[0] && extrarom_profile(np2cfg.extra_machine, &profile) &&
	    profile.compatible_rom) {
		return FALSE;
	}
	return memoryva_88_mode && memoryva_n80_exist && (memoryva_88_port31 & 0x04);
}

VAEG_MACHINE_MODE machine_status_mode(void) {
	EXTRAROM_PROFILE profile;
	UINT i, count = 0, selected = 0;

	if (machine_status_n_selected()) {
		if (memoryva_pc8001 && memoryn80.model == 2 && (memoryn80.port33 & 0x80))
			return VAEG_MODE_N80SR;
		if (extrarom_profile(np2cfg.extra_machine, &profile) &&
		    (profile.n_role == EXTRAROM_ROLE_N80_2 || profile.n_role == EXTRAROM_ROLE_N80_2SR)) {
			return VAEG_MODE_N_FAMILY;
		}
		return VAEG_MODE_N;
	}
	/* Prefer a valid one-hot hardware lamp latch. During reset, all three
	 * can be asserted; use the running memory domain and system-mode input. */
	for (i = 0; i < 3; i++) {
		if (frontpanel_raw_mode_lit(i)) {
			count++;
			selected = i;
		}
	}
	if (count == 1) {
		return selected == 0 ? VAEG_MODE_V1 : selected == 1 ? VAEG_MODE_V2 : VAEG_MODE_V3;
	}
	if (memoryva_88_mode) {
		return sysportva.modesw == 0xfffe ? VAEG_MODE_V1 : VAEG_MODE_V2;
	}
	return VAEG_MODE_V3;
}

void machine_status_get(VAEG_MACHINE_STATUS *status) {
	EXTRAROM_PROFILE profile;
	const char *name;
	const char *mode = "V3";
	char label[32];
	VAEG_MODE_LABEL_FAMILY family = VAEG_MODE_LABEL_FULL_HS;

	if (status == NULL)
		return;
	memset(status, 0, sizeof(*status));
	/* M174: the VA2 ROM drives the VA3's 2TD drives as well, so the two
	 * models are one in vaeg. */
	name = pccore.model_va == PCMODEL_VA1 ? "PC-88VA" : "PC-88VA2/3";
	if (np2cfg.extra_machine[0]) {
		name = extrarom_machine_name(np2cfg.extra_machine);
		if (name == NULL)
			name = "Unknown";
		/* M195: the labels this model has (V1; V1S/V1H and V2; or all four). */
		if (extrarom_profile(np2cfg.extra_machine, &profile))
			family = mode_label_family(profile.v2, profile.high);
	}
	snprintf(status->machine, sizeof(status->machine), "%s", extrarom_display_name(name));
	status->has_sgp = strcmp(name, "PC-88VA") == 0 || strcmp(name, "PC-88VA2/3") == 0;
	status->compatible = memoryva_88_mode != 0;
	status->mode_id = machine_status_mode();
	switch (status->mode_id) {
	case VAEG_MODE_V1:
	case VAEG_MODE_V2:
		mode = mode_label_format(label, sizeof(label), family, status->mode_id == VAEG_MODE_V1,
		                         pccore_88_standard(), pccore_88_clock4());
		break;
	case VAEG_MODE_N:
		mode = "N";
		break;
	case VAEG_MODE_N80:
		mode = "N80";
		break;
	case VAEG_MODE_N80SR:
		mode = "N80SR";
		break;
	case VAEG_MODE_N_FAMILY:
		mode = extrarom_profile(np2cfg.extra_machine, &profile) &&
		               profile.n_role == EXTRAROM_ROLE_N80_2
		           ? "N/N80"
		           : "N/N80/N80SR";
		break;
	default:
		break;
	}
	snprintf(status->mode, sizeof(status->mode), "%s", mode);
	status->cpu_multiple = pccore_cpu_multiple();
	status->cpu_speed = pccore_cpu_speed();
	status->base_hz = pccore.baseclock * PCCORE_STANDARD_MULTIPLE;
	/* The PC-8001 family has no H/S input (M147). */
	if (status->compatible && pccore_88_clock4() && !memoryva_pc8001)
		status->base_hz /= 2;
	status->cpu_hz =
	    (UINT32)((UINT64)(status->compatible ? pccore_compat_cpu_clock() : pccore_cpu_clock()) *
	             status->cpu_speed / 100);
	status->sgp_hz = status->has_sgp ? sgp_effective_clock() : 0;
}

/* M195: hands the About text the model's name, its running mode and the
 * mode stored for the next reset, in that model's labels. */
void machine_status_publish_info(void) {
	EXTRAROM_PROFILE profile;
	VAEG_MACHINE_STATUS status;
	VAEG_MODE_LABEL_FAMILY family = VAEG_MODE_LABEL_FULL_HS;
	char next[32];
	char running[64];
	char *close;
	UINT wait;

	machine_status_get(&status);
	/* M198: the FH and later also name their memory-wait setting
	 * ("V2 (8MHz, memory wait off)"); About moves it after "mode". */
	snprintf(running, sizeof(running), "%s", ui_text(status.mode));
	wait = pccore_88_memory_wait();
	if (wait != PCCORE_88_MEMWAIT_NONE) {
		const char *state = wait == PCCORE_88_MEMWAIT_ON ? "on" : "off";
		close = strrchr(running, ')');
		if (close != NULL) {
			snprintf(close, sizeof(running) - (size_t)(close - running), ", memory wait %s)",
			         state);
		} else {
			snprintf(running + strlen(running), sizeof(running) - strlen(running),
			         " (memory wait %s)", state);
		}
	}
	if (np2cfg.extra_machine[0] && extrarom_profile(np2cfg.extra_machine, &profile))
		family = mode_label_family(profile.v2, profile.high);
	if (np2cfg.boot_mode == BOOTMODE_N)
		next[0] = '\0'; /* the core writes N and whether the ROM exists */
	else
		mode_label_format(next, sizeof(next), family, bkupmemva_get_88v1() != FALSE,
		                  np2cfg.v1v2_standard != 0, pccore_88_clock4_setting());
	np2info_set_mode_labels(status.machine, running, ui_text(next));
}

BOOL machine_status_layout(int window_height, int drawable_height, int status_height,
                           int lamp_height, int *top, int *inset) {
	SINT64 pixels;

	if (window_height <= 0 || drawable_height <= 0 || status_height < 0 || lamp_height < 0 ||
	    top == NULL || inset == NULL)
		return FALSE;
	pixels = ((SINT64)status_height * drawable_height + window_height - 1) / window_height;
	pixels += lamp_height;
	if (pixels > drawable_height)
		pixels = drawable_height;
	*inset = (int)pixels;
	*top = window_height - (int)((pixels * window_height + drawable_height - 1) / drawable_height);
	return TRUE;
}

void machine_status_clock(char *text, size_t size, UINT32 hz) {
	if (hz >= 1000000) {
		snprintf(text, size, "%uMHz", (unsigned)((hz + 500000ULL) / 1000000));
	} else {
		/* Do not display zero MHz for intentionally slow configurations. */
		const UINT32 rounded = (hz + 500) / 1000;
		snprintf(text, size, "%u.%03uMHz", (unsigned)(rounded / 1000), (unsigned)(rounded % 1000));
	}
}

BOOL machine_status_clock_settings(UINT mhz, BOOL standard, UINT *multiple, UINT *speed) {
	UINT factor, percent;

	if (multiple == NULL || speed == NULL || mhz < 2 || (mhz & 1))
		return FALSE;
	/* The S compatible domain has a 1.9968 MHz base; H/native 3.9936.
	 * Half an odd multiplier expresses 2, 6 and 10 MHz without rounding
	 * the speed slider or changing the peripheral clock. */
	factor = standard ? mhz / 2 : ((mhz & 2) ? mhz / 2 : mhz / 4);
	percent = !standard && (mhz & 2) ? 50 : 100;
	if (!pccore_cpu_multiple_valid(factor))
		return FALSE;
	*multiple = factor;
	*speed = percent;
	return TRUE;
}

static void status_append(char *text, size_t size, const char *format, ...) {
	const size_t used = strlen(text);
	va_list args;

	if (used >= size)
		return;
	va_start(args, format);
	vsnprintf(text + used, size - used, format, args);
	va_end(args);
}

void machine_status_speed_line(char *text, size_t size, const VAEG_MACHINE_STATUS *status,
                               UINT flags, UINT32 draw_fps, UINT32 frames,
                               const VAEG_RUNTIME_SPEED *speed, BOOL accelerated, BOOL paused,
                               UINT compact) {
	char clock[32];
	if (text == NULL || size == 0 || status == NULL || speed == NULL)
		return;
	if (!accelerated && !paused && compact == 0) {
		machine_status_line(text, size, status, flags, draw_fps, frames);
		return;
	}
	text[0] = '\0';
	if (compact < 2)
		snprintf(text, size, "%s | %s", status->machine, ui_text(status->mode));
	if ((flags & VAEG_DISPINFO_CPU_CLOCK) && compact < 3) {
		machine_status_clock(clock, sizeof(clock), status->cpu_hz);
		status_append(text, size, "%sCPU %s", text[0] ? " | " : "", clock);
		if (accelerated && !paused && speed->valid && compact == 0)
			status_append(text, size, ui_text(" → 約%.1fMHz相当"), speed->equivalent_mhz);
	}
	if (paused)
		status_append(text, size, ui_text("%s一時停止"), text[0] ? " | " : "");
	else if (accelerated) {
		if (speed->valid)
			status_append(text, size, ui_text("%s▶▶ %.1f倍"), text[0] ? " | " : "", speed->speed);
		else
			status_append(text, size, ui_text("%s▶▶ 計測中"), text[0] ? " | " : "");
	}
	if ((flags & VAEG_DISPINFO_SGP_CLOCK) && status->has_sgp && compact == 0) {
		machine_status_clock(clock, sizeof(clock), status->sgp_hz);
		status_append(text, size, "%sSGP %s", text[0] ? " | " : "", clock);
	}
	if (flags & VAEG_DISPINFO_FPS) {
		if (paused)
			status_append(text, size, ui_text("%s描画 -- FPS"), text[0] ? " | " : "");
		else
			status_append(text, size, ui_text("%s描画 %u.%u FPS"), text[0] ? " | " : "",
			              (unsigned)(draw_fps / 10), (unsigned)(draw_fps % 10));
	}
	if ((flags & VAEG_DISPINFO_FRAME) && compact == 0)
		status_append(text, size, " | FRAME %u", (unsigned)frames);
	if (!text[0])
		snprintf(text, size, "%s", ui_text(status->mode));
}

void machine_status_line(char *text, size_t size, const VAEG_MACHINE_STATUS *status, UINT flags,
                         UINT32 fps_tenths, UINT32 frames) {
	char clock[32];

	if (text == NULL || size == 0 || status == NULL)
		return;
	snprintf(text, size, "%s | %s", status->machine, ui_text(status->mode));
	if (flags & VAEG_DISPINFO_CPU_CLOCK) {
		machine_status_clock(clock, sizeof(clock), status->cpu_hz);
		status_append(text, size, " | CPU %s", clock);
	}
	if ((flags & VAEG_DISPINFO_SGP_CLOCK) && status->has_sgp) {
		machine_status_clock(clock, sizeof(clock), status->sgp_hz);
		status_append(text, size, " | SGP %s", clock);
	}
	status_append(text, size, " | CRT %s",
	              videova_hsyncmode() == VIDEOVA_24_8KHZ ? "24kHz" : "15kHz");
	if (flags & VAEG_DISPINFO_FPS) {
		status_append(text, size, " | %u.%uFPS", (unsigned)(fps_tenths / 10),
		              (unsigned)(fps_tenths % 10));
	}
	if (flags & VAEG_DISPINFO_FRAME) {
		status_append(text, size, " | FRAME %u", (unsigned)frames);
	}
}
