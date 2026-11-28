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

/* M174: the 2TD image format and controller core against the protocol
 * the VA2/VA3 ROM's INT B9h driver uses (docs/bios/bios_intb9h.md). */

#include "td2.h"
#include "td2img.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures;

#define CHECK(code, cond)                                                                          \
	do {                                                                                           \
		if (!(cond)) {                                                                             \
			printf("FAIL %s (%s:%d)\n", code, __FILE__, __LINE__);                                 \
			failures++;                                                                            \
		}                                                                                          \
	} while (0)

/* ---- fake host */

typedef struct {
	int irq;
	int drq;
	unsigned scheduled;
	unsigned schedules;
	TD2IMG *img;
	uint32_t written_offset;
	uint32_t written_length;
	unsigned accesses;
} FAKE;

static FAKE fake;

static void f_irq(void *u, int level) {
	(void)u;
	fake.irq = level;
}
static void f_drq(void *u, int on) {
	(void)u;
	fake.drq = on;
}
static void f_schedule(void *u, unsigned us) {
	(void)u;
	fake.scheduled = us;
	fake.schedules++;
}
static TD2IMG *f_image(void *u, unsigned drive) {
	(void)u;
	return (drive == 0) ? fake.img : NULL;
}
static void f_written(void *u, unsigned d, uint32_t o, uint32_t l) {
	(void)u;
	(void)d;
	fake.written_offset = o;
	fake.written_length = l;
}
static void f_access(void *u, unsigned d) {
	(void)u;
	(void)d;
	fake.accesses++;
}

static uint8_t *blank;
static size_t blank_size;
static TD2IMG img;

static void fresh_image(void) {
	td2img_make_blank(blank, "TEST");
	CHECK("M174_IMG_OPEN_FRESH", td2img_open(&img, blank, blank_size) == TD2IMG_OK);
}

static void fresh_ctl(TD2CTL *ctl) {
	TD2HOST host;
	memset(&fake, 0, sizeof(fake));
	memset(&host, 0, sizeof(host));
	host.irq = f_irq;
	host.drq = f_drq;
	host.schedule = f_schedule;
	host.image = f_image;
	host.written = f_written;
	host.access = f_access;
	td2_init(ctl, &host);
	td2_reset(ctl);
	td2_set_present(ctl, 0, 1);
	fresh_image();
	fake.img = &img;
}

static void command(TD2CTL *ctl, uint8_t cmd, const uint8_t *params, unsigned n) {
	unsigned i;
	for (i = 0; i < n; i++) {
		td2_write(ctl, 2, params[i]);
	}
	td2_write(ctl, 3, cmd);
}

static void ack(TD2CTL *ctl) {
	td2_write(ctl, 3, 0x08);
}

/* ---- image */

static void test_image(void) {
	const TD2IMGSECTOR *s = NULL;
	uint8_t *copy;

	CHECK("M174_IMG_BLANK_SIZE", blank_size == 0x7a0u + 480u * 38u * (16u + 512u));
	fresh_image();
	CHECK("M174_IMG_COUNT", img.count[0] == 38 && img.count[479] == 38);
	CHECK("M174_IMG_FIRST", td2img_find(&img, 0, 0, 0, 1, 2, &s) == TD2IMG_OK && s->length == 512);
	CHECK("M174_IMG_LAST", td2img_find(&img, 479, 239, 1, 38, 2, &s) == TD2IMG_OK);
	CHECK("M174_IMG_NOT_FOUND", td2img_find(&img, 0, 0, 0, 39, 2, &s) == TD2IMG_E_NOT_FOUND);
	CHECK("M174_IMG_RANGE", td2img_find(&img, 480, 240, 0, 1, 2, &s) == TD2IMG_E_RANGE);
	CHECK("M174_IMG_PROTECT_DEFAULT", img.protect == 0);
	td2img_set_protect(&img, 1);
	CHECK("M174_IMG_PROTECT_SET", img.protect == 1 && (blank[0x1a] & 0x10));

	/* single-mutation negatives, each from a passing fixture */
	copy = (uint8_t *)malloc(blank_size);
	td2img_make_blank(copy, NULL);
	CHECK("M174_IMG_E_SHORT", td2img_open(&img, copy, 0x100) == TD2IMG_E_SHORT);
	td2img_make_blank(copy, NULL);
	copy[0x1b] = 0x20;
	CHECK("M174_IMG_E_MEDIA", td2img_open(&img, copy, blank_size) == TD2IMG_E_MEDIA);
	td2img_make_blank(copy, NULL);
	copy[0x1c] ^= 1;
	CHECK("M174_IMG_E_SIZE", td2img_open(&img, copy, blank_size) == TD2IMG_E_SIZE);
	td2img_make_blank(copy, NULL);
	copy[0x20 + 4 * 7 + 3] = 0x7f; /* track 7 offset far outside */
	CHECK("M174_IMG_E_TRACK_OFFSET", td2img_open(&img, copy, blank_size) == TD2IMG_E_TRACK_OFFSET);
	td2img_make_blank(copy, NULL);
	{
		/* last sector of the last track claims more data than remains */
		size_t last = blank_size - 512 - 16;
		copy[last + 14] = 0x00;
		copy[last + 15] = 0x04;
	}
	CHECK("M174_IMG_E_SECTOR", td2img_open(&img, copy, blank_size) == TD2IMG_E_SECTOR);
	td2img_make_blank(copy, NULL);
	copy[0x20 + 4 * 5 + 0] = 0;
	copy[0x20 + 4 * 5 + 1] = 0;
	copy[0x20 + 4 * 5 + 2] = 0;
	copy[0x20 + 4 * 5 + 3] = 0;
	CHECK("M174_IMG_UNFORMATTED_TRACK",
	      td2img_open(&img, copy, blank_size) == TD2IMG_OK && img.count[5] == 0);
	free(copy);
}

