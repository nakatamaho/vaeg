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

# M211 — SGP の 1bpp からの色展開（TP=1）

Status: **G211 PASSED（保守者、2026-12-26、Windows 版 fec9e91a）; merged to `main` with `--no-ff` at [4429b8c5](https://github.com/nakatamaho/vaeg/commit/4429b8c52acb36d4cd2664005b2b406c17ea2883).**
Branch: `milestone/m211-sgp-expand-op6`（main `bb2ade68` から）; commit prefix `M211:`.
保守者の指示（2026-12-26）で M210 より先に行う。

## 依頼

[issue #99](https://github.com/nakatamaho/vaeg/issues/99)（ume-3）: 320x200・65536 色で、
商用ゲームのオープニングの文字が市松模様に崩れる。PC-88VA3 の実機では正常。
報告には原因の調査、修正パッチ、実機用の調査プログラムが付いている。

## 確認したこと

- `[文書]` テクマニの INT 87H、AH=19H（PUT）で `AL=21h` は「1 プレーンからの拡張、XOR」。
- `[ROM]` 条件番号から SGP の演算への表は VA と VA2 で同じで、XOR は OP=6 になる。
- `[エミュレータ]` 同じ PUT を PC-Engine 上で呼ぶと、パターンを反転して背景色で描き、
  元に戻して文字色で描く。どちらも BITBLT `0106h`、転送元 1bpp、転送先 16bpp。
- `[エミュレータ]` 黒字白地に続けて同じ場所へ白字黒地を描くと、修正前は全面が同じ値に
  なり、修正後は文字が残る。VA と VA2 で同じ。
- `[実機]` SGPROP を VA と VA2 で実行（保守者、2026-12-26）。両機の表は同じ。
  TP=1 の色展開は、転送先を 0 とみなして演算する。16 種類の演算、4・8・16bpp、
  メインRAM と GVRAM、BITBLT と PATBLT（16bpp）のすべてで同じ。TP=0 は資料どおり。
- `[実機]` SGPROP2 も VA と VA2 で実行（保守者、2026-12-26）。両機の表は同じ。
  同じ色数どうしの TP=1 は実際の転送先を使う。透過は色ではなく転送元のビットで決まり、
  色 0 も書く。LINE の TP=1 は TP=0 と同じで、色 0 も描く（水平線で測定、垂直線は推定）。

## 変更

- 1bpp→4・8・16bpp、TP=1 の演算で、転送先を 0 として扱う（`io/sgp.c`、`write_dest2()`）。
  最初は報告者のパッチ（16bpp の OP=6 だけ）を採ったが、実測に合わせて置き換えた。
- LINE の TP=1 を TP=0 と同じにする（従来は色 0 を描かなかった）。
- セルフテストに実機の表を入れた。エミュレータの SGPROP と SGPROP2 の結果ファイルは、
  VA、VA2 とも実機のものと全バイト一致。
- `VAEG_SGP_SCAN_TRACE` に BITBLT のモードと色を出す。
- `tools/hardware/sgprop/`: 報告者の SGPROP に、結果のファイル保存と PATBLT の行を追加。
  同じ色数の転送、色 0、LINE を調べる SGPROP2 を追加。

## Gate

G211: 保守者が MinGW ビルドで標準の確認（V3 起動、VA デモ、OS）を行う。報告のゲームは
手元にないため、報告者にも確認を頼む。
メディア／デモの回帰と画面の自動テスト: NOT_RUN（保守者の判断で省略、2026-12-26）。

**合格（保守者、2026-12-26、Windows 版 fec9e91a、SHA-256
`46cb44124020130726bf9d9290f0262e321e33b77b27dd8322624ea7a03501a9`）。**
報告のゲームでは、報告者（ume-3 さん）が正常な表示を確認し、issue #99 を閉じた
（2026-12-26）。

## リリース

保守者の指示（2026-12-27）で、M210 と M211 を Rel.20261227 として公開した。タグ
`rel-20261227` は c13dacc9。保守者の了解により macOS 版を待たず、Windows 版と
Linux 版で公開した。macOS 版は GitHub の実行機が割り当てられず未ビルド・未試験で、
通り次第同じリリースに追加する（リリース実行 52038973226）。
