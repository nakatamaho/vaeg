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
#include "compiler.h"
#include "machine/pccore.h"
#include "cpucore.h"
#include "cpu/upd9002_upd70008.h"
#include "memoryva/memoryva.h"
#include "io/sysportva.h"
#include "io/iocore.h"
#include "io/memctrlva.h"
#include "io/upd9002_regs.h"
#include "io/videova.h"
#include "io/tsp.h"
#include "io/n80_crtc.h"
#include "io/upd3301.h"

static UINT n80_pcg_port;
static REG8 n80_pcg_data;
static unsigned n80_pcg_writes;

static void IOOUTCALL n80_pcg_output(UINT port, REG8 data) {
	n80_pcg_port = port;
	n80_pcg_data = data;
	n80_pcg_writes++;
}

/* Real immediate, ED and block I/O with a deliberately overlapping VA trap.
 * Controls use the identical instruction/port, changing only model or mode. */
static int n80_guest_io_selftest(void) {
	/* Bit 8 is a fixture option (PCG enabled), not a port-address bit.
	 * 04h and 0Bh are neighbouring non-PCG controls. */
	static const UINT16 ports[] = {0x30,  0x31,  0x33,  0x34,  0x35,  0x5c,  0x5d,  0x5e,  0x5f,
	                               0x71,  0x50,  0x52,  0x53,  0x54,  0x55,  0x56,  0x57,  0x58,
	                               0x59,  0x5a,  0x5b,  0x00,  0x01,  0x02,  0x03,  0x0c,  0x0d,
	                               0x0e,  0x0f,  0x04,  0x0b,  0x100, 0x101, 0x102, 0x103, 0x10c,
	                               0x10d, 0x10e, 0x10f, 0x104, 0x10b, 0x64,  0x65,  0x68};
	const UINT8 saved_pcg = np2cfg.pcg_enable;
	const BYTE saved_boot_switch = backupmem[0x1fc2];
	const BOOL saved_sr_present = memoryn80_sr_present;
	const _MEMORYN80 saved = memoryn80;
	const UINT8 saved_video[2] = {memoryn80_video[0], memoryn80_video[1]};
	WORD saved_palette[8];
	const UINT8 saved_plane = memoryva_88_plane, saved31 = memoryva_88_port31;
	const UINT8 saved71 = memoryva_88_xerom;
	const UINT8 saved34 = memoryva_88_alu.port034, saved35 = memoryva_88_alu.port035;
	const WORD saved_grmode = videova.grmode, saved_grres = videova.grres;
	unsigned role, index, form, input, cases = 0;
	int result = SUCCESS;
	CopyMemory(saved_palette, videova.palette, sizeof(saved_palette));
	iocore_create();
	if (iocore_build() != SUCCESS) {
		iocore_destroy();
		return FAILURE;
	}
	memctrlva_bind();
	n80_crtc_bind();
	for (index = 0; index <= 0x0f; index++)
		if (index <= 3 || index >= 0x0c)
			iocore_attachout(index, n80_pcg_output);
	for (role = 0; role < 6 && result == SUCCESS; role++) {
		for (index = 0; index < NELEMENTS(ports) && result == SUCCESS; index++) {
			for (form = 0; form < 3 && result == SUCCESS; form++) {
				for (input = 0; input < 2 && result == SUCCESS; input++) {
					const UINT8 port = (UINT8)ports[index];
					const BOOL pcg = port <= 3 || (port >= 0x0c && port <= 0x0f);
					const BOOL enabled = (ports[index] & 0x100) != 0;
					const BOOL n80 = role == 3 || role == 4;
					/* role 1 is the PC-8801 selection: the independent uPD3301 is
					 * family-wide, so the CRTC/DMA ports are direct there too. */
					const BOOL family = role == 1 || n80;
					const BOOL direct =
					    (input ? ((port == 0x50 || port == 0x51) && family) ||
					                 (n80 && (port == 0x30 || port == 0x5c || port == 0x71 ||
					                          (role == 4 && port == 0x33)))
					           : ((port == 0x30 || port == 0x50 || port == 0x51 || port == 0x64 ||
					               port == 0x65 || port == 0x68) &&
					              family) ||
					                 (n80 && (port == 0x31 || port == 0x71 ||
					                          (port >= 0x52 && port <= 0x5f) ||
					                          (role == 4 && port >= 0x33 && port <= 0x35) ||
					                          (enabled && pcg))));
					np2cfg.pcg_enable = enabled;
					n80_pcg_writes = 0;
					memoryva_pc8801 = role == 1;
					memoryva_pc8001 = role >= 2;
					memoryva_88_mode = 0;
					upd9002_core_initialize();
					upd9002_upd70008_register();
					upd9002_core_reset();
					ZeroMemory(mem, 0x40000);
					STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
					STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
					STOREINTELWORD(mem + (input ? 0x7c : 0x7d) * 4, 0x3000);
					STOREINTELWORD(mem + (input ? 0x7c : 0x7d) * 4 + 2, 0x2000);
					mem[0x20100] = 0x0f;
					mem[0x20101] = 0xff;
					mem[0x20102] = 0xe1;
					mem[0x21000] = form == 0 ? (input ? 0xdb : 0xd3) : 0xed;
					mem[0x21001] = form == 0   ? port
					               : form == 1 ? (input ? 0x78 : 0x79)
					                           : (input ? 0xa2 : 0xa3);
					mem[0x21100] = 0xc1;
					CPU_CS = CPU_DS = 0x2000;
					CS_BASE = DS_BASE = 0x20000;
					CPU_SS = 0x3000;
					SS_BASE = 0x30000;
					CPU_SP = 0x100;
					CPU_BP = 0x200;
					CPU_IP = 0x100;
					CPU_AL = 0xc1;
					CPU_CX = (UINT16)(0xa500 | port);
					CPU_BX = 0x1100;
					CPU_FLAG = 0xf000;
					CPU_REMCLOCK = CPU_BASECLOCK = 100000;
					upd9002_core_step();
					memoryva_88_mode = role != 5;
					memoryn80.model = role == 3 ? 1 : role >= 4 ? 2 : 0;
					memoryn80.port31 = 0;
					memoryn80.port33 = 0x94;
					backupmem[0x1fc2] = 0xa4;
					memoryn80_sr_present = role == 4;
					memoryn80.port71 = 0;
					memoryva_88_plane = 3;
					memoryn80_video[0] = memoryn80_video[1] = 0;
					memoryva_88_alu.port034 = memoryva_88_alu.port035 = 0;
					n80_crtc_reset();
					if (!input) {
						/* Arm observable device state for the direct-route check. */
						if (port == 0x50) {
							n80_crtc.command = UPD3301_RESET;
							n80_crtc.parameter = 2;
						} else if (port == 0x51) {
							n80_crtc.frames = 0x1234;
							n80_crtc.interrupt_request = 1;
						}
					}
					ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
					upd9002_iotrap.control = 3;
					upd9002_iotrap.ranges[0] = upd9002_iotrap.ranges[2] = port;
					upd9002_core_step();
					if (direct) {
						UINT8 expected = port == 0x30   ? (role == 4 ? 0xa5 : 0xa7)
						                 : port == 0x33 ? 0x94
						                 : port == 0x71 ? 0xfe
						                 : (port == 0x50 || port == 0x51) ? 0x00
						                                                  : 0xf8;
						if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0x1002 ||
						    CPU_SP != 0xfa ||
						    (input && (form == 2 ? mem[0x21100] : CPU_AL) != expected) ||
						    (!input &&
						     ((port == 0x31 && memoryn80.port31 != 0xc1) ||
						      (port == 0x33 && memoryn80.port33 != 0xc1) ||
						      (port == 0x34 && memoryva_88_alu.port034 != 0xc1) ||
						      (port == 0x35 && memoryva_88_alu.port035 != 0xc1) ||
						      (port == 0x71 && memoryn80.port71 != 1) ||
						      (port == 0x52 && memoryn80_video[0] != 0xc1) ||
						      (port == 0x53 && memoryn80_video[1] != 0xc1) ||
						      (port >= 0x54 && port <= 0x5b &&
						       videova.palette[port - 0x54] != 0x001f) ||
						      (port >= 0x5c && port <= 0x5f && memoryva_88_plane != port - 0x5c) ||
						      (port == 0x50 &&
						       (n80_crtc.command != UPD3301_RESET || n80_crtc.parameter != 3 ||
						        n80_crtc.reset[2] != 0xc1)) ||
						      (port == 0x51 && (n80_crtc.frames || n80_crtc.interrupt_request)) ||
						      (port == 0x64 &&
						       (n80_crtc_dma.address != 0xf3c1 || n80_crtc_dma.high_next != 1)) ||
						      (port == 0x65 && (n80_crtc_dma.block.terminal != 0x00c1 ||
						                        n80_crtc_dma.high_next != 1)) ||
						      (port == 0x68 && (n80_crtc_dma.mode != 0xc1 ||
						                        n80_crtc_dma.high_next || n80_crtc.dma_started)) ||
						      (port == 0x30 && n80_crtc.width80 != 1))))
							result = FAILURE;
					} else if (CPU_COMPAT_MODE != UPD9002_COMPAT_NATIVE || CPU_IP != 0x3000 ||
					           CPU_SP != 0xf4 || memoryn80.port31 != 0 ||
					           memoryn80.port33 != 0x94 || memoryn80.port71 != 0 ||
					           memoryva_88_plane != 3 || memoryn80_video[0] || memoryn80_video[1] ||
					           memoryva_88_alu.port034 || memoryva_88_alu.port035) {
						result = FAILURE;
					}
					if (direct && !input && pcg) {
						if (n80_pcg_writes != 1 || n80_pcg_port != port || n80_pcg_data != 0xc1)
							result = FAILURE;
					} else if (n80_pcg_writes) {
						result = FAILURE;
					}
					cases++;
					if (result != SUCCESS)
						fprintf(stderr,
						        "%s role=%u port=%02x form=%u input=%u enabled=%u ip=%04x\n",
						        port <= 0x0f ? "M144A_N80_PCG_GUEST_ROUTE" : "M144A_N80_GUEST_IO",
						        role, port, form, input, enabled, CPU_IP);
				}
			}
		}
	}
	ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
	np2cfg.pcg_enable = saved_pcg;
	backupmem[0x1fc2] = saved_boot_switch;
	memoryn80_sr_present = saved_sr_present;
	memoryn80 = saved;
	CopyMemory(memoryn80_video, saved_video, sizeof(saved_video));
	CopyMemory(videova.palette, saved_palette, sizeof(saved_palette));
	memoryva_88_plane = saved_plane;
	memoryva_88_port31 = saved31;
	memoryva_88_xerom = saved71;
	memoryva_88_alu.port034 = saved34;
	memoryva_88_alu.port035 = saved35;
	videova.grmode = saved_grmode;
	videova.grres = saved_grres;
	iocore_destroy();
	if (result == SUCCESS)
		fprintf(stderr, "N80 guest I/O: %u instruction/trap/model cases PASS\n", cases);
	return result;
}

