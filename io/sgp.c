/*
 * sgp.c: PC-88VA Super Graphic Processor
 */

#include "compiler.h"
#include "machine/clockscale.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "iocoreva.h"
#include "memoryva.h"
#include "gvramva.h"
#include "sgp.h"
#include "bmsio.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#define SWAPWORD(x) (((x) << 8) | ((x) >> 8))

enum {
	// func
	FUNC_FETCH_COMMAND = 0,
	FUNC_EXEC_BITBLT,
	FUNC_EXEC_BITBLT_HD,
	FUNC_EXEC_CLS,
	FUNC_EXEC_LINE_X,
	FUNC_EXEC_LINE_Y,
	FUNC_EXEC_SCAN_RIGHT,
	FUNC_EXEC_SCAN_LEFT,
};

_SGP sgp;
static CLOCKSCALE sgp_clock_scale = {1, 1, 0};

/* Optional, test-only SGP command trace.  The normal emulator path is silent. */
static void sgp_scan_trace(const char *format, ...) {
	static int enabled = -1;
	va_list ap;

	if (enabled < 0) {
		enabled = (getenv("VAEG_SGP_SCAN_TRACE") != NULL) ? 1 : 0;
	}
	if (!enabled) {
		return;
	}
	va_start(ap, format);
	fputs("SGP_SCAN: ", stderr);
	vfprintf(stderr, format, ap);
	fputc('\n', stderr);
	va_end(ap);
}

BOOL sgp_speed_mode_valid(UINT mode) {
	return (mode < SGP_SPEED_MODE_COUNT);
}

BOOL sgp_speed_multiplier_valid(UINT multiple) {
	return ((multiple >= 1) && (multiple <= SGP_SPEED_MULTIPLIER_MAX));
}

BOOL sgp_speed_ratio(UINT mode, UINT custom_multiple, UINT cpu_multiple, UINT32 *numerator,
                     UINT32 *denominator) {
	if ((numerator == NULL) || (denominator == NULL) || !sgp_speed_mode_valid(mode)) {
		return (FAILURE);
	}
	switch (mode) {
	case SGP_SPEED_MODEL_DEFAULT:
		*numerator = 1;
		*denominator = 1;
		break;

	case SGP_SPEED_FOLLOW_CPU:
		if (!pccore_cpu_multiple_valid(cpu_multiple)) {
			return (FAILURE);
		}
		*numerator = cpu_multiple;
		*denominator = PCCORE_STANDARD_MULTIPLE;
		break;

	case SGP_SPEED_CUSTOM:
		if (!sgp_speed_multiplier_valid(custom_multiple)) {
			return (FAILURE);
		}
		*numerator = custom_multiple;
		*denominator = 1;
		break;

	default:
		return (FAILURE);
	}
	return (SUCCESS);
}

UINT32 sgp_model_clock(UINT model_va) {
	if (model_va == PCMODEL_VA2) {
		return (PCBASECLOCK40 * 2);
	}
	return (PCBASECLOCK40);
}

UINT32 sgp_effective_clock(void) {
	UINT32 numerator;
	UINT32 denominator;
	UINT32 model_clock;

	model_clock = sgp_model_clock(pccore.model_va);
	if (sgp_speed_ratio(np2cfg.sgp_speed_mode, np2cfg.sgp_multiplier, pccore_cpu_multiple(),
	                    &numerator, &denominator) != SUCCESS) {
		return (model_clock);
	}
	return ((UINT32)(((UINT64)model_clock * numerator) / denominator));
}

void sgp_configure_speed(void) {
	UINT32 numerator;
	UINT32 denominator;
	UINT32 model_multiple;

	if (sgp_speed_ratio(np2cfg.sgp_speed_mode, np2cfg.sgp_multiplier, pccore_cpu_multiple(),
	                    &numerator, &denominator) != SUCCESS) {
		np2cfg.sgp_speed_mode = SGP_SPEED_MODEL_DEFAULT;
		np2cfg.sgp_multiplier = 1;
		numerator = 1;
		denominator = 1;
	}
	model_multiple = sgp_model_clock(pccore.model_va) / PCBASECLOCK40;
	numerator *= model_multiple;
	clockscale_configure(&sgp_clock_scale, numerator, denominator);
}

UINT64 sgp_scale_elapsed(UINT32 elapsed) {
	return (clockscale_apply(&sgp_clock_scale, elapsed));
}

/*
 * M128: command costs calibrated against SGPBENCH 2 on the PC-88VA and the
 * PC-88VA2 (docs/modernization/upd92017-sgp.md, "Measured timing"). The
 * charges below are the former nominal ones, multiplied per model and per
 * class by these factors (1/256 units); the remainder is carried so that
 * small charges keep their fractions. Classes: setup (command fetch and
 * the descriptors), BITBLT/PATBLT words and lines, CLS words. LINE and SCAN
 * have no measurement and keep their nominal cost.
 */
#ifndef SGP_SCALE_VA_SETUP
#define SGP_SCALE_VA_SETUP 370
#define SGP_SCALE_VA_BLT 452
#define SGP_SCALE_VA_CLS 525
#define SGP_SCALE_VA2_SETUP 541
#define SGP_SCALE_VA2_BLT 519
#define SGP_SCALE_VA2_CLS 443
#endif
enum { SGP_COST_SETUP = 0, SGP_COST_BLT, SGP_COST_CLS, SGP_COST_NOMINAL, SGP_COST_CLASSES };

static const UINT16 sgp_cost_scale[2][SGP_COST_CLASSES] = {
    /* PC-88VA */ {SGP_SCALE_VA_SETUP, SGP_SCALE_VA_BLT, SGP_SCALE_VA_CLS, 256},
    /* PC-88VA2 */ {SGP_SCALE_VA2_SETUP, SGP_SCALE_VA2_BLT, SGP_SCALE_VA2_CLS, 256},
};
static UINT32 sgp_cost_fraction;

static void sgp_charge(int cost_class, UINT32 units) {
	UINT32 scaled;

	scaled = units * sgp_cost_scale[(pccore.model_va == PCMODEL_VA2) ? 1 : 0][cost_class] +
	         sgp_cost_fraction;
	sgp.remainclock -= (SINT32)(scaled >> 8);
	sgp_cost_fraction = scaled & 0xff;
}

// ----

static REG16 MEMCALL mainw_rd(UINT32 address) {
	return *(REG16 *)(mem + address);
}

static void MEMCALL mainw_wt(UINT32 address, REG16 value) {
	*(REG16 *)(mem + address) = value;
}

static REG16 MEMCALL bmsw_rd(UINT32 address) {
	UINT32 offset;

	if (bmsio.bank == 0) {
		return mainw_rd(address);
	}
	address -= 0x080000L;
	offset = ((UINT32)(bmsio.bank - 1) << 17) + address;
	if (!bmsio.nomem && (bmsiowork.bmsmem != NULL) && (offset + 1 < bmsiowork.bmsmemsize)) {
		return *(REG16 *)(bmsiowork.bmsmem + offset);
	} else {
		return 0xffff;
	}
}

static void MEMCALL bmsw_wt(UINT32 address, REG16 value) {
	UINT32 offset;

	if (bmsio.bank == 0) {
		mainw_wt(address, value);
		return;
	}
	address -= 0x080000L;
	offset = ((UINT32)(bmsio.bank - 1) << 17) + address;
	if (!bmsio.nomem && (bmsiowork.bmsmem != NULL) && (offset + 1 < bmsiowork.bmsmemsize)) {
		*(REG16 *)(bmsiowork.bmsmem + offset) = value;
	}
}

static REG16 MEMCALL tvramw_rd(UINT32 address) {
	address -= 0x180000L;
	return *(REG16 *)(textmem + address);
}

static void MEMCALL tvramw_wt(UINT32 address, REG16 value) {
	address -= 0x180000L;
	*(UINT16 *)(textmem + address) = value;
}

static REG16 MEMCALL gvramw_rd(UINT32 address) {
	address -= 0x200000L;
	return *(REG16 *)(grphmem + address);
}

static void MEMCALL gvramw_wt(UINT32 address, REG16 value) {
	address -= 0x200000L;
	*(UINT16 *)(grphmem + address) = value;
}

static REG16 MEMCALL knj1w_rd(UINT32 address) {
	// TODO
	return 0;
}

static REG16 MEMCALL knj2w_rd(UINT32 address) {
	// TODO
	return 0;
}

static void MEMCALL knj2w_wt(UINT32 address, REG16 value) {
	// TODO
}

static REG16 MEMCALL nonw_rd(UINT32 address) {
	return 0xffff;
}

static void MEMCALL nonw_wt(UINT32 address, REG16 value) {
}

typedef void(MEMCALL *MEM16WRITE)(UINT32 address, REG16 value);
typedef REG16(MEMCALL *MEM16READ)(UINT32 address);

static MEM16READ rd16[0x40] = {
    mainw_rd, // 00xxxx
    mainw_rd, // 01xxxx
    mainw_rd, // 02xxxx
    mainw_rd, // 03xxxx
    mainw_rd, // 04xxxx
    mainw_rd, // 05xxxx
    mainw_rd, // 06xxxx
    mainw_rd, // 07xxxx
    bmsw_rd,  // 08xxxx
    bmsw_rd,  // 09xxxx
    nonw_rd,  // 0axxxx	ToDo
    nonw_rd,  // 0bxxxx	ToDo
    nonw_rd,  // 0cxxxx	ToDo
    nonw_rd,  // 0dxxxx	ToDo
    nonw_rd,  // 0exxxx	ToDo
    nonw_rd,  // 0fxxxx	ToDo

    knj1w_rd,  // 10xxxx
    knj1w_rd,  // 11xxxx
    knj1w_rd,  // 12xxxx
    knj1w_rd,  // 13xxxx
    knj2w_rd,  // 14xxxx
    knj2w_rd,  // 15xxxx
    knj2w_rd,  // 16xxxx
    knj2w_rd,  // 17xxxx
    tvramw_rd, // 18xxxx
    tvramw_rd, // 19xxxx
    tvramw_rd, // 1axxxx
    tvramw_rd, // 1bxxxx
    nonw_rd,   // 1cxxxx
    nonw_rd,   // 1dxxxx
    nonw_rd,   // 1exxxx
    nonw_rd,   // 1fxxxx

    gvramw_rd, // 20xxxx
    gvramw_rd, // 21xxxx
    gvramw_rd, // 22xxxx
    gvramw_rd, // 23xxxx
    nonw_rd,   // 24xxxx
    nonw_rd,   // 25xxxx
    nonw_rd,   // 26xxxx
    nonw_rd,   // 27xxxx
    nonw_rd,   // 28xxxx
    nonw_rd,   // 29xxxx
    nonw_rd,   // 2axxxx
    nonw_rd,   // 2bxxxx
    nonw_rd,   // 2cxxxx
    nonw_rd,   // 2dxxxx
    nonw_rd,   // 2exxxx
    nonw_rd,   // 2fxxxx

    nonw_rd, // 30xxxx
    nonw_rd, // 31xxxx
    nonw_rd, // 32xxxx
    nonw_rd, // 33xxxx
    nonw_rd, // 34xxxx
    nonw_rd, // 35xxxx
    nonw_rd, // 36xxxx
    nonw_rd, // 37xxxx
    nonw_rd, // 38xxxx
    nonw_rd, // 39xxxx
    nonw_rd, // 3axxxx
    nonw_rd, // 3bxxxx
    nonw_rd, // 3cxxxx
    nonw_rd, // 3dxxxx
    nonw_rd, // 3exxxx
    nonw_rd, // 3fxxxx

};

