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

/* M164: PC-PR201 page rasterizer.
 *
 * The page geometry, the semigraphic (CG) character shapes, the vertical
 * glyph rules and the ruled lines are ported from X88000 1.5.3 by Manuke
 * (public domain): X88PrinterDrawer.cpp (GetCGCharacterData and the cairo
 * path DrawPrinterObjectToCairo/DrawMonoBitmapToCairo) and the JIS helpers
 * of X88Utility.cpp (JISHan2Zen, JIS2SJIS).  X88000 draws text with the
 * host's Mincho/Gothic fonts; here every glyph comes from the TrueType font
 * given to pr201_raster_init(), stretched into its character cell as the
 * cairo font matrix does, and thresholded to 1 bit. */

#include "pr201_raster.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>

#include "compiler.h"
#include "codecnv.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "imstb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

struct Glyph {
	int x0 = 0, y0 = 0, width = 0, height = 0;
	std::vector<unsigned char> alpha;
};

struct Raster {
	bool ready = false;
	stbtt_fontinfo font{};
	float ascent_ratio = 0.8f; /* ascent / (ascent - descent + line gap) */
	std::map<std::tuple<int, int, int, int>, Glyph> cache;
};

Raster g_raster;

/* X88Utility.cpp s_awAscii: ASCII 20h-7Eh -> JIS X 0208. */
const unsigned short kAscii[] = {
    0x2121, 0x212A, 0x2149, 0x2174, 0x2170, 0x2173, 0x2175, 0x2147, 0x214A, 0x214B, 0x2176, 0x215C,
    0x2124, 0x215D, 0x2125, 0x213F, 0x2330, 0x2331, 0x2332, 0x2333, 0x2334, 0x2335, 0x2336, 0x2337,
    0x2338, 0x2339, 0x2127, 0x2128, 0x2163, 0x2161, 0x2164, 0x2129, 0x2177, 0x2341, 0x2342, 0x2343,
    0x2344, 0x2345, 0x2346, 0x2347, 0x2348, 0x2349, 0x234A, 0x234B, 0x234C, 0x234D, 0x234E, 0x234F,
    0x2350, 0x2351, 0x2352, 0x2353, 0x2354, 0x2355, 0x2356, 0x2357, 0x2358, 0x2359, 0x235A, 0x214E,
    0x216F, 0x214F, 0x2130, 0x2132, 0x2146, 0x2361, 0x2362, 0x2363, 0x2364, 0x2365, 0x2366, 0x2367,
    0x2368, 0x2369, 0x236A, 0x236B, 0x236C, 0x236D, 0x236E, 0x236F, 0x2370, 0x2371, 0x2372, 0x2373,
    0x2374, 0x2375, 0x2376, 0x2377, 0x2378, 0x2379, 0x237A, 0x2150, 0x2143, 0x2151, 0x2131};

/* X88Utility.cpp s_awKana: JIS X 0201 katakana A1h-DFh -> JIS X 0208. */
const unsigned short kKana[] = {
    0x2123, 0x2156, 0x2157, 0x2122, 0x2126, 0x2572, 0x2521, 0x2523, 0x2525, 0x2527, 0x2529,
    0x2563, 0x2565, 0x2567, 0x2543, 0x213C, 0x2522, 0x2524, 0x2526, 0x2528, 0x252A, 0x252B,
    0x252D, 0x252F, 0x2531, 0x2533, 0x2535, 0x2537, 0x2539, 0x253B, 0x253D, 0x253F, 0x2541,
    0x2544, 0x2546, 0x2548, 0x254A, 0x254B, 0x254C, 0x254D, 0x254E, 0x254F, 0x2552, 0x2555,
    0x2558, 0x255B, 0x255E, 0x255F, 0x2560, 0x2561, 0x2562, 0x2564, 0x2566, 0x2568, 0x2569,
    0x256A, 0x256B, 0x256C, 0x256D, 0x256F, 0x2573, 0x212B, 0x212C};

unsigned jis_han2zen(unsigned han) {
	if ((han >= 0x20) && (han <= 0x7e)) {
		return kAscii[han - 0x20];
	}
	if ((han >= 0xa1) && (han <= 0xdf)) {
		return kKana[han - 0xa1];
	}
	return 0;
}

