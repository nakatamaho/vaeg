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

/* M198: the --n88-memory-wait command-line option (sdl2/cliopts.c). */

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
	char *unset[] = {"vaeg", "--extra-machine", "PC-8801MA"};
	char *on[] = {"vaeg", "--n88-memory-wait", "on"};
	char *off[] = {"vaeg", "--n88-memory-wait", "off"};
	char *upper[] = {"vaeg", "--n88-memory-wait", "ON"};
	char *other[] = {"vaeg", "--n88-memory-wait", "1"};
	char *missing[] = {"vaeg", "--n88-memory-wait"};
	char *both[] = {"vaeg", "--mkii-sw1-7", "ON", "--n88-memory-wait", "off"};
	char *mkoff[] = {"vaeg", "--mkii-sw1-7", "off"};
	char *invalid[] = {"vaeg", "--mkii-sw1-7", "1"};

	CHECK("M198_CLI_UNSET", (PARSE(unset, &options, error) == SUCCESS) &&
	                            (options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_UNSET));
	CHECK("M198_CLI_ON", (PARSE(on, &options, error) == SUCCESS) &&
	                         (options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_ON));
	CHECK("M198_CLI_OFF", (PARSE(off, &options, error) == SUCCESS) &&
	                          (options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_OFF));
	CHECK("M198_CLI_UPPER", (PARSE(upper, &options, error) == SUCCESS) &&
	                            (options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_ON));
	CHECK("M198_CLI_OTHER", (PARSE(other, &options, error) != SUCCESS) &&
	                            (strstr(error, "--n88-memory-wait accepts on or off") != NULL));
	CHECK("M198_CLI_MISSING", PARSE(missing, &options, error) != SUCCESS);
	CHECK("M209_CLI_INDEPENDENT", PARSE(both, &options, error) == SUCCESS &&
	                                  options.mkii_sw17 == VAEG_CLI_MEMORY_WAIT_ON &&
	                                  options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_OFF);
	CHECK("M209_CLI_OFF", PARSE(mkoff, &options, error) == SUCCESS &&
	                          options.mkii_sw17 == VAEG_CLI_MEMORY_WAIT_OFF &&
	                          options.n88_memory_wait == VAEG_CLI_MEMORY_WAIT_UNSET);
	CHECK("M209_CLI_INVALID", PARSE(invalid, &options, error) != SUCCESS &&
	                              strstr(error, "--mkii-sw1-7 accepts on or off") != NULL);
	if (failures != 0) {
		printf("%u failure(s)\n", failures);
		return 1;
	}
	printf("n88 memory-wait cli: all checks passed\n");
	return 0;
}
