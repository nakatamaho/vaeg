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

# M209 — ウェイトの調整（メイン CPU の速さ）

Status: **IN_PROGRESS; stage 2 conditional waits; B1 open; G209 human gate PENDING.**
Branch: `milestone/m209-wait-tuning`（main `c24ab0db` から）; commit prefix `M209:`.

## きっかけ

Z80DIAG が表示する `LOOP` が PC-8801MA と vaeg で最大 1 割ほど違う。
1 フレームに何回回るかだけでは、フレームが長いのか、命令が速いのか、表示に
バスをとられる時間が短いのかわからない。まず時間の基準を確かめ、同じ時間に
どのアクセスを何回できるかを測る。

保守者の判断（2026-12-21）:

- 実機は PC-8801MA、PC-8801mkII、PC-88VA、PC-88VA2 の 4 台。
- M203 の Z80DIAG 用 LSX ディスク（LSX-Dodgers）で `WAITPRB.COM` を自動起動する。
  WAITPRB 自身が割り込みと CRTC・DMA を制御し、測定区間に LSX の処理を入れない。
- 書き込み可能な複製ディスクに全回の生の計数値、有効・無効の判定理由と測定条件を保存する。
  `z80-measurement/results/` の一次資料は返却ディスクの直接出力とし、同じ条件と結果の要約を
  表示した画面の写真はディスクを読み出せない場合に限って使う。
- [精度向上計画](../plans/z80-accuracy-wait-plan.md)の B1（測定）、B2（MA などの
  ウェイト）、**B3（VA・VA2 の V1/V2）**、B5（測らない機種）を M209 で行う。
  B4（FDD ユニットの CPU の速さ）と V3 のネイティブ命令の調整は含めない。
- **FE2・MC の 8MHzH（メインメモリのノーウェイト動作）は未対応。** 今回は扱わない。
  FE に 8MHzH はない。MA の 8MHz の値を 8MHzH に流用せず、GVRAM、I/O、拡張 RAM、
  割り込み応答（IACK）までノーウェイトとはみなさない。
- PC-8801mkII の SW1-7 の ON/OFF で実機に速度差が出たら、設定・保存・リセット時の
  ラッチ・バスウェイト経路での待ちの処理まで M209 で実装する。
- B1 の時間基準の許容差は WAITPRB 設計時にタイマの分解能、ポーリング遅延、境界誤差から
  求め、実機測定前に数値を保守者に示して承認を待つ。独立な二つの時間基準が許容差内で
  一致しないセルは `BLOCKED` とする。
- 同じ機種・設定・行・コードとデータの配置・測定区間での実機の有効 5 回から、ばらつき `S = (最大値 − 最小値) ÷ 中央値 × 100%`
  を求める。`S > 5%` なら再測定し、なお 5% を超える行は `BLOCKED` として保守者が個別に判断する。
  VA 以外の合格基準は `max(2%, S)` のままとする。

## 実機測定を 2 回に分ける（保守者決定 2026-12-21）

