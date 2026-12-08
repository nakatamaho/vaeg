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

Status: **G198 PASSED (2026-12-08, combined build 8e5a542c with G195/G196/G198); merged to `main` with `--no-ff` at d0456086.**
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

## 調査（2026-12-07）

出典は公開ページ。ページの記述を要約し、確かめられないことは未確認と書く。

保守者の決定（2026-12-07）: 対象は FH/MH 以降のすべての機種（PC-98DO を
含む。VA は除く）。既定は OFF。初代と mkII は、項目がなかったと考えるので
対象外。各機種の調査の状態（下の表）はそのまま残す。

| 機種 | メモリーウエイトの項目 | 根拠 |
|---|---|---|
| PC-8801FH | あり（初期設定の 1 ページ目、ON／OFF） | [S1] の初期設定画面の写し |
| PC-8801MH | あり（未確認。FH と同じ世代として扱う） | [S2] で FH と同じ組 |
| PC-8801FA、MA | あり | 保守者の情報（MA の初期設定）、[S3] |
| PC-8801FE、MA2、FE2、MC | あり（未確認。後の機種も項目を保つとして扱う） | — |
| PC-98DO | 未確認（保守者の決定で対象に含める） | — |
| PC-98DO+ | 未確認。vaeg の機種表（`sdl2/extrarom.c`）にないので対象の一覧にも入れていない | — |
| PC-8801mkIISR〜mkIIMR | 初期設定画面がない（ディップスイッチの世代）。対象外 | — |
| PC-8801、mkII | 対象外（保守者は項目がなかったと考えている） | [S1] のツールの注記は、初代と mkII にもメモリウェイトの ON／OFF があるように読める（未確認） |
| PC-88VA 系 | 対象外（S/H はスピードの設定） | — |

- 項目の意味（[S1] の説明画面の要約）: メモリの読み書きに待ちを入れるか
  どうか。遅いメモリを積んだ拡張ボードを使うときに要ることがあり、ON に
  すると実行が遅くなる。必要がなければ OFF、PC-8801-02N（128 KB 増設 RAM）
  を使うときは ON、という案内。保守者が見せた MA の設定も OFF だった。
  vaeg の既定はこれに合わせて **OFF** にした。
- [S3]（Wikipedia）は「メインメモリのウェイトを OFF にできるようになった」
  を FA/MA の世代の変更として書くが、[S1] の FH の初期設定画面にも項目が
  あるので、FH から（FH/MH 以降）とした。
- FE2、MC の 8MHzH（ノーウェイト）は別の機能: クロックの設定の一つで、
  [S2] によれば 8 MHz でウエイトを除いたモード。[S1] のツールの注記では、
  このモードではメモリウェイトを ON にしても OFF として動く。8MHzH の扱いは
  M198 の範囲外（モードとクロックの分離の側）。
- ゲストから見えるか: **未確認**。X88000 1.5.3（`PC88Z80Main.cpp`）は
  ポート 30h、31h の読み出しに項目を持たず、6Eh はクロック（bit 7）だけ。
  [S1] のテストプログラムは設定を時間の測り方で判定しているように読める
  （判定方法の変更の記述）。初期設定の保存場所も未確認。
- フェーズ B 向けの参考（[S1] の FH での計測の記述、未検証）: 4 MHz では
  メモリウェイト OFF のとき N と V1S に M1 サイクルの待ちがあり、V1H と V2
  にはない。ON のときは差が見えない（メモリウェイトと M1 の待ちが重なる、
  という推測が添えられている）。I/O ポート 40h の入出力に待ちは見えない。
  DMA の負荷はメモリウェイトの設定で変わらない。

出典:

- [S1] Crazy Unit「PC-8801」（M1 ウェイト、I/O ポートアクセスウェイト、
  実効クロック、テストプログラム）
  <http://www7b.biglobe.ne.jp/~crazyunit/pc88.html>、
  「PC-8801FH セットアップ画面」
  <http://www7b.biglobe.ne.jp/~crazyunit/pc88setup.html>
- [S2] 「PC-8001/8801 のモードスイッチ」
  <http://www.kiwi-us.com/~ohta/pc88/mode.htm>、
  「PC-8000/8800 シリーズの判別方法」
  <http://www.kiwi-us.com/~ohta/pc88/ident.htm>
- [S3] Wikipedia「PC-8800 シリーズ」
  <https://ja.wikipedia.org/wiki/PC-8800%E3%82%B7%E3%83%AA%E3%83%BC%E3%82%BA>
