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
#include "td2.h"

#include <string.h>

/* Commands (low three bits: drive). */
enum {
	CMD_SETUP = 0x20,
	CMD_SENSE = 0x30,
	CMD_TRANSFER_STATUS = 0x40,
	CMD_RECALIBRATE = 0x58,
	CMD_SEEK = 0x68,
	CMD_READ_ID = 0x90,
	CMD_READ = 0xb0,
	CMD_READ_ALT = 0xc0,
	CMD_VERIFY = 0xe0,
	CMD_WRITE = 0xf0,
	ACK = 0x08,
	ATTENTION_SENSE = 0x10
};

/* Guessed timings (1300 kbit/s, 360 rpm; the ROM only needs an order). */
enum {
	T_COMMAND_US = 200,
	T_SEEK_PER_CYLINDER_US = 100,
	T_SEEK_SETTLE_US = 2000,
	T_REVOLUTION_US = 166667
};

static void irq(TD2CTL *ctl, int level) {
	if (ctl->host.irq != NULL) {
		ctl->host.irq(ctl->host.user, level);
	}
}

static void drq(TD2CTL *ctl, int on) {
	if (ctl->host.drq != NULL) {
		ctl->host.drq(ctl->host.user, on);
	}
}

static void schedule(TD2CTL *ctl, unsigned us) {
	if (ctl->host.schedule != NULL) {
		ctl->host.schedule(ctl->host.user, us);
	}
}

static void access(TD2CTL *ctl, unsigned drive) {
	if (ctl->host.access != NULL) {
		ctl->host.access(ctl->host.user, drive);
	}
}

static TD2IMG *image(TD2CTL *ctl, unsigned drive) {
	if ((drive >= TD2_DRIVES) || !ctl->drive_state[drive].present || (ctl->host.image == NULL)) {
		return NULL;
	}
	return ctl->host.image(ctl->host.user, drive);
}

static int compat_mode(const TD2CTL *ctl) {
	return (ctl->latch & 0x80) != 0;
}

static void fdc_reset(TD2CTL *ctl);

static int drive_ready(TD2CTL *ctl, unsigned drive) {
	return image(ctl, drive) != NULL;
}

void td2_init(TD2CTL *ctl, const TD2HOST *host) {
	memset(ctl, 0, sizeof(*ctl));
	if (host != NULL) {
		ctl->host = *host;
	}
}

static void clear_command(TD2CTL *ctl) {
	ctl->status = 0;
	ctl->phase = TD2_PHASE_IDLE;
	ctl->nparams = 0;
	ctl->nresults = 0;
	ctl->rpos = 0;
	ctl->attention = 0;
	ctl->attention_status = 0;
	ctl->sense_pending = 0;
	ctl->error = 0;
}

void td2_reset(TD2CTL *ctl) {
	unsigned i;

	drq(ctl, 0);
	irq(ctl, 0);
	clear_command(ctl);
	fdc_reset(ctl);
	ctl->latch = 0;
	for (i = 0; i < TD2_DRIVES; i++) {
		ctl->drive_state[i].control = 0;
		ctl->drive_state[i].cylinder = 0;
	}
}

void td2_set_present(TD2CTL *ctl, unsigned drive, int present) {
	if (drive < TD2_DRIVES) {
		ctl->drive_state[drive].present = present ? 1 : 0;
	}
}

void td2_media_changed(TD2CTL *ctl, unsigned drive) {
	if (drive < TD2_DRIVES) {
		ctl->drive_state[drive].changed = 1;
	}
}

/* Result phase: status byte at port 3, the rest at port 2. */
static void finish(TD2CTL *ctl, uint8_t kind, const uint8_t *rest, unsigned nrest) {
	unsigned i;

	drq(ctl, 0);
	ctl->phase = TD2_PHASE_RESULT;
	ctl->status = (uint8_t)(kind | (ctl->drive & 0x07));
	ctl->nresults = 0;
	for (i = 0; (i < nrest) && (i < TD2_MAX_RESULTS); i++) {
		ctl->results[ctl->nresults++] = rest[i];
	}
	ctl->rpos = 0;
	irq(ctl, 1);
}

/* Results after the status byte: error, 00h, the FEh parameter echoed,
 * then the position after the last sector: the next sector on the track,
 * or sector 0 of the next head (cylinder) after the track's last sector.
 * The ROM recomputes this position and fails the transfer on a mismatch
 * (bank 5 CA7F/CAB7). */
