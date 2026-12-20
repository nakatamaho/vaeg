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

# PC-8001/8801 のモードスイッチ（メモ）

保守者が提示した資料（2026-12-20）の要点を、vaeg の作業用にまとめたメモです。
出典: [モードスイッチ（kiwi-us.com）](https://www.kiwi-us.com/~ohta/pc88/mode.htm)。
本文の転載ではなく、事実だけを要約しています。詳細と経緯は出典を読んでください。
関連: [PC-8801 machines](pc8801-machines.md)、
[S モードのウェイト](pc8801-s-mode-waits.md)、
[M201](../agents/tasks/M201_8801_mode_clock.md)。

## 前提

- モードやクロックのスイッチは、動作中に切り替えても反映されない。リセットか電源の再投入で反映される。
- PC-88VA 系を除き、すべての機種が N-BASIC モード（PC-8001 互換）を持つ。PC-8001 系と PC-8801 系はそこから別々に拡張されていて、互いの専用ソフトは動かない。
- 「V1S」「V1H」は後から付いた名前。資料に単に「V1 モード」とあれば V1S を指す。
- セットアップモードは、[PC] キー（PC-98DO/DO+ は [GRPH]）を押しながらリセットか電源投入で出るメニュー。

## 機種別のモード

記号: ◎ その機種本来のモード、○ 互換モード、△ 直接は選べない、▲ 隠し操作（[N][8][0] リセット）で選べる、- なし。

| 機種 | N | N80 | N80SR | N88 V1 | N88 V2 | N88 V3 | 4MHz | 8MHzS | 8MHzH | 設定方法 |
|---|---|---|---|---|---|---|---|---|---|---|
| PC-8001 | ◎ | - | - | - | - | - | ◎ | - | - | - |
| PC-8001mkII | ○ | ◎ | - | - | - | - | ◎ | - | - | DIP スイッチ |
| PC-8001mkIISR | ○ | ○ | ◎ | - | - | - | ◎ | - | - | DIP スイッチ |
| PC-8801、PC-8801mkII | ○ | - | - | ◎ | - | - | ◎ | - | - | DIP スイッチ |
| PC-8801mkIISR、TR | ○ | - | - | ○ | ◎ | - | ◎ | - | - | スライドスイッチ |
| PC-8801mkIIFR、MR | △ | - | - | ○ | ◎ | - | ◎ | - | - | スライドスイッチ |
| PC-8801FH、MH、FA、MA、FE、MA2 | ▲ | - | - | ○ | ◎ | - | ○ | ◎ | - | セットアップ（BASIC）＋スライドスイッチ（クロック） |
| PC-8801FE2、MC | ▲ | - | - | ○ | ◎ | - | ○ | ○ | ◎ | セットアップ |
| PC-88VA | - | - | - | ○ | ○ | ◎ | ○ | ◎ | - | スライドスイッチ |
| PC-88VA2/3 | - | - | - | ○ | ○ | ◎ | ○ | ◎ | - | セットアップ |
| PC-98DO、DO+（88 モード） | ▲ | - | - | ○ | ◎ | - | ○ | ◎ | - | セットアップ |

## 各モード

- **N-BASIC**: PC-8001 互換。起動メッセージは「NEC PC-8001 BASIC」。PC-88VA 系には N-BASIC ROM がないのでこのモードもない。
  - MR/FR 以降は直接選ぶスイッチがないが、V1S の N88-BASIC から `NEW ON 1` で入れる。
  - FH/MH 以降と PC-98DO 以降は、V1S で [N][8][0]（フルキー）を押しながらリセットすると入る。FE2/MC は V1H/V2 からでも入る。
  - N-BASIC でも、機種固有のハードウェア（SR の ALU、FM 音源など）は使える。SR 以降で SPEED スイッチを H にすると、V1H と同じように速くなる。
- **N80-BASIC / N80SR-BASIC**: PC-8001mkII と mkIISR だけ。[CTRL]（N80）や [SHIFT]（N80SR）を押しながら起動すると、DIP スイッチと逆の設定で立ち上がる。
- **N88-BASIC V1S**: PC-8801 互換。PC-8801 系、PC-88VA 系、PC-98DO 系のすべてにある。テキスト VRAM の DMA ウェイトで、昔の機種との互換を取っている。SR 以降の N88-BASIC は、V1 でも V2 でも、PC-8801/mkII ではディスク BASIC が足していた機能の一部を ROM に持つ。
- **N88-BASIC V1H**: V2 がある機種ならどれでも使える。BASIC のメモリマップは V1S と同じで、テキスト DMA のウェイトがかからない。速すぎて困るソフトは V1S で動かす。
- **N88-BASIC V2**: PC-8801mkIISR 互換。SPEED スイッチが S でも H 相当で動く。ハードウェアの初期化の一部が V1 と違い、V1S 用のソフトを V2 で動かすと、パレットの初期化の違いでグラフィックが青っぽくなることがある。
- **N88-BASIC V3**: PC-88VA 系だけ（V30 相当）。
- **4MHz**: PC-8001 系の全機種と、PC-8801 から MR まで。VA ではスピードスイッチ S、VA2/3 ではセットアップのスピード「標準」がこれに相当する。
- **8MHzS**: FH/MH から。8MHz だが少しウェイトが入る（MC/FE2 までは単に「8MHz」と呼ばれた）。クロックは BASIC モードと独立に選べるので、V1S 8MHz も選べる。VA ではスピードスイッチ H、VA2/3 では「ハイスピード」がこれに相当する。
- **8MHzH**: MC/FE2 だけ。ウェイトなしの 8MHz。対応していないソフトもある。

## ソフトウェアからの判別

| 系列 | I/O | bit | 0 のとき | 1 のとき |
|---|---|---|---|---|
| PC-8801 | 30H | 0 | N-BASIC | N88-BASIC |
| PC-8801 | 31H | 7 | V2 | V1 |
| PC-8801 | 31H | 6 | スタンダード（V1S） | ハイスピード（V1H/V2） |
| PC-8801 | 6EH | 7 | 8MHz | 4MHz |
| PC-8001 | 30H | 0 | 起動時 N-BASIC | 起動時 N80-BASIC |
| PC-8001 | 33H | 7 | N80SR-BASIC | N/N80-BASIC |

モードがある機種でしか意味を持たない（V1/V2 の判別は SR 以降など）。機種そのものは、BASIC ROM のバージョン情報で見分けるのが一般的。

## モードの切り替え

- N88-BASIC の V1H/V2 で `NEW ON 1` を実行すると Feature not available エラーになる。マシン語で切り替えれば入れる。資料の例は、割り込みを止め（E6H に 0）、31H に 04H を出して N-BASIC を選び、RST 00H でリセットする。
- N-BASIC から N88-BASIC に切り替えるコマンドはない。資料の例は、31H に 0 を出し、32H の下位 2 ビットを 0 にして（内蔵拡張 ROM バンク 0）、A に DIP スイッチの値を入れて N88-BASIC ROM の 77FEH に飛ぶ。V1 と V2 のどちらになるかは、31H bit 7（本体のスイッチ）で決まる。
- PC-88VA 系でも、VA-NBASIC SYSTEM で他の機種の N-BASIC をディスクから動かせるらしい。テキスト画面の仕様が一部違うので、表示が変わるソフトもある。

## vaeg での状況（2026-12-20）

- `--n88-mode` で V2・V1H・V1S を選べる（M203）。FH 以降のクロックスイッチは V1H/V1S と別に扱う（M203）。mkIISR〜MR はどのモードでも 4 MHz で、V1H も選べる（M203）。
- IN 31H bit 6 は、PC-8801 系で S のとき 0 を返す（M203）。
- クロックと BASIC モードを独立に選ぶ GUI や速度設定の分割は、M201 に残っている。
- N-BASIC への [N][8][0] リセットや `NEW ON 1` は、このメモの時点では確かめていない。