/* Vertical glyph rules (DrawPrinterObjectToCairo awNotTurn, awOfs1, awOfs2). */
const unsigned short kNotTurn[] = {
    0x2131, 0x2132, 0x213C, 0x213D, 0x213E, 0x2141, 0x2142, 0x2143, 0x2144, 0x2145, 0x214A,
    0x214B, 0x214C, 0x214D, 0x214E, 0x214F, 0x2150, 0x2151, 0x2152, 0x2153, 0x2154, 0x2155,
    0x2156, 0x2157, 0x2158, 0x2159, 0x215A, 0x215B, 0x2161, 0x222A, 0x222B, 0x222C, 0x222D,
    0x222E, 0x2821, 0x2822, 0x2823, 0x2824, 0x2825, 0x2826, 0x2827, 0x2828, 0x2829, 0x282A,
    0x282B, 0x282C, 0x282D, 0x282E, 0x282F, 0x2830, 0x2831, 0x2832, 0x2833, 0x2834, 0x2835,
    0x2836, 0x2837, 0x2838, 0x2839, 0x283A, 0x283B, 0x283C, 0x283D, 0x283E, 0x283F, 0x2840};
const unsigned short kOfs1[] = {0x2421, 0x2423, 0x2425, 0x2427, 0x2429, 0x2443, 0x2463, 0x2465,
                                0x2467, 0x246E, 0x2521, 0x2523, 0x2525, 0x2527, 0x2529, 0x2543,
                                0x2563, 0x2565, 0x2567, 0x256E, 0x2575, 0x2576};
const unsigned short kOfs2[] = {0x2122, 0x2123, 0x2124, 0x2125};

template <size_t N> bool in_list(const unsigned short (&list)[N], unsigned code) {
	for (unsigned short entry : list) {
		if (entry == code) {
			return true;
		}
	}
	return false;
}

/* X88Utility.cpp JIS2SJIS, then vaeg's SJIS table: one UTF-16 unit. */
unsigned jis_to_unicode(unsigned jis) {
	unsigned hi = (jis >> 8) & 0xff;
	unsigned lo = jis & 0xff;
	char sjis[3] = {0, 0, 0};
	UINT16 utf[2] = {0, 0};

	if ((hi < 0x21) || (hi > 0x7e) || (lo < 0x21) || (lo > 0x7e)) {
		return 0;
	}
	unsigned serial = ((hi - 0x21) * 0x5e) + (lo - 0x21);
	hi = serial / (0x5e * 2) + 0x81;
	lo = (serial % (0x5e * 2)) + 0x40;
	if (hi >= 0xa0) {
		hi += 0x40;
	}
	if (lo >= 0x7f) {
		lo++;
	}
	sjis[0] = static_cast<char>(hi);
	sjis[1] = static_cast<char>(lo);
	codecnv_sjis2utf(utf, 2, sjis, 2);
	return utf[0];
}

/* ---- the bitmap ---- */

struct Canvas {
	PR201BITMAP *bitmap;

	void set(int x, int y) const {
		if ((x < 0) || (y < 0) || (x >= static_cast<int>(bitmap->width)) ||
		    (y >= static_cast<int>(bitmap->height))) {
			return;
		}
		bitmap->bits[static_cast<size_t>(y) * bitmap->stride + static_cast<size_t>(x / 8)] |=
		    static_cast<unsigned char>(0x80 >> (x % 8));
	}

	void fill(int x, int y, int width, int height) const {
		for (int yy = y; yy < y + height; yy++) {
			for (int xx = x; xx < x + width; xx++) {
				set(xx, yy);
			}
		}
	}
};

/* DrawMonoBitmapToCairo: a column-major 1-bit image (bit y%8 of byte y/8,
 * set = black) scaled into the draw rectangle; `turn` rotates it a quarter
 * turn counter-clockwise for vertical text. */
void draw_mono(const Canvas &canvas, int x0, int y0, int cx_draw, int cy_draw,
               const unsigned char *data, int cx_dot, int cy_dot, int vbytes, bool turn) {
	const int image_width = turn ? cy_dot : cx_dot;
	const int image_height = turn ? cx_dot : cy_dot;

	if ((image_width <= 0) || (image_height <= 0) || (cx_draw <= 0) || (cy_draw <= 0)) {
		return;
	}
	for (int dy = 0; dy < cy_draw; dy++) {
		const int iy = (dy * image_height) / cy_draw;
		for (int dx = 0; dx < cx_draw; dx++) {
			const int ix = (dx * image_width) / cx_draw;
			int sx = ix;
			int sy = iy;
			if (turn) {
				sx = image_height - iy - 1;
				sy = ix;
			}
			if ((data[sx * vbytes + sy / 8] >> (sy % 8)) & 1) {
				canvas.set(x0 + dx, y0 + dy);
			}
		}
	}
}

