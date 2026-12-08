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
/*
 * Cassette tape for V1/V2 mode (vaeg extension, M103j).
 *
 * [VA-TM] The VA's uPD8251 serves RS-232C only and port 30h defines only
 * bits 0 and 1, so a real VA has no cassette. [ROM] Its N-88 BASIC still
 * carries the PC-8801 cassette code: port 30h bit 3 switches the motor and
 * bits 5-4 select the 8251 channel (00 = cassette 600 baud, 01 = 1200
 * baud, 1x = RS-232C); BASIC writes by polling TXRDY and reads through the
 * receive interrupt (8214 level 0). See docs/agents/tasks/M103j_*.md.
 *
 * The motor drives the playback clock, not reads of the 8251 data port.
 * Each completed byte replaces the receive latch (even if still unread);
 * RXE gates reception, not tape motion. Motor-off freezes the next deadline.
 * A T88 plays its tags in order, including forward gaps in the tag times.
 * Port 40h bit 2 detects the 2400 Hz mark, not data, space or blank.
 * A timed data tag distributes its bytes across its recorded duration
 * (e.g. 44 ticks/byte at 1200 baud = 11 bit times). Raw data, untimed
 * data tags and space-generated zero bytes retain the 10-bit baud timing
 * (one start, eight data, one stop). Fast load divides all times by 16.
 * Saving records the transmitted bytes as a raw image.
 */

#include "compiler.h"
#include "dosio.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "memoryva.h"
#include "sound.h"
#include "cmt.h"

#include <string.h>

enum {
	CMT_MAXSIZE = 0x400000,
	/* Received bytes keep the request asserted, like the RXRDY level. */
	CMT_REQUEST_HZ = 600,
	/* T88 times are in 1/4800 s. */
	CMT_TICKS_PER_SECOND = 4800,
	/* Raw-image leader, as on most recorded tapes: 1200 Hz for 1.5 s, then
	 * 2400 Hz for 0.5 s (M106). */
	CMT_LEADER_SPACE_TICKS = 7200,
	CMT_LEADER_MARK_TICKS = 2400
};

/* A playback block, starting at the given offset in the decoded data. */
enum {
	CMT_TONE_NONE = 0,
	CMT_TONE_BLANK,
	CMT_TONE_SPACE,
	CMT_TONE_MARK,
	CMT_BLOCK_DATA
};
typedef struct {
	UINT32 at;
	UINT32 bytes;
	UINT32 ticks;
	UINT32 begin;
	UINT8 kind;
} CMTBLOCK;

static const char t88_signature[] = "PC-8801 Tape Image(T88)";

static struct {
	BYTE *tape;
	UINT32 size;
	UINT32 pos;
	BYTE *out;
	UINT32 outsize;
	UINT32 outcap;
	char outpath[MAX_PATH];
	BOOL saving;
	UINT8 control; /* 88-mode port 30h */
	UINT8 data;
	BOOL rxready;
	BOOL rxe;
	CMTBLOCK *blocks;
	UINT32 nblocks;
	UINT32 blockpos;
	BOOL has_mark;
	UINT8 leadtone;
	UINT64 leadremaining;
	UINT8 tone;
	UINT64 toneremain;
	UINT64 remaining; /* clocks until the next byte or recorded tone transition */
	UINT64 tape_ticks;
	BOOL implicit_gap;
	BOOL space_byte; /* next tone deadline completes a whole byte */
	BOOL fast_hold;  /* restart this byte's interval when the latch is read */
	SINT32 step;     /* scheduled playback clocks; 0 for an IRQ-only retry */
} cmt;

/*
 * Tape sound (the loading "pi-gaa"): each byte as one start bit, eight data
 * bits LSB first and one stop bit, a 0 as 1200 Hz and a 1 as 2400 Hz
 * (PC-8801 cassette FSK), and 2400 Hz between bytes while the motor runs.
 * Played at the real baud rate: with fast load, bytes that arrive while
 * one is still sounding are skipped, and gaps while data flows are filled
 * with data rather than carrier, so the sound keeps its pitch, rhythm and
 * 1200/2400 Hz balance. Display/sound only; it does not affect the data path.
 */
