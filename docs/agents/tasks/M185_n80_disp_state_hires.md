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

# M185 — 24 kHz の PC-8801 でステートを保存できない（M144A_N80_DISP_STATE）

Status: **G185 PASSED (2026-12-02, build 7014a6cc); merged to `main` with `--no-ff` at [6d429f86](https://github.com/nakatamaho/vaeg/commit/6d429f86ff229d8033180d9ee069a2f076cdffe4).**
Branch: `milestone/m185-n80-disp-state-hires`（origin/main `a938d011` から）;
commit prefix `M185:`.

## 症状（保守者の報告、2026-12-02）

24 kHz のモニタの PC-8801 でステート（`slot0.sav`）を保存すると、
`M144A_N80_DISP_STATE` のエラーで保存できない。

## 原因（確認済み）

- 独立の uPD3301 の状態（`io/n80_crtc.c`）は、クロックの束縛を
  `hires = 0` に固定していた。保存は `pc88_display_state_encode` が
  `PC88_STATE_BINDING`（10）を返して失敗する。
- M180 から、PC-8801 は 24 kHz のモニタのとき CRTC を `hires = 1`
  （25 行 × 16 ラスタ）にする（`n80_crtc_sync_monitor`）。24 kHz では
  束縛と一致せず、保存できない。15 kHz では成功する。
- 再現: PC-8801 で `videova.crtmode` 0 は encode = 0、1 は encode = 10。

## 修正

- 保存は現在の `hires` を、読み込みは状態のフラグ（ビット 5）の `hires` を
  束縛にする。束縛するのは CRTC の水晶の周波数だけで、他の検査（水晶、
  コマンド、DMA など）は変えない。
- 読み込んだ後は、次のスライスで使っているモニタのプロファイルに
  `n80_crtc_sync_monitor` が合わせる。

## 確認

- selftest `88-disp-state-hires`: 15 kHz と 24 kHz の両方で、プロファイルの
  適用、保存、検証、他のプロファイルのデバイスへの読み込み（`hires` が
  戻る）、水晶の 1 ビットを変えた状態の拒否（`PC88_STATE_BINDING`、
  デバイスは変わらない）。負の確認の符号は `M185_DISP_STATE_24K_SAVE`、
  `M185_DISP_STATE_24K_LOAD`、`M185_DISP_STATE_HIRES_LOST`、
  `M185_DISP_STATE_CLOCK_ACCEPTED` ほか。修正前のコードでは
  `M185_DISP_STATE_24K_SAVE` で失敗することを確認した。
- `--selftest` 全件合格。

## 残り

- 読み込み後、次のスライスでモニタが違えば CRTC のカウンタが
  リセットされる（`upd3301_clock_configure`）。フレームの位相が
  1 フレーム分ずれるだけで、保存・読み込みの成否には関係しない。

## 同じマイルストーンでの追加（保守者の指示）

- サウンドメニューに「テープ音」のオン/オフを追加した（`np2cfg.CMTSND`、
  ini キー `Tape_Snd`、既定はオン）。
- ステート読み込み後に BEEP が欠け、音程が狂う不具合を修正した。経緯と
  原因は `docs/modernization/bug-fixes.md` の M185 の項を参照。

## マージ前の確認（AGENTS.md）

- 媒体/デモ回帰: NOT_RUN / maintainer opted out（保守者が省略を指示）。
- 画面の自動テスト（提示、ウィンドウ、全画面、基準画像との比較）:
  NOT_RUN / maintainer opted out（同上）。

## Gate

G185: 保守者が MinGW ビルドで、24 kHz の PC-8801 でステートを保存し、
読み込めること。15 kHz の PC-8801、PC-8001 系、VA が変わらないこと、
標準の確認。

### G185 記録

- 2026-12-02: 保守者が **G185 合格** と判定。確認したビルドは `7014a6cc`
  （静的 MinGW、Linux のクロス、トラック `m185`、`vaeg.exe` SHA-256
  `b79afba946997c095f40398bcdee8f9bd8cf9e37d88d3b06bea2693d02d5e204`）。
  それ以降のコミットは文書のみ。
- 統合検査（2026-12-02、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
