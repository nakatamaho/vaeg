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
#ifndef VAEG_HOSTDRV_NAMESPACE_H
#define VAEG_HOSTDRV_NAMESPACE_H

#ifdef _WIN32
#include "hostdrv_windows.h"
#else
#include "hostdrv_linux.h"
#endif
#include "hostdrv_names.h"

#include <list>
#include <map>
#include <set>

namespace hostdrv {

#ifdef _WIN32
using PlatformRoot = WindowsRoot;
#else
using PlatformRoot = LinuxRoot;
#endif

// A session-local DOS namespace over the selected root. No method accepts
// a guest-supplied raw host pathname. Returned Handles are anchored pins.
class Namespace {
public:
    explicit Namespace(PlatformRoot root, bool minix_names = false);

    enum Error : unsigned { ok = 0, missing = 2, bad_path = 3, resources = 4, denied = 5, io = 31 };
    struct Item {
        DosName name;
        HostMetadata info;
        bool hidden;
    };
    Error stat(std::string_view path, Item &item);
    Error list(std::string_view path, std::vector<Item> &items);
    Error open(std::string_view path, std::optional<PlatformRoot::Handle> &file, Item &item);
    bool capacity(std::uint64_t &total) const { return root_.capacity(total); }

private:
#if defined(__linux__) || defined(_WIN32)
    friend class Service;
#endif
    struct Entry {
        std::string raw;
        std::optional<std::string> folded;
        PlatformRoot::Handle pin;
        HostMetadata info;
    };
    using RawKeys = std::multimap<std::string, std::string>;
    struct Directory {
        PlatformRoot::Handle pin;
        // nullopt is a permanently reserved spelling in this directory.
        std::map<DosName, std::optional<Entry>> entries;
#if defined(__linux__) || defined(_WIN32)
        // Freed keys may be explicitly claimed by a guest mutation, not by scanning.
        std::set<DosName> retired;
#endif
    };
    struct Location {
        Directory *parent = nullptr;
        std::string raw;
        DosName name;
        const PlatformRoot::Handle *expected = nullptr;
        std::optional<PlatformRoot::Handle> pin;
    };

#if defined(__linux__) || defined(_WIN32)
    struct Target {
        Directory *dir = nullptr;
        std::optional<PlatformRoot::Handle> parent;
        DosName key;
        std::string_view spelling;
        RawKeys raw_keys;
        std::set<DosName> protected_keys;
        Entry *entry() const {
            const auto it = dir->entries.find(key);
            return it != dir->entries.end() && it->second ? &*it->second : nullptr;
        }
    };
    unsigned parent_for(std::string_view path, Target &target, std::set<DosName> *pending_keys = nullptr);
    unsigned target_for(std::string_view path, Target &target);
    static bool rw_metadata(const PlatformRoot::Handle &handle, HostMetadata &info);
    static bool collision(const Target &target, const std::string &fold, const Entry *except);
    bool room_for_binding() const;
    bool reserve_retirement(const Directory &dir, const DosName &key, std::set<DosName> &pending) const;
    void retire(Directory &dir, const DosName &key, std::set<DosName> &pending);
    void free_binding(Directory &dir, const DosName &key);
    std::size_t retired_ = 0;
#endif
    Error locate(std::string_view path, Location &location);
    Error directory(const PlatformRoot::Handle &pin, std::string_view raw, Directory *&result);
    Error refresh(Directory &directory, std::string_view raw, RawKeys *keys = nullptr,
                  std::set<DosName> *protected_keys = nullptr, std::set<DosName> *pending_keys = nullptr);
    Error describe(const Location &location, Item &item) const;
    PlatformRoot root_;
    bool minix_names_;
    std::list<Directory> directories_;
    std::size_t issued_ = 0;
};

} // namespace hostdrv
#endif
