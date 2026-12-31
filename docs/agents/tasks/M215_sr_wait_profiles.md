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

# M215 — SR 以降の機種と PC-8001mkIISR のウェイト

Status: **IMPLEMENTED; G215 PASSED（保守者、2027-01-01、Windows 版 ed08b1c4）; merged to `main` with `--no-ff` at [d37282df](https://github.com/nakatamaho/vaeg/commit/d37282dfbe7d303b7c22c117ca2c2c536c8242c0).**
Branch: `milestone/m215-sr-waits`（main `bcad337f` から）; commit prefix `M215:`.

## 依頼（保守者、2026-12-30）

公開されているベンチマークの表を読み、vaeg のウェイトとの違いを扱う。

資料: [昔懐かしいベンチマーク（CDL、2004-08-28 の保存版）](https://web.archive.org/web/20040828041520/http://cdlmaster.ld.infoseek.co.jp/data88/bench88.htm)。
PC-8801 系は 24 kHz、PC-8001 系は 15 kHz、80 桁 25 行での実測。

## 公開値と計算値

表の 1-b（10000 までの素数、マシン語）は全文が載っている。命令を 1 つずつ
数えると 135,589,321 クロック、M1 が 20,069,915 回、M1 以外の命令バイトの
読みが 4,943,787 回になる。CPU を 3.9936／7.9872 MHz とし、テキスト DMA の
損失に [M210](M210_n80_mkii_wait.md) の値（24 kHz で 24.98%、15 kHz で
28.13%）を使って計算した秒数と比べる。

| 機種とモード | 公開値 | 合う条件 | 計算値 | vaeg の現在のモデル（計算値） |
|---|---|---|---|---|
| PC-8801、mkII | 51.95 | M1 に 1、DMA あり | 51.96 | 同じ |
| 同、DMA 停止 | 38.97 | M1 に 1 | 38.98 | 同じ |
| PC-8001mkII | 54.23 | M1 に 1、DMA あり（15 kHz） | 54.23 | 同じ |
| 同、DMA 停止 | 38.97 | M1 に 1 | 38.98 | 同じ |
| **PC-8001mkIISR** | 47.24 | 待ちなし、DMA あり（15 kHz） | 47.24 | M1 に 1 を足すので 54.23（約 15% 遅い） |
| **同、DMA 停止** | 33.95 | 待ちなし | 33.95 | 38.98（約 15% 遅い） |
| **PC-8801mkIISR V1S** | 51.95 | M1 に 1、DMA あり | 51.96 | M180 の 27% で約 46.5（約 10% 速い） |
| **同、DMA 停止** | 33.95 | 待ちなし | 33.95 | M180 の 16% で約 40.4（約 19% 遅い） |
| mkIISR V1H、V2 | 33.95 | 待ちなし | 33.95 | 同じ |
| MA V1H、V2（8 MHz） | 20.10 | 命令のバイトごとに 1 | 20.11 | 同じ（M209） |
| MA V1S（8 MHz） | 25.81 | 同上と DMA | 25.63 | 同じ（M209） |
| MC V2（8MHzH） | 16.97 | 待ちなし | 16.98 | 待ちなし |
| PC-88VA V2 | 14.54 | 未計算 | － | 未計算 |

計算は待ちのモデルによる机上の値で、vaeg を動かした結果ではない。

## 項目

1. **PC-8001mkIISR。** M210 で mkII から借りた M1 の待ちを外す。DMA の
   待ちは残す。PC-8001mkII はそのままでよい。素の PC-8001 は表に値がない。
2. **PC-8801mkIISR〜MR の V1S。** M180 の参考値（27%、停止中 16%）を、
   DMA 中は M1 に 1 と 1 バイト 6 クロック、停止中は待ちなしに替える。
3. **FH 以降の MA 以外。** M209 の待ちは MA だけに入っていて、ほかの機種の
   8 MHz は待ちなしで動く。資料の筆者は、マシン語の速さは 8 MHz なら MA と
   同じとしている。8 MHz（8MHzS）を MA と同じにするかを決める。
4. **MC と FE2 の 8MHzH。** 待ちなしで公開値に合う。8MHzS との選択は
   [M201](M201_8801_mode_clock.md) で扱い、ここでは待ちの値だけを決める。
5. **PC-88VA の V2。** 1-b を vaeg で測り、公開値 14.54 秒と比べる。
6. **GVRAM の待ち。** 表の 2-a（BASIC の描画）と 2-b（マシン語の描画）は、
   プログラムが載っていない。フラッシングモードと DMA の有無による比だけを、
   M180 の値の参考にする。

## 決めておくこと

- mkIISR の V1S では、DMA を止めると M1 の待ちも消える。M209 で測った MA の
  V1S 4 MHz では、DMA 停止中も M1 に 1 が残った。機種の違いか測り方の
  違いかは分からない。MA の規則は M209 の実測のまま変えない。
- mkIISR〜MR と PC-8001mkIISR の値は公開値だけが根拠なので、`[INFERRED]` と
  記録する。
- vaeg の `TIME$` はホストの時刻なので、No Wait では比較に使えない。
  ゲストのクロック数で測る。資料のプログラムはリポジトリに入れず、
  同じ命令の比率を持つ合成プログラムか、机上の計算をテストに使う。
- 速さが変わるので、CPU で鳴らすビープの音程も変わる。PC-8001mkIISR の
  N、N80、N80SR は M210 で保守者が聴いて確かめたので、もう一度聴いて
  もらう。

## G215（人のゲート、案）

標準のゲートに加えて、PC-88VA 以外の上の表の各条件が公開値の 1% 以内に入ること、
PC-8001mkIISR と mkIISR V1S のゲームの速さと音に違和感がないこと。

## 実装（2026-12-31）

- PC-8001mkIISR は M1 の待ちなし、文字表示の DMA だけにした。
- PC-8801mkIISR〜MR の V1S は、文字を表示している間だけ M1 に 1 と、
  1 バイト 6 クロックの DMA。止まっていれば待ちなし。V1H と V2 は待ちなし。
- FH、MH、FA、FE、MA2、PC-98DO は、4 MHz も 8 MHz も MA と同じ待ちにした
  （メモリーウエイトの設定も効く）。資料の筆者の記述による `[INFERRED]`。
- FE2 と MC の 8 MHz は 8MHzH とみなして待ちなし、4 MHz は MA と同じ。
  8MHzS を選べるようにするのは [M201](M201_8801_mode_clock.md)。
- M180 の 27% と M181 の 16% は使う機種がなくなったので削除した。
- IN 40h の VRTC は、PC-8801 の全機種で文字表示の DMA と同じ時刻から返す。
- GVRAM の待ち（項目 6）は変えていない。

1-b と同じ命令を割り込み禁止で走らせ、ゲストのクロックで測った。PC-8801 系と
PC-8001 系の 12 条件はすべて公開値の 0.7% 以内。表は
[ウェイトの文書](../../modernization/pc8801-s-mode-waits.md#published-benchmark-m215)。

**PC-88VA の V2（項目 5）は 12.69 秒で、公開値 14.54 秒より 12.8% 速い。**
VA の費用表（M209）が測っていない命令の差で、原因は分かっていない。
この作業では変えていない。

ローカルの ctest は失敗 0。PC-8801 系と PC-8001 系の実機では測っていない。

## G215 の結果

**合格（保守者、2027-01-01、Windows 版 ed08b1c4、SHA-256
`471c85245998efa4a083c5d45b99820aeafd1d85b42e5aca3fffbb837a73104a`）。**

メディア／デモの回帰と画面の自動テスト: NOT_RUN（保守者の判断で省略、2027-01-01）。

## 公開

保守者の承認（2027-01-01）で、M215 までを
[Rel.20270101](https://github.com/nakatamaho/vaeg/releases/tag/rel-20270101) として
公開した。タグ `rel-20270101` は
[dfa9a298](https://github.com/nakatamaho/vaeg/commit/dfa9a2984237b7e2be41839b03b18ae9a71a14d9)。
Linux、Windows、macOS のパッケージは
[GitHub の実行](https://github.com/nakatamaho/vaeg/actions/runs/53047016010)で作った。
タグのコミットの件名に `[skip ci]` があると、タグの push ではリリースの処理が
始まらない。今回は同じワークフローを手動で始めた。

| パッケージ | SHA-256 |
|---|---|
| `vaeg-20270101-m215-windows-x64.zip` | `29ef5e0bd987f55ec25f7b8e76df599f3930d046bb016dd3fc469d4e612a1b2d` |
| `vaeg-20270101-m215-linux-x86_64.tar.gz` | `984edced1e7c6af1168dac5c71703c55bcac51e827ea756e3d766dadebd121a1` |
| `vaeg-20270101-m215-macos-arm64.tar.gz` | `d56d6b91e9279e1c066d14d648d1c333d2254678dea6718d30200edb4706e29d` |
