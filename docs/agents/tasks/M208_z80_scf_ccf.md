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

-->

# M208 — SCF/CCF の後の F の bit5/bit3（Z80 命令の違い）

Status: **DONE.** G208 human gate passed (maintainer, 2026-12-21, build d9c96b59).
Branch: `milestone/m208-scf-ccf`; commit prefix `M208:`.

## きっかけ

PC-8801MA（FH 以降のメイン CPU、uPD70008）で ZEXALL の `<daa,cpl,scf,ccf>` だけが
失敗した（CRC c4ab71f0、M192・M203）。mkII（uPD780C-1）は 67/67。vaeg のメイン CPU は
SCF/CCF の後の F bit5/bit3 をいつも A からとっていた（Zilog の ZEXALL が通る形）。

ZEXALL は被テスト命令を DI で、`POP AF` → `LD SP,(nn)`（フラグを書かない）の直後に
実行する。テストに入る F の bit5/bit3 はいつも 0。

## 実機測定（SCFPRB、`tools/hardware/scfprb/`）

A と F の bit5/bit3 を 00/08/20/28 の 16 通りに変え、SCF/CCF/CPL を直前の命令を変えて
実行した（DI と EI、それぞれ 64 回）。v3 は 1 行目に N88-BASIC の版と IN 31h・IN 6Eh を出す。
写真: v2 IMG_8251〜8262、v3 IMG_8263〜8276、V2 用 IMG_8277〜8280（2026-12-21）。条件は v3 の画面による。

| 機種・条件（v3 の 1 行目） | 直前がフラグを書かない命令（POP AF・NOP・LD SP,(nn)）の後 | 直前が SCF/CCF の後 |
|---|---|---|
| PC-8801mkII（`[1.3] 31h=F9 6Eh=FF`） | bit3 = A、bit5 = A OR F | A |
| PC-8801MA V1H 4MHz（`[1.9] 31h=F9 6Eh=90`、4 枚） | F のまま | A |
| PC-8801MA V1S 4MHz（`31h=B9 6Eh=90`、3 枚） | A AND F | A |
| PC-8801MA V1H 8MHz（`31h=F9 6Eh=10`、2 枚） | A AND F | A |
| PC-8801MA V1S 8MHz（`31h=B9 6Eh=10`、2 枚） | A AND F | A |
| PC-8801MA V2 4MHz（`31h=79 6Eh=90`、2 枚） | F のまま | A |
| PC-8801MA V2 8MHz（`31h=79 6Eh=10`、2 枚） | A AND F | A |

- MA で「F のまま」になるのは V1H と V2 の 4MHz だけ。ウェイトの入り方と合う（crazyunit の FH の
  測定では、M1 ウェイトがないのは V1H/V2 の 4MHz だけで、V1S には M1 ウェイトと表示 DMA、
  8MHz にはメモリウェイトがある）。原因は確かめていない。
- v2 の写真では条件が画面に出ず、クロックで分かれると読んだ（8255 を V1S 4MHz と推定）が、
  v3 の写真で誤りとわかった。

- CPL はどれも vaeg と同じ。
- DI では MA に `*`（値の揺れ）はない。EI で CCF2 に出る `*` は、2 つの CCF の間に
  割り込みが入った場合で説明できる（割り込みから戻ると直前がフラグを書かない命令になる）。
- mkII は A の bit5 が 0・F の bit5 が 1 で bit3 が絡む組（A=00・F=28、A=08・F=20、
  A=08・F=28）で、bit5 が 0 になることがある（DI でも、どの直前命令でも）。vaeg ではこの揺れは
  再現せず、多い方の値（A OR F）をとる。
- ZEXALL では F の bit5/bit3 が 0 なので、MA はどちらのクロックでも X/Y = 0 になり、
  CRC c4ab71f0 と合う。mkII は A と同じ値になり 67/67 と合う。

## 実装

- 共通コア（`external/suzukiplan-z80/z80.hpp`）: 各命令がフラグを書いたかを覚える
  （フラグの setter で記録。POP AF・EX AF,AF'・割り込みの受け付けは数えない）。
  プロファイル `Upd780C` と `Upd70008`（F のままか A AND F かは `setUpd70008KeepFlags`）を追加。
- `Z80CompatFlagProfile::kUpd780C` / `kUpd70008` と `SetUpd70008KeepFlags()`。
- メイン CPU（`cpu/upd9002_upd70008.cpp`）: クロックスイッチのある機種（FH・MH・FA・MA・
  MA2・FE・FE2・MC）は kUpd70008。4MHz かつ S でない（V1H・V2）ときは F のまま、それ以外は
  A AND F。クロックと H/S はリセット時に決まる値。
  それ以外（PC-8001 系、PC-8801〜MR）は kUpd780C。
- FDC の CPU はこれまでどおり kZilog（いつも A）。M140 の PC-88VA2 の FDC の実測と合う。

