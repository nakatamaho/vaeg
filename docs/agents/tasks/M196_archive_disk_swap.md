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

# M196 — アーカイブ内の複数ディスクを入れ替えられるようにする

Status: **G196 PASSED (2026-12-08, combined build 8e5a542c with G195/G196/G198); merged to `main` with `--no-ff` at d790176a.**
Branch: `milestone/m196-archive-disks`（main `a6495ca9` から）; commit prefix `M196:`.

## 依頼（保守者、2026-12-06）

zip に入っている `DISKA.d88`、`DISKB.d88`、`DISKC.d88` のように、
アーカイブに 3 枚以上のディスクイメージがあるとき、FDD1/FDD2 に入らなかった
ディスクも含めて入れ替えられるようにする。
追加の依頼（同日）: 2TD ドライブ（2TD1、2TD2）も同じようにする。
保守者の決定（2026-12-07）: ドロップは拡張子だけでなくイメージの中身で
振り分け、2TD 形式のものは 2TD1/2TD2 に入れる。2TD ドライブがない構成では
入れずに、ドライブを有効にする方法を表示する。最近の起動にも 2TD を含める。

## 現状（2026-12-06、main `55859967`）

- `sdl2/dropmedia.cpp` の `mount_candidates()` は、アーカイブから展開した
  イメージを名前順に並べて先頭 2 枚を FDD1/FDD2 に入れ、残りは
  「Ignored N additional disk image(s).」と表示して捨てる（M124: FDD2 で
  開いたときは 2 枚目から）。
- 展開先の保管領域は `dropmedia_prune_storage()` が、FDD1/FDD2 の設定と
  セッション参照から参照されていないイメージを消す。入らなかった 3 枚目
  以降はここで削除されるので、後から選ぶことができない。
- 1 ファイルに複数ディスクを持つ D88 は、M120 で FDD メニューからディスクを
  選べる（`fdd_d88_names()`、`d88_disk_label()`、`switch_fdd_disk()`、
  `np2oscfg.fdd_image_index`）。アーカイブ内の複数ファイルにはこれに当たる
  選択肢がない。
- 2TD ドライブ（M174）のファイル選択は `.2td` と `.d88` だけを
  対象にしていて（`sdl2/gui/gui.cpp` の `kTd2FileTypes`）、アーカイブは
  開けない。ドロップも `.2td` を受け付けない（`kImageExtensions` にない）。
  2TD のディスクを入れ替える手段もない。
- 最近の起動と FDD の履歴は、アーカイブから入れたディスクをアーカイブの
  パスで記録する（M116）。どのディスクを入れていたかは記録しない。

## 範囲（案、着手時に確定）

- アーカイブ由来のディスクについて、FDD1/FDD2 それぞれのメニューから
  同じアーカイブ内のどのイメージでも選んで入れられるようにする
  （M120 の D88 内ディスク選択と同じ形にそろえる）。
- 2TD1/2TD2 でも zip、7z、lzh、`.2td.xz` などのアーカイブを開けるように
  し、アーカイブ内の `.2td`（と 2TD として使う `.d88`）を同じように
  メニューから選んで入れ替えられるようにする。
- 入っていないディスクも、アーカイブがドライブにある間は保管領域から
  消さない。
- 入らなかった枚数の表示は「Ignored」ではなく、選べることがわかる表示に
  する。
- 複数ディスクを持つ D88 がアーカイブに入っている場合の、ファイルと
  ファイル内ディスクの二段の選択を整理する。
- 調べてから決めること: ドロップしたアーカイブに 2TD イメージがあるとき、
  FDD と 2TD のどちらに入れるか（2TD ドライブがない構成での扱いも）。
- 調べてから決めること: 入れていたディスクをリセットや最近の起動、設定の
  保存をまたいで保つか（M120 の `fdd_image_index` に当たるもの）。

## 実装（2026-12-07）

- 保管領域の整理（`dropmedia_prune_storage()`）は、アーカイブ単位
  （展開 1 回分の `drop-*` ディレクトリ）で行う。その中のイメージが
  FDD1/FDD2 か 2TD1/2TD2 の設定、またはセッション参照のどれかで使われて
  いれば、ドライブに入っていないイメージも含めて全部残し、どれも使われて
  いなければ全部消す。2TD の設定（`TD2FILE0`/`TD2FILE1`）と、`--2td1`/
  `--2td2` が置き換えた設定値も参照に加えた。
- `dropmedia_archive_members()`: 展開したイメージのパスから、同じアーカイブの
  イメージを全部、ドライブに入れる順（名前順）で返す。
