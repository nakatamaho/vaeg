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
#ifndef VAEG_SDL2_PRINTER_PDF_H
#define VAEG_SDL2_PRINTER_PDF_H

#include "compiler.h"

/* M164: session-scoped PC-PR201 printer whose pages are written to a PDF
 * file.  Guest printer bytes (port 10h data latched by the XPSTB strobe,
 * see commng_printer_strobe) are interpreted by io/pr201.c; every finished
 * page is rasterized at 160 dpi and appended to the PDF at once, and the
 * page in progress is finished by printer_pdf_close().  Like the raw
 * printer capture, the job is not rolled back by guest resets or state
 * loads.  The paper is chosen when a job starts. */

#ifdef __cplusplus
extern "C" {
#endif

/* Papers of a job (the PrinterPaper configuration value). */
enum {
	PRINTER_PDF_PAPER_A4 = 0,  /* A4 portrait cut sheet (default) */
	PRINTER_PDF_PAPER_C15 = 1, /* 15 x 11 inch continuous paper */
	PRINTER_PDF_PAPER_COUNT
};

/* Starts a job writing to path (replaced if it exists) on the given paper
 * (an invalid value is A4); SUCCESS or FAILURE with a message on stderr.
 * path NULL is no job and SUCCESS. */
BOOL printer_pdf_open(const char *path, UINT paper);
BOOL printer_pdf_attached(void);
/* The open job's path, paper and pages written so far (NULL, A4 and 0
 * without a job). */
const char *printer_pdf_path(void);
UINT printer_pdf_paper(void);
unsigned printer_pdf_page_count(void);
void printer_pdf_byte(BYTE data);
/* Finishes the job; FAILURE if the PDF could not be written completely. */
BOOL printer_pdf_close(void);

#ifdef __cplusplus
}
#endif

#endif
