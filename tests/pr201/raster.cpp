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

/* M164: PC-PR201 pages drawn by sdl2/pr201_raster.cpp. */

#include <cstdio>
#include <vector>

#include "pr201.h"
#include "pr201_raster.h"

static unsigned failures;

#define CHECK(code, cond)                                                                          \
	do {                                                                                           \
		if (!(cond)) {                                                                             \
			std::printf("FAIL %s (%s:%d)\n", code, __FILE__, __LINE__);                            \
			failures++;                                                                            \
		}                                                                                          \
	} while (0)

static bool pixel(const PR201BITMAP &b, int x, int y) {
	return (b.bits[static_cast<size_t>(y) * b.stride + static_cast<size_t>(x / 8)] >> (7 - x % 8)) &
	       1;
}

static unsigned count(const PR201BITMAP &b, int x0, int y0, int x1, int y1) {
	unsigned n = 0;
	for (int y = y0; y < y1; y++) {
		for (int x = x0; x < x1; x++) {
			n += pixel(b, x, y) ? 1u : 0u;
		}
	}
	return n;
}

static bool render(const char *bytes, size_t size, PR201BITMAP *bitmap) {
	PR201 *p = pr201_create();
	for (size_t i = 0; i < size; i++) {
		pr201_write(p, static_cast<unsigned char>(bytes[i]));
	}
	pr201_flush(p);
	const bool ok =
	    (pr201_page_count(p) == 1) && (pr201_raster_page(pr201_page(p, 0), bitmap) == 0);
	pr201_destroy(p);
	return ok;
}

#define RENDER(literal, bitmap) render((literal), sizeof(literal) - 1, (bitmap))

int main(int argc, char **argv) {
	if (argc < 2) {
		std::printf("usage: %s font.ttf\n", argv[0]);
		return 2;
	}
	FILE *file = std::fopen(argv[1], "rb");
	if (file == nullptr) {
		std::printf("FAIL M164_RASTER_FONT_OPEN\n");
		return 1;
	}
	std::vector<unsigned char> font;
	unsigned char chunk[65536];
	size_t got;
	while ((got = std::fread(chunk, 1, sizeof(chunk), file)) > 0) {
		font.insert(font.end(), chunk, chunk + got);
	}
	std::fclose(file);
	CHECK("M164_RASTER_INIT", pr201_raster_init(font.data(), font.size()) == 0);
	CHECK("M164_RASTER_BAD_FONT", pr201_raster_init(chunk, 4) == -1);
	CHECK("M164_RASTER_REINIT", pr201_raster_init(font.data(), font.size()) == 0);

	/* The C15 paper starts 112 dots left of the head's first column. */
	const int left = 112;
	PR201BITMAP b;

	CHECK("M164_RASTER_ANK_RENDER", RENDER("A", &b));
	CHECK("M164_RASTER_SIZE", (b.width == 2400) && (b.height == 1760) && (b.stride == 300));
	const unsigned in_cell = count(b, left, 0, left + 16, 24);
	CHECK("M164_RASTER_ANK_INK", in_cell > 20);
	CHECK("M164_RASTER_ANK_ONLY", count(b, 0, 0, 2400, 1760) == in_cell);
	pr201_raster_free(&b);

	/* CG 87h (27h): a full 16 x 24 block */
	CHECK("M164_RASTER_CG_RENDER", RENDER("\x87", &b));
	CHECK("M164_RASTER_CG_BLOCK", count(b, left, 0, left + 16, 24) == 16u * 24u);
	CHECK("M164_RASTER_CG_ONLY", count(b, 0, 0, 2400, 1760) == 16u * 24u);
	pr201_raster_free(&b);

	/* kanji 3021h in a 24-dot cell on the second line (26 dots down) */
	CHECK("M164_RASTER_KANJI_RENDER", RENDER("\r\n\x1bK\x30\x21", &b));
	const unsigned kanji = count(b, left, 26, left + 24, 26 + 24);
	CHECK("M164_RASTER_KANJI_INK", kanji > 40);
	CHECK("M164_RASTER_KANJI_ONLY", count(b, 0, 0, 2400, 1760) == kanji);
	pr201_raster_free(&b);

	/* underline mode: the bottom row of the cell is ruled */
	CHECK("M164_RASTER_LINE_RENDER", RENDER("\x1bX \x1bY", &b));
	CHECK("M164_RASTER_UNDERLINE", count(b, left, 23, left + 16, 24) == 16u);
	CHECK("M164_RASTER_LINE_ONLY", count(b, 0, 0, 2400, 1760) == 16u);
	pr201_raster_free(&b);

	/* a 24-dot image column: bits 0 and 23 */
	CHECK("M164_RASTER_IMAGE_RENDER", RENDER("\x1bJ0001\x01\x00\x80", &b));
	CHECK("M164_RASTER_IMAGE_BITS",
	      pixel(b, left, 0) && pixel(b, left, 23) && (count(b, 0, 0, 2400, 1760) == 2u));
	pr201_raster_free(&b);

	CHECK("M164_RASTER_GLYPH_JIS",
	      (pr201_raster_glyph_jis(PR201_CHAR_ANK, 'A') == 0x2341) &&
	          (pr201_raster_glyph_jis(PR201_CHAR_HIRAGANA, 0x31) == 0x2422) &&
	          (pr201_raster_glyph_jis(PR201_CHAR_NULL, 'A') == 0));
	CHECK("M164_RASTER_NULL_PAGE", pr201_raster_page(nullptr, &b) == -1 && b.bits == nullptr);
	pr201_raster_shutdown();
	if (failures != 0) {
		std::printf("%u failure(s)\n", failures);
		return 1;
	}
	std::printf("pr201 raster: all checks passed\n");
	return 0;
}