static struct {
	UINT16 frame; /* bits still to play, LSB first */
	UINT8 bits;   /* number of bits left in frame */
	BOOL pending; /* a byte waits to be played */
	UINT8 recent; /* frames to keep sounding data after the last byte */
	UINT8 next;
	UINT32 bitpos; /* 16.16 position within the current bit */
	UINT32 phase;  /* 16.16 tone phase */
	SINT32 level;  /* amplitude */
} cmtsnd;

void cmt_setvol(UINT vol) {
	if (vol > 128) {
		vol = 128;
	}
	cmtsnd.level = np2cfg.CMTSND ? (SINT32)vol * 32 : 0;
}

static void cmtsnd_push(REG8 dat) {
	cmtsnd.next = (UINT8)dat;
	cmtsnd.pending = TRUE;
	cmtsnd.recent = 8;
}

static BOOL cmtsnd_carrier(void) {
	return (cmt_selected() && (cmt.control & 0x08) &&
	        ((cmt.pos < cmt.size) || cmt.rxready || cmt.saving))
	           ? TRUE
	           : FALSE;
}

void cmt_getpcm(void *hdl, SINT32 *pcm, UINT count) {
	const UINT baud = (cmt.control & 0x10) ? 1200 : 600;
	UINT32 bitstep;
	UINT32 rate;

	(void)hdl;
	rate = soundcfg.rate;
	if ((rate == 0) || (cmtsnd.level == 0)) {
		cmtsnd.pending = FALSE;
		return;
	}
	if (!cmt_selected() || !(cmt.control & 0x08)) {
		cmtsnd.bits = 0;
		cmtsnd.pending = FALSE;
		return;
	}
	bitstep = (UINT32)(((UINT64)baud << 16) / rate);
	while (count--) {
		int bit;
		UINT32 freq;
		SINT32 samp;

		const UINT8 tone = cmt.leadtone != CMT_TONE_NONE ? cmt.leadtone : cmt.tone;

		if (!cmt.saving && tone != CMT_TONE_NONE) {
			/* A block without data: 1200 Hz, 2400 Hz, or silence. */
			cmtsnd.bits = 0;
			if (tone != CMT_TONE_BLANK) {
				freq = (tone == CMT_TONE_MARK) ? 2400 : 1200;
				cmtsnd.phase += (UINT32)(((UINT64)freq << 16) / rate);
				samp = (cmtsnd.phase & 0x8000) ? cmtsnd.level : -cmtsnd.level;
				pcm[0] += samp;
				pcm[1] += samp;
			}
			pcm += 2;
			continue;
		}
		if (cmtsnd.bits == 0) {
			if (cmtsnd.pending) {
				cmtsnd.frame = (UINT16)(0x200 | ((UINT16)cmtsnd.next << 1));
				cmtsnd.bits = 10;
				cmtsnd.pending = FALSE;
			} else if (np2cfg.cmt_fast && cmtsnd.recent) {
				/* Fast load: between sampled bytes keep sounding data (the
				 * tape at its current position) rather than the carrier,
				 * whose 2400 Hz would otherwise dominate. */
				const UINT8 dat = (cmt.pos < cmt.size) ? cmt.tape[cmt.pos] : cmtsnd.next;

				cmtsnd.recent--;
				cmtsnd.frame = (UINT16)(0x200 | ((UINT16)dat << 1));
				cmtsnd.bits = 10;
			} else if (cmtsnd_carrier()) {
				cmtsnd.frame = 1;
				cmtsnd.bits = 1;
			} else {
				pcm += 2;
				continue;
			}
			cmtsnd.bitpos = 0;
		}
		bit = cmtsnd.frame & 1;
		freq = bit ? 2400 : 1200;
		cmtsnd.phase += (UINT32)(((UINT64)freq << 16) / rate);
		samp = (cmtsnd.phase & 0x8000) ? cmtsnd.level : -cmtsnd.level;
		pcm[0] += samp;
		pcm[1] += samp;
		pcm += 2;
		cmtsnd.bitpos += bitstep;
		if (cmtsnd.bitpos >= 0x10000) {
			cmtsnd.bitpos -= 0x10000;
			cmtsnd.frame >>= 1;
			cmtsnd.bits--;
		}
	}
}

