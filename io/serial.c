#include "compiler.h"
#include "cpucore.h"
#include "commng.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "cmt.h"
#include "machine/keystat.h"
#include "memoryva.h"

#if defined(SUPPORT_OPRECORD)
#include "oprecord.h"
#endif

/*
  ToDo: 
	Port 197H keyboard-sub-CPU commands; only the operation-class RESET command is implemented.
*/

#include "iocoreva.h"

/*
Map scan codes to key-matrix port index (high nibble) and bit index (low nibble).
*/
static UINT8 scantomap[0x80] = {
    // ESC,   1,   2,   3,   4,   5,   6,   7,   8,   9,   0,   -,   ^,   \,  BS, TAB,
    0x97,
    0x61,
    0x62,
    0x63,
    0x64,
    0x65,
    0x66,
    0x67,
    0x70,
    0x71,
    0x60,
    0x57,
    0x56,
    0x54,
    0xc5,
    0xa0,
    //   Q,   W,   E,   R,   T,   Y,   U,   I,   O,   P,   @,   [, RET,   A,   S,   D,
    0x41,
    0x47,
    0x25,
    0x42,
    0x44,
    0x51,
    0x45,
    0x31,
    0x37,
    0x40,
    0x20,
    0x53,
    0xe0,
    0x21,
    0x43,
    0x24,
    //   F,   G,   H,   J,   K,   L,   ;,   :,   ],   Z,   X,   C,   V,   B,   N,   M,
    0x26,
    0x27,
    0x30,
    0x32,
    0x33,
    0x34,
    0x73,
    0x72,
    0x55,
    0x52,
    0x50,
    0x23,
    0x46,
    0x22,
    0x36,
    0x35,
    //   <,   >,   /,   _, SPC,CONV, RUP,RDOWN,INS, DEL,  UP,LEFT,RIGHT,DOWN, CLR,HELP,
    0x74,
    0x75,
    0x76,
    0x77,
    0xf6,
    0xd0,
    0xb0,
    0xb1,
    0xc6,
    0xc7,
    0x81,
    0xa2,
    0x82,
    0xa1,
    0x80,
    0xa3,
    //   -,   /,   7,   8,   9,   *,   4,   5,   6,   +,   1,   2,   3,   =,   0,   ,,
    0xa5,
    0xa6,
    0x07,
    0x10,
    0x11,
    0x12,
    0x04,
    0x05,
    0x06,
    0x13,
    0x01,
    0x02,
    0x03,
    0x14,
    0x00,
    0x15,
    //   .,DECIDE,
    0x16,
    0xd1,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    //STOP,COPY,  F1,  F2,  F3,  F4,  F5,  F6,  F7,  F8,  F9, F10
    0x90,
    0xa4,
    0xf1,
    0xf2,
    0xf3,
    0xf4,
    0xf5,
    0xc0,
    0xc1,
    0xc2,
    0xc3,
    0xc4,
    0xff,
    0xff,
    0xff,
    0xff,
    //LSFT,CAPS,KANA,GRPH,CTRL,    ,    ,    ,RSFT, RET,  PC,FULLWIDTH
    0xe2,
    0xa7,
    0x85,
    0x84,
    0x87,
    0xff,
    0xff,
    0xff,
    0xe3,
    0xe1,
    0xd2,
    0xd3,
    0xff,
    0xff,
    0xff,
    0xff,
};

/*
	The following matrix positions are emulator-internal and cannot be read through I/O.
	0xf1-0xf5: F1-F5
	0xf6     : SPACE
*/

static void setmapbit(UINT8 pos, BOOL brkflag) {
	UINT8 bit;
	UINT8 port;

	if (pos == 0xff)
		return;

	bit = (1 << (pos & 0x07));
	port = pos >> 4;
	if (brkflag) {
		// break
		keybrd.keymap[port] |= bit;
	} else {
		// make
		keybrd.keymap[port] &= ~bit;
	}
}

