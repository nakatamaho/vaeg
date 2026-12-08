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

# M195 — PC-8801 系のモード表記を機種に合わせて正規化する

Status: **G195 PASSED (2026-12-08, combined build 8e5a542c with G195/G196/G198); merged to `main` with `--no-ff` at 6ebade93.**
Branch: `milestone/m195-8801-modes`（main `a6495ca9` から）; commit prefix `M195:`.

## 依頼（保守者、2026-12-06）

積み残しとして、PC-8801 系のモードの表記を機種どおりにする。

- PC-8801、PC-8801mkII: 「V1 S」と「N」ではなく、**V1、N**。
- PC-8801mkIISR、TR、FR、MR: 当初の依頼は **V1、V2、N**（S を付けない）。
  資料を見た保守者の訂正（2026-12-06）: これらの機種にも V1S と V1H が
  あるので、**V1S、V1H、V2、N**（クロックは 4MHz だけ）。
- H/S の切り替えのある機種（FH 以降、PC-98DO、VA）は今の V1/V2 と S/H の
  表記のまま。

## 現状（2026-12-06、main `c0c681b5`）

- `sdl2/gui/gui.cpp` の `draw_extra_machine_start()`（M113）は、機種ごとに
  「V2 H」「V2 S」「V1 H」「V1 S」から選べるものを出す。H/S のない機種
  （`machine_table` の `high` = 0）でも「S」付きで出る。PC-8801／mkII は
  `v2` = 0 なので「V1 S」と「N」、mkIISR／TR／FR／MR は「V2 S」「V1 S」「N」。
- ステータス表示（`sdl2/machine_status.c`）は、H/S のない機種には S/H を
  付けていない。メニューとそろっていない。

## 範囲

- 拡張 ROM の機種メニューの起動の項目、ステータス表示、起動の記録の表示
  （`gui.cpp` の起動履歴など）、ほかに機種のモードを表示する所で、
  H/S のない機種は S/H を付けない。V1/V2 の有無も機種の表に従う。
- 表記の綴り（「V1 S」と「V1S」など）を一つにそろえるかは、着手時に
  保守者と決める。
- 内部の設定値（`v1v2_standard` など）、設定ファイルのキー、ステート
  ファイルは変えない。H/S のない機種は今までどおり S の扱いで動く。
  表示だけの変更。

## 資料（2026-12-06、保守者の提示）

出典は次の公開ページ。ここでは要点を自分の言葉でまとめる。

