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

# M197 — 電源投入時のメイン RAM の模様と、リセットで RAM を残すこと

Status: **PLANNED; implementation NOT_STARTED; G197 human gate PENDING.**
Branch: `milestone/m197-poweron-ram`（未作成）; commit prefix `M197:`.

## 依頼（保守者、2026-12-06）

電源投入時のメモリの中身を実機に近づける。保守者の記憶では、PC-8801 は
`00 FF 00 FF ...` のように並び、PC-88VA は `00 ... 00 FF ... FF` が
32 バイトくらいずつ続いていた（未確認）。あわせて、リセットで RAM が
消えることも扱う。

## 現状（2026-12-06、main `55859967`）

- `pccore_reset()`（`machine/pccore.c`）は、電源投入でもリセットでも
  `ZeroMemory(mem, 0x110000)` でメイン RAM をすべて 00 にする。模様は
  作らない。
- 電源投入とリセットボタンの区別がない。実機ではリセットで DRAM の中身は
  ほぼ残るはずだが（未確認）、vaeg ではリセットのたびに消える。
- PC-8801 系の非 VA 機種の RAM、拡張 RAM、テキスト／グラフィック VRAM の
  初期値も、それぞれの初期化に従っていて、実機の値とは照らし合わせて
  いない。

## 範囲（案、着手時に確定）

1. 調査と測定: AGENTS の測定の決まりに沿った、合成データだけの
   MS-DOS 4.0 プローブ（`demos/` に置ける形）を作る。電源投入直後に
   BIOS と DOS が触らない領域をダンプして周期と位相を画面に出し、
   リセットだけをしてからもう一度ダンプする。機種は F000:FFFE の値で
   画面に出す。BIOS が起動時にどこまで RAM を書き換えるかもここで調べる。
   PC-8801 系は、可能な範囲で同じことを調べる。
2. 電源投入時の模様: 測定で決まった模様（機種ごと）でメイン RAM を埋める。
3. リセット: 電源投入とリセットを分け、リセットでは RAM を残す（測定で
   確かめたうえで）。GUI とコマンドラインで両方を選べるようにするかは
   着手時に決める。
4. 測定で決まらない部分は、今の 00 のままにして未確認と記録する。

## 互換と注意

- ステートファイルの形式は変えない。
- 自動 QA やセルフテストが 00 埋めを前提にしていないか確かめ、必要なら
  決まった模様を前提に直す。
- 実際の動作の誤りを直す変更になれば、`docs/modernization/bug-fixes.md`
  に記録する。

## G197（人のゲート、案）

標準のゲートに加えて、プローブを vaeg で動かして、電源投入直後のダンプが
決めた模様になり、リセット後にも中身が残ることを確かめる。
