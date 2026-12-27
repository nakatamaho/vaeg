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
 * M207: DIP switch tables (docs/modernization/pc8801-dip-switches.md and
 * the PC-88VA technical manual, chapter 5) and the guest-visible bits.
 * PC-8801 IN 30h bits 0-5 are SW1-1 to SW1-6 and IN 31h bits 0-5 SW2-1 to
 * SW2-6, 0 when ON (PC-Techknow8801). From the mkIISR on, bit 0 of IN 30h
 * is the N/N88 slide switch and SW1-1 to SW1-5 are bits 1-5; the factory
 * positions give 30h D3h and 31h F9h, as the M203 hardware read. The
 * PC-88VA table follows the PC-88VA OPERATION GUIDE.
 */
#include "compiler.h"
#include "dipsw.h"
#include "machine/pccore.h"

#include <string.h>

#define ON DIPSW_FACTORY_ON
#define OFF DIPSW_FACTORY_OFF
#define UNK DIPSW_FACTORY_UNKNOWN
#define LIVE DIPSW_LIVE
#define MON DIPSW_MONITOR
#define MODE DIPSW_MODE
#define UNSUP DIPSW_UNSUPPORTED
#define RSV DIPSW_RESERVED

static const DIPSW_ITEM pc8001mk2[] = {
    {0, 1, RSV, OFF, -1, "未使用", NULL, NULL, NULL},
    {0, 2, UNSUP, OFF, -1, "メモリウェイト", "1 ウェイト", "通常", NULL},
    {0, 3, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL, NULL},
    {0, 4, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL, NULL},
    {0, 5, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL, NULL},
    {0, 6, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL, NULL},
    {0, 7, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL, NULL},
    {0, 8, MODE, OFF, -1, "ROM 選択", "N-BASIC", "N80-BASIC", NULL},
};

static const DIPSW_ITEM pc8001mk2sr[] = {
    {0, 1, MODE, ON, -1, "起動時の BASIC (1)", "N80SR-BASIC", "N/N80-BASIC", NULL},
    {0, 2, MODE, OFF, -1, "起動時の BASIC (2)", "N-BASIC", "N80-BASIC", NULL},
    {0, 3, UNSUP, OFF, -1, "メモリウェイト", "0000H-7FFFH で 1 ウェイト", "通常", NULL},
    {0, 4, UNSUP, OFF, -1, "拡張スロットのバス信号", "mkII バス 1 互換", "mkII バス 2 互換", NULL},
    {0, 5, UNSUP, OFF, -1, "スピードモード", "標準", "高速", NULL},
    {0, 6, RSV, OFF, -1, "使わない", NULL, NULL, NULL},
};

#define SW2_SERIAL(f6)                                                                             \
	{2, 1, LIVE, OFF, 0, "パリティチェック", "あり", "なし", NULL},                                \
	    {2, 2, LIVE, ON, 1, "パリティ", "偶数", "奇数", NULL},                                     \
	    {2, 3, LIVE, ON, 2, "データビット長", "8", "7", NULL},                                     \
	    {2, 4, LIVE, OFF, 3, "ストップビット長", "2", "1", NULL},                                  \
	    {2, 5, LIVE, OFF, 4, "X パラメータ", "有効", "無効", NULL}, {                              \
		2, 6, LIVE, f6, 5, "通信方式", "半二重", "全二重", NULL                                    \
	}

#define SW1_8801(f6, note6)                                                                        \
	{1, 1, LIVE, OFF, 0, "BASIC モード", "N-BASIC", "N88-BASIC", NULL},                            \
	    {1, 2, LIVE, OFF, 1, "ターミナルモード", "ターミナル", "BASIC", NULL},                     \
	    {1, 3, LIVE, ON, 2, "起動時の桁数", "80", "40", NULL},                                     \
	    {1, 4, LIVE, ON, 3, "起動時の行数", "25", "20", NULL},                                     \
	    {1, 5, LIVE, OFF, 4, "S パラメータ", "有効", "無効", NULL}, {                              \
		1, 6, LIVE, f6, 5, "DEL コード受信時", "処理する", "無視する", note6                       \
	}

static const DIPSW_ITEM pc8801[] = {
    SW1_8801(OFF, "PC-Techknow8801 による（IN 30h ビット 5）。je1vuj の一覧では未使用"),
    SW2_SERIAL(ON)};