static void finish_transfer(TD2CTL *ctl) {
	uint8_t rest[7];
	uint8_t c = ctl->c;
	uint8_t h = ctl->h;
	uint8_t r = ctl->r;

	if (r < TD2IMG_SECTORS) {
		r++;
	} else {
		r = 0;
		if (h == 0) {
			h = 1;
		} else {
			h = 0;
			c++;
		}
	}
	memset(rest, 0, sizeof(rest));
	rest[0] = ctl->error;
	rest[2] = ctl->params[1];
	rest[3] = c;
	rest[4] = h;
	rest[5] = r;
	rest[6] = 2;
	finish(ctl, ctl->error ? TD2_ST_ERROR : TD2_ST_NORMAL, rest, 7);
}

static void raise_attention(TD2CTL *ctl, uint8_t value) {
	ctl->phase = TD2_PHASE_IDLE;
	ctl->attention = value;
	ctl->status = (uint8_t)(TD2_ST_ATTENTION | (ctl->drive & 0x07));
	irq(ctl, 1);
}

/* Load the sector (c, h, r) for a read; 0 on success, else an error bit. */
static uint8_t locate(TD2CTL *ctl, const TD2IMGSECTOR **sector) {
	TD2IMG *img = image(ctl, ctl->drive);
	unsigned track = (unsigned)ctl->c * 2u + (ctl->h & 1u);

	if (img == NULL) {
		return TD2_E_NOT_READY;
	}
	if (!td2img_is_2td(img)) {
		return TD2_E_MISSING_AM; /* 2DD/2HD media in the 2TD mode */
	}
	if ((track >= TD2IMG_TRACKS) ||
	    (td2img_find(img, track, ctl->c, ctl->h, ctl->r, 2, sector) != TD2IMG_OK)) {
		return TD2_E_NOT_FOUND;
	}
	if ((*sector)->length != TD2IMG_SECTOR_BYTES) {
		return TD2_E_MISSING_AM;
	}
	return 0;
}

static void load_sector(TD2CTL *ctl) {
	const TD2IMGSECTOR *sector = NULL;
	TD2IMG *img = image(ctl, ctl->drive);

	ctl->error = locate(ctl, &sector);
	if (ctl->error) {
		drq(ctl, 0);
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_COMMAND_US);
		return;
	}
	memcpy(ctl->buffer, img->buf + sector->data, TD2IMG_SECTOR_BYTES);
	ctl->pos = 0;
	ctl->length = TD2IMG_SECTOR_BYTES;
	access(ctl, ctl->drive);
}

static void start_transfer(TD2CTL *ctl, uint8_t command) {
	TD2IMG *img = image(ctl, ctl->drive);

	ctl->h = ctl->params[3] & 1;
	ctl->c = ctl->params[2];
	ctl->r = ctl->params[4];
	ctl->count = ctl->params[5];
	ctl->done = 0;
	ctl->error = 0;
	ctl->pos = 0;
	if (img == NULL) {
		ctl->error = TD2_E_NOT_READY;
	} else if ((command != CMD_READ) && (command != CMD_READ_ALT) && (command != CMD_VERIFY) &&
	           img->protect) {
		ctl->error = TD2_E_OTHER;
	}
	if (ctl->error) {
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_COMMAND_US);
		return;
	}
	if ((command == CMD_READ) || (command == CMD_READ_ALT)) {
		ctl->phase = TD2_PHASE_DMA_IN;
		load_sector(ctl);
		if (!ctl->error) {
			drq(ctl, 1);
		}
	} else {
		const TD2IMGSECTOR *sector = NULL;
		ctl->error = locate(ctl, &sector);
		if (ctl->error) {
			ctl->phase = TD2_PHASE_EXEC;
			schedule(ctl, T_COMMAND_US);
			return;
		}
		ctl->phase = TD2_PHASE_DMA_OUT;
		ctl->pos = 0;
		drq(ctl, 1);
	}
}

static void start_read_id(TD2CTL *ctl) {
	TD2IMG *img = image(ctl, ctl->drive);
	const TD2IMGSECTOR *sector = NULL;
	unsigned cylinder = ctl->drive_state[ctl->drive & 1].cylinder;
	unsigned track = cylinder * 2u + (ctl->params[0] & 1u);

	ctl->error = 0;
	if (img == NULL) {
		ctl->error = TD2_E_NOT_READY;
	} else if (!td2img_is_2td(img) || (td2img_at(img, track, 0, &sector) != TD2IMG_OK)) {
		ctl->error = TD2_E_MISSING_AM;
	}
	if (ctl->error) {
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_COMMAND_US);
		return;
	}
	ctl->buffer[0] = sector->c;
	ctl->buffer[1] = sector->h;
	ctl->buffer[2] = sector->r;
	ctl->buffer[3] = sector->n;
	ctl->pos = 0;
	ctl->length = 4;
	ctl->phase = TD2_PHASE_DMA_IN;
	access(ctl, ctl->drive);
	drq(ctl, 1);
}