/* ---- controller */

static void test_ports_and_setup(void) {
	TD2CTL ctl;
	static const uint8_t setup[8] = {0x5f, 0x82, 0x00, 0x01, 0x26, 0x0c, 0x00, 0xc8};

	fresh_ctl(&ctl);
	CHECK("M174_PRESENT", td2_read(&ctl, 0) == 0x00);
	CHECK("M174_IDLE", td2_read(&ctl, 3) == 0x00);
	command(&ctl, 0x20, setup, 8);
	CHECK("M174_SETUP_BUSY", td2_read(&ctl, 3) == 0x80 && fake.schedules == 1);
	td2_event(&ctl);
	CHECK("M174_SETUP_RESULT", (td2_read(&ctl, 3) & 0x60) == 0x40 && fake.irq == 1);
	ack(&ctl);
	CHECK("M174_ACK", td2_read(&ctl, 3) == 0x00 && fake.irq == 0);
}

static void test_sense(void) {
	TD2CTL ctl;

	fresh_ctl(&ctl);
	command(&ctl, 0x30, NULL, 0);
	td2_event(&ctl);
	CHECK("M174_SENSE_READY", td2_read(&ctl, 3) == 0x40 && td2_read(&ctl, 2) == 0x02);
	ack(&ctl);
	fake.img = NULL;
	command(&ctl, 0x30, NULL, 0);
	td2_event(&ctl);
	CHECK("M174_SENSE_NOT_READY", td2_read(&ctl, 2) == 0x00);
}

static void test_seek(void) {
	TD2CTL ctl;
	static const uint8_t to10[2] = {0, 10};
	static const uint8_t to240[2] = {0, 240};

	fresh_ctl(&ctl);
	command(&ctl, 0x68, to10, 2);
	td2_event(&ctl);
	CHECK("M174_SEEK_ATTENTION", td2_read(&ctl, 3) == 0x10 && fake.irq == 1);
	td2_write(&ctl, 3, 0x10);
	CHECK("M174_SEEK_NOT_BUSY", (td2_read(&ctl, 3) & 0x80) == 0);
	CHECK("M174_SEEK_END", td2_read(&ctl, 2) == 0x80);
	ack(&ctl);
	CHECK("M174_SEEK_CLEARED", td2_read(&ctl, 3) == 0 && ctl.drive_state[0].cylinder == 10);
	command(&ctl, 0x68, to240, 2);
	td2_event(&ctl);
	td2_write(&ctl, 3, 0x10);
	CHECK("M174_SEEK_RANGE", td2_read(&ctl, 2) == 0xa0);
	ack(&ctl);
	command(&ctl, 0x58, NULL, 0);
	td2_event(&ctl);
	td2_write(&ctl, 3, 0x10);
	CHECK("M174_RECALIBRATE", td2_read(&ctl, 2) == 0x80 && ctl.drive_state[0].cylinder == 0);
	ack(&ctl);
}

