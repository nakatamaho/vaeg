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

# M190 — Web 版（Emscripten）が動くかを確かめる

Status: **IN PROGRESS; G190 human gate PENDING.**
Branch: `milestone/m190-web`（origin/main `c1335319` から）; commit prefix
`M190:`.

## 依頼（保守者、2026-12-03）

vaeg をブラウザで動かせるかを確かめる。別のツリーに分けず、今のツリーに
ビルド先を 1 つ加える形にし、デスクトップ版との差（保守の手間）を
小さく保つ。公開はしない。手元で `python3 -m http.server` で配り、
ブラウザで開いて確かめる。

## 役割

- 実装: pi（`openai-codex/gpt-6.2-astra`、thinking medium）。
- レビュー: 別の pi のセッション（同じモデル）。
- 最終確認: Claude Opus 5.5。

## 範囲

- Emscripten 7.0.0（emsdk、`~/work/pc88va/emsdk`、ツリーの外）で
  ビルドする CMake の preset `wasm` を加える。SDL2 は Emscripten の
  ポート（`-sUSE_SDL=2`）。
- Web 版では OFF: librashader、録画（FFmpeg、MP4）、アーカイブの
  ドロップ（LibArchive）、HOSTDRV、テスト。OpenGL の経路は使わず
  `SDL_Renderer` の経路を使う。スレッドは使わない。
- メインループ: デスクトップ版のコードの差をいちばん小さくする方法を
  選ぶ（ASYNCIFY で今の `while` と `SDL_Delay` を生かす、または
  1 フレーム分を関数に分けて `emscripten_set_main_loop` から呼ぶ）。
  選んだ理由と、速さへの影響をこのファイルに書く。
- ROM: 利用者がブラウザで自分の ROM ファイルを選び、vaeg が読む場所
  （MEMFS）に置いてから起動する。ROM やディスクの中身はビルドにも
  配るファイルにも入れない。IndexedDB での保存は、この段階では任意。
- 出力: `index.html`、`vaeg.js`、`vaeg.wasm`。
- Emscripten 以外のビルド（Linux、MinGW、macOS）の動きは変えない。

## 範囲の外

- 公開（GitHub Pages など）、CI のジョブ、CRT シェーダー、録画、
  HOSTDRV、スレッド、スマートフォン向けの操作。

## 確認

- `wasm` の preset でビルドが通ること。
- Linux の `linux-ci-gcc` でビルド、`--selftest`、CTest が今までどおり
  通ること。リポジトリの検査（`tools/repo/check_*.py`）が通ること。
- 保守者がブラウザで ROM を選び、V3 で起動し、本体添付デモが動くこと。
  そのときの速さ（等速に対する割合）を記録する。

## Gate

G190: 保守者が手元のブラウザで Web 版を開き、ROM を選んで V3 で起動し、
本体添付デモが動くこと、速さを確かめる。デスクトップ版（MinGW ビルド）
が変わらないこと。
