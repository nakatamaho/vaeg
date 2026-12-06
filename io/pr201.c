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

/* M164: NEC PC-PR201 command interpreter and page model.
 *
 * Ported to C99 from X88000 1.5.3 by Manuke (public domain):
 * ParallelPR201.cpp/.h (CParallelPR201 and its command states) and
 * ParallelPrinter.cpp/.h (CParallelPrinter, CPrinterPage, the text, image
 * and gaiji objects).  The command decoding, head movement, paper geometry,
 * VFU and object merging follow those files; the differences are listed in
 * docs/agents/tasks/M164_pr201_pdf.md (bounded buffers, page draining, the
 * dot-image line wrap). */

#include "pr201.h"

#include <stdlib.h>
#include <string.h>

/* X88000 CParallelPR201 constants. */
enum {
	HEAD_DOTS = 24,
	HIRES_X = PR201_HIRES_X,
	HIRES_Y_NAT = 9,
	HIRES_Y_COPY = 12,
	PICA_WIDTH = 16 * HIRES_X,
	ELITE_WIDTH = (15 * 160 * HIRES_X) / 180,
	CONDENSE_WIDTH = (14 * 160 * HIRES_X) / 240,
	PROPORTIONAL_WIDTH = 14 * HIRES_X,
	KANJI_070_WIDTH = (24 * 160 * HIRES_X) / 240,
	KANJI_095_WIDTH = (24 * 160 * HIRES_X) / 180,
	KANJI_105_WIDTH = 24 * HIRES_X,
	KANJI_120_WIDTH = (30 * 160 * HIRES_X) / 180,
	KANJI_1_5_PITCH = (1 * 160 * HIRES_X) / 5,
	KANJI_1_6_PITCH = (1 * 160 * HIRES_X) / 6,
	KANJI_3_20_PITCH = (3 * 160 * HIRES_X) / 20,
	KANJI_2_15_PITCH = (2 * 160 * HIRES_X) / 15,
	KANJI_1_10_PITCH = (1 * 160 * HIRES_X) / 10,
	NORMAL_HEIGHT = 24,
	CXPICA = 16,
	CXELITE = 15,
	CXCONDENSE = 14,
	CXKANJI = 24,
	CXGAIJI16 = 16,
	CYNORMAL = 24,
	CYGAIJI16 = 16,
	VFU_CH_MAX = 6,
	VFU_LEN_MAX = 128,
	HORZTAB_MAX = 36,
	SBGAIJI_MAX = 127,
	DBGAIJI_MAX = 256,
	TAB_CAP = VFU_LEN_MAX + 16,
	PARAM_MAX = 1024 /* vaeg bound for one command's parameters */
};

enum {
	METHOD_HDPICA = 1,
	METHOD_HSPICA = 2,
	METHOD_ELITE = 3,
	METHOD_CONDENSE = 4,
	METHOD_PROPORTIONAL = 5,
	METHOD_KANJI = 6,
	METHOD_VKANJI = 7
};

enum {
	SCRIPT_NONE = 0,
	SCRIPT_SUPER = 1,
	SCRIPT_SUB = 2
};
enum {
	SMALLKANJI_V_HI = 0,
	SMALLKANJI_V_MID = 1,
	SMALLKANJI_V_LO = 2
};
enum {
	USEFONT_DEFAULT = 0,
	USEFONT_ITALIC = 1,
	USEFONT_COURIER = 2,
	USEFONT_GOTHIC = 3
};

/* Command states (CPR201*CommandState).  Every sub-state returns to the
 * ANK or kanji state it was entered from. */
enum {
	ST_ANK = 0,
	ST_KANJI,
	ST_ESC,
	ST_FS,
	ST_US,
	ST_VFU,
	ST_IMAGE,
	ST_GAIJI
};

typedef struct {
	int count;
	int pos[TAB_CAP];
} TABSET;

typedef struct {
	unsigned short code;
	int cx_dot, cy_dot, vbytes;
	unsigned serial;
	unsigned char *data; /* vbytes * cx_dot */
} GAIJIREG;

typedef struct {
	PR201PAGE pub;
	PR201OBJECT *objects;
	unsigned object_cap;
	PR201CHAR *chars;
	unsigned char_cap;
	PR201GAIJI *gaiji;
	unsigned *gaiji_serial;
	unsigned gaiji_cap;
	unsigned char *data;
	unsigned data_cap;
} PAGE;

/* An object about to be added (one character, or one image). */
typedef struct {
	PR201OBJECT obj;
	PR201CHAR ch;
	const GAIJIREG *gaiji;
	const unsigned char *image; /* image data, vbytes * cx_dot */
} NEWOBJ;

struct pr201 {
	unsigned errors;
	/* CParallelPrinter */
	int current_page;   /* absolute page number */
	unsigned page_base; /* absolute number of pages[0] */
	unsigned page_count;
	PAGE *pages[PR201_MAX_PAGES];
	int area_width, area_height;
	int paper_left, paper_top, paper_width, paper_height;
	int head_x, head_y;
	int head_height;
	int sheet_feeder;
	int exist_paper;
	/* CParallelPR201 */
	int selected_paper;
	int paper_centering;
	int reverse_feed;
	int head_x_hr, head_y_hr;
	int lf_height_hr;
	int lf_height_on_cr_hr;
	int left_margin_hr, right_margin_hr;
	TABSET horz_tabs;
	int horz_tab_skipping;
	TABSET vert_tabs_hr[VFU_CH_MAX];
	int vfu_ofs_y_hr;
	int vfu_page_height_hr;
	int vfu_page_bottom_hr;
	int printing_method;
	int kanji_width_hr;
	int kanji_pitch_hr;
	int fix_dot_space_left, fix_dot_space_right;
	int horz_zoom, vert_zoom;
	int use_font;
	int strong_mode;
	int hiragana_mode;
	int script_mode;
	int copy_mode;
	int half_kanji_vert_mode;
	int half_vert_kanji_comb_mode;
	int half_vert_kanji_combinating;
	int small_kanji_vert_pos;
	int small_kanji_comb_mode;
	int small_kanji_combinating;
	int line_draw_mode;
	int under_line;
	int line_width;
	int char_repeat_count;
	int download_char_use;
	GAIJIREG gaiji_sb[SBGAIJI_MAX];
	int gaiji_sb_count;
	GAIJIREG gaiji_db[DBGAIJI_MAX];
	int gaiji_db_count;
	unsigned gaiji_serial;
	/* command states */
	int state;
	int base_state; /* ST_ANK or ST_KANJI */
	unsigned char kanji_first;
	unsigned char params[PARAM_MAX];
	int param_count;
	unsigned char image_kind;
	int image_cx;
	int image_need;
	unsigned char *image_buf;
	int image_count;
	unsigned short gaiji_code;
	int gaiji_cx, gaiji_cy, gaiji_left, gaiji_right;
	int gaiji_need;
};

static int max_i(int a, int b) {
	return (a > b) ? a : b;
}

static int min_i(int a, int b) {
	return (a < b) ? a : b;
}

/* ---- sorted integer sets (std::set<int>) ---- */

static int tab_lower(const TABSET *t, int v) {
	int i = 0;
	while ((i < t->count) && (t->pos[i] < v)) {
		i++;
	}
	return i;
}

static int tab_upper(const TABSET *t, int v) {
	int i = 0;
	while ((i < t->count) && (t->pos[i] <= v)) {
		i++;
	}
	return i;
}

static void tab_insert(TABSET *t, int v) {
	int i = tab_lower(t, v);
	if ((i < t->count) && (t->pos[i] == v)) {
		return;
	}
	if (t->count >= TAB_CAP) {
		return;
	}
	memmove(&t->pos[i + 1], &t->pos[i], (size_t)(t->count - i) * sizeof(t->pos[0]));
	t->pos[i] = v;
	t->count++;
}

static int tab_erase(TABSET *t, int v) {
	int i = tab_lower(t, v);
	if ((i >= t->count) || (t->pos[i] != v)) {
		return 0;
	}
	memmove(&t->pos[i], &t->pos[i + 1], (size_t)(t->count - i - 1) * sizeof(t->pos[0]));
	t->count--;
	return 1;
}

/* ---- pages ---- */

static void page_free(PAGE *page) {
	if (page == NULL) {
		return;
	}
	free(page->objects);
	free(page->chars);
	free(page->gaiji);
	free(page->gaiji_serial);
	free(page->data);
	free(page);
}

static int grow(void **buffer, unsigned *cap, unsigned need, size_t size) {
	unsigned next;
	void *grown;

	if (need <= *cap) {
		return 1;
	}
	next = (*cap != 0) ? *cap : 16;
	while (next < need) {
		next *= 2;
	}
	grown = realloc(*buffer, (size_t)next * size);
	if (grown == NULL) {
		return 0;
	}
	*buffer = grown;
	*cap = next;
	return 1;
}

static void discard_all_pages(PR201 *p) {
	unsigned i;

	for (i = 0; i < p->page_count; i++) {
		page_free(p->pages[i]);
		p->pages[i] = NULL;
	}
	p->page_count = 0;
	p->page_base = 0;
}

/* Index of `serial` among the page's gaiji, copying the bitmap in first. */
static int page_gaiji(PR201 *p, PAGE *page, const GAIJIREG *g) {
	unsigned i;
	unsigned size;
	PR201GAIJI *entry;

	for (i = 0; i < page->pub.gaiji_count; i++) {
		if (page->gaiji_serial[i] == g->serial) {
			return (int)i;
		}
	}
	size = (unsigned)(g->vbytes * g->cx_dot);
	if ((page->pub.gaiji_count >= PR201_MAX_GAIJI) ||
	    (page->pub.data_size + size > PR201_MAX_DATA)) {
		p->errors |= PR201_ERR_LIMIT;
		return -2;
	}
	if (page->pub.gaiji_count + 1 > page->gaiji_cap) {
		unsigned cap = page->gaiji_cap;
		unsigned *serials;
		if (!grow((void **)&page->gaiji, &cap, page->pub.gaiji_count + 1, sizeof(page->gaiji[0]))) {
			p->errors |= PR201_ERR_NOMEM;
			return -2;
		}
		serials = (unsigned *)realloc(page->gaiji_serial, cap * sizeof(unsigned));
		if (serials == NULL) {
			p->errors |= PR201_ERR_NOMEM;
			return -2;
		}
		page->gaiji_serial = serials;
		page->gaiji_cap = cap;
	}
	if (!grow((void **)&page->data, &page->data_cap, page->pub.data_size + size, 1)) {
		p->errors |= PR201_ERR_NOMEM;
		return -2;
	}
	entry = &page->gaiji[page->pub.gaiji_count];
	entry->code = g->code;
	entry->cx_dot = g->cx_dot;
	entry->cy_dot = g->cy_dot;
	entry->vbytes = g->vbytes;
	entry->offset = page->pub.data_size;
	if (size != 0) {
		memcpy(page->data + page->pub.data_size, g->data, size);
	}
	page->pub.data_size += size;
	page->gaiji_serial[page->pub.gaiji_count] = g->serial;
	return (int)page->pub.gaiji_count++;
}

