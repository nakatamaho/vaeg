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
#include "hostdrv_linux.h"
#include "io/hostdrv_wire.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <linux/fs.h>
#include <linux/magic.h>
#include <memory>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

#if __has_include(<linux/openat2.h>)
#include <linux/openat2.h>
#endif

namespace hostdrv {
namespace {

int anchored_open(int base, const char *path, unsigned flags, bool local, bool no_links, unsigned mode = 0) {
#if defined(SYS_openat2) && defined(RESOLVE_NO_XDEV)
    struct open_how how {};
    how.flags = flags;
    how.mode = mode;
    how.resolve = RESOLVE_NO_MAGICLINKS;
    if (local) {
        how.resolve |= RESOLVE_BENEATH | RESOLVE_NO_XDEV;
    }
    if (no_links) {
        how.resolve |= RESOLVE_NO_SYMLINKS;
    }
    return static_cast<int>(syscall(SYS_openat2, base, path, &how, sizeof(how)));
#else
    (void)base;
    (void)path;
    (void)flags;
    (void)local;
    (void)no_links;
    (void)mode;
    errno = ENOSYS;
    return -1;
#endif
}

bool valid_relative(std::string_view path) {
    if (path.find('\0') != path.npos || (!path.empty() && path.back() == '/')) {
        return false;
    }
    while (!path.empty()) {
        const auto sep = path.find('/');
        const auto name = path.substr(0, sep);
        if (name.empty() || name == "." || name == "..") {
            return false;
        }
        if (sep == path.npos) {
            break;
        }
        path.remove_prefix(sep + 1);
    }
    return true;
}

bool supported_filesystem(int fd) {
    struct statfs fs {};
    if (fstatfs(fd, &fs) != 0) {
        hostdrv_diag_hint("errno_root_fs", errno);
        return false;
    }
    // Positive allowlist: no remote, stacked, userspace or unknown providers.
    const bool supported = fs.f_type == EXT4_SUPER_MAGIC || fs.f_type == XFS_SUPER_MAGIC || fs.f_type == TMPFS_MAGIC;
    if (!supported) hostdrv_diag_hint("policy_root_fs", 0);
    return supported;
}

int identity_error(int reason) {
    return reason == EMFILE || reason == ENFILE || reason == ENOMEM ? reason : EIO;
}

bool same_object(const struct stat &a, const struct stat &b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && (a.st_mode & S_IFMT) == (b.st_mode & S_IFMT);
}

} // namespace

LinuxRoot::Handle::~Handle() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

LinuxRoot::Handle::Handle(Handle &&other) noexcept : fd_(std::exchange(other.fd_, -1)) {}

LinuxRoot::Handle &LinuxRoot::Handle::operator=(Handle &&other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) {
            close(fd_);
        }
        fd_ = std::exchange(other.fd_, -1);
    }
    return *this;
}

bool LinuxRoot::Handle::close_checked() noexcept {
    // Linux releases the descriptor even on close errors; do not retry.
    return close(std::exchange(fd_, -1)) == 0;
}

bool LinuxRoot::Handle::metadata(struct stat &st) const {
    if (fstat(fd_, &st) == 0) return true;
    hostdrv_diag_hint("errno_stat", errno);
    return false;
}

bool LinuxRoot::Handle::metadata(HostMetadata &info, bool writable) const {
    struct stat st {};
    if (!metadata(st)) {
        return false;
    }
    const bool directory = S_ISDIR(st.st_mode);
    if (!directory && (!S_ISREG(st.st_mode) || st.st_size < 0 ||
                       (writable && (st.st_nlink != 1 || st.st_size > 0x7fffffff)))) {
        if (writable) {
            errno = EPERM;
        }
        return false;
    }
    const auto stamp = [](const auto &t) {
        return std::uint64_t(t.tv_sec) * 1000000000u + t.tv_nsec;
    };
    const unsigned attr = directory ? 0x10 : (writable && !(st.st_mode & S_IWUSR) ? 0x21 : 0x20);
    info = {st.st_dev, st.st_ino, std::uint64_t(st.st_size), stamp(st.st_mtim), stamp(st.st_ctim),
            st.st_mtim.tv_sec, directory, attr};
    return true;
}

