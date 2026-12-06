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

# M191 — Web 版を GitHub Pages に自動で公開する

Status: **DONE — G191 PASSED (2026-12-06, build 734d269d); both campaigns closed (presenter OCR and reference approval deferred by the maintainer); merged into main as 1fbf7f69 and deployed.**
Branch: `milestone/m191-pages`（origin/main `11028b7f` から）; commit prefix
`M191:`.

## 依頼（保守者、2026-12-03）

M190 の Web 版を、main に push するたびに GitHub Actions でビルドし、
GitHub Pages（`https://nakatamaho.github.io/vaeg/`）に公開する。
リポジトリは公開なので、Pages は無料で使える。

## 役割

- 実装: pi（`openai-codex/gpt-6.2-astra`、thinking medium）。
- レビュー: 別の pi のセッション（同じモデル）。
- 最終確認: Claude Opus 5.5。

## 範囲

- `.github/workflows/` に Pages 用のワークフローを 1 つ加える。
  - main への push と手動実行（`workflow_dispatch`）で動く。ほかの
    ブランチへの push では、ビルドだけをして公開しない（G191 の前に
    ブランチで確かめられるように）。
  - Emscripten は M190 と同じ 7.0.0 に固定する。毎回の取得を減らすために
    キャッシュしてよい。
  - `wasm` の preset で、トラック `main` でビルドする（main の
    場合）。公開するのは `index.html`、`vaeg.js`、`vaeg.wasm` と、
    下のライセンスの表示だけ。
  - 公式の `actions/configure-pages`、`actions/upload-pages-artifact`、
    `actions/deploy-pages` を使う。権限は必要なものだけ
    （`pages: write`、`id-token: write`、`contents: read`）。
    同時に走らないよう `concurrency` を付ける。アクションの指定の
    仕方は、リポジトリのほかのワークフローに合わせる。
- 公開するページに、Web 版に含まれる第三者のコード（SDL2、Dear ImGui、
  ほか Web 版にリンクされるもの）のライセンスの表示を付ける。デスクトップ
  版の `cmake/third_party_licenses.cmake` を使い回せるなら使う。
- ページに、リリースではないこと（main の開発中のビルド）、ROM と
  ディスクは利用者が自分で選び、どこにも送られないことを短く書く。
- 局所的な H.264/AAC エンコーダなどの CI の決まり（AGENTS.md）を守る。
  Web 版はもともと録画を含まない。
- BUILD.md に、公開の仕組みと、Pages の設定（Source を
  GitHub Actions にする）を書く。

## 範囲の外

- ROM、ディスク、配れないファイルを置くこと。デモディスクの同梱。
- Web 版の機能の追加（保存、圧縮ファイル、速さ）。
- 正式なリリース。

## 変更

- ブランチへの push と手動実行で `wasm` をビルドし、空の `build/pages` に許可した 4 ファイルだけを置く。初版の SDK キャッシュは独立レビュー後に廃止した（下記）。main だけでトラックを明示し、公開ジョブを許す。ビルドジョブに公開権限はない。
- Web のライセンス表示は既存の CMake の通知一覧から作り、SoftFloat、Emscripten とランタイムの通知を加えた。配信用には SDL2 ポート内の追加の通知も収録する。ページから通知を開ける。

## 確認

初回は実装担当 pi が手元で `3d0c078d` の main 向け設定を確認した。下記の最終実行は各終了値 0。`actionlint` はなく、YAML の構文解析とトリガー・権限・ジョブ条件の読合せを行った。

```sh
export TMPDIR=/home/maho/work/pc88va/tmp RUNNER_TEMP=/home/maho/work/pc88va GITHUB_REF=refs/heads/main
python3 -c 'import yaml; yaml.compose(open(".github/workflows/pages.yml"))'
python3 -c 'import yaml; print(next(s["run"] for s in yaml.safe_load(open(".github/workflows/pages.yml"))["jobs"]["build"]["steps"] if s.get("name") == "Build and stage the site"))' > "$TMPDIR/m191/site.sh"
bash -ec 'source /home/maho/work/pc88va/emsdk/emsdk_env.sh >/dev/null && source "$TMPDIR/m191/site.sh"'
bash -c 'source /home/maho/work/pc88va/emsdk/emsdk_env.sh >/dev/null && node build/pages/vaeg.js --version'
python3 tools/repo/check_case.py
python3 tools/repo/check_encoding.py
python3 tools/repo/check_eol.py
python3 tools/repo/check_md_comments.py
python3 tools/qa/milestone_ids.py --audit
python3 tools/qa/upd9002_native_invariant.py --root .
python3 tools/release/check-recording-release.py
python3 tests/frontend/recording/test_mp4_policy.py
python3 tests/frontend/recording/test_release_recording.py
python3 tests/frontend/test_third_party_licenses.py
```

