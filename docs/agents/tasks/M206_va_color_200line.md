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

# M206 — VA の V1/V2 でカラー画面が上下に二重に表示される不具合の修正

Status: **Implemented; G206 PASSED (2026-12-16, build 66eeb449).**
Branch: `milestone/m206-va-color-200line`; commit prefix `M206:`.

## 依頼

M204 で PC-8801 の機種では直った「カラー画面が上下に二つ並ぶ」現象が、
PC-88VA の V1 モードでは残っている。VA でも直す。

## 保守者の判断（2026-12-15）

PC-88VA と PC-88VA2 の V1/V2 でも、カラーのグラフィックは常に 200 ライン
とする。400 ラインは V1、V2 ともモノクロだけで、その色はテキストの色
（属性）に連動する。M204 の「実機データがないので VA/VA2 の V1/V2 は
変えない」という判断を、この判断で上書きする。

## 原因

M204 は `memctrlva_o031()` で、31h の `HCOLOR` による 200 ラインの選択を
`memoryva_pc8801` が真の機種（PC-8801 の機種）だけに限っていた。VA/VA2
の V1/V2 ではこの条件が偽なので、カラーでも 400 ラインとして描画していた。

## 範囲

`io/memctrlva.c` の 88 モードで、機種によらず `HCOLOR` でも 200 ラインを
選ぶ。`grres`、`memoryva_88_port31`、モノクロの 200/400 ライン（31h の
ビット 0）、テキスト属性によるモノクロの色付けは変えない。

## 合成回帰テスト

`sdl2/selftest.c` の `test_v1v2_graphics()` の M204 の表を改めた。

| 機種 | 31h | grmode | grres | scrn200 |
|---|---|---|---|---|
| PC-8801 | 1Ch、1Ah、19h | B062h | 0001h | 真 |
| PC-8801 | 08h | B060h | 0000h | 偽 |
| PC-8801 | 09h | B062h | 0000h | 真 |
| PC-88VA | 1Ch | B062h | 0001h | 真 |
| PC-88VA | 08h | B060h | 0000h | 偽 |
| PC-88VA | 09h | B062h | 0000h | 真 |
| PC-88VA | 10h | 3062h | 0001h | 真 |
| PC-88VA2 | 1Ch、1Ah、18h | B062h | 0001h | 真 |
| PC-88VA2 | 08h | B060h | 0000h | 偽 |

`1Ch` の直後に初期化せず `08h` を書いた場合にモノクロ 400 ラインへ戻る
確認は、VA/VA2 の行にも広げた。`io/memctrlva.c` の変更だけを元に戻すと、
`V1/V2 graphics failed: M204_PORT31_DISPLAY_MODE` で失敗する（exit 1）。
修正ありでは `vaeg --selftest` 全体が exit 0。

## 実装と独立レビュー

役割は保守者の指定どおり、実装・レビュー・判断とも pi
（`openai-codex/gpt-6.3-astra`、thinking medium）。実装は pi が差分を出し、
Claude が当てた（パッチの行番号がずれていたため同じ内容を置換で反映し、
コメントを折り返した）。

pi の独立レビューの判定は「条件付き承認」（論理式は正しく、PC-8801 の
動作も維持）。指摘と、それぞれの確認結果:

1. PC-8001 への影響: 影響なし。`memoryva_pc8001` の経路は、判定より前に
   `dat = (dat & 0x0a) | 0x05` でビット 4 を落とすため、結果は変わらない。
2. V1 と V2 を分けた検証: 31h の処理に V1/V2 による分岐はない。合成テスト
   は 88 モードの共通の経路を確かめる。
3. `grmode` ビット 1 の他の参照: 意味は変えておらず、PC-8801 で M204 以来
   使ってきた経路と同じ。100h への直接の書き込みは変えていない。
4. 境界の行の不足: 受け入れ、VA の `09h`、`10h`、VA2 の `18h` を表に加えた。

## 統合キャンペーンの扱い（保守者の判断、2026-12-16）

メディア／デモの回帰と、実際の表示・画面自動化の 2 種は、**NOT_RUN
（保守者が見送りを選択）**。PASS ではない。

## G206（人のゲート、2026-12-16 合格、ビルド 66eeb449）

標準の人のゲートに加え、PC-88VA の V1 でカラー画面が上下に重複せず、
モノクロ 400 ラインにも切り替えられることを確認する。