/* ---- semigraphic characters (GetCGCharacterData) ---- */

struct CGShape {
	int points[64][2];
	int counts[16];
	int polygons = 0;
	int total = 0;
};

void add_point(CGShape *s, int x, int y) {
	s->points[s->total][0] = x;
	s->points[s->total][1] = y;
	s->total++;
}

void end_polygon(CGShape *s, int *prev) {
	s->counts[s->polygons++] = s->total - *prev;
	*prev = s->total;
}

unsigned cg_shape(unsigned text, CGShape *s) {
	int prev = 0;
	unsigned ch = 0;

	switch (text) {
	case 0x20:
		add_point(s, 0, 22);
		add_point(s, 16, 22);
		add_point(s, 16, 24);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x21:
	case 0x22:
	case 0x23:
	case 0x24:
	case 0x25:
	case 0x26:
	case 0x27:
		add_point(s, 0, 18 - static_cast<int>(text - 0x21) * 3);
		add_point(s, 16, 18 - static_cast<int>(text - 0x21) * 3);
		add_point(s, 16, 24);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x28:
	case 0x29:
	case 0x2a:
	case 0x2b:
	case 0x2c:
	case 0x2d:
	case 0x2e:
		add_point(s, 0, 0);
		add_point(s, 2 + static_cast<int>(text - 0x28) * 2, 0);
		add_point(s, 2 + static_cast<int>(text - 0x28) * 2, 24);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x2f:
	case 0x30:
	case 0x31:
	case 0x32:
	case 0x33:
	case 0x38:
	case 0x39:
	case 0x3a:
	case 0x3b: {
		unsigned flags = 0;
		switch (text) {
		case 0x2f:
			flags = 0x0f;
			break;
		case 0x30:
			flags = 0x0b;
			break;
		case 0x31:
			flags = 0x0e;
			break;
		case 0x32:
			flags = 0x0d;
			break;
		case 0x33:
			flags = 0x07;
			break;
		case 0x38:
			flags = 0x06;
			break;
		case 0x39:
			flags = 0x0c;
			break;
		case 0x3a:
			flags = 0x03;
			break;
		default:
			flags = 0x09;
			break;
		}
		add_point(s, 7, 11);
		if (flags & 0x01) {
			add_point(s, 7, 0);
			add_point(s, 9, 0);
		}
		add_point(s, 9, 11);
		if (flags & 0x02) {
			add_point(s, 16, 11);
			add_point(s, 16, 13);
		}
		add_point(s, 9, 13);
		if (flags & 0x04) {
			add_point(s, 9, 24);
			add_point(s, 7, 24);
		}
		add_point(s, 7, 13);
		if (flags & 0x08) {
			add_point(s, 0, 13);
			add_point(s, 0, 11);
		}
		end_polygon(s, &prev);
	} break;
	case 0x34:
	case 0x35:
		add_point(s, 0, static_cast<int>(text - 0x34) * 11);
		add_point(s, 16, static_cast<int>(text - 0x34) * 11);
		add_point(s, 16, 2 + static_cast<int>(text - 0x34) * 11);
		add_point(s, 0, 2 + static_cast<int>(text - 0x34) * 11);
		end_polygon(s, &prev);
		break;
	case 0x36:
	case 0x37:
		add_point(s, 7 + static_cast<int>(text - 0x36) * 7, 0);
		add_point(s, 9 + static_cast<int>(text - 0x36) * 7, 0);
		add_point(s, 9 + static_cast<int>(text - 0x36) * 7, 24);
		add_point(s, 7 + static_cast<int>(text - 0x36) * 7, 24);
		end_polygon(s, &prev);
		break;
	case 0x3c:
	case 0x3d:
	case 0x3e:
	case 0x3f:
		add_point(s, 9, 0);
		add_point(s, 8, 5);
		add_point(s, 6, 9);
		add_point(s, 3, 12);
		add_point(s, 0, 13);
		add_point(s, 0, 11);
		add_point(s, 3, 10);
		add_point(s, 5, 7);
		add_point(s, 6, 5);
		add_point(s, 7, 0);
		end_polygon(s, &prev);
		for (int i = 0; i < s->total; i++) {
			if ((text == 0x3c) || (text == 0x3e)) {
				s->points[i][0] = 16 - s->points[i][0];
			}
			if ((text == 0x3c) || (text == 0x3d)) {
				s->points[i][1] = 24 - s->points[i][1];
			}
		}
		break;
	case 0x40:
		add_point(s, 0, 7);
		add_point(s, 16, 7);
		add_point(s, 16, 9);
		add_point(s, 0, 9);
		end_polygon(s, &prev);
		add_point(s, 0, 15);
		add_point(s, 16, 15);
		add_point(s, 16, 17);
		add_point(s, 0, 17);
		end_polygon(s, &prev);
		break;
	case 0x41:
	case 0x42:
	case 0x43: {
		const unsigned flags = (text == 0x41) ? 0x01 : (text == 0x42) ? 0x03 : 0x02;
		add_point(s, 7, 7);
		add_point(s, 7, 0);
		add_point(s, 9, 0);
		add_point(s, 9, 7);
		if (flags & 0x01) {
			add_point(s, 16, 7);
			add_point(s, 16, 9);
			add_point(s, 9, 9);
			add_point(s, 9, 15);
			add_point(s, 16, 15);
			add_point(s, 16, 17);
		}
		add_point(s, 9, 17);
		add_point(s, 9, 24);
		add_point(s, 7, 24);
		add_point(s, 7, 17);
		if (flags & 0x02) {
			add_point(s, 0, 17);
			add_point(s, 0, 15);
			add_point(s, 7, 15);
			add_point(s, 7, 9);
			add_point(s, 0, 9);
			add_point(s, 0, 7);
		}
		end_polygon(s, &prev);
	} break;
	case 0x44:
		add_point(s, 16, 0);
		add_point(s, 16, 24);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x45:
		add_point(s, 0, 0);
		add_point(s, 16, 24);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x46:
		add_point(s, 0, 0);
		add_point(s, 16, 0);
		add_point(s, 16, 24);
		end_polygon(s, &prev);
		break;
	case 0x47:
		add_point(s, 0, 0);
		add_point(s, 16, 0);
		add_point(s, 0, 24);
		end_polygon(s, &prev);
		break;
	case 0x4e:
	case 0x4f:
	case 0x50:
		if (text != 0x4f) {
			add_point(s, 16, 0);
			add_point(s, 16, 1);
			add_point(s, 1, 24);
			add_point(s, 0, 24);
			add_point(s, 0, 23);
			add_point(s, 15, 0);
			end_polygon(s, &prev);
		}
		if (text != 0x4e) {
			add_point(s, 0, 0);
			add_point(s, 1, 0);
			add_point(s, 16, 23);
			add_point(s, 16, 24);
			add_point(s, 15, 24);
			add_point(s, 0, 1);
			end_polygon(s, &prev);
		}
		break;
	case 0x48:
	case 0x49:
	case 0x4a:
	case 0x4b: {
		static const int spade[][2] = {{8, 3},   {15, 10}, {16, 12}, {16, 15}, {15, 17},
		                               {14, 18}, {12, 18}, {9, 17},  {11, 21}};
		static const int heart[][2] = {{8, 5},  {9, 4},   {11, 3},  {14, 4}, {15, 5},
		                               {16, 7}, {16, 11}, {15, 14}, {8, 21}};
		static const int diamond[][2] = {{8, 3}, {16, 12}, {8, 21}};
		static const int club[][2] = {{8, 3},   {10, 4},  {12, 6},  {12, 8},  {11, 11},
		                              {13, 10}, {15, 11}, {16, 14}, {15, 17}, {13, 18},
		                              {11, 18}, {9, 17},  {11, 21}};
		const int (*half)[2] = (text == 0x48)   ? spade
		                       : (text == 0x49) ? heart
		                       : (text == 0x4a) ? diamond
		                                        : club;
		const int n = (text == 0x48) ? 9 : (text == 0x49) ? 9 : (text == 0x4a) ? 3 : 13;
		for (int i = 0; i < n; i++) {
			add_point(s, half[i][0], half[i][1]);
		}
		int i = s->total - 1;
		if ((i >= 0) && (s->points[i][0] > 8)) {
			add_point(s, 16 - s->points[i][0], s->points[i][1]);
		}
		for (; i >= 0; i--) {
			add_point(s, 16 - s->points[i][0], s->points[i][1]);
		}
		end_polygon(s, &prev);
	} break;
	case 0x4c: /* filled circle */
		ch = 0x217c;
		break;
	case 0x4d: /* circle */
		ch = 0x217b;
		break;
	case 0x51: /* yen */
		ch = 0x315f;
		break;
	case 0x52: /* year */
		ch = 0x472f;
		break;
	case 0x53: /* month */
		ch = 0x376e;
		break;
	case 0x54: /* day */
		ch = 0x467c;
		break;
	case 0x55: /* hour */
		ch = 0x3b7e;
		break;
	case 0x56: /* minute */
		ch = 0x4a2c;
		break;
	case 0x57: /* second */
		ch = 0x4943;
		break;
	default:
		break;
	}
	return ch;
}