static void test_read(void) {
	TD2CTL ctl;
	const TD2IMGSECTOR *s3 = NULL;
	const TD2IMGSECTOR *s4 = NULL;
	static const uint8_t p[6] = {1, 0xfe, 10, 1, 3, 2};
	unsigned i;
	int ok = 1;

	fresh_ctl(&ctl);
	td2img_find(&img, 21, 10, 1, 3, 2, &s3);
	td2img_find(&img, 21, 10, 1, 4, 2, &s4);
	for (i = 0; i < 512; i++) {
		blank[s3->data + i] = (uint8_t)(i * 7 + 1);
		blank[s4->data + i] = (uint8_t)(i * 3 + 5);
	}
	command(&ctl, 0xb0, p, 6);
	CHECK("M174_READ_DRQ", fake.drq == 1 && td2_read(&ctl, 3) == 0x80);
	for (i = 0; i < 1024; i++) {
		uint8_t want = (i < 512) ? (uint8_t)(i * 7 + 1) : (uint8_t)((i - 512) * 3 + 5);
		if (td2_dma_in(&ctl) != want) {
			ok = 0;
		}
	}
	CHECK("M174_READ_DATA", ok);
	CHECK("M174_READ_DRQ_OFF", fake.drq == 0);
	td2_event(&ctl);
	CHECK("M174_READ_STATUS", td2_read(&ctl, 3) == 0x40);
	CHECK("M174_READ_RESULT", td2_read(&ctl, 2) == 0x00);
	td2_read(&ctl, 2);
	CHECK("M174_READ_RESULT_FE", td2_read(&ctl, 2) == 0xfe);
	CHECK("M174_READ_NEXT_C", td2_read(&ctl, 2) == 10);
	CHECK("M174_READ_NEXT_H", td2_read(&ctl, 2) == 1);
	CHECK("M174_READ_NEXT_R", td2_read(&ctl, 2) == 5);
	ack(&ctl);
}

/* The engine signals terminal count one byte early: the byte after it
 * must still be written, then the transfer stops. */
static void test_terminal_count(void) {
	TD2CTL ctl;
	const TD2IMGSECTOR *s = NULL;
	static const uint8_t p[6] = {0, 0xfe, 3, 0, 1, 2};
	unsigned i;

	fresh_ctl(&ctl);
	command(&ctl, 0xf0, p, 6);
	for (i = 0; i < 1024; i++) {
		if (i == 1023) {
			td2_dma_end(&ctl);
		}
		td2_dma_out(&ctl, (uint8_t)(i + 1));
	}
	td2img_find(&img, 6, 3, 0, 2, 2, &s);
	CHECK("M174_TC_LAST_BYTE", blank[s->data + 511] == (uint8_t)(1023 + 1));
	CHECK("M174_TC_STOPS", fake.drq == 0);
	td2_event(&ctl);
	CHECK("M174_TC_STATUS", td2_read(&ctl, 3) == 0x40);
	ack(&ctl);
	command(&ctl, 0xb0, p, 6);
	for (i = 0; i < 600; i++) {
		if (i == 598) {
			td2_dma_end(&ctl);
		}
		td2_dma_in(&ctl);
	}
	CHECK("M174_TC_READ_STOPS", fake.drq == 0 && ctl.phase == TD2_PHASE_EXEC);
}

static void test_write_and_verify(void) {
	TD2CTL ctl;
	const TD2IMGSECTOR *s = NULL;
	static const uint8_t p[6] = {0, 0xfe, 239, 0, 38, 1};
	unsigned i;

	fresh_ctl(&ctl);
	command(&ctl, 0xf0, p, 6);
	CHECK("M174_WRITE_DRQ", fake.drq == 1);
	for (i = 0; i < 512; i++) {
		td2_dma_out(&ctl, (uint8_t)(0xa5 ^ i));
	}
	td2_event(&ctl);
	CHECK("M174_WRITE_STATUS", td2_read(&ctl, 3) == 0x40 && td2_read(&ctl, 2) == 0x00);
	td2_read(&ctl, 2);
	td2_read(&ctl, 2);
	/* last sector (38) of cylinder 239 head 0: next is head 1, sector 0 */
	CHECK("M174_WRITE_NEXT_C", td2_read(&ctl, 2) == 239);
	CHECK("M174_WRITE_NEXT_H", td2_read(&ctl, 2) == 1);
	CHECK("M174_WRITE_NEXT_R", td2_read(&ctl, 2) == 0);
	ack(&ctl);
	td2img_find(&img, 478, 239, 0, 38, 2, &s);
	CHECK("M174_WRITE_DATA",
	      blank[s->data] == 0xa5 && blank[s->data + 511] == (uint8_t)(0xa5 ^ 511));
	CHECK("M174_WRITE_CALLBACK", fake.written_offset == s->data && fake.written_length == 512);

	command(&ctl, 0xe0, p, 6);
	for (i = 0; i < 512; i++) {
		td2_dma_out(&ctl, (uint8_t)(0xa5 ^ i));
	}
	td2_event(&ctl);
	CHECK("M174_VERIFY_MATCH", td2_read(&ctl, 3) == 0x40);
	ack(&ctl);
	command(&ctl, 0xe0, p, 6);
	for (i = 0; i < 512; i++) {
		td2_dma_out(&ctl, 0);
	}
	td2_event(&ctl);
	CHECK("M174_VERIFY_MISMATCH", td2_read(&ctl, 3) == 0x20 && td2_read(&ctl, 2) == TD2_E_DATA_CRC);
	ack(&ctl);

	td2img_set_protect(&img, 1);
	command(&ctl, 0xf0, p, 6);
	CHECK("M174_WRITE_PROTECT_NO_DRQ", fake.drq == 0);
	td2_event(&ctl);
	CHECK("M174_WRITE_PROTECT", td2_read(&ctl, 3) == 0x20 && td2_read(&ctl, 2) == TD2_E_OTHER);
	ack(&ctl);
	CHECK("M174_PROTECT_PORT", (td2_read(&ctl, 6) & 0x01) == 0x01);
}

