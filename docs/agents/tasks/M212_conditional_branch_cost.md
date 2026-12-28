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

Status: **PLANNED; implementation NOT_STARTED; G212 human gate PENDING.**
Branch: 未定（vaeg-speed セッションの計画のフェーズ A3 で扱う）; commit prefix `M212:`.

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

## 範囲（案、着手時に確定）

- 分岐したかどうかを PC の比較ではなく、命令の条件の結果から決める。
- 合成のテストで、`+0` の分岐（取る／取らない）の時間を確かめる。
- 時間の数値（`taken`／`not_taken` の値）は変えない。
- 計算された時間の誤りを直すので、`docs/modernization/bug-fixes.md` に
  記録する。

## 未決

- G192 の前に入れるか、後に入れるか（保守者が決める）。

## G212（人のゲート、案）

標準のゲートと、M192 の計測の結果が変わらないこと（`+0` の分岐を
使うものを除く）。
