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
#include <cstring>
#include <filesystem>
#include <new>

#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#include <shellapi.h>
#include <cwchar>
#include <memory>
#endif

namespace {
hostdrv::Service session;
bool bound;
bool interactive;
std::filesystem::path diagnostic_path, diagnostic_config;
char diagnostic_last[128];
constexpr char diagnostic_header[] = "vaeg HOSTDRV diagnostics v1\n";
constexpr std::size_t diagnostic_header_size = sizeof(diagnostic_header) - 1;
char diagnostic_log[4096];
std::size_t diagnostic_size;

void write_diagnostics() {
    if (diagnostic_path.empty()) return;
    // Also reject a settings file that resolves to the log (e.g. a config
    // symlink or a Win32 spelling with trailing dots).
    std::error_code ignored;
    if (std::filesystem::equivalent(diagnostic_path, diagnostic_config, ignored)) return;
    // Only a new file or an existing regular, single-link file with our
    // versioned header may be written. Check the same handle we will write.
    char header[diagnostic_header_size];
#ifdef _WIN32
    const auto open_log = [](DWORD disposition) {
        return CreateFileW(diagnostic_path.c_str(), GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ, nullptr, disposition, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    };
    HANDLE file = open_log(CREATE_NEW);
    const bool created = file != INVALID_HANDLE_VALUE;
    if (!created) {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return;
        file = open_log(OPEN_EXISTING);
        if (file == INVALID_HANDLE_VALUE) return;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    DWORD count = 0;
    if (GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        info.nNumberOfLinks == 1 && (created ||
        (ReadFile(file, header, sizeof(header), &count, nullptr) && count == sizeof(header) &&
         !std::memcmp(header, diagnostic_header, sizeof(header))))) {
        std::size_t offset = created ? 0 : diagnostic_header_size;
        while (offset < diagnostic_size) {
            DWORD written = 0;
            if (!WriteFile(file, diagnostic_log + offset, static_cast<DWORD>(diagnostic_size - offset),
                           &written, nullptr) || !written) break;
            offset += written;
        }
        if (offset == diagnostic_size && !SetEndOfFile(file)) {
            std::fputs("HOSTDRV: could not trim diagnostic log\n", stderr);
        }
    }
    CloseHandle(file);
#elif defined(__linux__)
    constexpr int flags = O_RDWR | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;
    int fd = open(diagnostic_path.c_str(), flags | O_CREAT | O_EXCL, 0600);
    const bool created = fd >= 0;
    if (!created) {
        if (errno != EEXIST) return;
        fd = open(diagnostic_path.c_str(), flags);
        if (fd < 0) return;
    }
    struct stat info{};
    if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_nlink == 1 &&
        flock(fd, LOCK_EX | LOCK_NB) == 0 && (created ||
        (read(fd, header, sizeof(header)) == static_cast<ssize_t>(sizeof(header)) &&
         !std::memcmp(header, diagnostic_header, sizeof(header))))) {
        std::size_t offset = created ? 0 : diagnostic_header_size;
        while (offset < diagnostic_size) {
            const auto written = write(fd, diagnostic_log + offset, diagnostic_size - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) break;
            offset += static_cast<std::size_t>(written);
        }
        if (offset == diagnostic_size && ftruncate(fd, static_cast<off_t>(diagnostic_size)) != 0) {
            std::fputs("HOSTDRV: could not trim diagnostic log\n", stderr);
        }
    }
    close(fd);
#endif
}

void record_diagnostic(const char *reason, unsigned status, const char *origin, uint32_t error) {
    char line[sizeof(diagnostic_last)];
    if (origin) {
        std::snprintf(line, sizeof(line), "%s status=%u %s=%lu", reason, status, origin,
                      static_cast<unsigned long>(error));
    } else {
        std::snprintf(line, sizeof(line), "%s status=%u", reason, status);
    }
    if (!std::strcmp(line, diagnostic_last)) return; // don't flood on repeated DOS retries
    std::strcpy(diagnostic_last, line);
    std::fprintf(stderr, "HOSTDRV: %s\n", line);
    const std::size_t size = std::strlen(line);
    while (diagnostic_size + size + 1 > sizeof(diagnostic_log)) {
        char *const body = diagnostic_log + diagnostic_header_size;
        const auto end = static_cast<const char *>(std::memchr(body, '\n', diagnostic_size - diagnostic_header_size));
        diagnostic_size -= static_cast<std::size_t>(end - body + 1);
        std::memmove(body, end + 1, diagnostic_size - diagnostic_header_size);
    }
    std::memcpy(diagnostic_log + diagnostic_size, line, size);
    diagnostic_size += size;
    diagnostic_log[diagnostic_size++] = '\n';
    write_diagnostics();
}

bool start_authorized(const char *path, bool writable, bool report_path,
                      hostdrv::Service::OfferReset reset = hostdrv::Service::OfferReset::revoke,
                      bool minix_names = false) {
    hostdrv_diag_clear();
    if (bound || !path || !*path || !session.bind_lifecycle()) {
        hostdrv_diag_report("HD_START_BLOCKED", 0);
        return false;
    }
    bound = true;
    try {
        if (session.enable(path, writable, reset, minix_names)) {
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
            hostdrv_diag_clear();
            return true;
        }
        hostdrv_diag_report("HD_ROOT_REFUSED", 0);
    } catch (const std::bad_alloc &) {
        hostdrv_diag_report("HD_OUT_OF_MEMORY", 0);
    }
    vaeg_hostdrv_session_stop();
    return false;
}
}

void vaeg_hostdrv_diag_init(const char *config_path) {
    diagnostic_path.clear();
    diagnostic_config.clear();
    diagnostic_last[0] = '\0';
    std::memcpy(diagnostic_log, diagnostic_header, diagnostic_header_size);
    diagnostic_size = diagnostic_header_size;
    hostdrv_diag_bind(record_diagnostic);
    if (!config_path || !*config_path) return;
    try {
        const auto cfg = std::filesystem::u8path(config_path);
#ifdef _WIN32
        if (CompareStringOrdinal(cfg.filename().c_str(), -1, L"hostdrv.log", -1, TRUE) == CSTR_EQUAL) return;
#else
        if (cfg.filename() == "hostdrv.log") return;
#endif
        diagnostic_config = std::filesystem::absolute(cfg);
        diagnostic_path = diagnostic_config.parent_path() / "hostdrv.log";
    } catch (const std::exception &) {
        diagnostic_path.clear();
    }
}

const char *vaeg_hostdrv_diag_last(void) {
    return diagnostic_last;
}

int vaeg_hostdrv_session_start(const char *path, int writable, int remount, int minix_names, int argc, char **argv) {
    using Policy = hostdrv::Service::OfferReset;
    const auto policy = remount ? Policy::remount : Policy::revoke;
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
            start_authorized(native.c_str(), writable != 0, true, policy, minix_names != 0);
    } catch (const std::bad_alloc &) {
        return 0;
    }
#else
    (void)argc;
    (void)argv;
    return start_authorized(path, writable != 0, true, policy, minix_names != 0);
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
