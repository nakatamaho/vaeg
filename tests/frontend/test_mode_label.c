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
/* M195: PC-8801-family mode labels per model family.  Each failure prints a
 * stable code; the negative cases change one input of a passing case. */
#include <stdio.h>
#include <string.h>

#include "mode_label.h"

static int failures;

static void expect(const char *code, VAEG_MODE_LABEL_FAMILY family, int v1, int standard,
                   const char *expected) {
	char text[32];

	/* The clock follows H/S here; expect_clock() sets it apart (M203). */
	mode_label_format(text, sizeof(text), family, v1, standard, standard);
	if (strcmp(text, expected) != 0) {
		printf("%s: got \"%s\", expected \"%s\"\n", code, text, expected);
		failures++;
	}
}

static void expect_clock(const char *code, VAEG_MODE_LABEL_FAMILY family, int v1, int standard,
                         int clock4, const char *expected) {
	char text[32];

	mode_label_format(text, sizeof(text), family, v1, standard, clock4);
	if (strcmp(text, expected) != 0) {
		printf("%s: got \"%s\", expected \"%s\"\n", code, text, expected);
		failures++;
	}
}

static void expect_differs(const char *code, VAEG_MODE_LABEL_FAMILY family, int v1, int standard,
                           const char *passing) {
	char text[32];

	mode_label_format(text, sizeof(text), family, v1, standard, standard);
	if (strcmp(text, passing) == 0) {
		printf("%s: a mutated input still gave \"%s\"\n", code, text);
		failures++;
	}
}

int main(void) {
	char small[3];

	/* Families from the machine-table columns (v2, high). */
	if (mode_label_family(0, 0) != VAEG_MODE_LABEL_V1_ONLY ||
	    mode_label_family(1, 0) != VAEG_MODE_LABEL_V1_HS ||
	    mode_label_family(1, 1) != VAEG_MODE_LABEL_CLOCK) {
		printf("M195_MODE_FAMILY: wrong family for a (v2, high) pair\n");
		failures++;
	}

	/* PC-8801, mkII: V1 only, no S/H whatever the input. */
	expect("M195_V1_ONLY_S", VAEG_MODE_LABEL_V1_ONLY, 1, 1, "V1");
	expect("M195_V1_ONLY_H", VAEG_MODE_LABEL_V1_ONLY, 1, 0, "V1");
	/* mkIISR/TR/FR/MR: V1S, V1H and V2. */
	expect("M195_SR_V1S", VAEG_MODE_LABEL_V1_HS, 1, 1, "V1S");
	expect("M195_SR_V1H", VAEG_MODE_LABEL_V1_HS, 1, 0, "V1H");
	expect("M195_SR_V2", VAEG_MODE_LABEL_V1_HS, 0, 1, "V2");
	expect("M195_SR_V2_H", VAEG_MODE_LABEL_V1_HS, 0, 0, "V2");
	/* FH and later, PC-98DO: V1S/V1H/V2 with the clock vaeg runs. */
	expect("M195_CLOCK_V1S", VAEG_MODE_LABEL_CLOCK, 1, 1, "V1S (4MHz)");
	expect("M195_CLOCK_V1H", VAEG_MODE_LABEL_CLOCK, 1, 0, "V1H (8MHz)");
	expect("M195_CLOCK_V2_4", VAEG_MODE_LABEL_CLOCK, 0, 1, "V2 (4MHz)");
	expect("M195_CLOCK_V2_8", VAEG_MODE_LABEL_CLOCK, 0, 0, "V2 (8MHz)");
	/* M203: the FH's clock switch apart from H/S. */
	expect_clock("M203_CLOCK_V1S_8", VAEG_MODE_LABEL_CLOCK, 1, 1, 0, "V1S (8MHz)");
	expect_clock("M203_CLOCK_V1H_4", VAEG_MODE_LABEL_CLOCK, 1, 0, 1, "V1H (4MHz)");
	expect_clock("M203_CLOCK_V2_H_4", VAEG_MODE_LABEL_CLOCK, 0, 0, 1, "V2 (4MHz)");
	expect_clock("M203_CLOCK_V2_S_8", VAEG_MODE_LABEL_CLOCK, 0, 1, 0, "V2 (8MHz)");
	/* Other families ignore the clock. */
	expect_clock("M203_SR_V1S_CLOCK", VAEG_MODE_LABEL_V1_HS, 1, 1, 0, "V1S");
	expect_clock("M203_VA_CLOCK", VAEG_MODE_LABEL_FULL_HS, 1, 1, 0, "V1 標準");
	if (!mode_label_has_hs(VAEG_MODE_LABEL_CLOCK, 0)) {
		printf("M195_CLOCK_V2_ENTRIES: V2 lost its 4MHz/8MHz entries\n");
		failures++;
	}
	/* PC-88VA/VA2: the setup's names, the speed in half-width kana (M203). */
	expect("M203_FULL_V1_STANDARD", VAEG_MODE_LABEL_FULL_HS, 1, 1, "V1 標準");
	expect("M203_FULL_V1_HIGH", VAEG_MODE_LABEL_FULL_HS, 1, 0, "V1 ﾊｲｽﾋﾟｰﾄﾞ");
	expect("M203_FULL_V2_STANDARD", VAEG_MODE_LABEL_FULL_HS, 0, 1, "V2 標準");
	expect("M203_FULL_V2_HIGH", VAEG_MODE_LABEL_FULL_HS, 0, 0, "V2 ﾊｲｽﾋﾟｰﾄﾞ");
	{
		/* The longest label (27 bytes) fits the 32-byte buffers. */
		char text[28];
		mode_label_format(text, sizeof(text), VAEG_MODE_LABEL_FULL_HS, 0, 0, 0);
		if (strcmp(text, "V2 ﾊｲｽﾋﾟｰﾄﾞ") != 0) {
			printf("M203_FULL_LENGTH: the high-speed label needs more than 28 bytes\n");
			failures++;
		}
	}

	/* Single mutations of the passing "V1S" (V1_HS, v1, S). */
	expect_differs("M195_MUT_FAMILY", VAEG_MODE_LABEL_V1_ONLY, 1, 1, "V1S");
	expect_differs("M195_MUT_MODE", VAEG_MODE_LABEL_V1_HS, 0, 1, "V1S");
	expect_differs("M195_MUT_SPEED", VAEG_MODE_LABEL_V1_HS, 1, 0, "V1S");
	/* Single mutation of the passing "V2 (8MHz)": the VA family. */
	expect_differs("M195_MUT_CLOCK_FAMILY", VAEG_MODE_LABEL_FULL_HS, 0, 0, "V2 (8MHz)");

	/* A buffer too small for the label gives an empty string. */
	mode_label_format(small, sizeof(small), VAEG_MODE_LABEL_FULL_HS, 1, 1, 1);
	if (small[0] != '\0') {
		printf("M195_TRUNCATED: a truncated label was returned\n");
		failures++;
	}

	if (failures != 0) {
		return 1;
	}
	printf("mode labels: all checks passed\n");
	return 0;
}
