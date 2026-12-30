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
#include "sdl2/hostdrv_service.h"
#include "sdl2/hostdrv_session.h"
#include "io/hostdrv_lifecycle.h"
extern "C" {
#include "io/hostdrv_wire.h"
#include "sdl2/cliopts.h"
}

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>
#if __has_include(<linux/openat2.h>)
#include <linux/openat2.h>
#endif

namespace {
namespace fs = std::filesystem;
struct Scratch {
    fs::path path;
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};
int write_error, sync_error, time_error, close_error, rename_error, open_error;
int last_sync_fd = -1;
std::size_t short_limit;
unsigned writes, syncs, times, unlinks, fail_unlink;
bool rename_race;
unsigned delete_pin_opens;
int fail_stat_fd = -1;
int ledger_error, ledger_fd = -1, checked_parent_error;
unsigned ledger_stats;
unsigned renames;
hostdrv_dispatch bound_dispatch;
void *bound_context;
bool native_mode;

void check(bool pass, const char *code) {
    if (!pass) {
        std::cerr << "HD_RW_" << code << '\n';
        std::exit(1);
    }
}

std::string contents(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

struct Exchange {
    hostdrv::Service service;
    std::array<std::uint8_t, HD_PACKET> packet{};
    std::uint32_t generation = 0;
    std::uint16_t seq = 0;
    int busy = 0;
    bool use_gui_session = false;

    unsigned call(unsigned op, std::string_view path = {}, unsigned options = 0, std::uint32_t token = 0,
                  std::uint32_t offset = 0, std::string_view data = {}, unsigned attr = 0, bool malformed = false) {
        packet.fill(0);
        std::memcpy(packet.data(), "HDR1", 4);
        packet[HD_VERSION] = 1;
        packet[HD_OPCODE] = op;
        hostdrv_put16(packet.data() + HD_SEQUENCE, ++seq);
        hostdrv_put32(packet.data() + HD_GENERATION, op == HD_QUERY ? 0 : generation);
        hostdrv_put32(packet.data() + HD_TOKEN, token);
        hostdrv_put32(packet.data() + HD_OFFSET, op == HD_SET_TIME ? 0 : offset);
        hostdrv_put16(packet.data() + HD_OPTIONS, options);
        hostdrv_put16(packet.data() + HD_ATTR, attr);
        hostdrv_put16(packet.data() + HD_PATH, path.size());
        if (!path.empty()) {
            std::memcpy(packet.data() + HD_HEADER, path.data(), path.size());
        }
        if (!data.empty()) {
            std::memcpy(packet.data() + HD_HEADER + path.size(), data.data(), data.size());
        }
        unsigned capacity = 0;
        switch (op) {
        case HD_READ:
            capacity = 8;
            hostdrv_put16(packet.data() + HD_COUNT, capacity);
            break;
        case HD_WRITE:
            capacity = 2;
            hostdrv_put16(packet.data() + HD_COUNT, data.size());
            break;
        case HD_RENAME:
            hostdrv_put16(packet.data() + HD_PATH2, data.size());
            break;
        case HD_UNLINK:
            hostdrv_put16(packet.data() + HD_COUNT, data.size());
            break;
        case HD_OPEN_ACTION:
            capacity = 1;
            break;
        case HD_SPACE: case HD_SPACE_RW:
            capacity = 16;
            break;
        case HD_FIND_FIRST: case HD_FIND_NEXT:
            capacity = 11;
            break;
        case HD_SET_TIME:
            hostdrv_put16(packet.data() + HD_TIME, offset);
            hostdrv_put16(packet.data() + HD_DATE, offset >> 16);
            break;
        default:
            break;
        }
        hostdrv_put16(packet.data() + HD_INPUT, path.size() + data.size());
        hostdrv_put16(packet.data() + HD_CAPACITY, capacity + malformed);
        const auto request = packet;
        const auto result = hostdrv_exchange(&busy, packet.data(),
            use_gui_session ? bound_dispatch : service.dispatch,
            use_gui_session ? bound_context : &service);
        check(!busy, "BUSY_UNWOUND");
        if (result != (HD_REPLY_BASE | HD_COMPLETED)) {
            check(packet == request, "TRANSPORT_FAILURE_NO_PACKET_WRITE");
            return 0x100 + (result & 0xff);
        }
        check(hostdrv_response_valid(result, request.data(), packet.data()), "RESPONSE_CONTRACT");
        return word(HD_STATUS);
    }
    unsigned action(std::string_view path, const char action, unsigned options = 0x42, unsigned attr = 0) {
        return call(HD_OPEN_ACTION, path, options, 0, 0, {&action, 1}, attr);
    }
    unsigned rename(std::string_view src, std::string_view dst) {
        return call(HD_RENAME, src, 0, 0, 0, dst);
    }
    unsigned batch(std::string_view pattern, unsigned attr = 0) {
        return call(HD_UNLINK, {}, 1, 0, 0, pattern, attr);
    }
    unsigned write(std::uint32_t token, std::uint32_t offset, std::string_view bytes, bool malformed = false) {
        return call(HD_WRITE, {}, 0, token, offset, bytes, 0, malformed);
    }
    unsigned lock(std::uint32_t token, unsigned start, unsigned length, unsigned owner, unsigned options = 0) {
        char bytes[10];
        auto *p = reinterpret_cast<std::uint8_t *>(bytes);
        hostdrv_put32(p, start);
        hostdrv_put32(p + 4, length);
        hostdrv_put16(p + 8, owner);
        return call(HD_LOCK_RANGE, {}, options, token, 0, {bytes, sizeof bytes});
    }
    bool attach(const fs::path &root) {
        if (!service.enable(root.string(), true) || call(HD_QUERY) || word(HD_CAPS) != (HD_CAP_RW | HD_CAP_TIME)) {
            return false;
        }
        generation = dword(HD_GENERATION);
        return call(HD_ATTACH) == 0;
    }
    std::uint16_t word(unsigned offset) const { return hostdrv_get16(packet.data() + offset); }
    std::uint32_t dword(unsigned offset) const { return hostdrv_get32(packet.data() + offset); }
    std::uint32_t token() const { return dword(HD_TOKEN); }
    unsigned close(std::uint32_t id) { return call(HD_CLOSE, {}, 0, id); }
};

void diagnostic_fixture(const fs::path &dir) {
    check(fs::create_directory(dir), "DIAG_DIR");
    const auto root = dir / "DO_NOT_LOG_PATH";
    const auto cfg = (dir / "settings.cfg").string();
    const auto log = dir / "hostdrv.log";
    check(fs::create_directory(root), "DIAG_ROOT");
    std::ofstream(root / "OWNER") << "DO_NOT_LOG_CONTENTS";
    vaeg_hostdrv_diag_init(cfg.c_str());

    Exchange x;
    check(x.attach(root), "DIAG_ATTACH_BASELINE");
    check(x.call(HD_OPEN, "OWNER", 0x42) == 0 && x.close(x.token()) == 0 &&
          !*vaeg_hostdrv_diag_last() && !fs::exists(log), "DIAG_OPEN_BASELINE");
    open_error = EIO;
    const std::string header = "vaeg HOSTDRV diagnostics v1\n";
    const auto lookup = "HD_LOOKUP_REFUSED status=31 errno=" + std::to_string(EIO);
    check(x.call(HD_OPEN, "OWNER", 0x42) == 31 && !open_error && vaeg_hostdrv_diag_last() == lookup &&
          contents(log) == header + lookup + '\n', "DIAG_LOOKUP_NATIVE_ERROR");

    Exchange y;
    check(y.service.enable(root.string()) && y.call(HD_QUERY) == 0, "DIAG_QUERY_BASELINE");
    y.generation = y.dword(HD_GENERATION) + 1;
    check(y.call(HD_ATTACH) == 21 && !std::strcmp(vaeg_hostdrv_diag_last(), "HD_ATTACH_STALE_OFFER status=21"),
          "DIAG_STALE_GENERATION_NO_LEAKED_ERRNO");
    --y.generation;
    check(y.call(HD_ATTACH) == 0, "DIAG_ATTACH_CORRECT_GENERATION");
    y.service.discard_dos_image();
    check(y.call(HD_QUERY) == 21 && !std::strcmp(vaeg_hostdrv_diag_last(), "HD_QUERY_NO_OFFER status=21"),
          "DIAG_QUERY_WITHOUT_OFFER");

    for (unsigned i = 1; i <= 256; ++i) {
        hostdrv_diag_hint("fixture", i);
        hostdrv_diag_report("HD_TEST", 0);
    }
    const auto bounded = contents(log);
    check(bounded.size() <= 4096 && bounded.rfind(header + "HD_TEST status=0 fixture=", 0) == 0 &&
          bounded.substr(bounded.rfind('\n', bounded.size() - 2) + 1) == "HD_TEST status=0 fixture=256\n" &&
          bounded.find("DO_NOT_LOG") == std::string::npos, "DIAG_BOUNDED_RECORDS");

    const auto sidecar = dir / "sidecar";
    check(fs::create_directory(sidecar), "DIAG_SIDECAR");
    const auto side_cfg = (sidecar / "settings.cfg").string();
    const auto target = dir / "sentinel";
    std::ofstream(target) << "untouched";
    fs::create_symlink(fs::absolute(target), sidecar / "hostdrv.log");
    vaeg_hostdrv_diag_init(side_cfg.c_str());
    check(y.call(HD_QUERY) == 21 && contents(target) == "untouched", "DIAG_LOG_REFUSES_SYMLINK");
    const auto existing = dir / "existing";
    check(fs::create_directory(existing), "DIAG_EXISTING_DIR");
    const auto existing_cfg = (existing / "settings.cfg").string();
    const auto existing_log = existing / "hostdrv.log";
    const auto query = "HD_QUERY_NO_OFFER status=21\n";
    std::ofstream(existing_log, std::ios::binary) << bounded;
    vaeg_hostdrv_diag_init(existing_cfg.c_str());
    check(y.call(HD_QUERY) == 21 && contents(existing_log) == header + query, "DIAG_LOG_OWN_HEADER_BASELINE");
    auto foreign = contents(existing_log);
    foreign[0] = '!';
    std::ofstream(existing_log, std::ios::binary) << foreign;
    vaeg_hostdrv_diag_init(existing_cfg.c_str());
    int capture[2];
    check(pipe(capture) == 0, "DIAG_FOREIGN_PIPE");
    const int saved = dup(STDERR_FILENO);
    check(saved >= 0 && dup2(capture[1], STDERR_FILENO) >= 0 && close(capture[1]) == 0, "DIAG_FOREIGN_CAPTURE");
    const auto status = y.call(HD_QUERY);
    std::fflush(stderr);
    check(dup2(saved, STDERR_FILENO) >= 0 && close(saved) == 0, "DIAG_FOREIGN_RESTORE");
    char buf[128];
    const auto n = read(capture[0], buf, sizeof(buf));
    check(close(capture[0]) == 0 && status == 21 && n > 0 &&
          std::string(buf, static_cast<std::size_t>(n)) == std::string("HOSTDRV: ") + query &&
          contents(existing_log) == foreign, "DIAG_LOG_FOREIGN_HEADER_STDERR_ONLY");
    fs::create_symlink(fs::absolute(log), cfg);
    vaeg_hostdrv_diag_init(cfg.c_str());
    check(y.call(HD_QUERY) == 21 && contents(log) == bounded, "DIAG_LOG_REFUSES_CONFIG_ALIAS");
    vaeg_hostdrv_diag_init(nullptr);
    hostdrv_diag_bind(nullptr);
}

void cli(const fs::path &root) {
    char program[] = "vaeg", flag[] = "--hostdrv-write", opt[] = "--hostdrv-dir";
    auto path = root.string();
    char *argv[] = {program, flag, opt, path.data(), nullptr};
    VAEG_CLI_OPTIONS options;
    char error[256];
    check(vaeg_cli_parse(4, argv, &options, error, sizeof error) == SUCCESS && options.hostdrv_write &&
          options.hostdrv_path == argv[3], "CLI_ACCEPTS_EXPLICIT_PAIR");
    check(vaeg_cli_parse(2, argv, &options, error, sizeof error) == FAILURE &&
          std::strstr(error, "--hostdrv-write requires --hostdrv-dir"), "CLI_REQUIRES_SAME_INVOCATION");
    char minix_opt[] = "--hostdrv-minix";
    char *exact[] = {program, minix_opt, opt, path.data(), nullptr};
    check(vaeg_cli_parse(2, exact, &options, error, sizeof error) == FAILURE &&
          vaeg_cli_parse(4, exact, &options, error, sizeof error) == SUCCESS &&
          options.hostdrv_minix && !options.hostdrv_write, "CLI_MINIX_REQUIRES_ROOT");
    char *readonly[] = {program, opt, path.data(), nullptr};
    check(vaeg_cli_parse(3, readonly, &options, error, sizeof error) == SUCCESS && !options.hostdrv_write,
          "CLI_DEFAULT_READONLY");
    open_error = ENOSYS;
    check(!vaeg_hostdrv_session_start(path.c_str(), 1, 0, 0, 4, argv) && !bound_dispatch,
          "SESSION_REFUSES_WITHOUT_FALLBACK");
    int capture[2];
    check(pipe(capture) == 0, "LOG_PIPE");
    const int saved = dup(STDERR_FILENO);
    std::fflush(stderr);
    check(saved >= 0 && dup2(capture[1], STDERR_FILENO) >= 0 && close(capture[1]) == 0, "LOG_CAPTURE");
    const bool started = vaeg_hostdrv_session_start(path.c_str(), 1, 0, 0, 4, argv) && bound_dispatch;
    vaeg_hostdrv_session_stop();
    std::fflush(stderr);
    check(dup2(saved, STDERR_FILENO) >= 0 && close(saved) == 0, "LOG_RESTORE");
    std::string log;
    char buf[512];
    for (ssize_t n; (n = read(capture[0], buf, sizeof buf)) > 0;) {
        log.append(buf, n);
    }
    check(close(capture[0]) == 0 && started && !bound_dispatch && fs::is_empty(root) &&
          log == "HOSTDRV: writable session for " + path + "\n", "ONE_LOG_LINE_WITH_ROOT_AND_NO_PROBE");
}

void gui_session(const fs::path &root) {
    const auto path = fs::absolute(root).string();
    native_mode = true;
    check(!vaeg_hostdrv_gui_start(path.c_str(), 0) && !bound_dispatch, "GUI_DISABLED_BY_DEFAULT");
    vaeg_hostdrv_gui_enable(1);
    native_mode = false;
    check(!vaeg_hostdrv_gui_start(path.c_str(), 0) && !bound_dispatch, "GUI_NATIVE_REQUIRED");
    native_mode = true;
    open_error = ENOSYS;
    check(!vaeg_hostdrv_gui_start(path.c_str(), 0) && !bound_dispatch, "GUI_NO_WEAK_ROOT_FALLBACK");
    check(vaeg_hostdrv_gui_start(path.c_str(), 0) && bound_dispatch &&
          vaeg_hostdrv_session_status() == VAEG_HOSTDRV_OFFERED_RO, "GUI_OFFER_READ_ONLY");
    check(!vaeg_hostdrv_gui_start(path.c_str(), 1), "GUI_NO_UPGRADE_IN_PLACE");
    check(vaeg_hostdrv_gui_detach() && !bound_dispatch &&
          vaeg_hostdrv_session_status() == VAEG_HOSTDRV_DISCONNECTED, "GUI_DETACH_UNINSTALLED");

    Exchange guest;
    guest.use_gui_session = true;
    check(vaeg_hostdrv_gui_start(path.c_str(), 0) && guest.call(HD_QUERY) == 0 &&
          guest.word(HD_CAPS) == HD_CAP_RO, "GUI_OFFER_VISIBLE_TO_GUEST");
    guest.generation = guest.dword(HD_GENERATION);
    for (const int discarded : {0, 1}) {
        hostdrv_reset(discarded);
        check(!hostdrv_state_guarded() && vaeg_hostdrv_session_status() == VAEG_HOSTDRV_OFFERED_RO &&
              guest.call(HD_ATTACH) == 21 && guest.call(HD_QUERY) == 0 &&
              guest.word(HD_CAPS) == HD_CAP_RO && guest.dword(HD_GENERATION) > guest.generation,
              "GUI_BOOT_RETAINS_ONLY_UNINSTALLED_OFFER");
        guest.generation = guest.dword(HD_GENERATION);
    }
    check(guest.call(HD_ATTACH) == 0 && hostdrv_state_guarded() &&
          vaeg_hostdrv_session_status() == VAEG_HOSTDRV_INSTALLED_RO &&
          !vaeg_hostdrv_gui_detach(), "GUI_PRESERVES_RESIDENT_GUARD");
    hostdrv_reset(0);
    check(guest.call(HD_QUERY) == 21 && hostdrv_state_guarded() &&
          vaeg_hostdrv_session_status() == VAEG_HOSTDRV_REVOKED_RESIDENT &&
          !vaeg_hostdrv_gui_detach() && !vaeg_hostdrv_gui_start(path.c_str(), 0), "GUI_WARM_RESET_REVOKES");
    hostdrv_reset(1);
    check(guest.call(HD_QUERY) == 21 && !hostdrv_state_guarded() &&
          vaeg_hostdrv_session_status() == VAEG_HOSTDRV_DISCONNECTED, "GUI_FULL_RESET_NO_REGRANT");
    check(vaeg_hostdrv_gui_start(path.c_str(), 1) && guest.call(HD_QUERY) == 0 &&
          guest.word(HD_CAPS) == (HD_CAP_RW | HD_CAP_TIME) &&
          guest.dword(HD_GENERATION) > guest.generation && vaeg_hostdrv_gui_detach(), "GUI_NEW_WRITABLE_GRANT");
    check(vaeg_hostdrv_gui_start(path.c_str(), 0), "GUI_ENABLE_BEFORE_LOAD");
    hostdrv_load_uninstalled(hostdrv_get_marks());
    check(guest.call(HD_QUERY) == 21 && vaeg_hostdrv_session_status() == VAEG_HOSTDRV_DISCONNECTED &&
          vaeg_hostdrv_gui_detach(), "GUI_STATE_LOAD_NEVER_REGRANTS");
    vaeg_hostdrv_gui_enable(0);
}

unsigned fd_count() {
    const auto limit = sysconf(_SC_OPEN_MAX);
    check(limit > 0, "FD_COUNT_LIMIT");
    unsigned count = 0;
    for (long fd = 0; fd < limit; ++fd) {
        count += fcntl(static_cast<int>(fd), F_GETFD) != -1;
    }
    return count;
}

void identity_fixture(const fs::path &root) {
    std::ofstream(root / "A.TXT") << "original";
    std::ofstream(root / "a.txt") << "alias";
    Exchange x;
    check(x.attach(root), "IDENTITY_ATTACH");
    check(x.call(HD_OPEN, "A~1.TXT", 0x40) == 0 && x.close(x.token()) == 0, "IDENTITY_ALIAS_ISSUED");
    check(x.call(HD_UNLINK, "A.TXT") == 0 && !fs::exists(root / "A.TXT"), "IDENTITY_DELETE_ORIGINAL");
    const auto intact = [&] { return contents(root / "a.txt") == "alias"; };
    check(x.call(HD_UNLINK, "A.TXT") == 2 && intact(), "IDENTITY_BASELINE_MISSING");
    for (int error : {EIO, EMFILE, ENFILE, ENOMEM}) {
        ledger_error = error;
        const auto before = unlinks;
        check(x.call(HD_UNLINK, "A.TXT") == (error == EIO ? 31 : 4) && !ledger_error &&
              unlinks == before && intact(), "IDENTITY_ERROR_PRESERVES_ALIAS");
        check(x.call(HD_UNLINK, "A.TXT") == 2 && intact(), "IDENTITY_LEDGER_UNCHANGED");
    }
}

void checked_parent_fixture(const fs::path &root) {
    check(fs::create_directory(root / "PARENT"), "CHECKED_PARENT_ROOT");
    std::ofstream(root / "REGULAR") << "file";
    Exchange x;
    check(x.attach(root), "CHECKED_PARENT_ATTACH");
    const auto mkdir = [&] { return x.call(HD_MKDIR, "PARENT\\NEW"); };
    const auto created = root / "PARENT" / "NEW";
    check(mkdir() == 0 && fs::is_directory(created), "CHECKED_PARENT_BASELINE");
    check(x.call(HD_RMDIR, "PARENT\\NEW") == 0, "CHECKED_PARENT_RESET");
    for (int error : {EMFILE, ENFILE, ENOMEM, EIO}) {
        checked_parent_error = error;
        check(mkdir() == (error == EIO ? 31 : 4) && !checked_parent_error && !fs::exists(created),
              "CHECKED_PARENT_BACKEND_ERROR");
    }
    check(x.call(HD_MKDIR, "MISSING\\NEW") == 3 && x.call(HD_MKDIR, "REGULAR\\NEW") == 3,
          "CHECKED_PARENT_INVALID_COMPONENT");
    check(mkdir() == 0 && fs::is_directory(created), "CHECKED_PARENT_RETRY");
}

void retirement_fixture(const fs::path &root) {
    check(fs::create_directory(root), "RETIREMENT_ROOT");
    Exchange x;
    check(x.attach(root), "RETIREMENT_ATTACH");
    // Fill all but one slot without holding thousands of pins at once.
    for (unsigned start = 0; start < 8191; start += 128) {
        for (unsigned i = start; i < std::min(start + 128, 8191u); ++i) {
            check(bool(std::ofstream(root / ("F" + std::to_string(i)))), "RETIREMENT_FILL");
        }
        check(x.batch("???????????") == 0 && fs::is_empty(root), "RETIREMENT_BATCH");
    }
    std::ofstream(root / "WRONG") << "regular";
    std::ofstream(root / "VALID") << "delete";
    check(x.call(HD_RMDIR, "WRONG") == 5 && contents(root / "WRONG") == "regular", "RETIREMENT_RMDIR_NO_EFFECT");
    check(x.call(HD_UNLINK, "VALID") == 0 && !fs::exists(root / "VALID"), "RETIREMENT_LAST_SLOT_REUSABLE");
    check(x.call(HD_UNLINK, "WRONG") == 4 && contents(root / "WRONG") == "regular", "RETIREMENT_CAPACITY_PROVEN");
}

int mount_fixture(const fs::path &root) {
    const auto dir = root / "MOUNT";
    check(fs::create_directory(dir), "REAL_MOUNT_DIRECTORY");
    const auto page = sysconf(_SC_PAGESIZE);
    check(page >= 4096 && page <= 65536, "REAL_MOUNT_PAGE_SIZE");
    const auto options = "size=" + std::to_string(16 * page);
    if (mount("tmpfs", dir.c_str(), "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, options.c_str()) != 0) {
        if (errno == EPERM || errno == ENODEV) {
            std::cout << "NOT RUN real cross-mount/full volume: tmpfs mount unavailable in test namespace\n";
            return 77;
        }
        check(false, "REAL_MOUNT");
    }
    struct Unmount {
        fs::path path;
        ~Unmount() { umount2(path.c_str(), MNT_DETACH); }
    } cleanup{dir};
    const std::string sentinel(15 * page, 's');
    std::ofstream fill(dir / "FILL", std::ios::binary);
    fill << sentinel;
    fill.close();
    struct statvfs fsinfo {};
    check(fill && statvfs(dir.c_str(), &fsinfo) == 0 && fsinfo.f_bavail == 1 && fsinfo.f_frsize == page,
          "ONE_FREE_BLOCK_FIXTURE");
    Exchange outer;
    check(outer.attach(root) && outer.action("MOUNT\\FILL", 0x12) == 3 && contents(dir / "FILL") == sentinel,
          "REAL_CROSS_MOUNT_REFUSAL");
    Exchange inner;
    check(inner.attach(dir) && inner.action("FULL.BIN", 0x10) == 0, "VOLUME_OPEN");
    const auto fd = inner.token();
    check(inner.write(fd, page - 2, "1234") == 0 && inner.word(HD_ACTUAL) == 2 &&
          inner.word(HD_HEADER) == 31 && fs::file_size(dir / "FULL.BIN") == page, "REAL_DISK_FULL_PARTIAL");
    check(inner.write(fd, page, "34") == 39 && fs::file_size(dir / "FULL.BIN") == page &&
          inner.call(HD_SPACE_RW) == 0 && !inner.dword(HD_HEADER + 8) && !inner.dword(HD_HEADER + 12) &&
          contents(dir / "FILL") == sentinel && inner.close(fd) == 31, "REAL_DISK_FULL_NO_PROGRESS_AND_SPACE");
    return 0;
}
}

// Inject a single syscall outcome, not a weakened production service policy.
extern "C" {
BOOL vaeg_sound_rate_valid(UINT) { std::abort(); }
BOOL vaeg_sound_buffer_valid(UINT) { std::abort(); }
BOOL pccore_cpu_multiple_valid(UINT) { std::abort(); }
BOOL sgp_speed_multiplier_valid(UINT) { std::abort(); }
int hostdrv_native_mode(void) { return native_mode; }
void hostdrv_bind_exclusive_transport(hostdrv_dispatch dispatch, void *context) {
    bound_dispatch = dispatch;
    bound_context = context;
}
ssize_t __real_pwrite(int, const void *, size_t, off_t);
ssize_t __wrap_pwrite(int fd, const void *data, size_t count, off_t offset) {
    ++writes;
    if (write_error) {
        errno = std::exchange(write_error, 0);
        return -1;
    }
    if (short_limit) {
        count = std::min(count, std::exchange(short_limit, std::size_t{}));
    }
    return __real_pwrite(fd, data, count, offset);
}
int __real_fsync(int);
int __wrap_fsync(int fd) {
    last_sync_fd = fd;
    ++syncs;
    if (sync_error) {
        errno = std::exchange(sync_error, 0);
        return -1;
    }
    return __real_fsync(fd);
}
int __real_futimens(int, const struct timespec[2]);
int __wrap_futimens(int fd, const struct timespec ts[2]) {
    ++times;
    if (time_error) {
        errno = std::exchange(time_error, 0);
        return -1;
    }
    return __real_futimens(fd, ts);
}
int __real_close(int);
int __wrap_close(int fd) {
    const auto result = __real_close(fd);
    if (close_error) {
        errno = std::exchange(close_error, 0);
        return -1;
    }
    return result;
}
int __real_unlinkat(int, const char *, int);
int __wrap_unlinkat(int fd, const char *leaf, int flags) {
    if (++unlinks == fail_unlink) {
        errno = EIO;
        return -1;
    }
    return __real_unlinkat(fd, leaf, flags);
}
int __real_fstat(int, struct stat *);
int __wrap_fstat(int fd, struct stat *st) {
    if (fd == ledger_fd && --ledger_stats == 0) {
        ledger_fd = -1;
        errno = std::exchange(ledger_error, 0);
        return -1;
    }
    if (fail_stat_fd >= 0 && fd == fail_stat_fd) {
        fail_stat_fd = -1;
        errno = EIO;
        return -1;
    }
    return __real_fstat(fd, st);
}
long __real_syscall(long, ...);
long __wrap_syscall(long nr, ...) {
    va_list args;
    va_start(args, nr);
    const int dir = va_arg(args, int);
    const auto *leaf = va_arg(args, const char *);
#if defined(SYS_openat2) && defined(RESOLVE_NO_XDEV)
    if (nr == SYS_openat2) {
        auto *how = va_arg(args, struct open_how *);
        const auto size = va_arg(args, size_t);
        va_end(args);
        if ((open_error == ENOSYS && !std::strcmp(leaf, ".")) ||
            (open_error == EXDEV && !std::strcmp(leaf, "MOUNT"))) {
            check((how->resolve & (RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV)) ==
                  (RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV), "STRICT_OPEN_FLAGS");
            errno = std::exchange(open_error, 0);
            return -1;
        }
        if (open_error && !std::strcmp(leaf, "OWNER") && !(how->flags & O_PATH)) {
            check(how->flags & O_NOATIME, "OPEN_REQUIRES_NOATIME");
            errno = std::exchange(open_error, 0);
            return -1;
        }
        if (checked_parent_error && !std::strcmp(leaf, "PARENT") && !(how->flags & O_PATH)) {
            check((how->flags & (O_DIRECTORY | O_NOATIME)) == (O_DIRECTORY | O_NOATIME),
                  "CHECKED_PARENT_OPEN_FLAGS");
            errno = std::exchange(checked_parent_error, 0);
            return -1;
        }
        const auto fd = __real_syscall(nr, dir, leaf, how, size);
        if (fd >= 0 && ledger_error && ledger_fd < 0 && (how->flags & O_PATH) && !std::strcmp(leaf, ".")) {
            ledger_fd = static_cast<int>(fd);
            // Resolve metadata, checked-parent comparison, cached ledger comparison.
            ledger_stats = 3;
        }
        if (fd >= 0 && delete_pin_opens && (how->flags & O_PATH) && !std::strcmp(leaf, "Y2.BIN") &&
            --delete_pin_opens == 0) {
            fail_stat_fd = static_cast<int>(fd);
        }
        return fd;
    }
#endif
#if defined(SYS_renameat2)
    if (nr == SYS_renameat2) {
        const int dest = va_arg(args, int);
        const auto *new_leaf = va_arg(args, const char *);
        const auto flags = va_arg(args, unsigned);
        va_end(args);
        ++renames;
        if (rename_error) {
            errno = std::exchange(rename_error, 0);
            return -1;
        }
        if (std::exchange(rename_race, false)) {
            const auto fd = openat(dest, new_leaf, O_WRONLY | O_CREAT | O_EXCL, 0600);
            check(fd >= 0 && ::write(fd, "race", 4) == 4 && close(fd) == 0, "RENAME_RACE_FIXTURE");
        }
        return __real_syscall(nr, dir, leaf, dest, new_leaf, flags);
    }
#endif
    va_end(args);
    std::abort();
}
}

int main(int argc, char **argv) {
    char pattern[] = "./hostdrv-rw-XXXXXX";
    check(mkdtemp(pattern) != nullptr, "SCRATCH");
    const Scratch scratch{pattern};
    const auto root = scratch.path / "root";
    check(fs::create_directory(root), "ROOT");
    if (argc == 2 && std::strcmp(argv[1], "--mount-fixture") == 0) {
        return mount_fixture(root);
    }
    if (argc == 2 && std::strcmp(argv[1], "--retirement-fixture") == 0) {
        retirement_fixture(scratch.path / "retirement");
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "--diagnostic-fixture") == 0) {
        diagnostic_fixture(scratch.path / "diagnostics");
        return 0;
    }
    const auto identity_root = scratch.path / "identity";
    check(fs::create_directory(identity_root), "IDENTITY_ROOT");
    identity_fixture(identity_root);
    const auto parent_root = scratch.path / "parent";
    check(fs::create_directory(parent_root), "PARENT_ROOT");
    checked_parent_fixture(parent_root);
    unlinks = syncs = 0;
    cli(root);
    gui_session(root);
    const auto outside = scratch.path / "outside";
    std::ofstream(outside) << "sentinel";
    Exchange x;
    check(x.service.bind_lifecycle(), "BIND");
    open_error = ENOSYS;
    check(!x.service.enable(root.string(), true) && x.call(HD_QUERY) == 21 && fs::is_empty(root), "STRICT_OPEN_REQUIRED");
    check(x.attach(root) && fs::is_empty(root) && !renames && !syncs, "OPT_IN_WITHOUT_PROBE");
    check(x.call(HD_SPACE) == 0 && x.dword(HD_HEADER + 8) == 0 && x.dword(HD_HEADER + 12) == 0,
          "LEGACY_SPACE_UNCHANGED");
    check(x.call(HD_SPACE_RW) == 0 && x.word(HD_OUTPUT) == 16 &&
          (x.dword(HD_HEADER + 8) || x.dword(HD_HEADER + 12)), "RW_SPACE_AVAILABLE");
    check(x.action("A.TXT", 1) == 2 && x.action("A.TXT", 2) == 2 && !fs::exists(root / "A.TXT"), "MISSING_ACTIONS");
    check(x.action("A.TXT", 0x10, 0x40) == 0 && x.packet[HD_HEADER] == 2, "EXCLUSIVE_READ_CREATE");
    auto fd = x.token();
    check(x.write(fd, 0, "x") == 12 && x.call(HD_SET_LENGTH, {}, 0, fd, 1) == 12 && x.close(fd) == 0 &&
          fs::file_size(root / "A.TXT") == 0, "CREATE_READ_TOKEN_NOT_WRITABLE");
    std::ofstream(root / "A.TXT") << "abcdef";
    check(x.action("A.TXT", 0x10) == 80 && x.action("A.TXT", 2, 0x40) == 5 && contents(root / "A.TXT") == "abcdef",
          "EXCLUSIVE_AND_READ_REPLACE_NO_EFFECT");
    check(x.action("A.TXT", 0x11, 0x42, 0xff) == 0 && x.packet[HD_HEADER] == 1 && x.dword(HD_SIZE) == 6,
          "OPEN_IGNORES_CREATE_ATTRS");
    fd = x.token();
    check(x.call(HD_OPEN, "A.TXT", 0x40) == 0, "DENY_NONE_READ");
    const auto reader = x.token();
    check(x.call(HD_OPEN, "A.TXT", 0x30) == 32 && x.call(HD_OPEN, "A.TXT", 0) == 32,
          "SYMMETRIC_AND_COMPAT_SHARING");
    check(x.call(HD_UNLINK, "A.TXT") == 5 && x.rename("A.TXT", "Z.TXT") == 32 &&
          x.call(HD_SET_ATTR, "A.TXT", 0, 0, 0, {}, 0x21) == 5, "OPEN_PATH_MUTATION_DENIED");
    check(x.lock(reader, 8, 2, 0x1234) == 0 && x.lock(fd, 9, 2, 0x5678) == 33 &&
          x.lock(reader, 8, 2, 0x5678, 1) == 33, "LOCK_OVERLAP_AND_PSP");
    check(x.write(fd, 11, "x") == 33 && x.call(HD_SET_LENGTH, {}, 0, fd, 10) == 33 &&
          contents(root / "A.TXT") == "abcdef", "LOCK_EXTENSION_GAP");
    check(x.call(HD_REAP_LOCKS, {}, 0, 0, 0, "\x34\x12") == 0 && x.call(HD_FSTAT, {}, 0, reader) == 0 &&
          x.write(fd, 2, "XY") == 0 && x.word(HD_ACTUAL) == 2 && contents(root / "A.TXT") == "abXYef",
          "REAP_DOES_NOT_CLOSE_AND_POSITIONED_WRITE");
    check(x.call(HD_SET_LENGTH, {}, 0, fd, 3) == 0 && x.dword(HD_SIZE) == 3 && contents(root / "A.TXT") == "abX" &&
          x.call(HD_SET_LENGTH, {}, 0, fd, 5) == 0 && contents(root / "A.TXT") == std::string("abX\0\0", 5),
          "ZERO_COUNT_SHRINK_AND_EXTEND");
    const auto before = writes;
    check(x.write(fd, 0, "z", true) == 0x100 + HD_BAD_PACKET && writes == before, "MALFORMED_NO_WRITE");
    --x.generation;
    if (x.generation == 0) x.generation = 100;
    check(x.write(fd, 0, "z") == 21 && writes == before, "STALE_NO_WRITE");
    x.generation = x.service.marks().generation;
    for (const int error : {ENOSPC, EDQUOT}) {
        write_error = error;
        check(x.write(fd, 5, "123") == 39 && fs::file_size(root / "A.TXT") == 5, "FULL_NO_PROGRESS");
    }
    short_limit = 2;
    const auto calls = writes;
    check(x.write(fd, 5, "123") == 0 && x.word(HD_ACTUAL) == 2 && x.word(HD_HEADER) == 31 &&
          x.dword(HD_SIZE) == 7 && writes == calls + 1 && fs::file_size(root / "A.TXT") == 7, "SHORT_NO_REPLAY");
    check(x.call(HD_FLUSH, {}, 0, fd) == 31 && x.call(HD_FLUSH, {}, 0, fd) == 0, "PARTIAL_FAULT_DEFERRED");
    check(x.write(fd, 5, "z") == 0 && x.action("D.TXT", 0x12) == 0, "SECOND_DIRTY_PREPARE");
    auto second = x.token();
    check(x.write(second, 0, "q") == 0, "SECOND_DIRTY");
    const auto sync_before = syncs;
    sync_error = EIO;
    check(x.call(HD_FLUSH) == 31 && syncs == sync_before + 2 && x.call(HD_FLUSH) == 0 && syncs == sync_before + 3,
          "FLUSH_SWEEP_CONTINUES_AND_RETRIES_DIRTY_ONLY");
    close_error = EIO;
    check(x.close(second) == 31 && x.close(second) == 6, "CLOSE_ERROR_CONSUMES_TOKEN");
    check(x.call(HD_OPEN, "D.TXT", 0x42) == 0, "DEFERRED_SWEEP_OPEN");
    second = x.token();
    for (const auto id : {fd, second}) {
        short_limit = 1;
        check(x.write(id, 0, "qq") == 0 && x.word(HD_ACTUAL) == 1 && x.word(HD_HEADER) == 31,
              "DEFERRED_SWEEP_SHORT_WRITE");
    }
    check(x.call(HD_FLUSH) == 31, "DEFERRED_SWEEP_REPORTS_ERROR");
    check(x.call(HD_FLUSH, {}, 0, fd) == 31 && x.call(HD_FLUSH, {}, 0, fd) == 0,
          "DEFERRED_SWEEP_PRESERVES_COMMIT_ERROR");
    check(x.close(second) == 31 && x.close(second) == 6, "DEFERRED_SWEEP_PRESERVES_CLOSE_ERROR");
    check(x.write(fd, 0, "k") == 0 && x.lock(fd, 0, 1, 0x5678) == 0,
          "ABORT_CLOSE_DIRTY_AND_LOCKED");
    const auto abort_syncs = syncs;
    check(x.close(fd) == 0 && syncs == abort_syncs + 1, "ABORT_CLOSE_SYNCS_DIRTY_FD");
    check(last_sync_fd >= 0 && fcntl(last_sync_fd, F_GETFD) == -1 && errno == EBADF,
          "ABORT_CLOSE_RELEASES_FD");
    check(x.close(fd) == 6 && x.lock(reader, 0, 1, 0x1234) == 0 && contents(root / "A.TXT").front() == 'k',
          "ABORT_CLOSE_RELEASES_TOKEN_AND_ALL_TOKEN_LOCKS");
    check(x.close(reader) == 0, "CLOSE_DATA");
    check(x.action("A.TXT", 0x12, 0x42, 1) == 0 && x.packet[HD_HEADER] == 3 && x.dword(HD_SIZE) == 0 &&
          x.word(HD_ATTR) == 0x21, "REPLACE_READONLY");
    fd = x.token();
    check(x.write(fd, 0, "a") == 0 && x.close(fd) == 0 && x.action("A.TXT", 0x12) == 5 &&
          contents(root / "A.TXT") == "a", "CREATOR_CAN_WRITE_RO_HANDLE_ONLY");
    check(x.call(HD_SET_ATTR, "A.TXT", 0, 0, 0, {}, 0x22) == 5 &&
          x.call(HD_SET_ATTR, "A.TXT", 0, 0, 0, {}, 0x20) == 0 && x.call(HD_STAT, "A.TXT") == 0 &&
          x.word(HD_ATTR) == 0x20, "ATTR_LIMITS_AND_READBACK");

    check(x.call(HD_MKDIR, "DIR") == 0 && x.call(HD_MKDIR, "dir") == 5 && x.call(HD_RMDIR, "..") == 5,
          "MKDIR_COLLISION_ROOT_DENIED");
    check(x.rename("A.TXT", "DIR\\A.TXT") == 0 && x.call(HD_RMDIR, "DIR") == 5 &&
          x.rename("DIR", "DIR2") == 5 && x.rename("DIR\\A.TXT", "A.TXT") == 0 && x.call(HD_RMDIR, "DIR") == 0,
          "CROSS_DIRECTORY_RENAME_AND_RMDIR");
    check(x.rename("A.TXT", "a.txt") == 0 && fs::exists(root / "a.txt") && !fs::exists(root / "A.TXT") &&
          x.rename("A.TXT", "A.TXT") == 0 && fs::exists(root / "a.txt"), "CASE_ONLY_AND_FOLDED_NOOP");
    check(x.rename("A.TXT", "D.TXT") == 5 && contents(root / "D.TXT") == "q", "RENAME_VISIBLE_COLLISION");
    rename_race = true;
    check(x.rename("A.TXT", "RACE.TXT") == 5 && contents(root / "RACE.TXT") == "race" &&
          contents(root / "a.txt") == "a", "ATOMIC_NOREPLACE");
    for (const int error : {ENOSYS, EINVAL}) {
        rename_error = error;
        check(x.rename("A.TXT", "B.TXT") == 5 && !fs::exists(root / "B.TXT") && fs::exists(root / "a.txt"),
              "NO_RENAME_FALLBACK");
    }
    const auto rename_before = renames;
    check(x.rename("MISSING\\A?.TXT", "B.TXT") == 5 && x.rename("MISSING\\A.TXT", "B*.TXT") == 5 &&
          renames == rename_before, "WILDCARD_RENAME_REJECTS_BOTH_BEFORE_LOOKUP");
    std::array<std::uint32_t, 64> live {};
    for (auto &id : live) {
        check(x.call(HD_OPEN, "A.TXT", 0x40) == 0, "HANDLE_CAP_FIXTURE");
        id = x.token();
    }
    check(x.action("FRESH.TXT", 0x12) == 4 && !fs::exists(root / "FRESH.TXT") &&
          x.action("A.TXT", 0x12) == 4 && contents(root / "a.txt") == "a", "HANDLE_CAP_BEFORE_MUTATION");
    for (const auto id : live) {
        check(x.close(id) == 0, "HANDLE_CAP_DRAIN");
    }
    check(x.call(HD_UNLINK, "A.TXT") == 0 && x.action("A.TXT", 0x10) == 0 && x.close(x.token()) == 0,
          "GUEST_DELETE_FREES_NAME");
    std::ofstream(root / "a.txt") << "collider";
    check(x.call(HD_STAT, "A~1.TXT") == 0 && x.call(HD_UNLINK, "A.TXT") == 0 && x.call(HD_STAT, "A.TXT") == 2 &&
          x.call(HD_STAT, "A~1.TXT") == 0 && x.action("A.TXT", 0x10) == 80 && x.action("A.TXT", 0x12) == 5 &&
          x.rename("D.TXT", "A.TXT") == 5 && contents(root / "a.txt") == "collider", "FREED_COLLISION_NO_REBIND");
    fs::rename(root / "D.TXT", scratch.path / "old");
    std::ofstream(root / "D.TXT") << "replacement";
    check(x.action("D.TXT", 0x12) == 5 && contents(root / "D.TXT") == "replacement", "HOST_REPLACEMENT_TOMBSTONES");
    check(x.call(HD_UNLINK, "A~1.TXT") == 0 && x.action("A.TXT", 0x10) == 0 && x.close(x.token()) == 0,
          "FREED_KEY_EXPLICIT_RECLAIM");

    std::ofstream(root / ".hide") << "hidden";
    check(x.call(HD_FIND_FIRST, {}, 2, 0, 0, "HIDE???????") == 0, "HIDDEN_ALIAS_FIND");
    const std::string hidden(reinterpret_cast<char *>(x.packet.data() + HD_HEADER), 8);
    const auto hidden_leaf = hidden.substr(0, hidden.find(' '));
    check(x.call(HD_UNLINK, hidden_leaf) == 2 && fs::exists(root / ".hide") &&
          x.call(HD_UNLINK, hidden_leaf, 0, 0, 0, {}, 2) == 0, "LITERAL_SATTRIB");
    const std::string jp = "\x83\x5c.TXT";
    check(x.action(jp, 0x10) == 0 && x.close(x.token()) == 0 && fs::exists(root / "ソ.TXT"), "DBCS_TRAIL_SEPARATOR");
    std::ofstream(root / "P1.TXT") << "open";
    std::ofstream(root / "P2.TXT") << "readonly";
    std::ofstream(root / "P3.TXT") << "eligible";
    fs::permissions(root / "P2.TXT", fs::perms::owner_read);
    check(x.call(HD_OPEN, "P1.TXT") == 0, "BATCH_OPEN_SETUP");
    fd = x.token();
    check(x.call(HD_FIND_FIRST, {}, 0, 0, 0, "P?      TXT") == 0, "SNAPSHOT_SETUP");
    const auto snapshot = x.token();
    check(x.batch("Q?      TXT") == 2 && x.batch("P?      TXT") == 0 && !fs::exists(root / "P3.TXT") &&
          fs::exists(root / "P1.TXT") && fs::exists(root / "P2.TXT") && x.batch("P?      TXT") == 5 &&
          x.call(HD_FIND_NEXT, {}, 0, snapshot, 2) == 0 && x.packet[HD_HEADER + 1] == '3' &&
          x.action("P3.TXT", 0x10) == 0 && x.close(x.token()) == 0 && x.close(fd) == 0, "WILDCARD_BATCH_AND_SNAPSHOT");
    check(x.call(HD_UNLINK, "P2.TXT") == 5 && x.rename("P2.TXT", "RO.TXT") == 0 &&
          fs::status(root / "RO.TXT").permissions() == fs::perms::owner_read &&
          contents(root / "RO.TXT") == "readonly" && !fs::exists(root / "P2.TXT") &&
          x.action("P2.TXT", 0x10) == 0 && x.close(x.token()) == 0 && x.call(HD_UNLINK, "P2.TXT") == 0,
          "READONLY_RENAME_PRESERVES_MODE_AND_FREES_NAME");
    check(x.batch("??      TXT") == 0 && !fs::exists(root / "ソ.TXT"), "WILDCARD_DBCS_PAIR");
    check(x.call(HD_MKDIR, "BATCH") == 0, "BATCH_ALL_DIRECTORY");
    std::ofstream(root / "BATCH" / "NOEXT") << "no extension";
    std::ofstream(root / "BATCH" / "long file name.txt") << "alias";
    check(mkfifo((root / "BATCH" / "PIPE").c_str(), 0600) == 0, "BATCH_FIFO");
    check(x.call(HD_UNLINK, "BATCH", 1, 0, 0, "???????????") == 0 &&
          !fs::exists(root / "BATCH" / "NOEXT") && !fs::exists(root / "BATCH" / "long file name.txt") &&
          fs::is_fifo(root / "BATCH" / "PIPE") && x.call(HD_UNLINK, "BATCH", 1, 0, 0, "???????????") == 2,
          "WILDCARD_ALL_ALIASES_PADDED_AND_NONREGULAR");
    std::ofstream(root / "X1.BIN") << "first";
    std::ofstream(root / "X2.BIN") << "second";
    fail_unlink = unlinks + 2;
    check(x.batch("X?      BIN") == 31 && !fs::exists(root / "X1.BIN") && fs::exists(root / "X2.BIN") &&
          x.service.guarded(), "DEFINITE_BATCH_ERROR_AFTER_PROGRESS");

    std::ofstream(root / "Y1.BIN") << "first";
    std::ofstream(root / "Y2.BIN") << "second";
    check(x.call(HD_STAT, "Y2.BIN") == 0, "DELETE_REAUTH_FIXTURE");
    delete_pin_opens = 2; // skip the scan; fault the fresh pin at deletion
    check(x.batch("Y?      BIN") == 31 && !delete_pin_opens && fail_stat_fd == -1 &&
          !fs::exists(root / "Y1.BIN") && contents(root / "Y2.BIN") == "second" && x.service.guarded(),
          "DELETE_REAUTH_FSTAT_EIO_AFTER_PROGRESS");
    check(x.call(HD_UNLINK, "Y2.BIN") == 0 && !fs::exists(root / "Y2.BIN"), "DELETE_REAUTH_VALID_RETRY");

    fs::create_symlink(fs::absolute(outside), root / "SYM");
    fs::create_directory_symlink(fs::absolute(scratch.path), root / "JUMP");
    fs::create_hard_link(outside, root / "HARD");
    check(mkfifo((root / "PIPE").c_str(), 0600) == 0, "FIFO_SETUP");
    check(x.call(HD_UNLINK, "ABSENT") == 2, "LITERAL_UNLINK_ABSENT");
    for (const auto *name : {"SYM", "HARD", "PIPE"}) {
        check(x.action(name, 0x10) == 80 && x.action(name, 0x12) == 5 && x.call(HD_UNLINK, name) == 5 &&
              x.rename(name, "NEW") == 5 && fs::exists(fs::symlink_status(root / name)) && !fs::exists(root / "NEW"),
              "INELIGIBLE_LEAF_NO_EFFECT");
    }
    check(x.action("JUMP\\OUTSIDE", 0x12) == 3 && x.action("..\\OUTSIDE", 0x12) == 5 &&
          x.action("NUL", 0x12) == 5 && contents(outside) == "sentinel", "CONTAINMENT_SENTINEL");
    check(fs::create_directory(root / "MOUNT"), "CROSS_MOUNT_SETUP");
    // No mount privilege needed for the policy branch; kernel EXDEV is injected for this leaf.
    open_error = EXDEV;
    check(x.action("MOUNT\\OUTSIDE", 0x12) == 3 && !fs::exists(root / "MOUNT" / "OUTSIDE"), "CROSS_MOUNT_REFUSAL");
    check(fs::create_directory(root / "CROWDED"), "BOUNDED_SCAN_DIRECTORY");
    for (unsigned i = 0; i <= 4096; ++i) {
        check(bool(std::ofstream(root / "CROWDED" / std::to_string(i))), "BOUNDED_SCAN_ENTRY");
    }
    check(x.action("CROWDED\\NEW", 0x10) == 31 && !fs::exists(root / "CROWDED" / "NEW"),
          "INCOMPLETE_SCAN_REFUSES_MUTATION");

    // Explicit POSIX TZ rules keep these tests independent of the system tzdata.
    check(setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1) == 0, "TIME_ZONE_SETUP");
    tzset();
    check(x.call(HD_OPEN, "X2.BIN", 0x42) == 0, "TIME_OPEN");
    const auto timed = x.token();
    const auto set_time = [&](unsigned year, unsigned month, unsigned day, unsigned hour,
                              unsigned minute, unsigned seconds) {
        const auto date = ((year - 1980) << 9) | (month << 5) | day;
        const auto clock = (hour << 11) | (minute << 5) | (seconds / 2);
        return x.call(HD_SET_TIME, {}, 0, timed, (date << 16) | clock);
    };
    struct stat old_stamp {}, stamp {};
    check(stat((root / "X2.BIN").c_str(), &old_stamp) == 0, "TIME_STAT_BASELINE");
    check(set_time(2000, 7, 1, 1, 2, 4) == 0 && stat((root / "X2.BIN").c_str(), &stamp) == 0 &&
          stamp.st_mtim.tv_sec == 962427724 && stamp.st_mtim.tv_nsec == 0 &&
          stamp.st_atim.tv_sec == old_stamp.st_atim.tv_sec && stamp.st_atim.tv_nsec == old_stamp.st_atim.tv_nsec,
          "TIME_SUMMER_LOCAL_AND_ATIME");
    const auto time_calls = times;
    check(set_time(2000, 7, 1, 1, 2, 4) == 0 && times == time_calls + 1, "TIME_SAME_VALUE_IS_EXPLICIT");
    const auto synced = syncs;
    sync_error = EIO;
    check(x.call(HD_FLUSH, {}, 0, timed) == 31 && x.call(HD_FLUSH, {}, 0, timed) == 0 &&
          syncs == synced + 2 && times == time_calls + 1, "TIME_DIRTY_SYNC_RETRIES_WITHOUT_REPLAY");
    int capture[2];
    check(pipe(capture) == 0, "TIME_LOG_PIPE");
    const int saved_stderr = dup(STDERR_FILENO);
    check(saved_stderr >= 0 && dup2(capture[1], STDERR_FILENO) >= 0 && close(capture[1]) == 0,
          "TIME_LOG_CAPTURE");
    const auto mtime_is = [&](std::time_t expected) {
        return stat((root / "X2.BIN").c_str(), &stamp) == 0 &&
               stamp.st_mtim.tv_sec == expected && stamp.st_mtim.tv_nsec == 0;
    };
    fs::create_hard_link(root / "X2.BIN", scratch.path / "time-link");
    check(set_time(2000, 7, 1, 1, 2, 6) == 0 && times == time_calls + 1 && mtime_is(962427724) &&
          x.call(HD_FLUSH, {}, 0, timed) == 0 && syncs == synced + 2,
          "TIME_LIVE_HARDLINK_SKIPPED");
    check(fs::remove(scratch.path / "time-link"), "TIME_UNLINK_FIXTURE");
    check(set_time(2024, 3, 10, 2, 30, 0) == 0 && times == time_calls + 1 && mtime_is(962427724),
          "TIME_DST_GAP_NO_EFFECT");
    check(set_time(2100, 2, 29, 0, 0, 0) == 0 && times == time_calls + 1 && mtime_is(962427724),
          "TIME_INVALID_DATE_NO_EFFECT");
    check(set_time(2000, 7, 1, 1, 2, 60) == 0 && times == time_calls + 1 && mtime_is(962427724),
          "TIME_INVALID_SECONDS_NO_EFFECT");
    check(x.call(HD_SET_TIME, {}, 0, timed, 0) == 0 && times == time_calls + 1 && mtime_is(962427724),
          "TIME_ZERO_DATE_NO_EFFECT");
    time_error = EPERM;
    check(set_time(2000, 7, 1, 1, 2, 6) == 0 && !time_error && times == time_calls + 2 && mtime_is(962427724),
          "TIME_EPERM_NO_EFFECT");
    check(set_time(2024, 11, 3, 1, 30, 0) == 0 && times == time_calls + 3 && mtime_is(1730611800),
          "TIME_DST_FOLD_EARLIER");
    check(set_time(1980, 1, 1, 0, 0, 0) == 0 && stat((root / "X2.BIN").c_str(), &stamp) == 0 &&
          stamp.st_mtim.tv_sec == 315550800, "TIME_DOS_MINIMUM");
    if (sizeof(std::time_t) > 4) {
        check(set_time(2107, 12, 31, 23, 59, 58) == 0 && stat((root / "X2.BIN").c_str(), &stamp) == 0 &&
              stamp.st_mtim.tv_sec == INT64_C(4354837198), "TIME_DOS_MAXIMUM");
    } else {
        check(set_time(2107, 12, 31, 23, 59, 58) == 0 && mtime_is(315550800),
              "TIME_UNREPRESENTABLE_MAXIMUM_NO_EFFECT");
    }
    check(x.close(timed) == 0 && x.close(timed) == 6, "TIME_FINAL_SYNC_AND_TOKEN_CONSUMPTION");
    check(x.call(HD_OPEN, "X2.BIN", 0x40) == 0, "TIME_READ_ACCESS_OPEN");
    const auto read_token = x.token();
    const auto before_touch = times;
    const auto before_touch_sync = syncs;
    check(x.call(HD_SET_TIME, {}, 0, read_token, 0x28e10841) == 0 && times == before_touch + 1 &&
          mtime_is(962427722) && x.close(read_token) == 0 && syncs == before_touch_sync + 1,
          "TIME_READ_ACCESS_TOUCH_AND_SYNC");
    check(dup2(saved_stderr, STDERR_FILENO) >= 0 && close(saved_stderr) == 0, "TIME_LOG_RESTORE");
    std::string time_log;
    char log_buf[128];
    for (ssize_t n; (n = read(capture[0], log_buf, sizeof(log_buf))) > 0;) {
        time_log.append(log_buf, n);
    }
    check(close(capture[0]) == 0 && time_log == "HOSTDRV: could not apply an explicit DOS timestamp\n",
          "TIME_LOG_ONCE_WITHOUT_FILENAME");