/* CPrinterTextObject::IsAppendable / CPrinterImageObject::IsAppendable */
static int appendable(const PR201OBJECT *last, const PR201OBJECT *obj) {
	if (last->kind != obj->kind) {
		return 0;
	}
	if (obj->kind == PR201_OBJ_TEXT) {
		return (obj->font_type == last->font_type) && (obj->pitch_type == last->pitch_type) &&
		       (obj->char_height == last->char_height) && (obj->line_type == last->line_type) &&
		       (obj->x == last->x + last->width) && (obj->y == last->y);
	}
	if ((obj->horz_dpi != last->horz_dpi) || (obj->vert_dpi != last->vert_dpi)) {
		return 0;
	}
	return ((obj->y == last->y) && (obj->x == last->x + last->width) &&
	        (obj->cy_dot == last->cy_dot)) ||
	       ((obj->x == last->x) && (obj->y == last->y + last->height) &&
	        (obj->cx_dot == last->cx_dot) && (last->cy_dot % 8 == 0));
}

/* Moves the image of `last` to the end of the page data, so that it can
 * grow in place.  It already is there unless gaiji were added after it. */
static int image_to_end(PR201 *p, PAGE *page, PR201OBJECT *last, unsigned extra) {
	unsigned size = (unsigned)(last->vbytes * last->cx_dot);

	if (page->pub.data_size + size + extra > PR201_MAX_DATA) {
		p->errors |= PR201_ERR_LIMIT;
		return 0;
	}
	if (!grow((void **)&page->data, &page->data_cap, page->pub.data_size + size + extra, 1)) {
		p->errors |= PR201_ERR_NOMEM;
		return 0;
	}
	if (last->offset + size != page->pub.data_size) {
		memmove(page->data + page->pub.data_size, page->data + last->offset, size);
		last->offset = page->pub.data_size;
		page->pub.data_size += size;
	}
	return 1;
}

/* CPrinterPage::AddPrinterObject */
static void page_add(PR201 *p, PAGE *page, const NEWOBJ *n) {
	PR201OBJECT *last =
	    (page->pub.object_count != 0) ? &page->objects[page->pub.object_count - 1] : NULL;
	int merge = (last != NULL) && appendable(last, &n->obj);

	if (n->obj.kind == PR201_OBJ_TEXT) {
		PR201CHAR ch = n->ch;
		if (page->pub.char_count >= PR201_MAX_CHARS) {
			p->errors |= PR201_ERR_LIMIT;
			return;
		}
		if (!merge && (page->pub.object_count >= PR201_MAX_OBJECTS)) {
			p->errors |= PR201_ERR_LIMIT;
			return;
		}
		ch.gaiji = -1;
		if (n->gaiji != NULL) {
			ch.gaiji = page_gaiji(p, page, n->gaiji);
			if (ch.gaiji < -1) {
				return;
			}
		}
		if (!grow((void **)&page->chars, &page->char_cap, page->pub.char_count + 1,
		          sizeof(page->chars[0])) ||
		    (!merge && !grow((void **)&page->objects, &page->object_cap, page->pub.object_count + 1,
		                     sizeof(page->objects[0])))) {
			p->errors |= PR201_ERR_NOMEM;
			return;
		}
		page->chars[page->pub.char_count++] = ch;
		if (merge) {
			last = &page->objects[page->pub.object_count - 1];
			last->char_count++;
			last->width += n->obj.width;
		} else {
			PR201OBJECT *obj = &page->objects[page->pub.object_count++];
			*obj = n->obj;
			obj->first_char = page->pub.char_count - 1;
			obj->char_count = 1;
		}
		return;
	}

	/* image */
	{
		unsigned size = (unsigned)(n->obj.vbytes * n->obj.cx_dot);
		if (merge) {
			if (!image_to_end(p, page, last, size)) {
				return;
			}
			if (n->obj.y == last->y) {
				/* side by side: columns follow */
				memcpy(page->data + page->pub.data_size, n->image, size);
				page->pub.data_size += size;
				last->width += n->obj.width;
				last->cx_dot += n->obj.cx_dot;
			} else {
				/* below: interleave each column (CPrinterImageObject::Append) */
				int cy_new = last->cy_dot + n->obj.cy_dot;
				int vb_new = (cy_new + 7) / 8;
				unsigned new_size = (unsigned)(vb_new * last->cx_dot);
				unsigned char *merged = (unsigned char *)malloc(new_size ? new_size : 1);
				int x;
				if (merged == NULL) {
					p->errors |= PR201_ERR_NOMEM;
					return;
				}
				for (x = 0; x < last->cx_dot; x++) {
					memcpy(merged + x * vb_new, page->data + last->offset + x * last->vbytes,
					       (size_t)last->vbytes);
					memcpy(merged + x * vb_new + last->vbytes, n->image + x * n->obj.vbytes,
					       (size_t)n->obj.vbytes);
				}
				page->pub.data_size = last->offset;
				if (!grow((void **)&page->data, &page->data_cap, last->offset + new_size, 1)) {
					free(merged);
					p->errors |= PR201_ERR_NOMEM;
					return;
				}
				memcpy(page->data + last->offset, merged, new_size);
				page->pub.data_size = last->offset + new_size;
				free(merged);
				last->height += n->obj.height;
				last->cy_dot = cy_new;
				last->vbytes = vb_new;
			}
			return;
		}
		if ((page->pub.object_count >= PR201_MAX_OBJECTS) ||
		    (page->pub.data_size + size > PR201_MAX_DATA)) {
			p->errors |= PR201_ERR_LIMIT;
			return;
		}
		if (!grow((void **)&page->objects, &page->object_cap, page->pub.object_count + 1,
		          sizeof(page->objects[0])) ||
		    !grow((void **)&page->data, &page->data_cap, page->pub.data_size + size, 1)) {
			p->errors |= PR201_ERR_NOMEM;
			return;
		}
		{
			PR201OBJECT *obj = &page->objects[page->pub.object_count++];
			*obj = n->obj;
			obj->offset = page->pub.data_size;
			if (size != 0) {
				memcpy(page->data + page->pub.data_size, n->image, size);
			}
			page->pub.data_size += size;
		}
	}
}

static PAGE *page_at(PR201 *p, int absolute) {
	PAGE *page;

	if (absolute < (int)p->page_base) {
		p->errors |= PR201_ERR_DROPPED;
		return NULL;
	}
	while ((unsigned)absolute >= p->page_base + p->page_count) {
		if (p->page_count >= PR201_MAX_PAGES) {
			p->errors |= PR201_ERR_LIMIT;
			return NULL;
		}
		page = (PAGE *)calloc(1, sizeof(PAGE));
		if (page == NULL) {
			p->errors |= PR201_ERR_NOMEM;
			return NULL;
		}
		p->pages[p->page_count++] = page;
	}
	return p->pages[absolute - (int)p->page_base];
}

/* CParallelPrinter::AddPrinterObject: an object that crosses the bottom of
 * continuous paper is also put on the next page. */
static void add_object(PR201 *p, NEWOBJ *n) {
	PAGE *page;
	int clone = (!p->sheet_feeder && (n->obj.y + n->obj.height > p->paper_height));

	if (clone) {
		page = page_at(p, p->current_page + 1);
		if (page == NULL) {
			return;
		}
	}
	page = page_at(p, p->current_page);
	if (page != NULL) {
		page_add(p, page, n);
	}
	if (clone) {
		page = page_at(p, p->current_page + 1);
		if (page != NULL) {
			n->obj.y -= p->paper_height;
			page_add(p, page, n);
			n->obj.y += p->paper_height;
		}
	}
}

/* ---- head and paper movement (CParallelPR201) ---- */

static void set_head_x_hr(PR201 *p, int x_hr) {
	p->head_x_hr = x_hr;
	p->head_x = x_hr / HIRES_X;
}

static void set_head_y_hr(PR201 *p, int y_hr) {
	p->head_y_hr = y_hr;
	p->head_y = y_hr / HIRES_Y_NAT;
}

static int head_move_hr(PR201 *p, int move_hr) {
	int result = 1;
	int x_hr = p->head_x_hr + move_hr;

	if (x_hr < p->left_margin_hr) {
		x_hr = p->left_margin_hr;
		result = 0;
	} else if (x_hr > p->right_margin_hr) {
		x_hr = p->right_margin_hr;
		result = 0;
	}
	set_head_x_hr(p, x_hr);
	p->horz_tab_skipping = 0;
	return result;
}

static int head_move(PR201 *p, int move) {
	return head_move_hr(p, move * HIRES_X);
}

static int do_page_feed(PR201 *p, int feed_page);

static int do_dot_feed_hr(PR201 *p, int feed_hr) {
	int area_hr = p->area_height * HIRES_Y_NAT;
	int feed = feed_hr;

	if (feed_hr == 0) {
		return 1;
	}
	if (p->sheet_feeder) {
		if (feed_hr < 0) {
			return 0;
		}
		while (feed > 0) {
			int y_new = p->head_y_hr + feed;
			if (p->vfu_page_bottom_hr >= 0) {
				if (y_new >= p->vfu_page_bottom_hr) {
					y_new = area_hr;
				}
			}
			if (y_new >= area_hr) {
				feed = area_hr - y_new;
				if (!do_page_feed(p, 1)) {
					return 0;
				}
			} else {
				feed = 0;
				p->vfu_ofs_y_hr = y_new;
				set_head_y_hr(p, y_new);
				p->exist_paper = 1;
			}
		}
	} else {
		int ofs_new = p->vfu_ofs_y_hr + feed;
		int vfu_page = (feed_hr >= 0)
		                   ? (ofs_new / p->vfu_page_height_hr)
		                   : (-(p->vfu_page_height_hr - ofs_new - 1) / p->vfu_page_height_hr);
		int y_new;
		int page;
		if (p->vfu_page_bottom_hr >= 0) {
			if (ofs_new - vfu_page * p->vfu_page_height_hr > p->vfu_page_bottom_hr) {
				if (feed_hr >= 0) {
					vfu_page++;
					ofs_new = vfu_page * p->vfu_page_height_hr;
				} else {
					ofs_new = vfu_page * p->vfu_page_height_hr + p->vfu_page_bottom_hr;
				}
				feed = ofs_new - p->vfu_ofs_y_hr;
			}
		}
		if (vfu_page != 0) {
			ofs_new -= vfu_page * p->vfu_page_height_hr;
		}
		p->vfu_ofs_y_hr = ofs_new;
		y_new = p->head_y_hr + feed;
		page = (feed_hr >= 0) ? (y_new / area_hr) : (-(area_hr - y_new - 1) / area_hr);
		if (page != 0) {
			int current_new = p->current_page + page;
			if (current_new >= 0) {
				p->current_page = current_new;
				y_new -= page * area_hr;
			} else {
				p->current_page = 0;
				y_new = 0;
			}
		}
		set_head_y_hr(p, y_new);
	}
	return 1;
}