static MEM16WRITE wt16[0x40] = {
    mainw_wt, // 00xxxx
    mainw_wt, // 01xxxx
    mainw_wt, // 02xxxx
    mainw_wt, // 03xxxx
    mainw_wt, // 04xxxx
    mainw_wt, // 05xxxx
    mainw_wt, // 06xxxx
    mainw_wt, // 07xxxx
    bmsw_wt,  // 08xxxx
    bmsw_wt,  // 09xxxx
    nonw_wt,  // 0axxxx	ToDo
    nonw_wt,  // 0bxxxx	ToDo
    nonw_wt,  // 0cxxxx	ToDo
    nonw_wt,  // 0dxxxx	ToDo
    nonw_wt,  // 0exxxx	ToDo
    nonw_wt,  // 0fxxxx	ToDo

    nonw_wt,   // 10xxxx
    nonw_wt,   // 11xxxx
    nonw_wt,   // 12xxxx
    nonw_wt,   // 13xxxx
    knj2w_wt,  // 14xxxx
    knj2w_wt,  // 15xxxx
    knj2w_wt,  // 16xxxx
    knj2w_wt,  // 17xxxx
    tvramw_wt, // 18xxxx
    tvramw_wt, // 19xxxx
    tvramw_wt, // 1axxxx
    tvramw_wt, // 1bxxxx
    nonw_wt,   // 1cxxxx
    nonw_wt,   // 1dxxxx
    nonw_wt,   // 1exxxx
    nonw_wt,   // 1fxxxx

    gvramw_wt, // 20xxxx
    gvramw_wt, // 21xxxx
    gvramw_wt, // 22xxxx
    gvramw_wt, // 23xxxx
    nonw_wt,   // 24xxxx
    nonw_wt,   // 25xxxx
    nonw_wt,   // 26xxxx
    nonw_wt,   // 27xxxx
    nonw_wt,   // 28xxxx
    nonw_wt,   // 29xxxx
    nonw_wt,   // 2axxxx
    nonw_wt,   // 2bxxxx
    nonw_wt,   // 2cxxxx
    nonw_wt,   // 2dxxxx
    nonw_wt,   // 2exxxx
    nonw_wt,   // 2fxxxx

    nonw_wt, // 30xxxx
    nonw_wt, // 31xxxx
    nonw_wt, // 32xxxx
    nonw_wt, // 33xxxx
    nonw_wt, // 34xxxx
    nonw_wt, // 35xxxx
    nonw_wt, // 36xxxx
    nonw_wt, // 37xxxx
    nonw_wt, // 38xxxx
    nonw_wt, // 39xxxx
    nonw_wt, // 3axxxx
    nonw_wt, // 3bxxxx
    nonw_wt, // 3cxxxx
    nonw_wt, // 3dxxxx
    nonw_wt, // 3exxxx
    nonw_wt, // 3fxxxx

};

/*
static BYTE sgp_memoryread(UINT32 address) {
//...
}
*/

/*
	Input:
		address: even physical address.
*/
static REG16 sgp_memoryread_w(UINT32 address) {
	return rd16[(address >> 16) & 0x3f](address & 0x3fffffL);
}

/*
	Input:
		address: even physical address.
*/
static void sgp_memorywrite_w(UINT32 address, REG16 value) {
	wt16[(address >> 16) & 0x3f](address & 0x3fffffL, value);
}

// ----
static int dotcountmax[4] = {0x10, 0x04, 0x02, 0x01};
static int bpp[4] = {1, 4, 8, 16};

static void fetch_command(void);

static BOOL sgp_command_known(WORD cmd) {
	return ((cmd >= 0x0001) && (cmd <= 0x000c));
}

/*
 * These checks describe the documented command combinations without changing
 * the current compatibility behavior.  Invalid encodings are traced at the
 * command boundary and remain available for a later hardware-backed policy.
 */
static BOOL sgp_fbw_aligned(UINT16 fbw) {
	return ((fbw & 0x0003) == 0);
}

static BOOL sgp_blt_mode_valid(UINT16 bltmode, const _SGP_BLOCK *src, const _SGP_BLOCK *dest) {
	UINT16 tp = bltmode & SGP_BLTMODE_TP;

	if (tp == 0x0300) {
		/* TP=3 is reserved by the BNN manual. */
		return (FALSE);
	}
	if ((bltmode & SGP_BLTMODE_HD) && (tp != 0)) {
		/* HD=1 is documented only with ordinary transfer (TP=0). */
		return (FALSE);
	}
	if ((src != NULL) && (dest != NULL) && (src->scrnmode != dest->scrnmode)) {
		/* The only documented format expansion is 1bpp source to a wider destination. */
		if ((src->scrnmode != 0) || (dest->scrnmode == 0) || (bltmode & SGP_BLTMODE_HD)) {
			return (FALSE);
		}
	}
	return (TRUE);
}

/*
 * M128: negative source pitches whose low two bits are 10b (FFF2h, and
 * FFF6h, the -8 pitch a VA port of an arcade game used for Y-flipped
 * 16x16 4bpp sprites), and FFF0h, do not step through the source on the
 * PC-88VA or the PC-88VA2: SGPTEST T07/T09 (M109a) varied between runs and
 * models, and every Y-flipped sprite of that port was garbled on both
 * machines, while FFF3h and FFF4h agree with the decoding below. The first
 * source line is read correctly (SGPBENCH 3: one-line upward cases pass on
 * both machines); the rule for the following lines is not known. vaeg used to draw these as ordinary
 * pitches, hiding the fault. They are now marked (bit 0 of the decoded
 * pitch, which is otherwise always even) and their source reads after the
 * first line give FFFFh, the value the hardware wrote over most rows in SGPDUMP: visibly
 * wrong, as on the machines, not a model of their output.
 */
#define SGP_FBW_UNDEFINED 0x0001
#define SGP_FBW_STEP(block) ((SINT32)((block).fbw & ~SGP_FBW_UNDEFINED))

static BOOL sgp_fbw_undefined(UINT16 raw_fbw) {
	return (((raw_fbw & 0x8000) != 0) && (((raw_fbw & 0x0003) == 0x0002) || (raw_fbw == 0xfff0)));
}

/*
 * FBW as both models use it: bit 0 is dropped and a negative pitch is two
 * bytes shorter. A commercial game written for the original VA sends FFF3h
 * (bit 1 set, against the BNN manual's "low two bits zero") as the source
 * pitch of 12-byte lines read upwards, and draws correctly with -12; M97b's
 * VA-only rule (low two bits dropped, giving -16) garbled them (M109a).
 */
static SINT16 sgp_decode_fbw(UINT16 raw_fbw) {
	SINT16 fbw;

	fbw = (SINT16)(raw_fbw & 0xfffe);
	if (fbw < 0) {
		fbw += 2;
		if (sgp_fbw_undefined(raw_fbw)) {
			fbw |= SGP_FBW_UNDEFINED;
		}
	}
	return (fbw);
}

static void fetch_block(UINT32 address, SGP_BLOCK block) {
	UINT16 dat;
	UINT16 raw_fbw;

	dat = sgp_memoryread_w(address);
	block->scrnmode = dat & 0x03;
	block->dot = (dat >> 4) & (dotcountmax[block->scrnmode] - 1);
	raw_fbw = sgp_memoryread_w(address + 6);
	if (!sgp_fbw_aligned(raw_fbw)) {
		TRACEOUT(("SGP: descriptor: FBW low bits are reserved: %04x", raw_fbw));
	}
	if (pccore.model_va == PCMODEL_VA2) {
		/* Preserve the wider VA2 descriptor profile used by existing software. */
		block->width = sgp_memoryread_w(address + 2) & 0x3fff;
		block->height = sgp_memoryread_w(address + 4);
	} else {
		/* The original VA descriptor defines 12-bit extents. */
		block->width = sgp_memoryread_w(address + 2) & 0x0fff;
		block->height = sgp_memoryread_w(address + 4) & 0x0fff;
	}
	block->fbw = sgp_decode_fbw(raw_fbw);
	if (block->fbw & SGP_FBW_UNDEFINED) {
		TRACEOUT(("SGP: descriptor: FBW %04x is undefined on hardware (M128)", raw_fbw));
	}
	block->address =
	    sgp_memoryread_w(address + 8) & 0xfffe | ((UINT32)sgp_memoryread_w(address + 10) << 16);
}

static void init_block(SGP_BLOCK block) {
	block->lineaddress = block->address;
	block->nextaddress = block->address;
	block->ycount = block->height;
}

/*
 * M165: a source word from GVRAM against one from main RAM, in SGP clocks
 * (1/2 units). SGPBENCH on the machines: on the PC-88VA2 a GVRAM source is
 * about 3 CPU clocks (6 SGP clocks) a word faster, on the PC-88VA about 1.5
 * slower (M128's single 16x16 figures agree). The BITBLT costs above are
 * those of a main RAM source.
 */
#define SGP_SRC_GVRAM_VA_HALVES 3   /* +1.5 */
#define SGP_SRC_GVRAM_VA2_HALVES 12 /* -6 */
static UINT32 sgp_src_half;

static void sgp_charge_source(UINT32 address) {
	UINT32 halves;

	if ((address & 0x3c0000L) != 0x200000L) {
		return;
	}
	if (pccore.model_va == PCMODEL_VA2) {
		halves = SGP_SRC_GVRAM_VA2_HALVES + sgp_src_half;
		sgp.remainclock += (SINT32)(halves >> 1);
	} else {
		halves = SGP_SRC_GVRAM_VA_HALVES + sgp_src_half;
		sgp.remainclock -= (SINT32)(halves >> 1);
	}
	sgp_src_half = halves & 1;
}

/* One BITBLT/PATBLT word: 10 (source colour 0 transparent) or 8 clocks. */
static void sgp_charge_blt_word(void) {
	if ((sgp.bltmode & SGP_BLTMODE_TP) == 0x0100) {
		sgp_charge(SGP_COST_BLT, 10 * 2);
	} else {
		sgp_charge(SGP_COST_BLT, 8 * 2);
	}
}

static void read_word(SGP_BLOCK block) {
	UINT16 dat;

	if ((block == &sgp.src) && (block->fbw & SGP_FBW_UNDEFINED) &&
	    (block->lineaddress != block->address)) {
		dat = 0xffff; /* M128: see sgp_fbw_undefined(); the first line is read */
	} else {
		dat = sgp_memoryread_w(block->nextaddress);
	}
	if (block == &sgp.src) {
		sgp_charge_source(block->nextaddress);
		/* M165: a BITBLT word costs by the source words read, not by
		 * the destination words written: a destination starting at any
		 * dot costs the same on the machines (SGPBENCH against SGPMEM).
		 * A 1-bpp source expanded is still charged per destination word. */
		if (!((sgp.src.scrnmode == 0) && (sgp.dest.scrnmode != 0))) {
			sgp_charge_blt_word();
		}
	}
	block->buf = SWAPWORD(dat);
	//block->nextaddress += 2;
	block->dotcount = dotcountmax[block->scrnmode];
}

/*
static void write_word(SGP_BLOCK block) {
	UINT16 dat;
	UINT16 mask;

	dat = (block->buf << 8) | (block->buf >> 8);
	mask = (block->mask << 8) | (block->mask >> 8);
	dat = dat & mask | (sgp_memoryread_w(block->nextaddress) & ~mask);
	sgp_memorywrite_w(block->nextaddress, dat);
	block->nextaddress += 2;
	block->dotcount = dotcountmax[block->scrnmode];
}
*/

