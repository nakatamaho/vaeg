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
#include "hostdrv_session.h"

#include "hostdrv_service.h"
#include "io/hostdrv_lifecycle.h"
#include "io/hostdrv_wire.h"

#include <cstdio>
#include <new>

#ifdef _WIN32
#include <shellapi.h>
#include <cwchar>
#include <memory>
#endif

namespace {
hostdrv::Service session;
bool bound;
bool interactive;

bool start_authorized(const char *path, bool writable, bool report_path,
                      hostdrv::Service::OfferReset reset = hostdrv::Service::OfferReset::revoke) {
    if (bound || !path || !*path || !session.bind_lifecycle()) {
        return false;
    }
    bound = true;
    try {
        if (session.enable(path, writable, reset)) {
            hostdrv_bind_exclusive_transport(hostdrv::Service::dispatch, &session);
            if (writable && report_path) {
                std::fputs("HOSTDRV: writable session for ", stderr);
                for (const auto *p = reinterpret_cast<const unsigned char *>(path); *p; ++p) {
                    if (*p < 0x20 || *p == 0x7f || *p == '\\') {
                        std::fprintf(stderr, "\\x%02x", unsigned(*p));
                    } else {
                        std::fputc(*p, stderr);
                    }
                }
                std::fputc('\n', stderr);
            }
            return true;
        }
    } catch (const std::bad_alloc &) {
        // Fail without leaving authority or exceptions at the C boundary.
    }
    vaeg_hostdrv_session_stop();
    return false;
}
}

int vaeg_hostdrv_session_start(const char *path, int writable, int argc, char **argv) {
    if (bound || !path) {
        return 0;
    }
#ifdef _WIN32
    try {
        // MinGW main() may have lost characters in the active ANSI code page.
        // Recover only the argument that the normal CLI parser selected.
        int count = 0;
        const std::unique_ptr<wchar_t *, decltype(&LocalFree)> wide(
            CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
        int index = 2;
        while (index < argc && argv[index] != path) ++index;
        if (!wide || count != argc || index == argc ||
            std::wcscmp(wide.get()[index - 1], L"--hostdrv-dir")) {
            return 0;
        }
        const auto *value = wide.get()[index];
        const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr, 0, nullptr, nullptr);
        if (length <= 1) {
            return 0;
        }
        std::string native(length, '\0');
        return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, native.data(), length, nullptr, nullptr) == length &&
            start_authorized(native.c_str(), writable != 0, true);
    } catch (const std::bad_alloc &) {
        return 0;
    }
#else
    (void)argc;
    (void)argv;
    return start_authorized(path, writable != 0, true);
#endif
}

void vaeg_hostdrv_session_stop(void) {
    if (bound) {
        hostdrv_bind_exclusive_transport(nullptr, nullptr);
        session.discard_dos_image();
        hostdrv_bind_lifecycle(nullptr, nullptr);
        bound = false;
    }
}

void vaeg_hostdrv_gui_enable(int enabled) {
    interactive = enabled != 0;
}

int vaeg_hostdrv_gui_available(void) {
    return interactive && hostdrv_native_mode();
}

int vaeg_hostdrv_gui_start(const char *utf8_path, int writable) {
    if (!vaeg_hostdrv_gui_available() || session.guarded() || session.offered()) {
        return 0;
    }
    // Only the interactive frontend calls this after explicit approval. The
    // picker already supplies UTF-8; do not route it through the CLI/argv
    // conversion or bypass the strict platform root selection in enable().
    vaeg_hostdrv_session_stop();
    return start_authorized(utf8_path, writable != 0, false,
                            hostdrv::Service::OfferReset::retain_uninstalled);
}

int vaeg_hostdrv_gui_detach(void) {
    if (!interactive || !bound || session.guarded()) {
        return 0;
    }
    vaeg_hostdrv_session_stop();
    return 1;
}

VAEG_HOSTDRV_STATUS vaeg_hostdrv_session_status(void) {
    if (session.offered()) {
        if (session.guarded()) {
            return session.writable() ? VAEG_HOSTDRV_INSTALLED_RW : VAEG_HOSTDRV_INSTALLED_RO;
        }
        return session.writable() ? VAEG_HOSTDRV_OFFERED_RW : VAEG_HOSTDRV_OFFERED_RO;
    }
    return session.guarded() ? VAEG_HOSTDRV_REVOKED_RESIDENT : VAEG_HOSTDRV_DISCONNECTED;
}
