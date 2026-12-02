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

# M183 — FDD のシーク、ヘッドロード、回転の時間

Status: **G183 PASSED (2026-12-02, build 4ae91710); merged to `main` with `--no-ff` at [9ff4aa18](https://github.com/nakatamaho/vaeg/commit/9ff4aa18205c14c12398a26c1575311deb84c454).**
Branch: `milestone/m183-loader`（`milestone/m182-sprite` の `94a65db3` から）;
commit prefix `M183:`。保守者の例外で、G182 の判定より前に始めた。

## 症状（保守者の報告、2026-12-01）

本体添付デモの玉が跳ねる場面などで、スプライトが時々化ける。化ける場面は
実行ごとに変わり、1 周目から出る。実機では見たことがない。

## 原因（確認済み）

- デモはタイマー割り込みで、表示の処理とディスクを読む処理を切り替えて
  いる。切り替えの処理はポート 153h を処理ごとに保存しない。
- 読む処理は BIOS の ROM の呼び出しの中にいる。BIOS の入口（0040:2F1A に
  写された処理）は、入るときに 152h/153h のワードを読み、出るときに書き戻す。
- 表示の処理は場面を変えるとき、153h を 51h（TVRAM）にして 2700h バイトを
  TVRAM に写し、54h（GVRAM）に戻す。写している約 14 ms の間に、読む処理が
  BIOS の入口を出ると 153h が 54h に戻り、残りは GVRAM に書かれる。TVRAM
  には前の場面の模様が残る。
- vaeg の FDC は、シークを一瞬で終え、頼まれたセクタをすぐ読み、ないセクタ
  もすぐ失敗にしていた。ディスクを読む時間が実機よりずっと短く、読み込み
  の終わりが場面を写す時間に重なりやすかった。修正前の実行では 10 回の
  コピーのうち 3 回で、途中で 153h が書き換えられた。
- 153h の読み書き、TVRAM への書き込みの待ち（M141 で実機に合わせた値）
  には、違いは見つからなかった。

## 修正

- `fdd/fddfile.*`、`fdd/fdd_d88.*`、`fdd/fdd_xdf.*`: `fdd_tracklayout()` は、
  いまヘッドの下にあるトラックのセクタ ID を記録の順に返す（大きさ、密度、
  ドライブの回転の設定で読めるか）。
- `io/fdc.c`、`io/fdc.h`:
  - Seek と Recalibrate は、Specify の SRT × 歩数の後に終わりを報告する。
    その間、メインステータスのドライブ使用中ビット（D0-D3）を立てる。
    終わりは新しいイベント `NEVENT_FDCSEEK` で出す。
  - 読み書きのコマンドは、ヘッドが下りていなければ HLT だけ待つ
    （前のコマンドから HUT の間は下りたまま）。
  - ディスクは 360 rpm で回り、回転の位置は FDC の状態の基準の時刻から
    決まる。読み書きは、そのセクタのデータ部がヘッドに来たときに最初の
    バイトを出す。Read ID は、次にヘッドを通る読める ID を返す。
  - ないセクタは、インデックス穴が 2 回通ってから ND で失敗する。
  - バイトの間隔は名目のトラックの 1 バイト分。ギャップは回転で決まる。
  - 新しい状態は FDC の状態の予約領域（128 バイト）に置く。ステート
    ファイルの形は変わらない。古いファイルは、ヘッドが上がっていて
    シーク中でない状態で読み込まれる。
- `cmake/release_identity.cmake`: `M183-dev`。

## 確認

- 本体添付デモを約 2 周回した実行（回転の基準の初期値を 4 通り）:
  場面のコピー 72 回で、途中の 153h の書き換えは 0 回。修正前の同じ
  動かし方では 10 回中 3 回。修正前と修正後で、コピーの後の画面を並べて
  比べた。
- selftest `fdc-mechanics`（合成の 2HD イメージ）: シークとリキャリブ
  レートの時間とドライブ使用中ビット、ヘッドロード、最初のバイトの時刻、
  ないセクタの ND の時刻、状態の大きさ。一か所ずつ壊した版で、
  `M183_SEEK_ENDED_AT_ONCE`、`M183_SEEK_NOT_BUSY`、`M183_ROTATION_WAIT`、
  `M183_HEAD_LOAD`、`M183_MISSING_SECTOR_AT_ONCE`、
  `M183_MISSING_SECTOR_TIME` が出ることを確かめた。
- CTest 184/184（Linux、linux-ci-gcc）。`tools/repo/check_case.py`、
  `check_encoding.py`、`check_eol.py`、`check_md_comments.py` は合格。
  `clang_format.py` は、このマシンに `clang-format-mp-22` がないため
  走らせていない。

## 積み残し

- 起動の時間はまだ実機に合わない。msdos4-va.2 の起動で FDD を触って
  いる時間は、vaeg で VA 約 3.9 秒 → 約 8.9 秒、VA2 約 4.6 秒 → 約 9.7 秒
  （修正前 → 修正後）。保守者が撮った実機の起動の動画では、VA 約 45 秒、
  VA2 約 52 秒で、V1/V2/V3 の判別が 3 回繰り返し、その間に 2〜4 秒の
  無音がある。vaeg では判別が 1 回で通る。原因は調べていない。
- フォーマット（Write ID）はインデックスを待たず、1 回転の時間もかけない。
- モーターの立ち上がりの時間（`FDD_MOTORDELAY`）は、まだ何も待たせない。

## Gate

G183: 保守者がビルドで本体添付デモを何周か回し、玉が跳ねる場面などで
スプライトが化けないことを確かめる。標準の確認（V3 で起動、本体添付デモ、
OS の起動と簡単な操作）。

### G183 記録

- 2026-12-02: 保守者が **G183 合格** と判定。対象は M182・M183・M184 を
  合わせた確認用コミット `4ae91710`（`98ba5c1d` に `1926b901` をマージ）の
  静的 MinGW ビルド（`vaeg.exe` SHA-256
  `d46b3ef367a3b04f300b9d86489b2e928630c12df0b61c51c4b93bc2d654ad9e`、
  Linux の MinGW クロス、トラック `m183`）。
- 統合検査（2026-12-02、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
