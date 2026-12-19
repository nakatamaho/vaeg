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
#include "mode_label.h"

#include <stdio.h>

VAEG_MODE_LABEL_FAMILY mode_label_family(int has_v2, int has_high) {
	if (!has_v2) {
		return VAEG_MODE_LABEL_V1_ONLY;
	}
	return has_high ? VAEG_MODE_LABEL_CLOCK : VAEG_MODE_LABEL_V1_HS;
}

int mode_label_has_hs(VAEG_MODE_LABEL_FAMILY family, int v1) {
	switch (family) {
	case VAEG_MODE_LABEL_V1_HS:
		return v1 != 0;
	case VAEG_MODE_LABEL_FULL_HS:
	case VAEG_MODE_LABEL_CLOCK:
		return 1;
	default:
		return 0;
	}
}

const char *mode_label_format(char *text, size_t size, VAEG_MODE_LABEL_FAMILY family, int v1,
                              int standard, int clock4) {
	int written;

	if ((text == NULL) || (size == 0)) {
		return text;
	}
	if (family == VAEG_MODE_LABEL_CLOCK) {
		written = snprintf(text, size, "%s (%s)", v1 ? (standard ? "V1S" : "V1H") : "V2",
		                   clock4 ? "4MHz" : "8MHz");
	} else if (family == VAEG_MODE_LABEL_FULL_HS) {
		/* M203: as the VA/VA2 setup names it, the speed in half-width kana. */
		written = snprintf(text, size, "%s %s", v1 ? "V1" : "V2", standard ? "標準" : "ﾊｲｽﾋﾟｰﾄﾞ");
	} else if (mode_label_has_hs(family, v1)) {
		written = snprintf(text, size, "%s%s", v1 ? "V1" : "V2", standard ? "S" : "H");
	} else {
		written = snprintf(text, size, "%s", v1 ? "V1" : "V2");
	}
	if ((written < 0) || ((size_t)written >= size)) {
		text[0] = '\0';
	}
	return text;
}