- FDD1 ディスク／FDD2 ディスク（M120 のメニュー）: ドライブのイメージが
  アーカイブから展開したものなら、そのアーカイブのイメージを番号とファイル
  名で全部並べ、選んだものをそのドライブに入れる。もう一方のドライブの
  アーカイブも、M120 と同じく区切りの下に並べる。
  二段の場合（アーカイブ内の複数ディスクの D88）は、そのファイルをディスク
  ごとに 1 項目ずつ `1: DISKA.d88 [2/3 NAME]` の形で並べ、一段のメニューに
  まとめた。FDD メニューのドライブの行には `[アーカイブ 2/3]` を出す。
- 開いたときやドロップしたときの「Ignored N additional disk image(s).」は、
  アーカイブの残りについては「N more disk image(s) in the archive: choose
  them from FDD1/FDD2 ディスク.」に変えた。アーカイブでないファイルを 3 個
  以上ドロップしたときの残りは、今までどおり Ignored と表示する。
- 2TD: 2TD1/2TD2 開く（と 2TD の履歴）は zip、7z、lzh と `.2td.xz`、
  `.d88.xz` を受け付ける。アーカイブ内の `.2td` と `.d88` を展開し、名前順で
  最初のものを入れる（`dropmedia_extract_td2()`）。2TD1/2TD2 ディスクで残りから
  選べる。設定には展開したイメージのパスが入り、履歴にはアーカイブを記録する。
- ドロップの振り分け（保守者の決定、2026-12-07）。判定の規則:
  - `.2td` か `.d88` のファイルを、2TD イメージの読み取り（`io/td2img.c` の
    `td2img_open()`、M174）が開ければ「2TD ドライブで使える」。そのうえ
    メディア種別が 2TD（ヘッダの 1BH が 50H、`td2img_is_2td()`）なら
    「2TD 形式」で、FDD では使えない。
  - それ以外で FDD の拡張子を持つものは「FDD 用」。
  - ドロップしたイメージ（アーカイブの中のものも）は、2TD 形式のもの、
    および FDD が受け付けない 2TD で使えるもの（2DD/2HD の中身の `.2td`）を
    2TD1、2TD2 に名前順で入れ、残りは 2TD1/2TD2 ディスクで選べる。FDD 用の
    ものは今までどおり FDD1/FDD2 に入れる。両方を含むドロップは、それぞれの
    ドライブに入れる。
  - 2TD のドライブ数（模擬 > 詳細設定 > 2TD ドライブ数）が 0 なら、1 台なら
    2 枚目は入れず、ドライブ数を設定してリセットするよう表示する。設定済みで
    まだ取り付けられていないドライブは、設定に入れて次のリセットで使う。
  - 入れなかったイメージは、保管領域の整理の規則どおり、同じアーカイブの
    イメージがどこかのドライブにあれば残り、なければ消える。
  - ドロップは `.2td`、`.2td.xz` と、それらを含む zip、7z、lzh も受け付ける。
  - FDD1/FDD2 ディスクは同じアーカイブの FDD 用のイメージを、2TD1/2TD2
    ディスクは 2TD ドライブで使えるイメージを並べる。2TD1/2TD2 開くで
    アーカイブを開いたときは、2TD 形式の最初のもの（名前順）を、なければ
    最初のものを入れる。
- 決めたこと（実装者の判断）: 選んだディスクを保つ範囲。
  - リセットと設定の保存: 設定（`FDD1FILE`/`FDD2FILE`、`TD2FILE0`/`TD2FILE1`）
    に展開したイメージのパスが入り、そのアーカイブは整理で消えないので、
    リセットとアプリの再起動をまたいで保たれる。
  - 最近の起動: 3 枚以上のアーカイブからディスクを選んでいたときは、その
    ファイル名を記録に加える（`boot` 行の末尾に 2 項目、FDD1 と FDD2）。
    最近の起動からはアーカイブを展開し直し、記録した名前のイメージを
    そのドライブに入れる（`dropmedia_mount_archive_member()`）。名前がないと
    きは今までどおり。名前を持たない記録は今までと同じ形で書くので、M196
    より前のビルドでも読める（名前を持つ記録は M196 より前のビルドでは
    読み飛ばされる）。
  - 最近の起動の 2TD（保守者の決定、2026-12-07）: 2TD のドライブ数が 0 で
    ないとき、2TD1/2TD2 の中身（アーカイブから入れたものはアーカイブと、
    2 枚以上あればそのファイル名、それ以外はイメージ）を記録の末尾に 4 項目
    （21 項目の行）で加え、FDD と同じように戻す（空なら取り出す）。2TD の
    項目を持たない記録（M196 より前のものと、2TD ドライブのない構成の
    もの）では 2TD ドライブをそのままにする。M196 より前のビルドは、項目の
    多い記録を読み飛ばす。