- ローカルの SDK でワークフローのビルド・配置ステップを実行。最初の再実行はコマンドの時間制限でリンク中断、同じステップを再実行して成功。`--version` は `Rel.20261203 (main, 3d0c078d)`。
- `build/pages/` の全エントリを照合: `index.html`、`vaeg.js`、`vaeg.wasm`、`notices.txt` の通常ファイルのみ。通知に SDL2 ポートの追加表示あり。
- 以下はゲートの確認項目。ホストの CI、実ブラウザでの動作、Pages の設定と公開は未確認。

- ワークフローを手元で読める限り確かめる（`actionlint` が使えれば使う）。
  手元で、ワークフローと同じ手順の `wasm` のビルドが通ること。
- リポジトリの検査（`tools/repo/check_*.py`、`milestone_ids.py --audit`、
  ほか CI の preset の検査）が通ること。
- ブランチに push して、ビルドだけのジョブが GitHub で通ること
  （ホストの CI は最後に 1 回だけ）。

### 独立レビュー後の変更と確認

- 別セッションのレビュー担当が初版（実装 `3d0c078d`、記録 `a679c471`）を確認し、main 判定、SDK の固定とキャッシュ、フォントの通知漏れ、検査記録を指摘した。以下はレビュー担当の結果ではなく、実装担当 pi が修正後の `a944e873` で実行したローカル検査である。
- `82ef942e`: ProggyClean・ProggyForever の MIT 通知を Web とデスクトップの共通一覧に追加。生成した About 用ヘッダと配置した `notices.txt` の両方に通知全文があることを照合した。
- `011cfc8e`: ビルドジョブが Bash で ref を厳密に一度だけ比較し、同じ結果をトラック選択と公開条件に渡す。公開ジョブだけを `pages-deploy` で直列化する。環境のブランチ制限は保守者が設定する。
- `a944e873`: Actions は毎回 emsdk の固定コミットを取得し、HEAD が一致してから 7.0.0 を導入する。全ブランチで SDK キャッシュなし。手元では既存の SDK 7.0.0 でビルドし、固定 SHA の fetch・checkout・HEAD 照合は別途ローカルの Git オブジェクトから確認した。ホスト上の取得・導入を試した結果ではない。
- YAML を PyYAML で解析し、両ジョブの条件・権限・concurrency を読んだ。YAML から分類ステップを抽出し、`push` と `workflow_dispatch` のそれぞれで `refs/heads/main`、`refs/heads/Main`、`refs/heads/topic/test` を入力。6 ケースとも期待値と一致（各イベントで小文字の main のみ true）。
- 上記と同じ方法で `Build and stage the site` を抽出し、`IS_MAIN=true` で実行（終了値 0）。配置先は上記の 4 ファイルのみ。`--version` は `Rel.20261203 (main, a944e873)`。
- 上記の Python 検査を再実行し、encoding と EOL にはそれぞれ `python3 tools/repo/check_encoding.py --expect utf8`、`python3 tools/repo/check_eol.py --enforce` を使用した。すべて終了値 0。

```sh
export TMPDIR=/home/maho/work/pc88va/tmp
cmake --preset linux-ci-gcc && cmake --build --preset linux-ci-gcc -j8
(cd "$TMPDIR/m191/fix/selftest" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy /home/maho/work/vaeg-m191/build/linux-ci-gcc/sdl2/vaeg --selftest)
ctest --test-dir build/linux-ci-gcc --output-on-failure -j8
```

Linux の configure・ビルド・selftest・CTest は各終了値 0。CTest は 174 成功、10 skip、1 disabled、失敗なし。ブラウザ・ホストの検査と G191 は未実施。

### Web 版の HiDPI

