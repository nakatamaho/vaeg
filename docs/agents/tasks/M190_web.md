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

Status: **G190 PASSED (2026-12-03, build 7e8bf009); merged to `main` with `--no-ff` at [6482c4db](https://github.com/nakatamaho/vaeg/commit/6482c4dbe07d42cbc91f5ae524c67cfaf862db09).**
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

## 変更

- 同じコアと SDL_Renderer フロントエンドを `wasm` preset でビルドする。SDL2 は Emscripten ポートを使い、pthread は有効にしない。
- ASYNCIFY を選んだ。既存のループ、待ち処理、終了処理をコールバック用に分割せず、No Wait や高負荷でもブラウザに制御を返すための `SDL_Delay(0)` だけを Web 版のループに足した。スタックの退避・復元とタイマー待ちにより速度が下がり得る。等速比は未測定。
- ローカルページで選択したファイルを MEMFS の `/roms` に書き終えてから `--roms /roms` で起動する。再読込で選択は失われる。配信先と入力ディレクトリは別にする。

- 任意の FDD 選択欄は 1 つとし、ブラウザが返した順の先頭 2 枚を FDD1・FDD2 として起動前にファイル名で表示する。追加イメージ用に別の欄を設けず、3 枚目以降も `/disks` に置いて交換できる。ROM と同じ名前検査を使い、同一ディレクトリ内の同名ファイルは上書きしない。

## 確認

環境: `export TMPDIR=/home/maho/work/pc88va/tmp`。以下は終了値 0。

```sh
(source /home/maho/work/pc88va/emsdk/emsdk_env.sh >/dev/null && emcmake cmake --preset wasm && cmake --build --preset wasm -j8)
(source /home/maho/work/pc88va/emsdk/emsdk_env.sh >/dev/null && emcmake cmake --preset wasm -DVAEG_BUILD_TRACK=m190 && cmake --build --preset wasm -j8)
cmake --preset linux-ci-gcc && cmake --build --preset linux-ci-gcc -j8
(cd "$TMPDIR/m190/selftest" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy /home/maho/work/vaeg-m190/build/linux-ci-gcc/sdl2/vaeg --selftest)
ctest --test-dir build/linux-ci-gcc --output-on-failure -j8
python3 tools/repo/check_case.py
python3 tools/repo/check_encoding.py
python3 tools/repo/check_eol.py
python3 tools/repo/check_md_comments.py
python3 tools/qa/milestone_ids.py --audit
```

- `build/wasm/sdl2/`（実装 `7a7cc977`）: `index.html` 2,501 bytes、`vaeg.js` 162,083 bytes、`vaeg.wasm` 10,067,106 bytes。
- Linux selftest 成功。CTest は 174 成功、10 skip、1 disabled、失敗なし。初回の preset 一覧検査の失敗は、検査対象に `wasm` を加えて修正した。
- ブラウザでの動作・速度と MinGW 確認は G190 待ち。公開、push、merge はしていない。

### レビュー後の再確認

- `wasm` preset 自体は track を指定しない。このブランチの初期構成の既定値は `m183`。上記の候補ビルドの `m190` 表示は configure 時の明示指定による。
- レビュー修正後、上記の `tools/repo` の 4 検査と `milestone_ids.py --audit` を再実行（すべて終了値 0）。Linux 側の結果は修正前のもの。
- SDL2 ポートの固定セレクタに合わせてページ側も `#canvas` に統一した。上記の `-DVAEG_BUILD_TRACK=m190` 付き configure/build と `stat -c '%n %s' build/wasm/sdl2/{index.html,vaeg.js,vaeg.wasm}` は終了値 0。3 ファイルのサイズは上記と同じ。
- `build/wasm/sdl2` で SDK の Node 24.19.0 を使い、`vaeg.wasm` の NUL 終端文字列 `#canvas` と `vaeg.js` の `findEventTarget` 内の `querySelector(target)` を検査。生成 HTML の要素 ID を引く最小 DOM スタブでインラインスクリプトを実行し、`Module.canvas` と `document.querySelector('#canvas')` が同じ canvas 要素を指すことを確認した（`canvas selector OK`、終了値 0）。ブラウザでの表示・入力試験ではない。

### 最終確認（Claude Opus 5.5）

- 独立レビュー（別の pi のセッション）の指摘は 2 件。canvas のセレクタの
  不一致（blocker）は `9b10bc2a`、ビルドの区分の説明（nit）は `696bf1cb`
  で直した。デスクトップ版の動きを変える差分はない、という判断を
  差分を読んで確かめた（C 側の追加は `__EMSCRIPTEN__` の中だけ、
  OpenGL と librashader の経路は Linux／Windows の条件の中、HOSTDRV は
  Linux／Windows だけでビルドされる）。
- `91139680` で、ソースのマイルストーンを `M190-dev` にした。これで
  `wasm` の preset の既定の区分は `m190` になる（上の「既定値は `m183`」は
  それより前の状態）。
- `91139680` で、ツリーの外（`~/work/pc88va/tmp/m190/final-wasm`）に
  `wasm` をビルドし直した（終了値 0）。SDK の Node で
  `node vaeg.js --version` が `Rel.20261203 (m190, 91139680)`。
- `91139680` で、Linux `linux-ci-gcc` のビルド、`--selftest`、CTest
  （184 件中 184 件合格）、`tools/repo` の 4 検査、
  `milestone_ids.py --audit`、`upd9002_native_invariant.py --root .` は
  すべて終了値 0。
- このマシンにはブラウザがなく、ブラウザでの起動、表示、入力、音、速さは
  確かめていない。G190 で保守者が確かめる。

### FDD 選択追加後の確認

- 上記の `-DVAEG_BUILD_TRACK=m190` 付き configure/build と `stat` を再実行。終了値 0。`index.html` 3,402 bytes、`vaeg.js` 162,083 bytes、`vaeg.wasm` 10,067,106 bytes。
- `parse_media` は `none` または `MAX_PATH` 未満の非空パスを取る。生成 HTML の Start 処理を SDK Node 24.19.0 の最小 DOM・FS スタブで実行し、合成ファイル 0〜3 枚についてドライブ表示、書込先・内容、argv 配列を照合（4 ケース成功、終了値 0）。空白を含むパスも 1 引数で、3 枚目は保存のみ。実ブラウザ・ゲストの起動確認ではない。
- `sdl2/gui/gui.cpp` のコード確認: FDD ブラウザは通常ディレクトリを列挙し、Up と子ディレクトリ選択で MEMFS の `/` から `/disks` に到達できる。既定フィルタにない非表示属性でないファイルは全ファイル表示で選べる。D88 系・FDI・対応サイズの生イメージを対象とし、圧縮ファイルは事前に展開する。
- 上記 `tools/repo` の 4 検査と `milestone_ids.py --audit` を再実行（各終了値 0）。デスクトップコードに変更なし。

### FDD 選択欄のレビュー後の確認

- 上記の `-DVAEG_BUILD_TRACK=m190` 付き configure/build と `stat` を再実行（終了値 0）。`index.html` 3,776 bytes、`vaeg.js` 162,083 bytes、`vaeg.wasm` 10,067,106 bytes。
- 生成 HTML を SDK Node 24.19.0 と最小 DOM・FS スタブで検査（6 ケース、終了値 0）。0〜3 枚で表示・書込先・内容・argv を照合し、読込中と起動後は両入力欄が無効であることを確認。3 枚目が `.extra.img` の場合は理由を表示し、FS 変更や `callMain` 呼び出しの前に拒否して再選択できる。読込例外の場合は `callMain` を呼ばず両入力欄を再度有効にし、再試行には再読込を案内する。
- 上記のリポジトリ検査 5 件を再実行（各終了値 0）。ブラウザでの動作確認ではない。

### FDD の選択の最終確認（Claude Opus 5.5）

- `74cafb6c`（FDD の選択）を別の pi のセッションがレビューし、指摘は
  important 1 件（Start 後も選択欄が使える）と nit 1 件（`.` で始まる
  名前は vaeg の FDD メニューに出ない）。`42bb0cd9` と `17286f4c` で
  直したことを差分で確かめた。C のコードの変更はない。
- 最後のコミットで `wasm` をツリーの外にビルドし直し、
  `node vaeg.js --version` を確かめた。ブラウザでの OS の起動は
  G190 で保守者が確かめる。

### 圧縮 FDD 選択の確認

- Web では展開できないため、デスクトップの書庫判定にある `.zip`、`.7z`、`.lzh` と、単一ファイル圧縮の `.xz`（デスクトップ対応の `.d88.xz` 等を含む）、`.gz`、`.bz2`、`.zst`、`.lzma`、`.z` をファイル名末尾で区別なく検出する。選択変更時と Start 時の両方でファイル名と展開の案内を表示する。
- 上記の `-DVAEG_BUILD_TRACK=m190` 付き configure/build と `stat` を再実行（終了値 0）。`index.html` 4,164 bytes、`vaeg.js` 162,083 bytes、`vaeg.wasm` 10,067,106 bytes。
- SDK Node 24.19.0 の最小 DOM・FS スタブで生成 HTML を検査（終了値 0）。9 種の拡張子を大小文字を変えて 3 枚目に置き、選択時と Start 時の警告、FS 操作・起動呼出しがないこと、両入力と Start が有効なことを確認。それぞれ `.d88` を再選択すると警告が消え、正しい argv で起動処理を呼んだ。0〜3 枚、隠し名、読込例外の既存ケースも再確認した。実ブラウザでの試験ではない。
- 上記のリポジトリ検査 5 件を再実行（各終了値 0）。

### 圧縮ファイルを断る直しの最終確認（Claude Opus 5.5）

- `ca19978b` を別の pi のセッションがレビューし、blocker と important は
  なし。nit 2 件（非圧縮の raw イメージを `.z` と名付けた場合も断る、
  読み込みの例外のあとに選び直すと「reload to retry」の表示が消える）は、
  確かめるための版としては残す。vaeg が開くイメージの拡張子
  （`.d88`、`.88d`、`.98d`、`.dup`、`.fdi`、`.hdm`、`.img`、`.tfd`、
  `.xdf`、`.2hd`）とぶつからないことを確かめた。

### 保守者の試し（2026-12-03、Web 版 `0f866676`）

- 保守者が手元のブラウザ（`python3 -m http.server` で配った Web 版）で、
  ROM を選んで起動した。V3 で起動し、メニューのマウス操作ができた。
- FDD に PC-88VA のデモディスク（7z）を選ぶと FDD1 が空のまま起動した
  （Web 版は圧縮ファイルを開けない）。これを受けて `ca19978b` で、
  圧縮ファイルを Start の前に断るようにした。
- 展開したディスクで、PC-88VA のデモが動いた。PC-Engine 1.05 が
  VA モードで起動した。
- 音は鳴り、途切れはなかった。遅い感じはしないが、vaeg の FPS の表示は
  30〜40 だった（デスクトップ版では 55 前後）。原因は調べていない
  （積み残し）。

### ゲートの確認項目

- `wasm` の preset でビルドが通ること。
- Linux の `linux-ci-gcc` でビルド、`--selftest`、CTest が今までどおり
  通ること。リポジトリの検査（`tools/repo/check_*.py`）が通ること。
- 保守者がブラウザで ROM を選び、V3 で起動し、本体添付デモが動くこと。
  そのときの速さ（等速に対する割合）を記録する。

## Gate

G190: 保守者が手元のブラウザで Web 版を開き、ROM を選んで V3 で起動し、
本体添付デモが動くこと、速さを確かめる。デスクトップ版（MinGW ビルド）
が変わらないこと。

### G190 記録

- 2026-12-03: 保守者が **G190 合格** と判定。対象は
  `7e8bf0093c827eb59d800ca3d25d2030b42c52a9` の静的 MinGW ビルド
  （`vaeg.exe` SHA-256
  `d84f88d86432abb3fb0d74ca8cdd4bd83b162b1aff64bcf69229487ecd870bd8`、
  Linux の MinGW クロス、トラック `m190`）と、同じコミットの Web 版
  （zip SHA-256
  `03dc45d097d2f950e7c2840c815e63ce0d17f587336af61e3d394402e7422b06`）。
- 統合検査（2026-12-03、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
- 積み残し: Web 版の FPS の表示が 30〜40（デスクトップ版は 55 前後）。
  Web 版は圧縮ファイルを開けない。ROM とディスクはブラウザに残らない。
  GitHub Pages での公開は、保守者の判断で GitHub Actions による自動の
  公開として別のマイルストーンで行う。
