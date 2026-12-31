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
#ifndef VAEG_HOSTDRV_SERVICE_H
#define VAEG_HOSTDRV_SERVICE_H

#include "hostdrv_namespace.h"

#include <array>

namespace hostdrv {

// Emulator-thread service. Does not install the transport or observe guest RAM.
class Service {
public:
    struct Marks {
        std::uint32_t generation = 0;
        std::uint16_t serial = 0;
    };

    // Bind before enable; caller must unbind before destroying this service.
    enum class OfferReset { revoke, retain_uninstalled, remount };

    bool bind_lifecycle();
    bool enable(const std::string &path, bool writable = false, OfferReset reset = OfferReset::revoke,
                bool minix_names = false);
    void revoke();
    // Caller must prove the prior DOS image and its references were discarded.
    void discard_dos_image();
    bool guarded() const { return installation_ != 0; }
    bool offered() const { return names_.has_value(); }
    bool writable() const { return writable_; }
    Marks marks() const { return marks_; }
    bool load_uninstalled(Marks saved);
    static unsigned dispatch(void *context, const std::uint8_t *request, std::uint8_t *reply);

private:
    void reset(bool discarded);

    struct File {
        std::optional<PlatformRoot::Handle> handle;
        bool hidden = false;
        bool denies_read = false;
#if defined(__linux__) || defined(_WIN32)
        HostMetadata identity {};
        unsigned access = 0;
        bool denies_write = false;
        bool dirty = false;
#ifdef _WIN32
        bool time_dirty = false;
#endif
        unsigned deferred = 0;
        unsigned sync_error = 0;
#endif
    };
    using Result = std::array<std::uint8_t, 24>; // metadata (10), name (11 or 14)
    using Snapshot = std::vector<Result>;

    unsigned execute(const std::uint8_t *request, std::uint8_t *reply);
    unsigned operate(const std::uint8_t *request, std::uint8_t *reply);
#if defined(__linux__) || defined(_WIN32)
    struct Lock {
        std::uint32_t token = 0, start = 0, end = 0;
        std::uint16_t owner = 0;
    };
    std::array<Lock, 256> locks_ {};
    static bool identical(const HostMetadata &a, const HostMetadata &b);
    bool is_open(const HostMetadata &identity) const;
    bool locked(const HostMetadata &identity, std::uint32_t token, std::uint32_t start, std::uint32_t end) const;
    static unsigned flush(File &file, bool consume_deferred = true);
    static unsigned live_metadata(const File &file, HostMetadata &info);
    unsigned open_rw(const std::uint8_t *req, std::uint8_t *reply);
    unsigned namespace_rw(const std::uint8_t *req);
    unsigned operate_rw(const std::uint8_t *req, std::uint8_t *reply);
#endif
    static void find_result(const Result &result, std::uint8_t *reply);
    std::optional<Namespace> names_;
    std::map<std::uint32_t, File> files_;
    std::map<std::uint32_t, Snapshot> searches_;
    Marks marks_;
    std::uint32_t installation_ = 0;
    std::uint32_t next_token_ = 0;
    bool attached_ = false;
    bool writable_ = false;
    bool minix_names_ = false;
    OfferReset offer_reset_ = OfferReset::revoke;
    bool time_warning_logged_ = false;
};

} // namespace hostdrv
#endif