static UINT crtc_output_count;
static UINT crtc_output_ports[256];
static BYTE crtc_output_data[256];

static void IOOUTCALL crtc_output_probe(UINT port, REG8 data) {
	if (crtc_output_count < NELEMENTS(crtc_output_data)) {
		crtc_output_ports[crtc_output_count] = port;
		crtc_output_data[crtc_output_count] = (BYTE)data;
	}
	crtc_output_count++;
}

/* Probe the existing dispatch boundary, not the CRTC geometry implementation.
 * Trapped instructions must still reach the firmware before a device write;
 * untrapped instructions must deliver each byte exactly once, including wraps. */
static int n80_crtc_dispatch_selftest(void) {
	static const BYTE ops[] = {0xd3, 0x41, 0x49, 0x51, 0x59, 0x61, 0x69,
	                           0x71, 0x79, 0xa3, 0xab, 0xb3, 0xbb};
	static const BYTE counts[] = {1, 3, 0};
	const _MEMORYN80 saved_bank = memoryn80;
	const BOOL saved_8001 = memoryva_pc8001, saved_8801 = memoryva_pc8801;
	const BOOL saved_mode = memoryva_88_mode;
	const UPD9002_IOTRAP saved_trap = upd9002_iotrap;
	UINT model, port, trap, form, count, cases = 0;
	const char *problem = NULL;
	iocore_create();
	if (iocore_build() != SUCCESS) {
		iocore_destroy();
		return FAILURE;
	}
	iocore_attachout(0x50, crtc_output_probe);
	iocore_attachout(0x51, crtc_output_probe);
	for (model = 1; model <= 2 && !problem; model++)
		for (port = 0x50; port <= 0x51 && !problem; port++)
			for (trap = 0; trap < 2 && !problem; trap++)
				for (form = 0; form < NELEMENTS(ops) && !problem; form++)
					for (count = 0; count < (form >= 9 ? NELEMENTS(counts) : 1) && !problem;
					     count++) {
						const BOOL block = form >= 9, repeat = form >= 11;
						const BOOL decrement = form == 10 || form == 12;
						const UINT8 b = block ? counts[count] : 3;
						const UINT length = repeat ? (b ? b : 256) : 1;
						const UINT16 hl = block ? (decrement ? 1 : 0xfffe) : 0x4d7a;
						const BYTE register_data[] = {0xc1, b,    (BYTE)port, 0x64, 0x29,
						                              0x4d, 0x7a, 0,          0xc1};
						UINT i, steps;
						memoryva_pc8801 = FALSE;
						memoryva_pc8001 = TRUE;
						memoryva_88_mode = FALSE;
						upd9002_core_initialize();
						upd9002_upd70008_register();
						upd9002_core_reset();
						ZeroMemory(mem, 0x40000);
						STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
						STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
						STOREINTELWORD(mem + 0x7d * 4, 0x3000);
						STOREINTELWORD(mem + 0x7d * 4 + 2, 0x2000);
						mem[0x20100] = 0x0f;
						mem[0x20101] = 0xff;
						mem[0x20102] = 0xe1;
						mem[0x21000] = form ? 0xed : 0xd3;
						mem[0x21001] = form ? ops[form] : (BYTE)port;
						if (block)
							for (i = 0; i < length; i++)
								mem[0x20000 + (UINT16)(decrement ? hl - i : hl + i)] =
								    (BYTE)(0x93 + 37 * i);
						CPU_CS = CPU_DS = 0x2000;
						CS_BASE = DS_BASE = 0x20000;
						CPU_SS = 0x3000;
						SS_BASE = 0x30000;
						CPU_SP = 0x100;
						CPU_BP = 0x200;
						CPU_IP = 0x100;
						CPU_AL = 0xc1;
						CPU_CX = (UINT16)((b << 8) | port);
						CPU_DX = 0x6429;
						CPU_BX = hl;
						CPU_FLAG = 0xf000;
						CPU_REMCLOCK = CPU_BASECLOCK = 100000;
						upd9002_core_step();
						memoryva_88_mode = TRUE;
						memoryn80.model = (UINT8)model;
						ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
						upd9002_iotrap.control = trap ? 2 : 0;
						upd9002_iotrap.ranges[0] = upd9002_iotrap.ranges[2] = (UINT8)port;
						crtc_output_count = 0;
						upd9002_core_step();
						/* The independent models bypass the armed VA firmware trap:
						 * actual byte delivery per instruction, including block I/O. */
						{
							for (steps = 1; steps < 256 && CPU_IP == 0x1000; steps++)
								upd9002_core_step();
							if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0x1002 ||
							    CPU_SP != 0xfa || crtc_output_count != length ||
							    CPU_BX != (block ? (UINT16)(decrement ? hl - length : hl + length)
							                     : hl) ||
							    CPU_CX !=
							        (UINT16)((((UINT8)(b - (block ? length : 0))) << 8) | port))
								problem = "M144A_N80_CRTC_OUTPUT_SEQUENCE";
							for (i = 0; i < length && !problem; i++)
								if (crtc_output_ports[i] != port ||
								    crtc_output_data[i] !=
								        (block ? (BYTE)(0x93 + 37 * i) : register_data[form]))
									problem = "M144A_N80_CRTC_OUTPUT_DATA";
						}
						cases++;
						if (problem)
							fprintf(stderr,
							        "%s model=%u port=%02x trap=%u op=%02x b=%u writes=%u\n",
							        problem, model, port, trap, ops[form], b, crtc_output_count);
					}
	memoryn80 = saved_bank;
	memoryva_pc8001 = saved_8001;
	memoryva_pc8801 = saved_8801;
	memoryva_88_mode = saved_mode;
	upd9002_iotrap = saved_trap;
	iocore_destroy();
	if (!problem)
		fprintf(stderr, "N80 CRTC dispatch: %u instruction/trap/wrap cases PASS\n", cases);
	return problem ? FAILURE : SUCCESS;
}

