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

/* M164: the --printer-pdf command-line option (sdl2/cliopts.c). */

#include <stdio.h>
#include <string.h>

#include "cliopts.h"

BOOL vaeg_sound_rate_valid(UINT rate) {
	return (rate == 11025u || rate == 22050u || rate == 44100u) ? TRUE : FALSE;
}

BOOL vaeg_sound_buffer_valid(UINT milliseconds) {
	return (milliseconds >= 40u && milliseconds <= 1000u) ? TRUE : FALSE;
}

BOOL pccore_cpu_multiple_valid(UINT multiple) {
	return (multiple >= 1u && multiple <= 32u) ? TRUE : FALSE;
}

BOOL sgp_speed_multiplier_valid(UINT multiple) {
	return (multiple >= 1u && multiple <= 16u) ? TRUE : FALSE;
}

static unsigned failures;

#define CHECK(code, cond)                                                                          \
	do {                                                                                           \
		if (!(cond)) {                                                                             \
			printf("FAIL %s (%s:%d)\n", code, __FILE__, __LINE__);                                 \
			failures++;                                                                            \
		}                                                                                          \
	} while (0)

#define PARSE(args, options, error)                                                                \
	vaeg_cli_parse((int)(sizeof(args) / sizeof(args[0])), (args), (options), (error), sizeof(error))

int main(void) {
	VAEG_CLI_OPTIONS options;
	char error[256];
	char *valid[] = {"vaeg", "--printer-pdf", "print.pdf", "--printer-out", "raw.prn"};
	char *missing[] = {"vaeg", "--printer-pdf"};
	char *same_raw[] = {"vaeg", "--printer-pdf", "x.pdf", "--printer-out", "x.pdf"};
	char *same_serial_out[] = {"vaeg", "--printer-pdf", "x.pdf", "--serial-out", "x.pdf"};
	char *same_serial_in[] = {"vaeg", "--serial-in", "x.pdf", "--printer-pdf", "x.pdf"};
	char *paper_a4[] = {"vaeg", "--printer-paper", "a4"};
	char *paper_c15[] = {"vaeg", "--printer-paper", "c15"};
	char *paper_a3[] = {"vaeg", "--printer-paper", "a3"};
	char *paper_upper_a4[] = {"vaeg", "--printer-paper", "A4"};
	char *paper_upper_c15[] = {"vaeg", "--printer-paper", "C15"};
	char *paper_a4x[] = {"vaeg", "--printer-paper", "A4X"};
	char *paper_missing[] = {"vaeg", "--printer-paper"};

	CHECK("M164_CLI_VALID", PARSE(valid, &options, error) == SUCCESS);
	CHECK("M164_CLI_PATH", (options.printer_pdf != NULL) &&
	                           (strcmp(options.printer_pdf, "print.pdf") == 0) &&
	                           (strcmp(options.printer_out, "raw.prn") == 0));
	CHECK("M164_CLI_MISSING", PARSE(missing, &options, error) != SUCCESS);
	CHECK("M164_CLI_SAME_RAW", (PARSE(same_raw, &options, error) != SUCCESS) &&
	                               (strstr(error, "--printer-pdf must be distinct") != NULL));
	CHECK("M164_CLI_SAME_SERIAL_OUT",
	      (PARSE(same_serial_out, &options, error) != SUCCESS) &&
	          (strstr(error, "--printer-pdf must be distinct") != NULL));
	CHECK("M164_CLI_SAME_SERIAL_IN", (PARSE(same_serial_in, &options, error) != SUCCESS) &&
	                                     (strstr(error, "--serial-in must be distinct") != NULL));
	CHECK("M164_CLI_PAPER_UNSET", (PARSE(valid, &options, error) == SUCCESS) &&
	                                  (options.printer_paper == VAEG_CLI_PRINTER_PAPER_UNSET));
	CHECK("M164_CLI_PAPER_A4", (PARSE(paper_a4, &options, error) == SUCCESS) &&
	                               (options.printer_paper == VAEG_CLI_PRINTER_PAPER_A4));
	CHECK("M164_CLI_PAPER_UPPER_A4", (PARSE(paper_upper_a4, &options, error) == SUCCESS) &&
	                                     (options.printer_paper == VAEG_CLI_PRINTER_PAPER_A4));
	CHECK("M164_CLI_PAPER_UPPER_C15",
	      (PARSE(paper_upper_c15, &options, error) == SUCCESS) &&
	          (options.printer_paper == VAEG_CLI_PRINTER_PAPER_C15));
	CHECK("M164_CLI_PAPER_PREFIX", PARSE(paper_a4x, &options, error) != SUCCESS);
	CHECK("M164_CLI_PAPER_C15", (PARSE(paper_c15, &options, error) == SUCCESS) &&
	                                (options.printer_paper == VAEG_CLI_PRINTER_PAPER_C15));
	CHECK("M164_CLI_PAPER_A3", (PARSE(paper_a3, &options, error) != SUCCESS) &&
	                               (strstr(error, "--printer-paper accepts a4 or c15") != NULL));
	CHECK("M164_CLI_PAPER_MISSING", PARSE(paper_missing, &options, error) != SUCCESS);
	if (failures != 0) {
		printf("%u failure(s)\n", failures);
		return 1;
	}
	printf("pr201 cli: all checks passed\n");
	return 0;
}