static UINT16 logicalop(UINT16 dat, UINT16 dest, UINT16 *_mask) {
	UINT16 mask;

	mask = *_mask;

	switch (sgp.bltmode & SGP_BLTMODE_OP) {
	case 0: // 0
		dat = 0;
		break;
	case 1: // S AND D
		dat = dat & dest;
		break;
	case 2: // NOT(S) AND D
		dat = ~dat & dest;
		break;
	case 3: // NOP
		mask = 0;
		break;
	case 4: // S AND NOT(D)
		dat = dat & ~dest;
		break;
	case 5: // S
	default:
		break;
	case 6: // S XOR D
		dat = dat ^ dest;
		break;
	case 7: // S OR D
		dat = dat | dest;
		break;
	case 8: // NOT(S OR D)
		dat = ~(dat | dest);
		break;
	case 9: // NOT(S XOR D)
		dat = ~(dat ^ dest);
		break;
	case 0x0a: // NOT(S)
		dat = ~dat;
		break;
	case 0x0b: // NOT(S) OR D
		dat = ~dat | dest;
		break;
	case 0x0c: // NOT(D)
		dat = ~dest;
		break;
	case 0x0d: // S OR NOT(D)
		dat = dat | ~dest;
		break;
	case 0x0e: // NOT(S AND D)
		dat = ~(dat & dest);
		break;
	case 0x0f: // 1
		dat = 0xffff;
		break;
	}

	*_mask = mask;
	return dat;
}

/*
Treat dat as packed pixels and return a mask whose pixel fields are zero for
zero-valued pixels and one for nonzero pixels.
*/
static UINT16 zeromask(UINT16 dat, int scrnmode) {
	UINT16 mask = 0;
	int BPP = bpp[scrnmode];
	UINT16 pixmask = ~(0xffff >> BPP);  // F000H for 4 bpp.
	UINT16 maskelem = ~(0xffff << BPP); // 000FH for 4 bpp.
	int i;

	for (i = 0; i < dotcountmax[scrnmode]; i++) {
		mask <<= BPP;
		if (dat & pixmask)
			mask |= maskelem;
		dat <<= BPP;
	}

	return mask;
}

static void write_dest(void) {
	UINT16 dat;
	UINT16 mask;
	UINT16 dest;

	dat = SWAPWORD(sgp.newval);
	mask = SWAPWORD(sgp.newvalmask);
	dest = sgp_memoryread_w(sgp.dest.nextaddress);

	dat = logicalop(dat, dest, &mask);

	dat = dat & mask | (dest & ~mask);

	sgp_memorywrite_w(sgp.dest.nextaddress, dat);
#if 0
	sgp.dest.nextaddress += 2;
	sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode];

#else
	/*
	sgp.dest.nextaddress += 2;
	read_word(&sgp.dest);
	*/
#endif
}

/*
 * M211: a 1-bpp source expanded with TP=1 takes the old destination as zero
 * in the operation, for all sixteen operations, at 4, 8 and 16 bpp, in main
 * RAM and GVRAM, for BITBLT and PATBLT alike: SGPROP reads 0000 SSSS ~S~S~S~S
 * FFFF for operations 0 to F on a PC-88VA and a PC-88VA2. Pixels whose source
 * bit is zero keep the destination, and TP=0 uses it as documented. Between
 * equal formats TP=1 uses the destination too (SGPROP2, same machines).
 */
static BOOL sgp_expansion_ignores_dest(UINT16 bltmode, const _SGP_BLOCK *src,
                                       const _SGP_BLOCK *dest) {
	/* sgp.src is the last transfer's during a LINE, which has no source. */
	return (sgp.func != FUNC_EXEC_LINE_X) && (sgp.func != FUNC_EXEC_LINE_Y) &&
	       (src->scrnmode == 0) && (dest->scrnmode != 0) &&
	       ((bltmode & SGP_BLTMODE_TP) == 0x0100);
}

static void write_dest2(void) {
	UINT16 dat;
	UINT16 dest;
	UINT16 datmask;

	dest = sgp_memoryread_w(sgp.dest.nextaddress);
	dest = SWAPWORD(dest);
	datmask = sgp.newvalmask;
	switch (sgp.bltmode & SGP_BLTMODE_TP) {
	case 0x0200: // Transfer only where the destination block is zero.
	case 0x0300: // Reserved encoding; modeled like 0200H.
		datmask &= ~zeromask(dest, sgp.dest.scrnmode);
		break;
	}
	if (sgp_expansion_ignores_dest(sgp.bltmode, &sgp.src, &sgp.dest)) {
		UINT16 opmask = 0xffff;
		dat = logicalop(sgp.newval, 0, &opmask) & opmask; /* OP=3 (D) stores 0 */
	} else {
		dat = logicalop(sgp.newval, dest, &datmask);
	}

	dat = (dest & ~datmask) | (dat & datmask);
	dat = SWAPWORD(dat);
	sgp_memorywrite_w(sgp.dest.nextaddress, dat);
}

static void init_src_line(void) {
	int dot;
	if (sgp.bltmode & SGP_BLTMODE_SF) {
		dot = sgp.dest.dot;
		if (sgp.dest.dot < sgp.src.dot) {
			sgp.src.nextaddress += 2;
		}
	} else {
		dot = sgp.src.dot;
	}
	read_word(&sgp.src);
	sgp.src.nextaddress += 2;
	sgp.src.dotcount -= dot;
	sgp.src.buf <<= (dotcountmax[sgp.src.scrnmode] - sgp.src.dotcount) * bpp[sgp.src.scrnmode];

	sgp.src.xcount = sgp.src.width;
}

static void init_dest_line(void) {
	sgp.newval = 0;
	sgp.newvalmask = 0;
#if 0
	//read_word(block);
	sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode];
	//if (!sf) {
		sgp.dest.dotcount -= sgp.dest.dot;
	//}
	//block->buf <<= (dotcountmax[block->scrnmode] - block->dotcount) * bpp[block->scrnmode];
#else
	/* @@1
	read_word(&sgp.dest);
	//sgp.dest.nextaddress-=2;
	//sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode];
	//if (!sf) {
		sgp.dest.dotcount -= sgp.dest.dot;
	//}
	sgp.dest.buf <<= (dotcountmax[sgp.dest.scrnmode] - sgp.dest.dotcount) * bpp[sgp.dest.scrnmode];
*/
	sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode]; //@@1
	sgp.dest.dotcount -= sgp.dest.dot;                  //@@1
#endif
	sgp.dest.xcount = sgp.dest.width;
}

// Horizontal direction is negative when HD is one.
static void init_src_line_hd(void) {
	int dot;
	if (sgp.bltmode & SGP_BLTMODE_SF) {
		dot = sgp.dest.dot;
		if (sgp.dest.dot > sgp.src.dot) {
			sgp.src.nextaddress -= 2;
		}
	} else {
		dot = sgp.src.dot;
	}

	read_word(&sgp.src);
	sgp.src.nextaddress -= 2;
	sgp.src.dotcount = dot + 1;
	sgp.src.buf >>= (dotcountmax[sgp.src.scrnmode] - sgp.src.dotcount) * bpp[sgp.src.scrnmode];

	sgp.src.xcount = sgp.src.width;
}

// Horizontal direction is negative when HD is one.
static void init_dest_line_hd(void) {
	sgp.newval = 0;
	sgp.newvalmask = 0;

	read_word(&sgp.dest);
	sgp.dest.dotcount = sgp.dest.dot + 1;
	sgp.dest.buf >>= (dotcountmax[sgp.dest.scrnmode] - sgp.dest.dotcount) * bpp[sgp.dest.scrnmode];
	sgp.dest.xcount = sgp.dest.width;
}

static void setintreq(void) {
	if (sgp.ctrl & SGP_INTF) {
		if (!sgp.intreq) {
			sgp.intreq = 1;
			pic_setirq(8);
			nevent_forceexit();
		}
	}
}

static void cmd_unknown(void) {
	// Invalid command.
	TRACEOUT(("SGP: cmd: unknown 0000"));
}

static void cmd_nop(void) {
	// No operation.
	TRACEOUT(("SGP: cmd: nop"));
	sgp_charge(SGP_COST_SETUP, 5 * 2);
}

static void cmd_end(void) {
	TRACEOUT(("SGP: cmd: end"));

	sgp.busy &= ~SGP_BUSY;
	setintreq();
}

static void cmd_set_work(void) {
	TRACEOUT(("SGP: cmd: set work"));
	// Load the 58-byte SGP work-area address.
	sgp.workmem = sgp_memoryread_w(sgp.pc) & 0xfffe | ((UINT32)sgp_memoryread_w(sgp.pc + 2) << 16);
	sgp.pc += 4;
	sgp_charge(SGP_COST_SETUP, 23 * 2);
}

static void cmd_set_source(void) {
	fetch_block(sgp.pc, &sgp.src);
	sgp_scan_trace("SET_SOURCE addr=%06lx dot=%d mode=%d width=%d height=%d fbw=%d", sgp.src.address,
	               sgp.src.dot, sgp.src.scrnmode, sgp.src.width, sgp.src.height, sgp.src.fbw);
	TRACEOUT(("SGP: cmd: set source     : dot=%d, mode=%d, w=%d, h=%d, fbw=%d, addr=%08lx",
	          sgp.src.dot, sgp.src.scrnmode, sgp.src.width, sgp.src.height, sgp.src.fbw,
	          sgp.src.address));
	sgp.pc += 12;
	sgp_charge(SGP_COST_SETUP, 106 * 2);
}

static void cmd_set_destination(void) {
	fetch_block(sgp.pc, &sgp.dest);
	sgp_scan_trace("SET_DEST addr=%06lx dot=%d mode=%d width=%d height=%d fbw=%d", sgp.dest.address,
	               sgp.dest.dot, sgp.dest.scrnmode, sgp.dest.width, sgp.dest.height, sgp.dest.fbw);
	TRACEOUT(("SGP: cmd: set destination: dot=%d, mode=%d, w=%d, h=%d, fbw=%d, addr=%08lx",
	          sgp.dest.dot, sgp.dest.scrnmode, sgp.dest.width, sgp.dest.height, sgp.dest.fbw,
	          sgp.dest.address));
	sgp.pc += 12;
	sgp_charge(SGP_COST_SETUP, 106 * 2);
}

static void cmd_set_color(void) {
	sgp.color = sgp_memoryread_w(sgp.pc);
	TRACEOUT(("SGP: cmd: set color: color=0x%x", sgp.color));
	sgp.pc += 2;
	sgp_charge(SGP_COST_SETUP, 10 * 2);
}

static void cmd_bitblt(void) {
	sgp.bltmode = sgp_memoryread_w(sgp.pc);
	sgp.pc += 2;
	sgp_charge(SGP_COST_SETUP, 338 * 2);

	sgp_scan_trace("BITBLT mode=%04x color=%04x", sgp.bltmode, sgp.color);
	TRACEOUT(("SGP: cmd: bitblt: %04x", sgp.bltmode));
	if (!sgp_blt_mode_valid(sgp.bltmode, &sgp.src, &sgp.dest)) {
		TRACEOUT(("SGP: bitblt: reserved or unsupported mode combination: %04x", sgp.bltmode));
	}

	// BITBLT ignores the width and height from SET DESTINATION;
	// the SET SOURCE dimensions determine the transfer extent.
	sgp.dest.width = sgp.src.width;
	sgp.dest.height = sgp.src.height;

	init_block(&sgp.src);
	init_block(&sgp.dest);
	if (sgp.bltmode & SGP_BLTMODE_HD) {
		init_src_line_hd();
		init_dest_line_hd();
		sgp.func = FUNC_EXEC_BITBLT_HD;
	} else {
		init_src_line();
		init_dest_line();
		sgp.func = FUNC_EXEC_BITBLT;
	}
}