/* Fills the CG polygons scaled from the 16x24 grid into the cell, sampling
 * each dot at its centre (even-odd per polygon; X88000's shapes have no
 * holes). */
unsigned draw_cg(const Canvas &canvas, int x0, int y0, int cx_draw, int cy_draw, unsigned text) {
	CGShape shape;
	const unsigned ch = cg_shape(text, &shape);
	int first = 0;

	for (int poly = 0; poly < shape.polygons; poly++) {
		const int count = shape.counts[poly];
		for (int dy = 0; dy < cy_draw; dy++) {
			const double py = (dy + 0.5) * 24.0 / cy_draw;
			for (int dx = 0; dx < cx_draw; dx++) {
				const double px = (dx + 0.5) * 16.0 / cx_draw;
				bool inside = false;
				for (int i = 0, j = count - 1; i < count; j = i++) {
					const double xi = shape.points[first + i][0];
					const double yi = shape.points[first + i][1];
					const double xj = shape.points[first + j][0];
					const double yj = shape.points[first + j][1];
					if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) {
						inside = !inside;
					}
				}
				if (inside) {
					canvas.set(x0 + dx, y0 + dy);
				}
			}
		}
		first += count;
	}
	return ch;
}

/* ---- font glyphs ---- */

enum {
	GLYPH_VERT = 1,
	GLYPH_OFS1 = 2,
	GLYPH_OFS2 = 4
};

