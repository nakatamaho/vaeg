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

# M178 — TSP・CPU・SGP のスプライトデモ（ベンチマークを兼ねる）

Status: **G178 human gate PASSED (2026-11-29); integration campaigns NOT_RUN (maintainer opted out); merged into main.**
Branch: `milestone/m178-sprite-demo`（origin/main `3db39c29` から）; commit
prefix `M178:`.

## 目標（保守者の依頼、2026-11-29）

TSP のハードウェアスプライト、CPU のソフトウェアスプライト、SGP の
スプライトを比べられるデモを、ベンチマークを兼ねて MS-DOS 4.0 用に作る。

- 画面 320x224・320x200、16・256・65536 色。
- 大きさ 8x8・16x16・32x32・64x64。
- キャラクタと文字がいろいろな動きをする。
- ダブルバッファのありなし、FPS の表示。
- カーソル↑で物体を増やし、↓で減らす。
- 1 フレームの予算（VRTC 間のクロックに対して何クロック使ったか）を
  出す。シューティング風の場面（16x16 の編隊）も 1 キーで出す。

## 作るもの

`demos/sprite-demo/`（[README](../../../demos/sprite-demo/README.md)）:
`SPRDEMO.COM`（`sprdemo.asm`、`video.inc`）、`gen_data.py`（合成データ。
`demos/sprite-bench` のキャラクタとフォントを使い、文字の 16x16 画像を
足す）、`build.sh`（MS-DOS 4.0 のディスクも作る）。

方式（M キー）: TSP（31 個まで）、CPU（コンパイル済みスプライト）、SGP
（1 フレーム 1 リスト）、MIX（SGP と CPU で半分ずつ）、HYB（最初の 31 個を
TSP、残りを CPU。16 色のみ。保守者の追加依頼、2026-11-29）。V で画面、Z で大き
さ、D でダブルバッファ、P で動き、T で文字、G でシューティング風の場面。

## 確認

- vaeg（VA2、15 kHz）で、5 方式、6 画面、4 大きさ、ダブルバッファの
  ありなし、動き、G、↑↓、ESC で MS-DOS に戻ることを画面で確かめた。
- TSP を使うと 224 ラインで左下に青い縦線が出た（BIOS のテキストより下の
  行）。TSP を使う間テキストの属性を透明にして消えた。
- 未確認: 実機での動作。

## Gate

G178: 保守者が MinGW ビルドの vaeg（と、できれば実機）でデモを動かし、
方式・画面・大きさ・ダブルバッファ・動き・↑↓・FPS と予算の表示を
確かめる。標準の確認（V3 で起動、同梱デモ、OS の起動）。

### G178 記録

- 2026-11-29: 保守者が **G178 合格** と判定（5 方式・6 画面・4 サイズ・
  ダブルバッファのありなし・動き・↑↓・FPS と予算の表示）。対象は
  `5ce3e6fe4fd05cd1c7128e41287b74823f177a04` の静的 MinGW ビルド
  （`vaeg.exe` SHA-256
  `377a8ffa257ce3ef53520bee504427c4c06bbfd1d091367e37eb031ac57bbeda`）。
  保守者の所見: VA（初代）は遅い（README の「On the PC-88VA」）。
- 合格後、保守者の指示で配布ディスク `sprite-demo-msdos4.d88.xz` を
  `build-d88.py`（時刻固定・内容検査・xz の照合、`--check` で再現を確認）
  で作って同梱した。
- 統合検査（2026-11-30、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
