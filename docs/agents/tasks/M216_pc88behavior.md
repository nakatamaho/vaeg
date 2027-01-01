<!--
Copyright (c) 2027 Nakata Maho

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

# M216 — 互換 ROM PC88Behavior の同梱と Behavior モード

Status: **ON HOLD (maintainer, 2027-01-01); implemented on the branch, not merged; G216 NOT_PASSED.**
Branch: `milestone/m216-pc88behavior`; commit prefix `M216:`.

## 依頼（保守者、2027-01-01）

[PC88Behavior](https://github.com/uraraworks/PC88Behavior)（PC-8801 の ROM の
クリーンルーム互換実装）を `extra` に同梱し、Behavior モードを作る。

UI からも選べるようにする。PC-88VA2/VA3 のメニューからも、PC-8801/8001 の
メニューの PC-8001 の上の `88Behavior` からも、`V2 (8MHz)`、`V2 (4MHz)` などで
選べること（文言は適切に）。

## わかっていること

- PC88Behavior は MIT License（Copyright (c) 2026 Masakazu Yonehara）。公式 ROM の
  バイト列を含まない、と配布元が明記している。BASIC の数値演算部には
  GW-BASIC（MIT License）由来の移植を含む。
- `python3` だけで、`n88`、`n88_0`〜`n88_3`、`disk`、`font`、N-BASIC の領域の
  ROM（中身は N88-BASIC の続きで、N-BASIC ではない）と、漢字 ROM 2 本を
  組み立てられる。コミット `003c764315544b61d87fab7a6dc4e180c4d169a1` では、
  2 回の組み立て（漢字 ROM を除く）が一致した。
- フォントは unscii-8（パブリックドメイン）、美咲フォント（改変、複製、再配布
  とも自由、無保証）、東雲フォント（パブリックドメイン）。前の 2 つは組み立ての
  ときに取得し、SHA-256 で確かめる。
- PC-8801mkIISR の ROM の役割とファイルの大きさが合うので、機種の ROM として
  読み込ませるための変更は要らない。
- vaeg は PC-8801 の機種も、VA のファームウェアの V1/V2 起動を通して動かす
  （[PC-8801 machines](../../modernization/pc8801-machines.md)）。VA の ROM が
  ないと、この ROM だけでは画面は黒いままである。
- 配布元が挙げる未対応: `TIME$`、`DATE$`、漢字、公式 BASIC の通常の `SAVE` 形式の
  読み込みなど。実行は公式 ROM より遅い。市販ソフトの対応は着手段階。

## 範囲

### 段階 1: 同梱

1. 組み立てた ROM を `extra/PC88Behavior/` としてリポジトリに置く。元のコミット、
   各ファイルの SHA-256、ライセンス全文（PC88Behavior、GW-BASIC、各フォント）を
   添える。
2. 固定したコミットから組み立て直して一致を確かめるスクリプトを `tools/` に置く。
   ROM は手で書き換えない。直すときは配布元に知らせ、コミットの固定を進める。
3. Windows、Linux、macOS のパッケージと Web 版に入れる。

### 段階 2: Behavior モード

1. 起動メニューから選べるようにする。
   - `起動 -> PC-8801/8001`: いちばん上（PC-8001 の上）に `88Behavior`。
   - `起動 -> PC-88VA2/VA3`: 下のほうに同じ `88Behavior`。
   - 中の項目は FH 以降の機種と同じ `V2 (8MHz)`、`V2 (4MHz)`、`V1H (8MHz)`、
     `V1H (4MHz)`、`V1S (8MHz)`、`V1S (4MHz)`。N は出さない。
   コマンドラインは `--extra-machine PC88Behavior`。
2. 画面の文字は日本語と英語の両方を入れる。
3. 情報に、公式の BASIC ではないことと、作者、ライセンスを示す。
4. 使用者の `extra/<機種>/` の ROM は、今までどおり優先して使い、混ぜない。

### 段階 3: VA の ROM なしの起動

1. VA のファームウェアが V1/V2 の起動までに設定する状態（メモリ、I/O、TSP、
   パレット、FDD ユニット）を調べ、Behavior モードだけが使う自作の初期化で
   置き換える。VA の ROM の内容は写さない。
2. VA の ROM がそろっていないときは、Behavior モードで起動する。そろっている
   ときの動作は変えない。
3. Web 版も、ROM を選ばずに BASIC が始まるようにする。

段階 3 が見込みより大きいときは、段階 1 と 2 だけでゲートにするかを保守者に
相談する。

## 範囲外

- PC88Behavior そのものの修正や機能の追加、市販ソフトの互換性。
- VA の V3 モードと PC-8001 の互換 ROM。

## 検証

- 同梱した ROM が、固定したコミットからの組み立てと一致する。
- ROM のない環境で起動し、計算、`FOR`、`LINE`、`CIRCLE` の画面を確かめる
  （ROM が自由に配布できるので、CI でも実行する）。
- 空のデータディスクで `SAVE ,A`、`FILES`、`LOAD` を確かめる。
- VA の ROM があるときの既存の起動（V3、V1/V2、PC-8801、PC-8001）が変わらない。
- `vaeg_ui_text`、`vaeg_ui_text_coverage`、ローカルの ctest。

## 実装

- 段階 1: `extra/PC88Behavior/`、`tools/pc88behavior/build.py`、各パッケージ。
- 段階 2: 起動メニューの `PC-88VA2/VA3` と `PC-8801/8001` の両方に `88Behavior`。
- 段階 3: `io/n88boot.c`。VA のファームウェアを使わず、リセットのときに自作の
  初期化で始める。ほかの ROM の有無にかかわらず同じ経路である。仕組みと制限は
  [PC-8801 machines](../../modernization/pc8801-machines.md#88behavior-m216)。

| 確認 | 結果 |
|---|---|
| `tools/pc88behavior/build.py` の組み立て直しとの一致 | PASS |
| `vaeg_pc88behavior_boot`（ROM なしの起動、計算、`FOR`、`LINE`、`CIRCLE`、`SAVE ,A`、`LOAD`、ステートの保存と復元） | PASS |
| ローカルの ctest 212 件（一部は入力がなく skip） | PASS。`vaeg_hostdrv_linux_write` と `vaeg_hostdrv_linux_retirement` は並列実行では時間切れ、単独では PASS |
| 日本語と英語のメニューの表示 | PASS |

独立レビュー（pi、2027-01-01）の指摘のうち、次を直した: リセット時の時計、
パレットの赤の残り、`READ ID` の順序、N モードの設定が残った起動、別機種との
ステートの取り違え、自動起動後にメニューで選んだ機種の保存、前の機種の ROM の
残り、Web 版の FDD1、組み立てスクリプトの削除、ROM とライセンスの固定。
直していないものは
[bug-fixes.md の Open Defects](../../modernization/bug-fixes.md#open-defects) にある。

## 保留（保守者、2027-01-01）

PC88Behavior は BASIC として使えるが、公式 ROM の内部ルーチンを直接呼ぶソフト
（DISK BASIC など）は動かない。配布元の対応が進んでから再開する。main には
入れない。

再開するときに行うこと:

1. 配布元の新しいコミットを確かめ、`PINNED_COMMIT` を進めて組み立て直す
   （保留の時点の最新は `003c764`）。
2. FDC の終了信号（TC）: 互換 ROM の FDD ユニットは、複数セクタの読み込み
   （要求 02）の最後のバイトから TC までが長い。`io/fdc.c` は最後のバイトの
   あと CRC 2 バイト分（約 64 µs）で `ST0=40h`、`ST1=80h` として終えるので、
   ユニットは読み直しを繰り返す。受付時間を延ばす試験は未コミットで、V2 では
   延ばしても止まる（原因は未調査）。
3. ディスクから起動するソフトの対応範囲を、メニューと文書に書く。
4. 候補を作り直し、G216 を行う。

## G216

保守者が Windows 版で、(1) VA の ROM を置かないフォルダーから起動して BASIC が
使えること、(2) 英語と日本語の表示、(3) 普段の ROM での標準の確認（V3 の起動、
VA のデモ、OS の簡単な操作）を見る。