/* Independent instruction fixture, never copied from private guest software. */
static void enter_memory_fixture(UINT8 opcode, UINT16 hl) {
	memoryva_88_mode = 0;
	upd9002_core_initialize();
	upd9002_upd70008_register();
	upd9002_core_reset();
	STOREINTELWORD(mem + 0xe1 * 4, 0x9000);
	STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x1000);
	mem[0x20100] = 0x0f;
	mem[0x20101] = 0xff;
	mem[0x20102] = 0xe1;
	memset(mem + 0x19000, opcode, 32);
	CPU_CS = 0x2000;
	CS_BASE = 0x20000;
	CPU_DS = 0x1000;
	DS_BASE = 0x10000;
	CPU_SS = 0x3000;
	SS_BASE = 0x30000;
	CPU_SP = CPU_IP = 0x100;
	CPU_BX = hl;
	CPU_FLAG = 0xf000;
	CPU_REMCLOCK = CPU_BASECLOCK = 100000;
	upd9002_core_step();
	memoryva_88_mode = 1;
}

/* M209: execute 16 copies through the real bus, so fractional waits
 * are observed exactly. No display DMA; compare only the extra clocks. */
static SINT32 memory_clocks(UINT8 opcode, UINT16 hl) {
	SINT32 before;
	UINT i;
	enter_memory_fixture(opcode, hl);
	before = CPU_REMCLOCK;
	for (i = 0; i < 16; ++i)
		upd9002_core_step();
	return before - CPU_REMCLOCK;
}

static SINT32 step_clocks(void) {
	const SINT32 before = CPU_REMCLOCK;
	upd9002_core_step();
	return before - CPU_REMCLOCK;
}

/* Even JP NZ to an odd target. LD DE,nn pads to the same PC as CALLN
 * without changing the standard-speed instruction fraction. */
