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

# M200 — 変則解像度のときに SDL のウィンドウの大きさも変える

Status: **G200 PASSED（保守者、2026-12-28、Windows 版 7a63448c）; merged to `main` with `--no-ff` at [f59bd02f](https://github.com/nakatamaho/vaeg/commit/f59bd02fada6260d7d36a320605b38bf4ab60a81).**
Branch: `milestone/m200-window-resolution`; commit prefix `M200:`.

## 依頼（保守者、2026-12-28）

320x224、320x240 などの変則解像度のときは、SDL のウィンドウの大きさも
変える。それまでの M200（条件分岐の時間）は M212 に移した。

## それまでの動作

- 出力は 1 ラインを 2 行にするので、224 ラインは 448 行、240 ラインは
  480 行になる。400 行を超えると `scrnmng_setheight()` が描画領域
  （400〜480 行）を広げる。
- ウィンドウは 400 行のときの大きさのままなので、等倍でも絵が縮小されて
  いた（「等倍」では縦横の比も変わる）。

## 動作

- 描画領域の行数が変わったら、ゲストの絵の部分だけを行数の比で伸縮する。
  メニューと下のパネルの高さ、横幅は変えない。右 90 度回転では横幅を変える。
  400 行に戻ると、元の大きさに正確に戻る。
- 200／400 ライン以下の画面は今までどおり 400 行。204 ライン（408 行）も
  同じ規則で広がる。
- 画面モードの設定途中の値で動かないよう、同じ行数が 4 回の表示で続いて
  から変える。
- 次のときは変えない: 全画面、最大化、最小化（ウィンドウに戻ってから
  合わせる）、表示画面の録画中（録画の大きさは途中で変えられない。録画が
  終わってから合わせる）、広げるとディスプレイの使える範囲に収まらない
  とき（今までどおり縮小して表示する）。
- 保存する大きさ（`GUI_win_cx`、`GUI_win_cy`）、「任意…」で入れる大きさ、
  最近の起動の記録は、400 行の画面での大きさとする。変則解像度のまま
  終了しても、次の起動の大きさは変わらない。

## 検証

`scrnmng_guest_rows_selftest()`（`--selftest`）: 224、240、204 ライン、
任意の大きさ、右 90 度回転、ディスプレイに収まらない大きさの 6 通りで、
一時的な行数の無視（`GUEST_ROWS_TRANSIENT`）、録画中の保留
（`GUEST_ROWS_RECORDING`）、合わせた後の大きさ（`GUEST_ROWS_FIT`）、
保存する大きさ（`GUEST_ROWS_SAVED`）、400 行への復帰
（`GUEST_ROWS_RETURN`）を確かめる。

結果（2026-12-28、Linux）: `linux-release` の `--selftest` は合格。
`linux-ci-gcc` の CTest（`ssts` と `zex` のラベルを除く 202 件）は失敗 0 件
（スキップ 16 件、無効 1 件を含む）。`tools/repo` の encoding、eol、case、
md_comments の検査は指摘なし。

負荷の高いホストでは、`--selftest` の `M193_HOSTFAT_GUARD_COMPLETION`
（HostFAT の構築を 5 秒待つ検査）が時間切れになることがある。変更前の
`main` の `linux-debug` でも起きるので、この作業によるものではない。
この作業では直していない。

## 統合キャンペーンの扱い

メディア／デモの回帰と、実際の表示・画面自動化の 2 種は、**NOT_RUN
（保守者が見送りを選択、2026-12-28）**。PASS ではない。

## G200（人のゲート）

標準のゲートに加え、15 kHz で 224 ラインの画面（`demos/tsp-sprites` の
`TSPSPR`、`S` で 224 と 200 ラインを切り替え）を出し、ウィンドウの高さが
変わって絵の倍率が保たれること、200 ラインで元の大きさに戻ることを
確認する。

**合格（保守者、2026-12-28、Windows 版 7a63448c、SHA-256
`03e19654f17eb493fa5bd1a6af08ae63ef8d63c70e3a809c97afd8f7a3de103a`）。**