void cmt_initialize(void) {
	ZeroMemory(&cmt, sizeof(cmt));
	ZeroMemory(&cmtsnd, sizeof(cmtsnd));
	cmt_setvol(np2cfg.cmt_vol);
}

void cmt_deinitialize(void) {
	cmt_save_end();
	cmt_eject();
	if (cmt.out != NULL) {
		_MFREE(cmt.out);
	}
	ZeroMemory(&cmt, sizeof(cmt));
}

static void cmt_pause(void);

void cmt_reset(void) {
	cmtsnd.bits = 0;
	cmtsnd.pending = FALSE;
	cmt_pause();
	cmt.control = 0;
	cmt.rxready = FALSE;
	cmt.rxe = FALSE;
	cmt.fast_hold = FALSE;
}

BOOL cmt_selected(void) {
	return (memoryva_88_mode && !(cmt.control & 0x20)) ? TRUE : FALSE;
}

static BOOL cmt_powered(void) {
	return cmt_selected() && (cmt.control & 0x08) && !cmt.saving;
}

/* CPU clocks per tape byte: start, 8 data and stop bits; faster when the
 * cassette fast-load option is on. */
static SINT32 cmt_byteclock(void) {
	UINT baud = (cmt.control & 0x10) ? 1200 : 600;
	SINT32 clock = (SINT32)(pccore.realclock / (baud / 10));

	if (np2cfg.cmt_fast) {
		clock /= 16;
	}
	return (clock > 0) ? clock : 1;
}

static UINT64 cmt_tickclocks(UINT32 ticks) {
	const UINT scale = np2cfg.cmt_fast ? 16 : 1;

	return (UINT64)pccore.realclock * ticks / (CMT_TICKS_PER_SECOND * scale);
}

/* Keep fractional byte clocks within a timed tag, so its last byte lands
 * at the tag's end rather than accumulating one rounding error per byte. */
static UINT64 cmt_dataclocks(const CMTBLOCK *block) {
	if (block != NULL && block->ticks != 0) {
		const UINT64 total = cmt_tickclocks(block->ticks);
		const UINT32 i = cmt.pos - block->at;
		const UINT32 fraction = (UINT32)(total % block->bytes);

		/* A tag too short to schedule even one clock per byte is unusable. */
		if (total >= block->bytes) {
			return total / block->bytes + (i + 1) * fraction / block->bytes -
			       i * fraction / block->bytes;
		}
	}
	return cmt_byteclock();
}

static const CMTBLOCK *cmt_block(void) {
	return (cmt.blockpos < cmt.nblocks) ? &cmt.blocks[cmt.blockpos] : NULL;
}

static void cmt_leader_tone(UINT8 tone) {
	const UINT ticks = tone == CMT_TONE_SPACE ? CMT_LEADER_SPACE_TICKS : CMT_LEADER_MARK_TICKS;

	cmt.leadtone = tone;
	cmt.leadremaining = cmt_tickclocks(ticks);
	if (cmt.leadremaining == 0) {
		cmt.leadremaining = 1;
	}
}

static void cmt_start_leader(void) {
	if (!cmt.has_mark && (cmt.pos < cmt.size || cmt.blockpos < cmt.nblocks)) {
		/* Pause the recorded timeline during the synthetic leader. */
		cmt_leader_tone(np2cfg.cmt_fast ? CMT_TONE_MARK : CMT_TONE_SPACE);
	}
}