    auto backend = hostdrv::LinuxRoot::select(root.string(), true);
    check(backend.has_value(), "TIME_BACKEND_SETUP");
    auto base = backend->resolve("");
    auto dir = backend->checked_parent("", *base);
    auto pin = backend->resolve("X2.BIN");
    check(dir && pin, "TIME_BACKEND_PINS");
    unsigned file_error;
    auto file = backend->checked_file(*dir, "X2.BIN", *pin, 0, file_error);
    struct stat before_time {}, after_time {};
    check(file && file->metadata(before_time) && hostdrv::LinuxRoot::set_mtime(*file, 946684802) == 0 &&
          file->metadata(after_time) && after_time.st_mtim.tv_sec == 946684802 &&
          after_time.st_atim.tv_sec == before_time.st_atim.tv_sec && after_time.st_atim.tv_nsec == before_time.st_atim.tv_nsec,
          "NATIVE_MTIME_PRESERVES_ATIME");
    time_error = EPERM;
    check(hostdrv::LinuxRoot::set_mtime(*file, 946684804) == 5 && file->metadata(after_time) &&
          after_time.st_mtim.tv_sec == 946684802, "NATIVE_TIME_EPERM");
    std::ofstream(root / "OWNER") << "non-owner";
    check(x.call(HD_OPEN, "OWNER", 0x42) == 0 && x.close(x.token()) == 0, "OWNER_OPEN_BASELINE");
    for (const auto error : {EMFILE, ENFILE, ENOMEM}) {
        open_error = error;
        check(x.call(HD_OPEN, "OWNER", 0x42) == 4 && !open_error, "OPEN_RESOURCE_EXHAUSTION");
    }
    open_error = EIO;
    check(x.call(HD_OPEN, "OWNER", 0x42) == 31 && !open_error, "OPEN_BACKEND_EIO");
    open_error = EPERM;
    check(x.call(HD_OPEN, "OWNER", 0x42) == 5 && !open_error, "NOATIME_EPERM_NO_FALLBACK");
    const auto owner = geteuid() == 0 ? 65534 : 0;
    if (chown((root / "OWNER").c_str(), owner, -1) == 0 && geteuid() != 0) {
        check(x.call(HD_OPEN, "OWNER", 0x42) == 5, "NONOWNER_NOATIME_REFUSAL");
    } else {
        std::cout << "NOT RUN real non-owner OPEN: fixture cannot assign distinct ownership without privilege\n";
    }