static void updatekeymap(UINT8 scancode) {
	UINT8 pos;
	BOOL brkflg;

	pos = scantomap[scancode & 0x7f];
	brkflg = scancode & 0x80;
	setmapbit(pos, brkflg);

	// SHIFT
	setmapbit(0x86, !((~keybrd.keymap[0x0e] & 0x0c) | // SFT RT, SFT LT
	                  (~keybrd.keymap[0x0c] & 0x5f)   // INS, F10-F6
	                  ));

	// INSDEL
	setmapbit(0x83, !(~keybrd.keymap[0x0c] & 0xe0)); // INS,DEL,BS

	// RETURN
	setmapbit(0x17, !(~keybrd.keymap[0x0e] & 0x03)); // RET 10, RET FK

	// SPACES
	setmapbit(0x96, !((~keybrd.keymap[0x0f] & 0x40) | // SPACE
	                  (~keybrd.keymap[0x0d] & 0x03)   // DECIDE and CONVERT
	                  ));

	// F1-F5
	keybrd.keymap[0x09] =
	    (keybrd.keymap[0x09] & 0xc1) | ((keybrd.keymap[0x0c] << 1) & keybrd.keymap[0x0f] & 0x3e);
}

/* BASIC needs two matching scans, but a busy VRTC may skip scans.
 * Matrix pacing is transient and independent of the V3 controller FIFO. */
enum {
	KB_MATRIX_QUEUE = 64,
	KB_MATRIX_HOLD = 2,
	KB_MATRIX_TAIL = 40,
	KB_MATRIX_SHORT = 10, /* Longest two-scan interval at 4 MHz. */
	KB_MATRIX_SPACE = 0x34,
	KB_MATRIX_TIMEOUT = 15,
	KB_MATRIX_TAP = 0x100,
	KB_MATRIX_PACED = 0x200
};

static UINT16 matrix_queue[KB_MATRIX_QUEUE];
static BOOL matrix_tap, matrix_paced;
static UINT matrix_queued, matrix_gap, matrix_tail;
static struct matrix_wait {
	UINT8 row, gap, timeout, scans, pending;
	UINT reads;
} matrix_waits[0x80];
static UINT matrix_reads[16];
static BOOL matrix_barrier;

BOOL keyboard_matrix_busy(void) {
	return matrix_queued || matrix_gap;
}

UINT keyboard_matrix_phase_frames(void) {
	return pccore_88_clock4() ? 5 : 3;
}

void keyboard_matrix_tap(BOOL active) {
	matrix_tap = active && memoryva_88_mode && !memoryva_pc8001;
}

static UINT8 matrix_tick;
static UINT8 matrix_made_tick[0x80];
static UINT8 matrix_held[0x80 / 8];

static BOOL matrix_release_waits(UINT8 data) {
	const UINT code = data & 0x7f;
	return (data & 0x80) && (matrix_held[code >> 3] & (1 << (code & 7))) &&
	       ((UINT8)(matrix_tick - matrix_made_tick[code]) < KB_MATRIX_HOLD);
}

static void updatekeymap(UINT8 scancode);

static struct matrix_wait *matrix_wait_for(UINT8 data) {
	const UINT code = data & 0x7f;
	return &matrix_waits[code == 0x78 ? 0x70 : code]; /* shared Shift */
}