static void cmt_next_step(void) {
	const CMTBLOCK *block = cmt_block();

	/* Evaluate absolute starts at playback: untimed bytes consume 10 bit
	 * times at the baud selected when each byte is scheduled. */
	if (block != NULL && cmt.tone == CMT_TONE_NONE && block->begin > cmt.tape_ticks) {
		cmt.tone = CMT_TONE_BLANK;
		cmt.toneremain = cmt_tickclocks((UINT32)(block->begin - cmt.tape_ticks));
		cmt.tape_ticks = block->begin;
		cmt.implicit_gap = TRUE;
	}
	if (cmt.tone == CMT_TONE_NONE && (block == NULL || block->kind == CMT_BLOCK_DATA)) {
		cmt.remaining = (cmt.pos < cmt.size) ? cmt_dataclocks(block) : 0;
		if (block != NULL && block->ticks == 0) {
			cmt.tape_ticks += (cmt.control & 0x10) ? 40 : 80;
		}
		return;
	}
	if (cmt.tone == CMT_TONE_NONE) {
		cmt.tone = block->kind;
		cmt.toneremain = cmt_tickclocks(block->ticks);
	}
	if (cmt.toneremain == 0) {
		cmt.toneremain = 1;
	}
	/* M106: recorded space supplies the zero byte BASIC reads past its program. */
	const UINT byteclock = (UINT)cmt_byteclock();

	cmt.space_byte = cmt.tone == CMT_TONE_SPACE && cmt.toneremain >= byteclock;
	cmt.remaining = cmt.space_byte ? byteclock : cmt.toneremain;
}

static void cmt_elapse(UINT clocks) {
	if (cmt.leadtone != CMT_TONE_NONE) {
		cmt.leadremaining -= clocks;
	} else {
		cmt.remaining -= clocks;
		if (cmt.tone != CMT_TONE_NONE) {
			cmt.toneremain -= clocks;
		}
	}
}

/* Save elapsed clocks from the pending chunk before rescheduling. Leave
 * byte/tone completion to the event callback. */
static void cmt_pause(void) {
	if (nevent_iswork(NEVENT_CMT)) {
		if (cmt.step != 0) {
			const SINT32 remain = nevent_getremain(NEVENT_CMT);

			if (remain < cmt.step) {
				cmt_elapse((UINT)(cmt.step - ((remain > 0) ? remain : 1)));
			}
		}
		nevent_reset(NEVENT_CMT);
	}
}

static void cmt_schedule(BOOL absolute) {
	const SINT32 retry = (SINT32)(pccore.realclock / CMT_REQUEST_HZ);
	const BOOL irq = cmt_powered() && cmt.rxready && cmt.rxe;
	SINT32 delay;

	if (!cmt_powered()) {
		cmt_pause();
		return;
	}
	if (nevent_iswork(NEVENT_CMT)) {
		return;
	}
	if (cmt.leadtone == CMT_TONE_NONE && cmt.remaining == 0) {
		cmt_next_step();
	}
	const UINT64 remaining = cmt.leadtone != CMT_TONE_NONE ? cmt.leadremaining :
	                         cmt.fast_hold ? 0 : cmt.remaining;

	cmt.step = remaining > NEVENT_MAXCLOCK ? NEVENT_MAXCLOCK : (SINT32)remaining;
	/* Retry during gaps, a fast hold and at EOF without moving the tape deadline. */
	if (irq && cmt.step > retry) {
		cmt.step = retry;
	}
	delay = (cmt.step == 0 && irq) ? retry : cmt.step;
	if (delay != 0) {
		nevent_set(NEVENT_CMT, delay, cmt_event, absolute);
	}
}

static BOOL cmt_fast_latch_full(void) {
	return np2cfg.cmt_fast && cmt.rxready;
}

