/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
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

#include "cpu/z80_compat_cpu.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr unsigned kTrack = 4096, kSector = 256, kPayload = 12 * kSector;
constexpr unsigned kResult = 13 * kSector, kLog = 14 * kTrack;
constexpr unsigned kTitle = 0xf3c8, kIdent = 0xf440, kStatus = 0xf788;
constexpr unsigned kTextRows = 20, kTextColumns = 80, kTextPitch = 120;

void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

struct TestFailure final : std::runtime_error {
    const char *code;
    TestFailure(const char *code_, const char *detail) : std::runtime_error(detail), code(code_) {}
};

void check(bool condition, const char *code, const char *detail) {
    if (!condition) throw TestFailure(code, detail);
}

void protocol(bool condition, const char *message) {
    check(condition, "Z80DIAG_PPI_PROTOCOL", message);
}

void display(bool condition, const char *message) {
    check(condition, "Z80DIAG_DISPLAY_RESTART", message);
}

// Low eight bits of the port address, in the required order (15 kHz).
constexpr std::array<unsigned, 2> kDisplayWrites[] = {
    {0x53, 0x00}, {0x31, 0x03}, {0x30, 0x23}, {0x40, 0x19},
    {0x51, 0x00}, {0x68, 0xa0}, {0x64, 0xc8}, {0x64, 0xf3},
    {0x65, 0x5f}, {0x65, 0x89}, {0x50, 0xce}, {0x50, 0x93},
    {0x50, 0x69}, {0x50, 0xbe}, {0x50, 0x13}, {0x51, 0x43},
    {0x68, 0xe4}, {0x51, 0x20}, {0x40, 0x11}, {0x51, 0x80},
    {0x50, 0x00}, {0x50, 0x00},
};

struct Guest final : IMemoryAccess, IIOAccess, IClock, IClockCounter {
    std::array<uint8_t, 65536> ram{};
    std::vector<uint8_t> disk;
    Z80CompatCpu cpu;
    unsigned clocks = 0;
    int budget = 0;
    bool native, linear, overlay = false, stalled = false, esc = false, disk_error = false;
    unsigned irr = 0, pic_status = 8, pic_mask = 7, next_request = 0;
    int presented = -1;
    bool inte = true, entered = false, jumped = false, probe_error = false;
    bool probe_timeout = false, probe_stalled = false, probe_recovered = false;
    unsigned accepted = 0, requests = 0;
    unsigned calln = 0, reads = 0, writes = 0, written_bytes = 0, key_polls = 0;
    unsigned failed_statuses = 0;
    unsigned key = 0xff, tx = 0, cmd = 0, drive_offset = 0, count = 0;
    bool atn = false, command_armed = false, dav = false, rfd = false, dac = false;
    bool peer_rfd = false, peer_dac = false, peer_dav = false, data_sampled = false;
    static constexpr unsigned kSendDelay = 3; // FEh reads per peer transition
    unsigned rfd_delay = 0, dac_delay = 0, stalled_polls = 0;
    enum class PeerDav { Stable, Raise, Lower };
    PeerDav peer_transition = PeerDav::Stable;
    std::vector<unsigned> args;
    std::vector<uint8_t> response;
    enum class FddPhase { Idle, Arguments, WriteData, Status, ReadBuffer, Receiving };
    FddPhase phase = FddPhase::Idle;
    unsigned rx = 0, write_pos = 0;
    std::vector<std::array<unsigned, 2>> write_history;
    unsigned display_step = 0, sync_clock = 0, wait_clock = 0;
    bool vrtc_started = false, sync = false;
    bool low_seen = false, rise_seen = false, fall_seen = false;
    bool crt24 = false, fast = false, initially_high = false;
    enum class Vrtc { Periodic, StuckHigh, StuckLow };
    Vrtc vrtc = Vrtc::Periodic;

