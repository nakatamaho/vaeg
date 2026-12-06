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
#ifndef VAEG_IO_PR201_H
#define VAEG_IO_PR201_H

/* M164: NEC PC-PR201 printer command interpreter and page model.
 *
 * The logic is a port of X88000 1.5.3 (public-domain source by Manuke):
 * ParallelPR201.cpp (command parser and printer state), ParallelPrinter.cpp
 * (page and object model) and X88PrinterDrawer.cpp (drawing geometry, used
 * by sdl2/pr201_raster.cpp).
 *
 * Units.  Every coordinate stored in a page is a printer dot of 1/160 inch
 * (PR201_DPI).  Internally the head moves in X88000's "hi-resolution"
 * units: PR201_HIRES_X (6) per dot horizontally (1/960 inch) and
 * PR201_HIRES_Y (9) per dot vertically (1/1440 inch).  X88000 names the two
 * vertical multipliers 9 and 12 (HIRES_Y_NAT, HIRES_Y_COPY); both are in
 * the same 1/1440 inch unit: ESC T n advances n x 12 (n/120 inch) in native
 * mode and n x 9 (n/160 inch) in copy mode.
 *
 * Page geometry.  Object coordinates are relative to the head's movable
 * area: x = 0 is the leftmost head position, y = 0 the first head line of
 * the page.  The paper rectangle in the same coordinates is (paper_left,
 * paper_top, paper_width, paper_height); a renderer draws an object at
 * (x - paper_left, y - paper_top) on a paper_width x paper_height page.
 * The movable area is 13.6 inches (2176 dots) wide.  The default paper
 * (X88000's first selectable paper) is 15 x 11 inch continuous paper:
 * 2400 x 1760 dots with paper_left = -112.
 *
 * Pages.  Bytes are interpreted immediately.  A page is "completed" once
 * the head has advanced past it (form feed, line feeds past the page end,
 * or pr201_flush()); completed pages stay until pr201_drop_pages().  As in
 * X88000, trailing blank pages are reported only when a later page receives
 * content, and an object that crosses the bottom of continuous paper is
 * copied onto the next page as well.
 *
 * Memory is bounded by the PR201_MAX_* limits below; content beyond them is
 * dropped and PR201_ERR_LIMIT is set. */

