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

# M209 第2回　WAITPRB1-R2　操作票（2026-12-24）

**build B51EC800**。対象は PC-8801MA と PC-8801mkII だけ。計3枚・10条件。
旧版 CF8BD840 の結果はそのまま復号できます。新版は別の複製で開始し、旧版の記録は残してください。
[第2回の設計](../../../../docs/agents/research/M209_r2_design.md)／[収録一覧](LISTING.md)。
第1回のディスクや結果を使い回さないでください。

## 準備

下の原本 `.d88` を各1枚、書き込み可能な複製にしてドライブ1で使用します。
`.d88.xz` から作る場合は `xz -dc m209-waitprb-r2-ma-1.d88.xz > m209-waitprb-r2-MA-1.d88` のように展開し、末尾の SHA-256 を確認してください。
各ディスク内では**順不同、各条件1回だけ**です。同じディスクの次の条件は、初期化せずそのまま追記します。

|ディスク|機種・モード|4 MHz OFF / ON|8 MHz OFF / ON|保存範囲（実行順）|
|---|---|---|---|---|
|MA-1|MA V1S|01 / 02|03 / 04|WP00–07、08–15、16–23、24–31|
|MA-2|MA V1H|05 / 06|07 / 08|WP00–07、08–15、16–23、24–31|
|MKII|mkII V1S|13 / 14|なし|WP00–06、07–13|

- MA：セットアップで BASIC モードとメモリーウエイト（MW）を設定・保存。周波数は本体スライドスイッチで選択。V1S/V1H と 4/8 MHz は別の設定です。
- mkII：SW1-1 OFF（N88-BASIC）、4 MHz 固定。13 は SW1-7 OFF、14 は ON。画面の V1S は N88 V1 を指します。

## 操作（1条件4分以内が目安）

1. 電源を切ってスイッチを変更し、必要な設定を済ませます。表示設定や音源は変えず、対応する複製を入れて電源から起動します。
2. `WAITPRB1-R2`、`build B51EC800`、`DISK`、`DETECTED  AUTO` の機種、`MODE`、`CLOCK` を照合します。最初は `CELL --` で正常です。機種キーはありません。V2 起動時は `EVIDENCE` に N88 BASIC V1・V2 の両版（MA なら `BASIC=1.9` と `V2=2.3`）が出ます。V2 は対象外なので `IDENT ERROR` で停止します。再起動せず、下記の中断手順に従って画面全体を撮影し、連絡してください。
3. 実際に設定した MW または SW1-7 を **`0`（OFF）か `1`（ON）** で入力します。リターン不要。入力だけでは本体設定は変わりません。測定中、一時的に文字が消えたり乱れたりします。操作せず待ってください。
4. `DONE` で停止したら `CELL` と設定、`SAVED WPnn-WPnn` の両端と `BOOKS 8/8`（mkII は `7/7`）を確認します。保存範囲はセル番号でなく、そのディスクで何番目に実行したかで決まります。`CONDITIONAL / NOT B1` は診断用の意味です。
5. アクセス終了を確認し電源を切ります。次の条件も同じ複製から再起動します。終わったら本体設定を戻し、書き込み後の各ディスクを丸ごと `.d88` で読み出し、`~/work/tmp/m209-waitprb-r2-<ラベル>.results.d88` に置いてください。原本は上書きしません。

## 異常時

`IDENT ERROR`、`SAVE_ERROR`、条件・保存範囲の不一致、または入力後4分を過ぎても完了しない場合（黒画面のままの場合を含む）は中断し、連絡してください。キー入力・交換・再起動はしません。**写真は `IDENT ERROR` または `SAVE_ERROR` のときだけ**画面全体をお願いします。アクセス中は取り出さず、指示を待ってください。途中のディスクも消さず、全体を返却してください。

## 原本 SHA-256（書き込み前）

```text
d8a8a64304c430362b06a63bf2eab6a25483b385a24c1b9944ce290845251812  m209-waitprb-r2-MA-1.d88
89f66c5bc87de55f889d7af0baaeb0d7c7248472a8a6e252df8ce6187029ded0  m209-waitprb-r2-MA-2.d88
01637b1172222be4d0ea09da028bd538d0ac05acfc58de5795b0ffb422ba2d4b  m209-waitprb-r2-MKII.d88
```

## 再生成・検査（開発者向け）

z80asm 1.8、固定版の MIT LSX-Dodgers 1.67a を使用します。`build` でキャッシュを準備後、`--check` はオフラインで全3枚と目録を再生成・比較します。

```sh
python3 z80-measurement/build.py --assembler z80asm --carrier waitprb-r2 --output-dir "$scratch/raw" build
python3 z80-measurement/build.py --assembler z80asm --carrier waitprb-r2 --output-dir "$scratch/xz" listing
python3 z80-measurement/build.py --assembler z80asm --carrier waitprb-r2 --check
ctest --test-dir "$build" -R 'vaeg_waitprb_(r2|guest)' --output-on-failure
python3 z80-measurement/analysis/waitprb.py "$returned_d88"
```