static void matrix_apply(UINT8 data) {
	const UINT code = data & 0x7f;
	const BOOL repeat = !matrix_paced && memoryva_88_mode && !memoryva_pc8001 && data < 0x70 &&
	                    (matrix_held[code >> 3] & (1 << (code & 7)));
	if (data & 0x80) {
		matrix_held[code >> 3] &= (UINT8) ~(1 << (code & 7));
	} else {
		matrix_held[code >> 3] |= (UINT8)(1 << (code & 7));
		matrix_made_tick[code] = matrix_tick;
	}
	updatekeymap(data);
	if (repeat) {
		return; /* Renew the minimum hold, not the scan wait. */
	}
	/* With the other Shift down, row 8 did not change. */
	if (matrix_paced && (code == 0x70 || code == 0x78) &&
	    !(keybrd.keymap[14] & (code == 0x70 ? 8 : 4))) {
		return;
	}
	matrix_gap = keyboard_matrix_phase_frames();
	if (matrix_paced || (memoryva_88_mode && !memoryva_pc8001 && data < 0x70)) {
		/* Track the row BASIC scans, including the aliases in updatekeymap. */
		struct matrix_wait *wait = matrix_wait_for(data);
		const UINT pos = scantomap[code];
		UINT row = pos >> 4;
		if (pos >= 0xc0 && pos <= 0xc7) {
			row = pos < 0xc5 ? 9 : 8; /* F6-F10 or BS/INS/DEL */
		} else if (pos >= 0xe0 && pos <= 0xe3) {
			row = pos < 0xe2 ? 1 : 8; /* Return or Shift */
		} else if (pos == 0xd0 || pos == 0xd1 || row == 0xf) {
			row = 9; /* Space or F1-F5 */
		}
		wait->row = row;
		/* Two chords behind at 4 MHz: catch up on ordinary keys only. */
		wait->gap = !matrix_paced || (!matrix_barrier && matrix_queued >= 8 && pccore_88_clock4())
		                ? KB_MATRIX_HOLD : matrix_gap;
		wait->timeout = matrix_paced ? KB_MATRIX_TIMEOUT : KB_MATRIX_SHORT;
		wait->reads = matrix_reads[row];
		wait->scans = 0;
	}
}

static void matrix_flush(void) {
	UINT i;
	for (i = 0; i < 0x70; i++) {
		if (matrix_waits[i].pending) {
			matrix_apply(i | 0x80);
		}
	}
	for (i = 0; i < matrix_queued; i++) {
		matrix_apply((UINT8)matrix_queue[i]);
	}
	matrix_queued = matrix_gap = matrix_tail = 0;
	memset(matrix_waits, 0, sizeof(matrix_waits));
	matrix_paced = matrix_barrier = FALSE;
}

void keyboard_matrix_finish_taps(void) {
	if (matrix_paced || (memoryva_88_mode && !memoryva_pc8001)) {
		matrix_flush();
	}
}

static BOOL matrix_try(UINT16 event, UINT prior) {
	const UINT8 data = (UINT8)event;
	const BOOL shift = (data & 0x77) == 0x70;
	const BOOL plain = !(event & KB_MATRIX_PACED) && memoryva_88_mode && !memoryva_pc8001;
	/* Independent ordinary keys may pass a blocked re-press. */
	while (prior) {
		const UINT16 prev = matrix_queue[--prior];
		const BOOL prev_shift = (prev & 0x77) == 0x70;
		if (!plain || (prev & KB_MATRIX_PACED) || !((prev ^ data) & 0x7f) ||
		    (shift && (prev & 0x7f) < KB_MATRIX_SPACE) ||
		    (prev_shift && (shift || (data & 0x7f) < KB_MATRIX_SPACE))) {
			return FALSE;
		}
	}
	/* Do not change an unread letter's case. Arrows are not letters. */
	for (UINT i = 0; shift && i < (plain ? KB_MATRIX_SPACE : 0x70); i++) {
		if (matrix_waits[i].gap && (matrix_held[i >> 3] & (1 << (i & 7)))) {
			return FALSE;
		}
	}
	if (event & KB_MATRIX_PACED) {
		/* Ordinary chord members share scans; taps still serialize both ways. */
		const BOOL tap = (event & KB_MATRIX_TAP) != 0;
		if ((tap || matrix_barrier) ? matrix_gap : matrix_wait_for(data)->gap) {
			return FALSE;
		}
		/* Shift and the letter can straddle a scan. Show Shift first. */
		if (data < 0x70 && matrix_waits[0x70].gap && !matrix_waits[0x70].scans) {
			return FALSE;
		}
		matrix_barrier = tap || (shift && (data & 0x80));
		if (tap) {
			matrix_tail = KB_MATRIX_TAIL;
		}
		if (tap && data < 0x70 && (matrix_held[data >> 3] & (1 << (data & 7)))) {
			matrix_apply(data | 0x80);
			return FALSE;
		}
	} else if (matrix_release_waits(data)) {
		return FALSE;
	} else if (plain && (data & 0x7f) < 0x70) {
		struct matrix_wait *wait = matrix_wait_for(data);
		if (wait->pending) {
			return FALSE;
		}
		/* Keep the extra break wait off the FIFO head. */
		if ((data & 0x80) && wait->gap) {
			wait->pending = TRUE;
			return TRUE;
		}
	}
	matrix_apply(data);
	return TRUE;
}