static void start_command(TD2CTL *ctl, uint8_t value) {
	uint8_t command = (uint8_t)(value & 0xf8);

	ctl->command = command;
	ctl->drive = (uint8_t)(value & 0x07);
	ctl->tc = 0;
	ctl->status = TD2_ST_BUSY;
	ctl->nresults = 0;
	ctl->rpos = 0;
	switch (command) {
	case CMD_READ:
	case CMD_READ_ALT:
	case CMD_WRITE:
	case CMD_VERIFY:
		start_transfer(ctl, command);
		break;
	case CMD_READ_ID:
		start_read_id(ctl);
		break;
	case CMD_SEEK:
	case CMD_RECALIBRATE: {
		unsigned target = (command == CMD_SEEK) ? ctl->params[1] : 0;
		unsigned from = ctl->drive_state[ctl->drive & 1].cylinder;
		unsigned distance = (target > from) ? target - from : from - target;
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_SEEK_SETTLE_US + distance * T_SEEK_PER_CYLINDER_US);
		break;
	}
	default:
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_COMMAND_US);
		break;
	}
	ctl->nparams = 0;
}

/* ---- 2DD/2HD mode: a uPD765-compatible controller ---- */

enum {
	FDC_SPECIFY = 0x03,
	FDC_SENSE_DRIVE = 0x04,
	FDC_WRITE = 0x05,
	FDC_READ = 0x06,
	FDC_RECALIBRATE = 0x07,
	FDC_SENSE_INT = 0x08,
	FDC_WRITE_DELETED = 0x09,
	FDC_READ_ID = 0x0a,
	FDC_READ_DELETED = 0x0c,
	FDC_FORMAT = 0x0d,
	FDC_SEEK = 0x0f,

	ST0_ABNORMAL = 0x40,
	ST0_INVALID = 0x80,
	ST0_SEEK_END = 0x20,
	ST0_NOT_READY = 0x08,
	ST1_END_OF_CYLINDER = 0x80,
	ST1_NOT_WRITABLE = 0x02,
	ST1_NO_DATA = 0x04,
	ST1_MISSING_AM = 0x01,
	ST3_WRITE_PROTECT = 0x40,
	ST3_READY = 0x20,
	ST3_TRACK0 = 0x10,
	ST3_TWO_SIDE = 0x08
};

static unsigned fdc_length(uint8_t command) {
	switch (command & 0x1f) {
	case FDC_SPECIFY:
	case FDC_SEEK:
		return 3;
	case FDC_SENSE_DRIVE:
	case FDC_RECALIBRATE:
	case FDC_READ_ID:
		return 2;
	case FDC_SENSE_INT:
		return 1;
	case FDC_FORMAT:
		return 6;
	case 0x02: /* READ TRACK */
	case FDC_WRITE:
	case FDC_READ:
	case FDC_WRITE_DELETED:
	case FDC_READ_DELETED:
	case 0x11: /* SCAN EQUAL */
	case 0x19: /* SCAN LOW OR EQUAL */
	case 0x1d: /* SCAN HIGH OR EQUAL */
		return 9;
	default:
		return 0; /* invalid */
	}
}

/* The latch picks the density: 80h 2DD, C0h 2HD. */
static int fdc_media_matches(const TD2CTL *ctl, const TD2IMG *img) {
	if (ctl->latch & 0x40) {
		return img->media == TD2IMG_MEDIA_2HD;
	}
	return (img->media == TD2IMG_MEDIA_2DD) || (img->media == TD2IMG_MEDIA_2D);
}

static uint8_t fdc_unit(const TD2CTL *ctl) {
	return (uint8_t)(ctl->fdc.bytes[1] & 0x07); /* head << 2 | drive */
}

static void fdc_results(TD2CTL *ctl, const uint8_t *values, unsigned count, int interrupt) {
	unsigned i;

	drq(ctl, 0);
	ctl->phase = TD2_PHASE_RESULT;
	ctl->fdc.executing = 0;
	ctl->fdc.nbytes = 0;
	ctl->fdc.nresults = 0;
	for (i = 0; (i < count) && (i < TD2_FDC_MAX_RESULTS); i++) {
		ctl->fdc.results[ctl->fdc.nresults++] = values[i];
	}
	ctl->fdc.rpos = 0;
	if (interrupt) {
		irq(ctl, 1);
	}
}

