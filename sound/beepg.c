#include "compiler.h"
#include "sound.h"
#include "beep.h"
#include "memoryva.h"
#include <math.h>

extern BEEPCFG beepcfg;

static void oneshot(BEEP bp, SINT32 *pcm, UINT count) {
	SINT32 vol;
	const BPEVENT *bev;
	SINT32 clock;
	int event;
	SINT32 remain;
	SINT32 samp;

	vol = beepcfg.vol;
	bev = bp->event;
	if (bp->events) {
		bp->events--;
		clock = bev->clock;
		event = bev->enable;
		bev++;
	} else {
		clock = 0x40000000;
		event = bp->lastenable;
	}
	do {
		remain = (1 << 16);
		samp = 0;
		while (remain >= clock) {
			remain -= clock;
			if (bp->lastenable) {
				samp += clock;
			}
			bp->lastenable = event;
			if (bp->events) {
				bp->events--;
				clock = bev->clock;
				event = bev->enable;
				bev++;
			} else {
				clock = 0x40000000;
			}
		}
		clock -= remain;
		if (bp->lastenable) {
			samp += remain;
		}
		samp *= vol;
		samp >>= (16 - 10) + BEEPVOL_SHIFT;
		pcm[0] += samp;
		pcm[1] += samp;
		pcm += 2;
	} while (--count);
	bp->lastenable = event;
	bp->events = 0;
}

static void rategenerator(BEEP bp, SINT32 *pcm, UINT count) {
	SINT32 vol;
	const BPEVENT *bev;
	SINT32 samp;
	SINT32 remain;
	SINT32 clock;
	int event;
	UINT r;

	vol = beepcfg.vol;
	bev = bp->event;
	if (bp->events) {
		bp->events--;
		clock = bev->clock;
		event = bev->enable;
		bev++;
	} else {
		clock = 0x40000000;
		event = bp->lastenable;
	}
	do {
		if (clock >= (1 << 16)) {
			r = clock >> 16;
			r = min(r, count);
			clock -= r << 16;
			count -= r;
			if (bp->lastenable) {
				do {
					samp = (bp->cnt & 0x8000) ? 1 : -1;
					bp->cnt += bp->hz;
					samp += (bp->cnt & 0x8000) ? 1 : -1;
					bp->cnt += bp->hz;
					samp += (bp->cnt & 0x8000) ? 1 : -1;
					bp->cnt += bp->hz;
					samp += (bp->cnt & 0x8000) ? 1 : -1;
					bp->cnt += bp->hz;
					samp *= vol;
					samp = (samp * (1 << (10 - 2))) >> BEEPVOL_SHIFT;
					pcm[0] += samp;
					pcm[1] += samp;
					pcm += 2;
				} while (--r);
			} else {
				pcm += 2 * r;
			}
		} else {
			remain = (1 << 16);
			samp = 0;
			while (remain >= clock) {
				remain -= clock;
				if (bp->lastenable) {
					samp += clock;
				}
				bp->lastenable = event;
				bp->cnt = 0;
				if (bp->events) {
					bp->events--;
					clock = bev->clock;
					event = bev->enable;
					bev++;
				} else {
					clock = 0x40000000;
				}
			}
			clock -= remain;
			if (bp->lastenable) {
				samp += remain;
			}
			samp *= vol;
			samp >>= (16 - 10) + BEEPVOL_SHIFT;
			pcm[0] += samp;
			pcm[1] += samp;
			pcm += 2;
			count--;
		}
	} while (count);
	bp->lastenable = event;
	bp->events = 0;
}

/*
 * PC-8801 BEEP (port 40h bit 5): the speaker takes the logic AND of a
 * free-running 2.4 kHz oscillator and the BEEP bit, a 0/1 signal.  Melodies
 * played by toggling BEEP therefore keep their own pitch as the strongest
 * component.  Four sub-steps per sample, as in rategenerator.
 */
