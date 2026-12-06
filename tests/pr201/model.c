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

/* M164: the PC-PR201 command interpreter and page model (io/pr201.c). */

#include "pr201.h"

#include <stdio.h>
#include <string.h>

static unsigned failures;

#define CHECK(code, cond)                                                                          \
	do {                                                                                           \
		if (!(cond)) {                                                                             \
			printf("FAIL %s (%s:%d)\n", code, __FILE__, __LINE__);                                 \
			failures++;                                                                            \
		}                                                                                          \
	} while (0)

static void send(PR201 *p, const char *bytes, size_t n) {
	size_t i;
	for (i = 0; i < n; i++) {
		pr201_write(p, (unsigned char)bytes[i]);
	}
}

#define SEND(p, literal) send((p), (literal), sizeof(literal) - 1)

static void test_ank_text(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;

	CHECK("M164_PR201_CREATE", p != NULL);
	SEND(p, "AB\r\nC\f");
	CHECK("M164_PR201_ANK_ERRORS", pr201_errors(p) == 0);
	CHECK("M164_PR201_ANK_PAGES", pr201_page_count(p) == 1);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_ANK_PAGE", page != NULL);
	if (page != NULL) {
		CHECK("M164_PR201_PAPER_C15", (page->paper == PR201_PAPER_C15) &&
		                                  (page->paper_width == 2400) &&
		                                  (page->paper_height == 1760) &&
		                                  (page->paper_left == -112) && (page->paper_top == 0));
		CHECK("M164_PR201_ANK_OBJECTS", page->object_count == 2);
		CHECK("M164_PR201_ANK_CHARS", page->char_count == 3);
		if (page->object_count == 2) {
			const PR201OBJECT *o = &page->objects[0];
			CHECK("M164_PR201_ANK_MERGED", (o->kind == PR201_OBJ_TEXT) && (o->char_count == 2) &&
			                                   (o->x == 0) && (o->y == 0) && (o->width == 32) &&
			                                   (o->height == 24));
			CHECK("M164_PR201_ANK_CODES",
			      (page->chars[0].type == PR201_CHAR_ANK) && (page->chars[0].code == 'A') &&
			          (page->chars[1].code == 'B') && (page->chars[0].width == 16));
			o = &page->objects[1];
			/* 1/6 inch line feed: 240/1440 inch, head line 26 dots */
			CHECK("M164_PR201_LINE_FEED", (o->x == 0) && (o->y == 26));
		}
	}
	pr201_drop_pages(p, 1);
	CHECK("M164_PR201_DROP", pr201_page_count(p) == 0);
	SEND(p, "\f\f");
	CHECK("M164_PR201_BLANK_FF", pr201_page_count(p) == 0);
	pr201_destroy(p);
}

static void test_kanji(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;

	SEND(p, "\x1bK\x30\x21\x30\x22\x1bH"
	        "A\f");
	page = pr201_page(p, 0);
	CHECK("M164_PR201_KANJI_PAGE", page != NULL);
	if (page != NULL) {
		CHECK("M164_PR201_KANJI_CHARS", page->char_count == 3);
		CHECK("M164_PR201_KANJI_CODE",
		      (page->chars[0].type == PR201_CHAR_KANJI) && (page->chars[0].code == 0x3021) &&
		          (page->chars[1].code == 0x3022) && (page->chars[0].width == 24));
		/* the ANK character follows on the same line and joins the object */
		CHECK("M164_PR201_KANJI_PITCH",
		      (page->object_count == 1) && (page->objects[0].width == 64) &&
		          (page->chars[2].type == PR201_CHAR_ANK) && (page->chars[2].width == 16));
	}
	pr201_destroy(p);
}

static void test_page_end_by_line_feeds(void) {
	PR201 *p = pr201_create();
	int i;

	SEND(p, "A");
	for (i = 0; i < 65; i++) {
		SEND(p, "\n");
	}
	CHECK("M164_PR201_LF_NOT_YET", pr201_page_count(p) == 0);
	SEND(p, "\n"); /* 66 lines of 1/6 inch: 11 inches */
	CHECK("M164_PR201_LF_PAGE_END", pr201_page_count(p) == 1);
	pr201_destroy(p);
}