/* ST0 ST1 ST2 C H R N, after an execution phase. */
static void fdc_finish(TD2CTL *ctl, uint8_t st0, uint8_t st1, uint8_t st2) {
	uint8_t r[7];

	r[0] = (uint8_t)(st0 | (fdc_unit(ctl) & 0x07));
	r[1] = st1;
	r[2] = st2;
	r[3] = ctl->c;
	r[4] = ctl->h;
	r[5] = ctl->r;
	r[6] = ctl->fdc.n;
	fdc_results(ctl, r, 7, 1);
}

enum {
	FDC_EVENT_NONE = 0,
	FDC_EVENT_SEEK = 1,
	FDC_EVENT_EXEC = 2
};

static void fdc_schedule_exec(TD2CTL *ctl) {
	ctl->phase = TD2_PHASE_EXEC;
	ctl->fdc.event = FDC_EVENT_EXEC;
	schedule(ctl, T_COMMAND_US);
}

static void fdc_fail_later(TD2CTL *ctl, uint8_t st0, uint8_t st1) {
	ctl->error = 1;
	ctl->fdc.st0 = st0;
	ctl->fdc.st1 = st1;
	fdc_schedule_exec(ctl);
}

static TD2IMG *fdc_image(TD2CTL *ctl, unsigned drive) {
	return (drive < TD2_DRIVES) ? image(ctl, drive) : NULL;
}

/* Find and load the sector (c, h, r, n) on the current cylinder; ST1 on a
 * failure, else 0. */
static uint8_t fdc_load(TD2CTL *ctl) {
	unsigned drive = ctl->fdc.bytes[1] & 3u;
	TD2IMG *img = fdc_image(ctl, drive);
	const TD2IMGSECTOR *sector = NULL;
	unsigned track = (unsigned)ctl->drive_state[drive].cylinder * 2u + ctl->fdc.head;
	unsigned length = 128u << (ctl->fdc.n & 7u);

	if ((img == NULL) || !fdc_media_matches(ctl, img) || (track >= img->tracks) ||
	    (img->count[track] == 0)) {
		return ST1_MISSING_AM;
	}
	if ((length > TD2IMG_MAX_SECTOR_BYTES) ||
	    (td2img_find(img, track, ctl->c, ctl->h, ctl->r, ctl->fdc.n, &sector) != TD2IMG_OK) ||
	    (sector->length != length)) {
		return ST1_NO_DATA;
	}
	memcpy(ctl->buffer, img->buf + sector->data, length);
	ctl->pos = 0;
	ctl->length = length;
	access(ctl, drive);
	return 0;
}

static void fdc_start_read(TD2CTL *ctl) {
	unsigned drive = ctl->fdc.bytes[1] & 3u;
	uint8_t st1;

	ctl->fdc.head = (uint8_t)((ctl->fdc.bytes[1] >> 2) & 1u);
	ctl->c = ctl->fdc.bytes[2];
	ctl->h = ctl->fdc.bytes[3];
	ctl->r = ctl->fdc.bytes[4];
	ctl->fdc.n = ctl->fdc.bytes[5];
	ctl->fdc.eot = ctl->fdc.bytes[6];
	ctl->pos = 0;
	ctl->length = 0;
	ctl->error = 0;
	ctl->fdc.executing = 1;
	if (fdc_image(ctl, drive) == NULL) {
		fdc_fail_later(ctl, (uint8_t)(ST0_ABNORMAL | ST0_NOT_READY), 0);
		return;
	}
	st1 = fdc_load(ctl);
	if (st1) {
		fdc_fail_later(ctl, ST0_ABNORMAL, st1);
		return;
	}
	ctl->phase = TD2_PHASE_DMA_IN;
	drq(ctl, 1);
}

/* The next sector after (c, h, r): without multi-track the cylinder ends
 * at EOT and the position becomes (c + 1, h, 1). Returns 1 at that end. */
static int fdc_advance(TD2CTL *ctl) {
	if (ctl->r < ctl->fdc.eot) {
		ctl->r++;
		return 0;
	}
	ctl->r = 1;
	if ((ctl->fdc.command & 0x80) && (ctl->fdc.head == 0)) {
		ctl->fdc.head = 1;
		ctl->h = 1;
		return 0;
	}
	if (ctl->fdc.command & 0x80) {
		ctl->h = 0;
	}
	ctl->c++;
	return 1;
}

static void fdc_sector_done(TD2CTL *ctl) {
	int end = fdc_advance(ctl);
	uint8_t st1;

	if (ctl->tc) {
		return; /* stop_at_tc ends the command */
	}
	if (end) {
		/* the DMA count ran past the cylinder */
		drq(ctl, 0);
		fdc_fail_later(ctl, ST0_ABNORMAL, ST1_END_OF_CYLINDER);
		return;
	}
	st1 = fdc_load(ctl);
	if (st1) {
		drq(ctl, 0);
		fdc_fail_later(ctl, ST0_ABNORMAL, st1);
	}
}

