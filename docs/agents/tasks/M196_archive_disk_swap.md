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

Status: **PLANNED; implementation NOT_STARTED; G196 human gate PENDING.**
Branch: `milestone/m196-archive-disks`（未作成）; commit prefix `M196:`.

## 依頼（保守者、2026-12-06）

zip に入っている `DISKA.d88`、`DISKB.d88`、`DISKC.d88` のように、
アーカイブに 3 枚以上のディスクイメージがあるとき、FDD1/FDD2 に入らなかった
ディスクも含めて入れ替えられるようにする。
追加の依頼（同日）: 2TD ドライブ（2TD1、2TD2）も同じようにする。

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

## 範囲外

- アーカイブへの書き戻し（展開したイメージへの書き込みは今と同じ扱い）。
- 対応するアーカイブ形式やイメージ形式の追加。

## G196（人のゲート、案）

標準のゲートに加えて、3 枚以上のディスクイメージを入れたアーカイブを
ドロップと FDD メニューの両方で開き、FDD1/FDD2 それぞれで全ディスクを
入れ替えられること、2TD イメージを入れたアーカイブを 2TD1/2TD2 で開いて
同じように入れ替えられること、入れ替えたディスクを読めること、リセット後の状態が
決めた仕様どおりであることを確かめる。