/* Coverage at or above this (of 255) prints a dot.  Below the midpoint so
 * that one-dot strokes of narrow cells (proportional i, l) survive. */
constexpr unsigned char kInkThreshold = 64;

const Glyph *glyph_for(unsigned codepoint, int scale_w, int scale_h) {
	const auto key = std::make_tuple(static_cast<int>(codepoint), scale_w, scale_h, 0);
	auto found = g_raster.cache.find(key);
	if (found != g_raster.cache.end()) {
		return &found->second;
	}
	Glyph glyph;
	const float sx = stbtt_ScaleForMappingEmToPixels(&g_raster.font, static_cast<float>(scale_w));
	const float sy = stbtt_ScaleForMappingEmToPixels(&g_raster.font, static_cast<float>(scale_h));
	const int index = stbtt_FindGlyphIndex(&g_raster.font, static_cast<int>(codepoint));
	if (index != 0) {
		int x0, y0, x1, y1;
		stbtt_GetGlyphBitmapBox(&g_raster.font, index, sx, sy, &x0, &y0, &x1, &y1);
		glyph.x0 = x0;
		glyph.y0 = y0;
		glyph.width = x1 - x0;
		glyph.height = y1 - y0;
		if ((glyph.width > 0) && (glyph.height > 0)) {
			glyph.alpha.assign(static_cast<size_t>(glyph.width) * glyph.height, 0);
			stbtt_MakeGlyphBitmap(&g_raster.font, glyph.alpha.data(), glyph.width, glyph.height,
			                      glyph.width, sx, sy, index);
		}
	}
	return &g_raster.cache.emplace(key, std::move(glyph)).first->second;
}

/* Draws JIS X 0208 character `jis` in a cell_w x cell_h cell at (x0, y0) as
 * DrawPrinterObjectToCairo does: the em square is stretched to the cell, the
 * top of the font's ascent is at y0; vertical glyphs are turned a quarter
 * turn counter-clockwise, small kana and punctuation shifted (OFS1/OFS2). */