    Guest(const char *file, bool native_, bool linear_) : native(native_), linear(linear_) {
        std::ifstream input(file, std::ios::binary);
        disk.assign(std::istreambuf_iterator<char>(input), {});
        require(disk.size() == 80 * kTrack, "flat disk size");
        std::copy_n(disk.begin(), kSector, ram.begin() + 0xc000);
        std::fill_n(ram.begin() + kTitle, kTextRows * kTextPitch, 0xff);
        require(cpu.Init(this, this, this, this, 0xe8), "CPU init");
        for (unsigned addr = 0xf300; addr < 0xf310; addr += 2) {
            ram[addr] = 0;
            ram[addr + 1] = 0xe0;
        }
        if (native) cpu.SetFlagProfile(Z80CompatFlagProfile::kUpd9002);
        auto r = *cpu.GetReg();
        r.pc = 0xc000;
        r.ireg = 0xf3;
        r.intmode = 2;
        cpu.SetMainReg(r);
    }

    uint32_t IFCALL Read8(uint32_t address) override {
        if (overlay && address < 2) return address ? 0x61 : 0xc3;
        return ram.at(address);
    }
    void IFCALL Write8(uint32_t address, uint32_t data) override { ram.at(address) = data; }
    uint32_t IFCALL now() override { return clocks; }
    void IFCALL past(int32_t delta) override { clocks += delta; budget -= delta; }
    int32_t IFCALL GetRemainclock() override { return budget; }
    void IFCALL SetRemainclock(int32_t value) override { budget = value; }

    bool retrace() const {
        if (vrtc != Vrtc::Periodic) return vrtc == Vrtc::StuckHigh;
        if (!vrtc_started) return false;
        // Start each synthetic restart at a controlled phase. Advance the
        // waveform by executed T-states, not by the number of INs.
        const unsigned hz = crt24 ? 24000 : 15000;
        const unsigned cpu_hz = fast ? 8000000 : 4000000;
        const unsigned row_lines = crt24 ? 20 : 10;
        const unsigned blank_rows = crt24 ? 2 : 6;
        const unsigned visible = 20 * row_lines * cpu_hz / hz;
        const unsigned frame = (20 + blank_rows) * row_lines * cpu_hz / hz;
        const unsigned phase = initially_high ? (visible + frame) / 2 : 0;
        return (clocks - sync_clock + phase) % frame >= visible;
    }

    uint32_t IFCALL In(uint32_t port) override {
        switch (port & 255) {
        // Require page 00h rather than assuming a mirrored matrix.
        case 6:
            if (port != 6) return 0xff;
            display(display_step == std::size(kDisplayWrites) && !overlay,
                    "menu polled before display setup or RAM mapping was restored");
            if (native && !key_polls)
                require(pic_status == 0 && pic_mask == 0, "native PIC mask before keyboard polling");
            ++key_polls;
            return key;
        case 9: return port == 9 && esc ? 0x7f : 0xff;
        case 0x30: return 0x12;
        case 0x31: return 0x34;
        case 0x6e: return 0x56;
        case 0x40: {
            const bool high = retrace();
            if (sync) {
                if (high && low_seen) rise_seen = true;
                if (!high) {
                    low_seen = true;
                    if (rise_seen) fall_seen = true;
                }
            }
            return (crt24 ? 0 : 2) | (high ? 0x20 : 0);
        }
        case 0xfc:
            protocol(peer_dav && !rfd && !dac && !data_sampled, "out-of-order receive data read");
            data_sampled = true;
            return response.at(rx);
        case 0xfe:
            if (stalled) {
                ++stalled_polls;
                return 0;
            }
            if (rfd_delay && --rfd_delay == 0) peer_rfd = true;
            if (dac_delay && --dac_delay == 0) {
                peer_dac = !peer_dac;
                if (!peer_dac) rfd_delay = kSendDelay;
            }
            if (peer_transition != PeerDav::Stable) {
                peer_dav = peer_transition == PeerDav::Raise;
                peer_transition = PeerDav::Stable;
            }
            return (peer_rfd ? 2 : 0) | (peer_dac ? 4 : 0) | (peer_dav ? 1 : 0);
        case 0xe8: {
            require(presented >= 0, "unexpected IRQ acknowledge");
            ++accepted;
            irr &= ~(1u << presented);
            const auto vector = static_cast<unsigned>(2 * presented);
            presented = -1;
            inte = false;
            cpu.IRQ(0, 0);
            return vector;
        }
        default: return 0xff;
        }
    }