static void rategenerator88(BEEP bp, SINT32 *pcm, UINT count) {
	SINT32 vol;
	const BPEVENT *bev;
	SINT32 samp;
	SINT32 remain;
	SINT32 clock;
	int event;
	int q;

	vol = beepcfg.vol;
	bev = bp->event;
	if (bp->events) {
		bp->events--;
		clock = bev->clock;
		event = bev->enable;
		bev++;
	} else {
		clock = 0x40000000;
		event = bp->lastenable;
	}
	do {
		samp = 0;
		for (q = 0; q < 4; q++) {
			remain = (1 << 14);
			while (remain >= clock) {
				remain -= clock;
				bp->lastenable = event;
				if (bp->events) {
					bp->events--;
					clock = bev->clock;
					event = bev->enable;
					bev++;
				} else {
					clock = 0x40000000;
				}
			}
			clock -= remain;
			if ((bp->lastenable) && (bp->cnt & 0x8000)) {
				samp++;
			}
			bp->cnt += bp->hz;
		}
		samp *= 2 * vol;
		samp = (samp * (1 << (10 - 2))) >> BEEPVOL_SHIFT;
		pcm[0] += samp;
		pcm[1] += samp;
		pcm += 2;
	} while (--count);
	bp->lastenable = event;
	bp->events = 0;
}

/*
 * M181: the port sound (40h bit 7) drives the speaker with a 0/1 level that
 * software toggles at audio rates (melodies). Averaging the level over each
 * sample, as oneshot() does, folds the square wave's harmonics above the
 * Nyquist frequency back into the audible band, about -29 dB below the
 * tone, heard as a rough, out-of-tune noise. Each edge is instead a
 * band-limited step: a Blackman-windowed sinc cut at 0.40 of the sampling
 * rate, PORTSOUND_HALF samples on each side, at 1/PORTSOUND_PHASES sample
 * resolution, which leaves the folded harmonics near -75 dB. The output is
 * late by PORTSOUND_HALF samples (0.36 ms at 22050 Hz).
 */
enum {
	PORTSOUND_HALF = 8,
	PORTSOUND_TAPS = 2 * PORTSOUND_HALF,
	PORTSOUND_PHASES = 64,
	PORTSOUND_RING = 32, /* a power of two above PORTSOUND_TAPS + 1 */
	PORTSOUND_ONE = 1 << 14
};

/* Band-limited step minus the ideal step, at sample k - p / PHASES from the
 * edge, for k = 1 - HALF .. HALF, in units of PORTSOUND_ONE. */
static SINT16 portsound_table[PORTSOUND_PHASES][PORTSOUND_TAPS];
static BOOL portsound_table_ready;

static struct {
	SINT32 residual[PORTSOUND_RING];
	SINT32 step[PORTSOUND_RING];
	SINT32 level;  /* the output level reached so far */
	SINT32 target; /* the level of the last edge: 0 or the amplitude */
	UINT pos;
	UINT tail;
} portsound;

static void portsound_table_init(void) {
	enum { GRID = 512, POINTS = 2 * PORTSOUND_HALF * GRID + 1 };
	static double integral[POINTS];
	const double pi = 3.14159265358979323846;
	const double cutoff = 0.40; /* cycles per sample */
	double sum = 0.0;
	double previous = 0.0;
	int i;
	int p;
	int k;

	for (i = 0; i < POINTS; i++) {
		const double x = (double)(i - PORTSOUND_HALF * GRID) / GRID;
		const double w = (double)i / (POINTS - 1);
		const double window = 0.42 - 0.5 * cos(2.0 * pi * w) + 0.08 * cos(4.0 * pi * w);
		const double arg = 2.0 * pi * cutoff * x;
		const double h = 2.0 * cutoff * ((x == 0.0) ? 1.0 : sin(arg) / arg) * window;
		if (i > 0) {
			sum += (previous + h) * 0.5;
		}
		integral[i] = sum;
		previous = h;
	}
	for (p = 0; p < PORTSOUND_PHASES; p++) {
		for (k = 1 - PORTSOUND_HALF; k <= PORTSOUND_HALF; k++) {
			/* x = k - p / PHASES, on the integration grid */
			const int index = (k + PORTSOUND_HALF) * GRID - p * (GRID / PORTSOUND_PHASES);
			const double value = integral[index] / sum - ((k >= 1) ? 1.0 : 0.0);
			portsound_table[p][k + PORTSOUND_HALF - 1] =
			    (SINT16)floor(value * PORTSOUND_ONE + 0.5);
		}
	}
	portsound_table_ready = TRUE;
}

