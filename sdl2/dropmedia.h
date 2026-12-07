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

#ifndef VAEG_SDL2_DROPMEDIA_H
#define VAEG_SDL2_DROPMEDIA_H

#ifdef __cplusplus
extern "C" {
#endif

BOOL dropmedia_process_event(const void *event);
BOOL dropmedia_path_is_archive(const char *path);
BOOL dropmedia_mount_archive(const char *path, UINT first_drive);
/* M196: what an image is by content (bits): usable in an FDD, usable in a
 * 2TD drive, and a 2TD-format image (media type 50h). */
enum {
	DROPMEDIA_IMAGE_FDD = 0x01,
	DROPMEDIA_IMAGE_TD2 = 0x02,
	DROPMEDIA_IMAGE_TD2_FORMAT = 0x04
};
UINT dropmedia_image_kind(const char *path);
/* M196: the other disks of an archive in a drive, and 2TD archives. */
UINT dropmedia_archive_members(const char *mounted_path, char (*paths)[MAX_PATH], UINT max_paths);
BOOL dropmedia_mount_archive_member(const char *path, UINT drive, const char *member, UINT image);
BOOL dropmedia_path_is_td2_archive(const char *path);
BOOL dropmedia_extract_td2(const char *path, const char *member, char *extracted, UINT size);
BOOL dropmedia_path_is_tape_archive(const char *path);
BOOL dropmedia_extract_tape(const char *path, char *extracted, UINT size);
BOOL dropmedia_source_archive(const char *mounted_path, char *archive, UINT size);
BOOL dropmedia_fdd_source_directory(UINT drive, const char *mounted_path, char *directory,
                                    UINT directory_size);
const char *dropmedia_status(void);
void dropmedia_initialize(void);
void dropmedia_set_session_fdd_references(const char *first, const char *second);
void dropmedia_set_session_td2_references(const char *first, const char *second);
void dropmedia_prune_storage(void);
void dropmedia_shutdown(void);
BOOL dropmedia_selftest(void);

#ifdef __cplusplus
}
#endif

#endif
