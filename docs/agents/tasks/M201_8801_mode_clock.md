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

# M201 — PC-8801 FH 以降のモードとクロックを分ける

Status: **PLANNED; implementation NOT_STARTED; G201 human gate PENDING.**
Branch: `milestone/m201-mode-clock`（未作成）; commit prefix `M201:`.

## 依頼（保守者、2026-12-07）

M195 の G195 の前の話し合いで決めた積み残し。

- 実機の FH/MH 以降では、BASIC モード（V1S、V1H、V2）とクロック
  （4MHz、8MHzS、FE2／MC は 8MHzH も）は別のスイッチで、V1S 8MHz や
  V1H 4MHz も選べる。V2 に S/H の区別はない。メモリーウエイト（ON／OFF）は
  初期設定の別の項目（M198）。
- vaeg は一つの H/S の設定でモードとクロックを一緒に動かすので、選べるのは
  V1S 4MHz、V1H 8MHz、V2 4MHz、V2 8MHz だけ。M195 は表記だけを直した
  （`V2 (8MHz)` など）。

## 範囲（案、着手時に確定）

1. FH 以降で、モードとクロックを別々に選べるようにする（起動メニュー、
   設定、最近の起動、コマンドライン）。mkIISR〜MR の V1H（4MHz）も
   選べるようにする（M195 では灰色の項目）。
2. ゲストから見える値を確かめる: ポート 31H のビット 7（V1／V2）とビット 6
   （スタンダード V1S か、ハイスピード V1H／V2 か）、ポート 6EH の
   ビット 7（クロック、0 が 8MHz）。V2 のときのビット 6 も含む。
3. 8MHzH（FE2／MC）。
4. 待ちの数値は扱わない。`docs/agents/plans/z80-accuracy-wait-plan.md`
   （M192 のブランチ）のフェーズ B で扱う。そこでは、4MHz でのメモリー
   ウエイトの効きと、8MHzS の待ちとメモリーウエイトの待ちの重なりも測る。

## 資料（保守者の提示、2026-12-06〜07）

- [モードスイッチ（kiwi-us.com）](https://www.kiwi-us.com/~ohta/pc88/mode.htm):
  ソフトの対応表記とスイッチの対応（N、N80、N80SR、V1S 4MHz、V2 4MHz、
  V2 8MHzS、V2 8MHzH）と、ポート 30H、31H、6EH での判別。
- [PC-8801 シリーズの解説（crazyunit）](https://www7b.biglobe.ne.jp/~crazyunit/pc88.html)
- [PC-8801 シリーズの解説（gamepres.org）](https://www.gamepres.org/pc88/library/8801_2.html)

## G201（人のゲート、案）

標準のゲートに加えて、FH 以降の機種で V1S 8MHz と V1H 4MHz を選んで
起動でき、ステータス表示と About が選んだ組み合わせを示すこと。