## 確認（2026-12-07）

- セルフテスト（`vaeg --selftest`、CTest `vaeg_hostdrv_transport`）の
  `dropmedia` と `recent boot media` に追加した検査:
  - 合成した zip（`b.d88`、`A.d88`、`disk/C.d88`、`extra.2td`、`readme.txt`）
    から FDD 用に 3 枚を展開し、どのイメージからでも同じ 3 枚が
    `A.d88`、`b.d88`、`C.d88` の順に並ぶこと。保管領域の外のパスでは空。
  - 2TD 用の展開は `.2td` と `.d88` の 4 枚、`single.2td.xz` は `single.2td`
    1 枚。`.2td.xz` は FDD のアーカイブとして扱わないこと。
  - 整理: 使われているイメージと同じアーカイブのイメージは残り、どれも
    使われていないアーカイブは丸ごと消えること。参照を 1 つ外すと
    そのアーカイブが丸ごと消えること。保管領域をイメージ単位で消す
    元の処理に戻すと、この検査が失敗することも確かめた。
  - 最近の起動: アーカイブ内のファイル名を持つ記録が 17 項目で書かれて
    同じ内容に読めること（`M196_ARCHIVE_MEMBER_HISTORY`）、持たない記録は
    15 項目のままであること（`M196_ARCHIVE_MEMBER_LEGACY`）、16 項目の行は
    記録として読まないこと（`M196_ARCHIVE_MEMBER_TRUNCATED`）、アーカイブが
    見つからないときは名前も外すこと（`M196_ARCHIVE_MEMBER_MISSING`）。
  - 2TD への振り分け: 合成した zip（空の 2TD 形式イメージを `big.d88`、
    最小の 2DD D88 を `work.2td` と `boot.d88`、`data.xdf`、`note.txt`）から
    ドロップ用に 4 枚を展開し、`big.d88` は 2TD 形式、`boot.d88` は FDD 用で
    2TD でも使える、`data.xdf` は FDD 用、`work.2td` は 2TD 用と判定し、
    `big.d88` と `work.2td` だけを 2TD に振り分けること。2TD のドライブ数が
    0 のときは 2 枚とも入れず、ドライブ数の設定を促す表示が出て、2TD の
    設定が変わらないこと。2TD 形式のイメージを FDD 用にも数える変更を
    入れると、この検査が失敗することを確かめた。
  - 最近の起動の 2TD: 2TD の項目を持つ記録が 21 項目で書かれて同じ内容に
    読めること（`M196_TD2_HISTORY`）、2TD ドライブが空でも 21 項目で
    「記録あり」と区別できること（`M196_TD2_HISTORY_EMPTY`）、18〜20
    項目の行は読まないこと（`M196_TD2_HISTORY_TRUNCATED`）、15 項目の
    記録は 2TD の記録なしと読むこと（`M196_TD2_HISTORY_LEGACY`）、見つから
    ない 2TD のメディアは名前ごと外して報告すること
    （`M196_TD2_HISTORY_MISSING`）。
- テスト用のビルドは静的な LibArchive（3.8.7）を入れた `linux-ci-gcc`
  （`VAEG_FETCH_LIBARCHIVE=ON`）。

## 範囲外

- アーカイブへの書き戻し（展開したイメージへの書き込みは今と同じ扱い）。
- 対応するアーカイブ形式やイメージ形式の追加。

## G196（人のゲート、案）

標準のゲートに加えて、3 枚以上のディスクイメージを入れたアーカイブを
ドロップと FDD メニューの両方で開き、FDD1/FDD2 それぞれで全ディスクを
入れ替えられること、2TD イメージを入れたアーカイブを 2TD1/2TD2 で開いて
同じように入れ替えられること、入れ替えたディスクを読めること、リセット後の状態が
決めた仕様どおりであることを確かめる。2TD 形式のイメージ（`.d88` の名前の
ものを含む）と FDD のイメージを一緒にドロップしてそれぞれのドライブに入る
こと、2TD ドライブがない構成では入らずに案内が出ること、最近の起動で
2TD1/2TD2 の中身が戻ることも確かめる。

### G196 記録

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