static int va_history_selftest(void) {
	enum { COLD, WARM, CALLN, IRQ, LOAD };
	UINT8 blob[UPD9002_COMPAT_STATE_SIZE];
	UINT va2, text, path;
	for (va2 = 0; va2 < 2; ++va2) {
		pccore.model_va = va2 ? PCMODEL_VA2 : PCMODEL_VA1;
		for (text = 0; text < 2; ++text) {
			for (path = COLD; path <= LOAD; ++path) {
				UINT8 *code = mem + 0x19000;
				SINT32 cost;
				enter_memory_fixture(0, text ? 0xf000 : 0x6000);
				STOREINTELWORD(mem + 0xe2 * 4, 0x200);
				STOREINTELWORD(mem + 0xe2 * 4 + 2, 0x2000);
				mem[0x20200] = 0xcf; /* IRET */
				code[4] = 0xc2;
				STOREINTELWORD(code + 5, 0x9009);
				code[9] = 0x7e;
				code[0] = path == COLD ? 0x7f : 0x7e; /* LD A,A or LD A,(HL) */
				if (path == CALLN) {
					code[1] = code[2] = 0xed;
					code[3] = 0xe2;
				} else {
					code[1] = 0x11;
				}
				upd9002_core_step();
				upd9002_core_step();
				if (path == IRQ)
					upd9002_core_interrupt(0xe2);
				if (path == CALLN || path == IRQ) {
					if (CPU_IP != 0x200 || CPU_COMPAT_MODE != UPD9002_COMPAT_NATIVE)
						return FAILURE;
					upd9002_core_step();
				}
				if (path == LOAD && (upd9002_core_compat_state_save(blob, sizeof(blob)) != SUCCESS ||
				                     upd9002_core_compat_state_load(blob, sizeof(blob)) != SUCCESS))
					return FAILURE;
				if (CPU_IP != 0x9004 || CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008)
					return FAILURE;
				cost = step_clocks();
				if (CPU_IP != 0x9009 || cost != (va2 ? (path == WARM ? 42 : 44)
				                                     : (path == WARM && text ? 46 : 38))) {
					fprintf(stderr, "M209_VA_HISTORY va2=%u text=%u path=%u cost=%d\n", va2, text,
					        path, (int)cost);
					return FAILURE;
				}
				/* VA2 text reads carry half a native clock. Only WARM keeps it.
				 * The separate 10.625 T instruction carry survives IRET/load. */
				if (va2 && text && step_clocks() != (path == COLD ? 20 : path == WARM ? 21 : 22)) {
					fprintf(stderr, "M209_VA_BUS_FRACTION path=%u\n", path);
					return FAILURE;
				}
			}
		}
	}
	return SUCCESS;
}

/* M212: a taken transfer to the next address costs what one elsewhere
 * costs. Every conditional opcode, plain and after DD, with the condition
 * true and false. A read comes before it and a taken JP cc to an odd address
 * after it, whose time shows the VA's data history. */
static SINT32 va_branch_clocks(UINT8 opcode, BOOL prefix, BOOL taken, BOOL away) {
	static const UINT8 flags[] = {0x40, 0x01, 0x04, 0x80};
	const UINT group = opcode & 0xc7;
	const UINT cc = opcode < 0x40 ? (opcode >> 3) & 3 : (opcode >> 3) & 7;
	const UINT length = (group == 0xc0 ? 1 : group == 0x00 ? 2 : 3) + (prefix ? 1 : 0);
	const UINT16 next = (UINT16)(0x900b + length);
	const UINT16 target = (UINT16)(next + (away ? 0x10 : 0));
	const UINT16 landing = taken ? target : next;
	UINT8 *code = mem + 0x19000;
	SINT32 cost;
	UINT i;
	enter_memory_fixture(0x7e, 0x6000); /* LD A,(HL) at 900Ah */
	code[0] = 0x31;                     /* LD SP,0A000h */
	STOREINTELWORD(code + 1, 0xa000);
	code[3] = 0xf1; /* POP AF */
	mem[0x1a000] = (BYTE)((taken ? 1 : 0) == (cc & 1) ? flags[cc >> 1] : 0);
	mem[0x1a001] = 0;
	STOREINTELWORD(mem + 0x1a002, target); /* for RET cc */
	code[4] = 0x01;                        /* LD BC,nn: B for DJNZ */
	STOREINTELWORD(code + 5, taken ? 0x0200 : 0x0100);
	code[7] = 0x21; /* LD HL,6000h */
	STOREINTELWORD(code + 8, 0x6000);
	i = 11;
	if (prefix)
		code[i++] = 0xdd;
	code[i++] = opcode;
	if (group == 0x00) {
		code[i] = away ? 0x10 : 0;
	} else if (group != 0xc0) {
		STOREINTELWORD(code + i, target);
	}
	mem[0x10000 + landing] = (BYTE)((mem[0x1a000] & 0x40) ? 0xca : 0xc2); /* JP Z / JP NZ */
	STOREINTELWORD(mem + 0x10001 + landing, 0x9101);
	for (i = 0; i < 5; ++i)
		upd9002_core_step();
	if (CPU_IP != 0x900b)
		return -1;
	cost = step_clocks();
	if (CPU_IP != landing)
		return -1;
	cost += step_clocks();
	return CPU_IP != 0x9101 ? -1 : cost;
}

static int va_branch_selftest(void) {
	UINT failures = 0, cases = 0, op, mode;
	for (mode = 0; mode < 4; ++mode) {
		pccore.model_va = mode & 1 ? PCMODEL_VA2 : PCMODEL_VA1;
		np2cfg.v1v2_standard = mode >> 1;
		sysportva.a = mode & 2 ? 0 : 0x20;
		for (op = 0; op < 0x200; ++op) {
			const UINT8 code = (UINT8)op;
			const UINT group = code & 0xc7;
			SINT32 cost[2];
			UINT taken;
			if (code != 0x10 && (code & 0xe7) != 0x20 && group != 0xc0 && group != 0xc2 &&
			    group != 0xc4)
				continue;
			for (taken = 0; taken < 2; ++taken) {
				const SINT32 to_next = va_branch_clocks(code, op >> 8, taken, FALSE);
				cost[taken] = va_branch_clocks(code, op >> 8, taken, TRUE);
				++cases;
				if (to_next <= 0 || to_next != cost[taken]) {
					if (++failures <= 4)
						fprintf(stderr,
						        "M212_BRANCH_TO_NEXT va2=%u standard=%u op=%s%02x taken=%u next=%d "
						        "away=%d\n",
						        mode & 1, mode >> 1, op >> 8 ? "dd" : "", code, taken, (int)to_next,
						        (int)cost[taken]);
				}
			}
			if (cost[1] <= cost[0]) {
				fprintf(stderr, "M212_BRANCH_COST op=%02x taken=%d not=%d\n", code, (int)cost[1],
				        (int)cost[0]);
				++failures;
			}
		}
	}
	fprintf(stderr, "M212 conditional transfers: %u cases, %u failures\n", cases, failures);
	return failures ? FAILURE : SUCCESS;
}

