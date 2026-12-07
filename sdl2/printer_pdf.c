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
#include "printer_pdf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pr201.h"
#include "pr201_pdf.h"
#include "pr201_raster.h"

/* The GUI font embedded by CMake (assets/NotoSansJP-Regular.ttf). */
extern const unsigned char vaeg_gui_font_ttf[];
extern const unsigned int vaeg_gui_font_ttf_size;

static PR201 *printer;
static PR201PDF *document;
static char *document_path;
static BOOL raster_ready;
static BOOL job_failed;
static UINT job_paper;

static void report_pdf_error(int code) {
	static const char *const text[] = {"ok",           "cannot create the file", "write failed",
	                                   "invalid page", "out of memory",          "too many pages"};
	if (!job_failed) {
		fprintf(stderr, "Error: printer PDF %s: %s\n", document_path,
		        (code >= 0 && code <= PR201PDF_ELIMIT) ? text[code] : "error");
	}
	job_failed = TRUE;
}

/* Rasterizes and writes every page the printer has finished. */
static void output_pages(void) {
	unsigned index;
	unsigned count;
	PR201BITMAP bitmap;
	int result;

	count = pr201_page_count(printer);
	for (index = 0; index < count; index++) {
		if (job_failed) {
			continue;
		}
		if (pr201_raster_page(pr201_page(printer, index), &bitmap) != 0) {
			fprintf(stderr, "Error: printer PDF %s: page %u could not be drawn\n", document_path,
			        pr201pdf_page_count(document) + 1);
			job_failed = TRUE;
			continue;
		}
		result = pr201pdf_add_page(document, bitmap.bits, bitmap.width, bitmap.height,
		                           bitmap.stride, PR201_DPI);
		pr201_raster_free(&bitmap);
		if (result != PR201PDF_OK) {
			report_pdf_error(result);
		}
	}
	if (count != 0) {
		pr201_drop_pages(printer, count);
	}
}

BOOL printer_pdf_open(const char *path, UINT paper) {
	int result;
	size_t length;

	if (path == NULL) {
		return SUCCESS;
	}
	if (document != NULL) {
		fprintf(stderr, "Error: printer PDF: a job is already open\n");
		return FAILURE;
	}
	job_failed = FALSE;
	length = strlen(path) + 1;
	document_path = (char *)malloc(length);
	if (document_path == NULL) {
		fprintf(stderr, "Error: printer PDF: out of memory\n");
		return FAILURE;
	}
	memcpy(document_path, path, length);
	if (pr201_raster_init(vaeg_gui_font_ttf, (size_t)vaeg_gui_font_ttf_size) != 0) {
		fprintf(stderr, "Error: printer PDF: the font could not be loaded\n");
		printer_pdf_close();
		return FAILURE;
	}
	raster_ready = TRUE;
	printer = pr201_create();
	if (printer == NULL) {
		fprintf(stderr, "Error: printer PDF: out of memory\n");
		printer_pdf_close();
		return FAILURE;
	}
	job_paper = (paper == PRINTER_PDF_PAPER_C15) ? PRINTER_PDF_PAPER_C15 : PRINTER_PDF_PAPER_A4;
	/* Both papers are selectable; the PR201's power-on paper is C15. */
	(void)pr201_select_paper(printer, (job_paper == PRINTER_PDF_PAPER_C15) ? PR201_PAPER_C15
	                                                                       : PR201_PAPER_A4V);
	/* X88000 centres a cut sheet in the 13.6-inch head travel, which leaves
	 * the first 2.7 inches of every line off an A4 sheet; with centering off
	 * (X88000's other setting) the sheet starts at the leftmost column. */
	pr201_set_paper_centering(printer, 0);
	result = pr201pdf_open(path, &document);
	if (result != PR201PDF_OK) {
		report_pdf_error(result);
		printer_pdf_close();
		return FAILURE;
	}
	return SUCCESS;
}

BOOL printer_pdf_attached(void) {
	return document != NULL;
}

const char *printer_pdf_path(void) {
	return (document != NULL) ? document_path : NULL;
}

UINT printer_pdf_paper(void) {
	return (document != NULL) ? job_paper : PRINTER_PDF_PAPER_A4;
}

unsigned printer_pdf_page_count(void) {
	return pr201pdf_page_count(document);
}

void printer_pdf_byte(BYTE data) {
	if (document == NULL) {
		return;
	}
	pr201_write(printer, data);
	if (pr201_page_count(printer) != 0) {
		output_pages();
	}
}

BOOL printer_pdf_close(void) {
	unsigned errors;
	int result;
	BOOL ok;

	if (printer != NULL && document != NULL) {
		pr201_flush(printer);
		output_pages();
		errors = pr201_errors(printer);
		if (errors & PR201_ERR_UNSUPPORTED) {
			fprintf(stderr,
			        "Warning: printer PDF %s: unsupported PC-PR201 commands were "
			        "ignored\n",
			        document_path);
		}
		if (errors & PR201_ERR_MALFORMED) {
			fprintf(stderr, "Warning: printer PDF %s: an incomplete command was dropped\n",
			        document_path);
		}
		if (errors & PR201_ERR_LIMIT) {
			fprintf(stderr,
			        "Warning: printer PDF %s: page content beyond the limit was "
			        "dropped\n",
			        document_path);
		}
		if (errors & (PR201_ERR_NOMEM | PR201_ERR_DROPPED)) {
			fprintf(stderr,
			        "Warning: printer PDF %s: page content was dropped (out of memory, or "
			        "reverse feed onto a page already written)\n",
			        document_path);
		}
	}
	if (document != NULL) {
		fprintf(stderr, "printer PDF %s: %u page(s)\n", document_path,
		        pr201pdf_page_count(document));
		result = pr201pdf_close(document);
		document = NULL;
		if (result != PR201PDF_OK) {
			report_pdf_error(result);
		}
	}
	if (printer != NULL) {
		pr201_destroy(printer);
		printer = NULL;
	}
	if (raster_ready) {
		pr201_raster_shutdown();
		raster_ready = FALSE;
	}
	free(document_path);
	document_path = NULL;
	ok = job_failed ? FAILURE : SUCCESS;
	job_failed = FALSE;
	return ok;
}
