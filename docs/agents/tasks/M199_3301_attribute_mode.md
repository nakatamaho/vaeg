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

# M199 — uPD3301 のテキスト属性を属性モードに従って解釈する

Status: **IN_PROGRESS（測定の準備）; implementation NOT_STARTED; G199 human gate PENDING.**
Branch: `milestone/m199-3301-attr-mode`; commit prefix `M199:`.

## 依頼（保守者、2026-12-07）

積み残しとして登録する。M192 の作業中に見つかった不具合（vaeg-speed
セッションからの報告）。

- uPD3301 を透過モノクロの属性モード（RESET の 5 番目のパラメータが 13h）に
  設定したとき、属性バイト E8h が普通の文字として描かれる。チップの規則では
  セミグラフィックに下線が付く。
- vaeg の N/V1/V2 のテキスト属性の扱いが、属性モードに従っていない。

## 現状（2026-12-07、main `d9183eda`）

- VA の V1/V2 の経路（`vram/maketextva.c` の uPD3301 エミュレーション、
  TSP EMUL 8Ch）は、属性バイトを常にカラーの形式で読む: bit 3 が立てば
  色（bit 7-5 が G、R、B、bit 4 がセミグラフィック）、立たなければ装飾
  （bit 0 シークレット、1 ブリンク、2 反転、4 上線、5 下線）。透過
  モノクロでは bit 3 を色の印として使わないので、E8h が白の色指定として
  読まれ、セミグラフィックも下線も付かない。
- VA 以外の独立した uPD3301（`io/upd3301.c`、`io/n80_crtc.c`、M144a）でも
  同じ扱いかを確かめる。

- 関連: issue #95（VA／VA2 の V1／V2 のテキスト属性が、CRTC の属性
  モードではなくポート 30h のビット 1 に従う）。原因は issue のコメントに
  記録されている（vaeg-speed セッションからの連絡、2026-12-08）。着手時に
  読む。

## 範囲（案、着手時に確定）

- RESET のパラメータから属性モード（透過カラー、透過モノクロ、非透過など）を
  取り出し、属性バイトの解釈をモードごとに分ける。VA の経路と独立した
  uPD3301 の両方が対象。
- 各モードの属性ビットの意味を、公開資料（uPD3301 のデータシート、
  X88000 1.5.3 の `X88ScreenDrawer.cpp` など）で確かめて記録する。
- 合成データだけの表示テストを足す（E8h の透過モノクロを含む）。
- 実際の表示の誤りを直すので、`docs/modernization/bug-fixes.md` に記録する。

## 着手時の確認と範囲（2026-12-30）

- M203 で、ポート 30h のビット 1 が 1 のときの規則は両方の経路に入った。
- 残りはビット 1 が 0 のとき。vaeg の MA と VA2 で ATTRPRB2 を動かすと、
  CRTC の属性パラメータが 13h（白黒）でも 53h（カラー）でも、同じ色分けの
  画面になる。どちらの経路も属性モードを見ていない。

実機で確かめる点（資料の記述と vaeg が食い違うもの）:

| 項目 | 資料 | vaeg |
|---|---|---|
| 白黒の属性 | bit 7 がセミグラフィック、bit 3 は使わない | 30h＝01h では bit 3 を色の印として読む |
| CRTC がカラーで属性がすべて 00h | 画面は真っ暗 | 白から始まる |
| 開始桁が昇順でない | 桁は並べ替え、属性値は書いた順 | 並べ替えない |
| 最初の開始桁が 0 以外 | 0 桁目とみなす | 1 組ずつずらして適用する |

- 非透過モード（属性パラメータ 93h、B3h）も同じディスクで測る。PC-8801 の
  経路は今は未対応として何も描かない。実機で意味のある表示にならなければ、
  結果の記録だけにする（保守者の依頼、2026-12-30）。
- 測定する機種は PC-8801MA（V1S、V2）、PC-88VA、PC-88VA2。PC-8801mkII は
  [M214](M214_mkii_hardware.md) に回し、G199 の条件にしない。
- 行数を増やす表示、27 色、表示停止時の色は [M213](M213_crtc_rows_dma_stop.md)。

### 測定ディスク（ATTRPRB2）

`python3 z80-measurement/build.py --assembler <z80asm-1.8> --carrier attrprb
--output-dir <scratch> build` で `m199-attrprb2.d88` ができる（Git には
入れない）。スペースで進み、予告画面で N を押すと飛ばす。

| 画面 | 30h | 属性パラメータ | 内容 |
|---|---|---|---|
| S1、S2 | 01h | 13h | 25 種の属性を 1 行ずつ、S2 は逆順 |
| S3、S4 | 01h | 53h | 同上 |
| S5、S6 | 03h | 13h、53h | 同上（正順だけ） |
| S7、S8 | 01h | 53h、13h | 開始桁の順、重複、範囲外など 12 例（A〜L） |
| S9 | 01h | 53h | 13 行目だけ C8h、ほかは 00h。前のフレームの状態が続くか |
| SA | 01h | 53h | すべて 00h |
| SB、SC、SD | 01h、01h、03h | 93h、B3h、93h | 非透過モード |

文字が出ないかもしれない S9〜SD は、条件をグラフィックにも書く。

## G199（人のゲート、案）

標準のゲートに加えて、透過モノクロと透過カラーの属性が正しく描かれ、
N88-BASIC の画面（ファンクションキーの行を含む）が変わらないことを
確かめる。