    void send_byte() {
        protocol(!atn, "DAV rose before ATN fell");
        if (command_armed) {
            protocol(rx == response.size(), "command interrupted pending response");
            command_armed = false;
            cmd = tx;
            args.clear();
            if (cmd == 3) {
                protocol(phase == FddPhase::ReadBuffer, "read buffer without successful read status");
                phase = FddPhase::Receiving;
                response.assign(disk.begin() + drive_offset, disk.begin() + drive_offset + count);
                rx = 0;
            } else if (cmd == 6) {
                protocol(phase == FddPhase::Status, "status before transfer request or write completion");
                const bool failed = disk_error || (probe_error && is_probe_transfer());
                response = {static_cast<uint8_t>(failed ? 0x41 : 0x40)};
                rx = 0;
                phase = failed || write_pos != 0 ? FddPhase::Idle : FddPhase::ReadBuffer;
            } else {
                protocol(cmd == 1 || cmd == 2, "unknown FDD command");
                protocol(phase == FddPhase::Idle, "new transfer before previous transfer completed");
                phase = FddPhase::Arguments;
            }
            return;
        }
        if (phase == FddPhase::Arguments) {
            args.push_back(tx);
            if (args.size() == 4) {
                unsigned track = linear ? args[2] : 2 * args[2];
                protocol(args[0] && args[1] == 0 && track < 80 && args[3], "invalid FDD geometry");
                check(args[3] + args[0] <= 16, "Z80DIAG_FDD_EOT", "transfer reaches physical end of track");
                drive_offset = track * kTrack + (args[3] - 1) * kSector;
                count = args[0] * kSector;
                write_pos = 0;
                phase = cmd == 2 ? FddPhase::Status : FddPhase::WriteData;
                if (cmd == 2) {
                    ++reads;
                    if (probe_timeout && is_probe_transfer()) stalled = probe_stalled = true;
                }
            }
        } else {
            protocol(phase == FddPhase::WriteData && write_pos < count, "unexpected write payload");
            disk.at(drive_offset + write_pos++) = tx;
            ++written_bytes;
            if (write_pos == count) {
                ++writes;
                write_history.push_back({drive_offset, count});
                phase = FddPhase::Status;
            }
        }
    }

    bool is_probe_transfer() const {
        return drive_offset == (linear ? 2u : 4u) * kTrack + 14 * kSector && count == kSector;
    }

    void check_display_write(unsigned port, unsigned data) {
        if (display_step == std::size(kDisplayWrites)) {
            // Z80 IDENT temporarily enables the ROM overlay, then restores
            // all RAM. Both writes preserve the IPL's 20-row selection.
            display(port == 0x31 && !native && data == (overlay ? 3u : 1u),
                    "unexpected display port write after setup");
            return;
        }
        auto expected = kDisplayWrites[display_step++];
        if (crt24 && expected == std::array<unsigned, 2>{0x50, 0x69}) expected[1] = 0x73;
        if (crt24 && expected == std::array<unsigned, 2>{0x50, 0xbe}) expected[1] = 0x38;
        display(expected == std::array<unsigned, 2>{port, data},
                "IPL or monitor diverged from the documented CRTC/DMA restart");
        // One exhausted 8192-poll phase costs 401413 T-states, excluding CALL/setup.
        constexpr unsigned kTimeout = 401413;
        if (port == 0x40 && data == 0x19) {
            vrtc_started = sync = true;
            sync_clock = wait_clock = clocks;
        } else if (port == 0x51 && data == 0) {
            display(vrtc == Vrtc::Periodic ? rise_seen && retrace() : clocks - wait_clock >= kTimeout,
                    "CRTC reset without a sampled rising edge or stuck-signal timeout");
        } else if (port == 0x51 && data == 0x20) {
            for (unsigned row = 0; row < kTextRows; ++row) {
                const auto first = ram.begin() + kTitle + row * kTextPitch;
                display(std::all_of(first, first + kTextColumns, [](uint8_t c) { return c == ' '; }),
                        "text characters not initialized at START DISPLAY");
            }
            check_text_attributes("invalid monochrome attribute pair at START DISPLAY");
            low_seen = rise_seen = fall_seen = false;
            wait_clock = clocks;
        } else if (port == 0x40 && data == 0x11) {
            // Stuck high exhausts both low waits; stuck low only the high wait.
            const unsigned bound = vrtc == Vrtc::StuckHigh ? 2 * kTimeout : kTimeout;
            display(vrtc == Vrtc::Periodic ? fall_seen && !retrace() : clocks - wait_clock >= bound,
                    "sync off without a sampled return to display period or stuck-signal timeout");
            sync = false;
        }
    }