static int do_page_feed(PR201 *p, int feed_page) {
	int i;

	if (feed_page == 0) {
		return 1;
	}
	if (p->sheet_feeder) {
		if (feed_page <= 0) {
			return 0;
		}
		p->current_page += feed_page;
		p->head_y = 0;
		p->head_y_hr = 0;
		p->vfu_ofs_y_hr = 0;
		p->exist_paper = 0;
		return 1;
	}
	if (feed_page > 0) {
		for (i = 0; i < feed_page; i++) {
			int feed_hr = (p->vfu_page_bottom_hr < 0)
			                  ? (p->vfu_page_height_hr - p->vfu_ofs_y_hr)
			                  : (p->vfu_page_bottom_hr - p->vfu_ofs_y_hr + 1);
			if (!do_dot_feed_hr(p, feed_hr)) {
				return 0;
			}
		}
	} else {
		for (i = 0; i > feed_page; i--) {
			int feed_hr =
			    (p->vfu_page_bottom_hr < 0)
			        ? (-p->vfu_ofs_y_hr - p->head_height)
			        : (-p->vfu_ofs_y_hr - (p->vfu_page_height_hr - p->vfu_page_bottom_hr));
			if (!do_dot_feed_hr(p, feed_hr)) {
				return 0;
			}
		}
	}
	return 1;
}

static int carriage_return(PR201 *p) {
	int result = 1;

	if (p->lf_height_on_cr_hr != 0) {
		int feed_hr = p->lf_height_on_cr_hr;
		p->lf_height_on_cr_hr = 0;
		result = do_dot_feed_hr(p, feed_hr);
	}
	head_move_hr(p, p->left_margin_hr - p->head_x_hr);
	return result;
}

static int line_feed(PR201 *p) {
	int feed_hr = p->reverse_feed ? -p->lf_height_hr : p->lf_height_hr;

	if (p->lf_height_on_cr_hr != 0) {
		feed_hr += p->lf_height_on_cr_hr;
		p->lf_height_on_cr_hr = 0;
	}
	return do_dot_feed_hr(p, feed_hr);
}

static int page_feed(PR201 *p) {
	if (p->lf_height_on_cr_hr != 0) {
		int feed_hr = p->lf_height_on_cr_hr;
		p->lf_height_on_cr_hr = 0;
		if (!do_dot_feed_hr(p, feed_hr)) {
			return 0;
		}
	}
	return do_page_feed(p, p->reverse_feed ? -1 : 1);
}

static int horz_tab(PR201 *p) {
	int i = tab_lower(&p->horz_tabs, p->head_x_hr);
	int target;

	if (i >= p->horz_tabs.count) {
		return 0;
	}
	if (p->horz_tabs.pos[i] == p->head_x_hr) {
		if (!p->horz_tab_skipping) {
			p->horz_tab_skipping = 1;
			return 1;
		}
		p->horz_tab_skipping = 0;
		if (++i >= p->horz_tabs.count) {
			return 0;
		}
	}
	target = p->horz_tabs.pos[i];
	if ((target < p->left_margin_hr) || (target > p->right_margin_hr)) {
		return 0;
	}
	return head_move_hr(p, target - p->head_x_hr);
}

static int exec_vfu(PR201 *p, int channel) {
	int feed_hr = 0;
	int feed_page = 0;
	TABSET *t;
	int i;

	if ((channel < 0) || (channel >= VFU_CH_MAX)) {
		return 0;
	}
	t = &p->vert_tabs_hr[channel];
	if (!p->reverse_feed) {
		i = tab_upper(t, p->vfu_ofs_y_hr);
		if ((i < t->count) &&
		    ((p->vfu_page_bottom_hr < 0) || (t->pos[i] < p->vfu_page_bottom_hr))) {
			feed_hr = t->pos[i] - p->vfu_ofs_y_hr;
		} else if ((p->vfu_page_bottom_hr >= 0) && (p->vfu_ofs_y_hr < p->vfu_page_bottom_hr)) {
			feed_hr = p->vfu_page_bottom_hr - p->vfu_ofs_y_hr;
		} else {
			feed_page = 1;
		}
		if (p->sheet_feeder && (feed_hr != 0) && (p->head_y_hr + feed_hr > p->area_height)) {
			feed_hr = 0;
			feed_page = 1;
		}
	} else {
		i = tab_lower(t, p->vfu_ofs_y_hr - 1);
		if ((i != 0) && (t->count > 0)) {
			i--;
			feed_hr = t->pos[i] - p->vfu_ofs_y_hr;
		} else if (p->vfu_ofs_y_hr > 0) {
			feed_hr = -p->vfu_ofs_y_hr;
		} else {
			feed_hr = -p->vfu_page_height_hr;
			if (p->vfu_page_bottom_hr >= 0) {
				feed_hr += p->vfu_page_bottom_hr;
			} else if (t->count > 0) {
				feed_hr += t->pos[t->count - 1];
			}
		}
	}
	if (feed_page != 0) {
		return do_page_feed(p, feed_page);
	}
	if (feed_hr != 0) {
		return do_dot_feed_hr(p, feed_hr);
	}
	return 1;
}

static void set_vfu(PR201 *p, const unsigned char *params, int count) {
	int channel;
	int i;
	int line_count = 1;

	for (channel = 0; channel < VFU_CH_MAX; channel++) {
		p->vert_tabs_hr[channel].count = 0;
	}
	for (i = 0; i < count - 1; i += 2) {
		if ((params[i] & 0x41) == 0x41) {
			i += 2;
			break;
		}
	}
	tab_insert(&p->vert_tabs_hr[0], 0);
	if (!p->sheet_feeder) {
		p->vfu_ofs_y_hr = 0;
	}
	p->vfu_page_height_hr = (11 * PR201_DPI) * HIRES_Y_NAT;
	p->vfu_page_bottom_hr = -1;
	for (; i < count - 1; i += 2) {
		if ((params[i] & 0x40) != 0) {
			int pos_hr = (line_count * PR201_DPI * HIRES_Y_NAT) / 6;
			for (channel = 0; channel < VFU_CH_MAX; channel++) {
				if ((params[i] & (0x01 << channel)) != 0) {
					tab_insert(&p->vert_tabs_hr[channel], pos_hr);
				}
			}
			if ((params[i] & 0x01) != 0) {
				if ((p->vfu_page_bottom_hr < 0) && ((params[i] & 0x02) != 0)) {
					p->vfu_page_bottom_hr = pos_hr;
				} else {
					p->vfu_page_height_hr = pos_hr;
					break;
				}
			}
			if (++line_count >= VFU_LEN_MAX) {
				p->vfu_page_height_hr = pos_hr;
				break;
			}
		}
	}
}

/* ---- text and images ---- */

static int current_font_type(const PR201 *p, int ascii) {
	int font = PR201_FONT_MINCHO;

	switch (p->use_font) {
	case USEFONT_ITALIC:
		font |= PR201_FONT_ITALIC;
		break;
	case USEFONT_COURIER:
		font = ascii ? PR201_FONT_COURIER : PR201_FONT_MINCHO;
		break;
	case USEFONT_GOTHIC:
		font = PR201_FONT_GOTHIC;
		break;
	default:
		break;
	}
	if (p->strong_mode) {
		font |= PR201_FONT_STRONG;
	}
	return font;
}

static int current_line_type(const PR201 *p) {
	return p->line_draw_mode
	           ? (p->line_width | (p->under_line ? PR201_LINE_UNDER : PR201_LINE_UPPER))
	           : PR201_LINE_NONE;
}

static int current_char_pitch_hr(const PR201 *p) {
	switch (p->printing_method) {
	case METHOD_ELITE:
		return ELITE_WIDTH;
	case METHOD_CONDENSE:
		return CONDENSE_WIDTH;
	default:
		return PICA_WIDTH;
	}
}

/* CParallelPR201::OutputText */
static int output_text(PR201 *p, int font_type, int pitch_type, unsigned short text, int char_type,
                       int width_hr, int height, int left_hr, int right_hr, int line_type,
                       int v_ofs, int horz_zoom, int vert_zoom, int head_back,
                       const GAIJIREG *gaiji) {
	int width_hr2 = width_hr;
	int height2 = height;
	int left_hr2 = left_hr;
	int right_hr2 = right_hr;
	int v_ofs2 = v_ofs;
	int pitch_hr;
	int head_x_old;
	int pitch;
	int width, left, right, excess;
	NEWOBJ n;

	if (horz_zoom > 1) {
		width_hr2 *= horz_zoom;
		left_hr2 *= horz_zoom;
		right_hr2 *= horz_zoom;
	} else if (horz_zoom < -1) {
		width_hr2 /= -horz_zoom;
		left_hr2 /= -horz_zoom;
		right_hr2 /= -horz_zoom;
	}
	if (vert_zoom > 1) {
		height2 *= vert_zoom;
		v_ofs2 *= vert_zoom;
	} else if (vert_zoom < -1) {
		height2 /= -vert_zoom;
		v_ofs2 /= -vert_zoom;
	}
	pitch_hr = left_hr2 + width_hr2 + right_hr2;
	if (p->head_x_hr + pitch_hr > p->right_margin_hr) {
		carriage_return(p);
		line_feed(p);
	}
	if (vert_zoom > 1) {
		int feed_on_cr_hr = HEAD_DOTS * (vert_zoom - 1) * HIRES_Y_NAT;
		if ((p->vfu_page_bottom_hr >= 0) &&
		    (p->head_y_hr + feed_on_cr_hr > p->vfu_page_bottom_hr)) {
			page_feed(p);
		}
		if (p->lf_height_on_cr_hr < feed_on_cr_hr) {
			p->lf_height_on_cr_hr = feed_on_cr_hr;
		}
	}
	if (head_back && (p->head_x_hr - pitch_hr >= p->left_margin_hr)) {
		head_move_hr(p, -pitch_hr);
	}
	head_x_old = p->head_x;
	head_move_hr(p, pitch_hr);
	pitch = p->head_x - head_x_old;
	width = width_hr2 / HIRES_X;
	left = left_hr2 / HIRES_X;
	right = right_hr2 / HIRES_X;
	excess = pitch - (left + width + right);
	left += (excess + 1) / 2;
	right += excess / 2;

	memset(&n, 0, sizeof(n));
	n.obj.kind = PR201_OBJ_TEXT;
	n.obj.x = head_x_old;
	n.obj.y = p->head_y + v_ofs2;
	n.obj.width = left + width + right;
	n.obj.height = height2;
	n.obj.font_type = font_type;
	n.obj.pitch_type = pitch_type;
	n.obj.char_height = height2;
	n.obj.line_type = line_type;
	n.ch.code = text;
	n.ch.type = (unsigned char)char_type;
	n.ch.width = (short)width;
	n.ch.left_gap = (short)left;
	n.ch.right_gap = (short)right;
	n.gaiji = gaiji;
	add_object(p, &n);
	p->exist_paper = 1;
	return 1;
}

static const GAIJIREG *find_gaiji(const GAIJIREG *list, int count, unsigned short code) {
	int i;

	for (i = 0; i < count; i++) {
		if (list[i].code == code) {
			return &list[i];
		}
	}
	return NULL;
}

