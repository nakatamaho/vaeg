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
#include "hostdrv_namespace.h"
#include "io/hostdrv_wire.h"

#include <algorithm>
#include <cerrno>
#include <set>
#include <utility>

namespace hostdrv {
namespace {

constexpr std::size_t max_issued = 8192;
constexpr std::size_t max_directories = 4096;

std::string append(std::string_view directory, std::string_view basename) {
    std::string path(directory);
    if (!path.empty()) {
        path += '/';
    }
    path.append(basename);
    return path;
}

Namespace::Error backend_error(int reason, Namespace::Error fallback = Namespace::io) {
    switch (reason) {
#ifdef _WIN32
    case EBUSY: return Namespace::denied; // NTFS delete pending, not an I/O failure
#endif
    case EMFILE: case ENFILE: case ENOMEM: return Namespace::resources;
    case 0: case ENOENT: case ENOTDIR: case EPERM: case EACCES: case EXDEV: case ELOOP: case EAGAIN:
        return fallback;
    default: return Namespace::io;
    }
}

} // namespace

Namespace::Namespace(PlatformRoot root, bool minix_names)
    : root_(std::move(root)), minix_names_(minix_names) {}

Namespace::Error Namespace::directory(const PlatformRoot::Handle &pin, std::string_view raw, Directory *&result) {
    for (auto &dir : directories_) {
        const auto match = pin.same_object(dir.pin);
        if (match.match == Identity::error) {
            return backend_error(match.reason);
        }
        if (match.match == Identity::same) {
            result = &dir;
            return ok;
        }
    }
    if (directories_.size() >= max_directories) {
        return io;
    }
    int reason;
    auto current = root_.resolve(raw, &reason);
    if (!current) {
        return backend_error(reason);
    }
    const auto match = current->same_object(pin);
    if (match.match != Identity::same) {
        return backend_error(match.reason);
    }
    directories_.push_back({std::move(*current), {}
#if defined(__linux__) || defined(_WIN32)
                            , {}
#endif
    });
    result = &directories_.back();
    return ok;
}

Namespace::Error Namespace::refresh(Directory &dir, std::string_view raw, RawKeys *keys,
                                    std::set<DosName> *protected_keys, std::set<DosName> *pending_keys) {
    struct Candidate {
        HostName name;
        Entry entry;
        DosName issued;
    };
    HostMetadata before {};
    std::vector<PlatformRoot::Entry> scan;
    int reason = 0;
    if (!dir.pin.metadata(before) || !root_.enumerate(raw, dir.pin, scan, &reason)) {
        return backend_error(reason);
    }
    std::sort(scan.begin(), scan.end(), [](const auto &a, const auto &b) { return a.raw_name < b.raw_name; });
    std::vector<Candidate> staged;
    RawKeys raw_keys;
    std::set<DosName> rejected;
    std::set<DosName> pending;
#if defined(__linux__) || defined(_WIN32)
    const auto automatically_reserved = [&](const DosName &name) {
        return dir.retired.count(name) != 0;
    };
#else
    const auto automatically_reserved = [](const DosName &) { return false; };
#endif
    std::map<std::uint64_t, std::vector<std::size_t>> by_inode;
    for (std::size_t i = 0; i < scan.size(); ++i) {
        auto &entry = scan[i];
        if (i && entry.raw_name == scan[i - 1].raw_name) {
            return io;
        }
        auto name = minix_names_ ? minix_name(entry.raw_name) : host_name(entry.raw_name);
        if (!name) {
            continue;
        }
        if (keys && name->folded) {
            raw_keys.emplace(*name->folded, entry.raw_name);
        }
        auto pin = root_.resolve_entry(append(raw, entry.raw_name), dir.pin, &reason);
        if (!pin) {
#ifdef _WIN32
            if (reason == EBUSY) {
                // NTFS can enumerate a delete-pending leaf that it won't open.
                // Hide it without failing the scan or issuing a lasting binding.
                if (name->native) {
                    pending.insert(*name->native);
                }
                hostdrv_diag_clear(); // skipped entries are not the cause of later refusals
                continue;
            }
#endif
            if (reason == EPERM || reason == EXDEV || reason == ELOOP) {
                // Report policy refusal for literal mutations without binding
                // or exposing the rejected leaf to wildcard enumeration.
                if (protected_keys && name->native) {
                    rejected.insert(*name->native);
                }
                hostdrv_diag_clear();
                continue;
            }
            return backend_error(reason);
        }
        HostMetadata info {};
        if (!(
#if defined(__linux__) || defined(_WIN32)
                root_.writable() ? rw_metadata(*pin, info) :
#endif
                pin->metadata(info)) || info.id != entry.inode) {
            return io;
        }
        // The file can grow between authorization and the metadata sample.
        if (!info.directory && info.size > 0x7fffffffu) {
            if (protected_keys && name->native) {
                rejected.insert(*name->native);
            }
            continue;
        }
        by_inode[info.id].push_back(staged.size());
        staged.push_back({std::move(*name), {entry.raw_name, {}, std::move(*pin), info}, {}});
    }
    const auto current = root_.resolve(raw, &reason);
    if (!current) {
        return backend_error(reason);
    }
    const auto match = current->same_object(dir.pin);
    if (match.match != Identity::same) {
        return backend_error(match.reason);
    }
    HostMetadata after {};
    // Detect visible mutations during enumeration. This is not an atomic
    // snapshot or an authorization check; each child was resolved separately.
    if (!current->metadata(after) ||
        before.modified != after.modified || before.changed != after.changed) {
        return io;
    }

    // Exact raw identity first, otherwise a unique case-only association.
    // Directory entries with ambiguous inode associations get no rename carry-over.
    std::map<std::uint64_t, unsigned> prior_count;
    for (const auto &item : dir.entries) {
        if (item.second) {
            ++prior_count[item.second->info.id];
        }
    }
    for (const auto &item : dir.entries) {
        const auto &old = item.second;
        if (!old) {
            continue;
        }
        const auto found = by_inode.find(old->info.id);
        if (found == by_inode.end()) {
            continue;
        }
        for (auto index : found->second) {
            auto &next = staged[index];
            if (next.issued.empty() &&
                (next.entry.raw == old->raw ||
                 (!minix_names_ && found->second.size() == 1 && prior_count[found->first] == 1 && old->folded &&
                  next.name.folded == old->folded))) {
                const auto association = next.entry.pin.same_object(old->pin);
                if (association.match == Identity::error) {
                    return backend_error(association.reason);
                }
                if (association.match == Identity::same) {
                    next.issued = item.first;
                    break;
                }
            }
        }
    }

    std::set<DosName> added;
    // Reserve all native names in raw byte order before allocating aliases.
    for (auto &next : staged) {
        if (next.issued.empty() && next.name.native &&
            (minix_names_ || !dir.entries.count(*next.name.native)) &&
            !automatically_reserved(*next.name.native) && !pending.count(*next.name.native) &&
            added.insert(*next.name.native).second) {
            next.issued = *next.name.native;
        }
    }
    std::map<std::pair<std::string, std::string>, unsigned> next_number;
    for (auto &next : staged) {
        if (minix_names_ || !next.issued.empty()) {
            continue;
        }
        auto &number = next_number[{next.name.prefix, next.name.extension}];
        do {
            const auto alias = alias_name(next.name, ++number);
            if (!alias) {
                return io;
            }
            if (!dir.entries.count(*alias) && !automatically_reserved(*alias) && !pending.count(*alias) &&
                added.insert(*alias).second) {
                next.issued = *alias;
            }
        } while (next.issued.empty());
    }
    // MINIX names are plain pathnames: a name always means the file that has it
    // now (a host editor may save by rename), and unused names are not kept.
    const auto kept = minix_names_ ? issued_ - dir.entries.size() : issued_;
    if ((minix_names_ ? staged.size() : added.size()) > max_issued - kept) {
        return io;
    }

    // Allocate the replacement map before mutating the existing ledger.
    // Keep tombstones even when an old native name is available again.
    std::map<DosName, std::optional<Entry>> replacement;
    for (auto &next : staged) {
        if (next.issued.empty()) continue; // Never alias a delete-pending MINIX key.
        next.entry.folded = std::move(next.name.folded);
        replacement.emplace(std::move(next.issued), std::move(next.entry));
    }
    if (!minix_names_) {
        for (const auto &old : dir.entries) {
            replacement.try_emplace(old.first, std::nullopt);
        }
    }
    dir.entries.swap(replacement);
    if (keys) {
        keys->swap(raw_keys);
    }
    if (protected_keys) {
        protected_keys->swap(rejected);
    }
    if (pending_keys) {
        pending_keys->swap(pending);
    }
    issued_ = kept + (minix_names_ ? dir.entries.size() : added.size());
    return ok;
}

Namespace::Error Namespace::locate(std::string_view path, Location &result) {
    const auto parts = minix_names_ ? minix_path(path) : dos_path(path);
    if (!parts) {
        return bad_path;
    }
    Location loc;
    int reason;
    loc.pin = root_.resolve("", &reason);
    if (!loc.pin) {
        return backend_error(reason);
    }
    for (std::size_t i = 0; i < parts->size(); ++i) {
        const auto &name = (*parts)[i];
        HostMetadata info {};
        if (!loc.pin->metadata(info)) {
            return io;
        }
        if (!info.directory) {
            return bad_path;
        }
        Directory *dir;
        if (const auto error = directory(*loc.pin, loc.raw, dir); error != ok) {
            return error;
        }
        std::set<DosName> pending;
        const auto status = refresh(*dir, loc.raw, nullptr, nullptr, &pending);
        if (status != ok) {
            return status;
        }
        if (pending.count(name)) {
            return denied;
        }
        const auto found = dir->entries.find(name);
        const auto absent = i + 1 == parts->size() ? missing : bad_path;
        if (found == dir->entries.end() || !found->second) {
            return absent;
        }
        const auto &entry = *found->second;
        loc.raw = append(loc.raw, entry.raw);
        loc.pin = root_.resolve_entry(loc.raw, dir->pin, &reason);
        if (!loc.pin) {
            return backend_error(reason, absent);
        }
        const auto match = loc.pin->same_object(entry.pin);
        if (match.match != Identity::same) {
            return backend_error(match.reason, absent);
        }
        loc.parent = dir;
        loc.expected = &entry.pin;
        loc.name = name;
    }
    result = std::move(loc);
    return ok;
}

Namespace::Error Namespace::describe(const Location &location, Item &item) const {
    // Earlier namespace scans never authorize a later pathname access.
    int reason;
    const auto current = location.parent ? root_.resolve_entry(location.raw, location.parent->pin, &reason) :
                                          root_.resolve("", &reason);
    if (!current) {
        return backend_error(reason);
    }
    const auto match = current->same_object(*location.pin);
    if (match.match != Identity::same) {
        return backend_error(match.reason);
    }
    HostMetadata info {};
    if (!(
#if defined(__linux__) || defined(_WIN32)
            root_.writable() ? rw_metadata(*current, info) :
#endif
            current->metadata(info))) {
        return io;
    }
    const auto sep = location.raw.rfind('/');
    const auto basename = std::string_view(location.raw).substr(sep == std::string::npos ? 0 : sep + 1);
    item = {location.name, info, PlatformRoot::hidden(info, basename)};
    return ok;
}

Namespace::Error Namespace::stat(std::string_view path, Item &item) {
    Location loc;
    const auto status = locate(path, loc);
    return status == ok ? describe(loc, item) : status;
}

Namespace::Error Namespace::list(std::string_view path, std::vector<Item> &items) {
    Location loc;
    const auto status = locate(path, loc);
    if (status != ok) {
        return status == missing ? bad_path : status;
    }
    HostMetadata info {};
    if (!loc.pin->metadata(info)) {
        return io;
    }
    if (!info.directory) {
        return bad_path;
    }
    Directory *dir;
    if (const auto error = directory(*loc.pin, loc.raw, dir); error != ok) {
        return error;
    }
    const auto scanned = refresh(*dir, loc.raw);
    if (scanned != ok) {
        return scanned;
    }
    std::vector<Item> result;
    for (const auto &item : dir->entries) {
        if (item.second) {
            result.push_back({item.first, item.second->info, PlatformRoot::hidden(item.second->info, item.second->raw)});
        }
    }
    items.swap(result);
    return ok;
}

Namespace::Error Namespace::open(std::string_view path, std::optional<PlatformRoot::Handle> &file, Item &item) {
    Location loc;
    const auto status = locate(path, loc);
    if (status != ok) {
        return status;
    }
    if (!loc.parent) {
        return denied;
    }
    int reason = 0;
    auto opened = root_.open_file(loc.raw, loc.parent->pin, *loc.expected, &reason);
    HostMetadata info {};
    if (!opened || !opened->metadata(info)) {
        return backend_error(reason, denied);
    }
    const auto sep = loc.raw.rfind('/');
    const auto basename = std::string_view(loc.raw).substr(sep == std::string::npos ? 0 : sep + 1);
    item = {std::move(loc.name), info, PlatformRoot::hidden(info, basename)};
    file = std::move(opened);
    return ok;
}

#if defined(__linux__) || defined(_WIN32)
bool Namespace::rw_metadata(const PlatformRoot::Handle &handle, HostMetadata &info) {
#ifdef _WIN32
    return !PlatformRoot::metadata_rw(handle, info);
#else
    return handle.metadata(info, true);
#endif
}

unsigned Namespace::parent_for(std::string_view path, Target &target, std::set<DosName> *pending_keys) {
    Location loc;
    const auto status = locate(path, loc);
    if (status != ok) {
        return status == missing ? bad_path : status;
    }
    int reason;
    target.parent = root_.checked_parent(loc.raw, *loc.pin, &reason);
    if (!target.parent) {
        switch (reason) {
        case ENOENT: case ENOTDIR: return bad_path;
        case EACCES: case EPERM: case EXDEV: case ELOOP: case EROFS: return denied;
        default: return backend_error(reason);
        }
    }
    if (const auto error = directory(*loc.pin, loc.raw, target.dir); error != ok) {
        return error;
    }
    return refresh(*target.dir, loc.raw, &target.raw_keys, &target.protected_keys, pending_keys);
}

unsigned Namespace::target_for(std::string_view path, Target &target) {
    auto parts = minix_names_ ? minix_path(path) : dos_path(path);
    if (!parts || parts->empty()) {
        return denied;
    }
    const auto offset = minix_names_ ? path.rfind('\\') + 1 : dos_leaf_offset(path);
    target.spelling = path.substr(offset);
    target.key = std::move(parts->back());
    std::set<DosName> pending;
    const auto status = parent_for(path.substr(0, offset ? offset - 1 : 0), target, &pending);
    return status == ok && pending.count(target.key) ? denied : status;
}

bool Namespace::collision(const Target &target, const std::string &fold, const Entry *except) {
    const auto keys = target.raw_keys.equal_range(fold);
    return std::any_of(keys.first, keys.second, [&](const auto &raw) {
        return !except || raw.second != except->raw;
    });
}

bool Namespace::room_for_binding() const {
    return issued_ < max_issued;
}

bool Namespace::reserve_retirement(const Directory &dir, const DosName &key, std::set<DosName> &pending) const {
    if (dir.retired.count(key)) {
        return true;
    }
    if (pending.size() == max_issued - retired_) {
        return false;
    }
    pending.insert(key);
    return true;
}

void Namespace::retire(Directory &dir, const DosName &key, std::set<DosName> &pending) {
    auto node = pending.extract(key);
    if (!node.empty()) {
        dir.retired.insert(std::move(node));
        ++retired_;
    }
}

void Namespace::free_binding(Directory &dir, const DosName &key) {
    dir.entries.erase(key);
    --issued_;
}
#endif

} // namespace hostdrv
