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
#ifndef VAEG_SDL2_MODE_LABEL_H
#define VAEG_SDL2_MODE_LABEL_H

#include <stddef.h>

/* M195: the label of a PC-8801-family BASIC mode on a given model.
 *
 * The model's columns decide which labels exist:
 * - no V2 (PC-8801, mkII): "V1" only, without S/H;
 * - V2 without the H/S setting (mkIISR, TR, FR, MR): V1 carries S/H
 *   ("V1S", "V1H") and V2 has none ("V2"), since V2 always runs fast;
 * - FH and later, PC-98DO: the modes are "V1S", "V1H" and "V2" (V2 has no
 *   S/H), each at the clock switch's 4 or 8 MHz, so each label names that
 *   clock: "V1S (4MHz)", "V1S (8MHz)", "V1H (4MHz)", "V1H (8MHz)",
 *   "V2 (4MHz)", "V2 (8MHz)" (maintainer, 2026-12-07; the clock apart from
 *   H/S, M203 2026-12-19);
 * - PC-88VA/VA2, whose own speed switch covers V2 too: named as the VA/VA2
 *   setup does, "V1 標準", "V1 ﾊｲｽﾋﾟｰﾄﾞ", "V2 標準", "V2 ﾊｲｽﾋﾟｰﾄﾞ", the speed in
 *   half-width kana (UTF-8, at most 27 bytes; maintainer, 2026-12-19).
 * The PC-8801 labels are written without a space ("V1S"; maintainer,
 * 2026-12-07).
 * The label only describes the mode; it does not change how vaeg runs it. */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	VAEG_MODE_LABEL_V1_ONLY = 0, /* no V2, no S/H */
	VAEG_MODE_LABEL_V1_HS = 1,   /* S/H on V1 only */
	VAEG_MODE_LABEL_FULL_HS = 2, /* standard/high speed on V1 and V2 (PC-88VA/VA2) */
	VAEG_MODE_LABEL_CLOCK = 3    /* V1S/V1H/V2 with the clock (FH and later) */
} VAEG_MODE_LABEL_FAMILY;

/* The family of a model from its machine-table columns. */
VAEG_MODE_LABEL_FAMILY mode_label_family(int has_v2, int has_high);

/* Whether `family` has an S entry and an H entry for the given mode. */
int mode_label_has_hs(VAEG_MODE_LABEL_FAMILY family, int v1);

/* Writes the label of V1 (v1 != 0) or V2 at `standard` (S) or H and, for
 * the FH and later, at 4 MHz (clock4) or 8 MHz into text and returns text;
 * an empty string when size is too small. */
const char *mode_label_format(char *text, size_t size, VAEG_MODE_LABEL_FAMILY family, int v1,
                              int standard, int clock4);

#ifdef __cplusplus
}
#endif

#endif