static void cmt_receive(BYTE data) {
	if (cmt_powered() && cmt.rxe) {
		cmt.data = data;
		cmt.rxready = TRUE;
	}
}

void cmt_event(NEVENTITEM item) {
	(void)item;
	if (!cmt_powered()) {
		return;
	}
	if (cmt.step != 0) {
		cmt_elapse((UINT)cmt.step);
		if (cmt.leadtone != CMT_TONE_NONE) {
			if (cmt.leadremaining == 0) {
				if (cmt.leadtone == CMT_TONE_SPACE) {
					cmt_leader_tone(CMT_TONE_MARK);
				} else {
					cmt.leadtone = CMT_TONE_NONE;
				}
			}
		} else if (cmt.remaining == 0) {
			if (cmt.tone != CMT_TONE_NONE) {
				/* Space still runs on time; its filler cannot displace unread data. */
				if (cmt.space_byte && !cmt_fast_latch_full()) {
					cmt_receive(0x00);
				}
				if (cmt.toneremain == 0) {
					cmt.tone = CMT_TONE_NONE;
					if (cmt.implicit_gap) {
						cmt.implicit_gap = FALSE;
					} else {
						cmt.tape_ticks += cmt_block()->ticks;
						cmt.blockpos++;
					}
				}
			} else {
				const CMTBLOCK *block = cmt_block();

				/* Fast load is not real time: a guest paced for the real baud
				 * must not lose data to the compressed byte intervals. */
				if (cmt.rxe && cmt_fast_latch_full()) {
					cmt.fast_hold = TRUE;
					cmt.remaining = cmt_dataclocks(block);
				} else {
					const BYTE data = cmt.tape[cmt.pos++];

					cmt_receive(data);
					cmtsnd_push(data);
					if (block != NULL && cmt.pos == block->at + block->bytes) {
						cmt.tape_ticks += block->ticks;
						cmt.blockpos++;
					}
				}
			}
		}
	}
	if (cmt_powered() && cmt.rxready && cmt.rxe) {
		pic8214_request(PIC8214_RXRDY);
	}
	/* Relative to the due clock, even when CPU execution ran past it. */
	cmt_schedule(NEVENT_RELATIVE);
}

/* [ROM] BASIC waits for port 40h bit 2 before reading (7EDFh).
 * Only a mark tag or the mark part of a synthetic leader asserts it. */
BOOL cmt_carrier(void) {
	return cmt_powered() && (cmt.leadtone == CMT_TONE_MARK || cmt.tone == CMT_TONE_MARK);
}

void cmt_mode_changed(void) {
	cmt_schedule(NEVENT_ABSOLUTE);
}

void cmt_port30(REG8 dat) {
	const BOOL powered = cmt_powered();

	cmt_pause();
	cmt.control = (UINT8)(dat & 0x3c);
	if (!powered && cmt_powered()) {
		cmt_start_leader();
	}
	cmt_schedule(NEVENT_ABSOLUTE);
}

void cmt_command(REG8 cmd) {
	const BOOL was_enabled = cmt.rxe;

	cmt.rxe = (cmd & 0x04) ? TRUE : FALSE;
	if (cmt_powered() && cmt.rxe && cmt.rxready) {
		pic8214_request(PIC8214_RXRDY);
		if (!was_enabled) {
			cmt_pause(); /* shorten the retry, not the byte/tone deadline */
		}
	}
	cmt_schedule(NEVENT_ABSOLUTE);
}

/* 8251 status: DSR, TXE and TXRDY always set; RXRDY while a byte waits. */
REG8 cmt_status(REG8 rxe) {
	(void)rxe;
	return (REG8)(0x85 | (cmt.rxready ? 0x02 : 0));
}

REG8 cmt_read(void) {
	cmt.rxready = FALSE;
	if (cmt.step == 0) { /* cancel an IRQ-only retry */
		nevent_reset(NEVENT_CMT);
	}
	if (cmt.fast_hold) {
		cmt.fast_hold = FALSE;
		cmt_schedule(NEVENT_ABSOLUTE);
	}
	return cmt.data;
}

