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

# M212 — VA の uPD70008 の役で、条件分岐の時間を分岐したかどうかで正しく選ぶ

Status: **G212 PASSED（保守者、2026-12-29、Windows 版 ca3abf9c）; merged to `main` with `--no-ff` at [798e880b](https://github.com/nakatamaho/vaeg/commit/798e880b3558af1730ba254a16d7f6feba452e2a).**
Branch: `milestone/m212-conditional-branch-cost`; commit prefix `M212:`.

## 依頼（保守者、2026-12-08）

M192 の作業中に vaeg-speed セッションが見つけた不具合。保守者の決定
（2026-12-07）で vaeg-speed セッションに渡し、その計画（`docs/agents/plans/z80-accuracy-wait-plan.md`、
ブランチ `milestone/m192-z80diag`）のフェーズ A3 で扱う。番号 M200 は
保守者が 2026-12-08 に振った。2026-12-28 に保守者が M200 を変則解像度の
ウィンドウの大きさに割り当て、この作業は M212 に移した（M201 は計画済み、
M202〜M211 は完了済みのため、次の空き番号）。

## 現状（2026-12-08、main `87399482`）

- `cpu/upd9002_upd70008.cpp` は、条件付きの命令（JR cc、DJNZ、JP cc、
  CALL cc、RET cc）の時間を、実行後の PC が「命令の次の番地」なら
  分岐しなかった（`not_taken`）、それ以外なら分岐した（`taken`）として
  選んでいる（`Cpu().GetPC() == next` の比較）。
- 飛び先が命令の次の番地と同じ分岐（`JR NZ,+0`、`DJNZ +0` など）は、
  分岐しても PC が同じになるので、分岐しなかった時間で数えられる。
- 影響は VA／VA2 の uPD70008 の役（8801 モード）だけ。VA 以外の機種の
  独立した `UPD780C` と FDC は別の経路。

同じ PC の比較は、M209 で加わったデータアクセスの履歴（`va_data_`、直後の
`JP cc` の時間に効く）を消す条件にも使われていて、同じ見落としがあった。

## 変更

- `BranchTaken()`（`cpu/upd9002_upd70008.cpp`）: 実行の前に、DJNZ は B、
  そのほかは F の Z、C、P/V、S から、分岐するかどうかを決める。DD／FD が
  付いた条件分岐は、前置の次の命令コードで決める。
- 時間の選択と、`va_data_` を消す条件の両方に使う。
- 時間の数値は変えない。飛び先が次の番地でない分岐の時間は変わらない。

## 範囲外

無条件の分岐（`JR +0`、`JP`、`CALL`、`RET` など）は、もともと時間が
1 種類なので、分岐そのものの時間は正しい。ただし飛び先が次の番地のときは
`va_data_` が残り、直後の `JP cc` の時間が数クロック変わりうる。
この作業では変えていない。

## 検証

`va_branch_selftest()`（ctest `vaeg_upd9002_brkem_upd70008`）: 条件付きの
29 命令すべてを、DD の有無、VA／VA2、H／S、成立／不成立で動かし
（464 通り）、飛び先が次の番地のときと 16 バイト先のときの時間が等しいこと
（`M212_BRANCH_TO_NEXT`）と、成立の時間が不成立より長いこと
（`M212_BRANCH_COST`）を確かめる。直後に奇数番地への `JP cc` を置き、
履歴の扱いも見る。

- 修正前のコード: 成立の 232 通りがすべて失敗、不成立は 0 件。
- 履歴を消す条件だけを元に戻したコード: 174 件が失敗。
- 修正後: 0 件。

結果（2026-12-29、Linux、`linux-ci-gcc`）: CTest（`ssts` と `zex` のラベルを
除く 202 件）は、失敗 2 件、スキップ 16 件、無効 1 件。失敗はどちらも
時間切れ（負荷の高いホスト）で、`vaeg_hostdrv_linux_write` は再実行で合格、
`vaeg_upd9002_trace_equivalence` は 420 秒の制限を外して実行し合格した。
`tools/repo` の encoding、eol、case、md_comments の検査は指摘なし。
SST と ZEX は、時間だけの変更なので実行していない。

## 統合キャンペーンの扱い

メディア／デモの回帰と、実際の表示・画面自動化の 2 種は、**NOT_RUN
（保守者が省略を選択、2026-12-29）**。PASS ではない。

## G212（人のゲート）

標準のゲート。VA／VA2 の V1／V2 モードで、普段の BASIC やゲームの速さが
変わらないことも見る。

**合格（保守者、2026-12-29、Windows 版 ca3abf9c、SHA-256
`5db2548ab0ce5394473b4307179621019bb96e414ccf78d319d635ab1737001a`）。**
