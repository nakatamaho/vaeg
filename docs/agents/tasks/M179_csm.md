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

# M179 — CSM モードの音が低い（ymfm）、NP2 で CSM が鳴らない

Status: **G179 PASSED (2026-12-01, build 1db54c57); merged into main.**
Branch: `milestone/m179-csm`（origin/main `3db39c29` から）; commit prefix
`M179:`.

## 症状（保守者の報告、2026-11-29）

- FM の方式が ymfm のとき、CSM モードで鳴らす声が低く聞こえる。
  VA・VA2 のどちらでも。
- FM の方式が NP2 のとき、CSM モードの音が鳴らない。

## 原因（確認済み）

CSM モード（レジスタ 27h のビット 7-6 = 10）では、タイマー A があふれる
たびに ch3 の 4 スロットが 1 サンプルだけキーオンされ、その繰り返しが声の
高さになる。

- ymfm: タイマー A のあふれは CPU の時刻で起きるが、音はまとめて（1 フレーム
  前後ごと、レジスタの書き込み時）作られる。あふれの前に音を作っていな
  かったため、1 回の生成の間に起きた 2 回目以降のキーオンが 1 回にまとまり、
  消えていた。
- NP2: タイマー A のあふれを ymfm にしか渡しておらず、NP2 の音源には CSM の
  キーオンがなかった。

## 修正

- `sound/fmtimer.c`: CSM モードでタイマー A があふれたとき、キーオンの前に
  `sound_sync()` でその時刻まで音を作る。
- `sound/opngenc.c`、`sound/opngeng.c`: NP2 の音源に CSM を足す。あふれで
  ch3 の 4 スロットをキーオンし、1 ステップ作ったあとレジスタ 28h の状態
  （押されていないスロットはキーオフ）に戻す。NP2 方式のときだけ。

## 確認

- 修正前後で CSM のキーオンを数える一時的な計測（音をすべて作る条件）:
  修正前は約 6 回に 1 回がまとまって消えていた。修正後は 0 回。
- CTest 179/179。selftest `np2-csm`: CSM モードのあふれで ch3 がキーオンし、1 ステップ後に
  キーオフ、CSM でないときはキーオンしない。
- 未確認: 耳での確認（G179）。

## Gate

G179: 保守者が MinGW ビルドで、ymfm と NP2 の両方で CSM の声（症状の
あったソフトの最初の声）が正しい高さで鳴ることを、VA と VA2 で確かめる。
ほかの音が変わらないこと、標準の確認。

### G179 記録

- 2026-12-01: 保守者が **G179 合格** と判定。対象は
  `1db54c5766dc78b4b445c71695e427c1c72daae1` の静的 MinGW ビルド
  （`vaeg.exe` SHA-256
  `6d441888c35e9d81cdd260c9c5f4824e8888adfb7eedc1b7010b0d9766d57494`、
  Linux の MinGW クロス、トラック `m179`）。
- 統合検査（2026-12-01、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
