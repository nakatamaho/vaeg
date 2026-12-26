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

# M207 — DIP スイッチの設定と、PC キーのセットアップ画面・起動時のモード表示の調査

Status: **DONE.** G207 human gate passed (maintainer, 2026-12-20, build bd428c3d). DIP スイッチ実装済み、PC キーの調査は未解決でクローズ。
Branch: `milestone/m207-dip-pc-key`; commit prefix `M207:`.

## 依頼（保守者、2026-12-20）

1. **DIP スイッチの設定を先に実装する。** 起動メニューの機種（例: PC-8001mkII
   → N、N80 …）のモード項目の下に、DIP スイッチの欄を足す。DIP スイッチの
   ない機種には出さない。PC-88VA にはあり、PC-88VA2/3 にはない。
2. **その後に調査する。** リセット時に PC キーを押したまま起動するとセット
   アップ画面に入るか、PC-8801MA2/FE の起動時に「V2S」などのモードが出るか
   （参考: j80）。PC キーのセットアップ画面がある機種では、DIP スイッチの
   設定をその中に入れる設計にする（調査の結果しだい）。

保守者の判断（2026-12-20）:
- まだ動きを再現していないスイッチは、一覧に「未対応」として選べない形で
  出す。
- 初期値は、情報があればすべて出荷時の位置にする。
- PC-8801/mkII の SW1-1（N/N88）は、起動のモード項目で N を選ぶと N 側に
  上書きする。

## 1. DIP スイッチ（実装）

出典: `docs/modernization/pc8801-dip-switches.md`（kiwi-us の一覧）、
PC-88VA テクニカルマニュアル第 5 章（ディップスイッチ）、PC-Techknow8801
（IN 30h/31h のビット）。

- 表は `sdl2/dipsw.c`。機種ごとに設定ファイルの `DipSw_<機種>`
  （bit n-1 が SW1-n、bit 16+n-1 が SW2-n、立っていれば ON、`FFFFFFFF` は
  出荷時）に保存する。
- PC-8801〜mkIIMR は、リセット時に IN 30h のビット 0〜5（SW1。SR 以降は
  ビット 0 が N/N88 のスライドスイッチなので SW1-1〜5 がビット 1〜5）と
  IN 31h のビット 0〜5（SW2）にスイッチの値を入れる（ON で 0）。31h の
  ビット 6・7（H/S、V1/V2）はこれまでどおり。
- mkIISR〜MR の SW1-8 と PC-88VA の SW1（CRT 24/15kHz）は、表示メニューの
  モニタ設定そのもの。
- PC-8001mkII/SR の BASIC の選択スイッチは、起動のモード項目で選ぶ。
- メモリウェイト、CMD SING、内蔵 FDD、拡張バス、スピード、RS-232C の同期、
  CRT クロック出力は「未対応」。予約・未使用のスイッチも灰色で出す。
- FH 以降、PC-98DO、PC-88VA2/3 には欄を出さない。PC-8001（初代）にも出さない（N-BASIC だけでモードの切替が要らないため DIP スイッチがない、保守者）。
- ジャンパ（RS-232C ボーレート、クロック、CRT S/H、白黒モニタ出力、CRT CLOCK、B/W）も機種ごとに出す（保守者の指摘、2026-12-20）。CRT S/H はモニタ設定と連動、ほかは未対応。
- メニューは一番上に「出荷時」の見出しを置き、右の列に ON・OFF・不明だけを出す。ON/OFF の意味はツールチップ（保守者の指摘）。
- PC-88VA の表は PC-88VA OPERATION GUIDE の「通常は」を出荷時にする（保守者、2026-12-20）。

確認:
- セルフテスト `test_88_dip_switches`: 出荷時の値（PC-8801 30h F3h/31h D9h、
  mkII と mkIISR/MR 30h D3h/31h F9h）、変えたスイッチ、N の上書き、SR の
  ビット 0、モニタ設定との連動、DIP スイッチのない機種。
- vaeg で Z80DIAG LSX carrier の識別行: PC-8801 `F3 D9`、mkII `D3 F9`
  （M203 の実機と同じ）、mkIISR V2 `D3 79`、MA は変わらず `DB B9`。
  mkII で SW1-4 を OFF にすると 30h が DBh、SR で SW1-2・3 だけ ON・SW2 を
  すべて OFF にすると 30h F3h・31h 7Fh。

## 2. PC キーのセットアップ画面と起動時のモード表示（調査）

**結果: 調査終了、未解決（保守者の判断、2026-12-20）。**

- FH 以降のセットアップの処理は、crazyunit の FH の ROM 構成によると本体 ROM の 18000h〜1C7FFh にある。MAME と同じ分け方の ROM（n88、n80、n88_0〜3）は 00000h〜17FFFh しか含まないので、vaeg では本物のセットアップ画面を動かせない。「V2S」などのモード表示の文字列も、これらの ROM にはない。
- MA の N88 ROM の起動処理（3BE5h〜）は PC キーを読まず、IN 30h/31h だけを見る。セットアップは、リセット直後に N88 より前に別の経路で ROM を切り替えて動いていると考えられる。
- 実機の PC-8801MA で、ポート 71h に 00h〜FFh を書いて 6000h〜7FFFh を調べた。見えたのは E0（71h のビット 0 が 0）と本体の 2 種類だけで、71h ではセットアップの部分は見えなかった。
- 設定は EEPROM に保存される（特殊操作の資料: D を押しながらリセットで初期化）。ポートと読み書きの方法は不明。
- FH のセットアップ項目（crazyunit の説明による）: 1 画面目は立ち上げモード、システムの立ち上げ、メモリウェイト、拡張スロットタイプ（4MHz のときだけ）。2 画面目は RS-232C（ボーレート、通信形式、X・S パラメータ、ストップビット、データビット、DEL コード、パリティ）。B・C・G で拡張セットアップ（CMD SING）。
- 別の切り替え経路が見つかるまで、FH 以降の機種のセットアップの欄は作らない。IN 30h/31h はこれまでどおり VA のメモリスイッチから返す。
