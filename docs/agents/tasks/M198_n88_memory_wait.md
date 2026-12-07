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

# M198 — PC-8801 FH 以降のメモリーウエイト設定（調査と配線）

Status: **IN PROGRESS; G198 human gate PENDING.**
Branch: `milestone/m198-memory-wait`; commit prefix `M198:`.

## 依頼（保守者、2026-12-07）

PC-8801MA の初期設定には、立ち上げモード、1 行の文字数、1 画面の行数、
システムの立ち上げ、内蔵 FDD I/F と並んで「メモリーウエイト ON／OFF」が
ある。S/H のモードやクロックとは別の設定である。

保守者の決定: M198 は調査と配線まで。計測と待ちの数値は
`docs/agents/plans/z80-accuracy-wait-plan.md`（M192 のブランチ
`milestone/m192-z80diag` にある計画）のフェーズ B
（B1 の計測、B2 の MA のモデル）で扱う。

## 範囲

1. 調査: FH 以降のどの機種にメモリーウエイトの項目があるか、ゲストから
   見えるか（ポート、設定の保存場所）を資料で調べ、出典とともに記録する。
   わからないことは未確認と書く。
2. 配線: 機種ごとのメモリーウエイト設定（ON/OFF）を作り、VA 以外の機種の
   バスの待ちの経路（`cpu/upd9002_upd70008.cpp` の `BusWaitsApply`、
   `io/n80_crtc.c`）から読めるようにする。モード（V1S/V1H/V2/N）や
   クロック（4/8 MHz）とは別にし、機種の設定と一緒に保存する。
   B2 が数値を入れるまで、速さは変わらない。

## 範囲外

- 計測と待ちの数値（フェーズ B）。
- M195 のモード表記（表示だけ）。

## G198（人のゲート、案）

標準のゲートに加えて、設定を切り替えて保存・再読み込みでき、PC-8801 系と
VA の速さが変わらないことを確かめる。