static void cmd_patblt(void) {
	sgp.bltmode = sgp_memoryread_w(sgp.pc);
	sgp.pc += 2;
	sgp_charge(SGP_COST_SETUP, 338 * 2);
	sgp_scan_trace("PATBLT mode=%04x src_width=%d src_height=%d dest_width=%d dest_height=%d dest_addr=%06lx dest_dot=%d",
	               sgp.bltmode, sgp.src.width, sgp.src.height, sgp.dest.width, sgp.dest.height,
	               sgp.dest.address, sgp.dest.dot);

	TRACEOUT(("SGP: cmd: patblt: %04x", sgp.bltmode));
	if (!sgp_blt_mode_valid(sgp.bltmode, &sgp.src, &sgp.dest)) {
		TRACEOUT(("SGP: patblt: reserved or unsupported mode combination: %04x", sgp.bltmode));
	}

	init_block(&sgp.src);
	init_block(&sgp.dest);
	if (sgp.bltmode & SGP_BLTMODE_HD) {
		init_src_line_hd();
		init_dest_line_hd();
		sgp.func = FUNC_EXEC_BITBLT_HD;
	} else {
		init_src_line();
		init_dest_line();
		sgp.func = FUNC_EXEC_BITBLT; // Execute through the shared BITBLT/PATBLT routine.
	}
}

static void cmd_line(void) {
	sgp.bltmode = sgp_memoryread_w(sgp.pc);
	sgp.pc += 2;
	fetch_block(sgp.pc, &sgp.dest);
	if ((sgp.bltmode & SGP_BLTMODE_TP) == 0x0300) {
		TRACEOUT(("SGP: line: reserved TP mode: %04x", sgp.bltmode));
	}

	TRACEOUT(("SGP: cmd: line: %04x, dot=%d, mode=%d, w=%d, h=%d, fbw=%d, addr=%08lx", sgp.bltmode,
	          sgp.dest.dot, sgp.dest.scrnmode, sgp.dest.width, sgp.dest.height, sgp.dest.fbw,
	          sgp.dest.address));

	sgp.pc += 12;
	sgp.remainclock -= 109;

	/*if (sgp.dest.width == 0 && sgp.dest.height == 0) {
		// Real hardware corrupts memory for zero dimensions, suggesting that
		// each zero field behaves as a 10000H extent.
	}
	else*/
	if (sgp.dest.width < sgp.dest.height) {
		// Height exceeds width.
		sgp.func = FUNC_EXEC_LINE_Y;
		sgp.dest.ycount = sgp.dest.height;
		sgp.lineslopedenominator = sgp.dest.height - 1;
		sgp.lineslopenumerator = (sgp.dest.width == 0) ? 0 : sgp.dest.width - 1;
		sgp.lineslopecount = sgp.lineslopedenominator / 2;
		sgp.dest.dotcount = sgp.dest.dot;
		sgp.dest.nextaddress = sgp.dest.address;
	} else {
		// Width is at least the height.
		//		UINT16 dest;

		sgp.func = FUNC_EXEC_LINE_X;
		sgp.dest.xcount = sgp.dest.width;
		sgp.lineslopedenominator = sgp.dest.width - 1;
		sgp.lineslopenumerator = (sgp.dest.height == 0) ? 0 : sgp.dest.height - 1;
		sgp.lineslopecount =
		    (sgp.lineslopedenominator == 0) ? 0 : (sgp.lineslopedenominator - 1) / 2;
		// The decrement lacks a documented basis, but it matches observed
		// point placement for a width-7, height-6 line.
		if (sgp.bltmode & SGP_BLTMODE_LINE_HD) {
			// Negative direction.
			sgp.dest.dotcount = sgp.dest.dot + 1;
		} else {
			// Positive direction.
			sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode] - sgp.dest.dot;
		}
		sgp.dest.nextaddress = sgp.dest.address;

		sgp.newval = 0;
		sgp.newvalmask = 0;
		//		dest = sgp_memoryread_w(sgp.dest.nextaddress);
		//		sgp.dest.buf = SWAPWORD(dest);
		//		sgp.dest.buf <<= sgp.dest.dot * bpp[sgp.dest.scrnmode];
	}
}

static void cmd_cls(void) {
	sgp.clsaddr = (UINT32)sgp_memoryread_w(sgp.pc) |
	              (((UINT32)sgp_memoryread_w(sgp.pc + 2)) << 16) & 0xfffffffeL;
	sgp.clscount =
	    (UINT32)sgp_memoryread_w(sgp.pc + 4) | (((UINT32)sgp_memoryread_w(sgp.pc + 6)) << 16);
	sgp.pc += 8;
	sgp_charge(SGP_COST_SETUP, 26 * 2);

	sgp.func = FUNC_EXEC_CLS;

	TRACEOUT(("SGP: cmd: cls: addr=%0lx, size(word)=%0lx", sgp.clsaddr, sgp.clscount));
	sgp_scan_trace("CLS addr=%06lx words=%lu", sgp.clsaddr, sgp.clscount);
}

static void cmd_scan_right(void) {
	TRACEOUT(("SGP: cmd: scan right"));
	sgp_scan_trace("SCAN_RIGHT start addr=%06lx dot=%d width=%d mode=%d color=%04x", sgp.dest.address,
	               sgp.dest.dot, sgp.dest.width, sgp.dest.scrnmode, sgp.color);
	if (sgp.dest.width == 0) {
		/* Zero extents are undefined by the hardware manual; finish defensively. */
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}
	sgp.dest.nextaddress = sgp.dest.address;
	sgp.dest.dotcount = sgp.dest.dot;
	sgp.dest.xcount = sgp.dest.width;
	sgp.func = FUNC_EXEC_SCAN_RIGHT;
}

static void cmd_scan_left(void) {
	TRACEOUT(("SGP: cmd: scan left"));
	sgp_scan_trace("SCAN_LEFT start addr=%06lx dot=%d width=%d mode=%d color=%04x", sgp.dest.address,
	               sgp.dest.dot, sgp.dest.width, sgp.dest.scrnmode, sgp.color);
	if (sgp.dest.width == 0) {
		/* Zero extents are undefined by the hardware manual; finish defensively. */
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}
	sgp.dest.nextaddress = sgp.dest.address;
	sgp.dest.dotcount = sgp.dest.dot;
	sgp.dest.xcount = sgp.dest.width;
	sgp.func = FUNC_EXEC_SCAN_LEFT;
}

// ----

static void exec_bitblt(void) {
	UINT16 dat;
	//@@1	UINT16 dest;
	UINT16 datmask;
	int BPP = bpp[sgp.dest.scrnmode];
	UINT16 PIXMASK = ~(0xffff << BPP);
	BOOL EXTPIX = sgp.src.scrnmode == 0 &&
	              sgp.dest.scrnmode != 0; // Expand a 1-bpp source into the destination format.

	if (sgp.src.dotcount == 0) {
		read_word(&sgp.src);
		sgp.src.nextaddress += 2;
	}
	if (EXTPIX) {
		dat = (sgp.src.buf & 0x8000) ? 0xffff : 0;
	} else {
		dat = sgp.src.buf >> (16 - BPP);
	}
	//@@1	dest = sgp.dest.buf >> (16 - BPP);

	switch (sgp.bltmode & SGP_BLTMODE_TP) {
	case 0x0000: // Transfer every source pixel.
	default:     //@@1
		datmask = 0xffff;
		break;
	case 0x0100: // Skip zero-valued source pixels.
		datmask = dat ? 0xffff : 0;
		break;
		/* @@1
	case 0x0200:		// Transfer only where the destination block is zero.
	case 0x0300:		// Reserved encoding; modeled like 0200H.
		datmask = dest ? 0 : 0xffff;
		break;
*/
	}
	/*
	sgp.dest.buf = (sgp.dest.buf << 4) | dat;
	sgp.dest.mask = (sgp.dest.mask << 4) | (dat ? 0x000f : 0);
*/
	sgp.newval = (sgp.newval << BPP) | (dat & PIXMASK);
	sgp.newvalmask = (sgp.newvalmask << BPP) | (datmask & PIXMASK);
	sgp.dest.dotcount--;
	//@@1	sgp.dest.buf <<= BPP;

	if (EXTPIX) {
		sgp.src.buf <<= 1;
	} else {
		sgp.src.buf <<= BPP;
	}

	sgp.src.dotcount--;

	sgp.dest.xcount--;
	sgp.src.xcount--;

	if (sgp.dest.dotcount == 0 || sgp.dest.xcount == 0) {
		/*
		sgp.dest.buf <<= sgp.dest.dotcount * 4;
		sgp.dest.mask <<= sgp.dest.dotcount * 4;
*/
		sgp.newval <<= sgp.dest.dotcount * BPP;
		sgp.newvalmask <<= sgp.dest.dotcount * BPP;
		if (EXTPIX) {
			sgp.newval &= SWAPWORD(sgp.color);
		}
		//		write_word(&sgp.dest);
		//@@1	write_dest();
		write_dest2(); //@@1

		sgp.dest.nextaddress += 2;
		//@@1	read_word(&sgp.dest);
		sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode]; //@@1
		if (EXTPIX) {
			sgp_charge_blt_word();
		}
	}

	if (sgp.dest.xcount == 0) {
		sgp.dest.ycount--;
		sgp.src.ycount--;
		if (sgp.dest.ycount == 0) {
			//sgp.func = fetch_command;
			sgp.func = FUNC_FETCH_COMMAND;
		} else {
			sgp_charge(SGP_COST_BLT, 14 * 2);

			if (sgp.bltmode & SGP_BLTMODE_VD) {
				sgp.src.lineaddress -= SGP_FBW_STEP(sgp.src);
				sgp.dest.lineaddress -= SGP_FBW_STEP(sgp.dest);
			} else {
				sgp.src.lineaddress += SGP_FBW_STEP(sgp.src);
				sgp.dest.lineaddress += SGP_FBW_STEP(sgp.dest);
			}
			if (sgp.src.ycount == 0) {
				// PATBLT destination height exceeds the source height and
				// the source pattern wrapped vertically.
				init_block(&sgp.src);
			}
			sgp.src.nextaddress = sgp.src.lineaddress;
			sgp.dest.nextaddress = sgp.dest.lineaddress;
			init_src_line();
			init_dest_line();
		}
	} else if (sgp.src.xcount == 0) {
		// PATBLT destination width exceeds the source width and
		// the source pattern wrapped horizontally.
		sgp.src.nextaddress = sgp.src.lineaddress;
		init_src_line();
	}
}