- [PC-8801 シリーズの解説（gamepres.org）](https://www.gamepres.org/pc88/library/8801_2.html)
- [モードスイッチ（kiwi-us.com）](https://www.kiwi-us.com/~ohta/pc88/mode.htm)

### BASIC モードとクロックは独立

- **V1S**: PC-8801／mkII と互換のモード。テキスト VRAM の DMA の待ちが
  かかる。単に「V1 モード」と書かれていれば V1S のこと。名前は SR が出て
  から付いた（レトロニム）。
- **V1H**: mkIISR 以降（V2 のある機種すべて）にある。メモリマップは V1S と
  同じで、テキスト VRAM の DMA の待ちがかからない。「V2 の速さで動く V1」。
- **V2**: mkIISR で加わったモード。DMA の待ちがかからない。SPEED の
  スイッチが S でも H として動く。したがって **V2S／V2H という区別は
  ない**。ハードウェアの初期化の一部（パレットなど）が V1 と違う。
- **クロック**: 4MHz、8MHz（**8MHzS**、少し待ちが入る）、
  **8MHzH**（待ちなし、FE2／MC だけ）。BASIC モードとは別に選べ、
  V1S で 8MHz という組み合わせもできる。
- スイッチの変更はリセットか電源の入れ直しで効く。

### 機種ごとの組み合わせ

| 機種 | N | V1S | V1H | V2 | クロック | 設定のしかた |
|---|---|---|---|---|---|---|
| PC-8801、mkII | ○ | ◎（V1 だけ） | － | － | 4MHz | DIP スイッチ |
| mkIISR、TR | ○ | ○ | ○ | ◎ | 4MHz | スライドスイッチ |
| mkIIFR、MR | △（V1S から `NEW ON 1`） | ○ | ○ | ◎ | 4MHz | スライドスイッチ |
| FH、MH、FA、MA、FE、MA2 | ▲（V1S で N・8・0 を押してリセット） | ○ | ○ | ◎ | 4MHz／8MHzS | セットアップ（BASIC）＋スライドスイッチ（クロック） |
| FE2、MC | ▲（V1H／V2 からも） | ○ | ○ | ◎ | 4MHz／8MHzS／8MHzH | セットアップ |
| PC-98DO、DO+ | ▲ | ○ | ○ | ◎ | 4MHz／8MHzS | セットアップ |
| PC-88VA | －（N-BASIC の ROM なし） | ○ | ○ | ○ | S＝4MHz 相当、H＝8MHzS 相当 | 正面のスイッチ |
| PC-88VA2／3 | － | ○ | ○ | ○ | 標準＝4MHz 相当、ハイスピード＝8MHzS 相当 | セットアップ |

（◎ その機種本来のモード、○ 互換で使える、△ 直接は選べない、
▲ 隠しの操作で入れる、－ なし。PC-8001 系は N／N80／N80SR、4MHz。）

### ソフトウェアから読める値（PC-8801 系）

| ポート | ビット | 0 | 1 |
|---|---|---|---|
| 30h | 0 | N-BASIC | N88-BASIC |
| 31h | 7 | V2 | V1 |
| 31h | 6 | スタンダード（V1S） | ハイスピード（V1H／V2） |
| 6Eh | 7 | 8MHz | 4MHz |

PC-8001 系: 30h ビット 0 が起動時の BASIC（0 で N、1 で N80）、33h
ビット 7 が ROM の選択（0 で N80SR、1 で N／N80）。

### vaeg との違い（調査のメモ、未確認）

- vaeg は H/S の入力（`sysportva.a` ビット 5）一つで、31h ビット 6 の
  ハイスピードと、6Eh ビット 7 のクロック（S で 4MHz）を一緒に動かして
  いる。FH 以降の実機では、BASIC モードとクロックは別の設定。
- FH 以降のメニューに「V2 S」があるが、実機の V2 は常に H。
- 「V1H で 4MHz」「V1S で 8MHz」が選べない。
- mkIISR／TR／FR／MR にも V1S と V1H がある（保守者が確認、2026-12-06）。
- 8MHzS の待ち、8MHzH（FE2／MC）は扱っていない。
- PC-88VA2 では V1S、V1H、V2S、V2H の 4 通りを選べる（保守者、
  2026-12-06）。VA の S/H は速さ（スピード）の設定で、資料では標準が
  4MHz 相当、ハイスピードが 8MHzS 相当。つまり **VA の S/H と、
  PC-8801 の V1S／V1H の S/H は意味が違う**。vaeg の「S/H でクロックも
  変わる」作りは VA には合っていて、FH 以降の PC-8801 には合わない。
  VA の表記（V1S／V1H／V2S／V2H）は M195 で変えない。
- M195 は表示だけの範囲（保守者、2026-12-06）。モードとクロックを分ける
  動作の変更は、M195 に入れない。

### FH 以降の初期設定とメモリーウエイト（2026-12-07、保守者の情報）

- PC-8801MA の初期設定（セットアップ）には、立ち上げモード（ターミナル／
  BASIC）、1 行の文字数（80／40）、1 画面の行数（25／20）、システムの
  立ち上げ（ディスク／ROM）、内蔵 FDD のインターフェース（禁止／使用）と
  並んで、**メモリーウエイト（ON／OFF）** の項目がある。OFF にすると
  メモリのウエイトを入れない（いわゆるノーウエイト）。
- メモリーウエイトは、BASIC モードの S/H ともクロックとも別の設定。
  vaeg はこれも区別していない。
- M195 は表示だけの範囲なので、メモリーウエイトは扱わない。FH 以降で
  モード、クロック、メモリーウエイトを分ける後の作業の資料とする。

### テキスト・グラフィック VRAM の資料

V1S と V1H／V2 で、テキスト VRAM の置き場所、DMA の待ち、グラフィック
VRAM の選択やハイスピードの待ちがどう違うかは、
[PC-8001/8801 のテキスト・グラフィック VRAM の覚え書き](../../modernization/pc8801-vram-notes.md)
にまとめた。M195 の範囲外だが、モードとクロックを分ける後の作業の資料に
なる。

## 実装（2026-12-07）

- `sdl2/mode_label.c/.h`: 機種の表の列（`v2`、`high`）から表記の種類を
  決め（V1 だけ／V1 に S/H と V2／全部に S/H）、`V1`、`V1S`、`V2 H` などを
  作る小さな関数。外部に依存しない C。
- ステータス表示（`sdl2/machine_status.c`）: この関数で表記を作る。
  PC-8801／mkII は `V1`、mkIISR〜MR は `V1S`／`V1H`／`V2`、FH 以降と VA は
  今までどおり `V1S`〜`V2H`。
- 拡張 ROM の機種メニューの起動の項目と、最近の起動の一覧
  （`sdl2/gui/gui.cpp`）: 同じ関数で出す。PC-8801／mkII は「V1」と「N」、
  mkIISR〜MR は「V2」「V1H」「V1S」と「N」、FH 以降は「V2H」「V2S」
  「V1H」「V1S」と「N」。
- mkIISR〜MR の「V1H」は、灰色で選べない項目として出し、ヒントを付けた。
  vaeg は H/S のない機種を S で動かしていて（M180）、今の作りで H を
  選ぶと S/H と一緒にクロックも変わる。これらの機種の V1H を実際に選べる
  ようにするのは、モードとクロックを分ける後の作業。
- 綴り（保守者の決定、2026-12-07）: どこでも空白を入れず「V1S」「V1H」
  「V2S」「V2H」と書く。VA の起動メニュー（今までの「V2 H」など）、
  About、文書（`sdl2/README.md`、`sdl2/gui/README.md`、
  `docs/modernization/pc8801-machines.md`、`extra-roms.md`）もそろえた。
  過去の記録（`bug-fixes.md` など）はそのまま。
- About（保守者の決定、2026-12-07）: 「MODE: emulating PC-8801mkIISR V2
  mode」のように、機種名と、その機種の表記での今のモードを出す
  （PC-8801 なら「emulating PC-8801 V1 mode」、VA の V3 なら
  「emulating PC-88VA2/3 V3 mode」）。「Z80 MODE」（次のリセットの
  モード）も機種の表記にした。コアの `generic/np2info.c` は機種の表を
  知らないので、フロントエンドが C の文字列を渡す
  `np2info_set_mode_labels()` を加え、About を開くときに
  `machine_status_publish_info()`（`sdl2/machine_status.c`）がステータスと
  同じ表記を渡す。渡されていないときは VA の表記（V3、または保存された
  V1S〜V2H）。キーは `%EMULATE%`（np2info のキーは 7 文字まで）。
- 変えていないもの: 動作、クロック、設定値（`v1v2_standard` など）、
  設定ファイルのキー、ステートファイル。
- FH 以降の表記（保守者の決定、2026-12-07、G195 の前）: 実機の FH/MH
  以降のモードは V1S、V1H、V2 で、V2 に S/H はない。クロック（4MHz／
  8MHzS、FE2／MC は 8MHzH も）は別のスイッチで、メモリーウエイト
  （M198）は初期設定の別の項目。vaeg は一つの H/S でモードとクロックを
  一緒に動かすので、FH 以降は表記にクロックを書き添える: `V2 (8MHz)`、
  `V2 (4MHz)`、`V1H (8MHz)`、`V1S (4MHz)`（どれも実機にある組み合わせ）。
  About はクロックをモードの後に回す（「emulating PC-8801MA V2 mode
  (8MHz)」）。新しい種類 `VAEG_MODE_LABEL_CLOCK` を加え、VA は
  `V1S`〜`V2H` のまま。実機にある V1S 8MHz、V1H 4MHz はまだ選べない。
  モードとクロックを分けること、ポート 31H／6EH の値の確認、8MHzH は
  後のマイルストーンに回す。

## 確認

- CTest `vaeg_mode_label`（ラベル `romless;frontend`）: 3 つの種類の全部の
  表記、メニューの綴り、短すぎるバッファ。`V1S` の合格例から入力を
  一つずつ変えた版（種類、モード、S/H、空白）で、別の表記になることを
  安定したコード（`M195_*`）で確かめる。
- `--selftest` のステータスの表に、V1 の行を加えた: PC-8801（`V1`）、
  mkII（H でも `V1`）、mkIISR（`V1S`）、mkIIMR（H なら `V1H`）、FH
  （`V1S`）、VA2（`V1H`）。V2 の行（mkIISR は `V2`、MH／MA は `V2H`、
  VA2 は `V2S`）は今までどおり。`--selftest` 全件が通る。
- `--selftest` の About: 渡したラベルで「emulating PC-8801mkIISR V2
  mode/V1S」、消すと VA の「V2H」に戻ること。ステータスの表の後で、
  mkIISR（V2／V1S）、PC-8801（V1）、MA（V1S）、VA2（V2S）について
  `machine_status_publish_info()` から About の文字列までを確かめる。
  VA の保存されたモードは「V1S」「V2H」（空白なし）。
- FH 以降の表記（2026-12-07）: `vaeg_mode_label` に `M195_CLOCK_*` の 4 つと
  `M195_MUT_CLOCK_FAMILY` を加えた。`--selftest` のステータスの表は MH／MA
  の V2 が `V2 (8MHz)`、FH の V1 が `V1S (4MHz)`、About は MA が
  「emulating PC-8801MA V1S mode (4MHz)/V1S (4MHz)」と、渡したラベル
  「V2 (8MHz)」から「V2 mode (8MHz)」を作ること。
- Linux（`linux-ci-gcc`）のビルド、`ctest -L romless`、`tools/repo/*.py`、
  `tools/qa/milestone_ids.py --audit`。

## Gate

G195: 保守者が MinGW ビルドで、PC-8801／mkII のメニューとステータスが
V1・N、mkIISR／FR／MR が V1S・V1H（灰色）・V2・N、FH 以降が
V2 (8MHz)・V2 (4MHz)・V1H (8MHz)・V1S (4MHz)・N、VA が
V2H・V2S・V1H・V1S であること（空白なし）、About の MODE が機種と
モードを出すことを確かめる。起動したモードが前と変わらないこと、標準の確認。

### G195 記録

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
