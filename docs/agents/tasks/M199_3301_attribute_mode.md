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

Status: **IMPLEMENTED（2026-12-31、実機の測定に合わせた）; G199 human gate PASSED（保守者、2026-12-31、build b80acddd）。**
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

## 測定結果（2026-12-31）

ATTRPRB2 の 13 画面を PC-8801MA（V1S 4 MHz、V2 8 MHz）、PC-88VA と
PC-88VA2（どちらも V1、V2）で撮影した。すべて 24 kHz。VA と VA2、V1 と V2
の間に規則の違いはなかった。

### 属性バイトの読み方

| 30h | 属性パラメータ | PC-8801MA | PC-88VA、PC-88VA2 |
|---|---|---|---|
| 01h | 13h | すべて装飾。bit 3 と bit 7 は効かない。**色は文字の中のライン番号（0〜7）**で、0 黒、1 青、2 赤 … 7 白。上線は 0 なので見えない | 白。bit 3 が 0 なら装飾（bit 7、6 は効かない）。bit 3 が 1 なら bit 7 が**文字の右半分を横 2 倍**、bit 6 が下線、bit 5 が上線、bit 4 がセミグラフィック、bit 2〜0 は効かない |
| 03h | 13h | 白。すべて装飾、bit 7 がセミグラフィック、bit 3 は効かない | 同左 |
| 01h | 53h | bit 3 が 1 なら色（bit 7〜5 が G、R、B、bit 4 がセミグラフィック）、0 なら装飾 | 同左 |
| 03h | 53h | 白。bit 3 が 1 の属性は無視（M203） | M203 の規則に加えて、bit 3 が 1 のとき bit 2 で背景が緑（0Ch は緑地に黒） |

VA の ROM は、CRTC が 53h なら TSP の画面表の属性モードを 3、13h と 93h なら
2 にする。VA の列の規則は、この属性モードとポート 30h のビット 1 で決まる。

### 状態の引き継ぎ

- 色、シークレット、ブリンク、反転は、どの設定でも次の行と**次のフレーム**に
  続く（S9 は 13 行目の黄色が全行に出る）。上線と下線は行ごとに消える。
- すべて 00h の画面（SA）は、MA では真っ黒、VA と VA2 では白。

### 開始桁

- **MA:** 桁は下位 7 ビットだけを見て印を付け、左の印から順に、属性値を
  書いた順で当てる。順番の入れ替わりは並べ替えになり、重複は 1 つに数える。
  最初の印より左は前の状態のまま。N88-BASIC の「終わりの桁」の並びは末尾の
  80h が 0 桁目の印になるので、この規則だけで正しく出る。
- **VA、VA2:** 書いた順に、表示がちょうどその桁に来たときだけ次の組を取る。
  通り過ぎた桁や 80 以上の桁があると、その行の残りは止まる。

### 非透過モード

- **MA:** 93h は文字、空白、塗りつぶしが混ざり、V1S と V2 でも違う。B3h は
  行が 80 バイト間隔になって絵が流れる。規則にならないので記録だけにし、
  vaeg は今までどおり何も描かない。
- **VA、VA2:** 93h は 13h と同じ。B3h は 80 バイト間隔の行を属性なしの白で
  出す。ROM はこのとき TSP の EMUL を止めたままにする。

### 残っている点

- **VA の「終わりの桁」（未確認）。** 上の VA の規則だけでは、N88-BASIC の
  ファンクションキーの行（`05 00 11 04 …`、末尾 80h）が実機と合わない。
  vaeg は、最初の桁が 0 以外で最後の桁の bit 7 が 1 のときだけ、これまでの
  1 組ずつずらす読み方を残した。実機が何で切り替えるかは分からない。
- VA の 30h＝03h、53h の bit 1、bit 0 は測っていない（赤、青の背景として
  描く）。
- VA と VA2 の写真 3 枚で、数行の属性が隣の行とずれていた。同じ画面の
  ほかの写真には出ないので、記録だけにする。
- 色がライン番号になる規則は MA だけの測定。PC-8001 系とほかの PC-8801 も
  同じ経路なので同じ動作になる。mkII は [M214](M214_mkii_hardware.md)。
- 属性なしの 33h は測っていない。VA では B3h と同じ経路で描かれるはず。

## 実装と検証（2026-12-31）

- `vram/pc88_text.c`: MA の規則。`vram/maketextva.c`: VA の規則と、
  両方の経路のフレームをまたぐ状態。`io/upd3301.c`: 表示開始で色を黒に
  する。`io/tsp.c`: EMUL で白から始める。
- `vaeg_pc88_text`（桁の並び 10 例を 40 桁と 80 桁で、白黒モードの全 256 値）と
  セルフテスト `check_3301_attribute_modes`（VA）を足した。
- vaeg の画面を写真と見比べ、VA の S1〜SD と、MA の S1〜SA が同じ規則の
  絵になった。MA の SB〜SD は上のとおり合わせていない。

## G199（人のゲート、案）

標準のゲートに加えて、透過モノクロと透過カラーの属性が正しく描かれ、
N88-BASIC の画面（ファンクションキーの行を含む）が変わらないことを
確かめる。

2026-12-31 に保守者が合格とした（build b80acddd）。全メディアとデモの再ビルド
検証と、実画面の自動検証は **NOT_RUN (maintainer opted out)**。