Identity LinuxRoot::Handle::same_object(const Handle &other) const {
    struct stat a {}, b {};
    if (!metadata(a) || !other.metadata(b)) {
        return {Identity::error, identity_error(errno)};
    }
    return {hostdrv::same_object(a, b) ? Identity::same : Identity::different};
}

LinuxRoot::LinuxRoot(Handle root, Handle proc_fds, dev_t device)
    : root_(std::move(root)), proc_fds_(std::move(proc_fds)), device_(device) {}

std::optional<LinuxRoot> LinuxRoot::select(const std::string &path, bool writable) {
    if (path.empty() || path.find('\0') != path.npos) {
        return std::nullopt;
    }
    constexpr unsigned dir_flags = O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    Handle root(anchored_open(AT_FDCWD, path.c_str(), dir_flags, false, true));
    if (root.fd_ < 0) {
        hostdrv_diag_hint("errno_root_open", errno);
        return std::nullopt;
    }
    struct stat identity {};
    if (!root.metadata(identity)) {
        hostdrv_diag_hint("errno_root_stat", errno);
        return std::nullopt;
    }
    if (!supported_filesystem(root.fd_)) {
        return std::nullopt;
    }

    if (writable) {
#if defined(SYS_renameat2) && defined(RENAME_NOREPLACE)
        LinuxRoot result(std::move(root), Handle(-1), identity.st_dev);
        result.writable_ = true;
        const auto pin = result.resolve("");
        struct statvfs volume {};
        if (fstatvfs(result.root_.fd_, &volume) == 0 && (volume.f_flag & ST_RDONLY)) {
            hostdrv_diag_hint("policy_read_only_volume", 0);
            return std::nullopt;
        }
        if (pin && result.checked_parent("", *pin)) {
            return result;
        }
#endif
        return std::nullopt;
    }

    // Anchor in procfs before following its kernel-generated 'self' symlink.
    // NO_XDEV prevents substituted mounts on self/fd or its ancestors.
    Handle proc(anchored_open(AT_FDCWD, "/proc", dir_flags, false, true));
    struct statfs fs {};
    if (proc.fd_ < 0 || fstatfs(proc.fd_, &fs) != 0) {
        hostdrv_diag_hint("errno_procfs", errno);
        return std::nullopt;
    }
    if (fs.f_type != PROC_SUPER_MAGIC) {
        hostdrv_diag_hint("policy_procfs_required", 0);
        return std::nullopt;
    }
    Handle refs(anchored_open(proc.fd_, "self/fd", dir_flags, true, false));
    if (refs.fd_ < 0) {
        hostdrv_diag_hint("errno_procfs_fds", errno);
        return std::nullopt;
    }
    LinuxRoot result(std::move(root), std::move(refs), identity.st_dev);
    const auto check = result.resolve("");
    if (!check || !result.upgrade(*check, true)) {
        return std::nullopt;
    }
    return result;
}

std::optional<LinuxRoot::Handle> LinuxRoot::resolve(std::string_view raw_path, int *error) const {
    const auto reject = [error](int reason) -> std::optional<Handle> {
        hostdrv_diag_hint("errno_lookup", reason);
        if (error) {
            *error = reason;
        }
        return std::nullopt;
    };
    if (!valid_relative(raw_path)) {
        return reject(EINVAL);
    }
    const std::string path(raw_path.empty() ? "." : raw_path);
    Handle pin(anchored_open(root_.fd_, path.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC, true, true));
    if (pin.fd_ < 0) {
        return reject(errno);
    }
    struct stat info {};
    if (!pin.metadata(info)) {
        return reject(errno);
    }
    if (info.st_dev != device_ ||
        !(S_ISDIR(info.st_mode) || (S_ISREG(info.st_mode) && info.st_nlink == 1 &&
                                   info.st_size >= 0 && info.st_size <= 0x7fffffff))) {
        if (error) *error = EPERM;
        hostdrv_diag_hint("policy_ineligible_object", 0);
        return std::nullopt;
    }
    if (error) {
        *error = 0;
    }
    return pin;
}