    void IFCALL Out(uint32_t port, uint32_t data) override {
        port &= 255;
        if (port == 0x40)
            check(data == 0x11 || data == 0x19, "Z80DIAG_SYSTEM_PORT_WRITE",
                  "OUT 40h must preserve inactive printer strobe and fixed system bits");
        if (port == 0x30 || port == 0x31 || port == 0x40 || port == 0x50 ||
            port == 0x51 || port == 0x53 || (port >= 0x60 && port <= 0x68))
            check_display_write(port, data);
        switch (port) {
        case 0x10:
            check(false, "Z80DIAG_SYSTEM_PORT_WRITE", "unexpected OUT to 10h");
            break;
        case 0x31: overlay = (data & 2) == 0; break;
        case 0xe4: pic_status = data & 15; inte = true; break;
        case 0xe6: pic_mask = data & 7; break;
        case 0xfd:
            protocol(!dav && !atn && !rfd && !dac, "transmit data changed during handshake");
            protocol(!peer_dac, "transmit data changed before peer DAC fell");
            tx = data;
            break;
        case 0xff:
            switch (data) {
            case 0x91:
                dav = rfd = dac = atn = command_armed = peer_dav = data_sampled = false;
                peer_rfd = peer_dac = false;
                rfd_delay = dac_delay = 0;
                response.clear();
                rx = 0;
                phase = FddPhase::Idle;
                peer_transition = PeerDav::Stable;
                if (probe_stalled) {
                    probe_recovered = true;
                    stalled = probe_stalled = false;
                }
                break;
            case 0x0f:
                protocol(!atn && !command_armed && !dav && !rfd && !dac, "invalid ATN rise");
                protocol(!peer_dac, "ATN rose before peer DAC fell");
                // ATN requests fresh readiness before the command-byte DAV edge.
                atn = true;
                peer_rfd = false;
                rfd_delay = kSendDelay;
                break;
            case 0x0e:
                protocol(atn, "ATN fell without assertion");
                protocol(peer_rfd, "ATN fell before peer RFD rose");
                atn = false;
                command_armed = true;
                break;
            case 9:
                protocol(!dav && !peer_dav && !rfd && !dac, "invalid DAV rise");
                protocol(!peer_dac, "DAV rose before peer DAC fell");
                protocol(peer_rfd, "DAV rose before peer RFD rose");
                dav = true;
                peer_rfd = false;
                dac_delay = kSendDelay;
                send_byte();
                break;
            case 8:
                protocol(dav, "invalid DAV fall");
                protocol(peer_dac, "DAV fell before peer DAC rose");
                dav = false;
                dac_delay = kSendDelay;
                break;
            case 0x0b:
                protocol(!rfd && !dac && !peer_dav && !dav && !atn && !command_armed &&
                         rx < response.size(), "invalid RFD rise");
                rfd = true;
                peer_transition = PeerDav::Raise;
                break;
            case 0x0a: protocol(rfd && peer_dav, "invalid RFD fall"); rfd = false; break;
            case 0x0d:
                protocol(!dac && !rfd && peer_dav && data_sampled, "invalid DAC rise");
                dac = true;
                peer_transition = PeerDav::Lower;
                break;
            case 0x0c:
                protocol(dac && !peer_dav, "invalid DAC fall");
                dac = data_sampled = false;
                // Remember acknowledged error status even across IPL's 8255 reset.
                if (cmd == 6 && response.at(rx) == 0x41) ++failed_statuses;
                ++rx;
                if (rx == response.size() && phase == FddPhase::Receiving) phase = FddPhase::Idle;
                break;
            default: protocol(false, "unexpected port C control word");
            }
            break;
        }
    }

