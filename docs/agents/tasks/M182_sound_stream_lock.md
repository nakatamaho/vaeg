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

# M182 — 音声スレッドとエミュレーションが音声バッファを同時に書き換える

Status: **G182 PASSED (2026-12-02, build 4ae91710); merged to `main` with `--no-ff` at [9ff4aa18](https://github.com/nakatamaho/vaeg/commit/9ff4aa18205c14c12398a26c1575311deb84c454).**
Branch: `milestone/m182-sprite`（`main` の `68bb0fd3` から）; commit prefix `M182:`。

## 症状（保守者の報告、2026-12-01）

保守者の報告（Issue #93）: 本体添付デモの玉が跳ねる場面でスプライトが時々化ける。
実行中にウィンドウを動かすと出ることがある。

## 原因（確認済みの部分）

- SDL 版のビルド（Linux、macOS、MinGW）は `SOUND_CRITICAL` を定義して
  いなかった。そのため `SNDCSEC_ENTER`/`SNDCSEC_LEAVE`（`sound/sndcsec.h`）
  は空のマクロで、音声のストリームにはロックがなかった。
- SDL の音声のコールバック（`sound_pcmlock`/`sound_pcmunlock`）と、
  エミュレーションのスレッドの `sound_sync`（`streamprepare`）が、
  `sndstream.ptr` と `sndstream.remain` を同時に書き換えていた。片方の
  更新が失われると `ptr` と `remain` が食い違い、次の生成がストリームの
  バッファの後ろのヒープを書き潰す。
- バッファが足りなくなると、コールバックは自分のスレッドで全部の音源
  （ymfm、PSG、ADPCM、ビープ、ドライブの音）を回していた
  （`streamprepare`）。さらに `soundcfg.lastclock` を、自分のスレッドから
  読んだ CPU のクロックにしていた。音源の状態は二つのスレッドから
  書かれていた。
- バッファが足りなくなるのは、メインループが止まったとき。Windows では
  ウィンドウを動かしている間がそれに当たる。

## 未確認

- 化けとの関係は示していない。メインループを止めるだけでは、ゲストの
  動き（玉の場面の前後の TVRAM への書き込みの時刻）は変わらなかった。
  ヒープが書き潰されて読み込んだデータが壊れる、という筋道は仮説で
  ある。Issue #93 は、保守者が修正後のビルドで確かめるまで開けておく。

## 修正

- `sdl2/compiler.h`: `SOUND_CRITICAL` と `SNDCSEC_PTHREAD` を定義した。
  `sound/sndcsec.h`、`sound/sndcsec.c`: `SNDCSEC_PTHREAD` のとき、どの
  プラットフォームでも POSIX のミューテックスを使う（MinGW では
  winpthread。コアに windows.h を持ち込まない）。
- `sound_create`: ロックを音声のデバイスを開く前に用意し、作成に失敗
  したら解放する。`sound_pacing_adjust`: ペースの値をロックの下で読む。
- `sound_pcmlock`: バッファが足りないときは無音で埋める
  （`streamfillsilence`、埋めたサンプルは数える）。音源を回すのは
  エミュレーションのスレッドだけで、ゲストの時刻で回す。コールバックは
  `soundcfg.lastclock` とビープのイベントに触れない。ペースの調整は
  埋めた量を見て、これまでどおりエミュレーションを速める。
- 聞こえ方の変化: バッファが足りない間（ウィンドウを動かしている間など）
  は無音になる。これまでは止まった状態の音が鳴り続けていた。

## 確認

- ThreadSanitizer のビルドで、ホストのメインループを止めて音声のバッファ
  不足を起こした実行: 競合の報告は修正前 228 件、修正後 0 件。修正前の
  別の実行で 1 回、セグメンテーション違反。
- selftest `sound-stream-lock`: `SNDCSEC` が排他のロックであること、
  バッファ不足を数えた無音で埋め、登録した音源を呼ばず、
  `soundcfg.lastclock` を動かさないこと。一か所ずつ壊した版で、
  `M182_SNDCSEC_EMPTY`、`M182_UNDERRUN_GENERATED`、
  `M182_UNDERRUN_NOT_SILENT`、`M182_UNDERRUN_NOT_FILLED` が出ることを
  確かめた。
- CTest 184/184（Linux、linux-ci-gcc）。`tools/repo/check_case.py`、
  `check_encoding.py`、`check_eol.py`、`check_md_comments.py` は合格。
  `clang_format.py` は、このマシンに `clang-format-mp-22` がないため
  走らせていない。

## Gate

G182: 保守者が MinGW ビルドで、デモの途中でウィンドウを動かしても
スプライトが化けないこと、ウィンドウを動かしている間の音が無音になる
ほかは音が変わらないことを確かめる。標準の確認。

### G182 記録

- 2026-12-02: 保守者が **G182 合格** と判定。対象は M182・M183・M184 を
  合わせた確認用コミット `4ae91710`（`98ba5c1d` に `1926b901` をマージ）の
  静的 MinGW ビルド（`vaeg.exe` SHA-256
  `d46b3ef367a3b04f300b9d86489b2e928630c12df0b61c51c4b93bc2d654ad9e`、
  Linux の MinGW クロス、トラック `m183`）。
- 統合検査（2026-12-02、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