std::optional<LinuxRoot::Handle> LinuxRoot::upgrade(const Handle &pin, bool directory, int *error) const {
    const auto eligible = [directory](const struct stat &st) {
        return directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode) && st.st_nlink == 1 &&
                                                     st.st_size >= 0 && st.st_size <= 0x7fffffff;
    };
    struct stat before {}, after {};
    if (!pin.metadata(before)) {
        hostdrv_diag_hint("errno_before_reopen_stat", errno);
        if (error) *error = identity_error(errno);
        return std::nullopt;
    }
    if (before.st_dev != device_ || !eligible(before)) {
        return std::nullopt;
    }
    const auto number = std::to_string(pin.fd_);
    // The procfs fd magic link refers to the still-open object, not its
    // former path. O_NOATIME is mandatory, including for directory reads.
    Handle data(openat(proc_fds_.fd_, number.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOATIME |
                                                        (directory ? O_DIRECTORY : 0)));
    if (data.fd_ < 0) {
        hostdrv_diag_hint("errno_no_atime_open", errno);
        return std::nullopt;
    }
    if (!data.metadata(after)) {
        hostdrv_diag_hint("errno_after_reopen_stat", errno);
        if (error) *error = identity_error(errno);
        return std::nullopt;
    }
    if (!same_object(before, after) || !eligible(after)) {
        return std::nullopt;
    }
    return data;
}

std::optional<LinuxRoot::Handle> LinuxRoot::resolve_entry(std::string_view raw_path, const Handle &parent,
                                                         int *error) const {
    if (raw_path.empty() || !valid_relative(raw_path)) {
        if (error) {
            *error = EINVAL;
        }
        return std::nullopt;
    }
    const auto separator = raw_path.rfind('/');
    const auto parent_path = separator == raw_path.npos ? std::string_view{} : raw_path.substr(0, separator);
    const auto parent_error = [&] {
        int reason;
        const auto current = resolve(parent_path, &reason);
        if (!current) {
            // An ineligible parent is not an ineligible leaf to skip in a scan.
            return reason == EPERM || reason == EXDEV || reason == ELOOP ? EAGAIN : reason;
        }
        const auto match = current->same_object(parent);
        return match.match == Identity::error ? match.reason : match.match == Identity::same ? 0 : EAGAIN;
    };
    if (const int reason = parent_error()) {
        if (error) {
            *error = reason;
        }
        return std::nullopt;
    }
    auto pin = resolve(raw_path, error);
    if (const int reason = parent_error()) {
        if (error) {
            *error = reason;
        }
        return std::nullopt;
    }
    return pin;
}

std::optional<LinuxRoot::Handle> LinuxRoot::open_file(std::string_view raw_path, const Handle &parent,
                                                     const Handle &expected, int *error) const {
    const auto pin = resolve_entry(raw_path, parent, error);
    if (!pin) {
        return std::nullopt;
    }
    const auto match = pin->same_object(expected);
    if (error) {
        *error = match.reason;
    }
    if (match.match != Identity::same) {
        return std::nullopt;
    }
    return upgrade(*pin, false, error);
}

bool LinuxRoot::read(const Handle &file, std::uint32_t offset, void *buffer, std::uint16_t count,
                     std::uint16_t &actual) {
    actual = 0;
    if (offset > 0x7fffffff || count == 0 || count > 4096) {
        return false;
    }
    const auto limit = std::min<std::uint32_t>(count, 0x7fffffffu - offset);
    std::uint32_t done = 0;
    // A file that grew past the ABI cap is not a valid file at this point.
    struct stat before {};
    if (!file.metadata(before) || !S_ISREG(before.st_mode) || before.st_size > 0x7fffffff) {
        return false;
    }
    while (done < limit) {
        const auto n = pread(file.fd_, static_cast<char *>(buffer) + done, limit - done, offset + done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (done == 0) {
                hostdrv_diag_hint("errno_read", errno);
                return false;
            }
            // Report bytes already read. The next operation starts at the
            // advanced offset and can report any persistent failure there.
            break;
        }
        if (n == 0) {
            break;
        }
        done += static_cast<std::uint32_t>(n);
    }
    actual = static_cast<std::uint16_t>(done);
    return true;
}