- X88000 1.5.3 のソース（`x88000-compatibility-review.md` の固定版、
  SHA-256 一致を確認）。

## About の表記（保守者の決定、2026-12-07、G198 の前）

M195 の表記（FH 以降は `V2 (8MHz)` のようにモードとクロック）を取り込む
ため、`milestone/m195-8801-modes` をこのブランチにマージした。About の
「MODE」の行で、メモリーウエイトの項目がある機種（FH 以降、PC-98DO）は
クロックの後に設定を書く: 「emulating PC-8801MA V2 mode (8MHz, memory
wait off)」。起動メニューとステータスには出さない（実機でも初期設定の
項目なので、詳細設定の別の項目のまま）。項目のない機種は何も足さない。
`--selftest` の About の確認に、MA の ON と OFF の 2 つを加えた。
4MHz でのウエイトの効き、8MHzS の待ちとの重なりは、フェーズ B で測る。

## 実装

- 設定: `np2cfg.n88_memory_wait`、設定ファイルのキー `N88MemoryWait`
  （真偽値、既定 OFF）。
- 対象の機種: `extrarom_memory_wait_item()`（`sdl2/extrarom.c`）。FH、MH、
  FA、MA、FE、MA2、FE2、MC、PC-98DO（保守者の決定）。FH より前の機種、
  PC-8001 系、VA は対象外。PC-98DO+ は vaeg の機種にないので一覧にない。
- リセットで読む: `extrarom_apply()` が機種の ROM を当てたあと
  `pccore_set_88_memory_wait()` で状態を決める。リセットの始め
  （`bios/romva.c`）で NONE に戻す。状態は `pccore_88_memory_wait()`
  （NONE／OFF／ON、`machine/pccore.h`）で読む。実機の初期設定と同じく、
  設定の変更は次のリセットから。
- 待ちの経路: `BusWaitsApply`（`cpu/upd9002_upd70008.cpp`）に、フェーズ B
  の B2 でここに待ちを入れる旨の TODO を置いた。待ちの量も、待つ機種も
  変えない。
- ステートファイル: 形式は変えない。状態は保存せず、リセットのときに
  設定から決める（フェーズ B で待ちに効くようになったら、保存するかを
  決める）。
- コマンドライン: `--n88-memory-wait on|off`（そのセッションだけ。終了時に
  元の値に戻す。セッション中に GUI で変えた場合はその値を残す）。
- GUI: 模擬 > 詳細設定 > 「メモリーウエイト (FH 以降・PC-98DO)」。対象の機種
  のときだけ選べる。

## 確認

- selftest `88-memory-wait`: 対象の機種（PC-98DO を含む）と対象外の機種
  （PC-98DO+ の名前も対象にならないこと）、リセットでの読み
  （ON、OFF、設定を変えても次のリセットまで変わらない、対象外は NONE）、
  ON と OFF で M180 のバスの待ちと GVRAM の待ちが同じこと。安定コード
  `M198_MEMWAIT_*`。MC を対象から外す 1 か所の変更で
  `M198_MEMWAIT_ITEM_MISSING` になることを確かめた。
- selftest の設定ファイルの往復（`M198_MEMWAIT_CONFIG`）と、CLI の上書きと
  復元（CLI override restoration）。
- romless テスト `vaeg_n88_memory_wait_cli`: on、off、大文字、ほかの値、
  値なし。

## G198（人のゲート、案）

標準のゲートに加えて、設定を切り替えて保存・再読み込みでき、PC-8801 系と
VA の速さが変わらないことを確かめる。

### G198 記録

- 2026-12-08: 保守者が **G195・G196・G198 合格** と判定（3 つを一つの
  バイナリでまとめて確認、保守者の指示）。対象は統合ブランチ
  `integration/g195-m195-m196-m198` の
  [8e5a542c](https://github.com/nakatamaho/vaeg/commit/8e5a542c20b99fc840c7070e7a52a3a74f439027)
  の静的 MinGW ビルド（`vaeg.exe` SHA-256
  `ee28b84ea1fb48a82490919b7c7a64f66b76d33eee726eb730058ae82e7a6be9`、
  Linux の MinGW クロス、トラック `m198`、表示
  `Rel.20261208 (m198, 8e5a542c)`）。このビルドには main の
  M164 の Printer メニューの表記の修正も入っている。
- 統合キャンペーン（媒体とデモの回帰、画面の自動確認）: 両方とも
  **NOT_RUN**（保守者が実行しないと判断、2026-12-08）。