static void fdc_start_read_id(TD2CTL *ctl) {
	unsigned drive = ctl->fdc.bytes[1] & 3u;
	TD2IMG *img = fdc_image(ctl, drive);
	const TD2IMGSECTOR *sector = NULL;
	unsigned track =
	    (unsigned)ctl->drive_state[drive & 1u].cylinder * 2u + ((ctl->fdc.bytes[1] >> 2) & 1u);

	ctl->fdc.executing = 1;
	ctl->c = 0;
	ctl->h = 0;
	ctl->r = 0;
	ctl->fdc.n = 0;
	if (img == NULL) {
		fdc_fail_later(ctl, (uint8_t)(ST0_ABNORMAL | ST0_NOT_READY), 0);
		return;
	}
	if (!fdc_media_matches(ctl, img) || (track >= img->tracks) ||
	    (td2img_at(img, track, 0, &sector) != TD2IMG_OK)) {
		fdc_fail_later(ctl, ST0_ABNORMAL, ST1_MISSING_AM);
		return;
	}
	ctl->c = sector->c;
	ctl->h = sector->h;
	ctl->r = sector->r;
	ctl->fdc.n = sector->n;
	ctl->error = 0;
	access(ctl, drive);
	fdc_schedule_exec(ctl);
}

static void fdc_start_seek(TD2CTL *ctl, unsigned target) {
	unsigned drive = ctl->fdc.bytes[1] & 3u;
	unsigned from = (drive < TD2_DRIVES) ? ctl->drive_state[drive].cylinder : 0;
	unsigned distance = (target > from) ? target - from : from - target;

	ctl->fdc.seek_drive = (uint8_t)drive;
	ctl->fdc.seek_target[drive & 1u] = (uint8_t)target;
	ctl->fdc.seek_st0[drive & 1u] = (uint8_t)(ST0_SEEK_END | (ctl->fdc.bytes[1] & 0x07));
	ctl->fdc.seeking |= (uint8_t)(1u << drive);
	ctl->fdc.nbytes = 0;
	ctl->phase = TD2_PHASE_IDLE; /* the command phase is free again */
	ctl->fdc.event = FDC_EVENT_SEEK;
	schedule(ctl, T_SEEK_SETTLE_US + distance * T_SEEK_PER_CYLINDER_US);
}

static void fdc_execute(TD2CTL *ctl) {
	uint8_t command = ctl->fdc.command;
	unsigned drive = ctl->fdc.bytes[1] & 3u;
	uint8_t r[2];

	ctl->tc = 0;
	switch (command & 0x1f) {
	case FDC_SPECIFY:
		ctl->fdc.nbytes = 0;
		ctl->phase = TD2_PHASE_IDLE;
		break;
	case FDC_SENSE_DRIVE: {
		TD2IMG *img = fdc_image(ctl, drive);
		r[0] = (uint8_t)(fdc_unit(ctl) | ST3_TWO_SIDE);
		if (img != NULL) {
			r[0] |= ST3_READY;
			if (img->protect) {
				r[0] |= ST3_WRITE_PROTECT;
			}
		}
		if ((drive < TD2_DRIVES) && (ctl->drive_state[drive].cylinder == 0)) {
			r[0] |= ST3_TRACK0;
		}
		fdc_results(ctl, r, 1, 0);
		break;
	}
	case FDC_SENSE_INT: {
		unsigned d;
		for (d = 0; d < TD2_DRIVES; d++) {
			if (ctl->fdc.pending & (1u << d)) {
				ctl->fdc.pending &= (uint8_t)~(1u << d);
				ctl->fdc.seeking &= (uint8_t)~(1u << d);
				r[0] = ctl->fdc.seek_st0[d];
				r[1] = ctl->drive_state[d].cylinder;
				if (ctl->fdc.pending == 0) {
					irq(ctl, 0);
				}
				fdc_results(ctl, r, 2, 0);
				return;
			}
		}
		r[0] = ST0_INVALID;
		fdc_results(ctl, r, 1, 0);
		break;
	}
	case FDC_RECALIBRATE:
		fdc_start_seek(ctl, 0);
		break;
	case FDC_SEEK:
		fdc_start_seek(ctl, ctl->fdc.bytes[2]);
		break;
	case FDC_READ:
	case FDC_READ_DELETED:
		fdc_start_read(ctl);
		break;
	case FDC_READ_ID:
		fdc_start_read_id(ctl);
		break;
	case FDC_WRITE:
	case FDC_WRITE_DELETED:
	case FDC_FORMAT:
		/* the drive cannot write 2DD/2HD media */
		ctl->c = ctl->fdc.bytes[2];
		ctl->h = ctl->fdc.bytes[3];
		ctl->r = ctl->fdc.bytes[4];
		ctl->fdc.n = ctl->fdc.bytes[5];
		ctl->fdc.executing = 1;
		if (fdc_image(ctl, drive) == NULL) {
			fdc_fail_later(ctl, (uint8_t)(ST0_ABNORMAL | ST0_NOT_READY), 0);
		} else {
			fdc_fail_later(ctl, ST0_ABNORMAL, ST1_NOT_WRITABLE);
		}
		break;
	default:
		/* READ TRACK and SCAN are not used by the ROM */
		ctl->c = ctl->fdc.bytes[2];
		ctl->h = ctl->fdc.bytes[3];
		ctl->r = ctl->fdc.bytes[4];
		ctl->fdc.n = ctl->fdc.bytes[5];
		ctl->fdc.executing = 1;
		fdc_fail_later(ctl, ST0_ABNORMAL, ST1_MISSING_AM);
		break;
	}
}