    check(x.call(HD_OPEN, "X2.BIN", 0x42) == 0 && x.write(x.token(), 0, "z") == 0, "DIRTY_REVOKE_SETUP");
    sync_error = EIO;
    check(x.batch("X?      BIN") == 5, "OPEN_BATCH_SKIPPED");
    check(x.call(HD_MKDIR, "ONDISK") == 0x100 + HD_UNCERTAIN && fs::exists(root / "ONDISK") &&
          x.service.guarded() && x.call(HD_QUERY) == 21 && x.call(HD_REVOKE_RW) == 21 && !x.service.load_uninstalled({}),
          "POST_EFFECT_FAILURE_REVOKES_WITHOUT_ROLLBACK");
    check(x.call(HD_UNREGISTER) == 0 && x.attach(root), "AFTER_MKDIR_REVOKE_SETUP");
    std::ofstream(root / "AA.DEL") << "ambiguous";
    std::ofstream(root / "BB.DEL") << "untouched";
    sync_error = EIO;
    check(x.batch("????????DEL") == 0x100 + HD_UNCERTAIN && !fs::exists(root / "AA.DEL") &&
          contents(root / "BB.DEL") == "untouched" && x.service.guarded() && x.call(HD_QUERY) == 21,
          "BATCH_AMBIGUITY_STOPS_NO_ROLLBACK");
    check(x.call(HD_UNREGISTER) == 0 && x.attach(root) && x.call(HD_REVOKE_RW) == 0 && x.service.guarded() &&
          x.call(HD_QUERY) == 21, "EXPLICIT_REVOCATION");
    check(x.call(HD_UNREGISTER) == 0, "RESET_SETUP_UNREGISTER");
    const auto baseline = fd_count();
    for (const int discarded : {1, 0}) {
        check(x.attach(root) && x.call(HD_OPEN, "X2.BIN", 0x42) == 0, "RESET_LIVE_OPEN");
        const auto live_token = x.token();
        check(x.lock(live_token, 8, 2, 0x1234) == 0 && fd_count() > baseline, "RESET_LIVE_LOCK_AND_FD");
        short_limit = 1;
        check(x.write(live_token, 0, "zz") == 0 && x.word(HD_ACTUAL) == 1 && x.word(HD_HEADER) == 31,
              "RESET_LIVE_DIRTY_AND_DEFERRED");
        const auto before_reset = syncs;
        hostdrv_reset(discarded);
        check(fd_count() == baseline && syncs == before_reset, "RESET_RELEASES_FDS_WITHOUT_IMPLICIT_COMMIT");
        check(x.call(HD_QUERY) == 21, "RESET_NO_WRITE_GRANT");
        if (discarded) {
            check(!hostdrv_state_guarded(), "RESET_DISCARDS_GUARD");
        } else {
            check(hostdrv_state_guarded() && x.write(live_token, 0, "bad") == 21 &&
                  !x.service.enable(root.string(), true) && !x.service.load_uninstalled({}),
                  "RETAINING_RESET_GUARDS_SAVE_LOAD_AND_REFUSES_IO");
            const auto marks = hostdrv_get_marks();
            hostdrv_load_uninstalled({marks.generation + 1, 0});
            check(hostdrv_get_marks().generation == marks.generation && x.call(HD_UNREGISTER) == 0,
                  "RETAINING_RESET_IGNORES_LOAD");
        }
        // A fresh explicit grant reuses the token number, so stale locks and
        // per-token errors would affect this handle if reset left them behind.
        check(x.attach(root) && x.call(HD_OPEN, "X2.BIN", 0x42) == 0 && x.token() == live_token &&
              x.lock(live_token, 8, 2, 0x1234) == 0, "RESET_CLEARS_LOCKS");
        check(x.call(HD_FLUSH, {}, 0, live_token) == 0 && x.close(live_token) == 0 && syncs == before_reset,
              "RESET_CLEARS_DIRTY_AND_DEFERRED");
        hostdrv_reset(1);
    }
    check(x.service.enable(root.string(), true), "PENDING_LOAD_SETUP");
    hostdrv_load_uninstalled({});
    check(x.call(HD_QUERY) == 21 && hostdrv_bind_lifecycle(nullptr, nullptr), "LOAD_REVOKES_PENDING_WRITE_GRANT");
}