/* MA 8 MHz MW ON: no fractional carry, even across boundaries. */
static int wait_carry_selftest(void) {
	UINT8 blob[UPD9002_COMPAT_STATE_SIZE];
	strcpy(np2cfg.extra_machine, "PC-8801MA");
	np2cfg.n88_clock = PCCORE_88_CLOCK_8MHZ;
	np2cfg.v1v2_standard = 0;
	pccore_set_88_clock(TRUE);
	pccore_set_88_memory_wait(TRUE);
	if (memory_clocks(0x00, 0) != 96 || step_clocks() != 6 || step_clocks() != 6) {
		fprintf(stderr, "M209_MW_CARRY_SETUP\n");
		return FAILURE;
	}
	upd9002_core_compat_retem();
	upd9002_core_brkem(0xe1);
	if (step_clocks() != 6 || step_clocks() != 6) {
		fprintf(stderr, "M209_MW_CARRY_ENTER\n");
		return FAILURE;
	}
	if (upd9002_core_compat_state_save(blob, sizeof(blob)) != SUCCESS ||
	    upd9002_core_compat_state_load(blob, sizeof(blob)) != SUCCESS || step_clocks() != 6 ||
	    step_clocks() != 6) {
		fprintf(stderr, "M209_MW_CARRY_LOAD\n");
		return FAILURE;
	}
	np2cfg.v1v2_standard = 1;
	pccore_set_88_clock(TRUE);
	if (step_clocks() != 6 || step_clocks() != 6) {
		fprintf(stderr, "M209_MW_CARRY_MODE\n");
		return FAILURE;
	}
	strcpy(np2cfg.extra_machine, "PC-8801MC"); /* M215: 8MHzH */
	pccore_set_88_memory_wait(TRUE);
	if (step_clocks() != 4) {
		fprintf(stderr, "M209_MW_CARRY_INACTIVE\n");
		return FAILURE;
	}
	strcpy(np2cfg.extra_machine, "PC-8801MA");
	pccore_set_88_memory_wait(TRUE);
	if (step_clocks() != 6 || step_clocks() != 6) {
		fprintf(stderr, "M209_MW_CARRY_MODEL\n");
		return FAILURE;
	}
	return SUCCESS;
}

/* One machine clock per CRTC tick. Check the V/D boundary, a full
 * display interval and the stopped channel without instruction noise. */
static int display_wait_selftest(void) {
	const SINT32 hz = 3993600;
	SINT32 sync, frame, expected, stalled;
	int result = SUCCESS;
	pccore.realclock = hz;
	n80_crtc_reset();
	upd3301_clock_configure(&n80_crtc, hz, 1);
	n80_crtc.display_started = n80_crtc.dma_started = 1;
	sync = (SINT32)(((UINT64)hz * upd3301_sync_us(&n80_crtc) + 999999) / 1000000);
	frame = (SINT32)((UINT64)hz * upd3301_cycle_us(&n80_crtc) / 1000000);
	if (!n80_crtc_vrtc(sync - 1) || n80_crtc_vrtc(sync) ||
	    n80_crtc_bus_stall(sync - 1) != 0) {
		fprintf(stderr, "M209_VRTC_BOUNDARY\n");
		result = FAILURE;
	}
	/* 3000 text bytes of 6 clocks at 4 MHz, or the MA's 24.2% at 8 MHz S. */
	expected = (memoryva_pc8001 || (pccore_88_standard() && pccore_88_clock4())) ? 3000 * 6
	           : pccore_88_standard() ? (frame - sync) * 242 / 1000
	                                  : 0;
	stalled = (SINT32)n80_crtc_bus_stall(frame);
	if (stalled < expected - expected / 500 || stalled > expected + expected / 500) {
		fprintf(stderr, "M209_DMA_SHARE expected=%d got=%d\n", (int)expected, (int)stalled);
		result = FAILURE;
	}
	/* M210: the losses measured on a PC-8801FH (4 MHz), in 1/10000 of a frame. */
	{
		static const struct {
			int hires, rows, loss;
		} fh[] = {{1, 25, 2498}, {1, 20, 2035}, {0, 25, 2813}, {0, 20, 2216}};
		static const UINT times[4][2] = {{18050, 1933}, {17720, 1611}, {16020, 3505}, {16270, 3755}};
		int i;
		for (i = 0; i < 4; i++) {
			const UINT display_us = times[i][0] - times[i][1];
			const int loss = (int)((UINT64)n80_crtc_text_dma_share((UINT)fh[i].rows * 120, display_us,
			                                                       TRUE) *
			                       display_us / times[i][0]);
			if (loss < fh[i].loss - 6 || loss > fh[i].loss + 6) {
				fprintf(stderr, "M210_DMA_FH hires=%d rows=%d got=%d\n", fh[i].hires, fh[i].rows, loss);
				result = FAILURE;
			}
		}
	}
	n80_crtc.dma_started = 0;
	if (n80_crtc_bus_stall(2 * frame) != 0) {
		fprintf(stderr, "M209_DMA_STOPPED\n");
		result = FAILURE;
	}
	n80_crtc_reset();
	pccore.realclock = 0;
	return result;
}

/* M210: the PC-8001 family (M215: except the mkIISR's M1) takes the PC-8801mkII's waits in every mode, at
 * its 4 MHz and whatever the VA's speed input says. The plain PC-8001 has no
 * CRTC of its own: its text DMA follows the VA's frame. */
