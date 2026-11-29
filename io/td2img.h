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
#ifndef VAEG_IO_TD2IMG_H
#define VAEG_IO_TD2IMG_H

/* M174: 2TD (3.5" 9.3 MB) disk images in an extended D88 layout.
 *
 * The header keeps the D88 fields (name 17 bytes, 9 reserved, write
 * protect at 1Ah with bit 4 set when protected, media type at 1Bh, total
 * size at 1Ch) but the media type is 50h and the track-offset table has
 * 480 little-endian entries (20h-79Fh), one per logical track
 * (cylinder * 2 + head). Each track is a run of ordinary D88 sectors: a
 * 16-byte header (C, H, R, N, sector count, density, deleted mark,
 * status, 5 reserved bytes, data length) followed by the data. A zero
 * table entry is an unformatted track. See docs/modernization/2td.md.
 *
 * The 2TD drive also reads 3.5" 2DD and 2HD media (it cannot write them),
 * so ordinary D88 images (media 00h/10h 2DD, 20h 2HD; up to 164 tracks)
 * open as well. They are always write-protected here.
 *
 * This module only works on a memory copy of the image; reading and
 * writing the host file is the caller's job. Plain C99 so that it can be
 * tested on its own. */

#include <stddef.h>
#include <stdint.h>

enum {
	TD2IMG_TRACKS = 480,
	TD2IMG_SECTORS = 38, /* sectors per track on a formatted disk */
	TD2IMG_SECTOR_BYTES = 512,
	TD2IMG_MAX_SECTORS = 64, /* sectors indexed per track */
	TD2IMG_MEDIA = 0x50,
	TD2IMG_MEDIA_2D = 0x00,
	TD2IMG_MEDIA_2DD = 0x10,
	TD2IMG_MEDIA_2HD = 0x20,
	TD2IMG_D88_TRACKS = 164,
	TD2IMG_D88_HEADER_BYTES = 0x20 + TD2IMG_D88_TRACKS * 4,
	TD2IMG_MAX_SECTOR_BYTES = 1024, /* N = 3, the largest a 2HD uses */
	TD2IMG_HEADER_BYTES = 0x20 + TD2IMG_TRACKS * 4,
	TD2IMG_SECTOR_HEADER_BYTES = 16,
	TD2IMG_PROTECT_BIT = 0x10
};

/* Stable result codes (also used by the tests). */
typedef enum {
	TD2IMG_OK = 0,
	TD2IMG_E_SHORT = 1,        /* smaller than the header */
	TD2IMG_E_MEDIA = 2,        /* media type is not 50h, 00h, 10h or 20h */
	TD2IMG_E_SIZE = 3,         /* header size field differs from the image */
	TD2IMG_E_TRACK_OFFSET = 4, /* a track offset points outside the image */
	TD2IMG_E_SECTOR = 5,       /* a sector header or its data is truncated */
	TD2IMG_E_TOO_MANY = 6,     /* more than TD2IMG_MAX_SECTORS on a track */
	TD2IMG_E_NOT_FOUND = 7,    /* no sector with that ID on the track */
	TD2IMG_E_RANGE = 8         /* track number out of range */
} TD2IMGRESULT;

typedef struct {
	uint8_t c, h, r, n;
	uint8_t status;  /* D88 status byte (00h = no error) */
	uint8_t deleted; /* D88 deleted-data mark */
	uint32_t data;   /* offset of the data in the image */
	uint32_t length; /* data length */
} TD2IMGSECTOR;

typedef struct {
	uint8_t *buf;
	size_t size;
	int protect;
	uint8_t media;   /* TD2IMG_MEDIA (2TD) or a D88 2DD/2HD media type */
	unsigned tracks; /* entries in the track-offset table */
	uint8_t count[TD2IMG_TRACKS];
	TD2IMGSECTOR sector[TD2IMG_TRACKS][TD2IMG_MAX_SECTORS];
} TD2IMG;

#ifdef __cplusplus
extern "C" {
#endif

/* Size of a blank (factory-state) image: every sector ID present, data 00h. */
size_t td2img_blank_size(void);

/* Writes a blank image into buf (td2img_blank_size() bytes). */
void td2img_make_blank(uint8_t *buf, const char *label);

/* Indexes an image held in buf (kept by reference; not copied). */
TD2IMGRESULT td2img_open(TD2IMG *img, uint8_t *buf, size_t size);

/* Finds the sector with ID (c, h, r, n) on a logical track. */
TD2IMGRESULT td2img_find(const TD2IMG *img, unsigned track, uint8_t c, uint8_t h, uint8_t r,
                         uint8_t n, const TD2IMGSECTOR **sector);

/* The index-th sector of a track in recorded order (for READ ID). */
TD2IMGRESULT td2img_at(const TD2IMG *img, unsigned track, unsigned index,
                       const TD2IMGSECTOR **sector);

/* 1 for a 2TD image, 0 for a 2DD/2HD one (read-only media). */
int td2img_is_2td(const TD2IMG *img);

/* Sets or clears the header's write-protect bit in the memory copy. */
void td2img_set_protect(TD2IMG *img, int protect);

#ifdef __cplusplus
}
#endif

#endif