保守者の判断（2026-12-21）:
- MA の規則は測定どおり（最初はクロック別としたが、v3 の撮り直しで V1H 4MHz だけが別と
  わかり直した）。
- MA の規則は FH 以降のすべてに入れる（測ったのは MA だけ）。
- mkII の規則は uPD780 世代のメイン CPU に入れる。FDC は最初 mkII と同じにする指示
  だったが、`vaeg_upd780_va2_flags`（M140 の VA2 実測）が落ちたので、VA2 の実測を
  とった。
- プローブは画面に機種・モード・クロックを出す（AGENTS.md に追記）。SCFPRB v3 は
  1 行目に N88-BASIC の版と IN 31h・IN 6Eh を出す。

## 確認

- `vaeg_z80_compat_flag_profile` に実機の表（mkII、MA 4MHz、MA 8MHz、Zilog）を追加。
- vaeg で SCFPRB v3: MA の V1H 4MHz・V1S 4MHz・V1H 8MHz・V1S 8MHz と mkII の表が実機の写真と
  一致（1 行目の値も一致）。
- ZEXALL: kUpd70008 はどちらの規則でも `<daa,cpl,scf,ccf>` だけ c4ab71f0（MA の実機と同じ）、
  kUpd780C は 67/67。ctest `vaeg_main_upd70008_keep_zexall`・`vaeg_main_upd70008_and_zexall`
  （期待値 `tests/z80_compat/pc8801ma_zexall_expected.txt`）と `vaeg_main_upd780c_zexall`
  （`VAEG_ZEX_ARTIFACT_DIR` があるときだけ）。

## 追加: 状態スロットは起動したメディアで決める（保守者の依頼、2026-12-21）

DOOR DOOR のテープ版のように、ROM BASIC から `LOAD "CAS:"` で読むソフトでは、状態スロットの
置き場所（ソフト名）がテープにならず、「共通」か設定してある HDD の名前になっていた。

- 最初は保守者の決めた順（FDD1 → 2TD1 → テープ → SASI-1）にしたが、G208 の確認で保守者から
  「起動したデバイスを優先」と依頼があり、そちらに改めた。
- ソフト名は、リセットのあとゲストが最初に読んだメディア（FDD・2TD・HDD・テープ）。何も
  読んでいなければ `states/common/`。入っていても起動に使われないメディア（8801 モードの 2TD
  など）は数えない。起動後のディスク交換でも変わらない。記録は `sysmng_bootmedia()`
  （`sysmng_fddaccess`・`sysmng_hddaccess`・`sysmng_td2access` と、カセットがゲストにバイトを
  渡すとき `sysmng_cmtaccess`）。テープの名前は利用者が指定したパス（アーカイブならアーカイブ）。
- FDD から DISK BASIC を起動してテープを読むソフトは、FDD のシステムディスクの名前になる。
- 確認: selftest `M208_STATE_BOOT_MEDIUM`、全 selftest。

## 追加: PC-8801 の色（M207 のディップスイッチの誤り）

保守者の G208 確認で、PC-8801 V1 の ZENON・DOOR DOOR に赤が出ず、V2 のような暗い色になった
（mkII は正しい）。BASIC の色の箱でも同じ。mkII も SW1-6 を OFF にすると同じになった。

- 原因: M207 はディップスイッチをすべての IN 30h/31h に反映していた。88 モードでも VA の ROM
  （ネイティブモード、F000:1DE3 と F000:1E1A）が IN 30h を VA のメモリスイッチとして読み、
  PC-8801 の SW1-6（DEL コード、工場出荷 OFF）で bit5 が 1 になって、色の設定を誤っていた。
- 修正: ディップスイッチは PC-8801 のコード（uPD9002 の Z80 モード）が読むときだけ反映する。
- 確認: 色の箱が PC-8801 と SW1-6 OFF の mkII で 8 色に戻った。selftest `M208_DIP_VA_ROM`、
  全 selftest 通過。
- 高速読み込み（CMT_Fast）で ZENON を読むと ?BO Error になる（M207 のビルドでも同じ）。別件で
  未対応。

## 未解決

- MA の 4MHz で、以前の ZEXALL の CRC が回によって違った（426c1eb9、06c1ed2e、ee047ed3）
  理由。今回の測定では DI の MA に揺れはなく、ZEXALL の条件では X/Y はどちらの
  クロックでも 0 になるので、この測定では説明できない。
- 割り込みの受け付けを「フラグを書かない」と数えたのは推定（EI の `*` と合う）。
- MA で V1H/V2 の 4MHz だけ規則が違う理由。メモリウェイトの設定、FH 以降のほかの機種は未測定。
- EI で、フラグを書かない命令の後の SCF/CCF にもまれに `*` が出る（V2 4MHz の ZCCF に 1 つ）。
- mkII の bit5 の揺れ。