/* CParallelPR201::OutputTextSB */
static int output_text_sb(PR201 *p, unsigned char byte) {
	int font_type = current_font_type(p, 0);
	int pitch_type = PR201_PITCH_FIXED;
	int width_hr = PICA_WIDTH;
	int height = NORMAL_HEIGHT;
	int v_ofs = 0;
	int left_hr = p->fix_dot_space_left * HIRES_X;
	int right_hr = p->fix_dot_space_right * HIRES_X;
	int line_type = current_line_type(p);
	const GAIJIREG *gaiji = NULL;
	int head_back = 0;
	int draw_line = 0;
	int char_type = PR201_CHAR_ANK;
	unsigned short text = byte;

	switch (p->printing_method) {
	case METHOD_ELITE:
		width_hr = ELITE_WIDTH;
		break;
	case METHOD_CONDENSE:
		width_hr = CONDENSE_WIDTH;
		break;
	case METHOD_PROPORTIONAL:
		pitch_type = PR201_PITCH_VARIABLE;
		width_hr = PROPORTIONAL_WIDTH;
		if (strchr(" \"',.:;^`|", byte) != NULL && byte != 0) {
			width_hr /= 2;
		} else if (strchr("!()*+-/0123456789<=>?I[]_i{}~", byte) != NULL && byte != 0) {
			width_hr = (width_hr * 3) / 4;
		}
		break;
	default:
		width_hr = PICA_WIDTH;
		break;
	}
	if (p->download_char_use) {
		unsigned short code = 0;
		switch (p->printing_method) {
		case METHOD_HSPICA:
			code = 0x0100;
			break;
		case METHOD_ELITE:
			code = 0x0200;
			break;
		case METHOD_CONDENSE:
			code = 0x0300;
			break;
		case METHOD_PROPORTIONAL:
			code = 0x0400;
			break;
		default:
			break;
		}
		if (p->hiragana_mode) {
			code = (unsigned short)(code + 0x0500);
		}
		code = (unsigned short)(code + byte);
		gaiji = find_gaiji(p->gaiji_sb, p->gaiji_sb_count, code);
		if (gaiji != NULL) {
			char_type = PR201_CHAR_GAIJI;
			if (p->printing_method == METHOD_PROPORTIONAL) {
				width_hr = gaiji->cx_dot * HIRES_X;
			}
		}
	}
	if (char_type != PR201_CHAR_GAIJI) {
		if (((byte >= 0x80) && (byte <= 0x9f)) || (byte >= 0xe0)) {
			char_type = PR201_CHAR_CG;
			text = (unsigned short)((byte < 0xe0) ? (text - 0x60) : (text - 0xa0));
		} else if (p->hiragana_mode && (byte >= 0xa0) && (byte <= 0xdf)) {
			char_type = PR201_CHAR_HIRAGANA;
			text = (unsigned short)(text - 0x80);
		}
	}
	if (((char_type == PR201_CHAR_ASCII) || (char_type == PR201_CHAR_ANK) ||
	     (char_type == PR201_CHAR_GAIJI)) &&
	    (text >= 0x20) && (text <= 0x7e)) {
		font_type = current_font_type(p, 1);
	}
	switch (p->script_mode) {
	case SCRIPT_SUPER:
		height /= 2;
		draw_line = (line_type != PR201_LINE_NONE);
		break;
	case SCRIPT_SUB:
		height /= 2;
		v_ofs = height;
		draw_line = (line_type != PR201_LINE_NONE);
		break;
	default:
		break;
	}
	p->half_vert_kanji_comb_mode = 0;
	p->small_kanji_comb_mode = 0;
	if (draw_line) {
		if (!output_text(p, font_type, pitch_type, 0, PR201_CHAR_NULL, width_hr, NORMAL_HEIGHT,
		                 left_hr, right_hr, line_type, 0, max_i(p->horz_zoom, 1),
		                 max_i(p->vert_zoom, 1), 0, NULL)) {
			return 0;
		}
		line_type = PR201_LINE_NONE;
		head_back = 1;
	}
	return output_text(p, font_type, pitch_type, text, char_type, width_hr, height, left_hr,
	                   right_hr, line_type, v_ofs, max_i(p->horz_zoom, 1), max_i(p->vert_zoom, 1),
	                   head_back, gaiji);
}

/* CParallelPR201::OutputTextDB */
static int output_text_db(PR201 *p, unsigned short text) {
	unsigned char hi = (unsigned char)(text >> 8);
	unsigned char lo = (unsigned char)text;
	int half = (hi == 0);
	int vkanji = (p->printing_method == METHOD_VKANJI);
	int font_type;
	int pitch_type = PR201_PITCH_FIXED;
	int width_hr = p->kanji_width_hr;
	int pitch_hr = max_i(p->kanji_pitch_hr, p->kanji_width_hr);
	int height = NORMAL_HEIGHT;
	int v_ofs = 0;
	int line_type = current_line_type(p);
	int horz_zoom = p->horz_zoom;
	int vert_zoom = p->vert_zoom;
	const GAIJIREG *gaiji = NULL;
	int char_type;
	int head_back = 0;
	int draw_line = 0;
	int gap_hr, left_hr, right_hr;

	if (vkanji && half && !p->half_kanji_vert_mode) {
		vkanji = 0;
	}
	font_type = current_font_type(p, 0) | (vkanji ? PR201_FONT_VERT : 0);
	if (!half) {
		char_type = PR201_CHAR_KANJI;
		if (((hi >= 0x76) && (hi <= 0x77) && (lo >= 0x20) && (lo <= 0x7f)) ||
		    ((hi == 0x78) && (lo >= 0x20) && (lo <= 0x5f))) {
			gaiji = find_gaiji(p->gaiji_db, p->gaiji_db_count, text);
			if (gaiji != NULL) {
				char_type = PR201_CHAR_GAIJI;
			} else {
				text = 0x2121;
			}
		}
		if (horz_zoom < 1) {
			if ((hi >= 0x30) && (hi <= 0x7f)) {
				if (vkanji) {
					horz_zoom = 1;
				}
			} else if ((hi < 0x21) || (hi > 0x27)) {
				horz_zoom = 1;
			}
		}
		if (vert_zoom < 1) {
			if ((hi >= 0x30) && (hi <= 0x7f)) {
				if (!vkanji) {
					vert_zoom = 1;
				}
			} else if ((hi < 0x21) || (hi > 0x27)) {
				vert_zoom = 1;
			}
		}
		if (vert_zoom < 1) {
			if (!p->small_kanji_comb_mode) {
				if (p->small_kanji_vert_pos == SMALLKANJI_V_MID) {
					v_ofs += height / 2;
				} else if (p->small_kanji_vert_pos == SMALLKANJI_V_LO) {
					v_ofs += height;
				}
				draw_line = (line_type != PR201_LINE_NONE);
			} else if (!p->small_kanji_combinating) {
				p->small_kanji_combinating = 1;
				v_ofs += height;
				draw_line = (line_type != PR201_LINE_NONE);
			} else {
				p->small_kanji_comb_mode = 0;
				head_back = 1;
				line_type = PR201_LINE_NONE;
			}
		} else {
			p->small_kanji_comb_mode = 0;
		}
		p->half_vert_kanji_comb_mode = 0;
	} else {
		if (text < 0x80) {
			char_type = PR201_CHAR_ASCII;
		} else if (text < 0xa0) {
			text = (unsigned short)(text - 0x60);
			char_type = PR201_CHAR_HIRAGANA;
		} else if (text < 0xe0) {
			text = (unsigned short)(text - 0x80);
			char_type = PR201_CHAR_KATAKANA;
		} else {
			text = (unsigned short)(text - 0xa0);
			char_type = PR201_CHAR_HIRAGANA;
		}
		if (!vkanji) {
			width_hr /= 2;
			pitch_hr /= 2;
			p->half_vert_kanji_comb_mode = 0;
		} else {
			if (!p->half_vert_kanji_comb_mode) {
				v_ofs += height / 4;
				draw_line = (line_type != PR201_LINE_NONE);
			} else if (!p->half_vert_kanji_combinating) {
				p->half_vert_kanji_combinating = 1;
				v_ofs += height / 2;
				draw_line = (line_type != PR201_LINE_NONE);
			} else {
				p->half_vert_kanji_comb_mode = 0;
				head_back = 1;
				line_type = PR201_LINE_NONE;
			}
			height /= 2;
		}
		if (horz_zoom < 1) {
			horz_zoom = 1;
		}
		if (vert_zoom < 1) {
			vert_zoom = 1;
		}
		p->small_kanji_comb_mode = 0;
	}
	gap_hr = pitch_hr - width_hr;
	left_hr = (gap_hr + 1) / 2 + p->fix_dot_space_left * HIRES_X;
	right_hr = gap_hr / 2 + p->fix_dot_space_right * HIRES_X;
	if (draw_line) {
		if (!output_text(p, font_type, pitch_type, 0, PR201_CHAR_NULL, width_hr, NORMAL_HEIGHT,
		                 left_hr, right_hr, line_type, 0, horz_zoom, max_i(vert_zoom, 1), 0,
		                 NULL)) {
			return 0;
		}
		line_type = PR201_LINE_NONE;
		head_back = 1;
	}
	return output_text(p, font_type, pitch_type, text, char_type, width_hr, height, left_hr,
	                   right_hr, line_type, v_ofs, horz_zoom, vert_zoom, head_back, gaiji);
}

static int output_text_null(PR201 *p, int width_hr, int use_horz_zoom) {
	return output_text(p, current_font_type(p, 1), PR201_PITCH_FIXED, 0, PR201_CHAR_NULL, width_hr,
	                   NORMAL_HEIGHT, 0, 0, current_line_type(p), 0,
	                   use_horz_zoom ? max_i(p->horz_zoom, 1) : 1, max_i(p->vert_zoom, 1), 0, NULL);
}

/* One column byte of an 8-bit (ESC S / ESC V) image: four dots per half,
 * spread over the 16-dot head (CParallelPR201::OutputDotImage). */
static unsigned char spread_8bit(const PR201 *p, unsigned char data, int upper_half) {
	unsigned char b = upper_half ? data : (unsigned char)(data >> 4);
	b = (unsigned char)((b & 0x01) | ((b & 0x02) << 1) | ((b & 0x04) << 2) | ((b & 0x08) << 3));
	if (p->copy_mode) {
		b |= (unsigned char)(b << 1);
	}
	return b;
}

/* CParallelPR201::OutputDotImage and OutputDotRepeat.  `repeat` selects the
 * repeated column.  X88000 indexes the column data with the running dot
 * count and advances it twice when the image wraps at the right margin; here
 * each chunk is indexed from its own first column and the count advances
 * once, so a wrapped image continues on the next line. */