    void step() {
        auto r = *cpu.GetReg();
        if (r.pc == 0x100 && !jumped) {
            jumped = true;
            if (native) require(r.intmode == 2, "native program entered with changed IM");
        }
        check(r.pc != 0xe000, "Z80DIAG_FIRMWARE_VECTOR", "inherited IM 2 vector was used");
        if (!native) {
            if (!entered && r.pc == 0xc100) {
                entered = true;
                next_request = clocks + 64; // first periodic tick after entry OUTs
            }
            if (entered && clocks >= next_request) {
                ++requests;
                next_request += 8192;
                // Clock/VRTC plus an E6-independent level 4 source. The
                // latter exercises the E4-only negative with E6 still shut.
                irr |= 0x10 | ((pic_mask & 2) ? 2 : 0) | ((pic_mask & 1) ? 4 : 0);
            }
            if (inte && presented < 0) {
                constexpr unsigned maskbit[] = {4, 2, 1};
                for (unsigned level = 0; level < 8; ++level) {
                    if (!(irr & (1u << level)) || (level < 3 && !(pic_mask & maskbit[level]))) continue;
                    if ((pic_status & 8) || level < (pic_status & 7)) {
                        presented = level;
                        cpu.IRQ(0, 1);
                    }
                    break;
                }
            }
        }
        if (native && ram[r.pc] == 0xed && ram[r.pc + 1u] == 0xed && ram[r.pc + 2u] == 0x91) {
            require(r.hl == 0xf000 && (r.de == 0xfffe || r.de == 0xffff) &&
                    (r.af >> 8) == 0, "CALLN contract");
            r.bc = (r.bc & 0xff00) | (r.de == 0xfffe ? 0xfe : 0xff);
            r.pc += 3;
            cpu.SetMainReg(r);
            ++calln;
        } else cpu.ExecOne();
    }

    bool screen(unsigned address, const std::string &text) const {
        return std::equal(text.begin(), text.end(), ram.begin() + address);
    }

    template<class Predicate> void until(Predicate done) {
        for (unsigned i = 0; i < 10000000; ++i) {
            if (done()) return;
            step();
        }
        throw std::runtime_error("guest step budget exhausted at PC=" + std::to_string(cpu.GetReg()->pc));
    }

    void check_text_attributes(const char *stage) const {
        for (unsigned row = 0; row < kTextRows; ++row) {
            const auto first = ram.begin() + kTitle + row * kTextPitch + kTextColumns;
            for (unsigned i = 0; i < kTextPitch - kTextColumns; i += 2)
                check(first[i] == 0x80 && first[i + 1] == 0,
                      "Z80DIAG_TEXT_ATTRIBUTES", stage);
        }
    }

    void ready() {
        until([&] { return screen(0xf698, "IDENT [COMPLETE]"); });
        require(reads == 1, "IPL transfer");
        require(native ? calln == 2 && screen(kIdent, "uPD9002 / PC-88VA2") :
                         calln == 0 && screen(kIdent, "Z80 FAMILY"), "IDENT branch");
        wait_for_idle_poll();
        check_menu();
    }

    void check_menu() const {
        require(screen(kTitle, "Z80DIAG V1  MONITOR") &&
                screen(0xf5a8, "1 IDENT   2 WRITE RESULT   3 READ RESULT   4 ZEXALL   5 ZEXDOC"),
                "monitor title/menu text");
        check_text_attributes("menu has an invalid monochrome attribute pair");
    }

    void wait_for_idle_poll() {
        const auto target = key_polls + 2;
        until([&] { return key_polls == target; });
    }

    void press(unsigned digit) { key &= ~(1u << digit); }
};
}