bool LinuxRoot::capacity(std::uint64_t &total) const {
    struct statvfs info {};
    if (fstatvfs(root_.fd_, &info) != 0) {
        hostdrv_diag_hint("errno_disk_space", errno);
        return false;
    }
    if (info.f_frsize == 0) return false;
    const auto max = std::numeric_limits<std::uint64_t>::max();
    total = info.f_blocks > max / info.f_frsize ? max : info.f_blocks * std::uint64_t(info.f_frsize);
    return true;
}

namespace {

constexpr unsigned data_flags = O_NOATIME | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;
constexpr unsigned pin_flags = O_PATH | O_NOFOLLOW | O_CLOEXEC;
constexpr unsigned access_flags[] = {O_RDONLY, O_WRONLY, O_RDWR};

bool valid_leaf(std::string_view leaf) {
    return !leaf.empty() && leaf.find('/') == leaf.npos && valid_relative(leaf);
}

bool regular(const struct stat &st) {
    return S_ISREG(st.st_mode) && st.st_nlink == 1 && st.st_size >= 0 && st.st_size <= 0x7fffffff;
}

unsigned dos_error(int reason) {
    hostdrv_diag_hint("errno", reason);
    switch (reason) {
    case ENOENT: return 2;
    case ENOTDIR: return 3;
    case EACCES: case EPERM: case ELOOP: case EXDEV: case EROFS:
    case EEXIST: case ENOTEMPTY: case EISDIR: case EBUSY: case EINVAL:
        return 5;
    case EMFILE: case ENFILE: case ENOMEM: return 4;
    case EDQUOT: case ENOSPC: return 39;
    default: return 31;
    }
}

} // namespace

std::optional<LinuxRoot::Handle> LinuxRoot::checked_parent(std::string_view raw, const Handle &expected,
                                                           int *error) const {
    const auto reject = [error](int reason) -> std::optional<Handle> {
        if (error) *error = reason;
        return std::nullopt;
    };
    if (!writable_ || !valid_relative(raw)) {
        return reject(EINVAL);
    }
    const std::string path(raw.empty() ? "." : raw);
    Handle parent(anchored_open(root_.fd_, path.c_str(), O_RDONLY | O_DIRECTORY | data_flags, true, true));
    if (parent.fd_ < 0) {
        hostdrv_diag_hint("errno_parent_open", errno);
        return reject(errno);
    }
    const auto match = parent.same_object(expected);
    if (match.match != Identity::same) {
        return reject(match.match == Identity::error ? match.reason : EAGAIN);
    }
    if (error) *error = 0;
    return parent;
}

std::optional<LinuxRoot::Handle> LinuxRoot::checked_file(const Handle &parent, const std::string &leaf,
                                                         const Handle &expected, unsigned access, unsigned &error) {
    error = 5;
    if (!valid_leaf(leaf) || access > 2) {
        return std::nullopt;
    }
    struct stat before {}, prior {}, after {};
    Handle pin(anchored_open(parent.fd_, leaf.c_str(), pin_flags, true, true));
    if (pin.fd_ < 0 || !pin.metadata(before) || !expected.metadata(prior)) {
        error = dos_error(errno);
        return std::nullopt;
    }
    if (!regular(before) || !hostdrv::same_object(before, prior)) {
        return std::nullopt;
    }
    Handle data(anchored_open(parent.fd_, leaf.c_str(), data_flags | access_flags[access], true, true));
    if (data.fd_ < 0 || !data.metadata(after)) {
        error = dos_error(errno);
        return std::nullopt;
    }
    if (!regular(after) || !hostdrv::same_object(before, after) || (access && !(after.st_mode & S_IWUSR))) {
        return std::nullopt;
    }
    error = 0;
    return data;
}

unsigned LinuxRoot::create(const Handle &parent, const std::string &leaf, unsigned access, bool readonly,
                           std::optional<Handle> &file, std::optional<Handle> &pin) {
    if (!valid_leaf(leaf) || access > 2) {
        return 5;
    }
    Handle created(anchored_open(parent.fd_, leaf.c_str(), data_flags | access_flags[access] | O_CREAT | O_EXCL,
                                 true, true, readonly ? 0400 : 0600));
    if (created.fd_ < 0) {
        return errno == EEXIST ? 80 : dos_error(errno);
    }
    struct stat info {};
    Handle identity(anchored_open(parent.fd_, leaf.c_str(), pin_flags, true, true));
    if (!created.metadata(info) || !regular(info) || identity.same_object(created).match != Identity::same ||
        !(info.st_mode & S_IRUSR) || bool(info.st_mode & S_IWUSR) == readonly ||
        fsync(created.fd_) || fsync(parent.fd_)) {
        return uncertain;
    }
    file = std::move(created);
    pin = std::move(identity);
    return 0;
}