static int output_dots(PR201 *p, unsigned char kind, int cx_dot, const unsigned char *data,
                       int repeat) {
	int cy_dot = 0;
	int vbytes = 0;
	int dot_gap = 1;
	int x_dot = 0;

	switch (kind) {
	case 0x53: /* ESC S */
	case 0x56: /* ESC V */
		cy_dot = 16;
		vbytes = 1;
		break;
	case 0x49: /* ESC I */
	case 0x57: /* ESC W */
		cy_dot = 16;
		vbytes = 2;
		break;
	default: /* ESC J, ESC U */
		cy_dot = 24;
		vbytes = 3;
		break;
	}
	if ((kind == 0x53) && p->copy_mode) {
		dot_gap = 2;
	}
	if (p->horz_zoom > 1) {
		dot_gap *= p->horz_zoom;
	}
	while (x_dot < cx_dot) {
		int print_dot = cx_dot - x_dot;
		int crlf = 0;
		if (p->head_x_hr + print_dot * dot_gap * HIRES_X > p->right_margin_hr) {
			print_dot = (p->right_margin_hr - p->head_x_hr) / (dot_gap * HIRES_X);
			crlf = 1;
		}
		if (print_dot > 0) {
			NEWOBJ n;
			int obj_cx = print_dot * dot_gap;
			int obj_vb = (cy_dot + 7) / 8;
			unsigned char *image = (unsigned char *)calloc((size_t)(obj_cx * obj_vb), 1);
			int dot;
			if (image == NULL) {
				p->errors |= PR201_ERR_NOMEM;
				return 0;
			}
			for (dot = 0; dot < print_dot; dot++) {
				const unsigned char *col = repeat ? data : (data + (x_dot + dot) * vbytes);
				int y_dot;
				for (y_dot = 0; y_dot < cy_dot; y_dot += 8) {
					unsigned char b;
					if (vbytes == 1) {
						b = spread_8bit(p, col[0], y_dot == 0);
					} else {
						b = col[y_dot / 8];
					}
					image[dot * dot_gap * obj_vb + y_dot / 8] = b;
				}
			}
			memset(&n, 0, sizeof(n));
			n.obj.kind = PR201_OBJ_IMAGE;
			n.obj.x = p->head_x;
			n.obj.y = p->head_y;
			n.obj.horz_dpi = PR201_DPI;
			n.obj.vert_dpi = PR201_DPI;
			n.obj.cx_dot = obj_cx;
			n.obj.cy_dot = cy_dot;
			n.obj.vbytes = obj_vb;
			n.obj.width = obj_cx;
			n.obj.height = cy_dot;
			n.image = image;
			add_object(p, &n);
			free(image);
			head_move(p, print_dot * dot_gap);
		} else if (p->head_x_hr <= p->left_margin_hr) {
			return 0;
		}
		if (crlf) {
			carriage_return(p);
			line_feed(p);
		}
		x_dot += print_dot;
	}
	return 1;
}

static void free_gaiji_list(GAIJIREG *list, int *count) {
	int i;

	for (i = 0; i < *count; i++) {
		free(list[i].data);
	}
	*count = 0;
}

/* CParallelPR201::RegisterGaiji: a code replaces its earlier pattern. */
static void register_gaiji(PR201 *p, unsigned short code, int cx_dot, const unsigned char *src,
                           int src_vbytes, int src_cx, int left_gap) {
	GAIJIREG *list = (code < 0x7600) ? p->gaiji_sb : p->gaiji_db;
	int *count = (code < 0x7600) ? &p->gaiji_sb_count : &p->gaiji_db_count;
	int max = (code < 0x7600) ? SBGAIJI_MAX : DBGAIJI_MAX;
	int vbytes = (CYNORMAL + 7) / 8;
	int cx = min_i(src_cx, cx_dot);
	unsigned char *data;
	int i, x, y;

	for (i = 0; i < *count; i++) {
		if (list[i].code == code) {
			free(list[i].data);
			memmove(&list[i], &list[i + 1], (size_t)(*count - i - 1) * sizeof(list[0]));
			(*count)--;
			break;
		}
	}
	if (*count >= max) {
		return;
	}
	data = (unsigned char *)calloc((size_t)(vbytes * max_i(cx_dot, 1)), 1);
	if (data == NULL) {
		p->errors |= PR201_ERR_NOMEM;
		return;
	}
	for (x = 0; x < cx; x++) {
		if ((x + left_gap < 0) || (x + left_gap >= cx_dot)) {
			continue;
		}
		for (y = 0; y < src_vbytes; y++) {
			data[(x + left_gap) * vbytes + y] = src[x * src_vbytes + y];
		}
	}
	list[*count].code = code;
	list[*count].cx_dot = cx_dot;
	list[*count].cy_dot = CYNORMAL;
	list[*count].vbytes = vbytes;
	list[*count].serial = ++p->gaiji_serial;
	list[*count].data = data;
	(*count)++;
}

/* ---- command states ---- */

static void change_state(PR201 *p, int state) {
	p->state = state;
	/* CPR201*CommandState::Initialize */
	p->param_count = 0;
	p->image_count = 0;
	if (state == ST_KANJI) {
		p->kanji_first = 0xff;
	}
	if ((state == ST_ANK) || (state == ST_KANJI)) {
		p->base_state = state;
	}
}

static void back_to_base(PR201 *p) {
	change_state(p, p->base_state);
}

static int digits(const unsigned char *s, int n) {
	int v = 0;
	int i;

	for (i = 0; i < n; i++) {
		v = v * 10 + (s[i] - 0x30);
	}
	return v;
}

static int is_digit(unsigned char c) {
	return (c >= 0x30) && (c <= 0x39);
}

static void reset_state(PR201 *p);

/* CPR201CommandState::ProcessData: control codes common to ANK and kanji. */
static void control_code(PR201 *p, unsigned char byte) {
	switch (byte) {
	case 0x0d:
		carriage_return(p);
		break;
	case 0x0a:
		line_feed(p);
		break;
	case 0x09:
		horz_tab(p);
		break;
	case 0x0b:
		exec_vfu(p, 1);
		break;
	case 0x0c:
		page_feed(p);
		break;
	case 0x0e:
		p->horz_zoom = 2;
		p->vert_zoom = 1;
		break;
	case 0x0f:
		p->horz_zoom = 1;
		p->vert_zoom = 1;
		break;
	case 0x1d:
		change_state(p, ST_VFU);
		break;
	case 0x1b:
		change_state(p, ST_ESC);
		break;
	case 0x1c:
		change_state(p, ST_FS);
		break;
	case 0x1f:
		change_state(p, ST_US);
		break;
	default: /* CAN, DC1, DC3, BEL, EOT and the rest are ignored */
		break;
	}
}

static void start_image(PR201 *p, unsigned char kind, int cx_dot) {
	int need = 0;

	switch (kind) {
	case 0x53:
		need = cx_dot;
		break;
	case 0x49:
		need = cx_dot * 2;
		break;
	case 0x4a:
		need = cx_dot * 3;
		break;
	case 0x56:
		need = 1;
		break;
	case 0x57:
		need = 2;
		break;
	case 0x55:
		need = 3;
		break;
	default:
		break;
	}
	if (need <= 0) {
		back_to_base(p);
		return;
	}
	change_state(p, ST_IMAGE);
	p->image_kind = kind;
	p->image_cx = cx_dot;
	p->image_need = need;
}

static int start_gaiji(PR201 *p, unsigned short code, int cx_dot, int cy_dot, int left_gap,
                       int right_gap) {
	int need = ((cy_dot + 7) / 8) * cx_dot;

	if (need <= 0) {
		return 0;
	}
	change_state(p, ST_GAIJI);
	p->gaiji_code = code;
	p->gaiji_cx = cx_dot;
	p->gaiji_cy = cy_dot;
	p->gaiji_left = left_gap;
	p->gaiji_right = right_gap;
	p->gaiji_need = need;
	return 1;
}

/* Parses "n,n,...,n." lists (ESC ( / ESC )). */
static void horz_tab_list(PR201 *p, int set) {
	int left_hr = p->left_margin_hr;
	int pitch_hr = current_char_pitch_hr(p);
	int n = 0;
	int i;

	if (set) {
		p->horz_tabs.count = 0;
	}
	for (i = 1; i < p->param_count; i++) {
		unsigned char c = p->params[i];
		if ((c == 0x2e) || (c == 0x2c)) {
			int pos_hr;
			if (n < 1) {
				break;
			}
			pos_hr = left_hr + pitch_hr * (n - 1);
			if (set) {
				if (p->horz_tabs.count < HORZTAB_MAX) {
					tab_insert(&p->horz_tabs, pos_hr);
				}
			} else {
				tab_erase(&p->horz_tabs, pos_hr);
			}
			if (c == 0x2e) {
				break;
			}
			n = 0;
		} else if (is_digit(c)) {
			n = n * 10 + c - 0x30;
		}
	}
}

/* ESC v n,n,... . : simple VFU */
static void simple_vfu(PR201 *p) {
	unsigned char vfu[(99 + 1) * 2];
	int vfu_count = 0;
	int num_count = 0;
	int page_length = 0;
	int n = 0;
	int i, j;

	for (i = 1; i < p->param_count; i++) {
		unsigned char c = p->params[i];
		if ((c == 0x2e) || (c == 0x2c)) {
			if (num_count == 0) {
				if (n <= 0) {
					break;
				}
				page_length = n;
				vfu_count = (page_length + 1) * 2;
				memset(vfu, 0, (size_t)vfu_count);
				vfu[0] = 0x41;
				for (j = 1; j < page_length; j++) {
					vfu[j * 2] = 0x40;
				}
				vfu[page_length * 2] = 0x41;
			} else if (num_count == 1) {
				if (n >= page_length - 2) {
					vfu_count = 0;
					break;
				}
				vfu[(page_length - n - 1) * 2] = 0x43;
			} else {
				if ((n < 1) || (n >= page_length)) {
					vfu_count = 0;
					break;
				}
				vfu[(n - 1) * 2] |= 0x02;
			}
			num_count++;
			n = 0;
			if (c == 0x2e) {
				break;
			}
		} else if (is_digit(c)) {
			n = n * 10 + c - 0x30;
			if (n > 99) {
				vfu_count = 0;
				break;
			}
		}
	}
	if (vfu_count > 0) {
		set_vfu(p, vfu, vfu_count);
	}
}