/* A pending break turns the next make into a new press, not a repeat. */
static BOOL matrix_unchanged(UINT8 data) {
	const UINT pos = scantomap[data & 0x7f];
	UINT i = matrix_queued;
	while (i) {
		const UINT8 pending = (UINT8)matrix_queue[--i];
		if (scantomap[pending & 0x7f] == pos) {
			return !((pending ^ data) & 0x80);
		}
	}
	if (matrix_wait_for(data)->pending) {
		return (data & 0x80) != 0;
	}
	return !!(keybrd.keymap[pos >> 4] & (1 << (pos & 7))) == !!(data & 0x80);
}

static void matrix_send(UINT8 data) {
	UINT16 event = data;
	if (matrix_tap) {
		event |= KB_MATRIX_TAP;
		matrix_paced = TRUE;
	} else if (matrix_paced && matrix_unchanged(data)) {
		return;
	}
	if (matrix_paced) {
		event |= KB_MATRIX_PACED;
	}
	/* A mirrored Shift and the tap's opposite adjustment can still be
	 * pending together. Their net Shift state is already visible. */
	if (matrix_queued && ((data & 0x7f) == 0x70 || (data & 0x7f) == 0x78)) {
		UINT i = matrix_queued - 1;
		/* Consecutive capitals may have a letter break between Shift up/down. */
		if (i && data < 0x80 && matrix_queue[i] >= (KB_MATRIX_PACED | 0x80) &&
		    matrix_queue[i] < (KB_MATRIX_PACED | 0xf0) && matrix_queue[i - 1] == (event | 0x80)) {
			i--;
		} else if (i && (UINT8)matrix_queue[i] == (data ^ 0x88)) {
			i--; /* Both sides were adjusted together. */
		}
		if ((UINT8)matrix_queue[i] == (data ^ 0x80) &&
		    (((event | matrix_queue[i]) & KB_MATRIX_TAP) || (matrix_paced && data < 0x80))) {
			matrix_queue[i] = matrix_queue[--matrix_queued];
			return;
		}
	}
	if (matrix_try(event, matrix_queued)) {
		return;
	}
	if (matrix_queued >= KB_MATRIX_QUEUE) {
		if (!matrix_paced) {
			matrix_flush();
			matrix_apply(data);
			return;
		}
		/* Force only the oldest change; keep pacing the rest. */
		matrix_apply((UINT8)matrix_queue[0]);
		matrix_barrier = TRUE;
		memmove(matrix_queue, matrix_queue + 1, --matrix_queued * sizeof(*matrix_queue));
	}
	matrix_queue[matrix_queued++] = event;
}

void keyboard_matrix_tick(void) {
	UINT done, kept = 0;

	matrix_tick++;
	if (matrix_gap) {
		matrix_gap--;
		for (done = 0; done < 0x80; done++) {
			struct matrix_wait *wait = &matrix_waits[done];
			if (!wait->gap) {
				continue;
			}
			if (wait->reads != matrix_reads[wait->row]) {
				wait->reads = matrix_reads[wait->row];
				wait->scans++;
			}
			if (!--wait->timeout || wait->gap > 1 || wait->scans >= 2) {
				wait->gap--;
			}
			if (!wait->gap && wait->pending) {
				wait->pending = FALSE;
				matrix_apply(done | 0x80);
			}
			if (matrix_gap < wait->gap) {
				matrix_gap = wait->gap;
			}
		}
	}
	if (matrix_tail) {
		matrix_tail--;
	}
	if (!matrix_tail && !keyboard_matrix_busy()) {
		matrix_paced = FALSE;
	}
	for (done = 0; done < matrix_queued; done++) {
		if (!matrix_try(matrix_queue[done], kept)) {
			matrix_queue[kept++] = matrix_queue[done];
		}
	}
	matrix_queued = kept;
}