static void test_images(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;
	static const char image24[] = "\x1bJ0002\x01\x02\x03\x04\x05\x06";

	send(p, image24, sizeof(image24) - 1);
	SEND(p, "\x1bS0001\x0f");
	pr201_flush(p);
	CHECK("M164_PR201_IMAGE_ERRORS", pr201_errors(p) == 0);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_IMAGE_PAGE", page != NULL);
	if (page != NULL) {
		CHECK("M164_PR201_IMAGE_OBJECTS", page->object_count == 2);
		if (page->object_count == 2) {
			const PR201OBJECT *o = &page->objects[0];
			CHECK("M164_PR201_IMAGE_24",
			      (o->kind == PR201_OBJ_IMAGE) && (o->cx_dot == 2) && (o->cy_dot == 24) &&
			          (o->vbytes == 3) && (o->width == 2) && (o->height == 24) &&
			          (memcmp(page->data + o->offset, "\x01\x02\x03\x04\x05\x06", 6) == 0));
			o = &page->objects[1];
			/* the 8-bit image spreads its low nibble over the even rows */
			CHECK("M164_PR201_IMAGE_8", (o->x == 2) && (o->cy_dot == 16) && (o->vbytes == 2) &&
			                                (page->data[o->offset] == 0x55) &&
			                                (page->data[o->offset + 1] == 0x00));
		}
	}
	pr201_destroy(p);
}

static void test_gaiji(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;
	unsigned char pattern[72];
	int i;

	for (i = 0; i < 72; i++) {
		pattern[i] = (unsigned char)(i + 1);
	}
	SEND(p, "\x1b+\x76\x21");
	send(p, (const char *)pattern, sizeof(pattern));
	SEND(p, "\x1bK\x76\x21\x76\x22");
	pr201_flush(p);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_GAIJI_PAGE", page != NULL);
	if (page != NULL) {
		CHECK("M164_PR201_GAIJI_CHAR", (page->char_count == 2) &&
		                                   (page->chars[0].type == PR201_CHAR_GAIJI) &&
		                                   (page->chars[0].gaiji == 0) && (page->gaiji_count == 1));
		/* an unregistered gaiji code prints as a space (2121h) */
		CHECK("M164_PR201_GAIJI_MISSING",
		      (page->chars[1].type == PR201_CHAR_KANJI) && (page->chars[1].code == 0x2121));
		if (page->gaiji_count == 1) {
			const PR201GAIJI *g = &page->gaiji[0];
			CHECK("M164_PR201_GAIJI_BITMAP",
			      (g->code == 0x7621) && (g->cx_dot == 24) && (g->cy_dot == 24) &&
			          (g->vbytes == 3) && (memcmp(page->data + g->offset, pattern, 72) == 0));
		}
	}
	pr201_destroy(p);
}

static void test_continuous_paper_clone(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;
	int i;

	SEND(p, "\x1b"
	        "B"); /* 1/8 inch: 20 dots */
	for (i = 0; i < 87; i++) {
		SEND(p, "\n");
	}
	SEND(p, "A\f");
	CHECK("M164_PR201_CLONE_FIRST", pr201_page_count(p) == 1);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_CLONE_Y",
	      (page != NULL) && (page->object_count == 1) && (page->objects[0].y == 1740));
	pr201_drop_pages(p, 1);
	pr201_flush(p);
	CHECK("M164_PR201_CLONE_SECOND", pr201_page_count(p) == 1);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_CLONE_COPY",
	      (page != NULL) && (page->object_count == 1) && (page->objects[0].y == -20));
	pr201_destroy(p);
}

static void test_errors(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;

	SEND(p, "\x1bLx");
	CHECK("M164_PR201_MALFORMED", pr201_errors(p) == PR201_ERR_MALFORMED);
	pr201_clear_errors(p);
	SEND(p, "\x1bZ");
	CHECK("M164_PR201_UNSUPPORTED", pr201_errors(p) == PR201_ERR_UNSUPPORTED);
	pr201_clear_errors(p);
	SEND(p, "A");
	CHECK("M164_PR201_RECOVERED", pr201_errors(p) == 0);
	SEND(p, "\x1bJ00");
	pr201_flush(p);
	CHECK("M164_PR201_TRUNCATED", pr201_errors(p) == PR201_ERR_MALFORMED);
	page = pr201_page(p, 0);
	CHECK("M164_PR201_FLUSH_PAGE",
	      (pr201_page_count(p) == 1) && (page != NULL) && (page->char_count == 1));
	pr201_destroy(p);
}

