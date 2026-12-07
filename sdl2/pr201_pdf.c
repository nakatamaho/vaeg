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
#include "pr201_pdf.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Object numbers: 1 catalog, 2 page tree, then three per page (page,
 * content stream, image).  Offsets of every object are kept for the
 * cross-reference table. */
struct pr201pdf {
	FILE *fp;
	int error;
	unsigned pages;
	unsigned objects;  /* highest object number written so far */
	long *offsets;     /* offsets[n] for object n, index 0 unused */
	unsigned capacity; /* entries in offsets */
};

static void pdf_fail(PR201PDF *pdf, int code) {
	if (pdf->error == PR201PDF_OK) {
		pdf->error = code;
	}
}

static void pdf_printf(PR201PDF *pdf, const char *format, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

static void pdf_printf(PR201PDF *pdf, const char *format, ...) {
	va_list args;

	if (pdf->error != PR201PDF_OK) {
		return;
	}
	va_start(args, format);
	if (vfprintf(pdf->fp, format, args) < 0) {
		pdf_fail(pdf, PR201PDF_EWRITE);
	}
	va_end(args);
}

static void pdf_write(PR201PDF *pdf, const void *data, size_t size) {
	if ((pdf->error == PR201PDF_OK) && (size != 0) && (fwrite(data, 1, size, pdf->fp) != size)) {
		pdf_fail(pdf, PR201PDF_EWRITE);
	}
}

/* Records the offset of object number and writes "n 0 obj". */
static void pdf_begin_object(PR201PDF *pdf, unsigned number) {
	long offset;
	unsigned capacity;
	long *grown;

	if (pdf->error != PR201PDF_OK) {
		return;
	}
	if (number >= pdf->capacity) {
		capacity = pdf->capacity ? pdf->capacity * 2 : 64;
		while (capacity <= number) {
			capacity *= 2;
		}
		grown = (long *)realloc(pdf->offsets, capacity * sizeof(long));
		if (grown == NULL) {
			pdf_fail(pdf, PR201PDF_ENOMEM);
			return;
		}
		memset(grown + pdf->capacity, 0, (capacity - pdf->capacity) * sizeof(long));
		pdf->offsets = grown;
		pdf->capacity = capacity;
	}
	offset = ftell(pdf->fp);
	if (offset < 0) {
		pdf_fail(pdf, PR201PDF_EWRITE);
		return;
	}
	pdf->offsets[number] = offset;
	if (number > pdf->objects) {
		pdf->objects = number;
	}
	pdf_printf(pdf, "%u 0 obj\n", number);
}

size_t pr201pdf_rle_bound(size_t n) {
	/* A literal run of up to 128 bytes costs one length byte. */
	return n + (n + 127) / 128 + 1;
}

size_t pr201pdf_rle_encode(const unsigned char *in, size_t n, unsigned char *out) {
	size_t i = 0;
	size_t o = 0;
	size_t run;
	size_t literal;

	while (i < n) {
		run = 1;
		while ((i + run < n) && (run < 128) && (in[i + run] == in[i])) {
			run++;
		}
		/* Only three or more equal bytes become a repeat: a pair inside
		 * literal data would cost more than it saves and break the bound. */
		if (run >= 3) {
			out[o++] = (unsigned char)(257 - run);
			out[o++] = in[i];
			i += run;
			continue;
		}
		/* A literal run until three equal bytes start a repeat. */
		literal = 1;
		while ((i + literal < n) && (literal < 128) &&
		       !((i + literal + 2 < n) && (in[i + literal] == in[i + literal + 1]) &&
		         (in[i + literal] == in[i + literal + 2]))) {
			literal++;
		}
		out[o++] = (unsigned char)(literal - 1);
		memcpy(out + o, in + i, literal);
		o += literal;
		i += literal;
	}
	out[o++] = 0x80;
	return o;
}

int pr201pdf_open(const char *path, PR201PDF **out) {
	PR201PDF *pdf;

	if ((path == NULL) || (out == NULL)) {
		return PR201PDF_EARG;
	}
	*out = NULL;
	pdf = (PR201PDF *)calloc(1, sizeof(*pdf));
	if (pdf == NULL) {
		return PR201PDF_ENOMEM;
	}
	pdf->fp = fopen(path, "wb");
	if (pdf->fp == NULL) {
		free(pdf);
		return PR201PDF_EOPEN;
	}
	pdf->objects = 2;
	/* A binary comment marks the file as binary for transfer tools. */
	pdf_printf(pdf, "%%PDF-1.4\n%%\xE2\xE3\xCF\xD3\n");
	*out = pdf;
	return pdf->error;
}

static int pdf_page(PR201PDF *pdf, const unsigned char *bits, unsigned width, unsigned height,
                    unsigned stride, unsigned dpi) {
	const unsigned base = 3 + 3 * pdf->pages;
	const size_t row = (width + 7) / 8;
	const size_t raw_size = row * height;
	unsigned char *raw;
	unsigned char *encoded;
	size_t encoded_size;
	unsigned y;
	double page_w;
	double page_h;
	char content[128];
	int content_size;

	raw = (unsigned char *)malloc(raw_size ? raw_size : 1);
	encoded = (unsigned char *)malloc(pr201pdf_rle_bound(raw_size));
	if ((raw == NULL) || (encoded == NULL)) {
		free(raw);
		free(encoded);
		return PR201PDF_ENOMEM;
	}
	for (y = 0; y < height; y++) {
		if (bits != NULL) {
			memcpy(raw + y * row, bits + (size_t)y * stride, row);
			/* Padding bits beyond the width are not part of the picture. */
			if (width & 7) {
				raw[y * row + row - 1] &= (unsigned char)(0xFF00u >> (width & 7));
			}
		} else {
			memset(raw + y * row, 0, row);
		}
	}
	encoded_size = pr201pdf_rle_encode(raw, raw_size, encoded);
	free(raw);

	page_w = (double)width * 72.0 / (double)dpi;
	page_h = (double)height * 72.0 / (double)dpi;
	content_size =
	    snprintf(content, sizeof(content), "q %.4f 0 0 %.4f 0 0 cm /Im0 Do Q\n", page_w, page_h);

	pdf_begin_object(pdf, base);
	pdf_printf(pdf,
	           "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.4f %.4f]\n"
	           "   /Resources << /XObject << /Im0 %u 0 R >> >>\n"
	           "   /Contents %u 0 R >>\nendobj\n",
	           page_w, page_h, base + 2, base + 1);
	pdf_begin_object(pdf, base + 1);
	pdf_printf(pdf, "<< /Length %d >>\nstream\n", content_size);
	pdf_write(pdf, content, (size_t)content_size);
	pdf_printf(pdf, "endstream\nendobj\n");
	/* 1 = black: DeviceGray with the decode range inverted. */
	pdf_begin_object(pdf, base + 2);
	pdf_printf(pdf,
	           "<< /Type /XObject /Subtype /Image /Width %u /Height %u\n"
	           "   /ColorSpace /DeviceGray /BitsPerComponent 1 /Decode [1 0]\n"
	           "   /Filter /RunLengthDecode /Length %lu >>\nstream\n",
	           width, height, (unsigned long)encoded_size);
	pdf_write(pdf, encoded, encoded_size);
	pdf_printf(pdf, "\nendstream\nendobj\n");
	free(encoded);
	if (pdf->error == PR201PDF_OK) {
		pdf->pages++;
	}
	return pdf->error;
}

int pr201pdf_add_page(PR201PDF *pdf, const unsigned char *bits, unsigned width, unsigned height,
                      unsigned stride, unsigned dpi) {
	int result;

	if (pdf == NULL) {
		return PR201PDF_EARG;
	}
	if (pdf->error != PR201PDF_OK) {
		return pdf->error;
	}
	if ((bits == NULL) || (width == 0) || (height == 0) || (dpi == 0) ||
	    (stride < (width + 7) / 8) || (width > 65535) || (height > 65535)) {
		return PR201PDF_EARG;
	}
	if (pdf->pages >= PR201PDF_MAX_PAGES) {
		pdf_fail(pdf, PR201PDF_ELIMIT);
		return pdf->error;
	}
	result = pdf_page(pdf, bits, width, height, stride, dpi);
	if (result != PR201PDF_OK) {
		pdf_fail(pdf, result);
	}
	return pdf->error;
}

unsigned pr201pdf_page_count(const PR201PDF *pdf) {
	return pdf ? pdf->pages : 0;
}

int pr201pdf_close(PR201PDF *pdf) {
	unsigned n;
	long xref;
	int result;

	if (pdf == NULL) {
		return PR201PDF_EARG;
	}
	if ((pdf->error == PR201PDF_OK) && (pdf->pages == 0)) {
		/* A4 at 72 dpi, blank. */
		pdf_page(pdf, NULL, 595, 842, 75, 72);
	}
	pdf_begin_object(pdf, 1);
	pdf_printf(pdf, "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
	pdf_begin_object(pdf, 2);
	pdf_printf(pdf, "<< /Type /Pages /Count %u /Kids [", pdf->pages);
	for (n = 0; n < pdf->pages; n++) {
		pdf_printf(pdf, "%s%u 0 R", n ? " " : "", 3 + 3 * n);
	}
	pdf_printf(pdf, "] >>\nendobj\n");
	if (pdf->error == PR201PDF_OK) {
		xref = ftell(pdf->fp);
		if (xref < 0) {
			pdf_fail(pdf, PR201PDF_EWRITE);
		} else {
			pdf_printf(pdf, "xref\n0 %u\n0000000000 65535 f \n", pdf->objects + 1);
			for (n = 1; n <= pdf->objects; n++) {
				pdf_printf(pdf, "%010ld 00000 n \n", pdf->offsets[n]);
			}
			pdf_printf(pdf, "trailer\n<< /Size %u /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n",
			           pdf->objects + 1, xref);
		}
	}
	if ((fclose(pdf->fp) != 0)) {
		pdf_fail(pdf, PR201PDF_EWRITE);
	}
	result = pdf->error;
	free(pdf->offsets);
	free(pdf);
	return result;
}
