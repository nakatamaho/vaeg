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
#include "hostdrv_service.h"

#include "io/hostdrv_lifecycle.h"

extern "C" {
#include "io/hostdrv_wire.h"
}

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <limits>
#include <new>
#include <utility>

namespace hostdrv {
namespace {

constexpr auto token_max = std::numeric_limits<std::uint32_t>::max();
constexpr auto serial_max = std::numeric_limits<std::uint16_t>::max();
constexpr std::size_t max_files = 64, max_searches = 32;

unsigned attributes(const HostMetadata &st, bool hidden, bool writable = false) {
    return (writable ? 0u : 1u) | (hidden ? 2u : 0u) | st.attributes;
}

bool dos_metadata(std::uint8_t *out, const HostMetadata &st, bool hidden, bool writable = false) {
    const bool directory = st.directory;
    if (!directory && (st.size > 0x7fffffff)) {
        return false;
    }
    std::tm time {};
#ifdef _WIN32
    if (localtime_s(&time, &st.mtime) != 0) {
#else
    if (!localtime_r(&st.mtime, &time)) {
#endif
        return false;
    }
    unsigned date, clock;
    if (time.tm_year < 80) {
        date = 0x21; // 1980-01-01 00:00:00
        clock = 0;
    } else if (time.tm_year > 207) {
        date = (127u << 9) | (12u << 5) | 31u;
        clock = (23u << 11) | (59u << 5) | 29u;
    } else {
        date = ((time.tm_year - 80) << 9) | ((time.tm_mon + 1) << 5) | time.tm_mday;
        clock = (time.tm_hour << 11) | (time.tm_min << 5) | (std::min(time.tm_sec, 59) / 2);
    }
    hostdrv_put32(out, directory ? 0 : static_cast<std::uint32_t>(st.size));
    hostdrv_put16(out + 4, attributes(st, hidden, writable));
    hostdrv_put16(out + 6, clock);
    hostdrv_put16(out + 8, date);
    return true;
}

#if defined(__linux__) || defined(_WIN32)
bool local_time(std::time_t value, std::tm &out) {
#ifdef _WIN32
    return localtime_s(&out, &value) == 0;
#else
    return localtime_r(&value, &out) != nullptr;
#endif
}

std::int64_t local_offset(std::time_t value, std::tm local) {
#ifdef _WIN32
    return std::int64_t(_mkgmtime(&local)) - value;
#else
    (void)value;
    return local.tm_gmtoff;
#endif
}

bool dos_civil_time(unsigned clock, unsigned date, std::time_t &out) {
    std::tm wanted {};
    wanted.tm_year = 80 + (date >> 9);
    wanted.tm_mon = int((date >> 5) & 15) - 1;
    wanted.tm_mday = date & 31;
    wanted.tm_hour = clock >> 11;
    wanted.tm_min = (clock >> 5) & 63;
    wanted.tm_sec = (clock & 31) * 2;
    if (wanted.tm_mon < 0 || wanted.tm_mon > 11 || wanted.tm_mday == 0 ||
        wanted.tm_hour > 23 || wanted.tm_min > 59 || wanted.tm_sec > 58) {
        return false;
    }
    const auto matches = [&wanted](const std::tm &local) {
        return local.tm_year == wanted.tm_year && local.tm_mon == wanted.tm_mon &&
               local.tm_mday == wanted.tm_mday && local.tm_hour == wanted.tm_hour &&
               local.tm_min == wanted.tm_min && local.tm_sec == wanted.tm_sec;
    };
    // mktime normalizes invalid input, including spring-forward gaps. Accept
    // only exact round trips, preferring the earlier instant in a fold.
    bool found = false;
    for (int dst : {-1, 0, 1}) {
        auto input = wanted;
        input.tm_isdst = dst;
        errno = 0;
        const auto candidate = std::mktime(&input);
        std::tm local {};
        if ((candidate == std::time_t(-1) && errno) ||
            !local_time(candidate, local) || !matches(local)) {
            continue;
        }
        if (!found || candidate < out) {
            out = candidate;
        }
        found = true;
    }
    if (!found) {
        return false;
    }
    // A political offset change can fold time without changing tm_isdst.
    // Look on both sides for the offsets of the adjacent civil days, then
    // test the alternate instant with the same exact round-trip rule.
    std::tm local {};
    if (!local_time(out, local)) {
        return false;
    }
    const auto base = std::int64_t(out);
    const auto offset = local_offset(out, local);
    for (int days : {-2, -1, 1, 2}) {
        const auto probe64 = base + days * 86400;
        if (probe64 > std::numeric_limits<std::time_t>::max() ||
            probe64 < std::numeric_limits<std::time_t>::min()) {
            continue;
        }
        const auto probe = static_cast<std::time_t>(probe64);
        std::tm nearby {};
        if (!local_time(probe, nearby)) {
            continue;
        }
        const auto alternate64 = base + offset - local_offset(probe, nearby);
        if (alternate64 > std::numeric_limits<std::time_t>::max() ||
            alternate64 < std::numeric_limits<std::time_t>::min()) {
            continue;
        }
        const auto alternate = static_cast<std::time_t>(alternate64);
        if (alternate < out && local_time(alternate, nearby) && matches(nearby)) {
            out = alternate;
        }
    }
    return true;
}
#endif

} // namespace

bool Service::bind_lifecycle() {
    static const HD_LIFECYCLE ops{
        [](void *ctx) { return int(static_cast<Service *>(ctx)->guarded()); },
        [](void *ctx, int discarded) { static_cast<Service *>(ctx)->reset(discarded != 0); },
        [](void *ctx) {
            const auto marks = static_cast<Service *>(ctx)->marks();
            return HD_MARKS{marks.generation, marks.serial};
        },
        [](void *ctx, HD_MARKS marks) {
            static_cast<Service *>(ctx)->load_uninstalled({marks.generation, marks.serial});
        },
    };
    return !guarded() && !names_ && hostdrv_bind_lifecycle(&ops, this);
}

bool Service::enable(const std::string &path, bool writable, OfferReset reset, bool minix_names) {
    if (guarded() || names_ || marks_.generation == token_max) {
        return false;
    }
#if defined(__linux__) || defined(_WIN32)
    auto root = PlatformRoot::select(path, writable);
#else
    if (writable) {
        return false;
    }
    auto root = PlatformRoot::select(path);
#endif
    if (!root) {
        return false;
    }
    names_.emplace(std::move(*root), minix_names);
    minix_names_ = minix_names;
    writable_ = writable;
    offer_reset_ = reset;
    time_warning_logged_ = false;
    ++marks_.generation;
    return true;
}

void Service::revoke() {
    files_.clear();
#if defined(__linux__) || defined(_WIN32)
    locks_.fill({});
#endif
    // An installed but revoked RW client still speaks the RW protocol.
    // Recognize its packets as not-ready; this retains no backend authority.
    if (!guarded()) {
        writable_ = false;
    }
    searches_.clear();
    names_.reset();
    offer_reset_ = OfferReset::revoke;
    attached_ = false;
    next_token_ = 0;
    // No enabled generation survives. The next enable must advance the mark.
}

void Service::reset(bool discarded) {
    if (!guarded() && names_ && offer_reset_ == OfferReset::retain_uninstalled &&
        marks_.generation != token_max) {
        // No TSR, tokens or searches were issued. Retain only the original
        // GUI-selected root object and policy; invalidate any preboot QUERY.
        ++marks_.generation;
        return;
    }
    if (discarded) {
        discard_dos_image();
    } else {
        revoke();
    }
}

void Service::discard_dos_image() {
    installation_ = 0;
    revoke();
}

bool Service::load_uninstalled(Marks saved) {
    if (guarded()) {
        return false;
    }
    revoke();
    marks_.generation = std::max(marks_.generation, saved.generation);
    marks_.serial = std::max(marks_.serial, saved.serial);
    return true;
}

unsigned Service::dispatch(void *context, const std::uint8_t *req, std::uint8_t *reply) {
    auto &service = *static_cast<Service *>(context);
    // The legacy profile must not publish even an error packet for a new verb.
    hostdrv_diag_clear();
    if ((!service.writable_ && req[HD_OPCODE] >= HD_WRITE) || !hostdrv_request_valid(req)) {
        hostdrv_diag_report("HD_REQUEST_REJECTED", HD_BAD_PACKET);
        return HD_BAD_PACKET;
    }
    hostdrv_response_init(reply, req, 0);
    try {
        return service.execute(req, reply);
    } catch (const std::bad_alloc &) {
        hostdrv_diag_report("HD_OUT_OF_MEMORY", 31);
        hostdrv_response_init(reply, req, 31);
        return HD_COMPLETED;
    }
}

unsigned Service::execute(const std::uint8_t *req, std::uint8_t *reply) {
    const auto generation = hostdrv_get32(req + HD_GENERATION);
    unsigned status = 21;
    const char *reason = "HD_OPERATION_REFUSED";
    switch (req[HD_OPCODE]) {
    case HD_QUERY:
        reason = "HD_QUERY_NO_OFFER";
        if (names_) {
            hostdrv_put32(reply + HD_GENERATION, marks_.generation);
            const unsigned caps = writable_ ? (HD_CAP_RW | HD_CAP_TIME) : HD_CAP_RO;
            hostdrv_put16(reply + HD_CAPS, caps | (minix_names_ ? HD_CAP_MINIX : 0));
            status = 0;
        }
        break;
    case HD_ATTACH:
        if (hostdrv_get16(req + HD_OPTIONS) != (minix_names_ ? HD_MINIX_NAME : 0)) break;
        if (guarded()) {
            hostdrv_diag_report("HD_ATTACH_RESIDENT", HD_BUSY);
            return HD_BUSY;
        }
        reason = names_ ? "HD_ATTACH_STALE_OFFER" : "HD_ATTACH_NO_OFFER";
        if (names_ && generation == marks_.generation) {
            installation_ = generation;
            attached_ = true;
            status = 0;
        }
        break;
    case HD_UNREGISTER:
        if (!attached_ && guarded() && generation == installation_) {
            installation_ = 0;
            if (!names_) writable_ = false;
            status = 0;
        }
        break;
    case HD_DETACH:
        if (attached_ && generation == installation_) {
            if (!files_.empty() || !searches_.empty()) {
                hostdrv_diag_report("HD_DETACH_OPEN_REFERENCES", HD_BUSY);
                return HD_BUSY;
            }
            // Retain only the original root handle after a clean detach.
            // The old generation still guards UNREGISTER until it completes.
            if (offer_reset_ == OfferReset::remount && marks_.generation != token_max) {
                attached_ = false;
                ++marks_.generation;
                next_token_ = 0;
            } else {
                revoke();
            }
            status = 0;
        }
        break;
    default:
        if (attached_ && generation == installation_) {
#if defined(__linux__) || defined(_WIN32)
            if (minix_names_ && req[HD_OPCODE] >= HD_MKDIR && req[HD_OPCODE] <= HD_SET_ATTR) {
                status = 5; // DOS wildcard and mutation semantics do not apply.
                break;
            }
            status = writable_ ? operate_rw(req, reply) : operate(req, reply);
            if (status == PlatformRoot::uncertain) {
                hostdrv_diag_report("HD_OPERATION_UNCERTAIN", HD_UNCERTAIN);
                revoke();
                return HD_UNCERTAIN;
            }
#else
            status = operate(req, reply);
#endif
        }
        break;
    }
    if (status) {
        switch (req[HD_OPCODE]) {
        case HD_STAT: case HD_OPEN: case HD_OPEN_ACTION: case HD_FIND_FIRST: case HD_FIND_NEXT:
            reason = "HD_LOOKUP_REFUSED";
            break;
        }
        // End of enumeration is normal, not a failed install or lookup.
        if (!(status == 18 && (req[HD_OPCODE] == HD_FIND_NEXT || req[HD_OPCODE] == HD_FIND_FIRST))) {
            hostdrv_diag_report(reason, status);
        }
        hostdrv_response_init(reply, req, status);
    }
    hostdrv_diag_clear();
    return HD_COMPLETED;
}

void Service::find_result(const Result &result, std::uint8_t *reply) {
    std::memcpy(reply + HD_SIZE, result.data(), 10);
    const auto width = hostdrv_get16(reply + HD_CAPACITY);
    std::memcpy(reply + HD_HEADER, result.data() + 10, width);
    hostdrv_put16(reply + HD_OUTPUT, width);
}

unsigned Service::operate(const std::uint8_t *req, std::uint8_t *reply) {
    const auto token = hostdrv_get32(req + HD_TOKEN);
    const auto offset = hostdrv_get32(req + HD_OFFSET);
    const auto options = hostdrv_get16(req + HD_OPTIONS);
    const auto *payload = reinterpret_cast<const char *>(req + HD_HEADER);
    const std::string_view path(payload, hostdrv_get16(req + HD_PATH));
    Namespace::Item item;

    switch (req[HD_OPCODE]) {
    case HD_STAT: {
        const auto status = names_->stat(path, item);
        if (status) {
            return status;
        }
        return dos_metadata(reply + HD_SIZE, item.info, item.hidden, writable_) ? 0 : 31;
    }
    case HD_SPACE: {
        std::uint64_t bytes;
        if (!names_->capacity(bytes)) {
            return 31;
        }
        hostdrv_put32(reply + HD_HEADER, static_cast<std::uint32_t>(bytes));
        hostdrv_put32(reply + HD_HEADER + 4, static_cast<std::uint32_t>(bytes >> 32));
        hostdrv_put16(reply + HD_OUTPUT, 16);
        return 0;
    }
    case HD_OPEN: {
        if (options & 7) {
            return 5;
        }
        if (files_.size() >= max_files || marks_.serial == serial_max || next_token_ == token_max) {
            return 4;
        }
        std::optional<PlatformRoot::Handle> handle;
        const auto status = names_->open(path, handle, item);
        if (status) {
            return status;
        }
        // Compatibility read and deny-write permit other readers. Deny-all
        // and deny-read conflict in either direction, including via aliases.
        const auto share = options >> 4;
        const bool denies_read = share == 1 || share == 3;
        for (const auto &active : files_) {
            if (!denies_read && !active.second.denies_read) {
                continue;
            }
            const auto match = active.second.handle->same_object(*handle);
            if (match.match == Identity::error) {
                return match.reason == EMFILE || match.reason == ENFILE || match.reason == ENOMEM ? 4 : 31;
            }
            if (match.match == Identity::same) {
                return 32;
            }
        }
        if (!dos_metadata(reply + HD_SIZE, item.info, item.hidden)) {
            return 31;
        }
        files_.emplace(next_token_ + 1, File{std::move(*handle), item.hidden, denies_read});
        hostdrv_put32(reply + HD_TOKEN, ++next_token_);
        hostdrv_put16(reply + HD_SERIAL, ++marks_.serial);
        return 0;
    }
    case HD_CLOSE:
    case HD_READ:
    case HD_FSTAT: {
        const auto file = files_.find(token);
        if (file == files_.end()) {
            return 6;
        }
        if (req[HD_OPCODE] == HD_CLOSE) {
            const bool closed = file->second.handle->close_checked();
            files_.erase(file);
            return closed ? 0 : 31;
        }
        if (req[HD_OPCODE] == HD_FSTAT) {
            HostMetadata st {};
            return file->second.handle->metadata(st) && dos_metadata(reply + HD_SIZE, st, file->second.hidden)
                       ? 0 : 31;
        }
        std::uint16_t actual;
        if (!PlatformRoot::read(*file->second.handle, offset, reply + HD_HEADER,
                             hostdrv_get16(req + HD_COUNT), actual)) {
            return 31;
        }
        hostdrv_put16(reply + HD_ACTUAL, actual);
        hostdrv_put16(reply + HD_OUTPUT, actual);
        return 0;
    }
    case HD_FIND_FIRST: {
        const std::string_view pattern(payload + path.size(), 11);
        if (hostdrv_get16(req + HD_CAPACITY) != (minix_names_ ? HD_MINIX_NAME : 11) ||
            (!minix_names_ && !valid_template(pattern))) {
            return 31;
        }
        std::vector<Namespace::Item> items;
        const auto status = names_->list(path, items);
        if (status) {
            return status;
        }
        Snapshot found;
        for (const auto &entry : items) {
            const auto attr = attributes(entry.info, entry.hidden, writable_);
            if ((options & 0x1e) == 8 || (attr & 0x16 & ~options) || (!minix_names_ && !matches(entry.name, pattern))) {
                continue;
            }
            Result result{};
            if (!dos_metadata(result.data(), entry.info, entry.hidden, writable_)) {
                return 31;
            }
            std::memcpy(result.data() + 10, entry.name.data(), entry.name.size());
            found.push_back(result);
        }
        if (found.empty()) {
            return 18;
        }
        if (next_token_ == token_max) {
            return 31;
        }
        // Commit first (the only allocating operation below), then evict.
        const auto added = searches_.emplace(next_token_ + 1, std::move(found)).first;
        if (searches_.size() > max_searches) {
            searches_.erase(searches_.begin());
        }
        hostdrv_put32(reply + HD_TOKEN, ++next_token_);
        find_result(added->second.front(), reply);
        return 0;
    }
    case HD_FIND_NEXT:
    case HD_FIND_RELEASE: {
        const auto search = searches_.find(token);
        if (search == searches_.end()) {
            return 18;
        }
        if (req[HD_OPCODE] == HD_FIND_RELEASE) {
            searches_.erase(search);
        } else {
            if (hostdrv_get16(req + HD_CAPACITY) != (minix_names_ ? HD_MINIX_NAME : 11)) return 31;
            if (offset >= search->second.size()) {
                return 18;
            }
            find_result(search->second[offset], reply);
        }
        return 0;
    }
    default:
        return 1;
    }
}

#if defined(__linux__) || defined(_WIN32)
namespace {

bool visible_for(unsigned attr, unsigned mask) {
    return (mask & 0x1e) != 8 && !(attr & 0x16 & ~mask);
}

void put_capacity(std::uint8_t *out, std::uint64_t value) {
    hostdrv_put32(out, static_cast<std::uint32_t>(value));
    hostdrv_put32(out + 4, static_cast<std::uint32_t>(value >> 32));
}

} // namespace

bool Service::identical(const HostMetadata &a, const HostMetadata &b) {
    return a.volume == b.volume && a.id == b.id;
}

bool Service::is_open(const HostMetadata &identity) const {
    return std::any_of(files_.begin(), files_.end(), [&](const auto &file) {
        return identical(file.second.identity, identity);
    });
}

bool Service::locked(const HostMetadata &identity, std::uint32_t token, std::uint32_t start,
                     std::uint32_t end) const {
    return start < end && std::any_of(locks_.begin(), locks_.end(), [&](const auto &lock) {
        if (!lock.token || lock.token == token || lock.start >= end || lock.end <= start) {
            return false;
        }
        const auto active = files_.find(lock.token);
        return active != files_.end() && identical(active->second.identity, identity);
    });
}

unsigned Service::flush(File &file, bool consume_deferred) {
    const auto deferred = file.deferred;
    if (consume_deferred) {
        file.deferred = 0;
    }
    if (file.dirty) {
        file.sync_error = PlatformRoot::flush(*file.handle);
        file.dirty = file.sync_error != 0;
#ifdef _WIN32
        if (!file.dirty) file.time_dirty = false;
    } else if (file.time_dirty) {
        // Time-only sync is best effort and does not become a data error.
        file.time_dirty = PlatformRoot::flush(*file.handle) != 0;
#endif
    }
    return deferred ? deferred : file.sync_error;
}

unsigned Service::live_metadata(const File &file, HostMetadata &info) {
    if (const auto error = PlatformRoot::metadata_rw(*file.handle, info)) {
        return error;
    }
    return !info.directory && identical(file.identity, info) ? 0 : 5;
}

unsigned Service::open_rw(const std::uint8_t *req, std::uint8_t *reply) {
    const auto path_len = hostdrv_get16(req + HD_PATH);
    const std::string_view path(reinterpret_cast<const char *>(req + HD_HEADER), path_len);
    const bool extended = req[HD_OPCODE] == HD_OPEN_ACTION;
    const unsigned action = extended ? req[HD_HEADER + path_len] : 1;
    const auto attr = hostdrv_get16(req + HD_ATTR);
    const auto options = hostdrv_get16(req + HD_OPTIONS);
    const unsigned access = options & 7, share = options >> 4;
    const bool reads = access != 1, writes = access != 0;
    const bool deny_read = share == 1 || share == 3 || (!share && writes);
    const bool deny_write = share == 1 || share == 2 || !share;
    if (files_.size() >= max_files || marks_.serial == serial_max || next_token_ == token_max) {
        return 4;
    }
    Namespace::Target target;
    if (const auto error = names_->target_for(path, target)) {
        return error;
    }
    const auto *entry = target.entry();
    const unsigned done = entry ? ((action & 0xf) == 2 ? 3 : 1) : 2;
    if (entry && !(action & 0xf)) {
        return 80;
    }
    if (!entry && !(action & 0x10)) {
        return 2;
    }

    // Reserve the token's node before any create/truncate, but publish only on success.
    decltype(files_) pending;
    auto &file = pending.try_emplace(next_token_ + 1).first->second;
    file.access = access;
    file.denies_read = deny_read;
    file.denies_write = deny_write;
    if (!entry) {
        const unsigned collision = action == 0x10 ? 80 : 5;
        auto raw = minix_names_ ? std::optional<std::string>(target.spelling) : host_spelling(target.spelling);
        auto name = raw ? (minix_names_ ? minix_name(*raw) : host_name(*raw)) : std::nullopt;
#ifdef _WIN32
        constexpr auto create_mask = PlatformRoot::file_attributes;
#else
        constexpr auto create_mask = 0x21u;
#endif
        if ((attr & ~create_mask) || !name || !name->folded || name->native != target.key) {
            return 5;
        }
        if (target.dir->entries.count(target.key) || Namespace::collision(target, *name->folded, nullptr)) {
            return collision;
        }
        if (!names_->room_for_binding()) {
            return 4;
        }
        decltype(target.dir->entries) reserved;
        reserved.try_emplace(target.key);
        std::optional<PlatformRoot::Handle> pin;
        const auto error = PlatformRoot::create(*target.parent, *raw, access,
#ifdef _WIN32
                                                attr,
#else
                                                attr & 1,
#endif
                                                file.handle, pin);
        if (error) {
            return error == 80 ? collision : error;
        }
        if (!Namespace::rw_metadata(*file.handle, file.identity) ||
            !dos_metadata(reply + HD_SIZE, file.identity, false, true)) {
            return PlatformRoot::uncertain;
        }
        reserved.begin()->second.emplace(Namespace::Entry{
            std::move(*raw), std::move(name->folded), std::move(*pin), file.identity});
        target.dir->entries.insert(reserved.extract(reserved.begin()));
        ++names_->issued_;
    } else {
        if (entry->info.directory) {
            return 5;
        }
        file.hidden = PlatformRoot::hidden(entry->info, entry->raw);
#ifdef _WIN32
        if (done == 3 && (!writes || (attr & ~PlatformRoot::file_attributes))) {
#else
        if (done == 3 && (!writes || (attr & ~0x23u) || ((attr & 2) && !file.hidden))) {
#endif
            return 5;
        }
        for (const auto &active : files_) {
            const auto &other = active.second;
            if (identical(entry->info, other.identity) &&
                ((reads && other.denies_read) || (writes && other.denies_write) ||
                 (deny_read && other.access != 1) || (deny_write && other.access != 0))) {
                return 32;
            }
        }
        unsigned open_error;
        file.handle = PlatformRoot::checked_file(*target.parent, entry->raw, entry->pin, access, open_error);
        if (!file.handle) {
            return open_error;
        }
        if (const auto error = PlatformRoot::metadata_rw(*file.handle, file.identity)) {
            return error;
        }
        if (done == 3) {
            if (locked(file.identity, 0, 0, file.identity.size)) {
                return 33;
            }
#ifdef _WIN32
            const bool changed_attributes = ((file.identity.attributes ^ attr) & PlatformRoot::file_attributes) != 0;
            if (changed_attributes && is_open(file.identity)) {
                return 5;
            }
#else
            const bool set_readonly = attr & 1;
            if (set_readonly) {
                if (is_open(file.identity)) {
                    return 5;
                }
                if (const auto error = PlatformRoot::check_set_readonly(*file.handle)) {
                    return error;
                }
            }
#endif
            if (const auto error = PlatformRoot::set_length(*file.handle, 0)) {
                return error;
            }
#ifdef _WIN32
            if ((changed_attributes && PlatformRoot::set_attributes(*file.handle, attr)) ||
                PlatformRoot::flush(*file.handle) || !Namespace::rw_metadata(*file.handle, file.identity)) {
                return PlatformRoot::uncertain;
            }
            file.hidden = PlatformRoot::hidden(file.identity, entry->raw);
            if (!dos_metadata(reply + HD_SIZE, file.identity, file.hidden, true)) {
#else
            if ((set_readonly && PlatformRoot::set_readonly(*file.handle, true)) || PlatformRoot::flush(*file.handle) ||
                !Namespace::rw_metadata(*file.handle, file.identity) ||
                !dos_metadata(reply + HD_SIZE, file.identity, file.hidden, true)) {
#endif
                return PlatformRoot::uncertain;
            }
        } else if (!dos_metadata(reply + HD_SIZE, file.identity, file.hidden, true)) {
            return 31;
        }
    }
#ifdef _WIN32
    file.handle->retain_parent(std::move(*target.parent));
#endif
    files_.insert(pending.extract(pending.begin()));
    hostdrv_put32(reply + HD_TOKEN, ++next_token_);
    hostdrv_put16(reply + HD_SERIAL, ++marks_.serial);
    if (extended) {
        reply[HD_HEADER] = static_cast<std::uint8_t>(done);
        hostdrv_put16(reply + HD_OUTPUT, 1);
    }
    return 0;
}

unsigned Service::namespace_rw(const std::uint8_t *req) {
    const auto op = req[HD_OPCODE];
    const auto *payload = reinterpret_cast<const char *>(req + HD_HEADER);
    const std::string_view path(payload, hostdrv_get16(req + HD_PATH));
    const std::string_view path2(payload + path.size(), hostdrv_get16(req + HD_PATH2));
    const auto attr = hostdrv_get16(req + HD_ATTR);
    Namespace::Target src, dst;
    // Allocate retirement nodes up front, but only publish them on effect
    // or ambiguity. Unused reservations are discarded even on batch failure.
    std::set<DosName> pending;
    if (op == HD_RENAME && (!dos_path(path) || !dos_path(path2))) {
        return 5; // including wildcard rename, before either lookup
    }
    if (op == HD_UNLINK && hostdrv_get16(req + HD_OPTIONS)) {
        const std::string_view pattern(payload + path.size(), 11);
        if (!valid_template(pattern) || !dos_path(path)) {
            return 5;
        }
        if (const auto error = names_->parent_for(path, src)) {
            return error;
        }
        bool matched = false;
        std::vector<const DosName *> batch;
        for (const auto &binding : src.dir->entries) {
            if (!binding.second || !matches(binding.first, pattern)) {
                continue;
            }
            const auto &entry = *binding.second;
            if (!visible_for(attributes(entry.info, PlatformRoot::hidden(entry.info, entry.raw), true), attr)) {
                continue;
            }
            matched = true;
            if (!entry.info.directory && !(entry.info.attributes & 1) && !is_open(entry.info)) {
                if (!names_->reserve_retirement(*src.dir, binding.first, pending)) {
                    return 4;
                }
                batch.push_back(&binding.first);
            }
        }
        if (batch.empty()) {
            return matched ? 5 : 2;
        }
        bool deleted = false;
        for (const auto *key : batch) {
            const auto &entry = *src.dir->entries.find(*key)->second;
            const auto error = names_->root_.remove(*src.parent, entry.raw, entry.pin, false);
            if (!error || error == PlatformRoot::uncertain) {
                names_->retire(*src.dir, *key, pending);
            }
            if (error == 5) {
                continue;
            }
            if (error) {
                return error;
            }
            names_->free_binding(*src.dir, *key);
            deleted = true;
        }
        return deleted ? 0 : 5;
    }
    if (const auto error = names_->target_for(path, src)) {
        return error;
    }
    if (op == HD_RENAME) {
        if (const auto error = names_->target_for(path2, dst)) {
            return error;
        }
    }
    auto *entry = src.entry(); // both scans may have refreshed this directory
    if (op == HD_MKDIR || op == HD_RENAME) {
        const bool moving = op == HD_RENAME;
        if (moving && !entry) {
            return src.protected_keys.count(src.key) ? 5 : 2;
        }
        if (moving && entry->info.directory) {
            return 5;
        }
        if (moving && is_open(entry->info)) {
            return 32;
        }
        auto &dest = moving ? dst : src;
        const bool same = moving && src.dir == dst.dir && src.key == dst.key;
        auto raw = host_spelling(dest.spelling);
        auto name = raw ? host_name(*raw) : std::nullopt;
        if (!name || !name->folded || name->native != dest.key) {
            return 5;
        }
        if (same && (src.spelling == dst.spelling || *raw == entry->raw)) {
            return names_->root_.rename(*src.parent, entry->raw, entry->pin, *dst.parent, entry->raw);
        }
        if ((dest.dir->entries.count(dest.key) && !same) ||
            Namespace::collision(dest, *name->folded, same ? entry : nullptr) ||
            (same && name->folded != entry->folded)) {
            return 5;
        }
        if (!same && !names_->room_for_binding()) {
            return 4;
        }
        decltype(dest.dir->entries) reserved;
        if (!same) {
            reserved.try_emplace(dest.key);
        }
        if (moving) {
            if (!same && !names_->reserve_retirement(*src.dir, src.key, pending)) {
                return 4;
            }
            const auto error = names_->root_.rename(*src.parent, entry->raw, entry->pin, *dst.parent, *raw);
            if (!same && (!error || error == PlatformRoot::uncertain)) {
                names_->retire(*src.dir, src.key, pending);
            }
            if (error) {
                return error;
            }
            entry->raw = std::move(*raw);
            entry->folded = std::move(name->folded);
            if (!same) {
                reserved.begin()->second.emplace(std::move(*entry));
                dest.dir->entries.insert(reserved.extract(reserved.begin()));
                ++names_->issued_;
                names_->free_binding(*src.dir, src.key);
            }
        } else {
            std::optional<PlatformRoot::Handle> pin;
            if (const auto error = PlatformRoot::mkdir(*src.parent, *raw, pin)) {
                return error;
            }
            HostMetadata info {};
            if (!pin->metadata(info)) {
                return PlatformRoot::uncertain;
            }
            reserved.begin()->second.emplace(Namespace::Entry{
                std::move(*raw), std::move(name->folded), std::move(*pin), info});
            dest.dir->entries.insert(reserved.extract(reserved.begin()));
            ++names_->issued_;
        }
        return 0;
    }
    if (!entry) {
        return op == HD_UNLINK && src.protected_keys.count(src.key) ? 5 : 2;
    }
    if (op == HD_UNLINK && !visible_for(attributes(entry->info, PlatformRoot::hidden(entry->info, entry->raw), true), attr)) {
        return 2;
    }
    if (is_open(entry->info)) {
        return 5;
    }
    if (op == HD_SET_ATTR) {
#ifdef _WIN32
        if (entry->info.directory || (attr & ~PlatformRoot::file_attributes)) {
#else
        const auto fixed = attributes(entry->info, PlatformRoot::hidden(entry->info, entry->raw), true) & ~1u;
        if (entry->info.directory || (attr & ~1u) != fixed) {
#endif
            return 5;
        }
        unsigned open_error;
        auto file = PlatformRoot::checked_file(*src.parent, entry->raw, entry->pin, 0, open_error);
        if (!file) {
            return open_error;
        }
        HostMetadata info {};
        if (const auto error = PlatformRoot::metadata_rw(*file, info)) {
            return error;
        }
#ifdef _WIN32
        return ((info.attributes ^ attr) & PlatformRoot::file_attributes)
                   ? PlatformRoot::set_attributes(*file, attr) : 0;
#else
        if (((info.attributes ^ attr) & 1) == 0) {
            return 0;
        }
        if (const auto error = PlatformRoot::set_readonly(*file, attr & 1)) {
            return error;
        }
        return PlatformRoot::flush(*file) ? PlatformRoot::uncertain : 0;
#endif
    }
    if (!names_->reserve_retirement(*src.dir, src.key, pending)) {
        return 4;
    }
    const auto result = names_->root_.remove(*src.parent, entry->raw, entry->pin, op == HD_RMDIR);
    if (!result || result == PlatformRoot::uncertain) {
        names_->retire(*src.dir, src.key, pending);
    }
    if (!result) {
        names_->free_binding(*src.dir, src.key);
    }
    return result;
}

unsigned Service::operate_rw(const std::uint8_t *req, std::uint8_t *reply) {
    const auto token = hostdrv_get32(req + HD_TOKEN);
    const auto offset = hostdrv_get32(req + HD_OFFSET);
    const auto count = hostdrv_get16(req + HD_COUNT);
    const auto *payload = req + HD_HEADER;
    switch (req[HD_OPCODE]) {
    case HD_OPEN: case HD_OPEN_ACTION:
        return open_rw(req, reply);
    case HD_MKDIR: case HD_RMDIR: case HD_UNLINK: case HD_RENAME: case HD_SET_ATTR:
        return namespace_rw(req);
    case HD_REVOKE_RW:
        revoke();
        return 0;
    case HD_SPACE_RW: {
        std::uint64_t total, available;
        if (!names_->root_.capacity_rw(total, available)) {
            return 31;
        }
        put_capacity(reply + HD_HEADER, total);
        put_capacity(reply + HD_HEADER + 8, available);
        hostdrv_put16(reply + HD_OUTPUT, 16);
        return 0;
    }
    case HD_REAP_LOCKS: {
        const auto owner = hostdrv_get16(payload);
        if (!owner) {
            return 33;
        }
        for (auto &lock : locks_) {
            if (lock.owner == owner) {
                lock = {};
            }
        }
        return 0;
    }
    case HD_FLUSH:
        if (!token) {
            unsigned first = 0;
            for (auto &file : files_) {
                // DOS disk reset has no error return; leave deferred faults for commit/close.
                const auto error = flush(file.second, false);
                if (!first) {
                    first = error;
                }
            }
            return first;
        }
        break;
    case HD_CLOSE: case HD_READ: case HD_FSTAT: case HD_WRITE: case HD_SET_LENGTH: case HD_SET_TIME: case HD_LOCK_RANGE:
        break;
    default:
        return operate(req, reply);
    }
    const auto active = files_.find(token);
    if (active == files_.end()) {
        return 6;
    }
    auto &file = active->second;
    if (req[HD_OPCODE] == HD_CLOSE) {
        const auto error = flush(file);
        const bool closed = file.handle->close_checked();
        files_.erase(active);
        for (auto &lock : locks_) {
            if (lock.token == token) {
                lock = {};
            }
        }
        return error ? error : closed ? 0 : 31;
    }
    if (req[HD_OPCODE] == HD_FLUSH) {
        return flush(file);
    }
    if (req[HD_OPCODE] == HD_SET_TIME) {
        std::time_t time;
        HostMetadata info{};
        if (dos_civil_time(hostdrv_get16(req + HD_TIME), hostdrv_get16(req + HD_DATE), time) &&
            !live_metadata(file, info) && !PlatformRoot::set_mtime(*file.handle, time)) {
#ifdef _WIN32
            // NTFS read-access handles can set times but need not support flush.
            if (file.access) file.time_dirty = true;
#else
            file.dirty = true;
#endif
        } else if (!time_warning_logged_) {
            std::fputs("HOSTDRV: could not apply an explicit DOS timestamp\n", stderr);
            time_warning_logged_ = true;
        }
        return 0;
    }
    if (req[HD_OPCODE] == HD_LOCK_RANGE) {
        const auto start = hostdrv_get32(payload);
        const auto length = hostdrv_get32(payload + 4);
        const auto owner = hostdrv_get16(payload + 8);
        if (!owner || !length || std::uint64_t(start) + length > 0x7fffffff) {
            return 33;
        }
        const auto end = start + length;
        if (hostdrv_get16(req + HD_OPTIONS)) {
            for (auto &lock : locks_) {
                if (lock.token == token && lock.owner == owner && lock.start == start && lock.end == end) {
                    lock = {};
                    return 0;
                }
            }
            return 33;
        }
        if (locked(file.identity, 0, start, end)) {
            return 33;
        }
        for (auto &lock : locks_) {
            if (!lock.token) {
                lock = {token, start, end, owner};
                return 0;
            }
        }
        return 4;
    }
    HostMetadata info {};
    if (const auto error = live_metadata(file, info)) {
        return error;
    }
    const auto size = static_cast<std::uint32_t>(info.size);
    switch (req[HD_OPCODE]) {
    case HD_FSTAT:
        return dos_metadata(reply + HD_SIZE, info, file.hidden, true) ? 0 : 31;
    case HD_READ:
        if (file.access == 1) {
            return 12;
        }
        if (locked(info, token, offset, static_cast<std::uint32_t>(std::min<std::uint64_t>(0x7fffffff, std::uint64_t(offset) + count)))) {
            return 33;
        }
        return operate(req, reply);
    case HD_SET_LENGTH:
        if (!file.access) {
            return 12;
        }
        if (locked(info, token, std::min(offset, size), std::max(offset, size))) {
            return 33;
        }
        if (const auto error = PlatformRoot::set_length(*file.handle, offset)) {
            return error;
        }
        file.dirty = true;
        hostdrv_put32(reply + HD_SIZE, offset);
        return 0;
    case HD_WRITE: {
        if (!file.access) {
            return 12;
        }
        if (locked(info, token, std::min(offset, size), offset + count)) {
            return 33;
        }
        std::uint16_t actual;
        const auto terminal = PlatformRoot::write(*file.handle, offset, payload, count, actual);
        if (!actual) {
            return terminal;
        }
        file.dirty = true;
        if (terminal && terminal != 39 && !file.deferred) {
            file.deferred = terminal;
        }
        hostdrv_put32(reply + HD_SIZE, std::max(size, offset + actual));
        hostdrv_put16(reply + HD_ACTUAL, actual);
        hostdrv_put16(reply + HD_OUTPUT, 2);
        hostdrv_put16(reply + HD_HEADER, static_cast<std::uint16_t>(terminal));
        return 0;
    }
    default:
        return 1;
    }
}
#endif

} // namespace hostdrv