- 4K で UI が小さいという指摘を受け、実装担当 pi が SDL2 2.32.10 の Emscripten ポートと Dear ImGui バックエンドを調べた。`scrnmng_create` の `SDL_WINDOW_ALLOW_HIGHDPI` により、ポートは `SDL_GetWindowSize` の論理寸法 × DPR で canvas の backing を確保する。`SDL_GL_GetDrawableSize` はこのポートではピクセル寸法を返す。vaeg の Web 表示には GL presenter ではなく SDL_Renderer を使い、ゲストの既定 Fit は `SDL_GetRendererOutputSize` と論理／出力比で換算した余白から描画領域を求める。
- Windows では `np2.c` の per-monitor DPI ヒントと、`gui.cpp` の表示倍率 ÷ framebuffer 倍率を使う。`ui_scale` はスタイル寸法・16 単位の基準フォントに効く。Web では Windows の DPI 判定は通らず、自動の論理倍率は 1。これは CSS ピクセルで配置するには正しい。問題は、ImGui が SDL 出力／ウィンドウ寸法から `FramebufferScale` を得ても、SDLRenderer2 が頂点を拡大せず `SDL_RenderGeometryRaw` に渡すこと。renderer の scale が 1 なら DPR 2 の 16 論理単位が 32 ではなく 16 backing ピクセルになる。クリップだけ拡大しても直らない。
- `88d95fb6`: Web だけ ImGui 描画の間 renderer に framebuffer 倍率を指定し復元する。フォントの rasterizer density は既存の ImGui に任せ、論理フォントや入力に DPR を二重適用しない。SDL はマウスの CSS 座標を各軸で「論理ウィンドウ寸法 ÷ 実表示 CSS 寸法」倍する。ゲスト座標の変換は従来どおり。ページは backing を書き換えず、幅の上限を backing 幅 ÷ DPR として、縦横比を保ったまま操作欄の下の空間に収める。等倍～4倍の論理寸法は SDL が決める。
- 実装担当 pi、対象 `88d95fb6`。SDK 7.0.0 で `emcmake cmake --preset wasm -DVAEG_BUILD_TRACK=m191 -DVAEG_ENABLE_LOCAL_MP4_ENCODERS=OFF && cmake --build --preset wasm -j8` が終了値 0。配置した版の `--version` は `Rel.20261203 (m191, 88d95fb6)`。SDK Node で生成 HTML のインラインスクリプトを DOM スタブに読み込み、DPR 1・1.5・2・3 × 等倍～4倍の 16 ケースで幅上限と backing 幅の不変を確認（終了値 0）。CSS レイアウト・ラスタライズ・入力を測ったものではない。
- 同じコミットで上記 Linux configure/build、ダミー SDL の `--selftest`（作業場所は `$TMPDIR/m191/hidpi/selftest`）、CTest を再実行。各終了値 0、174 成功・10 skip・1 disabled。上記の Python 検査（encoding/EOL は厳格モード）も各終了値 0。
- 独立レビュー後の修正 `758e7a94`。`scrnmng_present_begin` は出力全体の座標でゲストの転送先矩形を指定し、画面効果用の clip は末尾で解除する。SDL オーバーレイも独自の viewport を残さない。従って ImGui の後は全出力・clip 無効が前提。SDLRenderer2 は描画後に clip を戻すが、viewport は一時倍率の整数座標で保存・復元する。SDL 2.32.10 の演算を Python の単精度倍率と `floor` で確認したところ、論理幅 641／出力幅 961 では保存幅 640、復元後のピクセル幅 959。Web だけ旧倍率に戻した直後に `SDL_RenderSetViewport(renderer, nullptr)` で SDL に出力寸法を取り直させる。これなら右端・下端を丸めた寸法が次のフレームに残らない。
- 実装担当 pi が `758e7a94` で上記 wasm configure/build と Python 検査（encoding/EOL は厳格モード）を再実行、各終了値 0。SDK Node の `--version` は `Rel.20261203 (m191, 758e7a94)`。丸めの計算確認は実ブラウザでの描画検査ではない。
- 実ブラウザは **NOT_RUN**。開いたメニューに各項目の文字が表示されること、ステータスバーがゲスト画面の中央を横切らず下に収まることも確認する。保守者は DPR 1 と 2（可能なら 1.5 と 3）で、同じブラウザ倍率・十分な CSS 空間を使い、等倍のゲスト画面とメニュー・ステータス文字の見かけの大きさと鮮明さ、メニュー両端・フッターのクリック位置を比較する。2倍選択で空間があれば拡大すること、狭くしたときに縦横比・当たり判定を保ち横にも下にもはみ出さないこと、ウィンドウを広げ直すと戻ることを確認する。4K という解像度だけでは実機の DPR・設定は断定できない。

### Web の通知の文字化け