static const DIPSW_ITEM pc8801mk2[] = {
    SW1_8801(ON, NULL),
    {1, 7, LIVE, OFF, -1, "メモリウェイト", "あり", "通常", NULL},
    {1, 8, UNSUP, OFF, -1, "バーコードリーダー / CMD SING", "バーコードリーダー", "CMD SING", NULL},
    SW2_SERIAL(OFF),
    {2, 7, UNSUP, ON, -1, "内蔵 FDD", "あり", "なし", NULL},
    {2, 8, RSV, OFF, -1, "未使用", NULL, NULL, NULL},
};

#define SW1_SR                                                                                     \
	{1, 1, LIVE, OFF, 1, "ターミナルモード", "ターミナル", "BASIC", NULL},                         \
	    {1, 2, LIVE, ON, 2, "起動時の桁数", "80", "40", NULL},                                     \
	    {1, 3, LIVE, ON, 3, "起動時の行数", "25", "20", NULL},                                     \
	    {1, 4, LIVE, OFF, 4, "S パラメータ", "有効", "無効", NULL},                                \
	    {1, 5, LIVE, ON, 5, "DEL コード受信時", "処理する", "無視する", NULL},                     \
	    {1, 6, UNSUP, OFF, -1, "メモリウェイト", "あり", "通常", NULL},                            \
	    {1, 7, UNSUP, OFF, -1, "CMD SING", "禁止", "使える", NULL}, {                              \
		1, 8, MON, ON, -1, "ディスプレイ解像度", "24kHz", "15kHz", NULL                            \
	}

#define SW2_SR                                                                                     \
	SW2_SERIAL(OFF), {2, 7, UNSUP, ON, -1, "内蔵 FDD のブート", "する", "しない", NULL}, {         \
		2, 8, UNSUP, OFF, -1, "内蔵 FDD の使用禁止", "禁止", "使える", NULL                        \
	}

static const DIPSW_ITEM pc8801sr[] = {SW1_SR, SW2_SR};

static const DIPSW_ITEM pc8801fr[] = {
    SW1_SR,
    {1, 9, UNSUP, OFF, -1, "拡張スロットのバス信号", "SR バス 1、2 互換", "SR バス 3 互換", NULL},
    {1, 10, RSV, OFF, -1, "未使用", NULL, NULL, NULL},
    SW2_SR,
};

/* PC-88VA OPERATION GUIDE: factory = 「通常は」 (*1 ON, *2 OFF) and the
 * reserved switches as the guide asks them to be left (*3 ON, *4 OFF). */
static const DIPSW_ITEM pc88va[] = {
    {0, 1, MON, ON, -1, "ディスプレイの種類", "専用高解像度ディスプレイ（24.8kHz）",
     "標準ディスプレイ（15.7kHz）", NULL},
    {0, 2, RSV, OFF, -1, "未定義", NULL, NULL, "OFF にしておく"},
    {0, 3, RSV, ON, -1, "未定義", NULL, NULL, "ON にしておく"},
    {0, 4, RSV, ON, -1, "未定義", NULL, NULL, "ON にしておく"},
    {0, 5, RSV, OFF, -1, "未定義", NULL, NULL, "OFF にしておく"},
    {0, 6, UNSUP, OFF, -1, "RS-232C の伝送速度のタイマ", "モデムからのタイミング",
     "本体の内蔵タイマ", NULL},
    {0, 7, UNSUP, ON, -1, "内蔵 5.25 インチ FDD から BOOT", "BOOT する", "BOOT しない", NULL},
    {0, 8, UNSUP, ON, -1, "CRT CLOCK", "外部に供給しない", "外部に供給する", NULL},
};

static const char *const baud8[] = {"75", "150", "300", "600", "1200", "2400", "4800", "9600"};
static const char *const baud9[] = {"75",   "150",  "300",  "600",  "1200",
                                    "2400", "4800", "9600", "19200"};
static const char *const crt_sh[] = {"S（200 ドット、15kHz）", "H（400 ドット、24kHz）"};
static const char *const clock_ie[] = {"I（内部クロック）", "E（外部クロック）"};
static const char *const mono_out5[] = {"M（テキスト＋グラフィック 1〜3）", "T（テキスト）",
                                        "0（グラフィック 1）", "1（グラフィック 2）",
                                        "2（グラフィック 3）"};
static const char *const mono_out2[] = {"M（テキスト＋グラフィック）", "T（テキスト）"};
static const char *const crt_clock[] = {"1（通常）", "2（外部クロック）"};

