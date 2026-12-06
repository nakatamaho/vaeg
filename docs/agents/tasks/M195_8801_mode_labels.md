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

# M195 — PC-8801 系のモード表記を機種に合わせて正規化する

Status: **PLANNED; implementation NOT_STARTED; G195 human gate PENDING.**
Branch: `milestone/m195-8801-modes`（未作成）; commit prefix `M195:`.

## 依頼（保守者、2026-12-06）

積み残しとして、PC-8801 系のモードの表記を機種どおりにする。

- PC-8801、PC-8801mkII: 「V1 S」と「N」ではなく、**V1、N**。
- PC-8801mkIISR、TR、FR、MR: **V1、V2、N**（S を付けない）。
- H/S の切り替えのある機種（FH 以降、PC-98DO、VA）は今の V1/V2 と S/H の
  表記のまま。

## 現状（2026-12-06、main `c0c681b5`）

- `sdl2/gui/gui.cpp` の `draw_extra_machine_start()`（M113）は、機種ごとに
  「V2 H」「V2 S」「V1 H」「V1 S」から選べるものを出す。H/S のない機種
  （`machine_table` の `high` = 0）でも「S」付きで出る。PC-8801／mkII は
  `v2` = 0 なので「V1 S」と「N」、mkIISR／TR／FR／MR は「V2 S」「V1 S」「N」。
- ステータス表示（`sdl2/machine_status.c`）は、H/S のない機種には S/H を
  付けていない。メニューとそろっていない。

## 範囲

- 拡張 ROM の機種メニューの起動の項目、ステータス表示、起動の記録の表示
  （`gui.cpp` の起動履歴など）、ほかに機種のモードを表示する所で、
  H/S のない機種は S/H を付けない。V1/V2 の有無も機種の表に従う。
- 表記の綴り（「V1 S」と「V1S」など）を一つにそろえるかは、着手時に
  保守者と決める。
- 内部の設定値（`v1v2_standard` など）、設定ファイルのキー、ステート
  ファイルは変えない。H/S のない機種は今までどおり S の扱いで動く。
  表示だけの変更。

## 確認

- selftest に、機種ごとのメニュー項目とステータスの表記の表を加える
  （PC-8801、mkII、mkIISR、FH、VA など）。一か所ずつ壊した版で安定した
  失敗コードが出ること。
- Linux のビルド、`--selftest` 全件、CTest、`tools/repo/*.py`。

## Gate

G195: 保守者が MinGW ビルドで、PC-8801／mkII のメニューとステータスが
V1・N、mkIISR／FR／MR が V1・V2・N、FH 以降と VA が今までどおりの表記で
あることを確かめる。起動したモードが前と変わらないこと、標準の確認。
