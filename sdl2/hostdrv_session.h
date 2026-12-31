/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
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
#ifndef VAEG_HOSTDRV_SESSION_H
#define VAEG_HOSTDRV_SESSION_H

#ifdef __cplusplus
extern "C" {
#endif

/* Emulator thread only: after startup reset, and after final core shutdown. */
int vaeg_hostdrv_session_start(const char *path, int writable, int remount, int minix_names, int argc, char **argv);
void vaeg_hostdrv_session_stop(void);

/* NULL config path keeps diagnostics on stderr only. */
void vaeg_hostdrv_diag_init(const char *config_path);
const char *vaeg_hostdrv_diag_last(void);

/* Emulator thread only. The interactive frontend enables this after startup;
 * selftest and scripted runs never grant GUI access. */
void vaeg_hostdrv_gui_enable(int enabled);
int vaeg_hostdrv_gui_available(void);
int vaeg_hostdrv_gui_start(const char *utf8_path, int writable);
int vaeg_hostdrv_gui_detach(void);

typedef enum {
    VAEG_HOSTDRV_DISCONNECTED,
    VAEG_HOSTDRV_OFFERED_RO,
    VAEG_HOSTDRV_OFFERED_RW,
    VAEG_HOSTDRV_INSTALLED_RO,
    VAEG_HOSTDRV_INSTALLED_RW,
    VAEG_HOSTDRV_REVOKED_RESIDENT
} VAEG_HOSTDRV_STATUS;

VAEG_HOSTDRV_STATUS vaeg_hostdrv_session_status(void);

#ifdef __cplusplus
}
#endif

#endif