static void fdc_event(TD2CTL *ctl, uint8_t event) {
	switch (event) {
	case FDC_EVENT_SEEK: {
		unsigned drive = ctl->fdc.seek_drive & 1u;
		if (fdc_image(ctl, ctl->fdc.seek_drive) == NULL) {
			ctl->fdc.seek_st0[drive] |= (uint8_t)(ST0_ABNORMAL | ST0_NOT_READY);
		} else {
			ctl->drive_state[drive].cylinder = ctl->fdc.seek_target[drive];
			access(ctl, drive);
		}
		ctl->fdc.pending |= (uint8_t)(1u << drive);
		irq(ctl, 1);
		break;
	}
	case FDC_EVENT_EXEC:
		if (ctl->error) {
			fdc_finish(ctl, ctl->fdc.st0, ctl->fdc.st1, 0);
		} else {
			/* stopped by terminal count inside a sector: the position
			 * still moves past it */
			if ((ctl->pos != 0) && (ctl->pos < ctl->length)) {
				(void)fdc_advance(ctl);
			}
			fdc_finish(ctl, 0, 0, 0);
		}
		break;
	default:
		break;
	}
}

static uint8_t fdc_status(const TD2CTL *ctl) {
	uint8_t busy = (uint8_t)(ctl->fdc.seeking & 0x03);

	if (ctl->fdc.rpos < ctl->fdc.nresults) {
		return (uint8_t)(0xd0 | busy); /* RQM, DIO, CB */
	}
	if (ctl->fdc.executing) {
		return (uint8_t)(0x10 | busy);
	}
	if (ctl->fdc.nbytes != 0) {
		return (uint8_t)(0x90 | busy);
	}
	return (uint8_t)(0x80 | busy);
}

static uint8_t fdc_read_data(TD2CTL *ctl) {
	uint8_t value;

	if (ctl->fdc.rpos >= ctl->fdc.nresults) {
		return 0xff;
	}
	if (ctl->fdc.rpos == 0) {
		uint8_t first = ctl->fdc.command & 0x1f;
		if ((first != FDC_SENSE_INT) || (ctl->fdc.pending == 0)) {
			irq(ctl, 0);
		}
	}
	value = ctl->fdc.results[ctl->fdc.rpos++];
	if (ctl->fdc.rpos >= ctl->fdc.nresults) {
		ctl->fdc.nresults = 0;
		ctl->fdc.rpos = 0;
		ctl->phase = TD2_PHASE_IDLE;
	}
	return value;
}

static void fdc_write_data(TD2CTL *ctl, uint8_t value) {
	if ((ctl->fdc.rpos < ctl->fdc.nresults) || ctl->fdc.executing) {
		return; /* not in the command phase */
	}
	if (ctl->fdc.nbytes == 0) {
		ctl->fdc.command = value;
		ctl->fdc.expected = (uint8_t)fdc_length(value);
		if (ctl->fdc.expected == 0) {
			uint8_t r = ST0_INVALID;
			fdc_results(ctl, &r, 1, 0);
			return;
		}
	}
	ctl->fdc.bytes[ctl->fdc.nbytes++] = value;
	if (ctl->fdc.nbytes >= ctl->fdc.expected) {
		fdc_execute(ctl);
	}
}

static void fdc_reset(TD2CTL *ctl) {
	memset(&ctl->fdc, 0, sizeof(ctl->fdc));
}