static int n80_wait_selftest(void) {
	const _MEMORYN80 saved = memoryn80;
	const UINT8 saved_a = sysportva.a, saved_vrtc = tsp.sysp4vsync;
	SINT32 nop, store, stalled;
	UINT model, speed;
	int result = SUCCESS;
	memoryva_pc8801 = FALSE;
	memoryva_pc8001 = TRUE;
	memoryn80.port31 = memoryn80.port33 = 0;
	memoryva_88_plane = 3; /* the fixture's code is in the N80 GVRAM window */
	memoryva_88_alu.gvam = 0;
	for (speed = 0; speed < 2; speed++) {
		sysportva.a = speed ? 0x20 : 0;
		for (model = 0; model <= 2; model++) {
			memoryn80.model = (UINT8)model;
			nop = memory_clocks(0x00, 0);
			store = memory_clocks(0x77, 0xc000);
			/* M215: the mkIISR (model 2) does not wait in M1. */
			if (nop != 16 * (model == 2 ? 4 : 5) || store != 16 * (model == 2 ? 7 : 8)) {
				fprintf(stderr, "M210_N80_M1 model=%u speed=%u nop=%d write=%d\n", model, speed,
				        (int)nop, (int)store);
				result = FAILURE;
			}
			if (model && display_wait_selftest() != SUCCESS) {
				fprintf(stderr, "M210_N80_DISPLAY model=%u speed=%u\n", model, speed);
				result = FAILURE;
			}
		}
	}
	/* The plain PC-8001 follows the guest's CRTC and DMA writes: 25 rows of 80
	 * columns and 20 pairs take 36.0% of the display period, so 16 stores of
	 * 8 clocks last 200; 20 rows take 28.8% (180). */
	{
		static const UINT8 rows[2] = {24, 19}, lines[2] = {0x67, 0x69};
		const UPD3301 crtc = n80_crtc;
		const PC88_TEXT_DMA dma = n80_crtc_dma;
		UINT i;
		memoryn80.model = 0;
		tsp.sysp4vsync = 0;
		for (i = 0; i < 2; i++) {
			const SINT32 wanted = i ? 180 : 200;
			n80_crtc_reset();
			n80_crtc_follow_out(0x51, 0x00);
			n80_crtc_follow_out(0x50, 78);
			n80_crtc_follow_out(0x50, rows[i]);
			n80_crtc_follow_out(0x50, lines[i]);
			n80_crtc_follow_out(0x50, 0xe6);
			n80_crtc_follow_out(0x50, 19);
			n80_crtc_follow_out(0x51, 0x20);
			store = memory_clocks(0x77, 0xc000);
			n80_crtc_follow_out(0x68, 0xc4);
			stalled = memory_clocks(0x77, 0xc000);
			tsp.sysp4vsync = 0x20;
			nop = memory_clocks(0x77, 0xc000);
			tsp.sysp4vsync = 0;
			if (stalled < wanted - 2 || stalled > wanted + 2 || store != 128 || nop != 128) {
				fprintf(stderr, "M210_PC8001_DMA case=%u display=%d dma_off=%d vrtc=%d\n", i,
				        (int)stalled, (int)store, (int)nop);
				result = FAILURE;
			}
		}
		n80_crtc = crtc;
		n80_crtc_dma = dma;
	}
	tsp.sysp4vsync = saved_vrtc;
	memoryn80 = saved;
	sysportva.a = saved_a;
	memoryva_pc8001 = FALSE;
	memoryva_pc8801 = TRUE;
	return result;
}

/* M215: the mkIISR to MR (no DIP SW1-7, no memory-wait item) wait one clock
 * in M1 at V1S while the text is displayed, and not at all at V1H/V2 or once
 * the DMA or the CRTC has stopped. The CRTC clock is off (pccore.realclock),
 * so only the M1 wait is counted here. */
static int sr_wait_selftest(void) {
	const UPD3301 crtc = n80_crtc;
	const UINT8 saved_a = sysportva.a;
	const BYTE saved_v1 = backupmem[0x1fc5];
	UINT i;
	int result = SUCCESS;
	memoryva_88_plane = 3;
	memoryva_88_alu.gvam = 0;
	backupmem[0x1fc5] |= 0x01; /* V1 */
	for (i = 0; i < 8; i++) {
		const BOOL standard = (i & 1) != 0, dma = (i & 2) != 0, crtc_on = (i & 4) != 0;
		SINT32 nop, wanted;
		n80_crtc_reset();
		n80_crtc.dma_started = dma ? 1 : 0;
		n80_crtc.display_started = crtc_on ? 1 : 0;
		np2cfg.v1v2_standard = standard ? 1 : 0;
		pccore_set_88_fixed_4mhz();
		nop = memory_clocks(0x00, 0);
		wanted = 16 * 2 * ((standard && dma && crtc_on) ? 5 : 4);
		if (nop != wanted) {
			fprintf(stderr, "M215_SR_M1 standard=%d dma=%d crtc=%d nop=%d wanted=%d\n", (int)standard,
			        (int)dma, (int)crtc_on, (int)nop, (int)wanted);
			result = FAILURE;
		}
	}
	pccore_set_88_clock(FALSE);
	sysportva.a = saved_a;
	n80_crtc = crtc;
	backupmem[0x1fc5] = saved_v1;
	return result;
}

