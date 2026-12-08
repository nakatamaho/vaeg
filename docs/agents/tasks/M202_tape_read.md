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

- `io/cmt.c` はモーターが回っている間、ゲスト時刻でテープを進める。
  RXE は受信だけを制御し、未読の受信データは次のバイトで上書きする。
  ローダーが最初の `':' 00h` を読んですぐに 30h のモータービットを落とすと、
  即時停止では重複レコードや末尾バイトが再始動時に残る。読み込み時の
  モーター ON → OFF では、`CMT_COAST`（テープ時間で 100 ms）だけ進め、
  その間に完了したバイトは受信ラッチや RXRDY に渡さない。これはリレーの
  解放とテープの減速の近似であり、実測値ではない。惰走後の位置と次の期限
  までの残り時間は保持し、惰走中に ON に戻した場合はそのまま走行を続ける。
- T88 のデータタグは記録された開始位置と長さ（1/4800 秒単位）を使う。
  タグの開始位置が前ブロックの終了より先なら、その間は無信号になる。
  重複する開始位置はファイル順と各タグの長さを優先し、後戻りしない。
  1200 baud の 44 tick/byte は 11 ビット時間に相当する。タイミングのない
  データと M106 のスペース中の `00h` には従来の 10 ビット時間
  （開始 1、データ 8、停止 1）を使う。スペース末尾の 1 バイト時間に満たない
  区間は `00h` を生成しない。有効なトーンタグがないデータだけの T88 には
  raw と同じ合成リーダーを付ける。高速読み込みでは raw とデータだけの
  T88 の合成スペースを省くが、BASIC が待つ合成マークは残す。マークや惰走を
  含め、高速読み込みのテープ時間は 1/16 とする。
- モーターを時間を置かずに再始動すると惰走は進まない。旧実装はデータ中も
  40h bit 2 を立てていたため、キャリアを待つローダーが前ブロックの残りを
  次ブロックの先頭として読んでいた。カセットのキャリア検出を 2400 Hz の
  マーク区間に限定し、データ・スペース・無信号では 0 とする。
  `cmt_carrier()` の実装側の呼び出し元は `io/sysportva.c` の 40h 入力だけで、
  シリアル DCD の分岐は変更しない。既存 BASIC のブロック読み込みはマークを
  待つ経路であり、データ中のキャリアには依存しない。
- 本体リセットではイベントキュー消去前に再生位置と期限を保存する。
  153h でネイティブモードへ切り替えると一時停止し、88 モードに戻ると再開する。
  未読データを保持したまま RXE を再有効化したときはテープの期限をずらさず
  RXRDY 割り込みを再試行する。8251 の内部リセットでは受信ラッチを空にする。
- `vaeg_cassette_tape`（CTest の `romless` ラベル）は、合成 T88 の二重終了
  レコードから次のブロックへの移行、読み続けた場合の順序、惰走と再始動、
  マーク・スペース・無信号の境界を通常速度と高速読み込みで検証する。
  30h で停止し、再開時に 8251 を初期化して、最初の RXRDY が次ブロックの
  先頭バイトであることを確認する。`CMT_COAST` だけをゼロにした負例は
  `M202_CMT_LEFTOVER`。先頭マーカーだけを書き換える従来の負例は、RXRDY と
  後続バイトの一致も確認して `M202_CMT_NEXT_RECORD` を要求する。
  惰走する時間を与えずにモーターを再始動するケースでは、8251 をリセットし、
  受信を止めて 40h bit 2 をポーリングする。重複レコードのデータ中は 0、
  続くマークで 1 になり、受信を許可すると次ブロックの先頭が届くことを
  通常速と高速の両方で検証する。データ中だけキャリアを立てる変更を加えた
  負例では、最初の受信が重複レコードであることを確認して
  `M202_CMT_CARRIER_DATA` で失敗する。
  従来のデータ中にキャリアを期待するアサーションは修正し、データだけの T88、
  短いスペース、リセット、モード切り替え、RXE、raw リーダー、録音の確認も残す。
- BASIC の `LOAD "CAS:"`、`BLOAD` とモニタのコマンドを通した確認は G202 に残す。

## G202（人のゲート、案）

標準のゲートと、上の T1 と T2 の形の T88 が最後まで読めて起動すること。
