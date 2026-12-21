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
#ifndef VAEG_SDL2_GUI_GUI_H
#define VAEG_SDL2_GUI_GUI_H

#ifdef __cplusplus
extern "C" {
#endif

BOOL gui_initialize(void *window, void *renderer, const char *argv0);
void gui_shutdown(void);
BOOL gui_process_event(const void *event);
BOOL gui_guest_keyboard_blocked(void);
BOOL gui_guest_mouse_blocked(void);
BOOL gui_copy_screen_text(void);
BOOL gui_save_screenshot(void);
/* M125: quick save (newest of five, older ones moved down) or quick load
 * of the newest; ignored within one second of the previous one */
void gui_quick_save(void);
void gui_quick_load(void);
void gui_reset_guest(void);
BOOL gui_quick_rotate_selftest(const char *root, char *problem, size_t size);
BOOL gui_state_save_result_selftest(void);
BOOL gui_state_load_result_selftest(void);
BOOL gui_state_tape_software_selftest(void);
void gui_new_frame(void);
void gui_draw(void);
/* Logical window units, independent of guest scaling and HiDPI pixels. */
int gui_status_bar_height(void);
void gui_render(void);
BOOL gui_overlay_selftest(void);
BOOL gui_settings_hostfat_guard_selftest(const char *root);
BOOL gui_file_filter_selftest(void);
BOOL gui_printer_pdf_selftest(const char *path);
/* M122: recent-folder lists; `root` is an empty, writable test directory */
BOOL gui_recent_dirs_selftest(const char *root, char *problem, size_t size);
BOOL gui_recent_boot_media_selftest(const char *root, char *problem, size_t size);
void gui_display_capture_result(const char *path, BOOL success);
void gui_overlay_rect(int x, int y, int width, int height, unsigned char r, unsigned char g,
                      unsigned char b, unsigned char a);

/* M110: record a medium the user inserted outside the GUI's own dialogs
 * (drag and drop) in the drive's history. */
enum {
	GUI_HISTORY_FDD1 = 0,
	GUI_HISTORY_FDD2 = 1,
	/* M196: 2TD1/2TD2 history for dropped 2TD images */
	GUI_HISTORY_TD2_1 = 2,
	GUI_HISTORY_TD2_2 = 3
};
void gui_history_add(int kind, const char *path);
/* M124: at exit, the display goes into the running session's recent boot */
void gui_session_end(void);

#ifdef __cplusplus
}
#endif

#endif