void cmt_write(REG8 dat) {
	BYTE *grown;

	if (!cmt.saving || !(cmt.control & 0x08)) {
		return;
	}
	if (cmt.outsize >= cmt.outcap) {
		if (cmt.outcap >= CMT_MAXSIZE) {
			return;
		}
		grown = (BYTE *)_MALLOC(cmt.outcap ? cmt.outcap * 2 : 0x4000, "cmt-save");
		if (grown == NULL) {
			return;
		}
		if (cmt.out != NULL) {
			CopyMemory(grown, cmt.out, cmt.outsize);
			_MFREE(cmt.out);
		}
		cmt.out = grown;
		cmt.outcap = cmt.outcap ? cmt.outcap * 2 : 0x4000;
	}
	cmt.out[cmt.outsize++] = (BYTE)dat;
	cmtsnd_push(dat);
}

/* Count (or decode) the playable tags, retaining their absolute starts. */
static UINT32 cmt_t88_blocks(const BYTE *src, UINT size, CMTBLOCK *blocks, BYTE *data,
                             UINT32 *bytes, BOOL *has_mark) {
	UINT32 p = sizeof(t88_signature);
	UINT32 n = 0;
	UINT32 at = 0;

	while (size - p >= 4) {
		const UINT type = LOADINTELWORD(src + p);
		const UINT len = LOADINTELWORD(src + p + 2);

		p += 4;
		if ((type == 0x0000) || (len > size - p)) {
			break;
		}
		if ((type >= 0x0100) && (type <= 0x0103) && (len >= 8)) {
			const UINT32 begin = LOADINTELDWORD(src + p);
			const UINT32 ticks = LOADINTELDWORD(src + p + 4);
			const BOOL isdata = (type == 0x0101);
			UINT count = (isdata && len >= 12) ? LOADINTELWORD(src + p + 8) : 0;

			if (count != 0 && count > len - 12) {
				count = len - 12;
			}
			if (isdata ? (count != 0) : (ticks != 0)) {
				if (type == 0x0103) {
					*has_mark = TRUE;
				}
				if (blocks != NULL) {
					const UINT8 kind = isdata           ? CMT_BLOCK_DATA
					                   : (type == 0x0100) ? CMT_TONE_BLANK
					                   : (type == 0x0102) ? CMT_TONE_SPACE
					                                      : CMT_TONE_MARK;

					blocks[n] = (CMTBLOCK){at, count, ticks, begin, kind};
					if (count != 0) {
						CopyMemory(data + at, src + p + 12, count);
					}
				}
				n++;
				at += count;
			}
		}
		p += len;
	}
	*bytes = at;
	return n;
}

static void cmt_playback_reset(void) {
	cmt.pos = 0;
	cmt.blockpos = 0;
	cmt.leadtone = CMT_TONE_NONE;
	cmt.leadremaining = 0;
	cmt.rxready = FALSE;
	cmt.tone = CMT_TONE_NONE;
	cmt.remaining = 0;
	cmt.tape_ticks = 0;
	cmt.implicit_gap = FALSE;
	cmt.fast_hold = FALSE;
	cmt.step = 0;
	nevent_reset(NEVENT_CMT);
	if (cmt_powered()) {
		cmt_start_leader();
	}
	cmt_schedule(NEVENT_ABSOLUTE);
}