#define JUMPER(name, kind, factory, options, note)                                                 \
	{name, kind, factory, (UINT8)(sizeof(options) / sizeof(options[0])), options, note}

static const DIPSW_JUMPER j_pc8001mk2[] = {
    JUMPER("RS-232C ボーレート", UNSUP, DIPSW_JUMPER_UNKNOWN, baud8,
           "ボーレートファクタ 16 のとき。64 では 3〜8 が 75〜2400bps"),
};
static const DIPSW_JUMPER j_pc8001mk2sr[] = {
    JUMPER("RS-232C ボーレート", UNSUP, DIPSW_JUMPER_UNKNOWN, baud8, NULL),
};
static const DIPSW_JUMPER j_pc8801[] = {
    JUMPER("RS-232C ボーレート", UNSUP, 7, baud8, NULL),
    JUMPER("RS-232C クロック", UNSUP, 0, clock_ie, NULL),
    JUMPER("グラフィックの縦の最大ドット数", MON, 0, crt_sh, NULL),
    JUMPER("白黒モニタへの出力", UNSUP, 0, mono_out5, NULL),
};
static const DIPSW_JUMPER j_pc8801mk2[] = {
    JUMPER("RS-232C ボーレート", UNSUP, 7, baud8, NULL),
    JUMPER("CRT", MON, 0, crt_sh, NULL),
    JUMPER("白黒モニタへの出力", UNSUP, 0, mono_out2, NULL),
};
static const DIPSW_JUMPER j_pc8801sr[] = {
    JUMPER("RS-232C ボーレート", UNSUP, 7, baud9, NULL),
    JUMPER("CRT CLOCK", UNSUP, 0, crt_clock, NULL),
    JUMPER("B/W", UNSUP, 0, mono_out2, NULL),
};
static const DIPSW_JUMPER j_pc8801fr[] = {
    JUMPER("RS-232C ボーレート", UNSUP, 7, baud9, NULL),
    JUMPER("CRT CLOCK", UNSUP, 0, crt_clock, NULL),
};

#define MODEL(name, items, jumpers)                                                                \
	{name, items, (UINT)(sizeof(items) / sizeof(items[0])), jumpers,                               \
	 (UINT)(sizeof(jumpers) / sizeof(jumpers[0]))}
#define MODEL_NJ(name, items) {name, items, (UINT)(sizeof(items) / sizeof(items[0])), NULL, 0}

/* The order is the np2cfg.model_dipsw[] slot; append only. */
static const DIPSW_MODEL models[] = {
    MODEL("PC-8001mkII", pc8001mk2, j_pc8001mk2),
    MODEL("PC-8001mkIISR", pc8001mk2sr, j_pc8001mk2sr),
    MODEL("PC-8801", pc8801, j_pc8801),
    MODEL("PC-8801mkII", pc8801mk2, j_pc8801mk2),
    MODEL("PC-8801mkIISR", pc8801sr, j_pc8801sr),
    MODEL("PC-8801mkIITR", pc8801sr, j_pc8801sr),
    MODEL("PC-8801mkIIFR", pc8801fr, j_pc8801fr),
    MODEL("PC-8801mkIIMR", pc8801fr, j_pc8801fr),
    MODEL_NJ("PC-88VA", pc88va),
};

UINT dipsw_model_count(void) {
	return (UINT)(sizeof(models) / sizeof(models[0]));
}

const DIPSW_MODEL *dipsw_model_at(UINT index) {
	return (index < dipsw_model_count()) ? &models[index] : NULL;
}

const DIPSW_MODEL *dipsw_model(const char *machine) {
	UINT i;

	if (machine == NULL) {
		return NULL;
	}
	for (i = 0; i < dipsw_model_count(); i++) {
		if (strcmp(models[i].machine, machine) == 0) {
			return &models[i];
		}
	}
	return NULL;
}

static UINT slot(const DIPSW_MODEL *model) {
	return (UINT)(model - models);
}

UINT32 dipsw_item_mask(const DIPSW_ITEM *item) {
	return (UINT32)1 << ((item->bank == 2 ? 16 : 0) + item->number - 1);
}

UINT32 dipsw_factory(const DIPSW_MODEL *model) {
	UINT32 bits = 0;
	UINT i;

	for (i = 0; i < model->count; i++) {
		if (model->items[i].factory == DIPSW_FACTORY_ON) {
			bits |= dipsw_item_mask(&model->items[i]);
		}
	}
	return bits;
}