// Horizontal direction is negative when HD is one.
static void exec_bitblt_hd(void) {
	UINT16 dat;
	//@@1	UINT16 dest;
	UINT16 datmask;
	int BPP = bpp[sgp.dest.scrnmode];
	UINT16 PIXMASK = ~(0xffff << BPP);
	BOOL EXTPIX = sgp.src.scrnmode == 0 &&
	              sgp.dest.scrnmode != 0; // Expand a 1-bpp source into the destination format.

	if (sgp.src.dotcount == 0) {
		read_word(&sgp.src);
		sgp.src.nextaddress -= 2;
	}
	if (EXTPIX) {
		dat = (sgp.src.buf & 0x0001) ? 0xffff : 0;
	} else {
		dat = sgp.src.buf;
	}
	//@@1	dest = sgp.dest.buf & PIXMASK;

	switch (sgp.bltmode & SGP_BLTMODE_TP) {
	case 0x0000: // Transfer every source pixel.
	default:     //@@1
		datmask = 0xffff;
		break;
	case 0x0100: // Skip zero-valued source pixels.
		datmask = dat ? 0xffff : 0;
		break;
		/* @@1
	case 0x0200:		// Transfer only where the destination block is zero.
	case 0x0300:		// Reserved encoding; modeled like 0200H.
		datmask = dest ? 0 : 0xffff;
		break;
*/
	}

	sgp.newval = (sgp.newval >> BPP) | ((dat & PIXMASK) << (16 - BPP));
	sgp.newvalmask = (sgp.newvalmask >> BPP) | ((datmask & PIXMASK) << (16 - BPP));
	sgp.dest.dotcount--;
	//@@1	sgp.dest.buf >>= BPP;

	if (EXTPIX) {
		sgp.src.buf >>= 1;
	} else {
		sgp.src.buf >>= BPP;
	}

	sgp.src.dotcount--;

	sgp.dest.xcount--;
	sgp.src.xcount--;

	if (sgp.dest.dotcount == 0 || sgp.dest.xcount == 0) {
		sgp.newval >>= sgp.dest.dotcount * BPP;
		sgp.newvalmask >>= sgp.dest.dotcount * BPP;
		if (EXTPIX) {
			sgp.newval &= SWAPWORD(sgp.color);
		}
		//@@1		write_dest();
		write_dest2(); //@@1
		sgp.dest.nextaddress -= 2;
		//@@1		read_word(&sgp.dest);
		sgp.dest.dotcount = dotcountmax[sgp.dest.scrnmode]; //@@1
		if (EXTPIX) {
			sgp_charge_blt_word();
		}
	}

	if (sgp.dest.xcount == 0) {
		sgp.dest.ycount--;
		sgp.src.ycount--;
		if (sgp.dest.ycount == 0) {
			sgp.func = FUNC_FETCH_COMMAND;
		} else {
			sgp_charge(SGP_COST_BLT, 14 * 2);

			if (sgp.bltmode & SGP_BLTMODE_VD) {
				sgp.src.lineaddress -= SGP_FBW_STEP(sgp.src);
				sgp.dest.lineaddress -= SGP_FBW_STEP(sgp.dest);
			} else {
				sgp.src.lineaddress += SGP_FBW_STEP(sgp.src);
				sgp.dest.lineaddress += SGP_FBW_STEP(sgp.dest);
			}
			if (sgp.src.ycount == 0) {
				// PATBLT destination height exceeds the source height and
				// the source pattern wrapped vertically.
				init_block(&sgp.src);
			}
			sgp.src.nextaddress = sgp.src.lineaddress;
			sgp.dest.nextaddress = sgp.dest.lineaddress;
			init_src_line_hd();
			init_dest_line_hd();
		}
	} else if (sgp.src.xcount == 0) {
		// PATBLT destination width exceeds the source width and
		// the source pattern wrapped horizontally.
		sgp.src.nextaddress = sgp.src.lineaddress;
		init_src_line_hd();
	}
}

static void exec_cls(void) {
	sgp_memorywrite_w(sgp.clsaddr, sgp.color);
	sgp.clsaddr += 2;
	sgp.clscount--;
	if (sgp.clscount == 0) {
		sgp.func = FUNC_FETCH_COMMAND;
	}
	sgp_charge(SGP_COST_CLS, 3 * 2);
}

static UINT16 scan_pixel(int dot, int scrnmode, UINT16 packed_value) {
	int bits;
	int shift;
	UINT16 mask;

	bits = bpp[scrnmode];
	shift = (dotcountmax[scrnmode] - dot - 1) * bits;
	mask = (UINT16)(0xffffU >> (16 - bits));
	return ((packed_value >> shift) & mask);
}

static void scan_move_right(UINT32 *address, int *dot, int scrnmode) {
	(*dot)++;
	if (*dot == dotcountmax[scrnmode]) {
		*dot = 0;
		*address += 2;
	}
}

static void scan_move_left(UINT32 *address, int *dot, int scrnmode) {
	if (*dot == 0) {
		*dot = dotcountmax[scrnmode] - 1;
		*address -= 2;
	} else {
		(*dot)--;
	}
}

static BOOL scan_current_pixel_matches(void) {
	UINT16 source_word;
	UINT16 color_word;

	source_word = SWAPWORD(sgp_memoryread_w(sgp.dest.nextaddress));
	color_word = SWAPWORD(sgp.color);
	return (scan_pixel(sgp.dest.dotcount, sgp.dest.scrnmode, source_word) ==
	        scan_pixel(sgp.dest.dotcount, sgp.dest.scrnmode, color_word));
}

static void exec_scan_right(void) {
	UINT16 scanned;

	/* One scheduler quantum keeps SCAN incremental; this is not a hardware timing claim. */
	sgp.remainclock--;
	scanned = sgp.dest.width - sgp.dest.xcount;
	if (scan_current_pixel_matches()) {
		sgp.dest.width = scanned;
		sgp_scan_trace("SCAN_RIGHT result found=1 width=%d addr=%06lx dot=%d", sgp.dest.width,
		               sgp.dest.address, sgp.dest.dot);
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}

	sgp.dest.xcount--;
	if (sgp.dest.xcount == 0) {
		/* A miss leaves the destination descriptor unchanged. */
		sgp_scan_trace("SCAN_RIGHT result found=0 width=%d addr=%06lx dot=%d", sgp.dest.width,
		               sgp.dest.address, sgp.dest.dot);
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}
	scan_move_right(&sgp.dest.nextaddress, &sgp.dest.dotcount, sgp.dest.scrnmode);
}

static void exec_scan_left(void) {
	UINT16 scanned;
	UINT32 left_address;
	int left_dot;

	/* One scheduler quantum keeps SCAN incremental; this is not a hardware timing claim. */
	sgp.remainclock--;
	scanned = sgp.dest.width - sgp.dest.xcount;
	if (scan_current_pixel_matches()) {
		sgp.dest.width = scanned;
		if (scanned != 0) {
			left_address = sgp.dest.nextaddress;
			left_dot = sgp.dest.dotcount;
			scan_move_right(&left_address, &left_dot, sgp.dest.scrnmode);
			sgp.dest.address = left_address;
			sgp.dest.dot = left_dot;
		}
		sgp_scan_trace("SCAN_LEFT result found=1 width=%d addr=%06lx dot=%d", sgp.dest.width,
		               sgp.dest.address, sgp.dest.dot);
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}

	sgp.dest.xcount--;
	if (sgp.dest.xcount == 0) {
		/* A miss leaves the destination descriptor unchanged. */
		sgp_scan_trace("SCAN_LEFT result found=0 width=%d addr=%06lx dot=%d", sgp.dest.width,
		               sgp.dest.address, sgp.dest.dot);
		sgp.func = FUNC_FETCH_COMMAND;
		return;
	}
	scan_move_left(&sgp.dest.nextaddress, &sgp.dest.dotcount, sgp.dest.scrnmode);
}

/*
static void write_line_word(void) {
	UINT16 dat;
	UINT16 dest;
	UINT16 datmask;

	dest = sgp_memoryread_w(sgp.dest.nextaddress);
	datmask = sgp.newvalmask;
	dat = logicalop(sgp.newval, dest, &datmask);

	dat = (dest & ~datmask) | (dat & datmask);
	dat = SWAPWORD(dat);
	sgp_memorywrite_w(sgp.dest.nextaddress, dat);
}
*/

/*
Draw a line whose major axis advances one dot in X.
*/
static void exec_line_x(void) {
	int xdir, ydir;
	int shift;
	//	BOOL written = FALSE;
	UINT16 dat;
	//	UINT16 dest;
	UINT16 datmask;
	int DOTCOUNTMAX = dotcountmax[sgp.dest.scrnmode];
	int BPP = bpp[sgp.dest.scrnmode];
	//	UINT16 PIXMASK = ~(0xffff << BPP);			// 000FH for 4 bpp.
	UINT16 PIXMASK;

	xdir = (sgp.bltmode & SGP_BLTMODE_LINE_HD) ? -1 : 1;
	ydir = (sgp.bltmode & SGP_BLTMODE_LINE_VD) ? -1 : 1;

	// Compose the dot at the current destination position.
	dat = SWAPWORD(sgp.color);
	//	dat >>= (sgp.dest.dotcount - 1) * BPP;
	//	dat &= PIXMASK;
	//	dest = sgp.dest.buf >> (16 - BPP);

	/* M211: LINE with TP=1 is LINE with TP=0, colour 0 included (SGPROP2 on
	 * a PC-88VA and a PC-88VA2). write_dest2() applies TP=2. */
	datmask = 0xffff;

	if (xdir > 0) {
		PIXMASK = ~(0xffff << BPP); // 000FH for 4 bpp.
		shift = (sgp.dest.dotcount - 1) * BPP;
		sgp.newval = (sgp.newval << BPP) | ((dat >> shift) & PIXMASK);
		sgp.newvalmask = (sgp.newvalmask << BPP) | ((datmask >> shift) & PIXMASK);
		//		sgp.dest.buf <<= BPP;
	} else {
		PIXMASK = ~(0xffff >> BPP); // F000H for 4 bpp.
		shift = (sgp.dest.dotcount - 1) * BPP;
		sgp.newval = (sgp.newval >> BPP) | ((dat << shift) & PIXMASK);
		sgp.newvalmask = (sgp.newvalmask >> BPP) | ((datmask << shift) & PIXMASK);
	}

	// Advance to the next line position.

	// x++
	sgp.dest.dotcount--;
	// Update the Y minor axis.
	sgp.lineslopecount += sgp.lineslopenumerator;
	// Update the Bresenham accumulator.
	sgp.dest.xcount--;

	// Charge modeled SGP execution time.
	sgp.remainclock -= 11; // One X-axis dot step.

	if (sgp.dest.dotcount == 0 || sgp.lineslopecount >= sgp.lineslopedenominator ||
	    sgp.dest.xcount == 0) {
		// Commit the accumulated destination word.
		shift = sgp.dest.dotcount * BPP;
		if (xdir > 0) {
			sgp.newval <<= shift;
			sgp.newvalmask <<= shift;
		} else {
			sgp.newval >>= shift;
			sgp.newvalmask >>= shift;
		}

		/*
		dest = sgp_memoryread_w(sgp.dest.nextaddress);
		dest = SWAPWORD(dest);
		datmask = sgp.newvalmask;
		switch (sgp.bltmode & SGP_BLTMODE_TP) {
		case 0x0200:		// Transfer only where the destination block is zero.
		case 0x0300:		// Reserved encoding; modeled like 0200H.
			datmask &= ~zeromask(dest, sgp.dest.scrnmode);
			break;
		}
		dat = logicalop(sgp.newval, dest, &datmask);

		dat = (dest & ~datmask) | (dat & datmask);
		dat = SWAPWORD(dat);
		sgp_memorywrite_w(sgp.dest.nextaddress, dat);
*/
		write_dest2();

		// Charge modeled SGP execution time.
		sgp.remainclock -= 3; // One destination-word write.

		if (sgp.dest.xcount > 0) {
			if (sgp.dest.dotcount == 0) {
				// Advance to the next destination word.
				if (xdir > 0) {
					sgp.dest.nextaddress += 2;
				} else {
					sgp.dest.nextaddress -= 2;
				}
				sgp.dest.dotcount = DOTCOUNTMAX;
			}
			if (sgp.lineslopecount >= sgp.lineslopedenominator) {
				sgp.lineslopecount -= sgp.lineslopedenominator;
				// y = y + ydir
				if (ydir > 0) {
					sgp.dest.nextaddress += SGP_FBW_STEP(sgp.dest);
				} else {
					sgp.dest.nextaddress -= SGP_FBW_STEP(sgp.dest);
				}

				// Charge modeled SGP execution time.
				sgp.remainclock -= 11; // One Y-axis dot step.
			}

			//			dest = sgp_memoryread_w(sgp.dest.nextaddress);
			//			sgp.dest.buf = SWAPWORD(dat);
			//			sgp.dest.buf <<= (DOTCOUNTMAX - sgp.dest.dotcount) * BPP;
			sgp.newval = 0;
			sgp.newvalmask = 0;
		}
	}

	// Complete the command when the major-axis count expires.
	if (sgp.dest.xcount == 0) {
		sgp.func = FUNC_FETCH_COMMAND;
	}
}

