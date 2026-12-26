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

**OPEN：MA-2（V1H）** は 4 セルとも計数・保存は完了したが、画面は復帰しなかった。
保守者の報告（2026-12-25）：「すべてSAVED WP02がでたあと暗転です。その後は、一瞬上一行だけ
表示が出ることがある。」`DONE` は見えなかった。WP 番号はセルをまたぐ通番で、WP02 はセル 05 の
3 冊目。各セルは 3 冊目までが base、4 冊目からが no-dma（05 は WP00–02／03–07、06 は 08–10／11–15、
07 は 16–18／19–23、08 は 24–26／27–31）なので、セル 05 の暗転は最初の DMA 停止群の開始と一致する。
06–08 の暗転時の番号は個別には報告されていない。同じ再始動手順で V1S（MA-1、mkII）は復帰しており、V1H だけ戻らない原因は未確定。
`B51EC800` ですべて解消したとは判定しない。

計数結果に暗転による異常の兆候は認められない。全 4 セルで base 13 組・no-dma 30 組がすべて 5/5 で、
base は最初の DMA 停止より前に採り終えている。DMA を止めない第 1 回との B/F 中央値の差は 1 カウント
以内（R1→R2：05 1383→1383、06 1106→1105、07 2214→2214、08 1845→1844）。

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

### mkII のスイッチと拡張 RAM（保守者補足、2026-12-24）

第2回は操作ミスで SW1-6（DEL コードの扱い）が OFF だった。IN 30h は第1回の D3h に対し
第2回は F3h。SW1-6 はメモリ・バスのタイミングに影響せず、13・14 とも同じ設定なので、
第2回の SW1-7 の比較には影響しない。

保守者によれば mkII の SW1-7 は 128 KiB 増設バンク RAM 用のメモリウェイト。
以下の資料は対象アドレスと用途を裏付けるが、個別のバスサイクルの実測値ではない。

- [拡張 RAM のマッピング](http://www.ceres.dti.ne.jp/tsutsui/PC8801-EXTRAM.html)：
  E3h で 32 KiB バンクを選択し、E2h bit 0 で読み、bit 4 で書きを 0000h–7FFFh に切り替える。
  8000h 以上は切り替わらない。
- [PC-8801-02 の動作例](https://ameblo.jp/framgate/entry-12399667588.html)：
  uPD4164C-3（150 ns）は FH の 8 MHz でウェイトなしでは動かず、ウェイトあり、または
  4 MHz なら動作。FH の主 RAM は uPD41464C-12（120 ns）。
- [セットアップ画面の説明](https://www7b.biglobe.ne.jp/~crazyunit/pc88setup.html)：
  遅い増設ボードのためメモリの読書きにウェイトを挿入し、PC-8801-02N では ON とする。
  MA の 4 MHz で MW ON の差がデータの読みにはあり書きにはないという Q2 の結果は、
  この一般的な説明より細かい。読書き一律の加算根拠にはしない。

## 第2段階のモデルと限界

- mkII は M1 に常時 1 T。SW1-7 ON の差は R が +0.996 T、RH が約 0 T。
  R1 でも R と 5C:R の F が 622→599、GR は不変。主 RAM 全域には足さず、
  **下位 32 KiB の主 RAM にマップされたデータ読みだけ**に 1 T を加える。
  6000h で +1 T、A000h で差なしという結果と、資料上の 0000h–7FFFh のバンク範囲は整合する。
  8000h 境界には資料の裏付けがあるが、7FFFh/8000h での実測ではない。低位の即値、
  窓、境界前後は追加測定が必要。
- MA は 4 MHz で M1 の S 固定待ちと MW 読み待ちを重ねず、8 MHz は通常メモリの
  各バイトに OFF 1 T、ON 2 T。V2 は R1 の 09–12 が 05–08 と同傾向なので H と同じ。
  8 MHz の高速テキストは読 2、書 1、面は読書き 3 T 固定とする。これは R1 の
  TR/TW、5C:GR/GW と主 RAM 対照の差からの近似で、Q2 が測った値ではない。
  VA・VA2 のテキスト差は第1段階を維持。入力の例外は 40h・31h に限る。
- IN 40h bit 5 とテキスト DMA を同じ CRTC 位相で扱う。停止・V・H は競合なし。
  S の D の占有率は `1 − 1/比` から 4 MHz 28.0%、8 MHz 24.2% と近似する。
  転送バーストの個々の位置や別の画面設定での率は未確定。他機種に外挿しない。

## テキスト DMA の実機聴取（2026-12-25）

保守者が [m209-sound.d88](../../../tools/hardware/sound/README.md)（build `8A76085A`）を実機で聴いた結果。

- mkII（V1S 4 MHz）と MA V1S では TONE 1（テキスト DMA 動作中）は濁り、TONE 2
  （DMA 停止中）は澄んだ。MA V1S の報告は「すべての場合」で、4 MHz・8 MHz 別の内訳はない。
- MA V1H では TONE 1 だけが 3 回鳴り、澄んでいた。MA の 8 MHz と V1H は手順上任意。
- V1S で DMA 停止後に CRTC を再始動すると、mkII・MA とも画面が戻った。
  MA-2（V1H）で画面が消えたままだった原因は依然未確定。

vaeg のモデルでは、V1S の TONE 1 は表示期間だけ周期が延び、VRTC で元に戻るため、
垂直同期に合わせて変動する。
V1S の TONE 2 と V1H の TONE 1 は周期が一定になる。聴取結果はこの予測と定性的に一致し、
テキスト DMA の競合モデルを支持する。周期や追加 T の測定ではなく、係数の根拠は Q2 の測定にある。
G209 の合格判定ではない。

## 再計算

`python3 z80-measurement/analysis/waitprb.py <image>` で各組と区間を表示する。
`python3 z80-measurement/analysis/wait_compare.py r2 <hardware> <before> <after>` は
機種ラベル別 `LABEL.d88` とセル別 `NN/run.d88` を比較する。標準出力に全中央値、
丸め前の実効 T、V/D の DMA 比、標準エラーに相別最大絶対誤差率を出す。
`r1` は `96F21F56` 用。A64 欠測は空欄とし、最大値に含めない。
