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

#ifndef CPU_Z80_COMPAT_CPU_H
#define CPU_Z80_COMPAT_CPU_H

#include "z80_compat_bus.h"
#include "z80_compat_registers.h"

#include <cstdint>

// Flag behaviour of the emulated instruction set.
// - kZilog: documented and undocumented Zilog Z80 flags, F bits 5/3 after
//   SCF/CCF always from A. The default; used by the FDC CPU (matches the
//   PC-88VA2 FDC uPD780C-1 measurements of M140).
// - kUpd9002: the Z80 emulation mode of the NEC uPD9002 (PC-88VA V1/V2
//   mode), rules R1-R7 of docs/modernization/uPD9002-zex-results.md. F bits
//   5 and 3 are never held.
// - kUpd780C: the NEC uPD780C as the main CPU of the PC-8001 series and the
//   PC-8801 to MR. kZilog, except that SCF/CCF after an instruction
//   that did not write the flags take bit 3 from A and bit 5 from A OR F
//   (measured on a PC-8801mkII, M208).
// - kUpd70008: the NEC uPD70008 (main CPU of the PC-8801FH and later).
//   kZilog, except that SCF/CCF after an instruction that did not write the
//   flags keep F bits 5/3 in V1H/V2 at 4 MHz and take A AND F in V1S and at
//   8 MHz (measured on a PC-8801MA, M208); see SetUpd70008KeepFlags().
enum class Z80CompatFlagProfile {
	kZilog,
	kUpd9002,
	kUpd780C,
	kUpd70008
};

class Z80CompatCpu {
  public:
	Z80CompatCpu();
	~Z80CompatCpu();

	bool Init(IMemoryAccess *memory, IIOAccess *bus, IClock *clock, IClockCounter *clockcounter,
	          int interrupt_acknowledge_port);
	void Exec();
	// Return the fetched ED suffix, or -1 for other instructions or no fetch.
	int ExecOne();

	void IOCALL Reset(std::uint32_t = 0, std::uint32_t = 0);
	void IOCALL IRQ(std::uint32_t, std::uint32_t asserted);
	void IOCALL NMI(std::uint32_t = 0, std::uint32_t = 0);
	void Wait(bool asserted);

	std::uint32_t IFCALL GetStatusSize();
	bool IFCALL SaveStatus(std::uint8_t *status);
	bool IFCALL LoadStatus(const std::uint8_t *status);

	std::uint32_t GetPC();
	void SetPC(std::uint32_t new_pc);
	void SetReg(const Z80CompatReg &reg);
	void SetMainReg(const Z80CompatReg &reg);
	// Replace only the alternate set (r_af, r_hl, r_de, r_bc).
	void SetAltReg(const Z80CompatReg &reg);
	// Leave the HALT state; PC already points after the HALT.
	void LeaveHalt();
	void SetMemoryBases(std::uint32_t code_base, std::uint32_t data_base);
	void SetFlagProfile(Z80CompatFlagProfile profile);
	Z80CompatFlagProfile GetFlagProfile() const;
	// kUpd70008 only: true where SCF/CCF keep F bits 5/3 (V1H/V2 at 4 MHz),
	// false where they take A AND F (V1S, 8 MHz).
	void SetUpd70008KeepFlags(bool keep);

	// uPD9002 only: reader for the first page of the CPU's native-side
	// physical memory (the x86-style IVT), used by the measured undefined
	// ED 00-3F/74/75/77. Unset readers make the page read as 0x00.
	typedef std::uint8_t (*NativeVectorRead)(void *opaque, std::uint8_t index);
	void SetNativeVectorRead(NativeVectorRead reader, void *opaque);
	const Z80CompatReg *GetReg();
	// First opcode or prefix suffix, during Read8 before prefix bookkeeping.
	bool OpcodeRead() const {
		return code_read_ && (!instruction_fetch_started_ || prefix_fetch_pending_);
	}
	// True while the memory read in progress is an instruction-stream byte
	// (from the code segment), false for an operand access (M135).
	bool CodeRead() const {
		return code_read_;
	}
	bool Halted() const;

  private:
	struct Impl;

	static std::uint8_t ReadMemory(void *opaque, std::uint16_t address);
	static void WriteMemory(void *opaque, std::uint16_t address, std::uint8_t data);
	static std::uint8_t Input(void *opaque, std::uint16_t port);
	static void Output(void *opaque, std::uint16_t port, std::uint8_t data);
	static void ConsumeClock(void *opaque, int clocks);
	static std::uint8_t Acknowledge(void *opaque);
	static unsigned char NativeVector(void *opaque, unsigned char index);

	void SynchronizePublicMirror();
	void ApplyFlagProfile();
	void ApplyInstructionCorrections();
	void ExecuteOne();
	std::uint32_t TranslateCodeAddress(std::uint16_t address) const;
	std::uint32_t TranslateDataAddress(std::uint16_t address) const;

	Z80CompatCpu(const Z80CompatCpu &) = delete;
	Z80CompatCpu &operator=(const Z80CompatCpu &) = delete;

	Impl *impl_;
	IMemoryAccess *memory_;
	IIOAccess *bus_;
	IClock *clock_;
	IClockCounter *clockcounter_;
	std::int32_t lastclock_;
	std::int32_t acknowledge_port_;
	NativeVectorRead native_vector_read_ = nullptr;
	void *native_vector_opaque_ = nullptr;
	bool external_wait_;
	bool irq_asserted_;
	bool instruction_fetch_started_;
	bool prefix_fetch_pending_;
	std::uint8_t first_opcode_;
	std::uint8_t prefixed_opcode_;
	bool restore_iff1_after_instruction_;
	bool materialize_i_flags_after_instruction_;
	bool materialize_r_flags_after_instruction_;
	std::uint32_t code_base_;
	std::uint32_t data_base_;
	bool code_read_ = false;
	Z80CompatFlagProfile flag_profile_;
	bool upd70008_keep_flags_ = false;
	Z80CompatReg public_registers_;
};

using UPD70008C = Z80CompatCpu;
using UPD780C = Z80CompatCpu;

#endif