static REG8 convertmodeldependent(REG8 data) {
	REG8 code;

	code = data & 0x7f;
	if (code >= 0x52) {
		if (code < 0x58) {
			return 0xff;
		} else if (code < 0x5c) {
			code += 0x20; // Right SHIFT, keypad RETURN, PC, and FULLWIDTH.
		} else if (code < 0x60) {
			return 0xff;
		} else if (code >= 0x75) {
			return 0xff;
		}
		data = (data & 0x80) | code;
	}
	return data;
}

// ---- Keyboard

void keyboard_callback(NEVENTITEM item) {
	if (item->flag & NEVENT_SETEVENT) {
		if ((keybrd.ctrls) || (keybrd.buffers)) {
			if (!(keybrd.status & 2)) {
				keybrd.status |= 2;
				if (keybrd.ctrls) {
					keybrd.ctrls--;
					keybrd.data = keybrd.ctr[keybrd.ctrpos];
					keybrd.ctrpos = (keybrd.ctrpos + 1) & KB_CTRMASK;
				} else if (keybrd.buffers) {
					keybrd.buffers--;
					keybrd.data = keybrd.buf[keybrd.bufpos];
					keybrd.bufpos = (keybrd.bufpos + 1) & KB_BUFMASK;
					//updatekeymap(keybrd.data);
				}
				//TRACEOUT(("recv -> %02x", keybrd.data));
			}
			pic_setirq(1);
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock, keyboard_callback, NEVENT_RELATIVE);
		}
	}
}

static REG8 IOINPCALL keyboard_i41(UINT port) {
	(void)port;
	keybrd.status &= ~2;
	pic_resetirq(1);
	//	TRACEOUT(("in41 -> %02x %.4x:%.8x", keybrd.data, CPU_CS, CPU_IP));
	return (keybrd.data);
}

static REG8 IOINPCALL keyboardva_i000(UINT port) {
	matrix_reads[port]++;
	if ((port == 0x0d) && memctrlva_pc_key_hidden()) {
		return (REG8)(keybrd.keymap[port] | 0x04); /* M203: PC released */
	}
	return (keybrd.keymap[port]);
}

static void IOOUTCALL keyboardva_o197(UINT port, REG8 dat) {
	TRACEOUT(("keyboard: o197 -> %02x %.4x:%.4x", dat, CPU_CS, CPU_IP));
	if ((dat & 0x40) == 0x40) {
		/* Tekumani shows bit 7 set for both command classes, while the VA ROM
         * writes 01b and 10b in bits 7-6. Ignore bit 7 and use bit 6 as the
         * class selector. */
		// Mode command; its option bits are not implemented.
	} else {
		// Operation command.
		if (dat & 0x01) {
			// RESET
			keyboard_resetsignal();
		}
	}

	(void)port;
}

// ----

void keyboard_reset(void) {
	UINT8 mapbkup[KB_MAP];

	// Preserve the host-maintained key matrix across a device reset.
	matrix_flush();
	CopyMemory(mapbkup, keybrd.keymap, sizeof(mapbkup));

	ZeroMemory(&keybrd, sizeof(keybrd));
	keybrd.data = 0xff;
	keybrd.mode = 0x5e;

	CopyMemory(keybrd.keymap, mapbkup, sizeof(keybrd.keymap));
	/*
	{
		int i;

		for (i = 0; i < KB_MAP; i++) {
			keybrd.keymap[i] = 0xff;
		}
	}
	*/
}

void keyboard_bind(void) {
	keystat_ctrlreset();
	keybrd.xferclock = pccore.realclock / 1920;

	{
		int i;
		for (i = 0; i < 0x0f; i++) {
			iocore_attachinp(i, keyboardva_i000);
		}
		iocore_attachinp(0x1c1, keyboard_i41);
		iocore_attachout(0x197, keyboardva_o197);
	}
}