/* CPR201ESCCommandState::ProcessData; returns 1 when the command ends. */
static int esc_command(PR201 *p, unsigned char byte) {
	const unsigned char *v = p->params;
	int size = p->param_count;
	unsigned char cmd = v[0];

	switch (cmd) {
	case 0x4e: /* ESC N : HS pica */
	case 0x48: /* ESC H : HD pica */
	case 0x45: /* ESC E : elite */
	case 0x51: /* ESC Q : condense */
	case 0x50: /* ESC P : proportional */
		p->printing_method = (cmd == 0x4e)   ? METHOD_HSPICA
		                     : (cmd == 0x45) ? METHOD_ELITE
		                     : (cmd == 0x51) ? METHOD_CONDENSE
		                     : (cmd == 0x50) ? METHOD_PROPORTIONAL
		                                     : METHOD_HDPICA;
		change_state(p, ST_ANK);
		return 0; /* the state is already changed */
	case 0x4b:    /* ESC K : kanji, horizontal glyphs */
	case 0x74:    /* ESC t : kanji, vertical glyphs */
		p->printing_method = (cmd == 0x74) ? METHOD_VKANJI : METHOD_KANJI;
		change_state(p, ST_KANJI);
		return 0;
	case 0x6e: /* ESC n0/n1 : NHS/SHS pica */
	case 0x64: /* ESC d0/d1/d2 : draft/fine */
	case 0x6b: /* ESC k : ignored */
	case 0x6d: /* ESC m : ignored */
		return size >= 2;
	case 0x4f: /* ESC O : ANK font */
		if (size >= 2) {
			p->errors |= PR201_ERR_UNSUPPORTED;
			return 1;
		}
		return 0;
	case 0x43: /* ESC C : colour */
		if (size >= 2) {
			p->errors |= PR201_ERR_UNSUPPORTED;
			return 1;
		}
		return 0;
	case 0x24: /* ESC $ : katakana */
		p->hiragana_mode = 0;
		return 1;
	case 0x26: /* ESC & : hiragana */
		p->hiragana_mode = 1;
		return 1;
	case 0x73: /* ESC s : super/subscript */
		if (size >= 2) {
			if (byte == 0x30) {
				p->script_mode = SCRIPT_NONE;
			} else if (byte == 0x31) {
				p->script_mode = SCRIPT_SUPER;
			} else if (byte == 0x32) {
				p->script_mode = SCRIPT_SUB;
			}
			return 1;
		}
		return 0;
	case 0x2b: /* ESC + : gaiji 24x24 */
	case 0x2a: /* ESC * : gaiji 16x16 */
		if (size >= 3) {
			if ((v[1] >= 0x76) && (v[1] <= 0x78) && (v[2] >= 0x20) && (v[2] <= 0x7f) &&
			    ((v[1] != 0x78) || (v[2] <= 0x5f))) {
				int big = (cmd == 0x2b);
				if (start_gaiji(p, (unsigned short)((v[1] << 8) | v[2]), big ? CXKANJI : CXGAIJI16,
				                big ? CYNORMAL : CYGAIJI16, 0, big ? 0 : (CXKANJI - CXGAIJI16))) {
					return 0;
				}
			}
			p->errors |= PR201_ERR_MALFORMED;
			return 1;
		}
		return 0;
	case 0x6c: /* ESC l */
		if (size < 2) {
			return 0;
		}
		switch (v[1]) {
		case 0x2b: /* ESC l+ */
			p->download_char_use = 1;
			return 1;
		case 0x2d: /* ESC l- */
			p->download_char_use = 0;
			return 1;
		case 0x30: /* ESC l0 */
			free_gaiji_list(p->gaiji_sb, &p->gaiji_sb_count);
			return 1;
		case 0x31:
		case 0x32:
		case 0x33:
		case 0x34:
		case 0x41:
		case 0x42:
		case 0x43:
		case 0x44:
			if (size >= 3) {
				static const unsigned short codes[] = {0x0000, 0x0100, 0x0200, 0x0300};
				int hira = (v[1] >= 0x41);
				int kind = (v[1] & 0x0f) - 1;
				int width = (kind <= 1) ? (CXPICA + 2) : (kind == 2) ? CXELITE : CXCONDENSE;
				int right = (kind <= 1) ? -2 : 0;
				unsigned short code;
				if ((byte < 0x21) || (byte > 0x7f)) {
					p->errors |= PR201_ERR_MALFORMED;
					return 1;
				}
				code = (unsigned short)((codes[kind] + (hira ? 0x0500 : 0)) | byte);
				if (start_gaiji(p, code, width, CYNORMAL, 0, right)) {
					return 0;
				}
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			return 0;
		case 0x35: /* ESC l5 : proportional katakana */
		case 0x45: /* ESC lE : proportional hiragana */
			if (size >= 7) {
				int width = (v[3] - 0x30) * 10 + (v[4] - 0x30);
				int left = v[2] - 0x30;
				int right = v[5] - 0x30;
				unsigned short code;
				if ((byte < 0x21) || (byte > 0x7f)) {
					p->errors |= PR201_ERR_MALFORMED;
					return 1;
				}
				code = (unsigned short)(((v[1] == 0x35) ? 0x0400 : 0x0900) | byte);
				if (start_gaiji(p, code, width, CYNORMAL, left, right)) {
					return 0;
				}
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			} else if ((size >= 3) && !is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			return 0;
		default:
			p->errors |= PR201_ERR_UNSUPPORTED;
			return 1;
		}
	case 0x65: /* ESC e vh : expanded characters */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 3) {
				int h = v[2] - 0x30;
				int vz = v[1] - 0x30;
				if ((((h >= 1) && (h <= 4)) || (h == 6) || (h == 8)) &&
				    (((vz >= 1) && (vz <= 4)) || (vz == 6) || (vz == 8))) {
					p->horz_zoom = h;
					p->vert_zoom = vz;
				}
				return 1;
			}
		}
		return 0;
	case 0x52: /* ESC R nnn : repeat */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 4) {
				p->char_repeat_count = digits(&v[1], 3);
				return 1;
			}
		}
		return 0;
	case 0x21: /* ESC ! : strong */
		p->strong_mode = 1;
		return 1;
	case 0x22: /* ESC " */
		p->strong_mode = 0;
		return 1;
	case 0x5f: /* ESC _1 / _2 : under/upper line */
		if (size >= 2) {
			if (byte == 0x31) {
				p->under_line = 1;
			} else if (byte == 0x32) {
				p->under_line = 0;
			}
			return 1;
		}
		return 0;
	case 0x58: /* ESC X : line drawing */
		p->line_draw_mode = 1;
		return 1;
	case 0x59: /* ESC Y */
		p->line_draw_mode = 0;
		return 1;
	case 0x00: /* ESC m(0) */
		return 1;
	case 0x01:
	case 0x02:
	case 0x03:
	case 0x04:
	case 0x05:
	case 0x06:
	case 0x07:
	case 0x08: /* ESC m(n) : n dot space */
		output_text_null(p, byte * HIRES_X, 1);
		return 1;
	case 0x53: /* ESC S nnnn : 8-bit image */
	case 0x49: /* ESC I : 16-bit image */
	case 0x4a: /* ESC J : 24-bit image */
	case 0x56: /* ESC V : repeat 8-bit */
	case 0x57: /* ESC W : repeat 16-bit */
	case 0x55: /* ESC U : repeat 24-bit */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 5) {
				int cx = digits(&v[1], 4);
				if (cx <= 0) {
					return 1;
				}
				start_image(p, cmd, cx);
				return 0;
			}
		}
		return 0;
	case 0x46: /* ESC F nnnn : dot address */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 5) {
				int address_hr = digits(&v[1], 4) * HIRES_X + p->left_margin_hr;
				if (p->head_x_hr < address_hr) {
					output_text_null(p, address_hr - p->head_x_hr, 0);
				}
				return 1;
			}
		}
		return 0;
	case 0x44: /* ESC D : copy mode */
		p->copy_mode = 1;
		return 1;
	case 0x4d: /* ESC M : native mode */
		p->copy_mode = 0;
		return 1;
	case 0x3e: /* ESC > */
	case 0x5d: /* ESC ] */
		return 1;
	case 0x28: /* ESC ( : set horizontal tabs */
	case 0x29: /* ESC ) : remove horizontal tabs */
		if (size >= 2) {
			if (size % 4 == 1) {
				if (byte == 0x2e) {
					horz_tab_list(p, cmd == 0x28);
					return 1;
				}
				if (byte != 0x2c) {
					p->errors |= PR201_ERR_MALFORMED;
					return 1;
				}
			} else if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	case 0x32: /* ESC 2 : clear horizontal tabs */
		p->horz_tabs.count = 0;
		return 1;
	case 0x76: /* ESC v : simple VFU */
		if (size >= 2) {
			if (byte == 0x2e) {
				simple_vfu(p);
				return 1;
			}
			if ((byte != 0x2c) && !is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	case 0x4c: /* ESC L nnn : left margin */
	case 0x2f: /* ESC / nnn : right margin */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 4) {
				int margin_hr = digits(&v[1], 3) * current_char_pitch_hr(p);
				if ((margin_hr >= 0) && (margin_hr <= p->area_width * HIRES_X)) {
					if ((cmd == 0x4c) && (margin_hr < p->right_margin_hr)) {
						p->left_margin_hr = margin_hr;
						head_move(p, 0);
					} else if ((cmd == 0x2f) && (margin_hr > p->left_margin_hr)) {
						p->right_margin_hr = margin_hr;
						head_move(p, 0);
					}
				}
				return 1;
			}
		}
		return 0;
	case 0x68: /* ESC h0/h1 : half-width kanji vertical */
		if (size >= 2) {
			if (byte == 0x30) {
				p->half_kanji_vert_mode = 0;
			} else if (byte == 0x31) {
				p->half_kanji_vert_mode = 1;
			}
			return 1;
		}
		return 0;
	case 0x71: /* ESC q : half-width kanji combination */
		p->half_vert_kanji_comb_mode = 1;
		p->half_vert_kanji_combinating = 0;
		return 1;
	case 0x41: /* ESC A : 1/6 inch line feed */
		p->lf_height_hr = (PR201_DPI * HIRES_Y_NAT) / 6;
		return 1;
	case 0x42: /* ESC B : 1/8 inch line feed */
		p->lf_height_hr = (PR201_DPI * HIRES_Y_NAT) / 8;
		return 1;
	case 0x54: /* ESC T nn : n/120 inch (native) or n/160 inch (copy) */
		if (size >= 2) {
			if (!is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
			if (size >= 3) {
				int feed = digits(&v[1], 2);
				p->lf_height_hr = feed * (p->copy_mode ? HIRES_Y_NAT : HIRES_Y_COPY);
				return 1;
			}
		}
		return 0;
	case 0x66: /* ESC f : forward feed */
		if (!p->sheet_feeder) {
			p->reverse_feed = 0;
		}
		return 1;
	case 0x72: /* ESC r : reverse feed */
		if (!p->sheet_feeder) {
			p->reverse_feed = 1;
		}
		return 1;
	case 0x61: /* ESC a : eject and load */
	case 0x62: /* ESC b : eject */
		if (p->sheet_feeder) {
			if (p->exist_paper) {
				page_feed(p);
			}
			p->exist_paper = (cmd == 0x61);
		}
		return 1;
	case 0x63: /* ESC c1 : reset */
		if (size >= 2) {
			if (byte == 0x31) {
				reset_state(p);
			}
			return 1;
		}
		return 0;
	default:
		p->errors |= PR201_ERR_UNSUPPORTED;
		return 1;
	}
}

/* Parses "l,r." for FS w. */
static void fs_fixed_space(PR201 *p) {
	int comma = 0;
	int left = -1, right = -1;
	int n = 0;
	int i;

	for (i = 1; i < p->param_count; i++) {
		unsigned char c = p->params[i];
		if (c == 0x2e) {
			right = n;
			break;
		} else if (c == 0x2c) {
			if (comma) {
				left = right = -1;
				break;
			}
			comma = 1;
			left = n;
			n = 0;
		} else if (is_digit(c)) {
			n = n * 10 + c - 0x30;
		}
	}
	if ((left >= 0) && (left <= 31) && (right >= 0) && (right <= 31)) {
		p->fix_dot_space_left = left;
		p->fix_dot_space_right = right;
	}
}

static int zoom_value(int numerator, int denominator) {
	if ((denominator == 2) && (numerator == 1)) {
		return -2;
	}
	if ((denominator == 1) &&
	    (((numerator >= 1) && (numerator <= 4)) || (numerator == 6) || (numerator == 8))) {
		return numerator;
	}
	return 0;
}