/*
Draw a line whose major axis advances one dot in Y.
*/
static void exec_line_y(void) {
	static UINT32 ystepwait[] = {8, 9, 9, 10};
	int ydir, xdir;
	int DOTCOUNTMAX = dotcountmax[sgp.dest.scrnmode];
	//	UINT16 dest;
	UINT16 dat;
	UINT16 datmask;
	int BPP = bpp[sgp.dest.scrnmode];
	UINT16 pixmask;

	ydir = (sgp.bltmode & SGP_BLTMODE_LINE_VD) ? -1 : 1;
	xdir = (sgp.bltmode & SGP_BLTMODE_LINE_HD) ? -1 : 1;

	// Compose the dot at the current destination position.
	dat = SWAPWORD(sgp.color);
	datmask = 0xffff; /* M211: TP=1 as TP=0, see exec_line_x() */

	pixmask = ~(0xffff >> BPP);
	pixmask >>= sgp.dest.dotcount * BPP;
	datmask &= pixmask;

	sgp.newval = dat;
	sgp.newvalmask = datmask;

	write_dest2();

	// Charge modeled SGP execution time.
	sgp.remainclock -= 3; // One destination-word write.

	/*
	dat = SWAPWORD(sgp.color);
	dest = sgp_memoryread_w(sgp.dest.nextaddress);
	dest = SWAPWORD(dest);

	switch (sgp.bltmode & SGP_BLTMODE_TP) {
	case 0x0000:		// Transfer every source pixel.
		datmask = 0xffff;
		break;
	case 0x0100:		// Skip zero-valued source pixels.
//		datmask = (dat & pixmask) ? 0xffff : 0;
		datmask = zeromask(dat, sgp.dest.scrnmode);
		break;
	case 0x0200:		// Transfer only where the destination block is zero.
	case 0x0300:		// Reserved encoding; modeled like 0200H.
//		datmask = (dest & pixmask) ? 0 : 0xffff;
		datmask = ~zeromask(dest, sgp.dest.scrnmode);
		break;
	}

	pixmask = ~(0xffff >> BPP);
	pixmask >>= sgp.dest.dotcount * BPP;
	datmask &= pixmask;
	dat = logicalop(dat, dest, &datmask);

	dat = (dest & ~datmask) | (dat & datmask);

	dat = SWAPWORD(dat);
	sgp_memorywrite_w(sgp.dest.nextaddress, dat);
*/

	// Advance to the next line position.

	// y = y + ydir
	if (ydir > 0) {
		sgp.dest.nextaddress += SGP_FBW_STEP(sgp.dest);
	} else {
		sgp.dest.nextaddress -= SGP_FBW_STEP(sgp.dest);
	}

	// Charge modeled SGP execution time.
	sgp.remainclock -= ystepwait[sgp.dest.scrnmode]; // One Y-axis dot step.

	sgp.lineslopecount += sgp.lineslopenumerator;
	if (sgp.lineslopecount >= sgp.lineslopedenominator) {
		// x = x + xdir
		sgp.dest.dotcount += xdir;
		if (sgp.dest.dotcount < 0) {
			sgp.dest.nextaddress -= 2;
			sgp.dest.dotcount += DOTCOUNTMAX;
		} else if (sgp.dest.dotcount >= DOTCOUNTMAX) {
			sgp.dest.nextaddress += 2;
			sgp.dest.dotcount -= DOTCOUNTMAX;
		}

		sgp.lineslopecount -= sgp.lineslopedenominator;

		// Charge modeled SGP execution time.
		sgp.remainclock -= 11; // One X-axis dot step.
	}

	// Update the accumulator and test for command completion.
	sgp.dest.ycount--;
	if (sgp.dest.ycount == 0) {
		sgp.func = FUNC_FETCH_COMMAND;
	}
}

// ----

typedef void (*COMMANDFUNC)();

static COMMANDFUNC commandtable[] = {
    cmd_unknown,         // 00
    cmd_end,             // 01
    cmd_nop,             // 02
    cmd_set_work,        // 03
    cmd_set_source,      // 04
    cmd_set_destination, // 05
    cmd_set_color,       // 06
    cmd_bitblt,          // 07
    cmd_patblt,          // 08
    cmd_line,            // 09
    cmd_cls,             // 0a
    cmd_scan_right,      // 0b
    cmd_scan_left,       // 0c
    //	cmd_unknown,			// 0d
    //	cmd_unknown,			// 0e
    //	cmd_unknown,			// 0f
};

// ----

static void fetch_command(void) {
	WORD cmd;

	cmd = sgp_memoryread_w(sgp.pc);
	sgp.pc += 2;
	if (!sgp_command_known(cmd)) {
		TRACEOUT(("SGP: cmd: unknown %04x", cmd));
	} else {
		commandtable[cmd]();
	}
}

/*
 * M130: while the SGP is busy the main CPU gets only part of the time. The
 * CPU's loss is a share of the time the SGP is busy, about the same for
 * compute loops, main RAM and GVRAM work and for 16x16 to 128x128
 * transfers (demos/sgp-contention, SGPBENCH, SPRBENCH on both models):
 * about 0.31 on the PC-88VA and 0.55 on the PC-88VA2 (1/256 units below).
 * The SGP itself is not slowed by the CPU (within 1%). Each CPU instruction
 * executed while the SGP is busy is stretched by share / (1 - share): its
 * clocks plus the delay make the time it took with the SGP running. This
 * replaces a fixed four CPU clocks charged for every SGP memory access,
 * which had no measurement and made the CPU's loss grow with the SGP's
 * access rate.
 */
#ifndef SGP_CPU_SHARE_VA
#define SGP_CPU_SHARE_VA 80
#define SGP_CPU_SHARE_VA2 142
#endif
/*
 * M165: while a BITBLT or PATBLT reads its source from GVRAM the CPU loses
 * much less (demos/sgp-contention SGPMEM, a register loop: it keeps 0.87
 * on the PC-88VA and 0.75 on the PC-88VA2, against 0.70 and 0.46 with the
 * source in main RAM): the SGP then takes main RAM only for its commands.
 */
#ifndef SGP_CPU_SHARE_GV_VA
#define SGP_CPU_SHARE_GV_VA 30
#define SGP_CPU_SHARE_GV_VA2 55
#endif

static BOOL sgp_source_in_gvram(void) {
	switch (sgp.func) {
	case FUNC_EXEC_BITBLT:
	case FUNC_EXEC_BITBLT_HD:
		return ((sgp.src.address & 0x3c0000L) == 0x200000L);
	default:
		return (FALSE);
	}
}

static void sgp_cpu_share(UINT32 past) {
	UINT32 share;
	UINT32 work;
	UINT64 scaled;

	if (sgp_source_in_gvram()) {
		share = (pccore.model_va == PCMODEL_VA2) ? SGP_CPU_SHARE_GV_VA2 : SGP_CPU_SHARE_GV_VA;
	} else {
		share = (pccore.model_va == PCMODEL_VA2) ? SGP_CPU_SHARE_VA2 : SGP_CPU_SHARE_VA;
	}
	/* The clocks since the last step, less the delay charged then. */
	work = (past > sgp.cpudelay) ? (past - sgp.cpudelay) : 0;
	scaled = (UINT64)work * share * 256 / (256 - share) + sgp.cpudelayfrac;
	sgp.cpudelay = (UINT32)(scaled >> 8);
	sgp.cpudelayfrac = (UINT32)(scaled & 0xff);
	upd9002_core_bus_stall(sgp.cpudelay); /* M165: before the CPU's clock moves */
	CPU_REMCLOCK -= (SINT32)sgp.cpudelay;
}

void sgp_step(void) {
	UINT32 now;
	UINT32 past;

	if (!gactrlva.gmsp)
		return;

	now = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
	past = now - sgp.lastclock;
	if (sgp.busy & SGP_BUSY) {
		sgp_cpu_share(past);
	} else {
		sgp.cpudelay = 0;
	}
	sgp.remainclock += (SINT32)sgp_scale_elapsed(past);

	while (sgp.remainclock > 0) {
		if (!(sgp.busy & SGP_BUSY)) {
			sgp.remainclock = 0;
			break;
		}
		//sgp.func();
		switch (sgp.func) {
		case FUNC_EXEC_BITBLT:
			exec_bitblt();
			break;
		case FUNC_EXEC_BITBLT_HD:
			exec_bitblt_hd();
			break;
		case FUNC_EXEC_CLS:
			exec_cls();
			break;
		case FUNC_EXEC_LINE_X:
			exec_line_x();
			break;
		case FUNC_EXEC_LINE_Y:
			exec_line_y();
			break;
		case FUNC_EXEC_SCAN_RIGHT:
			exec_scan_right();
			break;
		case FUNC_EXEC_SCAN_LEFT:
			exec_scan_left();
			break;
		case FUNC_FETCH_COMMAND:
		default:
			fetch_command();
			break;
		}
	}
	sgp.lastclock = now;
}

static BOOL finish_scan_selftest(BOOL left) {
	UINT count;

	if (left) {
		cmd_scan_left();
	} else {
		cmd_scan_right();
	}
	for (count = 0; count < 32; count++) {
		if (sgp.func == FUNC_FETCH_COMMAND) {
			return (SUCCESS);
		}
		if (sgp.func == FUNC_EXEC_SCAN_RIGHT) {
			exec_scan_right();
		} else if (sgp.func == FUNC_EXEC_SCAN_LEFT) {
			exec_scan_left();
		} else {
			return (FAILURE);
		}
	}
	return (FAILURE);
}

/* Draw one 4bpp LINE with raw direction bits into a cleared 32x8 main-RAM
 * buffer (16-byte pitch, guard rows around it); return FALSE unless exactly
 * the pixels inside the box (x0..x1, y0..y1) are lit, both corners
 * (x_start, y_start) and (x_end, y_end) included. */
