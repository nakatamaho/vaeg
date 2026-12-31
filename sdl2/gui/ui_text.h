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

/* Display language of the GUI. The Japanese literal in the source is the key;
 * ui_text() returns its translation in the selected language, or the literal
 * itself when Japanese is selected or no translation exists. */

#ifndef VAEG_UI_TEXT_H
#define VAEG_UI_TEXT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Values of GUI_language in vaeg.cfg; append only. */
typedef enum {
	UI_LANGUAGE_JAPANESE = 0,
	UI_LANGUAGE_ENGLISH = 1,
	UI_LANGUAGE_COUNT
} UI_LANGUAGE;

/* format_arg keeps the compiler's printf checks working through ui_text(). */
#if defined(__GNUC__) || defined(__clang__)
#define UI_TEXT_FORMAT __attribute__((format_arg(1)))
#else
#define UI_TEXT_FORMAT
#endif

/* An unknown value selects Japanese. */
void ui_text_set_language(int language);
int ui_text_language(void);

/* NULL gives NULL. The result is `japanese` or a static string. */
const char *ui_text(const char *japanese) UI_TEXT_FORMAT;

/* The translation table, for tests. */
size_t ui_text_entry_count(void);
void ui_text_entry(size_t index, const char **japanese, const char **english);

#ifdef __cplusplus
}
#endif

#endif
