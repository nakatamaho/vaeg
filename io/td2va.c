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
#include "compiler.h"
#include "dosio.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "bkupmemva.h"
#include "sysmng.h"
#include "td2.h"
#include "td2va.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	UINT base;   /* first port */
	REG8 irq;    /* PIC input */
	REG8 dmach;  /* DMA channel */
	REG8 dmadev; /* DMADEV_* */
	UINT event;  /* NEVENT_* */
} TD2VASLOTDEF;

static const TD2VASLOTDEF slotdef[TD2VA_SLOTS] = {
    {0x1e0, 5, 1, DMADEV_TD2INT, NEVENT_TD2INT},
    {0x1f0, 3, 3, DMADEV_TD2EXT, NEVENT_TD2EXT},
};

typedef struct {
	TD2IMG img;
	uint8_t *buf;
	size_t size;
	FILEH fh;
	BOOL inserted;
	OEMCHAR path[MAX_PATH];
	UINT lamp;
	BOOL attached;
} TD2VASLOT;

/* Controller state, saved in state files (host pointers are rebound by
 * td2va_bind()). */
TD2CTL td2va_ctl[TD2VA_SLOTS];

static TD2VASLOT slots[TD2VA_SLOTS];
static UINT td2_drive_count;

enum {
	TD2VA_LAMP_FRAMES = 6
};

/* ---- host callbacks */

static void host_irq(void *user, int level) {
	const TD2VASLOTDEF *def = &slotdef[(UINT)(uintptr_t)user];
	if (level) {
		pic_setirq(def->irq);
	} else {
		pic_resetirq(def->irq);
	}
}

static void host_drq(void *user, int on) {
	const TD2VASLOTDEF *def = &slotdef[(UINT)(uintptr_t)user];
	dmac.dmach[def->dmach].ready = on ? 1 : 0;
	dmac_check();
}

static void host_schedule(void *user, unsigned us) {
	UINT slot = (UINT)(uintptr_t)user;
	SINT32 clocks = (SINT32)(((UINT64)pccore.realclock * us) / 1000000u);
	if (clocks < 1) {
		clocks = 1;
	}
	nevent_set(slotdef[slot].event, clocks, (slot == 0) ? td2va_event_int : td2va_event_ext,
	           NEVENT_ABSOLUTE);
}

static TD2IMG *host_image(void *user, unsigned drive) {
	TD2VASLOT *s = &slots[(UINT)(uintptr_t)user];
	if ((drive != 0) || !s->inserted) {
		return NULL;
	}
	return &s->img;
}

static void host_written(void *user, unsigned drive, uint32_t offset, uint32_t length) {
	TD2VASLOT *s = &slots[(UINT)(uintptr_t)user];
	(void)drive;
	if ((s->fh == FILEH_INVALID) || !td2img_is_2td(&s->img)) {
		return; /* 2DD/2HD media are read-only */
	}
	if ((file_seek(s->fh, (long)offset, FSEEK_SET) != (long)offset) ||
	    (file_write(s->fh, s->buf + offset, length) != length)) {
		TRACEOUT(("td2: write-back failed"));
	}
}

static void host_access(void *user, unsigned drive) {
	(void)drive;
	slots[(UINT)(uintptr_t)user].lamp = TD2VA_LAMP_FRAMES;
	sysmng_td2access((REG8)(uintptr_t)user);
}

void td2va_event_int(NEVENTITEM item) {
	(void)item;
	td2_event(&td2va_ctl[0]);
}

void td2va_event_ext(NEVENTITEM item) {
	(void)item;
	td2_event(&td2va_ctl[1]);
}

/* ---- ports */

static int td2_trace = -1;

static int trace_on(void) {
	if (td2_trace < 0) {
		td2_trace = (getenv("VAEG_TD2_TRACE") != NULL) ? 1 : 0;
	}
	return td2_trace;
}