static void test_page_limit(void) {
	PR201 *p = pr201_create();
	int i;

	for (i = 0; i < PR201_MAX_PAGES + 6; i++) {
		SEND(p, "A\f");
	}
	CHECK("M164_PR201_LIMIT_FLAG", (pr201_errors(p) & PR201_ERR_LIMIT) != 0);
	CHECK("M164_PR201_LIMIT_PAGES", pr201_page_count(p) == PR201_MAX_PAGES);
	pr201_drop_pages(p, PR201_MAX_PAGES);
	pr201_clear_errors(p);
	SEND(p, "A\f");
	/* the six pages whose content was dropped come out blank before it */
	CHECK("M164_PR201_LIMIT_DRAINED", (pr201_errors(p) == 0) && (pr201_page_count(p) == 7));
	pr201_destroy(p);
}

static void test_paper(void) {
	PR201 *p = pr201_create();
	const PR201PAGE *page;

	CHECK("M164_PR201_A3_REJECTED", pr201_select_paper(p, PR201_PAPER_A3V) == -1);
	CHECK("M164_PR201_A4", pr201_select_paper(p, PR201_PAPER_A4V) == 0);
	CHECK("M164_PR201_SELECTED", pr201_selected_paper(p) == PR201_PAPER_A4V);
	SEND(p, "A\f");
	page = pr201_page(p, 0);
	/* 210 x 297 mm, centred in the 13.6-inch head travel */
	CHECK("M164_PR201_A4_GEOMETRY",
	      (page != NULL) && (page->paper_width == 1322) && (page->paper_height == 1870) &&
	          (page->paper_left == (2176 - 1322) / 2) && (page->paper == PR201_PAPER_A4V));
	/* the cut sheet is short by the 80/254-inch top and bottom margins */
	CHECK("M164_PR201_A4_TOP", (page != NULL) && (page->paper_top == -(80 * 160) / 254 + 12));
	pr201_drop_pages(p, pr201_page_count(p));

	/* without centering the sheet's left edge is the leftmost column */
	pr201_set_paper_centering(p, 0);
	SEND(p, "\rA\f"); /* a form feed keeps the head's column */
	page = pr201_page(p, 0);
	CHECK("M164_PR201_A4_UNCENTERED", (page != NULL) && (page->paper_left == 0) &&
	                                      (page->object_count == 1) && (page->objects[0].x == 0));
	pr201_drop_pages(p, pr201_page_count(p));

	/* line feeds past the bottom of the sheet load the next sheet */
	{
		int i;
		SEND(p, "A");
		for (i = 0; i < 70; i++) {
			pr201_write(p, '\n');
		}
		SEND(p, "B");
		pr201_flush(p);
		CHECK("M164_PR201_A4_NEXT_SHEET", pr201_page_count(p) == 2);
		page = pr201_page(p, 1);
		CHECK("M164_PR201_A4_NEXT_SHEET_TEXT",
		      (page != NULL) && (page->paper == PR201_PAPER_A4V) && (page->object_count == 1));
	}
	pr201_destroy(p);
}

/* Arbitrary bytes must neither crash nor grow memory without bound. */
static void test_random_stream(void) {
	PR201 *p = pr201_create();
	unsigned seed = 164;
	unsigned i;

	for (i = 0; i < 400000u; i++) {
		seed = seed * 1103515245u + 12345u;
		pr201_write(p, (unsigned char)(seed >> 16));
		if (pr201_page_count(p) > 8) {
			pr201_drop_pages(p, pr201_page_count(p));
		}
	}
	pr201_flush(p);
	CHECK("M164_PR201_RANDOM_BOUNDED", pr201_page_count(p) <= PR201_MAX_PAGES);
	pr201_destroy(p);
}

int main(void) {
	test_ank_text();
	test_kanji();
	test_page_end_by_line_feeds();
	test_images();
	test_gaiji();
	test_continuous_paper_clone();
	test_errors();
	test_page_limit();
	test_paper();
	test_random_stream();
	if (failures != 0) {
		printf("%u failure(s)\n", failures);
		return 1;
	}
	printf("pr201 model: all checks passed\n");
	return 0;
}
