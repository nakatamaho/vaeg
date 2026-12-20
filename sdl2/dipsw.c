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
 * positions give 30h D3h and 31h F9h, as the M203 hardware read.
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
    {0, 1, RSV, OFF, -1, "未使用", NULL, NULL},
    {0, 2, UNSUP, OFF, -1, "メモリウェイト", "1 ウェイト", "通常"},
    {0, 3, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL},
    {0, 4, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL},
    {0, 5, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL},
    {0, 6, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL},
    {0, 7, RSV, OFF, -1, "ユーザーは使えない", NULL, NULL},
    {0, 8, MODE, OFF, -1, "ROM 選択", "N-BASIC", "N80-BASIC"},
};

static const DIPSW_ITEM pc8001mk2sr[] = {
    {0, 1, MODE, ON, -1, "起動時の BASIC (1)", "N80SR-BASIC", "N/N80-BASIC"},
    {0, 2, MODE, OFF, -1, "起動時の BASIC (2)", "N-BASIC", "N80-BASIC"},
    {0, 3, UNSUP, OFF, -1, "メモリウェイト", "0000H-7FFFH で 1 ウェイト", "通常"},
    {0, 4, UNSUP, OFF, -1, "拡張スロットのバス信号", "mkII バス 1 互換", "mkII バス 2 互換"},
    {0, 5, UNSUP, OFF, -1, "スピードモード", "標準", "高速"},
    {0, 6, RSV, OFF, -1, "使わない", NULL, NULL},
};

#define SW2_SERIAL(f6)                                                                             \
	{2, 1, LIVE, OFF, 0, "パリティチェック", "あり", "なし"},                                      \
	    {2, 2, LIVE, ON, 1, "パリティ", "偶数", "奇数"},                                           \
	    {2, 3, LIVE, ON, 2, "データビット長", "8", "7"},                                           \
	    {2, 4, LIVE, OFF, 3, "ストップビット長", "2", "1"},                                        \
	    {2, 5, LIVE, OFF, 4, "X パラメータ", "有効", "無効"},                                      \
	    {2, 6, LIVE, f6, 5, "通信方式", "半二重", "全二重"}

#define SW1_8801(f6)                                                                               \
	{1, 1, LIVE, OFF, 0, "BASIC モード", "N-BASIC", "N88-BASIC"},                                  \
	    {1, 2, LIVE, OFF, 1, "ターミナルモード", "ターミナル", "BASIC"},                           \
	    {1, 3, LIVE, ON, 2, "起動時の桁数", "80", "40"},                                           \
	    {1, 4, LIVE, ON, 3, "起動時の行数", "25", "20"},                                           \
	    {1, 5, LIVE, OFF, 4, "S パラメータ", "有効", "無効"},                                      \
	    {1, 6, LIVE, f6, 5, "DEL コード受信時", "処理する", "無視する"}

static const DIPSW_ITEM pc8801[] = {SW1_8801(OFF), SW2_SERIAL(ON)};

static const DIPSW_ITEM pc8801mk2[] = {
    SW1_8801(ON),
    {1, 7, UNSUP, OFF, -1, "メモリウェイト", "あり", "通常"},
    {1, 8, UNSUP, OFF, -1, "バーコードリーダー / CMD SING", "バーコードリーダー", "CMD SING"},
    SW2_SERIAL(OFF),
    {2, 7, UNSUP, ON, -1, "内蔵 FDD", "あり", "なし"},
    {2, 8, RSV, OFF, -1, "未使用", NULL, NULL},
};

#define SW1_SR                                                                                     \
	{1, 1, LIVE, OFF, 1, "ターミナルモード", "ターミナル", "BASIC"},                               \
	    {1, 2, LIVE, ON, 2, "起動時の桁数", "80", "40"},                                           \
	    {1, 3, LIVE, ON, 3, "起動時の行数", "25", "20"},                                           \
	    {1, 4, LIVE, OFF, 4, "S パラメータ", "有効", "無効"},                                      \
	    {1, 5, LIVE, ON, 5, "DEL コード受信時", "処理する", "無視する"},                           \
	    {1, 6, UNSUP, OFF, -1, "メモリウェイト", "あり", "通常"},                                  \
	    {1, 7, UNSUP, OFF, -1, "CMD SING", "禁止", "使える"},                                      \
	    {1, 8, MON, ON, -1, "ディスプレイ解像度", "24kHz", "15kHz"}

#define SW2_SR                                                                                     \
	SW2_SERIAL(OFF), {2, 7, UNSUP, ON, -1, "内蔵 FDD のブート", "する", "しない"},                 \
	    {2, 8, UNSUP, OFF, -1, "内蔵 FDD の使用禁止", "禁止", "使える"}

static const DIPSW_ITEM pc8801sr[] = {SW1_SR, SW2_SR};

static const DIPSW_ITEM pc8801fr[] = {
    SW1_SR,
    {1, 9, UNSUP, OFF, -1, "拡張スロットのバス信号", "SR バス 1、2 互換", "SR バス 3 互換"},
    {1, 10, RSV, OFF, -1, "未使用", NULL, NULL},
    SW2_SR,
};

static const DIPSW_ITEM pc88va[] = {
    {0, 1, MON, UNK, -1, "CRT モード（ディスプレイの種類）", "24kHz", "15kHz"},
    {0, 2, RSV, UNK, -1, "予約", NULL, NULL},
    {0, 3, RSV, UNK, -1, "予約", NULL, NULL},
    {0, 4, RSV, UNK, -1, "予約", NULL, NULL},
    {0, 5, RSV, UNK, -1, "予約", NULL, NULL},
    {0, 6, UNSUP, UNK, -1, "RS-232C の同期", "外部同期", "内部同期"},
    {0, 7, UNSUP, UNK, -1, "内蔵 FDD ポートモード", "ブートする", "ブートしない"},
    {0, 8, UNSUP, UNK, -1, "CRT クロック出力", "外部に出力しない", "外部に出力する"},
};

#define MODEL(name, items) {name, items, (UINT)(sizeof(items) / sizeof(items[0]))}

/* The order is the np2cfg.model_dipsw[] slot; append only. */
static const DIPSW_MODEL models[] = {
    MODEL("PC-8001mkII", pc8001mk2),  MODEL("PC-8001mkIISR", pc8001mk2sr),
    MODEL("PC-8801", pc8801),         MODEL("PC-8801mkII", pc8801mk2),
    MODEL("PC-8801mkIISR", pc8801sr), MODEL("PC-8801mkIITR", pc8801sr),
    MODEL("PC-8801mkIIFR", pc8801fr), MODEL("PC-8801mkIIMR", pc8801fr),
    MODEL("PC-88VA", pc88va),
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

UINT32 dipsw_get(const DIPSW_MODEL *model) {
	UINT32 bits;
	UINT i;

	if (model == NULL || slot(model) >= VAEG_DIPSW_SLOTS) {
		return 0;
	}
	bits = np2cfg.model_dipsw[slot(model)];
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
}