#ifdef __cplusplus
extern "C" {
#endif

#define PR201_DPI 160
#define PR201_HIRES_X 6
#define PR201_HIRES_Y 9
#define PR201_MOVABLE_WIDTH 2176

/* Hard limits. */
#define PR201_MAX_PAGES 64                /* completed + current pages kept */
#define PR201_MAX_OBJECTS 65536           /* objects per page */
#define PR201_MAX_CHARS 262144            /* text characters per page */
#define PR201_MAX_GAIJI 1024              /* distinct glyph bitmaps per page */
#define PR201_MAX_DATA (8u * 1024 * 1024) /* image/gaiji bytes per page */

/* Error flags (pr201_errors).  UNSUPPORTED: an unknown command, or one that
 * X88000 accepts without effect on the page (colour, ANK font, character
 * decoration). */
#define PR201_ERR_UNSUPPORTED 0x01u
#define PR201_ERR_MALFORMED 0x02u /* bad parameter, or truncated at flush */
#define PR201_ERR_LIMIT 0x04u     /* content dropped at a PR201_MAX_* limit */
#define PR201_ERR_NOMEM 0x08u     /* content dropped on allocation failure */
#define PR201_ERR_DROPPED 0x10u   /* reverse feed onto a page already dropped */

/* Paper types (X88000 CParallelPrinter::PAPER_*). */
enum {
	PR201_PAPER_NONE = 0,
	PR201_PAPER_C10 = 1, /* 10 x 11 inch continuous */
	PR201_PAPER_C15 = 2, /* 15 x 11 inch continuous (default) */
	PR201_PAPER_A5V = 3,
	PR201_PAPER_A5H = 4,
	PR201_PAPER_A4V = 5,
	PR201_PAPER_A4H = 6,
	PR201_PAPER_A3V = 7, /* not selectable on the PR201 */
	PR201_PAPER_A3H = 8, /* not selectable on the PR201 */
	PR201_PAPER_B5V = 9,
	PR201_PAPER_B5H = 10,
	PR201_PAPER_B4V = 11,
	PR201_PAPER_B4H = 12,
	PR201_PAPER_HAGAKIV = 13,
	PR201_PAPER_HAGAKIH = 14
};

/* Object kinds. */
enum {
	PR201_OBJ_TEXT = 1,
	PR201_OBJ_IMAGE = 2
};

/* Text font type flags (X88000 CPrinterTextObject::FONT_*). */
enum {
	PR201_FONT_MINCHO = 0x0001,
	PR201_FONT_GOTHIC = 0x0002,
	PR201_FONT_COURIER = 0x0003,
	PR201_FONT_KIND = 0x00ff,
	PR201_FONT_VERT = 0x0100,
	PR201_FONT_STRONG = 0x0200,
	PR201_FONT_ITALIC = 0x0400
};

enum {
	PR201_PITCH_FIXED = 1,
	PR201_PITCH_VARIABLE = 2
};

/* Character types.  Codes: ANK/ASCII are the 8-bit code; KATAKANA and
 * HIRAGANA are the JIS X 0201 katakana code minus 80h (21h-5Fh); CG is the
 * semigraphic index (20h-5Fh); KANJI is the JIS X 0208 code; GAIJI is the
 * download code and uses PR201CHAR.gaiji.  NULL is an empty cell that only
 * carries spacing and lines. */
enum {
	PR201_CHAR_NULL = 0,
	PR201_CHAR_ANK = 1,
	PR201_CHAR_ASCII = 2,
	PR201_CHAR_KATAKANA = 3,
	PR201_CHAR_HIRAGANA = 4,
	PR201_CHAR_CG = 5,
	PR201_CHAR_KANJI = 6,
	PR201_CHAR_GAIJI = 7
};

/* Line type: width in dots in bits 0-7, kind in bits 8-15. */
enum {
	PR201_LINE_NONE = 0x0000,
	PR201_LINE_WIDTH = 0x00ff,
	PR201_LINE_UPPER = 0x0100,
	PR201_LINE_UNDER = 0x0200,
	PR201_LINE_KIND = 0xff00
};

typedef struct {
	unsigned short code;
	unsigned char type; /* PR201_CHAR_* */
	short width;        /* glyph cell width in dots */
	short left_gap;     /* dots before the cell (may be negative) */
	short right_gap;    /* dots after the cell (may be negative) */
	int gaiji;          /* index into PR201PAGE.gaiji, or -1 */
} PR201CHAR;

/* A 1-bit bitmap stored column-major: column x occupies vbytes bytes at
 * data + offset + x * vbytes; bit (y % 8) of byte y / 8 is row y, set =
 * black. */
typedef struct {
	unsigned short code;
	int cx_dot;
	int cy_dot;
	int vbytes;
	unsigned offset; /* into PR201PAGE.data */
} PR201GAIJI;

typedef struct {
	int kind;                /* PR201_OBJ_* */
	int x, y, width, height; /* dots, movable-area coordinates */
	/* PR201_OBJ_TEXT */
	int font_type;                   /* PR201_FONT_* */
	int pitch_type;                  /* PR201_PITCH_* */
	int char_height;                 /* dots; equals height */
	int line_type;                   /* PR201_LINE_* */
	unsigned first_char, char_count; /* into PR201PAGE.chars */
	/* PR201_OBJ_IMAGE (layout as PR201GAIJI) */
	int horz_dpi, vert_dpi;
	int cx_dot, cy_dot, vbytes;
	unsigned offset; /* into PR201PAGE.data */
} PR201OBJECT;

typedef struct {
	int paper;                                            /* PR201_PAPER_* */
	int paper_left, paper_top, paper_width, paper_height; /* dots */
	int area_width, area_height;                          /* movable area, dots */
	unsigned object_count;
	const PR201OBJECT *objects;
	unsigned char_count;
	const PR201CHAR *chars;
	unsigned gaiji_count;
	const PR201GAIJI *gaiji;
	unsigned data_size;
	const unsigned char *data;
} PR201PAGE;

typedef struct pr201 PR201;

/* NULL on allocation failure.  The printer starts in power-on state. */
PR201 *pr201_create(void);
void pr201_destroy(PR201 *p);
/* Power-on state (X88000 Initialize + Reset); discards all pages and keeps
 * the selected paper and centering. */
void pr201_reset(PR201 *p);
/* Interpret one strobed data byte. */
void pr201_write(PR201 *p, unsigned char byte);
/* End of job: abandon a partial command (PR201_ERR_MALFORMED) and complete
 * every page that has content. */
void pr201_flush(PR201 *p);
unsigned pr201_page_count(const PR201 *p);
/* Completed page index (0 = oldest kept); NULL when out of range.  The
 * pointer is valid until the next call that changes the printer. */
const PR201PAGE *pr201_page(const PR201 *p, unsigned index);
/* Free the first count completed pages. */
void pr201_drop_pages(PR201 *p, unsigned count);
unsigned pr201_errors(const PR201 *p);
void pr201_clear_errors(PR201 *p);
/* Select one of X88000's selectable papers (C15, C10, A4V/H, A5V/H, B4V/H,
 * B5V/H, HAGAKIV/H); returns 0 on success, -1 when not selectable.  As in
 * X88000 this discards all pages, so drain completed pages first. */
int pr201_select_paper(PR201 *p, int paper);
int pr201_selected_paper(const PR201 *p);
/* Cut-sheet paper centering in the movable area (X88000 default: on). */
void pr201_set_paper_centering(PR201 *p, int centering);

#ifdef __cplusplus
}
#endif

#endif