unsigned LinuxRoot::mkdir(const Handle &parent, const std::string &leaf, std::optional<Handle> &pin) {
    if (!valid_leaf(leaf)) {
        return 5;
    }
    if (mkdirat(parent.fd_, leaf.c_str(), 0700)) {
        return dos_error(errno);
    }
    Handle created(anchored_open(parent.fd_, leaf.c_str(), O_RDONLY | O_DIRECTORY | data_flags, true, true));
    if (created.fd_ < 0 || fsync(created.fd_) || fsync(parent.fd_)) {
        return uncertain;
    }
    pin = std::move(created);
    return 0;
}

unsigned LinuxRoot::remove(const Handle &parent, const std::string &leaf, const Handle &expected, bool directory) {
    if (!valid_leaf(leaf)) {
        return 5;
    }
    struct stat st {}, prior {};
    Handle current(anchored_open(parent.fd_, leaf.c_str(), pin_flags, true, true));
    if (current.fd_ < 0 || !current.metadata(st) || !expected.metadata(prior)) {
        return dos_error(errno);
    }
    if (!hostdrv::same_object(st, prior)) {
        return 2;
    }
    if (directory ? !S_ISDIR(st.st_mode) : !regular(st) || !(st.st_mode & S_IWUSR)) {
        return 5;
    }
    if (unlinkat(parent.fd_, leaf.c_str(), directory ? AT_REMOVEDIR : 0)) {
        return dos_error(errno);
    }
    return fsync(parent.fd_) ? uncertain : 0;
}

unsigned LinuxRoot::rename(const Handle &parent, const std::string &leaf, const Handle &expected,
                           const Handle &destination, const std::string &new_leaf) {
    if (!valid_leaf(leaf) || !valid_leaf(new_leaf)) {
        return 5;
    }
    struct stat st {}, prior {};
    Handle current(anchored_open(parent.fd_, leaf.c_str(), pin_flags, true, true));
    if (current.fd_ < 0 || !current.metadata(st) || !expected.metadata(prior)) {
        return dos_error(errno);
    }
    if (!hostdrv::same_object(st, prior) || !regular(st)) {
        return 5;
    }
    if (leaf == new_leaf) {
        struct stat from {}, to {};
        if (!parent.metadata(from) || !destination.metadata(to)) {
            return dos_error(errno);
        }
        if (hostdrv::same_object(from, to)) {
            return 0;
        }
    }
#if defined(SYS_renameat2) && defined(RENAME_NOREPLACE)
    if (syscall(SYS_renameat2, parent.fd_, leaf.c_str(), destination.fd_, new_leaf.c_str(),
                unsigned(RENAME_NOREPLACE))) {
        const int reason = errno;
        if (reason == EINVAL || reason == ENOSYS || reason == EOPNOTSUPP) {
            if (!logged_rename_unsupported_) {
                std::fputs("HOSTDRV: no-replace rename is unsupported here\n", stderr);
                logged_rename_unsupported_ = true;
            }
            return 5;
        }
        return dos_error(reason);
    }
    return fsync(parent.fd_) || fsync(destination.fd_) ? uncertain : 0;
#else
    return 5;
#endif
}

unsigned LinuxRoot::metadata_rw(const Handle &file, HostMetadata &info) {
    return file.metadata(info, true) ? 0 : dos_error(errno);
}

unsigned LinuxRoot::check_set_readonly(const Handle &file) {
    struct stat st {};
    if (!file.metadata(st)) {
        return dos_error(errno);
    }
    return regular(st) && st.st_uid == geteuid() && !(st.st_mode & (S_ISUID | S_ISGID | S_ISVTX)) ? 0 : 5;
}

unsigned LinuxRoot::set_mtime(const Handle &file, std::time_t time) {
    struct stat st {};
    if (!file.metadata(st)) {
        return dos_error(errno);
    }
    if (!regular(st)) {
        return 5;
    }
    const struct timespec times[]{{0, UTIME_OMIT}, {time, 0}};
    return futimens(file.fd_, times) ? dos_error(errno) : 0;
}