BOOL cmt_open_memory(const BYTE *data, UINT size) {
	BOOL t88;
	BOOL has_mark = FALSE;
	UINT32 bytes = size;
	UINT32 nblocks = 0;
	BYTE *tape;
	CMTBLOCK *blocks = NULL;

	t88 = (size >= sizeof(t88_signature)) &&
	      (memcmp(data, t88_signature, sizeof(t88_signature)) == 0);
	if (t88) {
		nblocks = cmt_t88_blocks(data, size, NULL, NULL, &bytes, &has_mark);
	}
	if ((bytes == 0) || (bytes > CMT_MAXSIZE)) {
		return FAILURE;
	}
	tape = (BYTE *)_MALLOC(bytes, "cmt-tape");
	if (tape == NULL) {
		return FAILURE;
	}
	if (t88) {
		blocks = (CMTBLOCK *)_MALLOC(nblocks * sizeof(CMTBLOCK), "cmt-blocks");
		if (blocks == NULL) {
			_MFREE(tape);
			return FAILURE;
		}
		cmt_t88_blocks(data, size, blocks, tape, &bytes, &has_mark);
	} else {
		CopyMemory(tape, data, bytes);
	}
	cmt_eject();
	cmt.tape = tape;
	cmt.size = bytes;
	cmt.blocks = blocks;
	cmt.nblocks = nblocks;
	cmt.has_mark = has_mark;
	cmt_playback_reset();
	return SUCCESS;
}

BOOL cmt_open(const char *path) {
	FILEH fh;
	UINT size;
	BYTE *buf;
	BOOL ret;

	fh = file_open_rb(path);
	if (fh == FILEH_INVALID) {
		return FAILURE;
	}
	size = file_getsize(fh);
	if ((size == 0) || (size > CMT_MAXSIZE)) {
		file_close(fh);
		return FAILURE;
	}
	buf = (BYTE *)_MALLOC(size, "cmt-file");
	if (buf == NULL) {
		file_close(fh);
		return FAILURE;
	}
	ret = (file_read(fh, buf, size) == size) ? cmt_open_memory(buf, size) : FAILURE;
	_MFREE(buf);
	file_close(fh);
	return ret;
}

void cmt_eject(void) {
	if (cmt.tape != NULL) {
		_MFREE(cmt.tape);
	}
	if (cmt.blocks != NULL) {
		_MFREE(cmt.blocks);
	}
	cmt.tape = NULL;
	cmt.size = 0;
	cmt.blocks = NULL;
	cmt.nblocks = 0;
	cmt.has_mark = FALSE;
	cmt_playback_reset();
}

void cmt_rewind(void) {
	cmt_playback_reset();
}

BOOL cmt_inserted(void) {
	return (cmt.tape != NULL) ? TRUE : FALSE;
}

UINT32 cmt_position(void) {
	return cmt.pos;
}

UINT32 cmt_length(void) {
	return cmt.size;
}

BOOL cmt_save_begin(const char *path) {
	cmt_save_end();
	if ((path == NULL) || (path[0] == '\0')) {
		return FAILURE;
	}
	milstr_ncpy(cmt.outpath, path, sizeof(cmt.outpath));
	cmt.outsize = 0;
	cmt_pause();
	cmt.saving = TRUE;
	cmt_schedule(NEVENT_ABSOLUTE);
	return SUCCESS;
}

BOOL cmt_save_end(void) {
	FILEH fh;
	BOOL ret = SUCCESS;

	if (!cmt.saving) {
		return SUCCESS;
	}
	cmt.saving = FALSE;
	cmt_schedule(NEVENT_ABSOLUTE);
	if (cmt.outpath[0] != '\0') {
		fh = file_create(cmt.outpath);
		if (fh == FILEH_INVALID) {
			ret = FAILURE;
		} else {
			if (file_write(fh, cmt.out, cmt.outsize) != cmt.outsize) {
				ret = FAILURE;
			}
			file_close(fh);
		}
	}
	return ret;
}

void cmt_save_discard(void) {
	cmt.saving = FALSE;
	cmt.outpath[0] = '\0';
	cmt.outsize = 0;
	cmt_schedule(NEVENT_ABSOLUTE);
}

BOOL cmt_saving(void) {
	return cmt.saving;
}

UINT32 cmt_saved_bytes(void) {
	return cmt.outsize;
}

const BYTE *cmt_saved_data(void) {
	return cmt.out;
}
