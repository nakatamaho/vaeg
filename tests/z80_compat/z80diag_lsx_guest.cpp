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
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
void check(bool valid, const char *code) {
    if (!valid) throw std::runtime_error(code);
}

struct Guest final : IMemoryAccess, IIOAccess, IClock, IClockCounter {
    std::array<uint8_t, 65536> ram{};
    Z80CompatCpu cpu;
    std::map<std::string, Bytes> files, pending;
    std::string reading, console;
    unsigned dma = 0x80, prints = 0, polls = 0, clocks = 0;
    int budget = 0;
    unsigned retrace_reads = 0, free_clusters = 250, slots = 112, writes = 0;
    unsigned menu_key = 0, irq_writes = 0;
    int break_at = -1, key_at = -1;
    unsigned breaks = 0, doc_opens = 0, rom_reads = 0, ext_reads = 0;
    unsigned p31 = 0x22, p71 = 0xfe, p32 = 0x67;
    std::array<uint8_t, 4> rom{{'9', '.', '8', '7'}};
    Bytes doc_child;
    bool flat_retrace = false, irq_enabled = true;
    bool abort_key = false, read_seen = false, write_error = false;
    int open_failures = 0, resets = 0;
    bool wait_probe = false, short_write = false, ma = false, resend = false, swap_ticket = false;
    unsigned keys = 0, position = 0;
    bool clock_probe = false, sticky = false, timer = false, flag = false;
    unsigned reg = 0, samples = 0;
    bool r1 = false, plane = false, stopped = false, fault_active = false;
    bool va = false;
    unsigned signature = 0x19;
    unsigned v2_reads = 0;
    Bytes v2_ports;
    bool v2_mode() const { return fault == "v2" || fault == "bad-v2" || (ma && !r2); }
    std::string fault;
    unsigned speed_reads = 0, deselects = 0;
    bool r2 = false, j_enabled = false, slow_ma = false;
    static constexpr unsigned display_sequence[] = {
        0x68e0, 0x68a0, 0x64c8, 0x64f3, 0x65b7, 0x658b, 0x5143, 0x68e4, 0x5120};
    static constexpr unsigned display_steps = sizeof(display_sequence) / sizeof(display_sequence[0]);
    unsigned status_reads = 0;
    unsigned dma_writes = 0, mask_writes = 0, level = 0xf7, mask = 4;
    unsigned flat_reads = 0;
    uint8_t pixel = 0xa5;
    bool single = false, cumulative = false, inject = false;
    unsigned acknowledgments = 0, rearms = 0;

