/*
 * Copyright (c) 2026 Nakata Maho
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

#include "gui/ui_text.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>

static int failures;

static void fail(const char *code, const char *text) {
	std::fprintf(stderr, "%s: %s\n", code, text);
	++failures;
}

/* The printf conversions of a text, in order ("%%" included). */
static std::string conversions(const char *text) {
	std::string found;
	for (const char *p = text; *p != '\0'; ++p) {
		if (*p != '%') {
			continue;
		}
		const size_t length = std::strcspn(p + 1, "%diouxXeEfFgGaAcspn") + 2;
		/* "100% に": a percent sign in a text that is not a format. */
		if (std::strlen(p) < length || p[1] == ' ') {
			found += "%;";
			continue;
		}
		found.append(p, length);
		found += ';';
		p += length - 1;
	}
	return found;
}

static std::string id_suffix(const char *text) {
	const char *id = std::strstr(text, "##");
	return id != nullptr ? id : "";
}

static std::string outer_spaces(const std::string &text) {
	const size_t first = text.find_first_not_of(" \n");
	const size_t last = text.find_last_not_of(" \n");
	if (first == std::string::npos) {
		return text;
	}
	return text.substr(0, first) + "|" + text.substr(last + 1);
}

int main(void) {
	static const char untranslated[] = "UI_TEXT_TEST_UNTRANSLATED";
	std::set<std::string> keys;

	if (ui_text_language() != UI_LANGUAGE_JAPANESE) {
		fail("UI_TEXT_DEFAULT_LANGUAGE", "Japanese is not the default");
	}
	for (size_t i = 0; i < ui_text_entry_count(); ++i) {
		const char *japanese;
		const char *english;
		ui_text_entry(i, &japanese, &english);
		if (!keys.insert(japanese).second) {
			fail("UI_TEXT_DUPLICATE_KEY", japanese);
		}
		if (conversions(japanese) != conversions(english)) {
			fail("UI_TEXT_FORMAT_MISMATCH", japanese);
		}
		if (id_suffix(japanese) != id_suffix(english)) {
			fail("UI_TEXT_ID_MISMATCH", japanese);
		}
		if (outer_spaces(japanese) != outer_spaces(english)) {
			fail("UI_TEXT_SPACING_MISMATCH", japanese);
		}
		ui_text_set_language(UI_LANGUAGE_JAPANESE);
		if (ui_text(japanese) != japanese) {
			fail("UI_TEXT_JAPANESE_CHANGED", japanese);
		}
		ui_text_set_language(UI_LANGUAGE_ENGLISH);
		if (std::strcmp(ui_text(japanese), english) != 0) {
			fail("UI_TEXT_LOOKUP", japanese);
		}
	}
	if (ui_text(untranslated) != untranslated || ui_text(nullptr) != nullptr) {
		fail("UI_TEXT_FALLBACK", untranslated);
	}
	for (int invalid : {-1, static_cast<int>(UI_LANGUAGE_COUNT), 255}) {
		ui_text_set_language(UI_LANGUAGE_ENGLISH);
		ui_text_set_language(invalid);
		if (ui_text_language() != UI_LANGUAGE_JAPANESE) {
			fail("UI_TEXT_INVALID_LANGUAGE", "an unknown language is not Japanese");
		}
	}
	/* The mismatch checks themselves must tell a wrong entry apart. */
	if (conversions("%s %u") == conversions("%u %s") || conversions("%d") == conversions("x")) {
		fail("UI_TEXT_TEST_CHECKER", "conversions");
	}
	return failures == 0 ? 0 : 1;
}