static REG8 IOINPCALL td2va_inp(UINT port) {
	UINT slot = ((port & 0xfff0) == 0x1e0) ? 0 : 1;
	REG8 v = td2_read(&td2va_ctl[slot], (port >> 1) & 7);
	if (trace_on() && (((port & 0x0f) != 0x06) || (v != 0x80))) {
		fprintf(stderr, "td2 in  %03x = %02x\n", port, v);
	}
	return v;
}

static void IOOUTCALL td2va_out(UINT port, REG8 dat) {
	UINT slot = ((port & 0xfff0) == 0x1e0) ? 0 : 1;
	if (trace_on()) {
		fprintf(stderr, "td2 out %03x <- %02x\n", port, dat);
	}
	td2_write(&td2va_ctl[slot], (port >> 1) & 7, dat);
}

/* ---- DMA */

/* START answers 1 to let the channel run; DRQ answers 0 while the
 * controller has data to move (non-zero holds the channel). */
static REG8 dmafunc(TD2CTL *ctl, REG8 func) {
	switch (func) {
	case DMAEXT_START:
		return 1;
	case DMAEXT_DRQ:
		return ((ctl->phase == TD2_PHASE_DMA_IN) || (ctl->phase == TD2_PHASE_DMA_OUT)) ? 0 : 1;
	case DMAEXT_END:
		td2_dma_end(ctl);
		break;
	default:
		break;
	}
	return 0;
}

void DMACCALL td2va_dmaout_int(REG8 data) {
	td2_dma_out(&td2va_ctl[0], data);
}

REG8 DMACCALL td2va_dmain_int(void) {
	return td2_dma_in(&td2va_ctl[0]);
}

REG8 DMACCALL td2va_dmafunc_int(REG8 func) {
	return dmafunc(&td2va_ctl[0], func);
}

void DMACCALL td2va_dmaout_ext(REG8 data) {
	td2_dma_out(&td2va_ctl[1], data);
}

REG8 DMACCALL td2va_dmain_ext(void) {
	return td2_dma_in(&td2va_ctl[1]);
}

REG8 DMACCALL td2va_dmafunc_ext(REG8 func) {
	return dmafunc(&td2va_ctl[1], func);
}

/* ---- session */

static UINT configured_drives(void) {
	if (pccore.model_va == PCMODEL_VA1) {
		return 0; /* the VA ROM has no INT B9h driver */
	}
	return (np2cfg.td2_drives > 2) ? 2 : np2cfg.td2_drives;
}

UINT td2va_drives(void) {
	return td2_drive_count;
}

static void make_host(UINT slot, TD2HOST *host) {
	memset(host, 0, sizeof(*host));
	host->user = (void *)(uintptr_t)slot;
	host->irq = host_irq;
	host->drq = host_drq;
	host->schedule = host_schedule;
	host->image = host_image;
	host->written = host_written;
	host->access = host_access;
}

void td2va_reset(void) {
	UINT i;
	TD2HOST host;

	td2_drive_count = configured_drives();
	for (i = 0; i < TD2VA_SLOTS; i++) {
		TD2VASLOT *s = &slots[i];
		make_host(i, &host);
		td2_init(&td2va_ctl[i], &host);
		s->attached = (i < td2_drive_count) ? TRUE : FALSE;
		td2_set_present(&td2va_ctl[i], 0, s->attached);
		nevent_reset(slotdef[i].event);
		s->lamp = 0;
		if (s->attached && !s->inserted && (np2cfg.td2img[i][0] != '\0')) {
			if (!td2va_insert(i, np2cfg.td2img[i])) {
				TRACEOUT(("td2: cannot open the configured image of slot %u", i));
			}
		}
	}
	bkupmemva_sync_td2(td2_drive_count);
}

/* Also runs after a state load: the restored controllers get their host
 * callbacks back here. */
void td2va_bind(void) {
	UINT i;
	UINT p;

	for (i = 0; i < TD2VA_SLOTS; i++) {
		make_host(i, &td2va_ctl[i].host);
		if (!slots[i].attached) {
			continue;
		}
		for (p = 0; p < 16; p += 2) {
			iocore_attachinp(slotdef[i].base + p, td2va_inp);
			iocore_attachout(slotdef[i].base + p, td2va_out);
		}
		dmac_attach(slotdef[i].dmadev, slotdef[i].dmach);
	}
}