以下の B1 全体を一度に実施しない。[第1回と第2回の設計](../research/M209_waitprb_design.md#r1)を優先する。

第1回 `96F21F56` の[診断結果と第2回案](../research/M209_r1_results.md)。停止ループ修正版
`D9E4D49D` に V2 版表示を加えた `1176AEDD` の [配布用 6 枚・操作票・再生成手順](../../../tools/hardware/waitprb/README.md)と
[収録ファイル一覧](../../../tools/hardware/waitprb/LISTING.md)。通常の CTest は
`vaeg_waitprb_r1_disks`（目録・操作票のハッシュ・展開）と `vaeg_waitprb_r1_rebuild`
（z80asm 1.8・公開 LSX キャッシュで再生成して比較）。デモ・メディア回帰にも含める。

- 第1回 `WAITPRB1-R1` は **CONDITIONAL / 診断専用**。LSX の表示のまま F/V/D を別々に測る。
  B、NOP、主 RAM 読書き、IN 40h、テキスト読書き（mkII 除外）、5Ch の GVRAM と同選択中の
  主 RAM 読書き、検算 H1–3。VRTC と MA・VA・VA2 の Timer A（64 tick）、mkII は VRTC のみ。
  書込可能な複製は計 6 枚。MA-1（01–04）、MA-2（05–08）、MA-3（09–12）、MKII（13–14）、
  VA（15–18）、VA2（19–22）。各枚内は順不同で各セル1回、同じ複製から再起動し WPnn 組を追記する。
  機種キーは廃止。F の系統判定後、PC-8801 系は 79D5h の版（1.3=mkII、1.9=MA）、
  VA 系は拡張バンク 0 の 7377h（29h=VA、19h=VA2）で自動判定する。機種名を表示し、
  MA の MW と mkII の SW1-7 だけ 0/1 で手入力。VA・VA2 はキー不要。
  `AUTO`、機種と生の根拠を画面・REC・LOG に残し、解析時にも機種・セル・ラベルを照合する。
  未知値・不一致は `IDENT ERROR` で停止。最終 `SAVED WPnn` が操作票と違う場合も作業を中断する。
  5 有効回、補充最大 2 回、S>5% の再測定と全試行保存は維持する。
  CRTC・DMA 再設定、ALU、IACK、RTC・600 Hz 測定、共用出力や割り込み制御の試験はしない。
- **第1回の結果では B1 を合格にも不合格にもしない。** 条件付き幅は承認済みの許容差ではない。
  第2回は第1回の差と欠測を見て全体設計から範囲を決める。独立な時間基準、精度の実証、承認、
  公開の要件は残る。第1回だけでは変更しないという当初の制限は、次の範囲だけ解除する。

## 第3段階 a の暫定実装（2026-12-24）

[VA・VA2 の V1/V2 用費用表](../research/M209_r1_results.md#stage3a)。目標は各機種、
各相とも各行約 2% 以内。全行の目標達成とはせず、H1–3 の混合命令、とくに標準の
読変更書きと高速の帰線中の費用は引き続き検算対象とする。検算行固有の補正を設けない。
B1、正式な B3 の基準承認・判定、G209 を代替しない。

- 適用済み機種と速度で選択。V3、ネイティブ側、独立 uPD780C、Timer A は対象外。
  `vaeg_upd9002_brkem_upd70008` に主 RAM の絶対時間、面の選択と実アクセス、
  テキストの境界、帰線、保留中の H/S、V3 復帰時の除外を追加。
- 後続測定では、同じ命令列で分岐元・再開位置の偶奇を独立に変え、M1 とオペランド、
  レジスタ演算、読変更書きの重なりを分離する。高速 A64 は引き続き別の問題。
- ローカル検査：重点 CTest 5 件 PASS。全 `ctest -j2` は 207 件中 205 PASS、
  0 FAIL、0 TIMEOUT、2 SKIPPED（`vaeg_sst_v20_ci`、`vaeg_m103b_basic_boot`）。
  初期試作の重点検査は旧テキスト差の検査で FAIL、`vaeg_romless_tests` は外側の
  60 秒制限で中断。`check_encoding.py` と `check_eol.py` は PASS、`check_case.py` と
  `check_md_comments.py` は第2段階と同じ既存指摘のみ。

## 第2段階の実装（2026-12-24）

[第2回の結果と適用範囲](../research/M209_r2_results.md)。mkII・MA のアクセス別整数 T、
表示期間だけのテキスト DMA、40h bit 5 の位相を反映する。VA 系は第1段階のまま。
`vaeg_upd9002_brkem_upd70008` は絶対 T、未測定機種、リセット時の適用範囲、
表示境界・DMA 停止を検査する。Q1 の独立性、mkII のアドレス境界、MA-2 の画面復帰は未解決。

第2段階のローカル検査：`ctest -j2` は 207 件中 205 PASS、0 FAIL、2 SKIPPED
（`vaeg_sst_v20_ci`、`vaeg_m103b_basic_boot`）。タイムアウトなし。`check_encoding.py` と
`check_eol.py` は PASS。`check_case.py` の `tools/hardware/scfprb/SCFPRB.BAS.txt` 1 件は
開始点 `327fbd41` のインデックスでも同一。`check_md_comments.py` の直接実行でも
M206・M207 タスク冒頭の既存の未閉鎖コメント 2 件のみ。今回の変更による追加指摘なし。

## 第1段階の実装（保守者決定 2026-12-23）

第2回の縮小測定と並行し、[R1 の比から決める暫定値](../research/M209_r1_results.md#stage1)を
メイン CPU の互換バスに加える。B1 完了前の例外は MA の MW、mkII の SW1-7、VA・VA2 の
高速テキスト RAM の相対差だけ。B2・B3 の絶対速度や合格基準の承認ではない。

- `--n88-memory-wait on|off` は M198 のまま。mkII は DIP メニューの SW1-7、
  `DipSw_PC8801mkII` の bit 6（出荷時 OFF）、セッション指定 `--mkii-sw1-7 on|off`。
  独立にリセット時にラッチし、SW1-7 は IN 30h のビットを増やさない。
- 検査は `vaeg_n88_memory_wait_cli`、`vaeg_upd9002_brkem_upd70008`（実命令 16 回の
  差分、主 RAM と面選択、32h の切替と境界）、`vaeg_romless_tests`（保存・ラッチ、
  CLI 復元、従来の M180・M198 検査）。通常行の差分表は F の中央値の比を主とし、
  対象外の行は変更前からの差を F/V/D 別に確認する。
- 第1段階のローカル検査記録：`ctest -j2` で `vaeg_waitprb_guest` が実時間上限
  30 秒を超えた（30.03 秒、並行負荷あり）。直列での再検査は 22.32 秒で PASS。
  初回の TIMEOUT は取り消さない。`vaeg_upd780_fdc_payloads` は今回は PASS。
  `check_case.py` は M208 の `tools/hardware/scfprb/SCFPRB.BAS.txt` 1 件で FAIL。
  第1段階では改名や許可リストの変更をしない。
- レビュー修正後の実命令検査では、MA 以外の MW 設定対象 8 機種で ON を保持しても
  追加時間がないことを 6 条件ずつ検査。MA の 8 MHz で端数を残し、互換モード再進入、
  状態の直接復元、H/S 切替、MA→MA2→MA の各境界後に NOP が順に 4、5 クロックと
  なることを確認した。M135 の命令費用の端数とは独立。
- 第2段階に残すのは V 相の割合と表示待ち、絶対速度、M1・オペランド・データ読書きの
  分離、VA と VA2 の標準時の基礎費用差、OPN A64。B1 と G209 は未判定。

## 今の vaeg（`c24ab0db`、[CODE]）

- `machine/pccore.c` の `pccore_compat_clocks()` は 88 モードの 4MHz で命令の
  クロックを 2 倍に換算する（PC-8001 系を除く）。すでに本体のクロックで数えた
  待ち（`native_wait`）は倍にしない。クロックの換算とウェイトは別。
- `cpu/upd9002_upd70008.cpp` の `BusWaitsApply()` は VA でない PC-8801 系では
  `pccore_88_standard()` を見る。FH 以降の S/H と 4/8MHz は別の条件。
  H ではこの待ちはなく、8MHz 専用の待ちも M1 専用の待ちもない。
- `BusStall()` → `io/n80_crtc.c` の `n80_crtc_bus_stall()` は、S でテキストの
  DMA が動いていれば 27%、止まっていれば（CRTC 停止も）16% を 1 フレームに
  均等に配る。15/24kHz 共通。ビープに合わせた参考値で、実機のバス占有率の
  測定値ではない。`GvramWait()` → `n80_crtc_gvram_wait()` は別で、グラフィックを
  表示して GVRAM を選んだとき、GVRAM 以外へのメモリアクセスにも待ちを入れる。
- [M198](M198_n88_memory_wait.md) の FH 以降のメモリウェイトは `machine/pccore.c` の
  `pccore_set_88_memory_wait()` がリセット時に決め、`pccore_88_memory_wait()` で
  NONE/OFF/ON がわかる。まだ速さは変わらない。mkII の DIP はこの設定とは別。
- VA・VA2 の互換モードは [M135](M135_compat_mode_timing.md) の命令別の表
  （`cpu/upd9002_upd70008.cpp` の `CompatInstructionCost()`、`CompatCost`）を使う。
  PC-8801 の S の割合は使わない。

## これまでの測定

- [Crazy Unit の PC-8801FH 測定](https://www7b.biglobe.ne.jp/~crazyunit/pc88.html):
  4MHz・メモリウェイト OFF で M1 の待ちが見えるのは N/V1S だけ。4MHz・ON と
  8MHz では、どのモードでも M1 単独の待ちによる差は検出されていない。ほかの待ちが
  ないという意味ではない。4MHz の 40h の入出力にも、メモリウェイトと BASIC モードに
  よらず追加の待ちは検出されていない。M1 とメモリウェイトの重なり方、他のポート、
  MA の各設定での待ち時間はこれだけでは決まらない。
- 同じ FH の 4MHz で、15/24kHz、20/25 行によって垂直同期は 55.416〜62.422 Hz。
  テキスト DMA 後に残るクロックは N/V1S で 2.87〜3.18 MHz 相当、V1H/V2 で
  3,993,600 Hz。M1 やメモリウェイトによる速度低下は別で、命令の実行速度ではない。
- Z80DIAG の `LOOP`（M203 実機測定記録（Git 外の引き継ぎ資料）、表示と計数は
  [`snapshot.asm`](../../../z80-measurement/src/lsx/snapshot.asm)）は DI で VRTC 1 周期に
  ループを回した回数。`vrtc_phase` の通常の反復経路は Z80 の公称 60 ステートで、
  VA 互換モードの実行クロック数ではない。区間の境界では分岐、呼び出し、復帰などの
  費用が別にかかる。ZEX の命令検査結果である CRC とは別。設定が記録から
  わからないところは `[UNKNOWN]` とし、今回の ON/OFF のどちらにも割り当てない。

| 機種・条件 | LOOP（10 進） | 画面の値（16 進） |
|---|---:|---|
| PC-8801MA V1S 4MHz | 782 | 030E |
| PC-8801mkII | 782 | 030E |
| PC-88VA V1 標準 | 1602〜1603 | 0642〜0643 |
| PC-88VA・VA2 V1 ハイスピード | 2526 | 09DE |

外部調査メモ（2026-12-20）は測る項目を選ぶための手掛かり。読み出しに一律 1 待ち、
M1 とほかの待ちが重なる、などは適用機種やサイクル数も含め、原典か実機で確かめるまで仮説。上の FH の値も
今回の 4 台の実測に代えない。

## 実機測定（WAITPRB、B1）

### 1. 測定プログラムを作る

この計画を保守者に見せ、**ここでいったん止める。** 確認後、自作の命令列とデータだけで
測る WAITPRB を作る。M203 の Z80DIAG 用 LSX ディスク（LSX-Dodgers、
[README](../../../z80-measurement/README.md)・[配布イメージ](../../../z80-measurement/images/)）で、
`ZDIDENT`・`ZDRUN` と同様に `WAITPRB.COM` を自動起動する。M203 v8 では PC-8801MA
（全モード）、PC-8801mkII、PC-88VA、PC-88VA2 で起動から完走まで確認済み。

WAITPRB 自身が通常の測定では割り込みを禁止し、CRTC・DMA を設定して表示条件を記録する。
測定区間には LSX の処理を入れない。ファイルの書き込みは測定区間の外で行う。
`ZDRUN` が `ZDnn.REC`・`ZDnn.LOG` を書くのと同様に、書き込み可能なディスクの複製に、
無効分も含む全回の生の計数値、有効・無効の判定とその理由、以下の測定条件をファイルに残す。
返却ディスクのファイルを `z80-measurement/results/` の一次資料とし、読み出せない場合に備えて
同じ条件と結果の要約を画面にも残す。

VA・VA2 も V1/V2 から起動する。少ない追加作業で済めば V3 から `BRKEM` で入った場合も
同じ測定項目で表を作り、起動方法ごとに比較する。V1/V2 からの測定の代わりにはしない。

B1 は Z80TIME 2 の拡張。`demos/z80-timing/` の実際の行一覧と WAITPRB の対応表を作り、
各行を「継承」「変更」「追加」「対象外」に分け、理由を書く。M135 の 46 命令・分類を
総行数とせず、基準行とネイティブ側の行も照合する（`N_TESTS equ 50`）。V1/V2 共通の
測定項目を優先し、V3 ネイティブ命令の調整はしない。

- 結果ファイルと各画面に WAITPRB の版、機種、モード、クロック、メモリウェイト設定、
  `IN 31h`・`IN 6Eh` の生の値を出す。写真 1 枚で条件がわかるようにする。
  PC-8801 は 79D5h の N88-BASIC の版も出す。
  31h の bit7・6 と、FH 以降の 6Eh の bit7（1 が 4MHz）を区別し、mkII に FH の
  判定を使わない。VA・VA2 は標準／ハイスピードも書く。表示条件と測定区間も各表に付ける。
- ON/OFF で IDENT を比べ、設定を読めるか確かめる。読めない間は保守者が設定を
  指定し、結果ファイルと画面に手指定と明記する。対象外と不明と OFF を区別する。
- できるだけ同じバイト数、同じ公称 T 数で、調べるサイクルの回数だけが違うループを対にする。
  ほかのサイクル数やバイト数、公称 T 数も変わる場合は、その差と理由を明記し、
  複数の測定行から求める係数を分離できるか確かめる。
  各行の命令列、配置、M1、オペランド読み出し、データの読み書き、I/O、内部サイクルの
  数と計数処理の費用を表にする。VA・VA2 は `CompatInstructionCost()` の命令別の
  基礎費用も別に扱う。当てはめ用の行だけから作る行列で、求める係数に対応する列が
  一次独立か測定前に確かめる。行を足しても分離できない待ちは合算値か `[UNKNOWN]`
  とし、個別の値は決めない。複数のアクセスを混ぜた検算用の行も作り、**当てはめに使う行と
  使わない行を測定前に固定する。**

| 行 | 変えるもの |
|---|---|
| M1・主 RAM | 命令フェッチ、データの読み出し、書き込みを別々に数える |
| I/O | 40h とほかの安全なポート、入力と出力。計時用の読み出しは対でそろえる |
| メモリの場所 | コードとデータの位置。主 RAM を基準にテキスト RAM、ROM（読み出し）、拡張 RAM、高速 RAM を比べる |
| GVRAM | 選択の有無、各プレーン・ALU、読み書き。選択中の主 RAM も測る |
| 割り込み受け付け | 通常の行とは別に、既知の割り込みを 1 回だけ許し、入口・復帰とハンドラの時間を分ける |

- 通常の行は割り込み禁止（DI）。CRTC の設定で 1 周期の長さが変わるので、VRTC だけから
  Hz を決めない。VRTC と OPN タイマをポーリングし、生の回数同士でなく、同じ物理量・
  単位に換算して照合する。比較量、単位、換算式、OPN タイマの設定・基準周波数・分解能・
  オーバーフローの計数方法、VRTC の境界検出方法、ポーリング遅延と量子化誤差の見積もりを
  測定前に仕様に定める。時間基準の許容差は WAITPRB 設計時にタイマの分解能、ポーリング遅延、
  境界誤差から求める。B2 の 2% は流用しない。**実機測定に進む前に数値を保守者に示し、
  承認を待つ。** 独立な二つの時間基準が許容差内で一致しないセルは `BLOCKED` とする。
- 各構成でタイマが使えるか事前に調べ、独立な二つの基準の照合方法を測定前に固定する。
  使えるモードではインターバルタイマ割り込みも別測定で照合する。第三の基準と合わない
  場合も合格とせず、原因を調べて保守者の判断を待つ。独立な二つの基準がそろわない条件は
  `BLOCKED` とし、代替基準と照合方法は保守者の承認を得てから使う。
- 割り込み受け付けは DI ループとは別に、割り込みなしの対照行との差を時間で測る。
  測定単位、要求発生から命令境界までの遅延、受け付け、スタック書き込み、ハンドラ、
  復帰の切り分け方と専用の合否判定方法を測定前に確認する。IACK 単独の費用を分離できない
  ときは合算した区間と時間を記録する。ループ回数の誤差式は使わない。
- VRTC の端に合わせ、フレーム全体、垂直帰線期間だけ、表示期間だけの 3 通りで測る。
  テキスト、DMA、グラフィックの ON/OFF、GVRAM 選択、15/24kHz、20/25 行などは
  基準から一つずつ変える。区間をはみ出した回は分ける。
- 実機測定は有効 5 回とし、追加測定の条件、無効とする条件を測定前に固定する。
  無効分も含めて全回の生データと判定理由を保存し、都合のよい値だけを選ばない。
  同じ機種・設定・行・コードとデータの配置・測定区間での実機の有効 5 回から、ばらつき `S = (最大値 − 最小値) ÷ 中央値 × 100%`
  を求める。`S > 5%` なら再測定し、なお 5% を超える行は `BLOCKED` として保守者が個別に判断する。
  中央値ゼロ、オーバーフロー、分解能不足は
  判定不能とし、測れない行を 0 としない。短すぎるときは測定区間の取り方を見直す。

### 2. 保守者が実機で測る

自動起動、条件と要約の表示、計数、結果ファイルの保存と終了を確認したら、操作手順とともに保守者に渡し、
**実機の結果を待つ。**

| 機種 | モード | クロック・速度 | メモリウェイト | 組数 |
|---|---|---|---|---:|
| PC-8801MA | V1S・V1H・V2 | 4・8MHz | 各組で OFF・ON | 12 |
| PC-8801mkII | N88（V1） | 4MHz | SW1-7 OFF・ON | 2 |
| PC-88VA | V1・V2 | 標準・ハイスピード | 設定の有無も記録 | 4 |
| PC-88VA2 | V1・V2 | 標準・ハイスピード | 同上 | 4 |

mkII はスイッチの位置をそのまま記録し、どちらで何が遅くなるかを測る。MA は
すべての行で ON/OFF を対にする。機種にない領域や機能は理由を付けて対象外とする。

### 3. vaeg と比べる（まだウェイトを変えない）

実機の計 22 組に対し、同じ WAITPRB、同じ条件で変更前の vaeg の表をとる。
ただし PC-8801mkII の SW1-7 は変更前の vaeg では未対応（`sdl2/dipsw.c` の `UNSUP`）。
共通の基準値を実機の OFF・ON 双方と比べるが、どちらの再現結果ともみなさない。
両設定を独立に再現する比較欄は `BLOCKED` とし、実機の時間基準が確立できない場合と
区別する。

機種・設定・行・コードとデータの配置・測定区間別に、実機と vaeg の回数、ばらつき、差を並べる。
各組で独立な二つの時間基準が事前に決めた許容差内で一致し、フレーム長と CPU の速さを
区別できたことが B1 の合格条件。時間基準が合わないときや条件が
読めないときは**ここで止め、保守者に再測定か範囲の判断を頼む。**

[精度向上計画](../plans/z80-accuracy-wait-plan.md) §6 B1・§7・§9・§10 D2 に従い、
**生の測定表の公開も B1 の合格条件**とする。

- `z80-measurement/results/` 以下に `raw/`、`manifest.sha256`、`README.md` を設ける。
  返却ディスクから読み出した公開可能な結果ファイルを転記せずそのまま `raw/` に置き、
  各ファイルの SHA-256 を `manifest.sha256` に記録する。
  `README.md` には、各結果を機種、モード、クロック、設定、測定日、測定プログラムの版・コミット、
  公開可能な測定プログラムおよび配布イメージの SHA-256 に対応付けて記録する。
  `full` / `reduced` の別と理由、`PASS` / `FAIL` / `BLOCKED` / `NOT_RUN` を記録する。
- 写真と返却ディスクそのものは Git 外に置く。返却ディスクを読み出せない場合に限り、
  写真の条件と要約を代用し、直接出力とは区別する。画面の行・桁を保って二度独立に転記し、
  突き合わせて不一致箇所を原画で検算する。要約から各回の生の計数値を推定しない。
- 比較表と当てはめ結果は `z80-measurement/analysis/` のスクリプトで再生成し、
  派生結果を手で直さない。公開する測定結果と派生表のライセンスは `CC0-1.0`。
- 開示は AGENTS.md を優先する。非公開入力の識別情報・ハッシュ・使用実績など、承諾の
  要る記述は文面と掲載先を示して事前に確認する。公開に必要な承諾が得られなければ、
  非公開のまま合格とせず、保守者の判断を待つ。

## 実装（測定後）

### 4. 機種ごとに待ちを決める

- B2: VA でないメイン CPU の `BusWaitsApply()` 周辺で、M1、固定の読み出し待ち、
  書き込み、I/O、領域別の待ちを分け、メモリウェイトの ON/OFF と 8MHz の効果を
  差から求める。S の表示待ちの条件で H の固定待ちまで抜けないようにする。
  同じ待ちを M1 と読み出しの両方に足さない。PC-8801mkII の SW1-7 に実測差が出た場合、
  M209 で設定・保存・リセット時のラッチ・バスウェイト経路での待ちの処理まで実装する。
- サイクルごとに分けられるものは整数の待ちで表す。表示 DMA は CRTC の周期、行数と
  表示状態からバスをとる時間を求め、測れた範囲で M180/M181 の割合を置き換える。
  平均の割合で近似したところはそう書き、従来値がどの設定に近かったかも示す。
- B3: **B1 完了後、当てはめを始める前に**、VA・VA2 別の許容値案、従来の 10% を残す行と
  理由を保守者に示し、**承認を待つ。** 原則として 10% より緩めない。
  VA と VA2 を別々に比べ、M135 の命令別の表に新しい行とテキスト RAM、GVRAM、
  ROM、I/O などアクセス先ごとの費用を加える。もとの表に含まれる費用を二重に足さない。
- B5: PC-8001、PC-8001mkII、PC-8001mkIISR、無印 PC-8801、PC-8801mkIISR・mkIITR・
  mkIIFR・mkIIMR、FH・MH など、今回測らない機種は、どの機種のどの条件から何を借りたか、
  機種別に理由とともに `[INFERRED]` と書く。FE・FE2・MC など後期機種の通常速度も同様。
  FE2・MC の 8MHzH は推定の対象にも含めない。
  無印 PC-8801 で M180 の調整しか根拠がないところは残す。実測 `[MEASURED]`
  と推定、未確認 `[UNKNOWN]` を混ぜない。

### 5. 合格条件

変更後も同じ表を作る。通常の行は機種・設定・行・コードとデータの配置・測定区間別に、
回数の中央値で誤差 |vaeg − 実機| ÷ 実機を求めて判定する。機種や行を平均して外れを隠さない。

- VA 以外: 各組で、当てはめた行も、当てはめに使わなかった検算用の行も、実機との
  誤差が **2% と実測のばらつきのうち、大きい方を超えない**。
- PC-8801mkII の SW1-7 は、変更後も速度の判定と設定の独立再現の可否を別に記録する。
  実機の OFF・ON の速度差の検出に B2 の合格基準を機械的に流用しない。時間基準の不一致、
  分解能不足、過大なばらつきなどによる判定不能は「速度差なし」と扱わない。
  - 速度差が認められた場合は、設定・保存・リセット時のラッチ・バスウェイト経路での待ちの
    処理を M209 で実装し、変更後の vaeg で両設定を独立に再現して、それぞれ実機と比較する。
  - 有効な測定で速度差が認められなかった場合は、変更後の vaeg の共通の基準値を実機の
    OFF・ON 双方と比較し、それぞれの速度基準を判定する。設定の独立再現は未対応と明記し、
    速度の一致を設定機能の実装済み判定としない。
- VA・VA2: 機種ごとに従来の 10% から、ばらつきの許すところまで上の基準に近づける。
  検算用の行も事前承認を得た同じ基準で判定し、当てはめ後の誤差を見て基準を変えない。
- 基準を満たさない行、測れない条件は明記し、**範囲や基準を変える前に保守者の判断を待つ。**

## 確認

- WAITPRB の実機・変更前・変更後の表と Z80DIAG が表示する `LOOP` を照合する。`LOOP` に合わせて
  待ちを決め直さない。M208 の命令の結果も変わっていないことを確かめる。
- [M180](M180_8801_wait.md)・[M181](M181_8801_port_sound.md) のビープとポートの音を
  表示中・DMA 停止・CRTC 停止で比べる。音程、テンポ、フレーム周期の揺れが変わったら
  旧値と新値、どの待ちの実測で変わったかを保守者に説明する。期待値だけを変えない。
- `88-memory-wait` では対象機種・対象外の判定とリセット時のラッチの検査を維持する。
  `M198_MEMWAIT_BUS_TIMING_CHANGED` と `M198_MEMWAIT_GVRAM_TIMING_CHANGED` は実測に
  基づいて変更が必要な箇所だけ更新する。下位関数で差が出ない設計ならその検査を残し、
  新しいバス経路で ON/OFF の効果を検査する試験を追加する。
- `88-beep`、`88-bus-share`、`88-gvram-wait`、`88-portsound`、`beep-clock-position`
  と新しい待ちの試験、全 selftest・ctest、`tools/repo/check_encoding.py`、
  `check_eol.py`、`check_case.py`。ホスト負荷による実時間のタイムアウトは記録し、
  再実行で消さない。`PASS`、`FAIL`、`BLOCKED`、`NOT_RUN` を分ける。
- 確かめた不具合、原因、修正と確認、修正コミットを
  [bug-fixes.md](../../modernization/bug-fixes.md) に記録する。

## G209 の事前確認（未実施）

- mkII・MA で CPU が駆動するビープとポートの音について、ウェイト変更前後の音程と
  発音タイミングの揺れを比べる。
- メディア・デモの全回帰と実画面の回帰確認はともに `NOT_RUN`。保守者の指示があれば実施する。
- 追加測定案（未実装）：mkII の 7FFFh/8000h 境界の両側でウェイトを比べるプローブ。

## G209（保守者の確認）

push した候補を `tools/release/build-mingw-macports.py`（`--build-track m209`、
Docker なし）でクリーンビルドする。静的リンクした `vaeg.exe` の絶対パス、SHA-256、
`BUILD-REPORT.md` の絶対パスとコミットを保守者に渡す。V3 起動、同梱 VA デモ、OS の
起動と簡単な操作を確認してもらい、**G209 の合否を待つ。** マージ前にメディア・デモの
全回帰と画面の自動確認をそれぞれ行うか尋ね、回答を記録する。見送りは `NOT_RUN`。

## 未解決・持ち越し

- MA で V1H/V2 の 4MHz だけ SCF/CCF 後に F の bit5/bit3 が残る理由、mkII の bit5 の揺れ、
  以前の MA V1H/V2 4MHz の ZEXALL の CRC が回によって違った理由（426c1eb9、06c1ed2e、
  ee047ed3）は未解決。ウェイトが原因とは決めない。
- ctest `vaeg_upd780_fdc_payloads` は前回スキップ。必要な入力がそろうときに再実行する。