#define SGP_LINE_TEST_BASE 0x002000
#define SGP_LINE_TEST_PITCH 16
#define SGP_LINE_TEST_GUARD 64
static BOOL line_result_matches(UINT16 bltmode, int x_start, int y_start, UINT16 width,
                                UINT16 height, int x_end, int y_end) {
	const UINT32 base = SGP_LINE_TEST_BASE + SGP_LINE_TEST_GUARD;
	const UINT32 param = SGP_LINE_TEST_BASE - 16;
	const UINT32 address = base + (UINT32)(y_start * SGP_LINE_TEST_PITCH + (x_start / 4) * 2);
	int x0 = min(x_start, x_end), x1 = max(x_start, x_end);
	int y0 = min(y_start, y_end), y1 = max(y_start, y_end);
	UINT count;
	int offset;

	ZeroMemory(mem + param, 16 + SGP_LINE_TEST_GUARD * 2 + SGP_LINE_TEST_PITCH * 8);
	STOREINTELWORD(mem + param + 0, bltmode);
	STOREINTELWORD(mem + param + 2, (UINT16)(((x_start & 3) << 4) | 1));
	STOREINTELWORD(mem + param + 4, width);
	STOREINTELWORD(mem + param + 6, height);
	STOREINTELWORD(mem + param + 8, SGP_LINE_TEST_PITCH);
	STOREINTELWORD(mem + param + 10, (UINT16)address);
	STOREINTELWORD(mem + param + 12, (UINT16)(address >> 16));
	sgp.color = 0xffff;
	sgp.pc = param;
	cmd_line();
	for (count = 0; sgp.func != FUNC_FETCH_COMMAND; count++) {
		if (count >= 256) {
			return (FALSE);
		}
		if (sgp.func == FUNC_EXEC_LINE_X) {
			exec_line_x();
		} else if (sgp.func == FUNC_EXEC_LINE_Y) {
			exec_line_y();
		} else {
			return (FALSE);
		}
	}
	for (offset = -SGP_LINE_TEST_GUARD; offset < SGP_LINE_TEST_PITCH * 8 + SGP_LINE_TEST_GUARD;
	     offset++) {
		const BYTE value = mem[base + offset];
		const int y = (offset >= 0) ? offset / SGP_LINE_TEST_PITCH : -1;
		const int x = (offset % SGP_LINE_TEST_PITCH) * 2;
		int half;

		for (half = 0; half < 2; half++) {
			const BOOL lit = ((half == 0) ? (value >> 4) : (value & 0x0f)) != 0;
			const BOOL corner =
			    ((x + half == x_start) && (y == y_start)) || ((x + half == x_end) && (y == y_end));
			const BOOL inside = (offset >= 0) && (offset < SGP_LINE_TEST_PITCH * 8) &&
			                    (x + half >= x0) && (x + half <= x1) && (y >= y0) && (y <= y1);
			if ((lit && !inside) || (corner && !lit)) {
				return (FALSE);
			}
		}
	}
	return (TRUE);
}

static BOOL scan_result_matches(BOOL left, UINT16 width, UINT32 address, int dot) {
	if (finish_scan_selftest(left) != SUCCESS) {
		return (FALSE);
	}
	return ((sgp.dest.width == width) && (sgp.dest.address == address) && (sgp.dest.dot == dot));
}

static BYTE hex_pair(char digit) {
	const BYTE value = (BYTE)((digit <= '9') ? (digit - '0') : (digit - 'A' + 10));
	return (BYTE)(value * 0x11);
}

/* S=3 and D=5 as in tools/hardware/sgprop: a 1-bpp pattern F0F0h expanded
 * over one line, checked at the first set and the first clear source bit. */
static BOOL sgp_expansion_matches_hardware(void) {
	static const char set_bit[2][17] = {"0145236789CDABEF", "00003333CCCCFFFF"};
	static const char clear_bit[2][17] = {"00550055AAFFAAFF", "5555555555555555"};
	const UINT32 source = 0x3100, target = 0x3200;
	BYTE saved[0x140];
	int depth, tp, op, i;
	BOOL ok = TRUE;

	CopyMemory(saved, mem + source, sizeof(saved));
	STOREINTELWORD(mem + source, 0xf0f0);
	for (depth = 1; depth <= 3; depth++) {
		for (tp = 0; tp < 2; tp++) {
			for (op = 0; op < 16; op++) {
				FillMemory(mem + target, 0x40, 0x55);
				ZeroMemory(&sgp.src, sizeof(sgp.src));
				ZeroMemory(&sgp.dest, sizeof(sgp.dest));
				sgp.src.width = sgp.dest.width = 16;
				sgp.src.height = sgp.dest.height = 1;
				sgp.src.fbw = 4;
				sgp.dest.fbw = 64;
				sgp.src.address = source;
				sgp.dest.address = target;
				sgp.dest.scrnmode = depth;
				sgp.color = 0x3333;
				sgp.bltmode = (UINT16)((tp << 8) | op);
				init_block(&sgp.src);
				init_block(&sgp.dest);
				init_src_line();
				init_dest_line();
				sgp.func = FUNC_EXEC_BITBLT;
				for (i = 0; (i < 64) && (sgp.func == FUNC_EXEC_BITBLT); i++) {
					exec_bitblt();
				}
				if ((mem[target] != hex_pair(set_bit[tp][op])) ||
				    (mem[target + (1 << depth)] != hex_pair(clear_bit[tp][op]))) {
					fprintf(stderr, "M211_SGP_EXPANSION depth=%d tp=%d op=%X got=%02x/%02x\n",
					        depth, tp, (unsigned)op, mem[target], mem[target + (1 << depth)]);
					ok = FALSE;
				}
			}
		}
	}
	/* LINE after a 1-bpp transfer: TP=1 draws as TP=0, colour 0 included. */
	for (i = 0; i < 2 * 2 * 2 * 16; i++) {
		static const char line3[] = "0145236789CDABEF";
		static const char line0[] = "00550055AAFFAAFF";
		const BOOL vertical = (i & 0x40) != 0;
		const char *expected = (i & 0x20) ? line0 : line3;

		op = i & 15;
		tp = (i >> 4) & 1;
		FillMemory(mem + target, 0x40, 0x55);
		STOREINTELWORD(mem + source + 0, (UINT16)((tp << 8) | op));
		STOREINTELWORD(mem + source + 2, 3);
		STOREINTELWORD(mem + source + 4, (UINT16)(vertical ? 1 : 2));
		STOREINTELWORD(mem + source + 6, (UINT16)(vertical ? 2 : 1));
		STOREINTELWORD(mem + source + 8, 4);
		STOREINTELWORD(mem + source + 10, (UINT16)target);
		STOREINTELWORD(mem + source + 12, (UINT16)(target >> 16));
		sgp.src.scrnmode = 0;
		sgp.color = (i & 0x20) ? 0 : 0x3333;
		sgp.pc = source;
		cmd_line();
		if (sgp.func != (vertical ? FUNC_EXEC_LINE_Y : FUNC_EXEC_LINE_X)) {
			ok = FALSE;
			break;
		}
		while (sgp.func == FUNC_EXEC_LINE_X) {
			exec_line_x();
		}
		while (sgp.func == FUNC_EXEC_LINE_Y) {
			exec_line_y();
		}
		if ((mem[target] != hex_pair(expected[op])) ||
		    (mem[target + (vertical ? 4 : 2)] != hex_pair(expected[op]))) {
			fprintf(stderr, "M211_SGP_LINE vertical=%d color=%04x tp=%d op=%X got=%02x\n",
			        vertical, sgp.color, tp, (unsigned)op, mem[target]);
			ok = FALSE;
		}
	}
	CopyMemory(mem + source, saved, sizeof(saved));
	return ok;
}