void beep_portsound_reset(void) {
	ZeroMemory(&portsound, sizeof(portsound));
}

/* An edge of size delta at fraction (0 .. 1 << 16) of the sample at pos. */
static void portsound_edge(UINT pos, UINT fraction, SINT32 delta) {
	UINT phase = (fraction * PORTSOUND_PHASES + (1 << 15)) >> 16;
	const SINT16 *row;
	int k;

	if (phase >= PORTSOUND_PHASES) {
		phase = 0;
		pos++;
	}
	row = portsound_table[phase];
	for (k = 0; k < PORTSOUND_TAPS; k++) {
		const UINT at = (pos + 1 - PORTSOUND_HALF + (UINT)k) & (PORTSOUND_RING - 1);
		portsound.residual[at] += (delta * row[k]) / PORTSOUND_ONE;
	}
	portsound.step[(pos + 1) & (PORTSOUND_RING - 1)] += delta;
	portsound.tail = PORTSOUND_TAPS + 1;
}

static void portsound_set_target(UINT fraction, SINT32 target) {
	if (target != portsound.target) {
		portsound_edge(portsound.pos, fraction, target - portsound.target);
		portsound.target = target;
	}
}

static void portsound_generate(BEEP bp, SINT32 *pcm, UINT count) {
	const SINT32 amplitude = (SINT32)((beepcfg.vol << 10) >> BEEPVOL_SHIFT);
	BPEVENT *bev = bp->event;
	SINT64 clock = bp->events ? bev->clock : 0;

	if (!bp->events && !bp->lastenable && !portsound.target && !portsound.tail) {
		return;
	}
	if (!portsound_table_ready) {
		portsound_table_init();
	}
	/* Reconcile a volume change or skipped playback with the logical level. */
	portsound_set_target(0, bp->lastenable ? amplitude : 0);
	for (;;) {
		UINT out;

		/* sound_sync advances lastclock by whole samples only. Schedule
		 * the fractional remainder at the next pos before beep_eventreset
		 * clears the queue, without advancing pos or draining the tail.
		 * Even phase rounding can reach only pos+1 (TAPS+1 ring slots). */
		while (bp->events && clock <= (1 << 16)) {
			bp->lastenable = bev->enable;
			portsound_set_target(clock > 0 ? (UINT)clock : 0, bev->enable ? amplitude : 0);
			bev++;
			if (--bp->events) {
				clock += bev->clock;
			}
		}
		if (!count) {
			break;
		}
		clock -= 1 << 16;
		/* every edge reaching this sample is known now */
		out = (portsound.pos + 1 - PORTSOUND_HALF) & (PORTSOUND_RING - 1);
		portsound.level += portsound.step[out];
		pcm[0] += portsound.level + portsound.residual[out];
		pcm[1] += portsound.level + portsound.residual[out];
		portsound.step[out] = 0;
		portsound.residual[out] = 0;
		portsound.pos++;
		if (portsound.tail) {
			portsound.tail--;
		}
		pcm += 2;
		count--;
	}
	/* Recording may split a single sync into several buffers. Keep more
	 * distant edges relative to the next buffer, not wrapped in the ring. */
	if (bp->events) {
		bev->clock = (SINT32)clock;
		memmove(bp->event, bev, bp->events * sizeof(*bev));
	}
}

void SOUNDCALL beep_getpcm(BEEP bp, SINT32 *pcm, UINT count) {
	if (count && !beepcfg.vol && bp == &fbeep) {
		beep_portsound_reset();
	}
	if ((count) && (beepcfg.vol)) {
		if (bp == &fbeep) {
			portsound_generate(bp, pcm, count);
		} else if (bp->mode == 0) {
			if (bp->events) {
				oneshot(bp, pcm, count);
			}
		} else if ((bp->mode == 1) && (bp == &beep) && memoryva_pc8801 && !memoryva_pc8001) {
			rategenerator88(bp, pcm, count);
		} else if (bp->mode == 1) {
			rategenerator(bp, pcm, count);
		}
	}
}
