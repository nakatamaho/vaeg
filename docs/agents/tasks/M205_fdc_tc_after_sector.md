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

# M205 — FDC がセクタの最終データ直後の TC を取りこぼす不具合の修正

Status: **Implemented; G205 PASSED (2026-12-15, build a8a72f29).**
Branch: `milestone/m205-fdc-tc`; commit prefix `M205:`.

## 依頼（保守者、2026-12-15）

M203 から FDC の修正を切り出し、`main` から分岐した独立のマイルストーン
M205 で直す。M205 が `main` にマージされた後に M203 に取り込む。

## 着手の例外（保守者承認、2026-12-15）

M167 の例にならい、G203 が保留のまま M205 に着手する。この例外は
G203 の合格も G205 の免除も意味せず、マージやリリースも許可しない。

## 原因

EOT までの `READ DATA` で、FDC は最終データの 1 バイト時間後に次の
セクタの探索に移っていた。このため、プログラム I/O で直後に出した
TC（Terminal Count）がタイミングによっては無視され、次のセクタがないか
条件に合わないと、正常終了せず No Data（ST0 40h、ST1 04h）になった。

## 範囲

`milestone/m203-lsx-v1` の `f836ead5` から FDC の修正とセルフテストを
[e37546de](https://github.com/nakatamaho/vaeg/commit/e37546de62b274622fddf0aa5de656c26ebb2c7e)
に移した。`io/fdc.c` では、読み出しセクタの終端をデータ CRC の 2 バイトが
終わった時点とし、それまでに TC を受けたらコマンドを正常終了する。

## 合成回帰テスト

`sdl2/selftest.c` の `selftest_fdc_read_tc_after_sector`（`fdd-media`）で、
最終データの 1 バイト時間後に TC を出すと正常終了し、TC を出さないと
次のセクタがないため No Data になることを確認した。

`io/fdc.c` の修正だけを戻すと、次のメッセージで失敗した。修正ありでは
セルフテスト全体が合格した。

`fdd-media failed: TC within a sector's CRC did not end the read normally`

## 独立レビュー（pi、2026-12-15）と判断

- TC の受付をデータ CRC の 2 バイトの終わりまでとするのは、uPD765 の
  動作から推定したモデルで、実機の測定ではない（仮定として残す）。
- 回転の二重計上はない。`mech_pacesector` は次の ID の位置を回転の絶対
  位相から求めるので、待ちが 1 バイト時間増えても（従来 1、今回 2）、
  セクタ間ギャップより短く、1 回転を失わない。
- セルフテストの補助関数は待ちを 2 バイト時間分繰り上げるが、テスト内の
  時間短縮に限られ、既存の overrun 系を含むセルフテスト全体が合格した。
- 未検証: 境界ちょうどの TC、連続セクタ、MT、DMA 転送、READ DELETED DATA、
  CRC エラー時。

## 提供媒体での確認（保守者承認の記載、2026-12-15）

保守者が提供した媒体で、トラック最後のセクタの直後に TC を出す読み出しが
修正前は End of Cylinder で失敗し、修正後は正常に終わることを確認した。
また、TVRAM コピー中の 153h の書き換えに敏感な既存の表示処理（issue #93）
で、修正前後の FDC コマンド列、153h の書き込み列、画面が一致することを
確認した。

## 統合キャンペーン（保守者の依頼、2026-12-15）

保守者が M205 の候補 `a8a72f29` で両方を依頼した（M203 の `129c7001` とは
分岐元が異なるため、その結果は再利用しない）。結果は
[統合 QA 報告](../reports/m205_integration_qa.md):
媒体のビルド 16/16、デモ媒体の閉包 9/9、Z80DIAG キャリア一致、描画 34/34、
MANDEL、SGP の起動、ユーティリティの起動 4/4 は PASS。速度のキャプチャ
10/10、レイアウト 32/32 は DRAFT と一致して APPROVAL_REQUIRED。
速度の OCR と承認済み基準画像との比較は、保守者の判断（2026-12-15）で
**NOT_RUN（見送り）**。PASS ではない。

## G205（人のゲート、2026-12-15 合格、ビルド a8a72f29）

標準の人のゲートに加え、保守者が次を確認した: V3 での起動、本体添付デモ、
OS の起動と簡単な操作、提供媒体での FILES の一覧、本体添付デモの玉の場面
でスプライトが化けないこと。