BOOL sgp_manual_commands_selftest(void) {
	static const UINT16 rop_expected[16] = {0x0000, 0x0303, 0x3030, 0x0000, 0x0c0c, 0x0f0f,
	                                        0x3c3c, 0x3f3f, 0xc0c0, 0xc3c3, 0xf0f0, 0xf3f3,
	                                        0xcccc, 0xcfcf, 0xfcfc, 0xffff};
	const UINT32 descriptor_address = 0x001000;
	const UINT32 destination_address = 0x001020;
	BYTE saved_descriptor[12];
	BYTE saved_destination[4];
	BYTE saved_line[16 + SGP_LINE_TEST_GUARD * 2 + SGP_LINE_TEST_PITCH * 8];
	_SGP saved_sgp;
	_SGP_BLOCK block;
	SINT32 saved_cpu_remclock;
	UINT saved_model_va;
	UINT16 dat;
	UINT16 mask;
	UINT index;
	BOOL result;

	CopyMemory(saved_descriptor, mem + descriptor_address, sizeof(saved_descriptor));
	CopyMemory(saved_destination, mem + destination_address, sizeof(saved_destination));
	CopyMemory(saved_line, mem + SGP_LINE_TEST_BASE - 16, sizeof(saved_line));
	saved_sgp = sgp;
	saved_cpu_remclock = CPU_REMCLOCK;
	saved_model_va = pccore.model_va;
	result = FAILURE;

	STOREINTELWORD(mem + descriptor_address + 0, 0x0031);
	STOREINTELWORD(mem + descriptor_address + 2, 0x3abc);
	STOREINTELWORD(mem + descriptor_address + 4, 0xf456);
	STOREINTELWORD(mem + descriptor_address + 6, 0x0006);
	STOREINTELWORD(mem + descriptor_address + 8, 0x1235);
	STOREINTELWORD(mem + descriptor_address + 10, 0x0020);

	pccore.model_va = PCMODEL_VA1;
	fetch_block(descriptor_address, &block);
	if ((block.scrnmode != 1) || (block.dot != 3) || (block.width != 0x0abc) ||
	    (block.height != 0x0456) || (block.fbw != 6) || (block.address != 0x201234)) {
		goto restore;
	}
	/* M109a: FFF3h, a 12-byte source read upwards, is -12 on both models. */
	STOREINTELWORD(mem + descriptor_address + 6, 0xfff3);
	fetch_block(descriptor_address, &block);
	if (block.fbw != -12) {
		goto restore;
	}
	STOREINTELWORD(mem + descriptor_address + 6, 0x0006);

	pccore.model_va = PCMODEL_VA2;
	fetch_block(descriptor_address, &block);
	if ((block.width != 0x3abc) || (block.height != 0xf456) || (block.fbw != 6) ||
	    (block.address != 0x201234)) {
		goto restore;
	}
	STOREINTELWORD(mem + descriptor_address + 6, 0xfff3);
	fetch_block(descriptor_address, &block);
	if (block.fbw != -12) {
		goto restore;
	}
	/* M128: FFF4h is -10; FFF6h, FFF2h and FFF0h are undefined on hardware. */
	STOREINTELWORD(mem + descriptor_address + 6, 0xfff4);
	fetch_block(descriptor_address, &block);
	if ((block.fbw != -10) || (SGP_FBW_STEP(block) != -10)) {
		goto restore;
	}
	STOREINTELWORD(mem + descriptor_address + 6, 0xfff6);
	fetch_block(descriptor_address, &block);
	if (!(block.fbw & SGP_FBW_UNDEFINED) || (SGP_FBW_STEP(block) != -8)) {
		goto restore;
	}
	if (!sgp_fbw_undefined(0xfff2) || !sgp_fbw_undefined(0xfff0) || sgp_fbw_undefined(0xfff3) ||
	    sgp_fbw_undefined(0xfff4) || sgp_fbw_undefined(0x0006) || sgp_fbw_undefined(0x000e)) {
		goto restore;
	}

	/* Descriptor and mode negative cases remain explicit and machine-checked. */
	if (!sgp_fbw_aligned(0x0020) || sgp_fbw_aligned(0x0022)) {
		goto restore;
	}
	if (sgp_command_known(0x0000) || !sgp_command_known(0x0002) ||
	    !sgp_command_known(0x000c) || sgp_command_known(0x000d) ||
	    sgp_command_known(0xffff)) {
		goto restore;
	}
	/* NOP costs its nominal 10 units times the model's setup factor (M128). */
	sgp.remainclock = 1000;
	sgp_cost_fraction = 0;
	cmd_nop();
	if (sgp.remainclock != 1000 - (SINT32)((10 * sgp_cost_scale[(pccore.model_va == PCMODEL_VA2) ? 1 : 0]
	                                                              [SGP_COST_SETUP]) >> 8)) {
		goto restore;
	}
	pccore.model_va = PCMODEL_VA1;
	sgp.remainclock = 1000;
	cmd_nop();
	if (sgp.remainclock != 1000 - ((10 * SGP_SCALE_VA_SETUP + 0) >> 8) &&
	    sgp.remainclock != 1000 - ((10 * SGP_SCALE_VA_SETUP + 0xff) >> 8)) {
		goto restore;
	}
	pccore.model_va = PCMODEL_VA2;
	block.scrnmode = 0;
	block.dot = 0;
	block.width = 8;
	block.height = 1;
	block.fbw = 4;
	sgp.dest.scrnmode = 1;
	if (!sgp_blt_mode_valid(0x0000, &block, &sgp.dest) ||
	    !sgp_blt_mode_valid(0x0100, &block, &sgp.dest) ||
	    sgp_blt_mode_valid(0x0400, &block, &sgp.dest) ||
	    sgp_blt_mode_valid(0x0500, &block, &sgp.dest) ||
	    sgp_blt_mode_valid(0x0300, &block, &sgp.dest)) {
		goto restore;
	}
	block.scrnmode = 1;
	if (!sgp_blt_mode_valid(0x0400, &block, &sgp.dest)) {
		goto restore;
	}

	/* M211: the TP=1 rows SGPROP read from a PC-88VA and a PC-88VA2. */
	if (!sgp_expansion_matches_hardware()) {
		goto restore;
	}

	/* LINE directions as on hardware: 0800h right-to-left, 0400h upward. */
	if (!line_result_matches(0x0005, 9, 2, 5, 3, 13, 4) ||
	    !line_result_matches(0x0805, 10, 2, 4, 2, 7, 3) ||
	    !line_result_matches(0x0405, 10, 5, 2, 4, 11, 2) ||
	    !line_result_matches(0x0c05, 21, 6, 3, 5, 19, 2)) {
		goto restore;
	}

	for (index = 0; index < NELEMENTS(rop_expected); index++) {
		sgp.bltmode = (UINT16)index;
		mask = 0xffff;
		dat = logicalop(0x0f0f, 0x3333, &mask);
		if (index == 3) {
			if (mask != 0) {
				goto restore;
			}
		} else if ((mask != 0xffff) || (dat != rop_expected[index])) {
			goto restore;
		}
	}

	STOREINTELWORD(mem + destination_address, 0x0f0f);
	sgp.dest.nextaddress = destination_address;
	sgp.dest.scrnmode = 1;
	sgp.newval = 0x1111;
	sgp.newvalmask = 0xffff;
	sgp.bltmode = 0x0205;
	write_dest2();
	if (LOADINTELWORD(mem + destination_address) != 0x1f1f) {
		goto restore;
	}

	STOREINTELWORD(mem + destination_address, SWAPWORD(0x1234));
	STOREINTELWORD(mem + destination_address + 2, SWAPWORD(0x5678));
	sgp.dest.scrnmode = 1;
	sgp.dest.address = destination_address;
	sgp.dest.dot = 0;
	sgp.dest.width = 8;
	sgp.color = 0x7777;
	if (!scan_result_matches(FALSE, 6, destination_address, 0)) {
		goto restore;
	}

	sgp.dest.address = destination_address;
	sgp.dest.dot = 0;
	sgp.dest.width = 8;
	sgp.color = 0x1111;
	if ((finish_scan_selftest(FALSE) != SUCCESS) || (sgp.dest.width != 0) ||
	    (sgp.dest.address != destination_address) || (sgp.dest.dot != 0)) {
		goto restore;
	}

	sgp.dest.address = destination_address;
	sgp.dest.dot = 0;
	sgp.dest.width = 8;
	sgp.color = 0x9999;
	if ((finish_scan_selftest(FALSE) != SUCCESS) || (sgp.dest.width != 8) ||
	    (sgp.dest.address != destination_address) || (sgp.dest.dot != 0)) {
		goto restore;
	}

	sgp.dest.address = destination_address;
	sgp.dest.dot = 3;
	sgp.dest.width = 2;
	sgp.color = 0x5555;
	if ((finish_scan_selftest(FALSE) != SUCCESS) || (sgp.dest.width != 1) ||
	    (sgp.dest.address != destination_address) || (sgp.dest.dot != 3)) {
		goto restore;
	}

	sgp.dest.address = destination_address + 2;
	sgp.dest.dot = 3;
	sgp.dest.width = 8;
	sgp.color = 0x3333;
	if (!scan_result_matches(TRUE, 5, destination_address, 3)) {
		goto restore;
	}

	sgp.dest.address = destination_address + 2;
	sgp.dest.dot = 3;
	sgp.dest.width = 8;
	sgp.color = 0x8888;
	if ((finish_scan_selftest(TRUE) != SUCCESS) || (sgp.dest.width != 0) ||
	    (sgp.dest.address != destination_address + 2) || (sgp.dest.dot != 3)) {
		goto restore;
	}

	sgp.dest.address = destination_address + 2;
	sgp.dest.dot = 3;
	sgp.dest.width = 8;
	sgp.color = 0x9999;
	if ((finish_scan_selftest(TRUE) != SUCCESS) || (sgp.dest.width != 8) ||
	    (sgp.dest.address != destination_address + 2) || (sgp.dest.dot != 3)) {
		goto restore;
	}

	result = SUCCESS;

restore:
	CopyMemory(mem + descriptor_address, saved_descriptor, sizeof(saved_descriptor));
	CopyMemory(mem + destination_address, saved_destination, sizeof(saved_destination));
	CopyMemory(mem + SGP_LINE_TEST_BASE - 16, saved_line, sizeof(saved_line));
	sgp = saved_sgp;
	CPU_REMCLOCK = saved_cpu_remclock;
	pccore.model_va = saved_model_va;
	return (result);
}

// ---- I/O

static REG8 IOINPCALL sgp_i_notimpl(UINT port) {
	REG8 dat;

	if (port & 1) {
		// high
		// Real-hardware readback is unstable; return the observed mask pattern.
		if (port == 0x501 || port == 0x503) {
			dat = 0xff;
		} else {
			dat = (port & 0x02) ? 0xfd : 0xff;
		}
	} else {
		// low
		// Real-hardware readback is unstable; return the observed mask pattern.
		dat = ((port & 0x0f) == 0x0a) ? 0xfa : 0xfe;
	}

	TRACEOUT(("SGP: read unknown port %x: value=%x cs:ip=%.4x %.4x", port, dat, CPU_CS, CPU_IP));

	return dat;
}

static REG8 IOINPCALL sgp_i_notactive(UINT port) {
	REG8 dat;

	dat = ((port & 0x0f) == 0x0a) ? 0xfa : 0xfe;
	return dat;
}

/*
SGP program-counter register.
*/
static void IOOUTCALL sgp_o500(UINT port, REG8 dat) {
	UINT32 mask;
	int bit;

	TRACEOUT(
	    ("SGP: io out port=%04x width=8 value=%02x cs:ip=%.4x:%.4x", port, dat, CPU_CS, CPU_IP));
	mask = 0x000000ffL;
	bit = (port - 0x500) * 8;
	mask <<= bit;
	sgp.initialpc = (sgp.initialpc & ~mask | ((UINT32)dat << bit)) & 0xfffffffeL;
}

/*
Interrupt-enable and abort-request register.
*/
static void IOOUTCALL sgp_o504(UINT port, REG8 dat) {
	TRACEOUT(
	    ("SGP: io out port=%04x width=8 value=%02x cs:ip=%.4x:%.4x", port, dat, CPU_CS, CPU_IP));
	dat &= SGP_INTF | SGP_ABORT;
	sgp.ctrl = dat;
	if (sgp.ctrl & SGP_ABORT) {
		sgp.busy &= ~SGP_BUSY;
		setintreq();
	}
	if (!(sgp.ctrl & SGP_INTF)) {
		if (sgp.intreq) {
			sgp.intreq = 0;
			pic_resetirq(8);
		}
	}
}

static REG8 IOINPCALL sgp_i504(UINT port) {
	TRACEOUT(("SGP: io in port=%04x width=8 value=%02x cs:ip=%.4x:%.4x", port, sgp.ctrl, CPU_CS,
	          CPU_IP));
	if (!gactrlva.gmsp)
		return sgp_i_notactive(port);
	return sgp.ctrl;
}

/*
Execution-attention register.
*/
static void IOOUTCALL sgp_o506(UINT port, REG8 dat) {
	TRACEOUT(
	    ("SGP: io out port=%04x width=8 value=%02x cs:ip=%.4x:%.4x", port, dat, CPU_CS, CPU_IP));
	dat &= SGP_BUSY;
	if (!(sgp.busy & SGP_BUSY) && (dat & SGP_BUSY)) {
		// Execution-attention register.
		//sgp.func = fetch_command;
		sgp.func = FUNC_FETCH_COMMAND;
		sgp.pc = sgp.initialpc;
		TRACEOUT(("SGP: start: pc=%04x", sgp.pc));
	}
	sgp.busy = dat;
}

/*
Status register.
*/
static REG8 IOINPCALL sgp_i506(UINT port) {
	TRACEOUT(("SGP: io in port=%04x width=8 value=%02x cs:ip=%.4x:%.4x", port, sgp.busy, CPU_CS,
	          CPU_IP));
	if (!gactrlva.gmsp)
		return sgp_i_notactive(port);
	//	TRACEOUT(("SGP: read status: %02x", sgp.busy));
	return sgp.busy;
}

/*
???
*/
static REG8 IOINPCALL sgp_i508(UINT port) {
	if (!gactrlva.gmsp)
		return sgp_i_notactive(port);
	TRACEOUT(("sgp: read unknown port %x: cs:ip=%.4x:%.4x", port, CPU_CS, CPU_IP));
	return 1;
}

// ---- I/F

void sgp_reset(void) {
	ZeroMemory(&sgp, sizeof(sgp));
	clockscale_reset(&sgp_clock_scale);
	sgp.lastclock = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
}

void sgp_bind(void) {
	int i;

	for (i = 0x500; i < 0x510; i++) {
		iocore_attachinp(i, sgp_i_notimpl);
	}

	for (i = 0x500; i < 0x504; i++) {
		iocore_attachout(i, sgp_o500);
	}
	iocore_attachout(0x504, sgp_o504);
	iocore_attachinp(0x504, sgp_i504);

	iocore_attachout(0x506, sgp_o506);
	iocore_attachinp(0x506, sgp_i506);

	iocore_attachinp(0x508, sgp_i508);
}