static int memory_wait_selftest(void) {
	/* M215: the MA's waits, but the last two have none at 8 MHz (8MHzH). */
	static const char *const as_ma[] = {"PC-8801FH",  "PC-8801MH", "PC-8801FA",  "PC-8801FE",
	                                    "PC-8801MA2", "PC-98DO",   "PC-8801FE2", "PC-8801MC"};
	char saved_machine[sizeof(np2cfg.extra_machine)];
	const UINT32 saved_realclock = pccore.realclock;
	const UINT8 saved_wait = np2cfg.n88_memory_wait, saved_clock = np2cfg.n88_clock;
	const UINT8 saved_standard = np2cfg.v1v2_standard, saved_model = pccore.model_va;
	const UINT8 saved31 = memoryva_88_port31, saved32 = sysportva.port032;
	const UINT8 saved_plane = memoryva_88_plane, saved_vrtc = tsp.sysp4vsync;
	const UINT8 saved_gvam = memoryva_88_alu.gvam, saved_dic = memoryva_88_dic.enable;
	static const struct {
		UINT8 clock, standard, opcode;
		SINT32 plain, off, on;
	} cases[] = {{PCCORE_88_CLOCK_4MHZ, 1, 0x00, 128, 160, 160}, /* M1 */
	             {PCCORE_88_CLOCK_4MHZ, 1, 0x3e, 224, 256, 288}, /* immediate */
	             {PCCORE_88_CLOCK_4MHZ, 1, 0x77, 224, 256, 256},
	             {PCCORE_88_CLOCK_4MHZ, 0, 0x7e, 224, 224, 288}, /* read */
	             {PCCORE_88_CLOCK_4MHZ, 0, 0x77, 224, 224, 256}, /* write */
	             {PCCORE_88_CLOCK_8MHZ, 0, 0x77, 112, 144, 176},
	             {PCCORE_88_CLOCK_8MHZ, 0, 0x7e, 112, 144, 176},
	             {PCCORE_88_CLOCK_8MHZ, 1, 0x7e, 112, 144, 176}};
	UINT i;
	int result = SUCCESS;
	memcpy(saved_machine, np2cfg.extra_machine, sizeof(saved_machine));
	pccore.realclock = 0; /* disable the M180 display-share fixture */
	memoryva_pc8001 = FALSE;
	memoryva_pc8801 = TRUE;
	memoryva_88_plane = 3;
	memoryva_88_dic.enable = 1;
	memoryva_88_alu.gvam = 0;
	for (i = 0; i < NELEMENTS(cases); i++) {
		SINT32 off, on;
		UINT j;
		strcpy(np2cfg.extra_machine, "PC-8801MA");
		np2cfg.n88_clock = cases[i].clock;
		np2cfg.v1v2_standard = cases[i].standard;
		pccore_set_88_clock(TRUE);
		np2cfg.n88_memory_wait = 0;
		pccore_set_88_memory_wait(TRUE);
		off = memory_clocks(cases[i].opcode, 0xb000);
		if (display_wait_selftest() != SUCCESS)
			result = FAILURE;
		np2cfg.n88_memory_wait = 1;
		for (j = 0; j < NELEMENTS(as_ma); ++j) {
			const BOOL no_wait = j >= 6 && cases[i].clock == PCCORE_88_CLOCK_8MHZ;
			SINT32 model_off, model_on;
			strcpy(np2cfg.extra_machine, as_ma[j]);
			np2cfg.n88_memory_wait = 0;
			pccore_set_88_memory_wait(TRUE);
			model_off = memory_clocks(cases[i].opcode, 0xb000);
			np2cfg.n88_memory_wait = 1;
			pccore_set_88_memory_wait(TRUE);
			model_on = memory_clocks(cases[i].opcode, 0xb000);
			if (model_off != (no_wait ? cases[i].plain : cases[i].off) ||
			    model_on != (no_wait ? cases[i].plain : cases[i].on)) {
				fprintf(stderr, "M215_MW_MODEL model=%s case=%u off=%d on=%d\n", as_ma[j], i,
				        (int)model_off, (int)model_on);
				result = FAILURE;
			}
		}
		strcpy(np2cfg.extra_machine, "PC-8801MA");
		pccore_set_88_memory_wait(TRUE);
		strcpy(np2cfg.extra_machine, "PC-8801MA2"); /* pending, not applied */
		on = memory_clocks(cases[i].opcode, 0xb000);
		if (cases[i].clock == PCCORE_88_CLOCK_8MHZ) {
			memoryva_88_plane = 0;
			if (memory_clocks(cases[i].opcode, 0xc000) != 192 ||
			    memory_clocks(cases[i].opcode, 0xb000) != on) {
				fprintf(stderr, "M209_MW_PLANE case=%u\n", i);
				result = FAILURE;
			}
			memoryva_88_plane = 3;
			sysportva.port032 = 0;
			if (memory_clocks(cases[i].opcode, 0xf000) !=
			    (cases[i].standard || cases[i].opcode == 0x7e ? 176 : 160)) {
				fprintf(stderr, "M209_MW_TEXT case=%u\n", i);
				result = FAILURE;
			}
		}
		if (off != cases[i].off || on != cases[i].on) {
			fprintf(stderr, "M209_MW_CLOCKS case=%u extra=%d\n", i, (int)(on - off));
			result = FAILURE;
		}
	}
	if (wait_carry_selftest() != SUCCESS)
		result = FAILURE;
	pccore_set_88_memory_wait(FALSE);
	pccore_set_88_clock(FALSE);
	sysportva.a &= (UINT8)~0x20;
	pccore_set_mkii_sw17(FALSE);
	memoryva_88_port31 = 2;
	if (memory_clocks(0x7e, 0x6000) != 256 || memory_clocks(0x00, 0) != 160) {
		fprintf(stderr, "M209_MKII_OFF\n");
		result = FAILURE;
	}
	if (display_wait_selftest() != SUCCESS)
		result = FAILURE;
	pccore_set_mkii_sw17(TRUE);
	memoryva_88_port31 = 0;
	if (memory_clocks(0x7e, 0x6000) != 256) {
		fprintf(stderr, "M209_MKII_ROM\n");
		result = FAILURE;
	}
	memoryva_88_port31 = 2;
	if (memory_clocks(0x7e, 0x6000) != 288 || memory_clocks(0x7e, 0xa000) != 256 ||
	    memory_clocks(0x77, 0x6000) != 256 || memory_clocks(0x3e, 0xb000) != 256) {
		fprintf(stderr, "M209_MKII_DATA_ONLY\n");
		result = FAILURE;
	}
	memoryva_88_plane = 0;
	memoryva_88_alu.gvam = 1; /* 32h is not a mkII GVAM control */
	if (memory_clocks(0x7e, 0xc000) != 256 || memory_clocks(0x7e, 0x6000) != 288) {
		fprintf(stderr, "M209_MKII_PLANE\n");
		result = FAILURE;
	}
	pccore_set_88_dip_ports(FALSE, 0, 0, 0, 0);
	if (memory_clocks(0x00, 0) != 128) {
		fprintf(stderr, "M209_MKII_INACTIVE\n");
		result = FAILURE;
	}
	if (sr_wait_selftest() != SUCCESS)
		result = FAILURE;
	if (n80_wait_selftest() != SUCCESS)
		result = FAILURE;
	memoryva_pc8801 = FALSE;
	memoryva_88_plane = 3;
	memoryva_88_alu.gvam = 0;
	tsp.sysp4vsync = sysportva.a = sysportva.port032 = 0;
	if (va_history_selftest() != SUCCESS) {
		fprintf(stderr, "M209_VA_HISTORY_TRANSITION\n");
		result = FAILURE;
	}
	if (va_branch_selftest() != SUCCESS)
		result = FAILURE;
	for (i = 0; i < 4; i++) {
		SINT32 read, write;
		tsp.sysp4vsync = 0;
		np2cfg.v1v2_standard = i >= 2; /* opposite pending speed */
		pccore.model_va = i & 1 ? PCMODEL_VA2 : PCMODEL_VA1;
		sysportva.a = i < 2 ? 0 : 0x20;
		sysportva.port032 = 0x10;
		read = memory_clocks(0x7e, 0xf000);
		write = memory_clocks(0x77, 0xffff);
		sysportva.port032 = 0;
		if (read != (i < 2 ? (i ? 340 : 292) : 198) ||
		    write != (i < 2 ? (i ? 332 : 288) : 200) ||
		    memory_clocks(0x7e, 0xf000) - read != (i < 2 ? (i ? 8 : 0) : 208) ||
		    memory_clocks(0x77, 0xffff) - write != (i < 2 ? (i ? 8 : 0) : 208) ||
		    memory_clocks(0x7e, 0xefff) != read) {
			fprintf(stderr, "M209_TEXT_CLOCKS case=%u read=%d write=%d\n", i, (int)read, (int)write);
			result = FAILURE;
		}
		memoryva_88_plane = 0;
		if (memory_clocks(0x7e, 0xc000) != read + (i < 2 ? 0 : 48) ||
		    memory_clocks(0x77, 0xc000) != write || memory_clocks(0x7e, 0xb000) != read) {
			fprintf(stderr, "M209_VA_PLANE case=%u\n", i);
			result = FAILURE;
		}
		memoryva_88_plane = 3;
		tsp.sysp4vsync = 0x20;
		read = memory_clocks(0x7e, 0xb000);
		if (read != (i < 2 ? (i ? 340 : 256) : 160) ||
		    memory_clocks(0x7e, 0xf000) - read != (i < 2 ? (i ? 48 : 16) : 208) ||
		    memory_clocks(0, 0) != (i < 2 ? 80 : 44)) {
			fprintf(stderr, "M209_VA_VRTC case=%u read=%d\n", i, (int)read);
			result = FAILURE;
		}
		memoryva_88_mode = 0;
		if (step_clocks() != 1 || step_clocks() != 2) {
			fprintf(stderr, "M209_VA_V3_COST case=%u\n", i);
			result = FAILURE;
		}
	}
	tsp.sysp4vsync = saved_vrtc;
	pccore.realclock = saved_realclock;
	memcpy(np2cfg.extra_machine, saved_machine, sizeof(saved_machine));
	np2cfg.n88_memory_wait = saved_wait;
	np2cfg.n88_clock = saved_clock;
	np2cfg.v1v2_standard = saved_standard;
	pccore.model_va = saved_model;
	memoryva_88_port31 = saved31;
	sysportva.port032 = saved32;
	memoryva_88_plane = saved_plane;
	memoryva_88_alu.gvam = saved_gvam;
	memoryva_88_dic.enable = saved_dic;
	return result;
}

