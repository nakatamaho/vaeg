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
	return (ctl->latch & 0xc0) != 0;
}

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
	} else if (td2img_at(img, track, 0, &sector) != TD2IMG_OK) {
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

void td2_event(TD2CTL *ctl) {
	uint8_t rest[6];
	unsigned drive = ctl->drive & 1u;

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
	if (ctl->pos >= ctl->length) {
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
			return 0x00;
		}
		if (ctl->rpos < ctl->nresults) {
			return ctl->results[ctl->rpos++];
		}
		return 0xff;
	case 3:
		if (compat_mode(ctl)) {
			return 0x00;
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
		ctl->latch = value;
		if (rising & 0x02) {
			/* controller reset pulse (guess) */
			drq(ctl, 0);
			irq(ctl, 0);
			clear_command(ctl);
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