void keyboard_resetsignal(void) {
	int i;

	keyboard_matrix_finish_taps();
	for (i = 0; i < KB_MAP; i++) {
		keybrd.keymap[i] = 0xff;
	}

	nevent_reset(NEVENT_KEYBOARD);
	keybrd.cmd = 0;
	keybrd.status = 0;
	keybrd.ctrls = 0;
	keybrd.buffers = 0;
	keystat_ctrlreset();
	keystat_resendstat();
}

void keyboard_ctrl(REG8 data) {
	if ((data == 0xfa) || (data == 0xfc)) {
		keybrd.ctrls = 0;
	}
	if (keybrd.ctrls < KB_CTR) {
		keybrd.ctr[(keybrd.ctrpos + keybrd.ctrls) & KB_CTRMASK] = data;
		keybrd.ctrls++;
		if (!nevent_iswork(NEVENT_KEYBOARD)) {
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock, keyboard_callback, NEVENT_ABSOLUTE);
		}
	}
}

static void keyboard_send_event(REG8 data, BOOL frame_scheduled) {
#if defined(SUPPORT_OPRECORD)
	oprecord_record_key(data);
#endif

	data = convertmodeldependent(data);
	if (data == 0xff)
		return;
	if (frame_scheduled) {
		/* Explicit guest-frame input needs no minimum host-tap duration.
		 * Apply older queued transitions first to preserve input order. */
		matrix_flush();
		matrix_apply(data);
	} else {
		matrix_send(data);
	}

	if (keybrd.buffers < KB_BUF) {
		keybrd.buf[(keybrd.bufpos + keybrd.buffers) & KB_BUFMASK] = data;
		keybrd.buffers++;
		if (!nevent_iswork(NEVENT_KEYBOARD)) {
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock, keyboard_callback, NEVENT_ABSOLUTE);
		}
	} else {
		keybrd.status |= 0x10;
	}
}

void keyboard_send(REG8 data) {
	keyboard_send_event(data, FALSE);
}

void keyboard_send_frame_scheduled(REG8 data) {
	keyboard_send_event(data, TRUE);
}

// ---- RS-232C

COMMNG cm_rs232c;

void rs232c_construct(void) {
	cm_rs232c = NULL;
}

void rs232c_destruct(void) {
	commng_destroy(cm_rs232c);
	cm_rs232c = NULL;
}

void rs232c_open(void) {
	if (cm_rs232c == NULL) {
		cm_rs232c = commng_create(COMCREATE_SERIAL);
		cm_rs232c->msg(cm_rs232c, COMMSG_SETRSFLAG, rs232c.cmd & 0x22); /* RTS, DTR */
	}
}

void rs232c_callback(void) {
	BOOL interrupt;
	const BOOL attached = commng_serial_attached();

	if (attached && cmt_selected()) {
		return;
	}
	interrupt = FALSE;
	/* A file byte waits for RX enable and an empty receive register. Poll
	 * only on character-clock events; do not advance input on status reads. */
	if (cm_rs232c && (!attached || ((rs232c.cmd & 4) && !(rs232c.result & 2))) &&
	    cm_rs232c->read(cm_rs232c, &rs232c.data)) {
		rs232c.result |= 2;
		/* 8214 mode: RXRDY is level 0; E6h bit 2 masks it. */
		pic8214_request(PIC8214_RXRDY);
		if (sysportva.c & 1) {
			interrupt = TRUE;
		}
	} else if (!attached) {
		rs232c.result &= (BYTE)~2;
	}
	if (sysportva.c & 4) {
		if (rs232c.send) {
			rs232c.send = 0;
			interrupt = TRUE;
		}
	}
	if (interrupt) {
		pic_setirq(4);
	}
}

BYTE rs232c_stat(void) {
	if (cm_rs232c == NULL) {
		rs232c_open();
	}
	return (cm_rs232c->getstat(cm_rs232c));
}

void rs232c_midipanic(void) {
	if (cm_rs232c) {
		cm_rs232c->msg(cm_rs232c, COMMSG_MIDIRESET, 0);
	}
}

// ----