/* ---- media */

void td2va_eject(UINT slot) {
	TD2VASLOT *s;

	if (slot >= TD2VA_SLOTS) {
		return;
	}
	s = &slots[slot];
	if (s->fh != FILEH_INVALID) {
		file_close(s->fh);
	}
	s->fh = FILEH_INVALID;
	free(s->buf);
	s->buf = NULL;
	s->size = 0;
	s->inserted = FALSE;
	s->path[0] = '\0';
	td2_media_changed(&td2va_ctl[slot], 0);
}

BOOL td2va_insert(UINT slot, const OEMCHAR *path) {
	TD2VASLOT *s;
	FILEH fh;
	UINT size;
	uint8_t *buf;
	BOOL readonly = FALSE;

	if ((slot >= TD2VA_SLOTS) || (path == NULL) || (path[0] == '\0')) {
		return FALSE;
	}
	fh = file_open(path);
	if (fh == FILEH_INVALID) {
		fh = file_open_rb(path);
		readonly = TRUE;
	}
	if (fh == FILEH_INVALID) {
		return FALSE;
	}
	size = file_getsize(fh);
	buf = (uint8_t *)malloc(size ? size : 1);
	if ((buf == NULL) || (file_read(fh, buf, size) != size)) {
		free(buf);
		file_close(fh);
		return FALSE;
	}
	td2va_eject(slot);
	s = &slots[slot];
	if (td2img_open(&s->img, buf, size) != TD2IMG_OK) {
		free(buf);
		file_close(fh);
		return FALSE;
	}
	s->buf = buf;
	s->size = size;
	s->fh = fh;
	if (readonly) {
		s->img.protect = 1;
	}
	s->inserted = TRUE;
	milstr_ncpy(s->path, path, NELEMENTS(s->path));
	td2_media_changed(&td2va_ctl[slot], 0);
	return TRUE;
}

const OEMCHAR *td2va_path(UINT slot) {
	if ((slot >= TD2VA_SLOTS) || !slots[slot].inserted) {
		return NULL;
	}
	return slots[slot].path;
}

/* 2TD, 2DD or 2HD (the drive reads 3.5" 2DD/2HD media); NULL when empty. */
const char *td2va_media_name(UINT slot) {
	if ((slot >= TD2VA_SLOTS) || !slots[slot].inserted) {
		return NULL;
	}
	switch (slots[slot].img.media) {
	case TD2IMG_MEDIA:
		return "2TD";
	case TD2IMG_MEDIA_2HD:
		return "2HD";
	default:
		return "2DD";
	}
}

BOOL td2va_protected(UINT slot) {
	if ((slot >= TD2VA_SLOTS) || !slots[slot].inserted) {
		return FALSE;
	}
	return slots[slot].img.protect ? TRUE : FALSE;
}

BOOL td2va_create_blank(const OEMCHAR *path) {
	FILEH fh;
	size_t size = td2img_blank_size();
	uint8_t *buf;
	BOOL ok;

	buf = (uint8_t *)malloc(size);
	if (buf == NULL) {
		return FALSE;
	}
	td2img_make_blank(buf, "2TD");
	fh = file_create_exclusive(path);
	if (fh == FILEH_INVALID) {
		free(buf);
		return FALSE;
	}
	ok = (file_write(fh, buf, (UINT)size) == size) ? TRUE : FALSE;
	file_close(fh);
	free(buf);
	if (!ok) {
		file_delete(path);
	}
	return ok;
}

UINT td2va_lamp(UINT slot) {
	return (slot < TD2VA_SLOTS) ? slots[slot].lamp : 0;
}

void td2va_frame(void) {
	UINT i;
	for (i = 0; i < TD2VA_SLOTS; i++) {
		if (slots[i].lamp) {
			slots[i].lamp--;
		}
	}
}