    unsigned word(unsigned at) const { return ram[at] | ram[at + 1] << 8; }
    void word(unsigned at, unsigned value) {
        ram[at] = value & 255;
        ram[at + 1] = value >> 8;
    }
    unsigned initial32() const { return r1 && ma ? 0x37 : r1 && va ? 0x77 : 0x67; }
    bool text_context() const { return r1 && (ma || va) && ram[0xa832] == 1; }
    uint32_t IFCALL Read8(uint32_t address) override {
        if (r1 && address == 0xf3c8)
            check(text_context() && !cpu.GetReg()->iff1 && p32 == (initial32() & ~16u), "WAIT_TEXT_READ");
        if (address >= 0x79d5 && address < 0x79d9) {
            check((p31 & 6) == 0 && ((wait_probe && !va) || p71 == 0xff), "LSX_GUEST_ROM_MAPPING");
            const auto *r = cpu.GetReg();
            check(!r->iff1 && !r->iff2 && r->pc >= 0x8000 && r->sp >= 0x8000,
                  "LSX_GUEST_ROM_MAPPING_CONTEXT");
            ++rom_reads;
            return rom[address - 0x79d5];
        }
        if (r1 && address >= 0x6fa5 && address <= 0x6fa7) {
            check(v2_mode() && (ma || va) && !cpu.GetReg()->iff1 && p31 == 0x20 && p71 == 0xfe &&
                  p32 == ((initial32() & ~3u) | 2) && address == 0x6fa5 + v2_reads, "WAIT_V2_MAPPING");
            return (fault == "bad-v2" ? "$\r\177" : va ? "2.4" : "2.3")[v2_reads++];
        }
        if (address == 0x7377 && p71 == 0xfe) {
            // M203: extension ROM bank 0 byte (19h on the PC-88VA2).
            check((p31 & 6) == 0 && (p32 & 3) == 0 && !cpu.GetReg()->iff1, "LSX_GUEST_EXT_ROM_MAPPING");
            ++ext_reads;
            return signature;
        }
        if (plane && address >= 0xc000) {
            check(address == 0xc000 && !cpu.GetReg()->iff1, "WAIT_PLANE_READ");
            return pixel;
        }
        return ram.at(address);
    }
    void IFCALL Write8(uint32_t address, uint32_t data) override {
        // With the ROM mapped, 0000h-7FFFh is ROM and 8000h-83FFh is the
        // text window, not the RAM behind it.
        if (r1 && address == 0xf3c8)
            check(text_context() && !cpu.GetReg()->iff1 && p32 == (initial32() & ~16u), "WAIT_TEXT_WRITE");
        check(!fault_active || fault != "map", "WAIT_WRITE_AFTER_MAP_FAILURE");
        check((p31 & 2) != 0 || address >= 0x8400, "LSX_GUEST_ROM_WINDOW_WRITE");
        if (plane && address >= 0xc000) {
            check(address == 0xc000 && !cpu.GetReg()->iff1, "WAIT_PLANE_WRITE");
            pixel = data;
            return;
        }
        if (r2 && dma_writes == 1 && data != 0x55 &&
            ((fault == "verify" && address == 0x6000) || (fault == "verify2" && address == 0x6001))) {
            fault_active = true;
            return; // drop the restore write, not the initial test pattern
        }
        ram.at(address) = data;
    }
    uint32_t IFCALL In(uint32_t port) override {
        if (single || cumulative) {
            if ((port & 255) == 0xe8) {
                check(inject, "WAIT_UNEXPECTED_ACK");
                ++acknowledgments;
                cpu.IRQ(0, 0);
                return single ? 2 : 4;
            }
            if (single && (port & 255) == 0x44) return 0;
            check((port & 255) == 0x40, "WAIT_IRQ_IN");
            const unsigned phase = retrace_reads++ % 240;
            if (inject && (single ? phase == 192 : phase % 24 == 12)) cpu.IRQ(0, 1);
            return (single ? phase >= 192 : phase < 48) ? 32 : 0;
        }
        if (j_enabled && (port & 255) == 0xe8) {
            cpu.IRQ(0, 0);
            ++acknowledgments;
            return fault == "vector" && acknowledgments == 2 ? 2 : 4;
        }
        if (j_enabled && (port & 255) == 0x40) {
            if (cpu.GetReg()->iff1 && ++retrace_reads % 24 == 12) cpu.IRQ(0, 1);
            return fault != "timeout" && retrace_reads % 240 < 48 ? 32 : 0;
        }
        if (r2 && (port & 255) == 0x51) {
            check(dma_writes == status_reads * display_steps + 1, "WAIT_CRTC_STATUS_ORDER");
            ++status_reads;
            return 0xab; // synthetic raw status, not an underrun model
        }
        if (dma_writes == 1 && fault == "dma-timeout" && (port & 255) == 0x40) {
            ++flat_reads;
            return 0;
        }
        if (clock_probe && (!wait_probe || (port & 255) == 0x44 ||
                            ((port & 255) == 0x40 && !cpu.GetReg()->iff1))) {
            check(!cpu.GetReg()->iff1, "WAIT_CLOCK_IFF");
            if ((port & 255) == 0x44) {
                if (fault == "busy") return 128;
                if (fault == "zero") return 0;
                if (fault == "stop" && !timer && samples) {
                    fault_active = true;
                    return 1;
                }
                return flag;
            }
            check((port & 255) == 0x40, "WAIT_CLOCK_IN");
            if (timer && ++samples % 8 == 0) flag = true;
            return ++retrace_reads % 240 >= 192 ? 32 : 0;
        }
        if (wait_probe) {
            if ((port & 255) == 0x40) return ++retrace_reads % 240 < 48 ? 0x20 : 0;
            if ((port & 255) == 0x31) return v2_mode() ? 0x40 : slow_ma ? 0x80 : 0xc0;
            if (fault == "basic" && (port & 255) == 0x30) return 0x64;
            if (fault == "speed" && (port & 255) == 0x6e) return speed_reads++ ? 0xbb : 0x3b;
            if (r1 && (port & 255) == 0x5c) {
                if (plane && fault == "map") {
                    fault_active = true;
                    return 0xf8;
                }
                return 0xf8 | plane;
            }
            if (text_context() && (port & 255) == 0x32 && cpu.GetReg()->pc < 0x8000) {
                check(!cpu.GetReg()->iff1 && p32 == initial32(), "WAIT_TEXT_SAVE");
                return p32;
            }
            if (r1 && ram[0xa82b] && (port & 255) == 0x71) {
                check(v2_mode() && (ma || va) && rom_reads == 4 && rom[2] == '9' && !cpu.GetReg()->iff1 &&
                      ram[0xa83f] == initial32() && v2_ports.empty(), "WAIT_V2_SAVE");
                v2_ports.push_back(p71);
                return p71;
            }
            if (va && ((port & 255) == 0x71 || (port & 255) == 0x32)) {
                check(!cpu.GetReg()->iff1 && cpu.GetReg()->pc >= 0x8400 && cpu.GetReg()->pc < 0x8800 &&
                      ram[0xa83c] && !(ram[0xa83c] & 0x28), "WAIT_BANK_CONTEXT");
                return (port & 255) == 0x71 ? p71 : p32;
            }
            if (ma && (port & 255) == 0x32) {
                check(!r1 || (rom_reads == 4 && rom[2] == '9' && p31 == 0x22), "WAIT_EARLY_32");
                return p32;
            }
            check((port & 255) == 0x30 || (port & 255) == 0x6e, "WAIT_UNSAFE_IN");
        }
        if ((port & 255) == 0x40) return 0x05 | (!flat_retrace && ++retrace_reads % 6 < 3 ? 0x20 : 0);
        if ((port & 255) == 0x71) return p71;
        if ((port & 255) == 0x32) return p32;
        return (port & 255) ^ 0x55;
    }
    void IFCALL Out(uint32_t port, uint32_t value) override {
        if (single || cumulative) {
            if (single) check((port & 255) == 0x45 && value == 5, "WAIT_IRQ_START");
            else {
                check((port & 255) == 0xe4 && inject, "WAIT_IRQ_REARM");
                ++rearms;
            }
            return;
        }
        if (clock_probe && (!wait_probe || (port & 255) == 0x44 || (port & 255) == 0x45)) {
            check(!cpu.GetReg()->iff1, "WAIT_CLOCK_IFF");
            if ((port & 255) == 0x44) reg = value;
            else {
                check((port & 255) == 0x45, "WAIT_CLOCK_OUT");
                if (reg == 0x27) {
                    timer = (value & 1) != 0;
                    if ((value & 16) && (!timer || !sticky)) flag = false;
                } else check((reg == 0x24 && (value == 248 || (wait_probe && (value == 240 || value == 224)))) ||
                             (reg == 0x25 && !value), "WAIT_CLOCK_SETUP");
            }
            return;
        }
        if (r2 && (port & 255) == 0xe6) {
            static constexpr unsigned masks[] = {6, 0, 1, 0, 6}; // AUTOEXEC OR 2, probe, restore
            check(mask_writes < 5 && masks[mask_writes] == value &&
                  (!mask_writes || !cpu.GetReg()->iff1), "WAIT_J_MASK");
            ++mask_writes;
            mask = value;
            j_enabled = value == 1;
            return;
        }
        if (r2 && (port & 255) == 0xe4) {
            check(!cpu.GetReg()->iff1 && value == (j_enabled ? 3u : 0xf7u), "WAIT_J_LEVEL");
            level = value;
            return;
        }
        if (r2 && ((port & 255) == 0x51 || (port & 255) == 0x68 || (port & 255) == 0x64 || (port & 255) == 0x65)) {
            if (dma_writes % display_steps == 1)
                check(status_reads == dma_writes / display_steps + 1, "WAIT_CRTC_STATUS_MISSING");
            check(!cpu.GetReg()->iff1 && display_sequence[dma_writes % display_steps] == ((port & 255) << 8 | value),
                  "WAIT_DMA_RESTORE");
            ++dma_writes;
            return;
        }
        if (r1 && ((port & 255) == 0x5c || (port & 255) == 0x5f)) {
            check(!cpu.GetReg()->iff1 && plane == ((port & 255) == 0x5f) && pixel == 0xa5,
                  "WAIT_PLANE_RESTORE");
            if (plane) ++deselects;
            plane = !plane;
            return;
        }
        if (r1 && (port & 255) == 0x31) {
            const auto *r = cpu.GetReg();
            check(!r->iff1 && !r->iff2 && r->pc >= 0x8400 && r->pc < 0x8800 && r->sp >= 0x9600 &&
                  (ram[0xa83c] & 0x28) == (va ? 0 : 0x28) &&
                  value == (p31 == 0x22 ? 0x20u : 0x22u), "WAIT_WK31");
        }
        if (text_context() && (port & 255) == 0x32 && cpu.GetReg()->pc < 0x8000) {
            check(!cpu.GetReg()->iff1 && value == (p32 ^ 16), "WAIT_TEXT_SWITCH");
            p32 = value;
            return;
        }
        const unsigned p = port & 255;
        if (r1 && ram[0xa82b] && (p == 0x31 || p == 0x32 || p == 0x71)) {
            check(v2_mode() && (ma || va) && !cpu.GetReg()->iff1 && !cpu.GetReg()->iff2 &&
                  cpu.GetReg()->pc >= 0x8400 && cpu.GetReg()->pc < 0x8800, "WAIT_V2_CONTEXT");
            v2_ports.push_back(p);
            v2_ports.push_back(value);
        }
        if (wait_probe) check(p == 0xe6 || p == 0x31 ||
                              ((va || (r1 && ma && ram[0xa82b])) && !cpu.GetReg()->iff1 && (p == 0x71 || p == 0x32)),
                              "WAIT_UNSAFE_OUT");
        // M203: AUTOEXEC leaves port 30h to the patched system.
        if ((port & 255) == 0xe6 && value == 2) ++irq_writes;
        else if ((port & 255) == 0x31) p31 = value;
        else if ((port & 255) == 0x71) p71 = value;
        else if ((port & 255) == 0x32) p32 = value;
        else check(false, "LSX_GUEST_UNEXPECTED_OUT");
    }
    uint32_t IFCALL now() override { return clocks; }
    void IFCALL past(int32_t delta) override { clocks += delta; budget -= delta; }
    int32_t IFCALL GetRemainclock() override { return budget; }
    void IFCALL SetRemainclock(int32_t value) override { budget = value; }

