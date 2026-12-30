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

Status: **PLANNED; implementation NOT_STARTED; G215 human gate PENDING.**
Branch: `milestone/m215-sr-waits`（未作成）; commit prefix `M215:`.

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