unsigned LinuxRoot::set_readonly(const Handle &file, bool readonly) {
    struct stat st {};
    if (!file.metadata(st)) {
        return dos_error(errno);
    }
    if (!regular(st)) {
        return 5;
    }
    if (bool(st.st_mode & S_IWUSR) != readonly) {
        return 0;
    }
    if (st.st_uid != geteuid() || (st.st_mode & (S_ISUID | S_ISGID | S_ISVTX))) {
        return 5;
    }
    const auto mode = readonly ? (st.st_mode & 0777 & ~S_IWUSR) : (st.st_mode & 0777) | S_IWUSR;
    return fchmod(file.fd_, mode) ? dos_error(errno) : 0;
}

unsigned LinuxRoot::set_length(const Handle &file, std::uint32_t length) {
    struct stat st {};
    if (!file.metadata(st)) {
        return dos_error(errno);
    }
    if (!regular(st) || length > 0x7fffffff) {
        return 5;
    }
    return ftruncate(file.fd_, length) ? dos_error(errno) : 0;
}

unsigned LinuxRoot::write(const Handle &file, std::uint32_t offset, const void *data,
                          std::uint16_t count, std::uint16_t &actual) {
    actual = 0;
    struct stat st {};
    if (!file.metadata(st)) {
        return dos_error(errno);
    }
    if (!regular(st) || !count || count > 4096 ||
        std::uint64_t(offset) + count > 0x7fffffff) {
        return 5;
    }
    const auto n = pwrite(file.fd_, data, count, offset);
    if (n < 0) {
        return dos_error(errno);
    }
    actual = static_cast<std::uint16_t>(n);
    return n == count ? 0 : 31;
}

unsigned LinuxRoot::flush(const Handle &file) {
    return fsync(file.fd_) ? dos_error(errno) : 0;
}

bool LinuxRoot::capacity_rw(std::uint64_t &total, std::uint64_t &available) const {
    struct statvfs info {};
    if (fstatvfs(root_.fd_, &info)) {
        hostdrv_diag_hint("errno_disk_space", errno);
        return false;
    }
    const auto bytes = [unit = std::uint64_t(info.f_frsize ? info.f_frsize : info.f_bsize)](std::uint64_t blocks) {
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        return unit && blocks > max / unit ? max : blocks * unit;
    };
    total = bytes(info.f_blocks);
    available = std::min(total, bytes(info.f_bavail));
    return true;
}

bool LinuxRoot::enumerate(std::string_view raw_path, const Handle &expected, std::vector<Entry> &entries,
                          int *error) const {
    const auto matches = [&](const std::optional<Handle> &pin) {
        const auto match = pin ? pin->same_object(expected) : Identity{Identity::different};
        if (error && match.match == Identity::error) {
            *error = match.reason;
        }
        return match.match == Identity::same;
    };
    const auto pin = resolve(raw_path, error);
    if (!matches(pin)) {
        return false;
    }
    auto data = writable_ ? checked_parent(raw_path, *pin, error) : upgrade(*pin, true, error);
    if (!data) {
        return false;
    }
    DIR *stream = fdopendir(data->fd_);
    if (!stream) {
        hostdrv_diag_hint("errno_fdopendir", errno);
        return false;
    }
    // fdopendir owns the descriptor on success.
    data->fd_ = -1;
    const auto close_stream = [](DIR *dir) { closedir(dir); };
    const std::unique_ptr<DIR, decltype(close_stream)> owner(stream, close_stream);
    std::vector<Entry> staged;
    while (true) {
        errno = 0;
        const auto *entry = readdir(stream);
        if (!entry) {
            if (errno != 0) {
                hostdrv_diag_hint("errno_readdir", errno);
                return false;
            }
            break;
        }
        const std::string_view name(entry->d_name);
        if (name == "." || name == "..") {
            continue;
        }
        if (staged.size() == 4096) {
            return false;
        }
        staged.push_back({std::string(name), entry->d_ino});
    }
    const auto current = resolve(raw_path, error);
    if (!matches(current)) {
        return false;
    }
    entries = std::move(staged);
    return true;
}

} // namespace hostdrv
