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

# M174 — PC-88VA3 の 2TD（9.3M バイト）ドライブ

Status: **COMPLETE; G174 human gate PASSED**（保守者、2026-11-29 記録、
ゲートビルド `85635df1`）。マージ前の 2 つの検査（メディア／デモの回帰、
画面の自動テスト）は保守者の指示で実行し、マージ候補 `bcc30b2c` で合格
（[報告](../reports/m174_integration_qa.md)、レイアウトは APPROVAL_REQUIRED）。
main へ `--no-ff` でマージ（`bcc30b2c`）。自作 MS-DOS 4.0 プログラムに
よる INT B9H の確認は保守者の判断で後日に回した。リリースは未承認。
確認結果:

- With the VA2 ROM and PC-Engine 1.1: the setup screen shows the configured
  drive count; `FORMAT C:` reports 9,297,920 bytes total and usable; after
  `SYS C:` the machine boots from the 2TD drive with no floppy and the 2TD
  drive is A:. With two drives (booted from a floppy) the internal drive is
  C: and lists the system disk made on it, and the external drive is D:.

Branch: `milestone/m174-2td`（origin/main
[d0ef1ea1](https://github.com/nakatamaho/vaeg/commit/d0ef1ea11c9987d50eef775808d5ebd2642bd362) から）;
commit prefix `M174:`.

## 目標

保守者の指示（2026-11-28）: PC-88VA3 の 2TD ドライブに対応する。VA3 の
実機は無いので、ハードウェアは ROM のドライバから組み立てる（想像を含む）。

VA2 と VA3 は同じ ROM を使い、2TD の BIOS（INT B9H、ROM 内の呼び名
BD0/BD1）は VA2 の ROM に入っている。解析は
[INT B9H 解析資料](../../bios/bios_intb9h.md) にまとめた。vaeg は BIOS を
作らず、ROM のドライバが期待するハードウェアを模擬する。

保守者が決めたこと:

- 2TD ドライブで 3.5 インチ 2DD/2HD を読む機能は後の milestone に回す
  （2026-11-29 に保守者の指示で M174 に含めた。読めるが書けない）。
- イメージ形式は拡張 D88（480 トラックを持てるように広げる）。
- ドライブは既定で 1 台（VA3 の標準構成: 1E0H 側の内蔵コントローラに
  1 台）。2 台は設定で選び、外付けのコントローラ（1F0H 側）を足す形
  だけにする（ROM は 1E0H 側を BD0 にするので、内蔵が起動ドライブの
  まま）。1 つのコントローラに 2 台つなぐ構成は作らない。
  2026-11-29: 当初 1F0H を内蔵としたが、2 台で 2TD1 が後ろのドライブ名
  になり外付けからしか起動できないため、保守者の決定で 1E0H を内蔵に
  入れ替えた。
- 前面パネルに 2TD のアクセスランプを付ける。

## 範囲

1. **2TD コントローラ**（新しい C99 のコア、`io/` 配下）
   - ROM のドライバの 2TD モードのコマンド（20H, 30H, 40H, 58H, 68H, 90H,
     B0H/C0H, F0H/E0H）、パケットの受け渡し（1E4H/1E6H）、割り込み、
     DMA（VA の μPD71071）、制御・ドライブ・状態ポート、有無の判定
     （1E0H/1F0H が 00H）、書込み禁止、媒体交換ラッチ。
   - コントローラは 2 つまで: 1E0H 側（IR5, DMA1、内蔵とみる）と
     1F0H 側（IR3, DMA3、外付け）。それぞれドライブ 1 台。
   - 2DD/2HD の互換モード（μPD765 の手順）: READ DATA、READ ID、SEEK、
     RECALIBRATE、SENSE、SPECIFY。WRITE・FORMAT は書込み不可で返す。
     スロットには普通の 2DD/2HD の D88 も入り、常に読み取り専用。
   - フォーマットのコマンドは作らない（ROM にも無い）。
2. **拡張 D88**
   - 480 トラックを持てるようにトラック表を広げ、2TD の媒体の値を足す。
     既存の D88 の読み書きと区別できる形にする。形式は
     `docs/modernization/` に文書化する。
   - 新しいディスクは「セクタ ID だけがあり中身が空」（工場出荷の状態）で
     作れるようにする。使えるようにするのはゲストの FORMAT（ユーザーズ
     ガイドの手順）。
3. **設定と UI**
   - 2TD のドライブ数（0/1/2、既定 2）。1 = 内蔵のみ、2 = 内蔵＋外付け。
     メモリスイッチ B1FC7H の bit2-1 をこの設定に合わせる（起動ディスクの
     ビットと同じ同期のしかた）。メモリ容量の「バックアップメモリへ自動反映」
     と同じく、「BIOS 設定へ強制反映」（`TD2_Auto`、既定オン）で切れる。
     オフのときは PC キーの設定画面で選んだ値をそのまま使う。どちらも
     模擬 → 機種の構成 → 2TD ドライブ数 に置く（保守者指示）。
   - FDD メニューの FDD1・FDD2 の後に 2TD1・2TD2 を同じ構成（開く・
     履歴・取り出し・状態）で置き、「新しい FDD/2TD イメージ」に 2TD… を
     加える（保守者指示）。コマンドラインに 2TD のイメージ指定。
   - 新しい 2TD イメージを作るメニュー。
   - 前面パネルの 2 段目（SASI1/SASI2 のランプの段）に BD0/BD1 の
     アクセスランプ。点灯条件は FDD のランプに合わせ、自己テストを足す。
   - 機種の選択肢は増やさない（VA3 = VA2 + 2TD）。

## 推測で作る部分

ROM のドライバが見ないビット、コマンド 20H の引数の意味、90H の結果、
タイミング（1300KBPS、360RPM を目安）、モード切替えの待ち時間、
物理的な ID の並び。これらは文書に「推測」と明記する。

保守者の決定（2026-11-28）: 既定 1 台、2 台は外付けを足す形のみ、
前面パネルにランプを付ける。2026-11-29 に既定を 2 台に変更（ランプが
見て分かるように）、前面パネル 2 段目は 2TD1・2TD2・SASI1・SASI2 の順。

## 確認

- 単体テスト: コントローラのコマンド、パケット、割り込み、DMA、
  書込み禁止、媒体交換、拡張 D88 の読み書きと往復、範囲外の扱い。
  失敗時は安定したエラーコードで判定する。
- ROM の設定画面で「大容量FDのドライブ数」を 1 台・2 台に変えられる。
- PC-Engine 1.1 で `FORMAT C:` が 9297920 バイトで終わり、`SYS C:` 後に
  2TD から起動して 2TD が A: になる（ユーザーズガイドの手順）。
  2 台のとき両方のドライブで読み書きできる。
- 自作の MS-DOS 4.0 用プログラム（合成データのみ）で INT B9H の読み書きを
  行い、バイト単位で一致する。
- 既存の FDD・SASI・SCSI の動作が変わらない。

## Gate

G174: 保守者が MinGW ビルドで、VA2 の機種に 2TD ドライブをつなぎ、
FORMAT・SYS・2TD からの起動・2 台での読み書きとアクセスランプを確認する。
