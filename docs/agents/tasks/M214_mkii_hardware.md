<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M214 — PC-8801mkII の実機測定の積み残し

Status: **PLANNED; BLOCKED（実機が整備中、2026-12-30）; G214 human gate PENDING.**
Branch: `milestone/m214-mkii-hardware`（未作成）; commit prefix `M214:`.

## 依頼（保守者、2026-12-30）

PC-8801mkII の実機は整備に出ていて使えない。mkII で測るはずだった項目を
ここに集め、実機が戻ってから行う。ほかのマイルストーンは mkII を待たない。

## 項目

| 項目 | 出どころ | いまの扱い |
|---|---|---|
| テキスト属性（属性モード、開始桁の順、非透過） | [M199](M199_3301_attribute_mode.md) | MA の測定を PC-8801 系の共通の規則とする（mkII は未測定） |
| 表示停止時の色、DMA の転送量、行数を増やす表示 | [M213](M213_crtc_rows_dma_stop.md) | 同上 |
| 7FFFh／8000h の境界の両側のウェイト | [M209](M209_wait_tuning.md) | 測定案だけで、プローブは未作成 |
| SCF／CCF のあとの F の bit 5 の揺れ | [M208](M208_z80_scf_ccf.md)、M209 | 原因は未解決 |
| 文字表示の DMA の待ちの 15 kHz と 20 行 | [M210](M210_n80_mkii_wait.md) | 実測は 24 kHz・25 行だけ。1 バイト 6 クロックで計算 |
| 電源投入時の RAM の模様と、リセットで残るか | [M197](M197_poweron_ram_pattern.md) | 未測定。M197 が先に終わっていれば、その方法を使う |

## 進め方

- M199 と M213 のディスクは mkII でも動くように作っておき、同じものを使う。
- 1 回の撮影で済むよう、実機が戻る前にディスクと操作の手順をそろえる。
- 撮影のたびに SW1-7（メモリウェイト）とモニター（15／24 kHz）の設定を
  記録する。mkII には H/S スイッチもポート 32h もない。
- MA と違う結果が出た項目だけ、mkII 以前の機種の規則を分ける。同じなら
  「未測定」の記述を直すだけにする。

## G214（人のゲート、案）

各項目の写真がそろい、vaeg の mkII の表示と速さが測定に合うこと。
整備のあとに測れない項目が残れば、保守者の判断で保留と記録する。
