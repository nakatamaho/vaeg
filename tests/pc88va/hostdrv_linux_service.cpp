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

#include "io/hostdrv_lifecycle.h"

extern "C" {
#include "io/hostdrv_wire.h"
}

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>

namespace {
namespace fs = std::filesystem;
struct Scratch {
    fs::path path;
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

void check(bool pass, const char *code) {
    if (!pass) {
        std::cerr << "HD_SERVICE_" << code << '\n';
        std::exit(1);
    }
}

struct Exchange {
    hostdrv::Service service;
    std::array<std::uint8_t, HD_PACKET> packet{};
    std::uint32_t generation = 0;
    std::uint16_t seq = 0;
    int busy = 0;
    bool exact = false;

    unsigned call(unsigned op, std::string_view path = {}, unsigned options = 0,
                  std::uint32_t token = 0, std::uint32_t offset = 0) {
        packet.fill(0);
        memcpy(packet.data(), "HDR1", 4);
        packet[HD_VERSION] = 1;
        packet[HD_OPCODE] = op;
        hostdrv_put16(packet.data() + HD_SEQUENCE, ++seq);
        hostdrv_put32(packet.data() + HD_GENERATION, op == HD_QUERY ? 0 : generation);
        hostdrv_put32(packet.data() + HD_TOKEN, token);
        hostdrv_put32(packet.data() + HD_OFFSET, offset);
        hostdrv_put16(packet.data() + HD_OPTIONS, options);
        hostdrv_put16(packet.data() + HD_PATH, path.size());
        unsigned input = path.size(), capacity = 0;
        if (!path.empty()) {
            memcpy(packet.data() + HD_HEADER, path.data(), path.size());
        }
        if (op == HD_FIND_FIRST && !exact) {
            memcpy(packet.data() + HD_HEADER + input, "???????????", 11);
            input += 11;
        }
        if (op == HD_FIND_FIRST || op == HD_FIND_NEXT) {
            capacity = exact ? HD_MINIX_NAME : 11;
        } else if (op == HD_SPACE) {
            capacity = 16;
        } else if (op == HD_READ) {
            capacity = 8;
            hostdrv_put16(packet.data() + HD_COUNT, capacity);
        }
        switch (op) {
        case HD_WRITE:
            input = 1;
            capacity = 2;
            hostdrv_put16(packet.data() + HD_COUNT, 1);
            packet[HD_HEADER] = 'Z';
            break;
        case HD_LOCK_RANGE:
            input = 10;
            hostdrv_put32(packet.data() + HD_HEADER + 4, 1);
            hostdrv_put16(packet.data() + HD_HEADER + 8, 1);
            break;
        case HD_REAP_LOCKS:
            input = 2;
            hostdrv_put16(packet.data() + HD_HEADER, 1);
            break;
        case HD_SPACE_RW:
            capacity = 16;
            break;
        case HD_OPEN_ACTION:
            packet[HD_HEADER + input++] = 0x12;
            capacity = 1;
            break;
        case HD_RENAME:
            packet[HD_HEADER + input++] = 'Q';
            hostdrv_put16(packet.data() + HD_PATH2, 1);
            break;
        case HD_SET_TIME:
            hostdrv_put16(packet.data() + HD_DATE, 0x2821);
            break;
        default:
            break;
        }
        hostdrv_put16(packet.data() + HD_INPUT, input);
        hostdrv_put16(packet.data() + HD_CAPACITY, capacity);
        const auto request = packet;
        const auto result = hostdrv_exchange(&busy, packet.data(), service.dispatch, &service);
        if (op >= HD_WRITE) {
            check(hostdrv_request_valid(request.data()), "RW_FIXTURE_INVALID");
            check(result == (HD_REPLY_BASE | HD_BAD_PACKET), "RW_OPCODE_ACCEPTED_ON_RO");
            check(packet == request && !busy, "RO_REJECTION_WROTE_RAM_OR_LEFT_BUSY");
            return 0x100 + HD_BAD_PACKET;
        }
        if (result == HD_REPLY_BASE + HD_BUSY) {
            check(packet == request, "BUSY_WROTE_RAM");
            return 0x100 + HD_BUSY;
        }
        check(hostdrv_response_valid(result, request.data(), packet.data()), "RESPONSE_CONTRACT");
        return word(HD_STATUS);
    }
    std::uint16_t word(unsigned offset) const { return hostdrv_get16(packet.data() + offset); }
    std::uint32_t dword(unsigned offset) const { return hostdrv_get32(packet.data() + offset); }
    std::string_view payload() const {
        return {reinterpret_cast<const char *>(packet.data() + HD_HEADER), word(HD_OUTPUT)};
    }
};
}

int main() {
    char pattern[] = "./hostdrv-service-XXXXXX";
    check(mkdtemp(pattern) != nullptr, "SCRATCH");
    const Scratch scratch{pattern};
    const auto root = scratch.path / "root";
    check(fs::create_directories(root / "dir"), "ROOT");
    std::ofstream(root / "A.TXT") << "abcdef";
    std::ofstream(root / "B.TXT") << "before";
    std::ofstream(root / ".hidden") << "hidden";
    check(setenv("TZ", "UTC0", 1) == 0, "TZ");
    const struct timespec timestamp[2]{{946684803, 0}, {946684803, 0}};
    check(utimensat(AT_FDCWD, (root / "A.TXT").c_str(), timestamp, 0) == 0, "TIME_SETUP");

    {
        const auto share = scratch.path / "minix";
        check(fs::create_directory(share), "MINIX_ROOT");
        const std::set<std::string> expected{".profile", "Makefile", "makefile", "foo.tar.gz",
                                             "abcdefghij.txt", "My Test", "winchester.c"};
        for (const auto &leaf : expected) std::ofstream(share / leaf) << "test";
        std::ofstream(share / "abcdefghij.txtX") << "hidden";
        Exchange m;
        m.exact = true;
        check(m.service.enable(share.string(), false, hostdrv::Service::OfferReset::remount, true) &&
              m.call(HD_QUERY) == 0 && m.word(HD_CAPS) == (HD_CAP_RO | HD_CAP_MINIX), "MINIX_QUERY");
        m.generation = m.dword(HD_GENERATION);
        check(m.call(HD_ATTACH) == 21 && m.call(HD_ATTACH, {}, HD_MINIX_NAME) == 0, "MINIX_ATTACH");
        for (const auto &leaf : expected) check(m.call(HD_STAT, leaf) == 0, "MINIX_STAT");
        check(m.call(HD_STAT, "MAKEFILE") == 2 && m.call(HD_STAT, "abcdefghij.txtX") != 0 &&
              m.call(HD_STAT, "..\\A.TXT") != 0 && m.call(HD_STAT, "a/b") != 0, "MINIX_INVALID");
        check(m.call(HD_FIND_FIRST, {}, 0x16) == 0, "MINIX_FIND");
        auto token = m.dword(HD_TOKEN);
        std::set<std::string> seen;
        unsigned index = 0;
        do {
            auto entry = m.payload();
            check(entry.size() == HD_MINIX_NAME, "MINIX_RECORD_SIZE");
            seen.emplace(entry.substr(0, entry.find('\0')));
        } while (!m.call(HD_FIND_NEXT, {}, 0, token, ++index));
        check(seen == expected && index == expected.size(), "MINIX_ENUMERATION");
        // A host save by rename puts a new file under a known name.
        const auto replace = [&](const std::string &text) {
            std::ofstream(share / ".save") << text;
            fs::rename(share / ".save", share / "Makefile");
        };
        replace("replaced");
        check(m.call(HD_STAT, "Makefile") == 0 && m.dword(HD_SIZE) == 8, "MINIX_REPLACED");
        fs::remove(share / "Makefile");
        check(m.call(HD_STAT, "Makefile") == 2, "MINIX_REMOVED");
        replace("again");
        check(m.call(HD_STAT, "Makefile") == 0 && m.dword(HD_SIZE) == 5, "MINIX_RECREATED");
        // Names that are gone do not use up the binding limit (8192).
        for (unsigned round = 0; round < 3; ++round) {
            const auto name = [&](unsigned i) { return share / ("n" + std::to_string(round * 3000 + i)); };
            for (unsigned i = 0; i < 3000; ++i) std::ofstream(name(i)) << "x";
            check(m.call(HD_STAT, "Makefile") == 0, "MINIX_CHURN");
            for (unsigned i = 0; i < 3000; ++i) fs::remove(name(i));
        }
        check(m.call(HD_FIND_RELEASE, {}, 0, token) == 0 && m.call(HD_DETACH) == 0 &&
              m.call(HD_UNREGISTER) == 0, "MINIX_DETACH");
    }
    for (bool writable : {false, true}) {
        Exchange probe;
        check(probe.service.enable(root.string(), writable, hostdrv::Service::OfferReset::remount) &&
              probe.call(HD_QUERY) == 0, "REMOUNT_SETUP");
        probe.generation = probe.dword(HD_GENERATION);
        const auto caps = probe.word(HD_CAPS);
        check(probe.call(HD_ATTACH) == 0 && probe.call(HD_DETACH) == 0 &&
              probe.call(HD_UNREGISTER) == 0, "REMOUNT_RELEASE");
        check(probe.call(HD_ATTACH) == 21 && probe.call(HD_QUERY) == 0 &&
              probe.word(HD_CAPS) == caps && probe.dword(HD_GENERATION) > probe.generation, "REMOUNT_FRESH");
        probe.generation = probe.dword(HD_GENERATION);
        check(probe.call(HD_ATTACH) == 0 && probe.call(HD_STAT, "A.TXT") == 0, "REMOUNT_READ");
        probe.service.revoke();
        check(probe.call(HD_UNREGISTER) == 0 && probe.call(HD_QUERY) == 21, "REMOUNT_REVOKED");
    }

    Exchange x;
    check(x.service.bind_lifecycle(), "BIND_LIFECYCLE");
    check(x.call(HD_QUERY) == 21 && x.service.enable(root.string()) && x.call(HD_QUERY) == 0, "QUERY");
    check(x.word(HD_CAPS) == HD_CAP_RO, "CAP_READONLY");
    x.generation = x.dword(HD_GENERATION);
    check(x.call(HD_STAT, "A.TXT") == 21 && x.call(HD_ATTACH) == 0 && x.service.guarded(), "ATTACH");
    check(x.call(HD_ATTACH) == 0x100 + HD_BUSY && !x.service.load_uninstalled({100, 100}), "RESIDENT_GUARD");
    check(x.call(HD_STAT) == 0 && x.word(HD_ATTR) == 0x11 && x.dword(HD_SIZE) == 0, "ROOT_METADATA");
    check(x.call(HD_STAT, "A.TXT") == 0 && x.word(HD_ATTR) == 0x21 && x.word(HD_DATE) == 0x2821 &&
              x.word(HD_TIME) == 1, "LOCAL_DOS_TIME");
    check(x.call(HD_SPACE) == 0 && x.payload().size() == 16 && x.payload().substr(8) == std::string(8, 0),
          "SPACE_READONLY");
    check(x.call(HD_OPEN, "A.TXT", 1) == 5, "DENY_WRITE");
    check(x.call(HD_OPEN, "A.TXT", 0x10) == 0, "OPEN_EXCLUSIVE");
    const auto file = x.dword(HD_TOKEN);
    const auto serial = x.word(HD_SERIAL);
    for (unsigned op = HD_WRITE; op <= HD_REVOKE_RW; ++op) {
        const bool path_op = op == HD_OPEN_ACTION || (op >= HD_MKDIR && op <= HD_SET_ATTR);
        const bool file_op = op == HD_WRITE || op == HD_SET_LENGTH || op == HD_FLUSH ||
                             op == HD_SET_TIME || op == HD_LOCK_RANGE;
        x.call(op, path_op ? "A.TXT" : "", 0, file_op ? file : 0);
    }
    check(x.service.guarded() && x.call(HD_READ, {}, 0, file) == 0 && x.payload() == "abcdef",
          "RO_REJECTION_CHANGED_SESSION_OR_DATA");
    check(x.call(HD_OPEN, "A.TXT") == 32, "SHARING");
    check(x.call(HD_READ, {}, 0, file, 2) == 0 && x.payload() == "cdef", "POSITIONED_READ");
    check(x.call(HD_READ, {}, 0, file, 6) == 0 && x.payload().empty(), "EOF");
    fs::rename(root / "A.TXT", scratch.path / "moved");
    check(x.call(HD_STAT, "A.TXT") == 2 && x.call(HD_FSTAT, {}, 0, file) == 0 && x.dword(HD_SIZE) == 6,
          "PINNED_FSTAT");
    std::ofstream(root / "C.TXT") << "new";
    check(x.call(HD_FIND_FIRST, {}, 0x08) == 18, "NO_VOLUME_LABEL");
    check(x.call(HD_FIND_FIRST) == 0 && x.payload() == "B       TXT", "FIRST_FILTER_SORT");
    const auto search = x.dword(HD_TOKEN);
    check(x.call(HD_CLOSE, {}, 0, search) == 6, "TYPED_FILE_TOKEN");
    check(fs::remove(root / "C.TXT"), "REMOVE_AFTER_SNAPSHOT");
    check(x.call(HD_FIND_NEXT, {}, 0, search, 1) == 0 && x.payload() == "C       TXT" &&
              x.call(HD_FIND_NEXT, {}, 0, search, 2) == 18 &&
              x.call(HD_FIND_NEXT, {}, 0, search, 1) == 0 && x.payload() == "C       TXT", "REPLAY_AFTER_EOF");
    for (unsigned i = 0; i < 32; ++i) {
        check(x.call(HD_FIND_FIRST) == 0 && x.payload() == "B       TXT", "NEW_SNAPSHOT");
    }
    check(x.call(HD_FIND_NEXT, {}, 0, search, 1) == 18, "OLDEST_EVICTION");
    check(x.call(HD_DETACH) == 0x100 + HD_BUSY, "DETACH_BUSY");
    check(x.call(HD_CLOSE, {}, 0, file) == 0 && x.call(HD_CLOSE, {}, 0, file) == 6, "RETIRE_FILE");
    hostdrv_reset(0);
    check(hostdrv_state_guarded() && x.service.guarded() && x.call(HD_QUERY) == 21 && x.call(HD_FSTAT, {}, 0, file) == 21 &&
              x.call(HD_ATTACH) == 0x100 + HD_BUSY && x.call(HD_UNREGISTER) == 0, "REVOKE_AND_UNREGISTER");
    check(x.service.enable(root.string()) && x.call(HD_QUERY) == 0 && x.dword(HD_GENERATION) > x.generation,
          "FRESH_GENERATION");
    const auto next_generation = x.dword(HD_GENERATION);
    check(x.call(HD_ATTACH) == 21, "STALE_ATTACH");
    x.generation = next_generation;
    check(x.call(HD_ATTACH) == 0, "REATTACH_FRESH");
    std::vector<std::uint32_t> files;
    for (unsigned i = 0; i < 64; ++i) {
        check(x.call(HD_OPEN, "B.TXT", 0x20) == 0 && x.word(HD_SERIAL) > serial, "FRESH_SERIAL");
        files.push_back(x.dword(HD_TOKEN));
    }
    check(x.call(HD_OPEN, "B.TXT") == 4, "HANDLE_CAP");
    for (auto id : files) {
        check(x.call(HD_CLOSE, {}, 0, id) == 0, "DRAIN_HANDLE");
    }
    check(x.call(HD_FIND_FIRST, {}, 0x12) == 0 && x.payload() == "B       TXT", "SEARCH_TO_RELEASE");
    const auto release = x.dword(HD_TOKEN);
    check(x.call(HD_FIND_RELEASE, {}, 0, release) == 0 && x.call(HD_FIND_RELEASE, {}, 0, release) == 18,
          "RELEASE_SEARCH");
    check(x.call(HD_DETACH) == 0 && x.service.guarded() && x.call(HD_UNREGISTER) == 0, "NORMAL_TEARDOWN");
    check(x.service.load_uninstalled({1, 1}) && x.service.marks().generation == x.generation &&
              x.service.marks().serial > serial, "MARKS_NO_ROLLBACK");
    check(x.service.load_uninstalled({0, 65534}) && x.service.enable(root.string()) && x.call(HD_QUERY) == 0,
          "SERIAL_LIMIT_SETUP");
    x.generation = x.dword(HD_GENERATION);
    check(x.call(HD_ATTACH) == 0 && x.call(HD_OPEN, "B.TXT") == 0 && x.word(HD_SERIAL) == 65535,
          "FINAL_NONZERO_SERIAL");
    check(x.call(HD_CLOSE, {}, 0, x.dword(HD_TOKEN)) == 0 && x.call(HD_OPEN, "B.TXT") == 4,
          "SERIAL_EXHAUSTION");
    hostdrv_reset(1);
    check(!hostdrv_state_guarded() && !x.service.guarded() && x.call(HD_QUERY) == 21,
          "DISCARD_IMAGE");
    check(x.service.enable(root.string()), "PENDING_GRANT");
    hostdrv_load_uninstalled({x.generation + 2, 0});
    auto marks = hostdrv_get_marks();
    check(x.call(HD_QUERY) == 21 && marks.generation == x.generation + 2 && marks.serial == 65535,
          "LOAD_REVOKES_AND_MERGES");
    check(x.service.load_uninstalled({std::numeric_limits<std::uint32_t>::max(), 65535}) &&
              !x.service.enable(root.string()), "GENERATION_EXHAUSTION");
    check(hostdrv_bind_lifecycle(nullptr, nullptr), "UNBIND_LIFECYCLE");
}
