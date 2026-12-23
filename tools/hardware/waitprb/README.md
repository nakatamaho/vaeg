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

# WAITPRB1-R1 — 実機測定用ディスク 6 枚

第2回の MA・mkII 用は別の [WAITPRB1-R2（3枚・操作票）](r2/README.md) です。

ビルド `1176AEDD`。MA・mkII・VA・VA2 の待ち時間を調べる第1回の診断用で、
B1 の合否は判定しない。[操作票](#operator)・[設計 §9](../../../docs/agents/research/M209_waitprb_design.md#r1)・
[収録ファイルとライセンス](LISTING.md)・[配布対象](ALLOWED)・[SHA-256](SHA256SUMS)。
通常版の `waitprb-lsx.d88` とは別物。記録済みのイメージは Git に入れない。

## 展開と書き込み

このディレクトリで、空の作業用ディレクトリを `OUT` に指定して実行する（Bash）。
配布ファイル名は小文字、展開先は操作票のラベルに合わせる。

```bash
set -e
for label in MA-1 MA-2 MA-3 MKII VA VA2; do
    name=m209-waitprb-r1-$label.d88
    xz -dc "${name,,}.xz" > "${OUT:?}/$name"
done
grep '\.xz$' SHA256SUMS | sha256sum -c -
grep '\.d88$' SHA256SUMS | (cd "$OUT" && sha256sum -c -)
```

各検査で 6 件の OK を確認する。D88 対応の書き込みツールで 2D のセクタ ID と
混在するセクタ長を保って書く。D88 をベタ書きしない。書き込み先と初回の
読み戻しを確認してから、下の操作票に従う。

## 再生成と検査

リポジトリのルートから実行。`Z80ASM` は z80asm 1.8 のパス、`OUT` はツリー外の
新しい作業用ディレクトリ。初回は公開 LSX-Dodgers 1.67a の ZIP・ライセンスを
取得し、ZIP・内部イメージ・ライセンスの固定 SHA-256 を検査する。`--check` は
キャッシュのみを使い、6 枚と生成した目録を配布物にバイト単位で照合する。

```sh
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier waitprb-r1 --output-dir "$OUT/raw" build
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier waitprb-r1 --output-dir "$OUT/dist" listing
python3 z80-measurement/build.py --assembler "$Z80ASM" --carrier waitprb-r1 --check
python3 z80-measurement/tests/test_waitprb_disks.py
```

`build` は書き込み用 D88、`listing` は Python `lzma` の XZ（preset 6、CRC64、
タイムスタンプなし）と目録を出力する。最後の検査はアセンブラもキャッシュも不要。

<a id="operator"></a>

## M209 第1回　WAITPRB1-R1（診断のみ、2026-12-22）

**通常は写真不要。返すのは記録済みディスクを丸ごと読み出した `.d88` のみ。**
LSX-Dodgers 1.67a。mkII では起動時の高速 RAM 判定でのみ 32h を操作し、LD8X と WAITPRB は操作しない。
TR/TW は MA V1S で主 RAM、MA V1H・V2 と VA・VA2 で高速 RAM（いずれも F3C8h）、mkII は対象外。切替は自動。旧版と混用しない。

`m209-waitprb-r1-<ラベル>.d88`（共通ビルド `1176AEDD`、V2 起動時の `EVIDENCE` に BASIC V1・V2 両版を表示）。原本を残し、**書き込み可能な複製を各1枚、計6枚**用意する。
複製にラベルと下表の番号を記入する。1枚の中は各1回。表の順を推奨するが、順不同でもよい。保存範囲はセル番号でなく実施順に割り当てる。毎回、起動前に複製の該当番号に印を付ける。

| ラベル | 機種・モード | セル番号と本体設定（MA は MHz／メモリーウエイト） | 各セルの保存範囲（WP） |
|---|---|---|---|
| MA-1 | MA V1S | 01 4 OFF → 02 4 ON → 03 8 OFF → 04 8 ON | 00–07 → 08–15 → 16–23 → 24–31 |
| MA-2 | MA V1H | 05 4 OFF → 06 4 ON → 07 8 OFF → 08 8 ON | 00–07 → 08–15 → 16–23 → 24–31 |
| MA-3 | MA V2 | 09 4 OFF → 10 4 ON → 11 8 OFF → 12 8 ON | 00–07 → 08–15 → 16–23 → 24–31 |
| MKII | mkII | 13 SW1-7 OFF → 14 SW1-7 ON | 00–06 → 07–13 |
| VA | VA | 15 V1 標準 → 16 V1 高速 → 17 V2 標準 → 18 V2 高速 | 00–07 → 08–15 → 16–23 → 24–31 |
| VA2 | VA2 | 19 V1 標準 → 20 V1 高速 → 21 V2 標準 → 22 V2 高速 | 00–07 → 08–15 → 16–23 → 24–31 |

### 本体設定

- MA：BASIC モードとメモリーウエイトはセットアップで設定・保存。4/8MHz は本体のスライドスイッチで選ぶ。V1S/V1H と4/8MHzは別の設定。31h の目安は V1S=B9、V1H=F9、V2=79、6Eh は 4MHz=90、8MHz=10。
- mkII：電源を切って SW1-1 を OFF（N88-BASIC）に固定。4MHz 固定。13 は SW1-7 OFF、14 は ON。画面の `MODE V1S` はこの機種の N88 V1。6Eh は参考生値のみ。
- VA：本体正面のスイッチでモード・速度を選ぶ。VA2：セットアップで設定・保存。V3 は使わない。高速はハイスピードのこと。6Eh の目安は標準 FF／高速 7F。

### 各セルの操作（目安2〜4分／条件）

1. 電源を切ってスイッチを変更し、必要なセットアップを済ませる。標準音源のまま、走査・表示設定は変えず、他のソフトを起動しない。複製をドライブ1に入れ電源から起動。
2. 起動後、上部の枠で `build 1176AEDD`、`DISK`、`DETECTED  AUTO` の機種、`MODE`、`CLOCK`（VA 系は `SPEED STANDARD`／`HIGH`）を確認。判定時の `CELL --` は正常。**機種キーなし。VA・VA2 は何も押さない。** 自動で進む場合も枠は消えない。MA と mkII のみ `MANUAL MW` で実際の設定（MA のメモリーウエイト／mkII の SW1-7）を `0`（OFF）か `1`（ON）で入力。リターン不要。本体設定は変わらない。
3. 枠の下に `SAVED WPnn` が増える。画面が切り替わり `DONE` で停止したら、**セル番号・条件・保存範囲の両端を表と照合**する。例：`DISK MA-1  CELL 04`、`MW (manual) ON`、`SAVED WP24-WP31   BOOKS 8/8`（mkII は `7/7`）。`CONDITIONAL / NOT B1` は診断専用の意味。保存完了は全項目有効や B1 合格を意味しない。
4. アクセス終了を確認して電源を切る。別ソフトは続けて実行しない。同じ行の次のセルは設定を変え、**同じ複製から再起動**する。前の結果は消さず追記する。同じセルは繰り返さない。行が変わったら次の複製を使う。
5. 終了後は本体設定を戻し、各複製を丸ごと読み出して `m209-waitprb-r1-<ラベル>.results.d88` に置く。原本ではなく、書き込み後のイメージを返す。

### 異常時は中断

`IDENT ERROR`、`SAVE_ERROR`、ラベル・機種・条件の不一致、**`CELL`・保存範囲・冊数の不一致**、または5分以上進捗表示が変わらない場合（5Ch 選択異常などでは理由を表示せず停止することがある）は、**キー入力・ディスク交換・再起動をせず**連絡する。**`IDENT ERROR` または `SAVE_ERROR` が表示されたときだけ画面全体を撮影**する。アクセス中は取り出さない。指示を待ち、アクセス終了を確認し、その複製には次のセルも含め一切上書きせず、途中のファイルもそのまま丸ごと `.d88` で返す。

### 配布原本の SHA-256（書き込み前）

```text
d6e4e9781e7e01c2b80f94e1add27e9f1aee90f06c7f9ad781c314800e434d9a  m209-waitprb-r1-MA-1.d88
fcbaf46feefa5938da964cc79149dfdb7fa9b2d9ffd259d020f45b36734c0ede  m209-waitprb-r1-MA-2.d88
656881f0031e4bdacf20b6864515e714df8e4cb13f4d0880e815de2c7a96f631  m209-waitprb-r1-MA-3.d88
fbc7dbd31662ecf0354c9eb2b7c01b03fad439923c731ee33c6b6bde6e9838a8  m209-waitprb-r1-MKII.d88
09e0f88acb8aec101e1d5292d6be66b35b3697259601cee5c47546bff21449ac  m209-waitprb-r1-VA.d88
27f313307bb7c438c68a3a09f95a74669149ecd274cc02f0b2a22db20d9bbbe8  m209-waitprb-r1-VA2.d88
```