void draw_glyph(const Canvas &canvas, int x0, int y0, int cell_w, int cell_h, unsigned jis,
                int attrs, bool bold, bool italic) {
	const unsigned codepoint = jis_to_unicode(jis);
	if ((codepoint == 0) || (cell_w <= 0) || (cell_h <= 0) || !g_raster.ready) {
		return;
	}
	const bool vert = (attrs & GLYPH_VERT) != 0;
	const double ofs = (attrs & GLYPH_OFS2) ? 0.6 : (attrs & GLYPH_OFS1) ? 0.1 : 0.0;
	/* glyph x maps to the cell width (or height when turned) */
	const int scale_x = vert ? cell_h : cell_w;
	const int scale_y = vert ? cell_w : cell_h;
	const Glyph *glyph = glyph_for(codepoint, scale_x, scale_y);
	const double a = g_raster.ascent_ratio;
	const double slant = italic ? 0.2 * static_cast<double>(scale_x) / scale_y : 0.0;

	for (int by = 0; by < glyph->height; by++) {
		const double iy = glyph->y0 + by + 0.5;
		for (int bx = 0; bx < glyph->width; bx++) {
			if (glyph->alpha[static_cast<size_t>(by) * glyph->width + bx] < kInkThreshold) {
				continue;
			}
			const double ix = glyph->x0 + bx + 0.5 - slant * iy;
			int x, y;
			if (!vert) {
				x = x0 + static_cast<int>(std::floor(ix + (ofs * cell_w)));
				y = y0 + static_cast<int>(std::floor(cell_h * a + iy - (ofs * cell_h)));
			} else {
				x = x0 + static_cast<int>(std::floor(cell_w * (a - ofs) + iy));
				y = y0 + static_cast<int>(std::floor(cell_h * (1.0 - ofs) - ix));
			}
			canvas.set(x, y);
			if (bold) {
				canvas.set(x + 1, y);
			}
		}
	}
}

void draw_text(const Canvas &canvas, const PR201PAGE *page, const PR201OBJECT *obj) {
	const int font_type = obj->font_type;
	const bool vert = (font_type & PR201_FONT_VERT) != 0;
	const bool bold = (font_type & PR201_FONT_STRONG) != 0;
	const bool italic = (font_type & PR201_FONT_ITALIC) != 0;
	const int x_obj = obj->x - page->paper_left;
	const int y_obj = obj->y - page->paper_top;
	int cx = 0;

	if ((obj->first_char + obj->char_count > page->char_count) || (obj->char_count == 0)) {
		return;
	}
	for (unsigned i = 0; i < obj->char_count; i++) {
		const PR201CHAR &c = page->chars[obj->first_char + i];
		const int x = x_obj + cx + c.left_gap;
		unsigned jis = 0;
		if (c.type == PR201_CHAR_CG) {
			jis = draw_cg(canvas, x, y_obj, c.width, obj->height, c.code);
		} else if (c.type == PR201_CHAR_GAIJI) {
			if ((c.gaiji >= 0) && (static_cast<unsigned>(c.gaiji) < page->gaiji_count)) {
				const PR201GAIJI &g = page->gaiji[c.gaiji];
				if (g.offset + static_cast<unsigned>(g.vbytes * g.cx_dot) <= page->data_size) {
					draw_mono(canvas, x, y_obj, c.width, obj->height, page->data + g.offset,
					          g.cx_dot, g.cy_dot, g.vbytes, vert);
				}
			}
		} else {
			jis = pr201_raster_glyph_jis(c.type, c.code);
		}
		if (jis != 0) {
			int attrs = 0;
			if (vert) {
				if (!in_list(kNotTurn, jis)) {
					attrs |= GLYPH_VERT;
				}
				if (in_list(kOfs1, jis)) {
					attrs |= GLYPH_OFS1;
				}
				if (in_list(kOfs2, jis)) {
					attrs |= GLYPH_OFS2;
				}
			}
			draw_glyph(canvas, x, y_obj, c.width, obj->char_height, jis, attrs, bold, italic);
		}
		cx += c.left_gap + c.width + c.right_gap;
	}
	const int line_width = obj->line_type & PR201_LINE_WIDTH;
	if (line_width != 0) {
		const int kind = obj->line_type & PR201_LINE_KIND;
		if (kind == PR201_LINE_UPPER) {
			canvas.fill(x_obj, y_obj, obj->width, line_width);
		} else if (kind == PR201_LINE_UNDER) {
			canvas.fill(x_obj, y_obj + obj->height - line_width, obj->width, line_width);
		}
	}
}

} // namespace