void td2_event(TD2CTL *ctl) {
	uint8_t rest[6];
	unsigned drive = ctl->drive & 1u;

	if (ctl->fdc.event != FDC_EVENT_NONE) {
		uint8_t event = ctl->fdc.event;
		ctl->fdc.event = FDC_EVENT_NONE;
		fdc_event(ctl, event);
		return;
	}
	if (ctl->phase != TD2_PHASE_EXEC) {
		return;
	}
	memset(rest, 0, sizeof(rest));
	switch (ctl->command) {
	case CMD_SETUP:
		finish(ctl, TD2_ST_NORMAL, rest, 0);
		break;
	case CMD_SENSE:
		/* bit 1 ready (medium present); bit 0 would be a fault */
		rest[0] = (uint8_t)(drive_ready(ctl, drive) ? 0x02 : 0x00);
		finish(ctl, TD2_ST_NORMAL, rest, 1);
		break;
	case CMD_TRANSFER_STATUS:
		rest[0] = 0xff; /* nothing left to transfer */
		rest[1] = 0xff;
		finish(ctl, TD2_ST_NORMAL, rest, 5);
		break;
	case CMD_SEEK:
	case CMD_RECALIBRATE:
		if (!drive_ready(ctl, drive) || (ctl->drive >= TD2_DRIVES)) {
			raise_attention(ctl, (uint8_t)(0x88 | ctl->drive));
		} else if ((ctl->command == CMD_SEEK) && (ctl->params[1] >= TD2IMG_TRACKS / 2)) {
			raise_attention(ctl, (uint8_t)(0xa0 | ctl->drive));
		} else {
			ctl->drive_state[drive].cylinder =
			    (uint8_t)((ctl->command == CMD_SEEK) ? ctl->params[1] : 0);
			access(ctl, drive);
			raise_attention(ctl, (uint8_t)(0x80 | ctl->drive));
		}
		break;
	case CMD_READ_ID:
		rest[0] = ctl->error;
		finish(ctl, ctl->error ? TD2_ST_ERROR : TD2_ST_NORMAL, rest, 2);
		break;
	case CMD_READ:
	case CMD_READ_ALT:
	case CMD_WRITE:
	case CMD_VERIFY:
		finish_transfer(ctl);
		break;
	default:
		rest[0] = TD2_E_OTHER;
		finish(ctl, TD2_ST_ERROR, rest, 1);
		break;
	}
}

static void next_sector_or_finish(TD2CTL *ctl) {
	ctl->done++;
	if ((ctl->count != 0) && (ctl->done >= ctl->count)) {
		drq(ctl, 0);
		ctl->phase = TD2_PHASE_EXEC;
		schedule(ctl, T_COMMAND_US);
		return;
	}
	ctl->r++;
	if (ctl->phase == TD2_PHASE_DMA_IN) {
		load_sector(ctl);
	} else {
		const TD2IMGSECTOR *sector = NULL;
		ctl->error = locate(ctl, &sector);
		if (ctl->error) {
			drq(ctl, 0);
			ctl->phase = TD2_PHASE_EXEC;
			schedule(ctl, T_COMMAND_US);
		}
		ctl->pos = 0;
	}
}

static void stop_at_tc(TD2CTL *ctl) {
	if (ctl->tc && ((ctl->phase == TD2_PHASE_DMA_IN) || (ctl->phase == TD2_PHASE_DMA_OUT))) {
		drq(ctl, 0);
		ctl->phase = TD2_PHASE_EXEC;
		if (compat_mode(ctl)) {
			ctl->fdc.event = FDC_EVENT_EXEC;
		}
		schedule(ctl, T_COMMAND_US);
	}
	ctl->tc = 0;
}

uint8_t td2_dma_in(TD2CTL *ctl) {
	uint8_t value;

	if ((ctl->phase != TD2_PHASE_DMA_IN) || (ctl->pos >= ctl->length)) {
		return 0xff;
	}
	value = ctl->buffer[ctl->pos++];
	if ((ctl->pos >= ctl->length) && compat_mode(ctl)) {
		fdc_sector_done(ctl);
	} else if (ctl->pos >= ctl->length) {
		if (ctl->command == CMD_READ_ID) {
			drq(ctl, 0);
			ctl->phase = TD2_PHASE_EXEC;
			schedule(ctl, T_COMMAND_US);
		} else {
			next_sector_or_finish(ctl);
		}
	}
	stop_at_tc(ctl);
	return value;
}

static void dma_out_byte(TD2CTL *ctl, uint8_t value);

void td2_dma_out(TD2CTL *ctl, uint8_t value) {
	dma_out_byte(ctl, value);
	stop_at_tc(ctl);
}

