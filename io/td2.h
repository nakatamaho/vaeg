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
#ifndef VAEG_IO_TD2_H
#define VAEG_IO_TD2_H

/* M174: the 2TD drive controller of the PC-88VA3, reconstructed from the
 * VA2/VA3 ROM's INT B9h driver (docs/bios/bios_intb9h.md). No VA3 was
 * available: what the driver does not look at is a guess, marked so in
 * docs/modernization/2td.md.
 *
 * Eight ports at an even base + 0, 2, ..., 14 (1E0h internal, 1F0h
 * external), indexed 0-7 here:
 *   0 presence: reads 00h
 *   1 control latch (bits 7-6 mode: 00h = 2TD)
 *   2 2TD parameters (write) / results (read)
 *   3 2TD status (read: bit 7 busy, bits 6-5 result kind, bit 4
 *     attention, bits 2-0 drive) / command (write)
 *   4, 5 drive 0/1 control (bits 7-6 media, bit 1 clears the change
 *     latch, bit 0 motor)
 *   6, 7 drive 0/1 state (bit 0 write protect, bit 1 media changed)
 * In the 2DD/2HD mode (latch bit 7 set; bit 6 picks 2HD) ports 2 and 3
 * are a uPD765's main status and data registers and the drive reads
 * ordinary 3.5" 2DD/2HD D88 images; it cannot write them (the ROM refuses
 * writes in that mode too). Plain C99; the host supplies the interrupt
 * line, the DMA request, the timer and the disk images. */

#include <stdint.h>

#include "td2img.h"

enum {
	TD2_DRIVES = 2,
	TD2_PORTS = 8,
	TD2_MAX_PARAMS = 16,
	TD2_MAX_RESULTS = 8,

	TD2_ST_BUSY = 0x80,
	TD2_ST_NORMAL = 0x40,
	TD2_ST_ERROR = 0x20,
	TD2_ST_ATTENTION = 0x10,

	/* second result byte of a failed transfer (the ROM's error map) */
	TD2_E_MISSING_AM = 0x01,
	TD2_E_OTHER = 0x02,
	TD2_E_NOT_FOUND = 0x04,
	TD2_E_NOT_READY = 0x08,
	TD2_E_EQUIPMENT = 0x10,
	TD2_E_DATA_CRC = 0x20,

	TD2_FDC_MAX_COMMAND = 9,
	TD2_FDC_MAX_RESULTS = 7
};

typedef struct {
	void *user;
	void (*irq)(void *user, int level);
	void (*drq)(void *user, int on);
	void (*schedule)(void *user, unsigned microseconds);
	/* NULL when the drive is empty or absent */
	TD2IMG *(*image)(void *user, unsigned drive);
	/* the data of an image changed at [offset, offset + length) */
	void (*written)(void *user, unsigned drive, uint32_t offset, uint32_t length);
	/* drive activity, for the access lamps */
	void (*access)(void *user, unsigned drive);
} TD2HOST;

typedef enum {
	TD2_PHASE_IDLE = 0,
	TD2_PHASE_EXEC,    /* timed execution, no data */
	TD2_PHASE_DMA_IN,  /* controller -> memory */
	TD2_PHASE_DMA_OUT, /* memory -> controller */
	TD2_PHASE_RESULT
} TD2PHASE;

typedef struct {
	uint8_t present;
	uint8_t control; /* port 4/5 latch */
	uint8_t changed;
	uint8_t cylinder;
} TD2DRIVE;

/* The uPD765-compatible side (2DD/2HD mode). */
typedef struct {
	uint8_t event;   /* what the host timer ends: 0 none, 1 seek, 2 execution */
	uint8_t command; /* first command byte */
	uint8_t bytes[TD2_FDC_MAX_COMMAND];
	uint8_t nbytes;
	uint8_t expected;
	uint8_t executing; /* CB without RQM: execution phase */
	uint8_t results[TD2_FDC_MAX_RESULTS];
	uint8_t nresults;
	uint8_t rpos;
	uint8_t seeking;     /* bit per drive: seek running (MSR bits 0-1) */
	uint8_t pending;     /* bit per drive: seek ended, not yet sensed */
	uint8_t seek_st0[2]; /* ST0 kept for SENSE INTERRUPT STATUS */
	uint8_t seek_target[2];
	uint8_t seek_drive;
	uint8_t eot, n, head, st0, st1;
} TD2FDC;

typedef struct {
	TD2HOST host;
	uint8_t latch;  /* port 1 */
	uint8_t status; /* port 3 read */
	uint8_t command;
	uint8_t drive;
	TD2PHASE phase;
	uint8_t params[TD2_MAX_PARAMS];
	unsigned nparams;
	uint8_t results[TD2_MAX_RESULTS];
	unsigned nresults;
	unsigned rpos;
	uint8_t attention; /* drive | 80h when a seek ended, else 0 */
	uint8_t attention_status;
	uint8_t sense_pending;
	/* transfer state */
	uint8_t c, h, r, count, done;
	uint8_t error;
	uint8_t tc; /* terminal count seen: stop after this byte */
	uint16_t pos;
	uint8_t buffer[TD2IMG_MAX_SECTOR_BYTES];
	unsigned length;
	TD2DRIVE drive_state[TD2_DRIVES];
	TD2FDC fdc;
} TD2CTL;

#ifdef __cplusplus
extern "C" {
#endif

void td2_init(TD2CTL *ctl, const TD2HOST *host);
void td2_reset(TD2CTL *ctl);
void td2_set_present(TD2CTL *ctl, unsigned drive, int present);
void td2_media_changed(TD2CTL *ctl, unsigned drive);
uint8_t td2_read(TD2CTL *ctl, unsigned index);
void td2_write(TD2CTL *ctl, unsigned index, uint8_t value);
/* the host's timer fired */
void td2_event(TD2CTL *ctl);
/* DMA: a byte to memory (read phase) / from memory (write phase) */
uint8_t td2_dma_in(TD2CTL *ctl);
void td2_dma_out(TD2CTL *ctl, uint8_t value);
/* DMA terminal count: the transfer stops after the next byte */
void td2_dma_end(TD2CTL *ctl);

#ifdef __cplusplus
}
#endif

#endif
