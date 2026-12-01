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
#ifndef VAEG_HOSTDRV_LINUX_H
#define VAEG_HOSTDRV_LINUX_H

#include "hostdrv_metadata.h"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <vector>

namespace hostdrv {

// Internal platform operations. Paths here use raw directory-entry bytes,
// never guest path bytes. The DOS namespace must mediate every guest lookup.
class LinuxRoot {
public:
    class Handle {
        friend class LinuxRoot;
        explicit Handle(int fd) : fd_(fd) {}
        int fd_;

    public:
        ~Handle();
        Handle(Handle &&other) noexcept;
        Handle &operator=(Handle &&other) noexcept;
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        bool close_checked() noexcept;
        bool metadata(struct stat &st) const;
        bool metadata(HostMetadata &info, bool writable = false) const;
        Identity same_object(const Handle &other) const;
    };

    static std::optional<LinuxRoot> select(const std::string &path, bool writable = false);
    static constexpr unsigned uncertain = 0x10000;
    bool writable() const { return writable_; }
    bool capacity_rw(std::uint64_t &total, std::uint64_t &available) const;
    std::optional<Handle> checked_parent(std::string_view path, const Handle &expected,
                                         int *error = nullptr) const;
    static std::optional<Handle> checked_file(const Handle &parent, const std::string &leaf,
                                              const Handle &expected, unsigned access, unsigned &error);
    static unsigned create(const Handle &parent, const std::string &leaf, unsigned access,
                           bool readonly, std::optional<Handle> &file, std::optional<Handle> &pin);
    static unsigned mkdir(const Handle &parent, const std::string &leaf, std::optional<Handle> &pin);
    static unsigned remove(const Handle &parent, const std::string &leaf, const Handle &expected, bool directory);
    unsigned rename(const Handle &parent, const std::string &leaf, const Handle &expected,
                    const Handle &destination, const std::string &new_leaf);
    static unsigned metadata_rw(const Handle &file, HostMetadata &info);
    static unsigned check_set_readonly(const Handle &file);
    static unsigned set_readonly(const Handle &file, bool readonly);
    // Native time only. Wire admission and DOS civil-time conversion are separate.
    static unsigned set_mtime(const Handle &file, std::time_t time);
    static unsigned set_length(const Handle &file, std::uint32_t length);
    static unsigned write(const Handle &file, std::uint32_t offset, const void *data,
                          std::uint16_t count, std::uint16_t &actual);
    static unsigned flush(const Handle &file);
    // Empty path is the selected root. Every other path is resolved in one
    // openat2 call from that root, not from any previously discovered child.
    std::optional<Handle> resolve(std::string_view raw_path, int *error = nullptr) const;
    // Resolve an entry while revalidating its containing directory. The
    // optional errno output separates ineligible/absent entries from failures
    // that must abort namespace reconciliation (e.g. descriptor exhaustion).
    std::optional<Handle> resolve_entry(std::string_view raw_path, const Handle &parent,
                                        int *error = nullptr) const;
    // Authorize by fresh raw-path resolution and match both namespace pins.
    std::optional<Handle> open_file(std::string_view raw_path, const Handle &parent,
                                    const Handle &expected, int *error = nullptr) const;
    static bool read(const Handle &file, std::uint32_t offset, void *buffer,
                     std::uint16_t count, std::uint16_t &actual);
    bool capacity(std::uint64_t &total) const;
    static bool hidden(const HostMetadata &, std::string_view basename) {
        return !basename.empty() && basename.front() == '.';
    }

    struct Entry {
        std::string raw_name;
        ino_t inode; // enumeration hint only, not authorization
    };
    // Stages raw names only. Each publishable entry still requires a fresh
    // root-relative authorization and namespace identity verification.
    bool enumerate(std::string_view raw_path, const Handle &expected,
                   std::vector<Entry> &entries, int *error = nullptr) const;

private:
    LinuxRoot(Handle root, Handle proc_fds, dev_t device);
    std::optional<Handle> upgrade(const Handle &metadata, bool directory, int *error = nullptr) const;
    Handle root_;
    Handle proc_fds_;
    dev_t device_;
    bool writable_ = false;
    bool logged_rename_unsupported_ = false;
};

} // namespace hostdrv
#endif