    std::string name(unsigned fcb) const {
        return std::string(ram.begin() + fcb + 1, ram.begin() + fcb + 12);
    }
    void run(const char *program, const Bytes &child, unsigned tpa) {
        ram[0] = ram[5] = 0xc3;
        word(1, 0xff00);
        word(6, tpa);
        const std::string operand = "zexall     ";
        std::copy(operand.begin(), operand.end(), ram.begin() + 0x5d);
        if (!child.empty()) {
            files["ZEXALL  COM"] = child;
            files["ZEXDOC  COM"] = doc_child.empty() ? child : doc_child;
        }
        std::ifstream in(program, std::ios::binary);
        const Bytes binary{std::istreambuf_iterator<char>(in), {}};
        check(!binary.empty() && binary.size() < 0x4000, "LSX_GUEST_BAD_BINARY");
        std::copy(binary.begin(), binary.end(), ram.begin() + 0x100);
        check(cpu.Init(this, this, this, this, 0xe8), "LSX_GUEST_CPU_INIT");
        if (r1) cpu.SetFlagProfile(va ? Z80CompatFlagProfile::kUpd9002 :
                                   ma ? Z80CompatFlagProfile::kUpd70008 : Z80CompatFlagProfile::kUpd780C);
        auto r = *cpu.GetReg();
        r.pc = 0x100;
        r.sp = tpa - 4;
        r.iff1 = r.iff2 = irq_enabled;
        const unsigned wk31 = tpa == 0xc906 ? 0xe4bf : 0xeebf;
        ram[wk31] = 0x22;
        if (r2) {
            r.intmode = 2;
            r.ireg = tpa == 0xc906 ? 0xe3 : 0xed;
            ram[wk31 - 8] = level;
            ram[wk31 - 7] = mask;
        }
        const unsigned vector = r.ireg << 8;
        word(r.sp, 0);
        cpu.SetMainReg(r);
        for (unsigned i = 0; i < (wait_probe ? 50000000u : 3000000u); ++i) { // M203: VRTC timeouts in flat cases
            r = *cpu.GetReg();
            if (r2 && dma_writes % display_steps) check(!r.iff1 && !r.iff2, "WAIT_DMA_IFF");
            if (r2 && (r.pc == tpa || (r.pc >= 0x100 && r.pc < 0x4000 && ram[r.pc] == 0x76))) {
                check(dma_writes % display_steps == 0, "WAIT_DMA_BEFORE_BDOS_OR_HALT");
                check(r.intmode == 2 && unsigned(r.ireg << 8) == vector && level == 0xf7 && mask == 6 &&
                      ram[wk31 - 8] == level && ram[wk31 - 7] == mask, "WAIT_J_STATE");
                for (unsigned j = 0; j < 16; ++j) check(!ram[vector + j], "WAIT_J_VECTOR_PAGE");
            }
            if (r1 && r.pc >= 0x100 && r.pc < 0x4000 && ram[r.pc] == 0x76) {
                check(!r.iff1 && !r.iff2 && ram[r.pc - 1] == 0xf3 && ram[r.pc + 1] == 0x18, "WAIT_DI_HALT");
                // fatal: LD SP,8EF0h; DI; HALT; JR fatal. Message stops use the normal stack.
                check(fault_active ? r.sp == 0x8ef0 && ram[r.pc - 4] == 0x31 &&
                                     word(r.pc - 3) == 0x8ef0 && ram[r.pc + 2] == 0xf9
                                   : r.sp == 0x7ff0, "WAIT_HALT_SITE");
                stopped = true;
                return;
            }
            if (r.pc == 0xff00) {
                check(word(1) == 0xff00 && word(6) == tpa, "LSX_GUEST_VECTOR_RESTORE");
                check(p31 == 0x22 && p71 == 0xfe && p32 == initial32() && ram[wk31] == 0x22 &&
                      r.iff1 == irq_enabled && r.iff2 == irq_enabled, "LSX_GUEST_ROM_RESTORE");
                return;
            }
            if (r.pc != tpa) {
                cpu.ExecOne();
                continue;
            }
            check(p31 == 0x22 && p71 == 0xfe && p32 == initial32() && r.iff1 == irq_enabled && r.iff2 == irq_enabled,
                  "LSX_GUEST_ROM_RESTORE");
            check(!fault_active, "WAIT_BDOS_AFTER_FAILURE");
            const unsigned de = r.de;
            unsigned a = 0;
            const bool breaking = word(6) != tpa && break_at == static_cast<int>(polls);
            switch (r.bc & 255) {
            case 1:
                if (r1) {
                    check(!va && !keys && console.find(ma ? "AUTO PC-8801MA" : "AUTO PC-8801mkII") !=
                          std::string::npos, "WAIT_AUTO_KEY");
                    ++keys;
                    a = ma ? '1' : '0';
                    break;
                }
                check(wait_probe && keys < (resend ? 4u : 3u), "WAIT_KEY");
                a = (resend ? "20Rx" : ma ? "11x" : "20x")[keys++];
                if (swap_ticket && a == 'R') files.at("WPMEDIA ID ").at(12) ^= 1;
                break;
            case 2:
                if (!breaking) console += static_cast<char>(de);
                ++prints;
                break;
            case 9: {
                auto first = ram.begin() + de;
                auto end = std::find(first, ram.end(), '$');
                check(end != ram.end(), "LSX_GUEST_BAD_STRING");
                console.append(first, breaking && end - first > 1 ? first + 1 : end);
                if (!r1 && short_write && console.find("SAVE_ERROR - STOPPED") != std::string::npos) return;
                ++prints;
                break;
            }
            case 6:
                check(de == 255, "LSX_GUEST_BAD_KEY_READ");
                if (word(6) != tpa) {
                    check(prints > polls, "LSX_GUEST_POLL_WITHOUT_OUTPUT");
                    a = abort_key || key_at == static_cast<int>(polls) ? '0' : 0;
                    ++polls;
                } else {
                    a = menu_key;
                    menu_key = 0;
                }
                break;
            case 0x0f:
                if (name(de) == "ZEXDOC  COM") ++doc_opens;
                if (!files.count(name(de))) a = 255;
                else if (open_failures > 0) {
                    --open_failures;
                    a = 255;
                } else {
                    position = 0;
                    reading = name(de);
                    const auto size = files.at(reading).size();
                    word(de + 16, size & 65535);
                    word(de + 18, size >> 16);
                }
                break;
            case 0x10: {
                const auto key = name(de);
                if (reading == key) {
                    reading.clear();
                } else {
                    check(pending.count(key) == 1, "LSX_GUEST_CLOSE_WITHOUT_OPEN");
                    if (key.substr(8) == "REC" && !pending.at(key).empty()) {
                        check(files.count(key.substr(0, 8) + "LOG") == 1, "LSX_GUEST_CLOSE_ORDER");
                    }
                    files[key] = pending.at(key);
                    pending.erase(key);
                }
                break;
            }
            case 0x11: a = files.count(name(de)) || pending.count(name(de)) ? 0 : 255; break;
            case 0x13: files.erase(name(de)); pending.erase(name(de)); break;
            case 0x16:
                check(!files.count(name(de)), "LSX_GUEST_CREATE_OVERWRITE");
                if (slots) {
                    --slots;
                    pending[name(de)] = {};
                } else a = 255;
                break;
            case 0x1a: dma = de; break;
            case 0x1b: a = 2; r.bc = 512; r.hl = free_clusters; break;
            case 0x5f: check(pending.empty(), "LSX_GUEST_FLUSH_WITH_OPEN_FILE"); break;
            case 0x26:
            case 0x27: {
                check(word(de + 14) == 1 && (wait_probe || word(de + 33) == 0) && word(de + 35) == 0,
                      "LSX_GUEST_BYTE_RECORD");
                check(dma + r.hl <= ram.size(), "LSX_GUEST_DMA_BOUNDS");
                if ((r.bc & 255) == 0x26) {
                    auto &data = pending.at(name(de));
                    if (short_write && ++writes == 2) --r.hl;
                    if (fault == "save" && dma_writes && ++writes == 2) --r.hl;
                    if (write_error && ++writes == 1) a = 1;
                    else data.assign(ram.begin() + dma, ram.begin() + dma + r.hl);
                } else {
                    check(reading == name(de), "LSX_GUEST_READ_WITHOUT_OPEN");
                    const auto &data = files.at(reading);
                    if (wait_probe && dma == 0xa400) {
                        check(position == word(de + 33), "WAIT_OFFSET");
                        if (position == data.size()) {
                            r.hl = 0;
                            a = 1;
                        }
                        check(position + r.hl <= data.size(), "WAIT_LENGTH");
                        std::copy_n(data.begin() + position, r.hl, ram.begin() + dma);
                        position += r.hl;
                        word(de + 33, position);
                    } else {
                        check(data.size() == r.hl && dma == 0x100, "LSX_GUEST_LOAD_BOUNDS");
                        std::copy(data.begin(), data.end(), ram.begin() + dma);
                    }
                    read_seen = true;
                }
                break;
            }
            case 0x0d: ++resets; break;
            // M203: LSX calendar clock, fixed at 2026-12-15 14:22:05.
            case 0x2a: r.hl = 2026; r.de = 12 << 8 | 15; a = 2; break;
            case 0x2c: r.hl = 14 << 8 | 22; r.de = 5 << 8; break;
            default: check(false, "LSX_GUEST_UNEXPECTED_BDOS");
            }
            if (breaking && ((r.bc & 255) == 2 || (r.bc & 255) == 9)) {
                // LSX BREAK leaves the output call via the warm vector.
                ++breaks;
                r.pc = 0;
                cpu.SetMainReg(r);
                continue;
            }
            r.af = (a << 8) | (a == 0 ? 0x40 : 0);
            r.pc = word(r.sp);
            r.sp += 2;
            cpu.SetMainReg(r);
        }
        std::cerr << std::hex << "PC=" << cpu.GetReg()->pc << " SP=" << cpu.GetReg()->sp
                  << " prints=" << prints << " polls=" << polls << " read=" << read_seen << '\n';
        check(false, "LSX_GUEST_STEP_LIMIT");
    }
};
} // namespace