int main(int argc, char **argv) try {
    require(argc == 5, "usage: z80diag_guest flat-input flat-output native|z80|linear case");
    const std::string role(argv[3]);
    require(role == "native" || role == "z80" || role == "linear", "unknown synthetic bus role");
    Guest guest(argv[1], role == "native", role != "z80");
    const std::string mode(argv[4]);
    if (mode == "boot-stuck-high") guest.vrtc = Guest::Vrtc::StuckHigh;
    if (mode == "boot-stuck-low") guest.vrtc = Guest::Vrtc::StuckLow;
    guest.crt24 = mode == "boot-24-low" || mode == "boot-24-high" || mode == "boot-24-fast";
    guest.initially_high = mode == "boot-15-high" || mode == "boot-24-high";
    guest.fast = mode == "boot-15-fast" || mode == "boot-24-fast";
    if (mode == "ipl-status" || mode == "ipl-timeout") {
        guest.disk_error = mode == "ipl-status";
        guest.stalled = !guest.disk_error;
        guest.until([&] { return guest.screen(kTitle, "IPL IO S") || guest.screen(kTitle, "IPL IO T"); });
        std::cout << (guest.screen(kTitle, "IPL IO S") ? "IPL IO S" : "IPL IO T") << '\n';
        if (guest.reads == 1 && guest.failed_statuses == 1)
            throw TestFailure("Z80DIAG_IPL_STATUS", "IPL consumed failed FDD status");
        if (guest.reads == 0 && guest.stalled_polls == (1u << 20))
            throw TestFailure("Z80DIAG_IPL_TIMEOUT", "IPL exhausted its 8255 poll budget");
        throw std::runtime_error("unexpected IPL failure bus state");
    }
    if (mode == "pending") {
        guest.presented = 0;
        guest.cpu.IRQ(0, 1);
    }
    if (mode == "held-doc") guest.press(5);
    if (mode != "held-doc") guest.ready();
    if (mode == "boot" || guest.crt24 || guest.initially_high || guest.fast ||
        guest.vrtc != Guest::Vrtc::Periodic) return 0;
    if (mode == "write" || mode == "write-unknown" || mode == "write-probe-status" ||
        mode == "write-probe-timeout") {
        std::fill_n(guest.ram.begin() + kIdent, 80, ' ');
        guest.press(1);
        guest.until([&] { return !guest.screen(kIdent, "    "); });
        guest.key = 0xff;
        guest.wait_for_idle_poll();
        require(guest.screen(0xf698, "IDENT [COMPLETE]"), "IDENT key");
        guest.probe_error = mode == "write-probe-status";
        guest.probe_timeout = mode == "write-probe-timeout";
        guest.press(2);
        guest.until([&] { return guest.screen(0xf710, "WRITE [COMPLETE]"); });
        require(guest.writes == 1 && guest.drive_offset == kResult && guest.count == kSector,
                "IDENT WRITE transfer");
        require(guest.screen(0xf800, mode != "write" ? "2D: UNDETERMINED" :
                 guest.linear ? "2D: LINEAR TRACK NUMBER" : "2D: CYLINDER NUMBER"), "2D mapping display");
        guest.key = 0xff;
        guest.wait_for_idle_poll();
        guest.press(3);
        guest.until([&] { return guest.screen(kStatus, "READ [COMPLETE]"); });
        require(guest.writes == 1, "unexpected write on IDENT READ");
        require(!guest.probe_timeout || guest.probe_recovered, "probe did not recover from timeout");
    } else if (mode == "read" || mode == "timeout") {
        guest.stalled = mode == "timeout";
        guest.press(3);
        guest.until([&] { return guest.screen(kStatus, "READ [COMPLETE]") ||
                                 guest.screen(kStatus, "READ [ABORTED: INVALID RECORD]") ||
                                 guest.screen(kStatus, "[ABORTED: 8255 TIMEOUT]"); });
        require(guest.writes == 0, "unexpected write on IDENT READ");
        std::cout << (guest.screen(kStatus, "READ [COMPLETE]") ? "READ [COMPLETE]" :
                      guest.screen(kStatus, "[ABORTED: 8255 TIMEOUT]") ? "[ABORTED: 8255 TIMEOUT]" :
                      "READ [ABORTED: INVALID RECORD]") << '\n';
        if (guest.reads == 1 && guest.stalled_polls == (1u << 20)) {
            guest.key = 0xff;
            guest.wait_for_idle_poll();
            guest.check_menu();
            throw TestFailure("Z80DIAG_READ_TIMEOUT", "READ exhausted its 8255 poll budget");
        }
        require(guest.reads == 2, "READ transfer");
    } else if (mode == "bad-address" || mode == "bad-program" || mode == "bad-log") {
        guest.press(4);
        guest.until([&] { return guest.screen(kStatus, "[ABORTED: DISK ADDRESSING]") ||
                                 guest.screen(kStatus, "[ABORTED: PROGRAM CRC]"); });
        require(guest.jumped == (mode == "bad-log") && guest.written_bytes == 0,
                "invalid disk did not stop jump/write");
        std::cout << (guest.screen(kStatus, "[ABORTED: PROGRAM CRC]") ?
                     "Z80DIAG_PROGRAM_CRC" : "Z80DIAG_DISK_ADDRESSING") << '\n';
    } else {
        unsigned digit = mode == "load-doc" || mode == "held-doc" || mode == "bdos0" ? 5 : 4;
        guest.press(digit);
        guest.until([&] { return guest.cpu.GetReg()->pc == 0x100; });
        require(guest.reads == 6, "address probe, TRACK identification and three program reads");
        if (guest.native) require(guest.cpu.GetReg()->intmode == 2, "native IM was changed");
        guest.key = 0xff;
        unsigned cylinder = digit == 5 ? 4 : 1;
        for (unsigned i = 0; i < 3; ++i) {
            auto first = guest.disk.begin() + 2 * (cylinder + i) * kTrack;
            require(std::equal(first, first + kPayload, guest.ram.begin() + 0x100 + i * kPayload),
                    "loaded program bytes");
        }
        if (mode == "load-all" || mode == "load-doc" || mode == "held-doc") return 0;
        const bool aborted = mode == "abort" || mode == "early-abort";
        if (aborted) {
            if (mode == "abort") guest.until([&] { return guest.ram[0x800a] == 'X'; });
            guest.esc = true;
        }
        auto state = aborted ? "EXERCISER [ABORTED: LOG SAVED] (KEY)" : "EXERCISER [COMPLETE: LOG SAVED]";
        const auto interrupted = "EXERCISER [ABORTED: LOG SAVED] (INTERRUPT)";
        guest.until([&] { return guest.screen(kStatus, state) || guest.screen(kStatus, interrupted); });
        const std::vector<std::array<unsigned, 2>> expected_writes = {
            {kLog + 4 * kTrack, kPayload}, {kLog + 2 * kTrack, kPayload}, {kLog, kPayload},
        };
        require(guest.write_history == expected_writes && guest.written_bytes == 3 * kPayload,
                "LOG WRITE transfer locations, sizes or order");
        if (guest.screen(kStatus, interrupted)) {
            require(guest.accepted == 1, "guard without exactly one accepted interrupt");
            check(mode == "pending", "Z80DIAG_EXERCISER_INTERRUPT", "guard saved an interrupted LOG");
        } else {
            require(mode != "pending" && guest.accepted == 0 && (guest.native || guest.requests > 0),
                    "unexpected interrupt model state on normal run");
            unsigned length = guest.ram[0x8006] + 256 * guest.ram[0x8007] - 2;
            auto first = guest.ram.begin() + 0x800a;
            auto digits = std::to_string(std::count(first, first + length, '\n'));
            require(guest.screen(0xf82a, "LINES " + std::string(5 - digits.size(), '0') + digits),
                    "LINES display differs from logged LF count");
            if (!aborted) {
                require(guest.screen(0xfc38, "END"), "scrolling console tail");
                guest.check_text_attributes("scrolled console has an invalid monochrome attribute pair");
            }
        }
        require(guest.screen(kTitle, "Z80DIAG V1  MONITOR"), "console preserved title");
    }
    guest.key = 0xff;
    guest.wait_for_idle_poll();
    guest.check_menu();
    std::ofstream output(argv[2], std::ios::binary);
    output.write(reinterpret_cast<const char *>(guest.disk.data()), guest.disk.size());
    require(static_cast<bool>(output), "write flat output");
    return 0;
} catch (const TestFailure &error) {
    std::cerr << error.code << ": " << error.what() << '\n';
    return 1;
} catch (const std::exception &error) {
    std::cerr << "Z80DIAG_GUEST: " << error.what() << '\n';
    return 1;
}
