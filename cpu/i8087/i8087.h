/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#ifndef VAEG_I8087_H
#define VAEG_I8087_H

#include <stdbool.h>
#include <stdint.h>

enum {
	I8087_DEFAULT_CLOCK_HZ = 8000000U,
	I8087_MIN_CLOCK_HZ = 1000000U,
	I8087_MAX_CLOCK_HZ = 20000000U,
	I8087_STATE_IMAGE_VERSION = 1,
	I8087_STATE_IMAGE_SIZE = 132,
	I8087_DEFAULT_CONTROL = 0x037f,
	I8087_STATUS_IE = 0x0001,
	I8087_STATUS_DE = 0x0002,
	I8087_STATUS_ZE = 0x0004,
	I8087_STATUS_OE = 0x0008,
	I8087_STATUS_UE = 0x0010,
	I8087_STATUS_PE = 0x0020,
	I8087_STATUS_SF = 0x0040,
	I8087_STATUS_IR = 0x0080,
	I8087_STATUS_C0 = 0x0100,
	I8087_STATUS_C1 = 0x0200,
	I8087_STATUS_C2 = 0x0400,
	I8087_STATUS_TOP = 0x3800,
	I8087_STATUS_C3 = 0x4000,
	I8087_STATUS_B = 0x8000,
};

typedef struct {
	uint64_t signif;
	uint16_t sign_exp;
} I8087_RAW80;

enum {
	I8087_TAG_VALID = 0,
	I8087_TAG_ZERO = 1,
	I8087_TAG_SPECIAL = 2,
	I8087_TAG_EMPTY = 3,
};

typedef enum {
	I8087_SLOT_UNDEFINED = 0,
	I8087_SLOT_MEMORY_ARITH,
	I8087_SLOT_REGISTER_ARITH,
	I8087_SLOT_MEMORY_TRANSFER,
	I8087_SLOT_REGISTER_TRANSFER,
	I8087_SLOT_CONTROL,
	I8087_SLOT_TRANSCENDENTAL,
	I8087_SLOT_INTEGER,
	I8087_SLOT_PACKED_BCD,
} I8087_SLOT_CLASS;

typedef enum {
	I8087_EXEC_ABSENT = 0,
	I8087_EXECUTED = 1,
	I8087_EXEC_UNDEFINED = 2,
	I8087_EXEC_BUS_ERROR = 3,
} I8087_EXEC_RESULT;

typedef uint8_t (*I8087_READ8)(void *opaque, uint32_t address);
typedef void (*I8087_WRITE8)(void *opaque, uint32_t address, uint8_t value);

typedef struct {
	void *opaque;
	I8087_READ8 read8;
	I8087_WRITE8 write8;
} I8087_BUS;

typedef struct {
	I8087_BUS bus;
	uint32_t address;
	uint16_t first_word;
	bool first_word_valid;
} I8087_OPERAND;

typedef struct {
	bool enabled;
	uint32_t clock_hz;
} I8087_CONFIG;

typedef struct {
	bool enabled;
	uint32_t clock_hz;
	I8087_RAW80 reg[8];
	uint8_t tag[8];
	uint8_t top;
	uint16_t control;
	uint16_t status;
	uint32_t instruction_address;
	uint32_t data_address;
	uint16_t opcode;
	uint64_t service_remainder;
	uint32_t last_ndp_cycles;
	uint32_t last_cpu_ticks;
	bool busy;
	bool pending_interrupt;
	uint8_t working_flags;
} I8087_STATE;

/* Stable copy-out surface for a read-only debugger or diagnostics panel. */
typedef struct {
	bool enabled;
	uint32_t clock_hz;
	I8087_RAW80 reg[8];
	uint8_t tag[8];
	uint8_t top;
	uint16_t control;
	uint16_t status;
	uint16_t tag_word;
	uint32_t instruction_address;
	uint32_t data_address;
	uint16_t opcode;
	uint64_t service_remainder;
	uint32_t last_ndp_cycles;
	uint32_t last_cpu_ticks;
	bool busy;
	bool pending_interrupt;
} I8087_DEBUG_VIEW;

#ifdef __cplusplus
extern "C" {
#endif

void i8087_config_default(I8087_CONFIG *config);
bool i8087_clock_valid(uint32_t clock_hz);
void i8087_initialize(I8087_STATE *state, const I8087_CONFIG *config);
void i8087_reset(I8087_STATE *state);
void i8087_apply_config(I8087_STATE *state, const I8087_CONFIG *config);

I8087_SLOT_CLASS i8087_classify(uint8_t opcode, uint8_t modrm);
uint32_t i8087_instruction_cycles(uint8_t opcode, uint8_t modrm);
I8087_EXEC_RESULT i8087_execute(I8087_STATE *state, uint8_t opcode,
	uint8_t modrm, const I8087_OPERAND *operand);

/* Convert NDP service cycles to the host scheduler clock with a carried
 * integer residue.  The result is never computed with host floating point. */
uint32_t i8087_service_ticks(I8087_STATE *state, uint32_t ndp_cycles,
	uint32_t cpu_clock_hz);

uint16_t i8087_status(const I8087_STATE *state);
uint16_t i8087_tag_word(const I8087_STATE *state);
uint16_t i8087_control(const I8087_STATE *state);
void i8087_debug_view(const I8087_STATE *state, I8087_DEBUG_VIEW *view);
void i8087_set_control(I8087_STATE *state, uint16_t control);
void i8087_clear_exceptions(I8087_STATE *state);
bool i8087_busy(const I8087_STATE *state);
bool i8087_interrupt_pending(const I8087_STATE *state);
bool i8087_wait_blocked(const I8087_STATE *state);
void i8087_acknowledge_interrupt(I8087_STATE *state);

/* Exact little-endian environment and FSAVE codecs. */
void i8087_store_environment(const I8087_STATE *state, uint8_t image[14]);
void i8087_load_environment(I8087_STATE *state, const uint8_t image[14]);
void i8087_store_state(const I8087_STATE *state, uint8_t image[94]);
void i8087_load_state(I8087_STATE *state, const uint8_t image[94]);

/* M123: on x86 and x86-64 hosts built with GCC or Clang, FPTAN, FPATAN,
 * F2XM1, FYL2X and FYL2XP1 can run on the host x87 (inline assembly) instead
 * of the SoftFloat series. The domain checks, the stack and the status
 * handling stay the same; results may differ from the series in the last
 * bits and between hosts. The setting is not part of the machine state. */
bool i8087_host_fpu_available(void);
void i8087_set_host_fpu(bool enabled);
bool i8087_host_fpu_active(void);

/* Explicit fixed-endian VAEG savestate payload; this is not a C struct dump. */
bool i8087_store_machine_state(const I8087_STATE *state, uint8_t *image,
	uint32_t image_size);
bool i8087_load_machine_state(I8087_STATE *state, const uint8_t *image,
	uint32_t image_size);

#ifdef __cplusplus
}
#endif

#endif
