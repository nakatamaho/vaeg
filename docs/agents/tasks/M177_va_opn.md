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

# M177 — VA の OPN モードで OPNA と誤認される

Status: **G177 human gate PASSED (2026-11-29); integration campaigns NOT_RUN (maintainer opted out); merged into main.**
Branch: `milestone/m177-va-opn`（origin/main `272a07a7` から）; commit prefix
`M177:`.

## 症状

FM 音源ボードを OPN（PC-88VA の YM2203）にしたとき、

- 割り当てられた効果音の一部が鳴らないソフトがある；
- 起動の途中でハングするソフトがある（OPN で動くとされているもの）。

## 原因（確認済み）

OPN でも、ポート 45h で FM のレジスタを読むと書いた値が返り、レジスタ
FFh には fmboard_reset が入れる 01h（YM2608 の ID）が返っていた。OPNA を
探すソフトは OPNA があると判断し、

- OPNA にしかないリズム音源（レジスタ 10h〜1Ch）に効果音を出して、鳴らない；
- OPNA の後半のポート 46h の状態を待ち続ける。OPN の構成ではポート 46h が
  つながっていないので FFh（書き込み中）が返り続け、ハングする。

## 修正

OPN の構成では、ポート 45h でレジスタ 10h〜FFh を読むと 00h を返す
（YM2203 には読める FM レジスタも ID もない）。OPNA の構成は変えない。

## 確認

- CTest 179/179。selftest `va-opn-id`: OPN でレジスタ FFh・10h・B0h が 00h、SSG の
  レジスタは読み戻せる、OPNA でレジスタ FFh が 01h。修正前の動作では
  `va-opn-id` で失敗する。
- 提供されたソフト 2 本（R-TYPE（NEC）、Voltige Aérienne v1.11）を vaeg の
  OPN 構成で動かし、修正前は前者がリズム音源のレジスタに書き、後者がポート
  46h を待ち続けて止まること、修正後は前者が SSG を使い、後者がタイトル画面
  まで進むことを確かめた。

## Gate

G177: 保守者が MinGW ビルドで、OPN の構成で症状のあったソフトを動かし、
効果音が鳴ること・ハングしないことを確かめる。あわせて OPNA の構成で
これまでどおり鳴ること、標準の確認（V3 で起動、同梱デモ、OS の起動）。

### G177 記録

- 2026-11-29: 保守者が **G177 合格** と判定。対象は
  `7b2a821c443dae2eea0b473a13d7630ff3bdd78c` の静的 MinGW ビルド
  （`vaeg.exe` SHA-256
  `af956c02cc0477b56f7072fac8a15e88cee929b1560af86305780a738069cf5f`、
  Linux の MinGW クロス、トラック `m177`）。
- 統合検査（2026-11-29、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
- 合格後、マージ前に保守者の指示で、ビルドに宣言する元のマイルストーンを
  `M173-dev` から `M177-dev` に直した（`cmake/release_identity.cmake`、表示用の
  情報だけ。リリース識別のテスト 4 件合格）。