/* Parses "v/v,h/h,P." for FS m (small kanji). */
static void fs_small_kanji(PR201 *p) {
	int comma = 0;
	int slash = 0;
	int num_v = -1, den_v = -1, num_h = -1, den_h = -1, vpos = -1;
	int n = 0;
	int bad = 0;
	int i;
	int horz_zoom, vert_zoom;
	int vert_pos = SMALLKANJI_V_HI;

	for (i = 1; (i < p->param_count) && !bad; i++) {
		unsigned char c = p->params[i];
		if (c == 0x2e) {
			if ((comma <= 0) || !slash) {
				bad = 1;
			} else if (comma <= 1) {
				den_h = n;
			}
			break;
		} else if (c == 0x2c) {
			if ((comma >= 2) || !slash) {
				bad = 1;
				break;
			}
			comma++;
			if (comma <= 1) {
				slash = 0;
				den_v = n;
			} else {
				den_h = n;
			}
			n = 0;
		} else if (c == 0x2f) {
			if (slash) {
				bad = 1;
				break;
			}
			slash = 1;
			if (comma <= 0) {
				num_v = n;
			} else {
				num_h = n;
			}
			n = 0;
		} else if ((c == 0x48) || (c == 0x4d) || (c == 0x4c)) {
			if ((comma != 2) || (vpos >= 0)) {
				bad = 1;
				break;
			}
			vpos = (c == 0x48) ? 0 : (c == 0x4d) ? 1 : 2;
		} else if (is_digit(c)) {
			if (comma >= 2) {
				bad = 1;
				break;
			}
			n = n * 10 + c - 0x30;
		}
	}
	if (bad) {
		num_v = den_v = num_h = den_h = vpos = -1;
	}
	horz_zoom = zoom_value(num_h, den_h);
	vert_zoom = zoom_value(num_v, den_v);
	if (vpos < 0) {
		if (vert_zoom < -1) {
			vert_zoom = 0;
		}
	} else if (vert_zoom < -1) {
		vert_pos = (vpos == 0) ? SMALLKANJI_V_HI : (vpos == 1) ? SMALLKANJI_V_MID : SMALLKANJI_V_LO;
	} else {
		vert_zoom = 0;
	}
	if ((horz_zoom != 0) && (vert_zoom != 0)) {
		p->horz_zoom = horz_zoom;
		p->vert_zoom = vert_zoom;
		p->small_kanji_vert_pos = vert_pos;
	}
}

/* Parses "b,n/d." for FS p (kanji pitch). */
static void fs_kanji_pitch(PR201 *p) {
	int comma = 0, slash = 0;
	int base = -1, num = -1, den = -1;
	int n = 0;
	int i;

	for (i = 1; i < p->param_count; i++) {
		unsigned char c = p->params[i];
		if (c == 0x2e) {
			if (!comma || !slash) {
				base = num = den = -1;
				break;
			}
			den = n;
			break;
		} else if (c == 0x2c) {
			if (comma) {
				base = num = den = -1;
				break;
			}
			comma = 1;
			base = n;
			n = 0;
		} else if (c == 0x2f) {
			if (!comma || slash) {
				base = num = den = -1;
				break;
			}
			slash = 1;
			num = n;
			n = 0;
		} else if (is_digit(c)) {
			n = n * 10 + c - 0x30;
		}
	}
	if (base == 2) {
		if ((num == 1) && (den == 5)) {
			p->kanji_pitch_hr = KANJI_1_5_PITCH;
		} else if ((num == 1) && (den == 6)) {
			p->kanji_pitch_hr = KANJI_1_6_PITCH;
		} else if ((num == 3) && (den == 20)) {
			p->kanji_pitch_hr = KANJI_3_20_PITCH;
		} else if ((num == 2) && (den == 15)) {
			p->kanji_pitch_hr = KANJI_2_15_PITCH;
		} else if ((num == 1) && (den == 10)) {
			p->kanji_pitch_hr = KANJI_1_10_PITCH;
		}
	}
}

static void set_kanji(PR201 *p, int width_hr, int pitch_hr) {
	p->kanji_width_hr = width_hr;
	p->kanji_pitch_hr = pitch_hr;
}

