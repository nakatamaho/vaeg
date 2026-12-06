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

/* M164: the PDF writer of printed pages (sdl2/pr201_pdf.c). */

#include "pr201_pdf.h"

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

/* RunLengthDecode (PDF 32000-1 7.4.5); returns the decoded size or -1. */
static long rle_decode(const unsigned char *in, size_t n, unsigned char *out, size_t cap) {
	size_t i = 0;
	size_t o = 0;

	while (i < n) {
		unsigned length = in[i++];
		if (length == 128) {
			return (i == n) ? (long)o : -1;
		}
		if (length < 128) {
			if ((i + length + 1 > n) || (o + length + 1 > cap)) {
				return -1;
			}
			memcpy(out + o, in + i, length + 1);
			i += length + 1;
			o += length + 1;
		} else {
			unsigned run = 257 - length;
			if ((i >= n) || (o + run > cap)) {
				return -1;
			}
			memset(out + o, in[i++], run);
			o += run;
		}
	}
	return -1; /* no end-of-data marker */
}

static void test_rle(void) {
	unsigned char in[4096];
	unsigned char enc[4200];
	unsigned char dec[4096];
	unsigned seed = 1;
	size_t n;
	int pattern;

	for (pattern = 0; pattern < 4; pattern++) {
		for (n = 0; n < sizeof(in); n++) {
			seed = seed * 1103515245u + 12345u;
			switch (pattern) {
			case 0:
				in[n] = 0;
				break;
			case 1:
				in[n] = (unsigned char)(seed >> 16);
				break;
			case 2:
				in[n] = (unsigned char)((n / 37) & 1 ? 0xff : (seed >> 20));
				break;
			default:
				in[n] = (unsigned char)((n % 3) == 0 ? 0xaa : 0x55);
				break;
			}
		}
		for (n = 0; n <= sizeof(in); n += (n < 300) ? 1 : 397) {
			size_t size = pr201pdf_rle_encode(in, n, enc);
			CHECK("M164_PDF_RLE_BOUND", size <= pr201pdf_rle_bound(n));
			CHECK("M164_PDF_RLE_ROUNDTRIP", (rle_decode(enc, size, dec, sizeof(dec)) == (long)n) &&
			                                    (memcmp(in, dec, n) == 0));
		}
	}
}

static char *read_file(const char *path, long *size) {
	FILE *file = fopen(path, "rb");
	char *data;

	if (file == NULL) {
		return NULL;
	}
	fseek(file, 0, SEEK_END);
	*size = ftell(file);
	fseek(file, 0, SEEK_SET);
	data = (char *)malloc((size_t)*size + 1);
	if ((data == NULL) || (fread(data, 1, (size_t)*size, file) != (size_t)*size)) {
		fclose(file);
		free(data);
		return NULL;
	}
	data[*size] = '\0';
	fclose(file);
	return data;
}

static const char *find(const char *data, long size, const char *text) {
	long length = (long)strlen(text);
	long i;

	for (i = 0; i + length <= size; i++) {
		if (memcmp(data + i, text, (size_t)length) == 0) {
			return data + i;
		}
	}
	return NULL;
}

/* Every cross-reference entry points at its "N 0 obj" and startxref at the
 * table; returns the number of objects. */
static int check_xref(const char *data, long size) {
	const char *startxref = find(data, size, "startxref\n");
	long xref;
	unsigned count;
	unsigned n;
	const char *entry;

	if (startxref == NULL) {
		return -1;
	}
	xref = strtol(startxref + 10, NULL, 10);
	if ((xref <= 0) || (xref >= size) || (strncmp(data + xref, "xref\n0 ", 7) != 0)) {
		return -1;
	}
	count = (unsigned)strtoul(data + xref + 7, NULL, 10);
	entry = strchr(data + xref + 7, '\n') + 1 + 20; /* skip the free entry */
	for (n = 1; n < count; n++) {
		char head[32];
		long offset = strtol(entry, NULL, 10);
		snprintf(head, sizeof(head), "%u 0 obj\n", n);
		if ((offset <= 0) || (offset >= size) ||
		    (strncmp(data + offset, head, strlen(head)) != 0)) {
			return -1;
		}
		entry += 20;
	}
	return (int)count - 1;
}

static void test_document(void) {
	const char *path = "pr201_pdf_test.pdf";
	unsigned char page[3 * 10];
	PR201PDF *pdf = NULL;
	char *data;
	long size = 0;

	memset(page, 0, sizeof(page));
	page[0] = 0x80;
	CHECK("M164_PDF_OPEN", pr201pdf_open(path, &pdf) == PR201PDF_OK);
	CHECK("M164_PDF_BAD_GEOMETRY", pr201pdf_add_page(pdf, page, 20, 10, 2, 160) == PR201PDF_EARG);
	CHECK("M164_PDF_PAGE1", pr201pdf_add_page(pdf, page, 20, 10, 3, 160) == PR201PDF_OK);
	CHECK("M164_PDF_PAGE2", pr201pdf_add_page(pdf, page, 24, 10, 3, 160) == PR201PDF_OK);
	CHECK("M164_PDF_COUNT", pr201pdf_page_count(pdf) == 2);
	CHECK("M164_PDF_CLOSE", pr201pdf_close(pdf) == PR201PDF_OK);
	data = read_file(path, &size);
	CHECK("M164_PDF_READ", data != NULL);
	if (data != NULL) {
		CHECK("M164_PDF_HEADER", strncmp(data, "%PDF-1.4\n", 9) == 0);
		CHECK("M164_PDF_EOF", (size > 6) && (strcmp(data + size - 6, "%%EOF\n") == 0));
		CHECK("M164_PDF_PAGES",
		      find(data, size, "/Type /Pages /Count 2 /Kids [3 0 R 6 0 R]") != NULL);
		CHECK("M164_PDF_IMAGE", find(data, size, "/Width 20 /Height 10") != NULL);
		CHECK("M164_PDF_FILTER", find(data, size, "/Filter /RunLengthDecode") != NULL);
		/* 20 x 10 dots at 160 dpi: 9 x 4.5 points */
		CHECK("M164_PDF_MEDIABOX", find(data, size, "/MediaBox [0 0 9.0000 4.5000]") != NULL);
		CHECK("M164_PDF_XREF", check_xref(data, size) == 8);
		free(data);
	}

	CHECK("M164_PDF_EMPTY_OPEN", pr201pdf_open(path, &pdf) == PR201PDF_OK);
	CHECK("M164_PDF_EMPTY_CLOSE", pr201pdf_close(pdf) == PR201PDF_OK);
	data = read_file(path, &size);
	CHECK("M164_PDF_EMPTY_ONE_PAGE", (data != NULL) && (find(data, size, "/Count 1 ") != NULL) &&
	                                     (check_xref(data, size) == 5));
	free(data);
	remove(path);
	CHECK("M164_PDF_OPEN_FAIL",
	      pr201pdf_open("no-such-directory/x.pdf", &pdf) == PR201PDF_EOPEN && pdf == NULL);
}

int main(void) {
	test_rle();
	test_document();
	if (failures != 0) {
		printf("%u failure(s)\n", failures);
		return 1;
	}
	printf("pr201 pdf: all checks passed\n");
	return 0;
}