static void IOOUTCALL rs232c_o30(UINT port, REG8 dat) {
	if (cmt_selected()) {
		cmt_write(dat);
		return;
	}
	if (commng_serial_attached()) {
		if (!(rs232c.cmd & 1)) {
			return;
		}
		rs232c_open();
	}
	if (cm_rs232c) {
		cm_rs232c->write(cm_rs232c, (UINT8)dat);
	}
	if (sysportva.c & 4) {
		rs232c.send = 0;
		pic_setirq(4);
	} else {
		rs232c.send = 1;
	}
	(void)port;
}

static void IOOUTCALL rs232c_o32(UINT port, REG8 dat) {
	if (!(dat & 0xfd)) {
		rs232c.dummyinst++;
	} else {
		if ((rs232c.dummyinst >= 3) && (dat == 0x40)) {
			rs232c.pos = 0;
			if (cmt_selected()) {
				rs232c.cmd = 0;
				cmt_command(0);
				(void)cmt_read();
			}
		}
		rs232c.dummyinst = 0;
	}
	switch (rs232c.pos) {
	case 0x00: // reset
		rs232c.pos++;
		break;

	case 0x01: // mode
		if (!(dat & 0x03)) {
			rs232c.mul = 10 * 16;
		} else {
			rs232c.mul = ((dat >> 1) & 6) + 10;
			if (commng_serial_attached() && !cmt_selected()) {
				rs232c.mul += 2; // Include the async start bit (units: half bits).
			}
			if (dat & 0x10) {
				rs232c.mul += 2;
			}
			switch (dat & 0xc0) {
			case 0x80:
				rs232c.mul += 3;
				break;
			case 0xc0:
				rs232c.mul += 4;
				break;
			default:
				rs232c.mul += 2;
				break;
			}
			switch (dat & 0x03) {
			case 0x01:
				rs232c.mul >>= 1;
				break;
			case 0x03:
				rs232c.mul *= 32;
				break;
			default:
				rs232c.mul *= 8;
				break;
			}
		}
		rs232c.pos++;
		break;

	case 0x02: // cmd
		if (cmt_selected() && (dat & 0x40)) {
			rs232c.pos = 1;
			rs232c.cmd = 0;
			cmt_command(0);
			(void)cmt_read(); /* discard the 8251 receive latch on reset */
			break;
		}
		if (commng_serial_attached() && !cmt_selected() && (dat & 0x40)) {
			rs232c.pos = 1;
			rs232c.cmd = 0;
			rs232c.result = 0x05;
			break;
		}
		rs232c.cmd = dat;
		cmt_command(dat);
		if (cm_rs232c) {
			cm_rs232c->msg(cm_rs232c, COMMSG_SETRSFLAG, dat & 0x22); /* RTS, DTR */
		}
		break;
	}
	(void)port;
}

static REG8 IOINPCALL rs232c_i30(UINT port) {
	(void)port;
	if (cmt_selected()) {
		return cmt_read();
	}
	if (commng_serial_attached()) {
		rs232c.result &= (BYTE)~2;
	}
	return (rs232c.data);
}

static REG8 IOINPCALL rs232c_i32(UINT port) {
	if (cmt_selected()) {
		return cmt_status(rs232c.cmd & 0x04);
	}
	if (!(rs232c_stat() & 0x20)) {
		return (rs232c.result | 0x80);
	} else {
		(void)port;
		return (rs232c.result);
	}
}

// ----

void rs232c_reset(void) {
	commng_destroy(cm_rs232c);
	cm_rs232c = NULL;
	rs232c.result = 0x05;
	rs232c.data = 0xff;
	rs232c.send = 1;
	rs232c.pos = 1; /* Hardware reset leaves the 8251 awaiting a mode instruction. */
	rs232c.dummyinst = 0;
	rs232c.mul = 10 * 16;
	rs232c.cmd = 0;
}

void rs232c_bind(void) {
	iocore_attachout(0x020, rs232c_o30);
	iocore_attachout(0x021, rs232c_o32);
	iocore_attachinp(0x020, rs232c_i30);
	iocore_attachinp(0x021, rs232c_i32);
}