- 初版の `notices.txt` は UTF-8 でも、charset なしの `text/plain` として配信すると日本語が文字化けした。`f0b60e65` 以降は Web ビルド中に CMake が通知をまとめる。SDL2 ポートが展開された後、HIDAPI と yuv2rgb の通知も加えてから全文を HTML エスケープする。ページの先頭に UTF-8 の meta 宣言を置き、通知は `pre` にそのまま表示する。デスクトップ側の通知は変えない。
- 同じ内容を二重に配布しないため、テキストはビルド中間物に限る。ローカルでも Pages でもリンク先は `notices.html`。この節より前の `notices.txt` の配置記録は修正前の結果である。
- 実装担当 pi が `f0b60e65` でワークフローからビルド・配置ステップを抽出し、ローカルの emsdk 7.0.0、`IS_MAIN=false` で実行（終了値 0）。配置先の全内容は `index.html`、`vaeg.js`、`vaeg.wasm`、`notices.html` の4ファイル。通知 HTML は 125099 bytes。
- 配置物のリンク、冒頭の charset、`pre` 内の全文と独立にエスケープした期待値の一致を Python で照合（終了値 0）。`&lt;`、`&gt;`、`&amp;`、ProggyClean、ProggyForever、SDL2 ポートの通知2件を含む。復号して UTF-8 に戻した本文に `LICENSES/legacy-vaeg.txt` 全体がバイト単位で一致した。
- `75ee5f70` の `python3 tests/frontend/test_third_party_licenses.py` は3件成功。日本語・既存の実体参照・終了タグを含む入力もリテラルのままになることを検査した。上記のリポジトリ検査（encoding/EOL は厳格モード）と workflow/preset 関連検査も終了値 0。ホスト CI・実ブラウザは未実施。

### Windows の通知 HTML の改行

`test_web_notice_encoding` は UTF-8 の厳密な復号後、CRLF だけを LF にそろえて比較する。Linux で CRLF 入力を CMake に渡すと `file(READ)` 経由の本文は LF になり、出力を Windows 相当の CRLF に変換してもヘッダと `<pre>` 本文の検査は通った。不正な `\r\r\n` を本文に挿入した場合は失敗した。通知テストは3件成功、上記のリポジトリ検査（encoding/EOL は厳格モード）も終了値 0。Windows ジョブは再実行していない。

## Gate

G191: ブランチでのビルドのジョブが通り、その成果物を保守者が手元で
開いて動くこと。main へのマージのあと、公開のジョブが通り、
`https://nakatamaho.github.io/vaeg/` で Web 版が開けることを保守者が
確かめる（マージのあとの確認は、マージの記録と一緒に残す）。

### G191 記録

- 2026-12-06: 保守者が **G191 合格** と判定。対象は GitHub Actions が
  ブランチでビルドした `734d269d` の Web 版（Pages の成果物を固めた zip、
  SHA-256 `9d1450f6947ba5a36d09e152fccd8e75d1c09f49bef631a7c7b85ae670dd7250`）
  を、保守者が手元の 4K の画面のブラウザで開いて確かめたもの。
  その後の `b17b3321` はテストの比較（CRLF）とこのファイルだけの変更で、
  Web 版の中身は変わらない。
- 統合検査（2026-12-06、保守者の判断）: メディア／デモの回帰と画面の
  自動テストを、マージの前に **両方とも実行する**。
  [統合検査報告](../reports/m191_integration_qa.md): 指定ツールの用意と
  実行環境の修正後に再検査した。配布9盤の圧縮往復と所定の内容比較は
  合格。画面は DRAFT 参照と32件すべて一致したが、承認済み参照との比較は
  未実施。G191 合格は変更しない。
- 2026-12-06、保守者: 報告の文言の公開を承認。画面の自動テストで残った
  2 件（速さの表示の文字の読み取り、参照の承認）は **保守者が先送り**
  とし、両キャンペーンを閉じてマージを認める（M158 と同じ扱い。PASS
  ではない）。
- マージのあと、保守者の承認のもとで Pages の Source を GitHub Actions に
  し、`github-pages` 環境を main だけに絞って公開する。
- 役割の変更（2026-12-06、保守者）: 実装は pi（`openai-codex/gpt-6.2-sol`、
  thinking high）、レビューは別の pi のセッション（同じモデル、thinking
  high）、判断は Claude Opus 5.5。
- 2026-12-06: main に `--no-ff` でマージ（`1fbf7f69`）。保守者の承認のもと、
  push の前に `gh api` で Pages の Source を GitHub Actions にし、
  `github-pages` 環境の公開元を main だけに絞った（ポリシーは `main` の
  1 件）。`1fbf7f69` の Pages のワークフロー（run 47585041664）は build と
  deploy の両方が成功し、いつもの `build`（run 47585041658）も成功した。
  https://nakatamaho.github.io/vaeg/ は HTTP 200 を返し、`vaeg.wasm` と
  UTF-8 の `notices.html` が配信されている。
