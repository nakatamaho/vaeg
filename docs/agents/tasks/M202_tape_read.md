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

# M202 — テープ（T88）の読み込みが途中で失敗する件の調査と修正

Status: **Implemented; G202 human gate PENDING.**
Branch: `milestone/m202-tape-read`; commit prefix `M202:`.

## 依頼（保守者、2026-12-08）

正常と思われるテープのイメージ（T88）が読めない。タイミングがずれている
感じがする。必要ならマイルストーンを一つ切って調べる。

次の形の T88 の読み込みが途中で失敗する（保守者の報告）。

- **T1**（N88-BASIC V1。マシン語モニタでテープから読む作り）: `mon` で
  モニタに入り、`R` でテープを読むと `?` を出して止まる。
- **T2**（N88-BASIC V1。BASIC のローダーから続けてマシン語を読む作り）:
  読み込みの途中で再起動する。

## 現状（2026-12-08、main `50e80ef5`）

- テープは `io/cmt.c`（M103j、M106）。T88 のデータのタグ（0101h）の
  バイトを、8251 のボーレート（600／1200、ポート 30h のビット 5-4）の
  1 バイトの時間ごとに渡す。ブランク（0100h）、スペース（0102h）、
  マーク（0103h）のタグは、記録された長さで時間を取る（M106）。
- 次のバイトは、ゲストが前のバイトを読んでから用意する。ゲストが読まない
  間、テープは止まっているのと同じで、バイトが失われることはない。実機の
  テープは、モーターが回っている間はゲストが読まなくても進む。

## 範囲（案、着手時に確定）

1. 失敗する箇所（どのブロック、どのバイト、ゲストが待っている状態）を
   突き止め、合成のテープイメージで再現する。
2. 原因を直す。候補: ゲストが読まない間もテープを実時間で進め、読まれ
   なかったバイトを失わせること（8251 のオーバーラン）、ブロックの間の
   長さと高速読み込みでの短縮、キャリアと 8251 の状態。BASIC の
   `LOAD "CAS:"`、`BLOAD`、モニタの `R` が今までどおり読めることを確かめる。
3. 合成のテープイメージで回帰テストを足す。
4. ゲストから見える誤りを直すので、`docs/modernization/bug-fixes.md` に
   記録する。

## 実装と合成回帰テスト

- `io/cmt.c` は通常速度ではモーターが回っている間、ゲスト時刻でテープを
  進める。RXE は受信だけを制御し、未読の受信データは次のバイトで上書きする。
  モーターを OFF にすると即時停止し、位置と、次のバイトまたはトーンの
  切り替えまでの残り時間を保持する。
- 高速読み込みでは、実機のボーレートを前提にしたゲストの受信処理よりも
  1/16 に短縮したバイト間隔が短く、通常速度と同じ上書きではデータが失われる。
  受信有効時に次のデータバイトの期限が来ても RXRDY が立っていれば、
  位置とテープ時刻を進めずに待ち、ラッチを読んだ時点からそのバイトの間隔を
  取り直す。マーク・スペース・無信号の長さは従来どおり 1/16 とし、
  スペースが生成する `00h` はラッチが空いている場合だけ受信する。
- T88 のデータタグは記録された開始位置と長さ（1/4800 秒単位）を使う。
  タグの開始位置が前ブロックの終了より先なら、その間は無信号になる。
  重複する開始位置はファイル順と各タグの長さを優先し、後戻りしない。
  1200 baud の 44 tick/byte は 11 ビット時間に相当する。タイミングのない
  データと M106 のスペース中の `00h` には従来の 10 ビット時間
  （開始 1、データ 8、停止 1）を使う。スペース末尾の 1 バイト時間に満たない
  区間は `00h` を生成しない。長さが 0 のデータタグも、再生ボーレートでの
  10 ビット分（1200 baud では 40 tick、600 baud では 80 tick）を各バイトに
  加算してから、次のタグの絶対開始位置との差を無信号区間とする。
- raw と、有効なマークタグがない T88 は、モーターを始動するたびに
  合成スペースと合成マークを出す。この間、元のテープの位置と残り時間を
  変えない。高速読み込みではテープ時間を 1/16 とし、合成スペースは省くが、
  BASIC が待つ合成マークは残す。
- 旧実装は読み出しに連動してテープを進め、さらにデータ中も 40h bit 2 を
  立てていたため、キャリアを待つローダーが前ブロックの残りを次ブロックの
  先頭として読んでいた。カセットのキャリア検出を 2400 Hz のマーク区間に
  限定し、データ・スペース・無信号では 0 とする。
  `cmt_carrier()` の実装側の呼び出し元は `io/sysportva.c` の 40h 入力だけで、
  シリアル DCD の分岐は変更しない。既存 BASIC のブロック読み込みはマークを
  待つ経路であり、データ中のキャリアには依存しない。
- 本体リセットではイベントキュー消去前に再生位置と期限を保存する。
  153h でネイティブモードへ切り替えると一時停止し、88 モードに戻ると再開する。
  未読データを保持したまま RXE を再有効化したときはテープの期限をずらさず
  RXRDY 割り込みを再試行する。8251 の内部リセットでは受信ラッチを空にする。
- `vaeg_cassette_tape`（CTest の `romless` ラベル）は、合成 T88 の二重終了
  レコードから次のブロックへの移行、読み続けた場合の順序、即時停止と再始動、
  マーク・スペース・無信号の境界を通常速度と高速読み込みで検証する。
  最初の終了レコード直後に停止・再始動し、8251 の受信を止めて 40h bit 2 を
  ポーリングする。重複レコード中は 0、続くマークで 1 になり、受信を許可すると
  次ブロックの先頭が届くことを、240 tick のマークと 39 tick のスペースだけを
  挟む短いリーダーでも確認する。また、バイト途中の停止で位置と期限を保持する
  ことを確認する。先頭マーカーだけを書き換える負例は RXRDY と後続バイトの
  一致も確認して `M202_CMT_NEXT_RECORD` を要求する。
  raw、データのみ T88、スペースとデータのみの T88 では、途中から再始動しても
  合成マークを検出し、保存した残り時間の後に次のデータを受け取れることを確認する。
  スペースの `00h` と、長さ 0 のデータから絶対時刻付きマークへの移行
  （1200 baud の前方ギャップ、600 baud の重複）も検証する。
  短いスペース、リセット、モード切り替え、RXE、録音の確認も残す。
  通常速度での上書き検証に加え、高速読み込みでは各バイトを数バイト分の
  時間だけ未読にしても、全バイトを順に受信でき、停止後のバイト期限は
  読み出しを起点とすることを確認する。終端スペースは未読バイトを上書きせず、
  マークに切り替わる期限もずれない。データの上書きだけを再有効化する
  単一変更の負例は `M202_CMT_FAST_OVERRUN` で失敗する。
- BASIC の `LOAD "CAS:"`、`BLOAD` とモニタのコマンドを通した確認は G202 に残す。
- 高速読み込みでは、BASIC の読み込みが終わりを検出できずに後続のスペースの
  `00h` まで読み、`?BO Error` で終わる場合がある。受信の待ち合わせだけでは
  直らない。保守者の判断（2026-12-08）により M202 では扱わず保留とし、
  G202 は通常速度で判定する。

## G202（人のゲート、案）

標準のゲートと、上の T1 と T2 の形の T88 が最後まで読めて起動すること。