extern "C" unsigned pr201_raster_glyph_jis(unsigned char type, unsigned short code) {
	switch (type) {
	case PR201_CHAR_ANK:
		return jis_han2zen(code);
	case PR201_CHAR_ASCII:
		return ((code >= 0x20) && (code <= 0x7e)) ? jis_han2zen(code) : 0;
	case PR201_CHAR_KATAKANA:
		return ((code >= 0x21) && (code <= 0x5f)) ? jis_han2zen(code + 0x80u) : 0;
	case PR201_CHAR_HIRAGANA:
		if ((code >= 0x21) && (code <= 0x5f)) {
			unsigned jis = jis_han2zen(code + 0x80u);
			if ((jis >= 0x2521) && (jis <= 0x2573)) {
				jis -= 0x0100;
			}
			return jis;
		}
		return 0;
	case PR201_CHAR_KANJI:
		return code;
	default:
		return 0;
	}
}

extern "C" int pr201_raster_init(const unsigned char *ttf, size_t size) {
	g_raster.cache.clear();
	g_raster.ready = false;
	if ((ttf == nullptr) || (size < 12)) {
		return -1;
	}
	const int offset = stbtt_GetFontOffsetForIndex(ttf, 0);
	if ((offset < 0) || !stbtt_InitFont(&g_raster.font, ttf, offset)) {
		return -1;
	}
	int ascent = 0, descent = 0, line_gap = 0;
	stbtt_GetFontVMetrics(&g_raster.font, &ascent, &descent, &line_gap);
	const int height = ascent - descent + line_gap;
	g_raster.ascent_ratio =
	    (height > 0) ? static_cast<float>(ascent) / static_cast<float>(height) : 0.8f;
	g_raster.ready = true;
	return 0;
}

extern "C" void pr201_raster_shutdown(void) {
	g_raster.cache.clear();
	g_raster.ready = false;
}

extern "C" int pr201_raster_page(const PR201PAGE *page, PR201BITMAP *bitmap) {
	if (bitmap == nullptr) {
		return -1;
	}
	bitmap->bits = nullptr;
	bitmap->width = bitmap->height = bitmap->stride = 0;
	if ((page == nullptr) || (page->paper_width <= 0) || (page->paper_height <= 0) ||
	    (page->paper_width > 16 * PR201_DPI * 4) || (page->paper_height > 16 * PR201_DPI * 4)) {
		return -1;
	}
	bitmap->width = static_cast<unsigned>(page->paper_width);
	bitmap->height = static_cast<unsigned>(page->paper_height);
	bitmap->stride = (bitmap->width + 7) / 8;
	bitmap->bits = static_cast<unsigned char *>(
	    std::calloc(static_cast<size_t>(bitmap->stride) * bitmap->height, 1));
	if (bitmap->bits == nullptr) {
		return -1;
	}
	const Canvas canvas{bitmap};
	/* images first, then text, as DrawPrinterObjectToCairo */
	for (unsigned i = 0; i < page->object_count; i++) {
		const PR201OBJECT &obj = page->objects[i];
		if ((obj.kind == PR201_OBJ_IMAGE) &&
		    (obj.offset + static_cast<unsigned>(obj.vbytes * obj.cx_dot) <= page->data_size)) {
			draw_mono(canvas, obj.x - page->paper_left, obj.y - page->paper_top, obj.width,
			          obj.height, page->data + obj.offset, obj.cx_dot, obj.cy_dot, obj.vbytes,
			          false);
		}
	}
	for (unsigned i = 0; i < page->object_count; i++) {
		if (page->objects[i].kind == PR201_OBJ_TEXT) {
			draw_text(canvas, page, &page->objects[i]);
		}
	}
	return 0;
}

extern "C" void pr201_raster_free(PR201BITMAP *bitmap) {
	if (bitmap != nullptr) {
		std::free(bitmap->bits);
		bitmap->bits = nullptr;
	}
}