UINT32 dipsw_stored(const DIPSW_MODEL *model) {
	return model && slot(model) < VAEG_DIPSW_SLOTS ? np2cfg.model_dipsw[slot(model)] : 0;
}

UINT32 dipsw_get(const DIPSW_MODEL *model) {
	UINT32 bits = dipsw_stored(model);
	UINT i;

	if (model == NULL || slot(model) >= VAEG_DIPSW_SLOTS) {
		return 0;
	}
	if (bits == DIPSW_UNSET) {
		bits = dipsw_factory(model);
	}
	for (i = 0; i < model->count; i++) {
		if (model->items[i].kind == DIPSW_MONITOR) {
			if (np2cfg.monitor_15khz) {
				bits &= ~dipsw_item_mask(&model->items[i]);
			} else {
				bits |= dipsw_item_mask(&model->items[i]);
			}
		}
	}
	return bits;
}

void dipsw_set(const DIPSW_MODEL *model, UINT32 bits) {
	if (model != NULL && slot(model) < VAEG_DIPSW_SLOTS) {
		np2cfg.model_dipsw[slot(model)] = bits;
	}
}

UINT dipsw_jumper_get(const DIPSW_MODEL *model, UINT jumper) {
	const DIPSW_JUMPER *j;
	UINT position;

	if (model == NULL || jumper >= model->jumper_count || jumper >= 8 ||
	    slot(model) >= VAEG_DIPSW_SLOTS) {
		return DIPSW_JUMPER_UNKNOWN;
	}
	j = &model->jumpers[jumper];
	if (j->kind == DIPSW_MONITOR) {
		return np2cfg.monitor_15khz ? 0 : 1; /* options: 15 kHz, 24 kHz */
	}
	position = (np2cfg.model_jumper[slot(model)] >> (jumper * 4)) & 0x0f;
	if (position == 0x0f || position >= j->count) {
		return j->factory;
	}
	return position;
}

void dipsw_jumper_set(const DIPSW_MODEL *model, UINT jumper, UINT position) {
	UINT32 *stored;

	if (model == NULL || jumper >= model->jumper_count || jumper >= 8 ||
	    slot(model) >= VAEG_DIPSW_SLOTS || position >= model->jumpers[jumper].count) {
		return;
	}
	stored = &np2cfg.model_jumper[slot(model)];
	*stored = (*stored & ~((UINT32)0x0f << (jumper * 4))) | ((UINT32)position << (jumper * 4));
}

void dipsw_reset_factory(const DIPSW_MODEL *model) {
	if (model != NULL && slot(model) < VAEG_DIPSW_SLOTS) {
		np2cfg.model_dipsw[slot(model)] = DIPSW_UNSET;
		np2cfg.model_jumper[slot(model)] = DIPSW_UNSET;
	}
}

void dipsw_apply_88(const char *machine) {
	const DIPSW_MODEL *model = dipsw_model(machine);
	UINT8 mask30 = 0, value30 = 0, mask31 = 0, value31 = 0;
	UINT32 bits;
	UINT i;

	if (model == NULL || model->items[0].bank == 0) {
		pccore_set_88_dip_ports(FALSE, 0, 0, 0, 0); /* none, or not a PC-8801 */
		return;
	}
	bits = dipsw_get(model);
	for (i = 0; i < model->count; i++) {
		const DIPSW_ITEM *item = &model->items[i];
		UINT8 bit;
		BOOL on;

		if (item->kind != DIPSW_LIVE || item->port_bit < 0) {
			continue;
		}
		bit = (UINT8)(1u << item->port_bit);
		on = (bits & dipsw_item_mask(item)) != 0;
		/* The 起動 N entry overrides SW1-1 (N-BASIC) on the PC-8801/mkII. */
		if (item->bank == 1 && item->number == 1 && np2cfg.boot_mode == BOOTMODE_N) {
			on = TRUE;
		}
		if (item->bank == 1) {
			mask30 |= bit;
			value30 |= on ? 0 : bit;
		} else {
			mask31 |= bit;
			value31 |= on ? 0 : bit;
		}
	}
	pccore_set_88_dip_ports(TRUE, mask30, value30, mask31, value31);
	if (model->items == pc8801mk2) {
		pccore_set_mkii_sw17((bits & DIPSW_MKII_SW17) != 0);
	} else if (model->items == pc8801) {
		pccore_set_mkii_sw17(FALSE); /* M210: the mkII's measured waits (inferred) */
	}
}