/* CPR201FSCommandState::ProcessData; returns 1 when the command ends. */
static int fs_command(PR201 *p, unsigned char byte) {
	const unsigned char *v = p->params;
	int size = p->param_count;

	switch (v[0]) {
	case 0x30: /* FS 0 */
		if (size < 2) {
			return 0;
		}
		if (v[1] == 0x34) { /* FS 04 */
			if (size < 3) {
				return 0;
			}
			if (v[2] == 0x4c) { /* FS 04L S1 n : line width */
				if (size >= 5) {
					if (!is_digit(byte)) {
						p->errors |= PR201_ERR_MALFORMED;
						return 1;
					}
					if (size >= 6) {
						int width = v[5] - 0x30;
						if ((v[3] == 0x53) && (v[4] == 0x31) && ((width == 2) || (width == 4))) {
							p->line_width = width / 2;
						}
						return 1;
					}
				}
				return 0;
			}
			if (v[2] == 0x53) { /* FS 04S nnn : kanji size */
				if (size >= 4) {
					if (!is_digit(byte)) {
						p->errors |= PR201_ERR_MALFORMED;
						return 1;
					}
					if (size >= 6) {
						switch (digits(&v[3], 3)) {
						case 70:
							p->kanji_width_hr = KANJI_070_WIDTH;
							break;
						case 95:
							p->kanji_width_hr = KANJI_095_WIDTH;
							break;
						case 105:
							p->kanji_width_hr = KANJI_105_WIDTH;
							break;
						case 120:
							p->kanji_width_hr = KANJI_120_WIDTH;
							break;
						default:
							break;
						}
						return 1;
					}
				}
				return 0;
			}
			p->errors |= PR201_ERR_UNSUPPORTED;
			return 1;
		}
		if (v[1] == 0x36) { /* FS 06 */
			if (size < 3) {
				return 0;
			}
			if (v[2] == 0x46) { /* FS 06F1-000n : font */
				if (size >= 8) {
					if ((v[3] == 0x31) && (v[4] == 0x2d) && (v[5] == 0x30) && (v[6] == 0x30) &&
					    (v[7] >= 0x30) && (v[7] <= 0x33)) {
						p->use_font = v[7] - 0x30;
					}
					return 1;
				}
				return 0;
			}
			p->errors |= PR201_ERR_UNSUPPORTED;
			return 1;
		}
		p->errors |= PR201_ERR_UNSUPPORTED;
		return 1;
	case 0x77: /* FS w l,r. : fixed dot space */
		if (size >= 2) {
			if (byte == 0x2e) {
				fs_fixed_space(p);
				return 1;
			}
			if ((byte != 0x2c) && !is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	case 0x6d: /* FS m : small kanji */
		if (size >= 2) {
			if (byte == 0x2e) {
				fs_small_kanji(p);
				return 1;
			}
			if ((byte != 0x2c) && (byte != 0x2f) && !is_digit(byte) && (byte != 0x48) &&
			    (byte != 0x4d) && (byte != 0x4c)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	case 0x50: /* FS P : small kanji combination */
		p->small_kanji_comb_mode = 1;
		p->small_kanji_combinating = 0;
		return 1;
	case 0x41: /* FS A */
		set_kanji(p, KANJI_105_WIDTH, KANJI_3_20_PITCH);
		return 1;
	case 0x42: /* FS B */
		set_kanji(p, KANJI_105_WIDTH, KANJI_1_5_PITCH);
		return 1;
	case 0x43: /* FS C */
		set_kanji(p, KANJI_095_WIDTH, KANJI_1_6_PITCH);
		return 1;
	case 0x44: /* FS D */
		set_kanji(p, KANJI_095_WIDTH, KANJI_2_15_PITCH);
		return 1;
	case 0x46: /* FS F */
		set_kanji(p, KANJI_070_WIDTH, KANJI_1_10_PITCH);
		return 1;
	case 0x47: /* FS G */
		set_kanji(p, KANJI_120_WIDTH, KANJI_1_6_PITCH);
		return 1;
	case 0x70: /* FS p b,n/d. : kanji pitch */
		if (size >= 2) {
			if (byte == 0x2e) {
				fs_kanji_pitch(p);
				return 1;
			}
			if ((byte != 0x2c) && (byte != 0x2f) && !is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	case 0x63: /* FS c : character decoration */
		if (size >= 2) {
			if (byte == 0x2e) {
				p->errors |= PR201_ERR_UNSUPPORTED;
				return 1;
			}
			if ((byte != 0x2c) && !is_digit(byte)) {
				p->errors |= PR201_ERR_MALFORMED;
				return 1;
			}
		}
		return 0;
	default:
		p->errors |= PR201_ERR_UNSUPPORTED;
		return 1;
	}
}

static void push_param(PR201 *p, unsigned char byte) {
	if (p->param_count >= PARAM_MAX) {
		p->errors |= PR201_ERR_MALFORMED;
		back_to_base(p);
		return;
	}
	p->params[p->param_count++] = byte;
}

static void process_byte(PR201 *p, unsigned char byte) {
	int i;
	int count;

	switch (p->state) {
	case ST_ANK:
		if (byte >= 0x20) {
			count = p->char_repeat_count;
			p->char_repeat_count = 1;
			for (i = 0; i < count; i++) {
				output_text_sb(p, byte);
			}
		} else {
			control_code(p, byte);
		}
		break;
	case ST_KANJI:
		if (p->kanji_first != 0xff) {
			if (((p->kanji_first != 0) && (byte >= 0x20) && (byte <= 0x7f)) ||
			    ((p->kanji_first == 0) && (byte >= 0x20))) {
				unsigned short text = (unsigned short)((p->kanji_first << 8) | byte);
				count = p->char_repeat_count;
				p->char_repeat_count = 1;
				for (i = 0; i < count; i++) {
					output_text_db(p, text);
				}
			}
			p->kanji_first = 0xff;
		} else if ((byte == 0x00) || ((byte >= 0x21) && (byte <= 0x7e))) {
			p->kanji_first = byte;
		} else {
			control_code(p, byte);
		}
		break;
	case ST_ESC:
		push_param(p, byte);
		if ((p->state == ST_ESC) && esc_command(p, byte)) {
			if (p->state == ST_ESC) {
				back_to_base(p);
			}
		}
		break;
	case ST_FS:
		push_param(p, byte);
		if ((p->state == ST_FS) && fs_command(p, byte)) {
			back_to_base(p);
		}
		break;
	case ST_US:
		if ((byte >= 0x01) && (byte <= 0x06)) {
			exec_vfu(p, byte - 1); /* US m : VFU channel m */
		} else if ((byte >= 0x10) && (byte <= 0x58)) {
			int line;
			for (line = byte - 16; line > 0; line--) { /* US n : n-16 line feeds */
				if (!line_feed(p)) {
					break;
				}
			}
		}
		back_to_base(p);
		break;
	case ST_VFU:
		if ((byte == 0x1e) && (p->param_count % 2 == 0)) {
			set_vfu(p, p->params, p->param_count);
			back_to_base(p);
		} else {
			push_param(p, byte);
		}
		break;
	case ST_IMAGE:
		p->image_buf[p->image_count++] = byte;
		if (p->image_count >= p->image_need) {
			int repeat =
			    (p->image_kind == 0x56) || (p->image_kind == 0x57) || (p->image_kind == 0x55);
			output_dots(p, p->image_kind, p->image_cx, p->image_buf, repeat);
			back_to_base(p);
		}
		break;
	case ST_GAIJI:
		p->image_buf[p->image_count++] = byte;
		if (p->image_count >= p->gaiji_need) {
			register_gaiji(p, p->gaiji_code, p->gaiji_cx + p->gaiji_left + p->gaiji_right,
			               p->image_buf, (p->gaiji_cy + 7) / 8, p->gaiji_cx, p->gaiji_left);
			back_to_base(p);
		}
		break;
	default:
		back_to_base(p);
		break;
	}
}

/* ---- paper ---- */

static void discard_pages_and_home(PR201 *p) {
	/* CParallelPrinter::DeleteAllPages through CParallelPR201::DeletePage */
	discard_all_pages(p);
	p->current_page = 0;
	set_head_x_hr(p, p->left_margin_hr);
	set_head_y_hr(p, 0);
	if (p->sheet_feeder) {
		p->vfu_ofs_y_hr = 0;
		p->exist_paper = 0;
	}
}

static int paper_size(int paper, int *width, int *height) {
	switch (paper) {
	case PR201_PAPER_C15:
		*width = 15 * PR201_DPI;
		*height = 11 * PR201_DPI;
		return 1;
	case PR201_PAPER_C10:
		*width = 10 * PR201_DPI;
		*height = 11 * PR201_DPI;
		return 1;
	case PR201_PAPER_A4V:
	case PR201_PAPER_A4H:
		*width = (2100 * PR201_DPI) / 254;
		*height = (2970 * PR201_DPI) / 254;
		return 1;
	case PR201_PAPER_A5V:
	case PR201_PAPER_A5H:
		*width = (1485 * PR201_DPI) / 254;
		*height = (2100 * PR201_DPI) / 254;
		return 1;
	case PR201_PAPER_B4V:
	case PR201_PAPER_B4H:
		*width = (2570 * PR201_DPI) / 254;
		*height = (3640 * PR201_DPI) / 254;
		return 1;
	case PR201_PAPER_B5V:
	case PR201_PAPER_B5H:
		*width = (1820 * PR201_DPI) / 254;
		*height = (2570 * PR201_DPI) / 254;
		return 1;
	case PR201_PAPER_HAGAKIV:
	case PR201_PAPER_HAGAKIH:
		*width = (1000 * PR201_DPI) / 254;
		*height = (1480 * PR201_DPI) / 254;
		return 1;
	default:
		return 0;
	}
}

/* CParallelPR201::SelectPaper */
static int select_paper(PR201 *p, int paper) {
	int width, height, tmp;
	int left = 0, top = 0, bottom = 0;

	if (!paper_size(paper, &width, &height)) {
		return 0;
	}
	p->selected_paper = paper;
	switch (paper) {
	case PR201_PAPER_A4H:
	case PR201_PAPER_A5H:
	case PR201_PAPER_B4H:
	case PR201_PAPER_B5H:
	case PR201_PAPER_HAGAKIH:
		tmp = width;
		width = height;
		height = tmp;
		break;
	default:
		break;
	}
	switch (paper) {
	case PR201_PAPER_C15:
	case PR201_PAPER_C10:
		left = (width > p->area_width) ? (p->area_width - width) / 2 : -1 * PR201_DPI;
		p->sheet_feeder = 0;
		break;
	case PR201_PAPER_HAGAKIV:
	case PR201_PAPER_HAGAKIH:
		top = -(115 * PR201_DPI) / 254 + NORMAL_HEIGHT / 2;
		bottom = -(140 * PR201_DPI) / 254 + NORMAL_HEIGHT / 2;
		if (p->paper_centering || (width > p->area_width)) {
			left = (p->area_width - width) / 2;
		}
		p->sheet_feeder = 1;
		break;
	default:
		top = bottom = -(80 * PR201_DPI) / 254 + NORMAL_HEIGHT / 2;
		if (p->paper_centering || (width > p->area_width)) {
			left = (p->area_width - width) / 2;
		}
		p->sheet_feeder = 1;
		break;
	}
	p->area_height = height + top + bottom;
	p->paper_left = left;
	p->paper_top = top;
	p->paper_width = width;
	p->paper_height = height;
	set_head_y_hr(p, 0);
	p->vfu_ofs_y_hr = 0;
	p->current_page = 0;
	discard_pages_and_home(p);
	if (p->sheet_feeder) {
		set_head_x_hr(p, p->left_margin_hr);
		p->reverse_feed = 0;
		p->exist_paper = 0;
	} else {
		p->exist_paper = 1;
	}
	return 1;
}

/* CParallelPR201::Reset (ESC c1 and power-on) */
static void reset_state(PR201 *p) {
	int channel;
	int vtab;

	set_head_x_hr(p, 0);
	p->reverse_feed = 0;
	p->lf_height_hr = (PR201_DPI * HIRES_Y_NAT) / 6;
	p->lf_height_on_cr_hr = 0;
	p->left_margin_hr = 0;
	p->right_margin_hr = p->area_width * HIRES_X;
	p->horz_tabs.count = 0;
	p->horz_tab_skipping = 0;
	for (channel = 0; channel < VFU_CH_MAX; channel++) {
		p->vert_tabs_hr[channel].count = 0;
	}
	tab_insert(&p->vert_tabs_hr[0], 0);
	for (vtab = 6; vtab < 66; vtab += 6) {
		tab_insert(&p->vert_tabs_hr[1], (vtab * PR201_DPI * HIRES_Y_NAT) / 6);
	}
	p->vfu_page_height_hr = (11 * PR201_DPI) * HIRES_Y_NAT;
	p->vfu_page_bottom_hr = -1;
	p->printing_method = METHOD_HDPICA;
	p->kanji_width_hr = KANJI_105_WIDTH;
	p->kanji_pitch_hr = KANJI_3_20_PITCH;
	p->fix_dot_space_left = 0;
	p->fix_dot_space_right = 0;
	p->horz_zoom = 1;
	p->vert_zoom = 1;
	p->use_font = USEFONT_DEFAULT;
	p->strong_mode = 0;
	p->hiragana_mode = 0;
	p->script_mode = SCRIPT_NONE;
	p->copy_mode = 0;
	p->half_kanji_vert_mode = 0;
	p->half_vert_kanji_comb_mode = 0;
	p->half_vert_kanji_combinating = 0;
	p->small_kanji_vert_pos = SMALLKANJI_V_HI;
	p->small_kanji_comb_mode = 0;
	p->small_kanji_combinating = 0;
	p->line_draw_mode = 0;
	p->under_line = 1;
	p->line_width = 1;
	p->char_repeat_count = 1;
	p->download_char_use = 0;
	free_gaiji_list(p->gaiji_sb, &p->gaiji_sb_count);
	free_gaiji_list(p->gaiji_db, &p->gaiji_db_count);
	change_state(p, ST_ANK);
	if (p->sheet_feeder) {
		if (p->exist_paper) {
			do_page_feed(p, 1);
		}
	} else {
		p->vfu_ofs_y_hr = 0;
	}
}

/* ---- public interface ---- */

PR201 *pr201_create(void) {
	PR201 *p = (PR201 *)calloc(1, sizeof(PR201));

	if (p == NULL) {
		return NULL;
	}
	p->image_buf = (unsigned char *)malloc(9999 * 3);
	if (p->image_buf == NULL) {
		free(p);
		return NULL;
	}
	p->selected_paper = PR201_PAPER_C15;
	p->paper_centering = 1;
	pr201_reset(p);
	return p;
}

void pr201_destroy(PR201 *p) {
	if (p == NULL) {
		return;
	}
	discard_all_pages(p);
	free_gaiji_list(p->gaiji_sb, &p->gaiji_sb_count);
	free_gaiji_list(p->gaiji_db, &p->gaiji_db_count);
	free(p->image_buf);
	free(p);
}

void pr201_reset(PR201 *p) {
	/* CParallelPrinter::Initialize + CParallelPR201::Initialize + Reset */
	discard_all_pages(p);
	p->current_page = 0;
	p->area_width = (136 * PR201_DPI) / 10;
	p->area_height = 0;
	p->head_x = p->head_y = 0;
	p->head_height = HEAD_DOTS;
	p->head_x_hr = p->head_y_hr = 0;
	p->sheet_feeder = 0;
	p->exist_paper = 1;
	select_paper(p, p->selected_paper);
	reset_state(p);
}

void pr201_write(PR201 *p, unsigned char byte) {
	process_byte(p, byte);
}

void pr201_flush(PR201 *p) {
	if ((p->state != ST_ANK) && (p->state != ST_KANJI)) {
		p->errors |= PR201_ERR_MALFORMED;
		back_to_base(p);
	} else if ((p->state == ST_KANJI) && (p->kanji_first != 0xff)) {
		p->errors |= PR201_ERR_MALFORMED;
		p->kanji_first = 0xff;
	}
	if ((int)(p->page_base + p->page_count) > p->current_page) {
		/* the head's page (or the next one) has content: eject it */
		p->current_page = (int)(p->page_base + p->page_count);
		set_head_y_hr(p, 0);
		p->vfu_ofs_y_hr = 0;
		p->lf_height_on_cr_hr = 0;
		if (p->sheet_feeder) {
			p->exist_paper = 0;
		}
	}
}

unsigned pr201_page_count(const PR201 *p) {
	int done = p->current_page;

	if (done > (int)(p->page_base + p->page_count)) {
		done = (int)(p->page_base + p->page_count);
	}
	done -= (int)p->page_base;
	return (done > 0) ? (unsigned)done : 0u;
}

const PR201PAGE *pr201_page(const PR201 *p, unsigned index) {
	PAGE *page;

	if (index >= pr201_page_count(p)) {
		return NULL;
	}
	page = p->pages[index];
	page->pub.paper = p->selected_paper;
	page->pub.paper_left = p->paper_left;
	page->pub.paper_top = p->paper_top;
	page->pub.paper_width = p->paper_width;
	page->pub.paper_height = p->paper_height;
	page->pub.area_width = p->area_width;
	page->pub.area_height = p->area_height;
	page->pub.objects = page->objects;
	page->pub.chars = page->chars;
	page->pub.gaiji = page->gaiji;
	page->pub.data = page->data;
	return &page->pub;
}

void pr201_drop_pages(PR201 *p, unsigned count) {
	unsigned done = pr201_page_count(p);
	unsigned i;

	if (count > done) {
		count = done;
	}
	for (i = 0; i < count; i++) {
		page_free(p->pages[i]);
	}
	memmove(&p->pages[0], &p->pages[count], (p->page_count - count) * sizeof(p->pages[0]));
	p->page_count -= count;
	p->page_base += count;
}

unsigned pr201_errors(const PR201 *p) {
	return p->errors;
}

void pr201_clear_errors(PR201 *p) {
	p->errors = 0;
}

int pr201_select_paper(PR201 *p, int paper) {
	switch (paper) {
	case PR201_PAPER_A3V:
	case PR201_PAPER_A3H:
		return -1;
	default:
		break;
	}
	return select_paper(p, paper) ? 0 : -1;
}

int pr201_selected_paper(const PR201 *p) {
	return p->selected_paper;
}

void pr201_set_paper_centering(PR201 *p, int centering) {
	/* CParallelPR201::SetPaperCentering */
	p->paper_centering = centering ? 1 : 0;
	if (!p->sheet_feeder) {
		return;
	}
	p->paper_left = (p->paper_centering || (p->paper_width > p->area_width))
	                    ? (p->area_width - p->paper_width) / 2
	                    : 0;
}
