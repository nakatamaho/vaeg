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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# PC-8001mkII/SR と PC-8801〜MR のディップスイッチ（メモ）

保守者が提示した資料（2026-12-20）の要点を、vaeg の作業用にまとめたメモです。
出典: kiwi-us.com「今だから使うPC-88」のディップスイッチ一覧
（保守者が本文と URL
[https://www.kiwi-us.com/~ohta/pc88/ident.htm](https://www.kiwi-us.com/~ohta/pc88/ident.htm)
を提示）。
事実だけを要約しています。関連: [モードスイッチのメモ](pc8801-mode-switches.md)。

FH/MH 以降（PC キーのある機種）はソフトウェアのディップスイッチで、セットアップ画面で設定する。この資料は扱っていない。

PC-8001（初代）には DIP スイッチがない。載っている BASIC が N-BASIC だけで、モードを切り替える必要がないため（保守者、2026-12-20）。

「出荷時」は資料の図から読み取った工場出荷時の位置。ジャンパの出荷時位置は図の読み取りで、確かではない。

## PC-8001mkII

| SW | 機能 | ON | OFF | 出荷時 |
|---|---|---|---|---|
| 1 | 未使用 | - | - | OFF |
| 2 | メモリウェイト | 1 ウェイト | 通常 | OFF |
| 3-7 | ユーザーは使えない | - | - | OFF |
| 8 | ROM 選択 | N-BASIC | N80-BASIC | OFF |

RS-232C のボーレートはジャンパ 1〜8。ボーレートファクタ 16 で 75〜9600bps、64 で 3〜8 が 75〜2400bps。ジャンパの並びは PC-8801 と逆。

## PC-8001mkIISR

| SW | 機能 | ON | OFF | 出荷時 |
|---|---|---|---|---|
| 1 | 起動時の BASIC (1) | N80SR-BASIC | N/N80-BASIC | ON |
| 2 | 起動時の BASIC (2) | N-BASIC | N80-BASIC | OFF |
| 3 | メモリウェイト | 0000H-7FFFH アクセス時 1 ウェイト | 通常 | OFF |
| 4 | 拡張スロットのバス信号 | mkII バス 1 互換 | mkII バス 2 互換 | OFF |
| 5 | スピードモード | 標準 | 高速 | OFF |
| 6 | 使わない | - | - | OFF |

- SW2 と SW5 は、N80SR-BASIC（SW1 ON）では効かない。N80SR では常に高速。
- SW3: 拡張スロットに ROM や RAM のボードを挿すとき、ON にしないと動かないものがある。
- SW4: 8 インチ FDD を使うときは必ず OFF。
- RS-232C のボーレートはジャンパ 1〜8（75〜9600bps）。

## PC-8801

| SW | 機能 | ON | OFF | 出荷時 |
|---|---|---|---|---|
| SW1-1 | BASIC モード | N-BASIC | N88-BASIC | OFF |
| SW1-2 | ターミナルモード | ターミナル | BASIC | OFF |
| SW1-3 | 起動時の桁数 | 80 | 40 | ON |
| SW1-4 | 起動時の行数 | 25 | 20 | ON |
| SW1-5 | S パラメータ | 有効 | 無効 | OFF |
| SW1-6 | DEL コード受信時 | 処理する | 無視する | OFF |
| SW2-1 | パリティチェック | あり | なし | OFF |
| SW2-2 | パリティ | 偶数 | 奇数 | ON |
| SW2-3 | データビット長 | 8 | 7 | ON |
| SW2-4 | ストップビット長 | 2 | 1 | OFF |
| SW2-5 | X パラメータ | 有効 | 無効 | OFF |
| SW2-6 | 通信方式 | 半二重 | 全二重 | ON |

ジャンパ:
- RS-232C: 1〜8 が 75〜9600bps。I（内部クロック）か E（外部クロック）を選ぶ。
- CRT: S（15kHz）か H（24kHz）を選ぶ。M（テキストとグラフィック 1〜3）、T（テキスト）、0〜2（グラフィック 1〜3）の出力を選ぶ。
- 図での出荷時の位置: 9600bps、I、S、M。

## PC-8801mkII

PC-8801 の表に次が加わる。

| SW | 機能 | ON | OFF | 出荷時 |
|---|---|---|---|---|
| SW1-7 | メモリウェイト | あり | 通常 | OFF |
| SW1-8 | バーコードリーダー / CMD SING | バーコードリーダー | CMD SING | OFF |
| SW2-7 | 内蔵 FDD | あり | なし | ON |
| SW2-8 | 未使用 | - | OFF | OFF |

SW1-1〜6 と SW2-1〜6 の意味は PC-8801 と同じ。出荷時は SW1-3、4、6 が ON で、SW2-2、3、7 が ON。SW1-6 が ON なのは図の読み取りによる。

ジャンパ:
- RS-232C: 1〜8 が 75〜9600bps。
- CRT: S/H と M/T を選ぶ。
- 図での出荷時の位置: 9600bps、S、M。

## PC-8801mkIISR / TR / FR / MR

SW1-9 と SW1-10 は FR/MR だけ。B/W ジャンパは SR/TR だけ。BASIC モード（V1/V2、N）はディップスイッチではなく、スライドスイッチで選ぶ。

| SW | 機能 | ON | OFF | 出荷時 |
|---|---|---|---|---|
| SW1-1 | ターミナルモード | ターミナル | BASIC | OFF |
| SW1-2 | 起動時の桁数 | 80 | 40 | ON |
| SW1-3 | 起動時の行数 | 25 | 20 | ON |
| SW1-4 | S パラメータ | 有効 | 無効 | OFF |
| SW1-5 | DEL コード受信時 | 処理する | 無視する | ON |
| SW1-6 | メモリウェイト | あり | 通常 | OFF |
| SW1-7 | CMD SING | 禁止 | 使える | OFF |
| SW1-8 | ディスプレイ解像度 | 24kHz | 15kHz | ON |
| SW1-9 | 拡張スロットのバス信号 | SR バス 1、2 互換 | SR バス 3 互換 | OFF |
| SW1-10 | 未使用 | - | - | OFF |
| SW2-1〜6 | PC-8801 の SW2-1〜6 と同じ | | | 2、3 が ON |
| SW2-7 | 内蔵 FDD のブート | する | しない | ON |
| SW2-8 | 内蔵 FDD の使用禁止 | 禁止 | 使える | OFF |

ジャンパ:
- RS-232C: 1〜9 が 75〜19200bps。
- CRT CLOCK: 1（通常）か 2（外部クロック）を選ぶ。
- B/W: M（テキストとグラフィック）か T（テキスト）を選ぶ。
- 図での出荷時の位置: 9600bps、1、M。

## vaeg との関係

- 起動時の桁数と行数（SR 以降の SW1-2、SW1-3）は、vaeg ではメモリスイッチ（backupmem の 1FC2h）にある。M203 では、保守者の実機が 25 行の D3h を読むのに対し、vaeg の既定値 DBh は 20 行になることを確かめた。
- PC-88VA の DIP スイッチ（PC-88VA OPERATION GUIDE、保守者提供）: SW1 ディスプレイの種類（ON 24.8kHz／OFF 15.7kHz、通常 ON）、SW2〜5 未定義（2・5 は OFF、3・4 は ON にしておく）、SW6 RS-232C の伝送速度のタイマ（ON モデムからのタイミング／OFF 内蔵タイマ、通常 OFF）、SW7 内蔵 5.25 インチ FDD から BOOT（通常 ON）、SW8 CRT CLOCK（ON 外部に供給しない、通常 ON）。PC-88VA2/3 にはない。
- PC-8801（初代）のジャンパ（je1vuj.net の一覧）: RS-232C ボーレート 1〜8 が 75〜9600、クロック I（内部）/E（外部）、グラフィックの縦の最大ドット数 S（200、15kHz）/H（400、24kHz）、白黒モニタへの出力 M/T/0/1/2。je1vuj の一覧では SW1-6 を未使用としているが、PC-Techknow8801 では IN 30h ビット 5 が DEL コードの処理を表すので、vaeg は後者に従う。
- M207: 起動 → 機種 → ディップスイッチで設定できる（機種ごと、初期値は出荷時）。PC-8801〜mkIIMR では IN 30h のビット 0〜5（SR 以降は SW1-1〜5 がビット 1〜5）と IN 31h のビット 0〜5 に入り、ON で 0。出荷時の位置で mkII と mkIISR は 30h D3h・31h F9h になり、M203 の実機と同じ。
- メモリウェイト（mkII の SW1-7、SR 以降の SW1-6）は、[S モードのウェイト](pc8801-s-mode-waits.md) と M209（ウェイトの調整）に関係する。