static void test_errors_and_id(void) {
	TD2CTL ctl;
	static const uint8_t missing[6] = {0, 0xfe, 0, 0, 39, 1};
	static const uint8_t head1[2] = {1, 1};
	static const uint8_t to5[2] = {0, 5};

	fresh_ctl(&ctl);
	command(&ctl, 0xb0, missing, 6);
	CHECK("M174_NOT_FOUND_NO_DRQ", fake.drq == 0);
	td2_event(&ctl);
	CHECK("M174_NOT_FOUND", td2_read(&ctl, 3) == 0x20 && td2_read(&ctl, 2) == TD2_E_NOT_FOUND);
	ack(&ctl);

	command(&ctl, 0x68, to5, 2);
	td2_event(&ctl);
	td2_write(&ctl, 3, 0x10);
	ack(&ctl);
	command(&ctl, 0x90, head1, 2);
	CHECK("M174_READ_ID_DRQ", fake.drq == 1);
	CHECK("M174_READ_ID_C", td2_dma_in(&ctl) == 5);
	CHECK("M174_READ_ID_H", td2_dma_in(&ctl) == 1);
	CHECK("M174_READ_ID_R", td2_dma_in(&ctl) == 1);
	CHECK("M174_READ_ID_N", td2_dma_in(&ctl) == 2);
	td2_event(&ctl);
	CHECK("M174_READ_ID_STATUS", td2_read(&ctl, 3) == 0x40);
	ack(&ctl);

	fake.img = NULL;
	command(&ctl, 0xb0, missing, 6);
	td2_event(&ctl);
	CHECK("M174_NOT_READY", td2_read(&ctl, 3) == 0x20 && td2_read(&ctl, 2) == TD2_E_NOT_READY);
	ack(&ctl);
}

static void test_compat_and_change(void) {
	TD2CTL ctl;

	fresh_ctl(&ctl);
	td2_write(&ctl, 1, 0xc0); /* 2HD mode */
	td2_write(&ctl, 3, 0x30);
	CHECK("M174_COMPAT_SILENT", td2_read(&ctl, 3) == 0x00 && fake.schedules == 0);
	td2_write(&ctl, 1, 0x00);
	td2_media_changed(&ctl, 0);
	CHECK("M174_CHANGED_SET", (td2_read(&ctl, 6) & 0x02) == 0x02);
	td2_write(&ctl, 4, 0x03);
	CHECK("M174_CHANGED_CLEARED", (td2_read(&ctl, 6) & 0x02) == 0x00);
	CHECK("M174_DRIVE_LATCH", td2_read(&ctl, 4) == 0x03);
}

int main(void) {
	blank_size = td2img_blank_size();
	blank = (uint8_t *)malloc(blank_size);
	if (blank == NULL) {
		return 2;
	}
	test_image();
	test_ports_and_setup();
	test_sense();
	test_seek();
	test_read();
	test_write_and_verify();
	test_terminal_count();
	test_errors_and_id();
	test_compat_and_change();
	free(blank);
	if (failures) {
		printf("%u failure(s)\n", failures);
		return 1;
	}
	printf("vaeg_td2: all checks passed\n");
	return 0;
}
