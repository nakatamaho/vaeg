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
#ifndef VAEG_SDL2_PR201_RASTER_H
#define VAEG_SDL2_PR201_RASTER_H

#include <stddef.h>

#include "pr201.h"

/* M164: draws a PC-PR201 page (io/pr201.h) as a 1-bit image at the
 * printer's resolution (PR201_DPI).  The geometry follows X88000 1.5.3's
 * X88PrinterDrawer.cpp; the glyphs come from a TrueType font supplied by
 * the caller (vaeg passes its bundled Noto Sans JP), not from printer ROMs. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	unsigned char *bits; /* stride * height bytes, MSB first, 1 = black */
	unsigned width;      /* the paper width in dots */
	unsigned height;     /* the paper height in dots */
	unsigned stride;
} PR201BITMAP;

/* The font data must stay valid until pr201_raster_shutdown().  0 on
 * success, -1 if the font cannot be read. */
int pr201_raster_init(const unsigned char *ttf, size_t size);
void pr201_raster_shutdown(void);

/* Draws the page into a new bitmap; 0 on success, -1 on a bad page or
 * when memory runs out (bitmap->bits is then NULL). */
int pr201_raster_page(const PR201PAGE *page, PR201BITMAP *bitmap);
void pr201_raster_free(PR201BITMAP *bitmap);

/* JIS X 0208 code of the glyph drawn for a character cell, or 0 when the
 * cell has no font glyph (exposed for tests). */
unsigned pr201_raster_glyph_jis(unsigned char type, unsigned short code);

#ifdef __cplusplus
}
#endif

#endif
