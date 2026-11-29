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
#include "td2img.h"

#include <string.h>

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static uint32_t get16(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static void put16(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static size_t track_bytes(void) {
	return (size_t)TD2IMG_SECTORS * (TD2IMG_SECTOR_HEADER_BYTES + TD2IMG_SECTOR_BYTES);
}

size_t td2img_blank_size(void) {
	return (size_t)TD2IMG_HEADER_BYTES + (size_t)TD2IMG_TRACKS * track_bytes();
}

void td2img_make_blank(uint8_t *buf, const char *label) {
	size_t size = td2img_blank_size();
	uint8_t *p;
	unsigned track;
	unsigned r;

	memset(buf, 0, size);
	if (label != NULL) {
		size_t n = strlen(label);
		memcpy(buf, label, (n > 16) ? 16 : n);
	}
	buf[0x1b] = TD2IMG_MEDIA;
	put32(buf + 0x1c, (uint32_t)size);
	p = buf + TD2IMG_HEADER_BYTES;
	for (track = 0; track < TD2IMG_TRACKS; track++) {
		put32(buf + 0x20 + track * 4, (uint32_t)(p - buf));
		for (r = 1; r <= TD2IMG_SECTORS; r++) {
			p[0] = (uint8_t)(track >> 1); /* C */
			p[1] = (uint8_t)(track & 1);  /* H */
			p[2] = (uint8_t)r;            /* R */
			p[3] = 2;                     /* N: 512 bytes */
			put16(p + 4, TD2IMG_SECTORS);
			/* density 00h = MFM; deleted 00h; status 00h; reserved */
			put16(p + 14, TD2IMG_SECTOR_BYTES);
			p += TD2IMG_SECTOR_HEADER_BYTES + TD2IMG_SECTOR_BYTES;
		}
	}
}

TD2IMGRESULT td2img_open(TD2IMG *img, uint8_t *buf, size_t size) {
	unsigned track;
	unsigned tracks = TD2IMG_TRACKS;
	size_t header = TD2IMG_HEADER_BYTES;
	uint8_t media;

	memset(img, 0, sizeof(*img));
	if (size < 0x20) {
		return TD2IMG_E_SHORT;
	}
	media = buf[0x1b];
	if ((media == TD2IMG_MEDIA_2D) || (media == TD2IMG_MEDIA_2DD) || (media == TD2IMG_MEDIA_2HD)) {
		/* An ordinary D88: 164 entries, or fewer when the first track
		 * starts earlier (some writers use 160). */
		uint32_t first;
		tracks = TD2IMG_D88_TRACKS;
		header = TD2IMG_D88_HEADER_BYTES;
		if (size < 0x24) {
			return TD2IMG_E_SHORT;
		}
		first = get32(buf + 0x20);
		if ((first >= 0x20 + 4) && (first < header)) {
			header = first;
			tracks = (unsigned)((first - 0x20) / 4);
		}
	} else if (media != TD2IMG_MEDIA) {
		return (size < TD2IMG_HEADER_BYTES) ? TD2IMG_E_SHORT : TD2IMG_E_MEDIA;
	}
	if (size < header) {
		return TD2IMG_E_SHORT;
	}
	if (get32(buf + 0x1c) != size) {
		return TD2IMG_E_SIZE;
	}
	for (track = 0; track < tracks; track++) {
		uint32_t pos = get32(buf + 0x20 + track * 4);
		unsigned count = 0;
		unsigned declared = 0;

		if (pos == 0) {
			continue; /* unformatted track */
		}
		if ((pos < header) || (pos >= size)) {
			return TD2IMG_E_TRACK_OFFSET;
		}
		do {
			const uint8_t *h;
			uint32_t length;
			TD2IMGSECTOR *s;

			if (pos + TD2IMG_SECTOR_HEADER_BYTES > size) {
				return TD2IMG_E_SECTOR;
			}
			h = buf + pos;
			if (count == 0) {
				declared = get16(h + 4);
				if (declared == 0) {
					break;
				}
			}
			if (count >= TD2IMG_MAX_SECTORS) {
				return TD2IMG_E_TOO_MANY;
			}
			length = get16(h + 14);
			if ((size_t)pos + TD2IMG_SECTOR_HEADER_BYTES + length > size) {
				return TD2IMG_E_SECTOR;
			}
			s = &img->sector[track][count];
			s->c = h[0];
			s->h = h[1];
			s->r = h[2];
			s->n = h[3];
			s->deleted = h[7];
			s->status = h[8];
			s->data = pos + TD2IMG_SECTOR_HEADER_BYTES;
			s->length = length;
			pos += TD2IMG_SECTOR_HEADER_BYTES + length;
			count++;
		} while (count < declared);
		img->count[track] = (uint8_t)count;
	}
	img->buf = buf;
	img->size = size;
	img->media = media;
	img->tracks = tracks;
	/* the drive cannot write 2DD/2HD media */
	img->protect = ((buf[0x1a] & TD2IMG_PROTECT_BIT) || (media != TD2IMG_MEDIA)) ? 1 : 0;
	return TD2IMG_OK;
}

int td2img_is_2td(const TD2IMG *img) {
	return img->media == TD2IMG_MEDIA;
}

TD2IMGRESULT td2img_find(const TD2IMG *img, unsigned track, uint8_t c, uint8_t h, uint8_t r,
                         uint8_t n, const TD2IMGSECTOR **sector) {
	unsigned i;

	if (track >= img->tracks) {
		return TD2IMG_E_RANGE;
	}
	for (i = 0; i < img->count[track]; i++) {
		const TD2IMGSECTOR *s = &img->sector[track][i];
		if ((s->c == c) && (s->h == h) && (s->r == r) && (s->n == n)) {
			*sector = s;
			return TD2IMG_OK;
		}
	}
	return TD2IMG_E_NOT_FOUND;
}

TD2IMGRESULT td2img_at(const TD2IMG *img, unsigned track, unsigned index,
                       const TD2IMGSECTOR **sector) {
	if (track >= img->tracks) {
		return TD2IMG_E_RANGE;
	}
	if (index >= img->count[track]) {
		return TD2IMG_E_NOT_FOUND;
	}
	*sector = &img->sector[track][index];
	return TD2IMG_OK;
}

void td2img_set_protect(TD2IMG *img, int protect) {
	if (!td2img_is_2td(img)) {
		protect = 1; /* read-only media */
	}
	img->protect = protect ? 1 : 0;
	if (img->buf != NULL) {
		if (protect) {
			img->buf[0x1a] |= TD2IMG_PROTECT_BIT;
		} else {
			img->buf[0x1a] &= (uint8_t)~TD2IMG_PROTECT_BIT;
		}
	}
}