int main(int argc, char **argv) try {
    check(argc == 4, "LSX_GUEST_USAGE");
    Guest guest;
    const std::string mode(argv[3]);
    // Stock SP convention, BDOS 2, ordinary BDOS 9, final BDOS 9, JP 0.
    Bytes child{0x2a,6,0,0xed,0x73,0x70,1,0xf9,
                0x1e,'A',0x0e,2,0xcd,5,0,0x11,0x80,1,0x0e,9,0xcd,5,0};
    const auto append = [&child](std::initializer_list<uint8_t> code) {
        child.insert(child.end(), code);
    };
    if (mode != "ret" && mode != "bdos0" && mode != "jp0")
        append({0x11,0x84,1,0x0e,9,0xcd,5,0});
    if (mode == "trailing") append({0x1e,'X',0x0e,2,0xcd,5,0});
    if (mode == "ret" || mode == "ret-complete") append({0xed,0x7b,0x70,1,0xc9});
    else if (mode == "bdos0" || mode == "bdos0-complete") append({0x0e,0,0xc3,5,0});
    else append({0xc3,0,0});
    child.resize(0x80);
    append({'B','\r','\n','$','T','e','s','t','s',' ','c','o','m','p','l','e','t','e','\r','\n','$'});
    if (mode == "split" || mode == "inline") {
        child.assign({0x11,0x80,1,0x0e,9,0xcd,5,0});
        if (mode == "split") append({0x11,0x8a,1,0x0e,9,0xcd,5,0});
        append({0xc3,0,0});
        child.resize(0x80);
        const std::string split = "AB\r\nTests$ complete\r\n$";
        const std::string inline_marker = "AB\r\nTests complete\r\n$";
        const auto &text = mode == "split" ? split : inline_marker;
        child.insert(child.end(), text.begin(), text.end());
    }
    if (mode.compare(0, 6, "limit-") == 0) {
        const bool over2 = mode.find("over2") != std::string::npos;
        const bool over9 = mode.find("over9") != std::string::npos;
        const unsigned prefix = 8990 + over9; // M203: 171-byte identification header, 6-byte stop reason
        const unsigned marker_at = 0x180 + prefix + 1;
        child.assign({0xdd,0x2e,static_cast<uint8_t>(mode.back() == '0' ? 0 : 255),
                      0x11,0x80,1,0x0e,9,0xcd,5,0});
        append({0x11,static_cast<uint8_t>(marker_at),static_cast<uint8_t>(marker_at >> 8),
                0x0e,9,0xcd,5,0});
        if (over2) append({0x1e,'X',0x0e,2,0xcd,5,0});
        append({0xc3,0,0});
        child.resize(0x80);
        child.insert(child.end(), prefix - 1, 'P');
        append({'\n','$'});
        const std::string marker = "Tests complete\r\n$";
        child.insert(child.end(), marker.begin(), marker.end());
    }
    if (mode == "empty") child.assign({0xc3,0,0});
    if (mode == "auto-no-second-marker") {
        guest.doc_child = child;
        guest.doc_child[23] = 0xc3; // jump to warm boot instead of printing the marker
        guest.doc_child[24] = guest.doc_child[25] = 0;
    }
    if (mode == "auto-late-key") guest.key_at = 2;
    if (mode == "open-retry") guest.open_failures = 1;
    if (mode == "open-fail") guest.open_failures = 2;
    if (mode == "ident-hex") guest.rom[0] = 0x01;
    if (mode == "ident-cr") guest.rom[3] = 0x0d;
    if (mode.compare(0, 5, "ident") == 0) child.clear();
    if (mode == "oversize") child.resize(0x7f00);
    if (mode == "break-2" || mode == "auto-break") guest.break_at = 0;
    if (mode == "break-9") guest.break_at = 1;
    if (mode == "break-marker") guest.break_at = 2;
    guest.abort_key = mode == "abort" || mode == "auto-abort" || mode == "auto-abort-both";
    if (mode == "auto-one" || mode == "auto-abort" || mode == "auto-repeat") guest.menu_key = '1';
    if (mode == "auto-abort-both") guest.menu_key = 'A';
    if (mode == "auto-two") guest.menu_key = '2';
    if (mode == "auto-exit") guest.menu_key = '?';
    if (mode == "auto-flat") guest.flat_retrace = true;
    if (mode == "space") guest.free_clusters = 17;
    if (mode == "directory-full") guest.slots = 1;
    if (mode == "half-pair") guest.files["ZD00    LOG"] = {'x'};
    if (mode == "numbers-full") {
        for (unsigned i = 0; i < 100; ++i) {
            std::string key = "ZD00    LOG";
            key[2] += i / 10;
            key[3] += i % 10;
            guest.files[key] = {'x'};
        }
    }
    guest.write_error = mode == "write-error";
    if (mode.compare(0, 7, "single-") == 0 || mode.compare(0, 11, "cumulative-") == 0) {
        guest.single = mode.front() == 's';
        guest.cumulative = !guest.single;
        guest.inject = mode.back() == 'Q';
        guest.run(argv[1], {}, 0xc906);
        if (guest.single) {
            check(guest.acknowledgments == unsigned(guest.inject) && guest.ram[0x8f01] == guest.inject &&
                  guest.ram[0x8f04] == 32 && !guest.ram[0x8f0f], "WAIT_SINGLE_COUNT");
            if (guest.inject) check(guest.word(0x8f02) == guest.word(0x6000), "WAIT_SINGLE_PC");
        } else {
            const unsigned expected = guest.inject ? 2560 : 0;
            check(guest.word(0x8f10) == 61441 && !guest.word(0x8f12), "WAIT_CUMULATIVE_POLLS");
            check(guest.acknowledgments == expected && guest.rearms == expected &&
                  guest.word(0x8f14) == expected && !guest.ram[0x6000], "WAIT_CUMULATIVE_COUNT");
        }
        return 0;
    }
    if (mode == "clock" || mode == "clock-sticky") {
        guest.clock_probe = true;
        guest.sticky = mode == "clock-sticky";
        guest.run(argv[1], {}, 0xc906);
        check(!guest.timer && !guest.flag, "WAIT_CLOCK_RESTORE");
        check(guest.ram[0x6000] == (guest.sticky ? 6 : 0), "WAIT_CLOCK_STATUS");
        if (!guest.sticky) {
            for (unsigned i = 1; i <= 128; ++i) {
                const auto edge = 0x6500 + 6 * i;
                const unsigned polls = i % 2 ? 48 : 192;
                check(guest.word(edge + 4) == polls && guest.word(edge) - guest.word(edge - 6) == polls / 8,
                      "WAIT_CLOCK_EDGE");
            }
        }
        return 0;
    }
    guest.swap_ticket = mode == "wait-swap";
    guest.resend = mode == "wait-resend" || guest.swap_ticket;
    guest.r2 = mode.compare(0, 7, "wait-r2") == 0;
    guest.slow_ma = mode.compare(0, 9, "wait-r2-s") == 0;
    guest.r1 = guest.r2 || mode.compare(0, 7, "wait-r1") == 0;
    const bool mk = mode.compare(0, 10, "wait-r2-mk") == 0 || mode.compare(0, 10, "wait-r1-mk") == 0;
    const auto separator = mode.find(':');
    if (guest.r1 && separator != std::string::npos) guest.fault = mode.substr(separator + 1);
    if (guest.r1 || mode == "wait" || mode == "wait-short" || mode == "wait-ma" || mode == "wait-timer" || guest.resend) {
        guest.wait_probe = true;
        guest.clock_probe = mode == "wait-timer" || (guest.r1 && !mk);
        guest.va = mode.compare(0, 10, "wait-r1-va") == 0;
        if (guest.va && mode.compare(0, 11, "wait-r1-va2") != 0) guest.signature = 0x29;
        if (guest.fault == "unknown-bank") guest.signature = 0xff;
        if (guest.fault == "wrong-bank") guest.signature ^= 0x30;
        guest.ma = !guest.va && (mode == "wait-ma" || guest.clock_probe);
        guest.short_write = mode == "wait-short" || guest.resend || guest.fault == "short";
        guest.rom = {{'1', '.', static_cast<uint8_t>(guest.ma || guest.va ? '9' : '3'), 0x0d}};
        if (guest.fault == "unknown-version") guest.rom[2] = '7';
        if (guest.fault == "wrong-version") guest.rom[2] = '3';
        for (const auto &name : {"WAITPRB.COM", "WPMEDIA.ID"}) {
            std::ifstream in(std::string(argv[2]) + '/' + name, std::ios::binary);
            const std::string key = std::string(name).substr(0, 7) + ' ' +
                                    (name[8] == 'C' ? "COM" : "ID ");
            guest.files[key] = Bytes{std::istreambuf_iterator<char>(in), {}};
        }
        guest.p32 = guest.initial32();
        const bool fast = (guest.ma && !guest.slow_ma) || guest.va;
        guest.run(argv[1], {}, fast ? 0xd906 : 0xc906);
        check(guest.ram[fast ? 0xeeb8 : 0xe4b8] == (guest.r2 ? 6 : 2) && guest.ram[fast ? 0xe4b8 : 0xeeb8] == 0,
              "WAIT_WKE6_PAGE");
        check(guest.rom_reads == 4 && guest.ext_reads == unsigned(guest.va), "WAIT_IDENT");
        if (guest.r1) {
            const auto &fault = guest.fault;
            const auto saved = static_cast<uint8_t>(guest.initial32());
            const bool v2 = guest.v2_mode() && guest.rom[2] == '9' && !mk;
            const Bytes ports{0xfe, 0x71,0xff, 0x31,0x20, 0x32,static_cast<uint8_t>((saved & ~3) | 2),
                              0x71,0xfe, 0x71,0xff, 0x32,saved, 0x31,0x22, 0x71,0xfe};
            check(guest.v2_reads == (v2 ? 3u : 0u) && guest.v2_ports == (v2 ? ports : Bytes{}),
                  "WAIT_V2_RESTORE_ORDER");
            const bool fatal = fault == "stop" || fault == "map" || fault == "verify" || fault == "verify2";
            check(guest.stopped, "WAIT_STOP_EXPECTED");
            check(guest.fault_active == fatal, "WAIT_FAULT_SITE");
            if (fault == "map") check(guest.deselects == 1, "WAIT_MAP_RELEASE");
            if (fault == "short") check(guest.writes == 2 && guest.keys == 1, "WAIT_NO_RESEND");
            if (fault == "speed") check(guest.speed_reads == (mk ? 1u : 2u), "WAIT_SPEED_READS");
        }
        if (guest.r2 && (guest.fault == "unknown-version" || guest.v2_mode())) {
            check(guest.mask_writes == 1 && !guest.dma_writes, "WAIT_IDENT_NO_PROBE");
        } else if (guest.r2) {
            check(!guest.j_enabled && guest.mask_writes == 5 && guest.acknowledgments >=
                  (guest.fault == "timeout" ? 1u : 6400u), "WAIT_J_RESTORE");
            if (guest.fault == "dma-timeout") check(guest.flat_reads >= 65536, "WAIT_DMA_TIMEOUT");
            const unsigned attempts = guest.fault_active ? 1 : guest.fault == "save" ? 30 :
                                      150 + (guest.fault == "dma-timeout");
            check(guest.dma_writes == attempts * guest.display_steps && !guest.deselects, "WAIT_DMA_COUNT");
        }
        check(!guest.plane && !guest.timer && !guest.flag, "WAIT_RESTORE");
    } else {
        guest.run(argv[1], child, mode == "small" ? 0xa000 : 0xd905);
    }
    if (guest.break_at >= 0) check(guest.breaks == 1, "LSX_GUEST_BREAK_NOT_TAKEN");
    if (mode == "auto-break") check(!guest.doc_opens, "LSX_GUEST_SECOND_CHILD_AFTER_ABORT");
    if (mode == "auto-late-key") check(!guest.doc_opens && guest.polls == 3, "LSX_GUEST_LATE_KEY_SEQUENCE");
    if (mode == "auto-default" || mode == "auto-no-second-marker")
        check(guest.doc_opens == 1, "LSX_GUEST_SECOND_CHILD_NOT_STARTED");
    if (mode.compare(0, 5, "ident") == 0) check(guest.rom_reads == 4 && guest.ext_reads == 1, "LSX_GUEST_ROM_MAPPING");
    if (mode == "open-retry") check(guest.resets == 1 && guest.read_seen, "LSX_GUEST_OPEN_RETRY");
    else if (mode == "open-fail")
        check(guest.resets == 1 && !guest.read_seen && guest.console.find("cannot load") != std::string::npos,
              "LSX_GUEST_OPEN_RETRY");
    else check(guest.resets == 0, "LSX_GUEST_OPEN_RETRY");
    if (mode == "small") check(!guest.read_seen && guest.console.find("TPA too small") != std::string::npos,
                               "LSX_GUEST_TPA_GUARD");
    if (mode == "oversize") check(!guest.read_seen && guest.console.find("cannot load") != std::string::npos,
                                  "LSX_GUEST_SIZE_GUARD");
    if (mode == "write-error") check(guest.console.find("write failed") != std::string::npos,
                                     "LSX_GUEST_WRITE_ERROR");
    if (mode == "auto-repeat") {
        guest.menu_key = '1';
        guest.run(argv[1], child, 0xd905);
    }
    if (mode.compare(0, 5, "auto-") == 0) {
        check(guest.irq_writes == (mode == "auto-repeat" ? 2u : 1u) && guest.ram[0xeeb8] == 2,
              "LSX_GUEST_VRTC_IRQ");
    }
    for (const auto &pair : guest.files) {
        if (pair.first.compare(0, 2, guest.wait_probe ? "WP" : "ZD") != 0 || pair.first[2] == 'M') continue;
        const auto key = pair.first.substr(0, 4) + '.' + pair.first.substr(8);
        std::ofstream out(std::string(argv[2]) + '/' + key, std::ios::binary);
        out.write(reinterpret_cast<const char *>(pair.second.data()), pair.second.size());
        check(out.good(), "LSX_GUEST_OUTPUT");
    }
    std::cout << guest.console;
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
