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
#ifndef VAEG_HOSTDRV_WINDOWS_H
#define VAEG_HOSTDRV_WINDOWS_H

#include "hostdrv_metadata.h"

#include <windows.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hostdrv {

class WindowsRoot {
public:
    // Optional local diagnostics. Strings are borrowed only for the call;
    // codes are labelled at the source (Win32, NTSTATUS or metadata).
    using Diagnostic = void (*)(const char *stage, std::wstring_view component, DWORD code);
    class Handle {
        friend class WindowsRoot;
        explicit Handle(HANDLE handle) : handle_(handle) {}
        HANDLE handle_;
        std::vector<Handle> ancestors_; // effective no-delete pins
        bool sample(HostMetadata &info, Diagnostic diagnostic, int *error, bool strict) const;

    public:
        ~Handle();
        Handle(Handle &&other) noexcept;
        Handle &operator=(Handle &&other) noexcept;
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        bool close_checked() noexcept;
        void retain_parent(Handle parent);
        bool metadata(HostMetadata &info, Diagnostic diagnostic = nullptr, int *error = nullptr) const;
        Identity same_object(const Handle &other, Diagnostic diagnostic = nullptr) const;
    };

    static std::optional<WindowsRoot> select(const std::string &path, Diagnostic diagnostic = nullptr);
    static std::optional<WindowsRoot> select(const std::string &path, bool writable,
                                             Diagnostic diagnostic = nullptr);
    static constexpr unsigned uncertain = 0x10000;
    static constexpr unsigned file_attributes = 0x27;
    bool writable() const { return writable_; }
    bool capacity_rw(std::uint64_t &total, std::uint64_t &available) const;
    std::optional<Handle> checked_parent(std::string_view path, const Handle &expected, int *error) const;
    static std::optional<Handle> checked_file(const Handle &parent, const std::string &leaf,
                                              const Handle &expected, unsigned access, unsigned &error);
    static unsigned create(const Handle &parent, const std::string &leaf, unsigned access, unsigned attributes,
                           std::optional<Handle> &file, std::optional<Handle> &pin);
    static unsigned mkdir(const Handle &parent, const std::string &leaf, std::optional<Handle> &pin);
    unsigned remove(const Handle &parent, const std::string &leaf, const Handle &expected, bool directory);
    unsigned rename(const Handle &parent, const std::string &leaf, const Handle &expected,
                    const Handle &destination, const std::string &new_leaf);
    static unsigned metadata_rw(const Handle &file, HostMetadata &info);
    static unsigned set_attributes(const Handle &file, unsigned attributes);
    static unsigned set_mtime(const Handle &file, std::time_t time);
    static unsigned set_length(const Handle &file, std::uint32_t length);
    static unsigned write(const Handle &file, std::uint32_t offset, const void *data,
                          std::uint16_t count, std::uint16_t &actual);
    static unsigned flush(const Handle &file);
    std::optional<Handle> resolve(std::string_view raw, int *error = nullptr) const;
    std::optional<Handle> resolve_entry(std::string_view raw, const Handle &parent, int *error = nullptr) const;
    std::optional<Handle> open_file(std::string_view raw, const Handle &parent, const Handle &expected,
                                    int *error = nullptr) const;
    static bool read(const Handle &file, std::uint32_t offset, void *buffer,
                     std::uint16_t count, std::uint16_t &actual);
    bool capacity(std::uint64_t &total) const;
    static bool hidden(const HostMetadata &info, std::string_view) { return (info.attributes & 2) != 0; }

    struct Entry {
        std::string raw_name;
        std::uint64_t inode;
    };
    bool enumerate(std::string_view raw, const Handle &expected, std::vector<Entry> &entries,
                   int *error = nullptr) const;

private:
    friend struct WindowsRootTest;
    static unsigned dos_error(DWORD error);
    static unsigned nt_error(NTSTATUS status);
    struct Lookup {
        std::vector<Handle> ancestors;
        Handle leaf;
    };
    WindowsRoot(Handle root, std::wstring volume_path, std::uint64_t volume);
    std::optional<Lookup> lookup(std::wstring_view raw, const Handle *parent, bool lock_leaf, int *error,
                                 bool selecting = false, Diagnostic diagnostic = nullptr,
                                 bool traverse_leaf = false) const;
    static Handle relative(const Handle &parent, std::wstring_view leaf, ACCESS_MASK access,
                           ULONG sharing, ULONG disposition, ULONG options, ULONG attributes,
                           NTSTATUS &status);
    static std::optional<Handle> checked_leaf(const Handle &parent, const std::string &leaf,
                                              const Handle &expected, ACCESS_MASK access, ULONG sharing,
                                              bool directory, unsigned &error);
    static unsigned make(const Handle &parent, const std::string &leaf, unsigned attributes, bool directory,
                         std::optional<Handle> &file, std::optional<Handle> &pin);
    std::optional<Handle> upgrade(const Handle &metadata, bool directory, Diagnostic diagnostic = nullptr,
                                  int *error = nullptr) const;
    Handle root_;
    std::wstring volume_path_;
    std::uint64_t volume_;
    bool writable_ = false;
    bool logged_disposition_unsupported_ = false;
};
}
#endif