static void dma_out_byte(TD2CTL *ctl, uint8_t value) {
	if ((ctl->phase != TD2_PHASE_DMA_OUT) || (ctl->pos >= TD2IMG_SECTOR_BYTES)) {
		return;
	}
	ctl->buffer[ctl->pos++] = value;
	if (ctl->pos >= TD2IMG_SECTOR_BYTES) {
		TD2IMG *img = image(ctl, ctl->drive);
		const TD2IMGSECTOR *sector = NULL;

		ctl->error = locate(ctl, &sector);
		if (!ctl->error && (img != NULL)) {
			uint8_t *data = img->buf + sector->data;
			if (ctl->command == CMD_VERIFY) {
				if (memcmp(data, ctl->buffer, TD2IMG_SECTOR_BYTES) != 0) {
					ctl->error = TD2_E_DATA_CRC;
				}
			} else {
				memcpy(data, ctl->buffer, TD2IMG_SECTOR_BYTES);
				if (ctl->host.written != NULL) {
					ctl->host.written(ctl->host.user, ctl->drive, sector->data,
					                  TD2IMG_SECTOR_BYTES);
				}
			}
			access(ctl, ctl->drive);
		}
		if (ctl->error) {
			drq(ctl, 0);
			ctl->phase = TD2_PHASE_EXEC;
			schedule(ctl, T_COMMAND_US);
			return;
		}
		next_sector_or_finish(ctl);
	}
}

/* The VA's DMA engine reports terminal count before it moves the last
 * byte (cpu/upd9002/dmap.c), so stop after the next byte. */
void td2_dma_end(TD2CTL *ctl) {
	if ((ctl->phase == TD2_PHASE_DMA_IN) || (ctl->phase == TD2_PHASE_DMA_OUT)) {
		ctl->tc = 1;
	}
}

uint8_t td2_read(TD2CTL *ctl, unsigned index) {
	switch (index) {
	case 0:
		return 0x00; /* controller present */
	case 1:
		return ctl->latch;
	case 2:
		if (compat_mode(ctl)) {
			return fdc_status(ctl);
		}
		if (ctl->rpos < ctl->nresults) {
			return ctl->results[ctl->rpos++];
		}
		return 0xff;
	case 3:
		if (compat_mode(ctl)) {
			return fdc_read_data(ctl);
		}
		return ctl->status;
	case 4:
	case 5:
		return ctl->drive_state[index - 4].control;
	case 6:
	case 7: {
		unsigned drive = index - 6;
		TD2IMG *img = image(ctl, drive);
		uint8_t value = 0;
		if ((img != NULL) && img->protect) {
			value |= 0x01;
		}
		if (ctl->drive_state[drive].changed) {
			value |= 0x02;
		}
		return value;
	}
	default:
		return 0xff;
	}
}

void td2_write(TD2CTL *ctl, unsigned index, uint8_t value) {
	switch (index) {
	case 1: {
		uint8_t rising = (uint8_t)(value & (uint8_t)~ctl->latch);
		uint8_t protocol = (uint8_t)((value ^ ctl->latch) & 0x80);
		ctl->latch = value;
		if ((rising & 0x02) || protocol) {
			/* controller reset pulse (guess); a change between the 2TD
			 * and the 2DD/2HD protocol also starts afresh */
			drq(ctl, 0);
			irq(ctl, 0);
			clear_command(ctl);
			fdc_reset(ctl);
		}
		break;
	}
	case 2:
		if (!compat_mode(ctl) && (ctl->nparams < TD2_MAX_PARAMS)) {
			ctl->params[ctl->nparams++] = value;
		}
		break;
	case 3:
		if (compat_mode(ctl)) {
			fdc_write_data(ctl, value);
			break;
		}
		if (value == ACK) {
			irq(ctl, 0);
			if (ctl->phase == TD2_PHASE_RESULT) {
				ctl->phase = TD2_PHASE_IDLE;
			}
			ctl->status = 0;
			ctl->nresults = 0;
			ctl->rpos = 0;
			ctl->sense_pending = 0;
		} else if ((value == ATTENTION_SENSE) && (ctl->status & TD2_ST_ATTENTION)) {
			ctl->results[0] = ctl->attention;
			ctl->nresults = 1;
			ctl->rpos = 0;
			ctl->attention = 0;
			ctl->status = 0;
			ctl->sense_pending = 1;
		} else if ((ctl->status & TD2_ST_BUSY) == 0) {
			start_command(ctl, value);
		}
		break;
	case 4:
	case 5: {
		TD2DRIVE *d = &ctl->drive_state[index - 4];
		if (value & 0x02) {
			d->changed = 0;
		}
		d->control = value;
		break;
	}
	default:
		break;
	}
}
