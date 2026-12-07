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
#ifndef VAEG_SDL2_PR201_PDF_H
#define VAEG_SDL2_PR201_PDF_H

#include <stddef.h>

/* M164: a minimal PDF 1.4 writer for printed pages.  Every page is one
 * 1-bit image (1 = black) at the printer's resolution, stored with the
 * standard RunLengthDecode filter so that no compression library is needed.
 * Pages are written as they arrive; the page tree, catalog, cross-reference
 * table and trailer are written by pr201pdf_close().  All functions return 0
 * on success or one of the PR201PDF_E* codes. */

#ifdef __cplusplus
extern "C" {
#endif

enum {
	PR201PDF_OK = 0,
	PR201PDF_EOPEN = 1,  /* the output file could not be created */
	PR201PDF_EWRITE = 2, /* a write or close failed */
	PR201PDF_EARG = 3,   /* invalid page geometry or arguments */
	PR201PDF_ENOMEM = 4, /* out of memory */
	PR201PDF_ELIMIT = 5  /* more than PR201PDF_MAX_PAGES pages */
};

#define PR201PDF_MAX_PAGES 2000u

typedef struct pr201pdf PR201PDF;

/* Creates path (an existing file is replaced) and writes the header. */
int pr201pdf_open(const char *path, PR201PDF **out);

/* Appends a page: width x height pixels, stride bytes per row, most
 * significant bit first, 1 = black, at dpi pixels per inch. */
int pr201pdf_add_page(PR201PDF *pdf, const unsigned char *bits, unsigned width, unsigned height,
                      unsigned stride, unsigned dpi);

unsigned pr201pdf_page_count(const PR201PDF *pdf);

/* Finishes the document and frees pdf, also after an earlier error; the
 * first error of the whole document is returned.  A document with no pages
 * gets one blank A4 page so that the file is still valid. */
int pr201pdf_close(PR201PDF *pdf);

/* PackBits/RunLengthDecode encoding of n bytes into out (at least
 * pr201pdf_rle_bound(n) bytes, including the end-of-data byte 80h);
 * returns the encoded length.  Exposed for tests. */
size_t pr201pdf_rle_bound(size_t n);
size_t pr201pdf_rle_encode(const unsigned char *in, size_t n, unsigned char *out);

#ifdef __cplusplus
}
#endif

#endif
