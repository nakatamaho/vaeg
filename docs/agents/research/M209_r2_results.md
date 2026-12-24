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

# M209 第2回 WAITPRB1-R2 — 表示中の競合とアクセス別の待ち

2026-12-24、保守者による実機測定 `B51EC800`。[事前設計](M209_r2_design.md)の
10 セルすべて有効。428/428 組が 5/5、最大 S = 1.333%。診断用の条件付き推定であり、
**Q1 は INCONCLUSIVE、B1 は未完了**。MA の V2、VA・VA2 は第2回の対象外。

## 表示の再始動

MKII、MA-1、MA-2 の全 300 組で再始動直前の最終 IN 51h は 08h、再始動回数は各 5 回。
uPD3301 の U（アンダーラン）が立ち、VE は落ちている。`CF8BD840` の黒画面は、
テキスト DMA 停止によるアンダーラン後に DMA だけを戻し、表示を再始動しなかったため。
記録は各組の最終値であり、全試行の状態遷移を個別に記録したものではない。

**OPEN：MA-2（V1H）** は 4 セルとも完走したが、途中から画面が消えたままだったとの報告。
どのセルからか、DONE は見えたかを照会中。計数の完了と画面復帰は別であり、
`B51EC800` ですべて解消したとは判定しない。

## Q1 — 時間窓と DMA

INT2 の条件付き推定 F = 18.0443–18.0469 ms、V/F = 10.694–10.752%。MA の A64/INT2 の
全セルにわたる推定区間は 0.9973–1.0024（表示値）。
`INT2_INDEPENDENCE_UNPROVEN` のため絶対時間の裏付けにはしない。
B の中央値（F/V/D は別試行、和の一致は要求しない）。比は同一相の停止時÷通常時。

|セル|機種・モード MHz|設定|通常 F/V/D|DMA 停止 F/V/D|比 V/D|
|---|---|---|---:|---:|---:|
|01|MA V1S 4|OFF|913/129/784|1218/129/1089|1.0000/1.3890|
|02|MA V1S 4|ON|829/117/712|1105/117/989|1.0000/1.3890|
|03|MA V1S 8|OFF|1730/236/1494|2214/236/1978|1.0000/1.3240|
|04|MA V1S 8|ON|1444/196/1247|1845/196/1648|1.0000/1.3216|
|05|MA V1H 4|OFF|1383/147/1236|1383/147/1236|1.0000/1.0000|
|06|MA V1H 4|ON|1105/117/988|1106/117/988|1.0000/1.0000|
|07|MA V1H 8|OFF|2214/236/1978|2214/236/1978|1.0000/1.0000|
|08|MA V1H 8|ON|1844/196/1648|1845/197/1648|1.0051/1.0000|
|13|mkII V1 4|OFF|913/129/784|1218/129/1089|1.0000/1.3890|
|14|mkII V1 4|ON|913/129/784|1218/129/1089|1.0000/1.3890|

V では差がほぼない。S の通常時だけ D の計数が減るので、[R1](M209_r1_results.md)の
B の V/F 約 14% をそのまま帰線時間の割合とは解釈できない。

## Q2 — DMA 停止中の D、実効追加 T（最近整数）

PC=9000h。N と A の内部差 7 T × 4 を基準にする。M1 は N−B、P は即値、R/W は
HL=6000h のデータ読書き、RH/WH は A000h の同じ操作。入力は P との差。
各欄は設定ごとの推定値で、デコーダ末尾の ON−OFF の丸め値とは異なる。

|セル|M1|P|R|W|RH|WH|I40|I31|
|---|---:|---:|---:|---:|---:|---:|---:|---:|
|01|1|0|0|0|0|0|0|0|
|02|1|1|1|0|1|0|0|0|
|03|1|1|1|1|1|1|0|0|
|04|2|2|2|2|2|2|0|0|
|05|0|0|0|0|0|0|0|0|
|06|1|1|1|0|1|0|0|0|
|07|1|1|1|1|1|1|0|0|
|08|2|2|2|2|2|2|0|0|
|13|1|0|0|0|0|0|0|0|
|14|1|0|1|0|0|0|0|0|

## 第2段階のモデルと限界

- mkII は M1 に常時 1 T。SW1-7 ON の差は R が +0.996 T、RH が約 0 T。
  R1 でも R と 5C:R の F が 622→599、GR は不変。主 RAM 全域には足さず、
  **下位 32 KiB の主 RAM にマップされたデータ読みだけ**に 1 T を加える。
  8000h は ROM が重なる下位領域との境界を採った仮説。6000h と A000h の 2 点で
  デコード境界は確定しない。低位の即値、窓、境界前後は追加測定が必要。
- MA は 4 MHz で M1 の S 固定待ちと MW 読み待ちを重ねず、8 MHz は通常メモリの
  各バイトに OFF 1 T、ON 2 T。V2 は R1 の 09–12 が 05–08 と同傾向なので H と同じ。
  8 MHz の高速テキストは読 2、書 1、面は読書き 3 T 固定とする。これは R1 の
  TR/TW、5C:GR/GW と主 RAM 対照の差からの近似で、Q2 が測った値ではない。
  VA・VA2 のテキスト差は第1段階を維持。入力の例外は 40h・31h に限る。
- IN 40h bit 5 とテキスト DMA を同じ CRTC 位相で扱う。停止・V・H は競合なし。
  S の D の占有率は `1 − 1/比` から 4 MHz 28.0%、8 MHz 24.2% と近似する。
  転送バーストの個々の位置や別の画面設定での率は未確定。他機種に外挿しない。

## 再計算

`python3 z80-measurement/analysis/waitprb.py <image>` で各組と区間を表示する。
`python3 z80-measurement/analysis/wait_compare.py r2 <hardware> <before> <after>` は
機種ラベル別 `LABEL.d88` とセル別 `NN/run.d88` を比較する。標準出力に全中央値、
丸め前の実効 T、V/D の DMA 比、標準エラーに相別最大絶対誤差率を出す。
`r1` は `96F21F56` 用。A64 欠測は空欄とし、最大値に含めない。
