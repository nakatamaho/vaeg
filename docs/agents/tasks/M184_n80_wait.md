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

# M184 — PC-8001 モードにも PC-8801 無印のウェイトモデルを入れる

Status: **実装済み、G184 待ち。**
Branch: `milestone/m184-n80-wait`（origin/main `68bb0fd3` から）; commit prefix
`M184:`.

## 依頼（保守者、2026-12-02）

PC-8801 無印のウェイトモデル（M180/M181）を、なるべく PC-8001 モードにも
入れる。PC-8801 モードで N-BASIC に移った場合と、PC-8001 モードで起動した
場合は同じ挙動のはず（15 kHz／24 kHz の違いを除く）。

## 変更

- `cpu/upd9002_upd70008.cpp`: `BusStall` と `GvramWait` が共通の
  `BusWaitsApply` を使う。PC-8001 系は独立の CRTC 経路（`n80_crtc_active()`、
  mkII／SR）のとき、PC-8801 系は VA でなく S のときにかける。
  PC-8001 系には H/S がなく 4 MHz なので、S の判定はしない。
- 同じ 27%／16% のバスの待ち、GVRAM の待ち、15 kHz のフレームを使う。
- 素の PC-8001（model 0）は独立の CRTC 経路がまだなく、かけない。

## 確認

- selftest `88-bus-share` に PC-8001mkII の 1 フレーム 27%
  （`M184_BUS_PC8001_FRAME_SHARE`）と model 0 が 0
  （`M184_BUS_PC8001_PLAIN_CHARGED`）を追加。`--selftest` 全件合格。
- 実機での測定はない（M180 と同じ値）。

## Gate

G184: 保守者が MinGW ビルドで、PC-8001mkII/SR の N モードで Beep や
CPU ループの速さが、PC-8801 の N-BASIC と同じに感じられることを確かめる。
PC-8801（S／H）、VA が変わらないこと、標準の確認。