int upd780_main_role_selftest(void) {
	static const UINT8 code[] = {
	    0xcb, 0x47, /* BIT 0,A: H distinguishes the main CPUs */
	    0x00,       /* NOP: four uPD780 T states, not VA measured cost */
	    0x00, 0x00, /* NOP at S, then S with CPU speed 50% */
	    0xed, 0x20, /* undefined uPD780 instruction, not VA native-vector read */
	    0xed, 0xed, /* not CALLN on the uPD780 */
	    0xed, 0xfd  /* not RETEM on the uPD780 */
	};
	static const UINT8 roles[][2] = {{0, 0}, {1, 0}, {0, 1}, {0, 0}, {1, 0}};
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	const UINT8 saved_mode = memoryva_88_mode;
	const UINT8 saved_port_a = sysportva.a;
	const UINT saved_multiple = np2cfg.multiple;
	const UINT8 saved_speed = np2cfg.cpu_speed;
	UINT i;
	int result = SUCCESS;

	np2cfg.multiple = PCCORE_STANDARD_MULTIPLE;
	np2cfg.cpu_speed = 100;
	pccore_clockrestore();
	memoryva_88_mode = 0;
	for (i = 0; i < NELEMENTS(roles); i++) {
		SINT32 before;
		const BOOL standalone = roles[i][0] || roles[i][1];
		memoryva_pc8801 = roles[i][0];
		memoryva_pc8001 = roles[i][1];
		upd9002_core_initialize();
		upd9002_upd70008_register();
		upd9002_core_reset();
		ZeroMemory(mem, 0x40000);
		STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
		STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
		mem[0x20100] = 0x0f;
		mem[0x20101] = 0xff;
		mem[0x20102] = 0xe1;
		CopyMemory(mem + 0x21000, code, sizeof(code));
		CPU_CS = CPU_DS = 0x2000;
		CS_BASE = DS_BASE = 0x20000;
		CPU_SS = 0x3000;
		SS_BASE = 0x30000;
		CPU_SP = 0x100;
		CPU_BP = 0x200;
		CPU_IP = 0x100;
		CPU_AL = 1;
		CPU_BX = 0xbeef;
		CPU_FLAG = 0xf000;
		CPU_REMCLOCK = CPU_BASECLOCK = 100000;
		upd9002_core_step(); /* board bootstrap hands off to selected CPU */
		upd9002_core_step(); /* BIT */
		if ((pccore_main_cpu_is_upd780() != standalone) ||
		    ((CPU_FLAG & 0x10) != (standalone ? 0x10 : 0))) {
			fprintf(stderr, "M139_MAIN_CPU_BIT_PROFILE role=%u flags=%04x\n", i, CPU_FLAG);
			result = FAILURE;
			break;
		}
		before = CPU_REMCLOCK;
		upd9002_core_step(); /* NOP */
		if (standalone && before - CPU_REMCLOCK != 4) {
			fprintf(stderr, "M139_MAIN_CPU_TSTATES role=%u elapsed=%d\n", i,
			        (int)(before - CPU_REMCLOCK));
			result = FAILURE;
			break;
		}
		if (standalone) {
			UINT op;
			memoryva_88_mode = 1;
			sysportva.a &= (UINT8)~0x20;
			for (op = 0; op < 2; op++) {
				pccore_set_cpu_speed(op ? 50 : 100);
				before = CPU_REMCLOCK;
				upd9002_core_step();
				/* M147: S doubles the PC-8801's cost; the PC-8001 family
				 * has no H/S input (it reaches 4 MHz through the CPU
				 * multiple instead). M210: it waits one clock in M1. */
				const SINT32 expected = roles[i][1] ? (op ? 10 : 5) : (op ? 16 : 8);
				if (before - CPU_REMCLOCK != expected) {
					fprintf(stderr, "M139_MAIN_CPU_CLOCK_SCALE role=%u case=%u\n", i, op);
					result = FAILURE;
					break;
				}
			}
			memoryva_88_mode = 0;
			sysportva.a = saved_port_a;
			pccore_set_cpu_speed(100);
			if (result != SUCCESS) {
				break;
			}
			for (op = 0; op < 3; op++) {
				upd9002_core_step();
				if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_COMPAT_RETURN_PENDING ||
				    CPU_IP != 0x1007 + op * 2 || CPU_BX != 0xbeef) {
					fprintf(stderr, "M139_MAIN_CPU_NATIVE_OPCODE role=%u op=%u\n", i, op);
					result = FAILURE;
					break;
				}
			}
		}
		if (result != SUCCESS) {
			break;
		}
	}
	if (result == SUCCESS)
		result = n80_guest_io_selftest();
	if (result == SUCCESS)
		result = n80_crtc_dispatch_selftest();
	if (result == SUCCESS)
		result = memory_wait_selftest();
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	memoryva_88_mode = saved_mode;
	sysportva.a = saved_port_a;
	np2cfg.multiple = saved_multiple;
	np2cfg.cpu_speed = saved_speed;
	pccore_clockrestore();
	upd9002_core_reset();
	if (result == SUCCESS) {
		fprintf(
		    stderr,
		    "main CPU roles: VA/PC-8801/PC-8001 reset selection, BIT, T states, native-opcode isolation PASS\n");
	}
	return result;
}
