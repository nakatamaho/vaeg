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

# M213 — CRTC の行数・DMA の転送量・表示停止時の色

Status: **IMPLEMENTED（2026-12-31、実機の測定に合わせた）; G213 human gate PASSED（保守者、2026-12-31、build 8cdfaa4b）。**
Branch: `milestone/m213-crtc-rows-dma`; commit prefix `M213:`.

## 依頼（保守者、2026-12-30）

M199 の資料調査で見つかった、属性以外の表示の違いを扱う。属性と非透過
モードは [M199](M199_3301_attribute_mode.md) に残す。

## 項目

1. **表示停止時の色。** 白黒グラフィックで CRTC を止めたとき（`OUT 51h,0`）、
   公開されている PC-8801FH の測定では、点灯したドットは V1S／V1H で黒、
   V2 でパレット 0 の色になる。vaeg の動作は未確認。
2. **DMA の転送量。** テキストの転送量（ポート 65h）を 2 画面分にすると、
   2 つの画面が 1 フレームごとに交互に出る（27 色の擬似表示）。vaeg の
   PC-8801 の経路は転送量を使わず、1 画面目だけを描き続ける。
3. **行数を増やす表示。** CRTC を 32 行や 50 行にし、1 文字のライン数を
   減らす表示（セミグラフィックを 2×3、2×2 ドット単位で色付けする）。
   vaeg の PC-8801MA は 50 行のうち 25 行分しか見えず、PC-88VA2 は画面の
   下側だけに出る。VA／VA2 の実機の表示は未確認で、vaeg の誤りとは
   決めない。

資料: [テキストおよびグラフィック VRAM についての覚え書き](https://mydocuments.g2.xrea.com/html/p8/vraminfo.html)、
[テキストカラーと白黒グラフィック](https://www7b.biglobe.ne.jp/~crazyunit/pc88screen1.html)。

## 進め方

- 測定は M199 の撮影と同じ機会に行う。プローブは別のディスクにし、
  合成データだけで作る。機種、モード、クロック、IN 31h／6Eh、設定した
  値を画面に出す。
- 対象は PC-8801MA（V1S、V2）、PC-88VA、PC-88VA2。PC-8801mkII は
  [M214](M214_mkii_hardware.md)。
- **50 行の画面は最後に置き、キーで確認してから出し、キーで元に戻す。**
  資料では、32 行のときに数秒ちらつきが止まらなかったモニターがある。
  15 kHz では設定値が範囲を超える場合があるので、24 kHz のときだけ出す。
- 実装は測定のあと。PC-8801 と VA の規則は別に持つ。
- 実際の表示の誤りを直すものは `docs/modernization/bug-fixes.md` に記録し、
  合成データのテストを足す。

## 測定ディスク（CRTCPRB）

`build.py` の `--carrier crtcprb` で `m213-crtcprb.d88` ができる（Git には
入れない）。操作は M199 のディスクと同じ。

| 画面 | 内容 |
|---|---|
| S1 | 白黒グラフィック、文字は黄色、グラフィックのパレット 0 は赤 |
| S2、S3 | S1 のあと `OUT 51h,00h`、`OUT 68h,A0h` |
| S4 | D000h から 6000 バイト（2 画面分、属性 20 組） |
| S5 | F000h から 4100 バイト（2 画面分、属性 1 組） |
| S6 | 32 行、1 文字 12 ライン、F000h |
| S7、S8 | 50 行、1 文字 8 ライン、F000h（属性 1 組）、D000h（20 組） |

高速テキスト RAM は 4 KiB なので、S5 と S7 は属性を 1 組に減らして収めた。
S6 の走査線は合計 444 本、S7 と S8 は 448 本で、25 行のときの 448 本に
近づけてある。S6〜S8 は 15 kHz では出さない。

## 測定結果（2026-12-31）

CRTCPRB を PC-8801MA（V1S 4 MHz、V2 8 MHz）、PC-88VA と PC-88VA2（どちらも
V1、V2）で動かした写真と動画から読んだ。すべて 24 kHz。
主な写真と動画のコマ、ディスクの作り直し方は
[m213-photos](../../modernization/m213-photos/README.md)にある。

| 画面 | PC-8801MA | PC-88VA、PC-88VA2 |
|---|---|---|
| S1 | 文字もグラフィックも黄色 | 同左 |
| S2（CRTC 停止）、S3（DMA 停止） | **V1S も V2 も真っ黒** | 文字だけ消え、グラフィックは黄色のまま |
| S4（D000h、6000 バイト） | V1S は画面 A と B が交互に出て重なって見える。V2 は乱れた画面が動く | 画面 A、B は出ない。スペードや横線の並んだ、止まった画面 |
| S5（F000h、4100 バイト） | V1S、V2 とも A と B が交互に出て重なる | 行がずれた画面 A の下に B が続き、色が時々変わる |
| S6（32 行） | 正しく出る | 正しく出る。最下段の下に余分な行が少し見える |
| S7（50 行、F000h） | 7 色の横じま。文字は読めない | 行がずれて崩れる。下半分は VA が黒、VA2 が白い横じま |
| S8（50 行、D000h） | V1S は正しく出る。V2 は乱れる | 三角形の並んだ止まった画面 |

- S2 は、V2 でパレット 0 の色になるという PC-8801FH の資料と違い、MA では
  黒だった。FH と MA の違いか、条件の違いかは分からない。
- MA の S4 と S8 が V2 でだけ崩れるのは、V2 の DMA が番地の上位 4 ビットを
  見ずに、4 KiB の高速テキスト RAM を繰り返し読むため。S8 の写真の下端に、
  予告画面の文字が 5434 バイト目（＝1338＋4096）から出ている。プローブは
  D000h からの内容をメイン RAM にだけ書いている。
- VA と VA2 は、2 画面分の転送と 50 行には対応していないように見える。
- S7 は属性 1 組、S8 は 20 組なので、行の間隔も違う。MA の S7 の横じまが
  プローブのデータによるものかは、実装の前に vaeg の画面と比べて決める。

## 実装と検証（2026-12-31）

| 経路 | 規則 |
|---|---|
| PC-8801、PC-8001mkII／SR | ポート 65h の転送量を使う。転送はフレームをまたいで続き、転送量の終わりで開始番地に戻る。65h を書くまでは今までどおり |
| PC-8801（V1H、V2） | テキストの DMA はどの番地でも高速テキスト RAM を 4 KiB 周期で読む。V1S はメイン RAM |
| PC-8801（24 kHz） | 合計 200 ラインまでの画面だけ各ラインを 2 回出す。32 行×12、50 行×8 はそのまま出し、文字の下側は行の高さで切れる |
| VA、VA2 | CRTC か DMA を止めても、白黒グラフィックは最後の属性の色のまま。属性の状態を白に戻すのは機械のリセットだけ |
| VA、VA2 | F000h から始まる画面の 1 行目を出す（画面外の 2 文字の番地で範囲を判定していた） |

- MA の表示停止時（S2、S3）は、もとから実機と同じ黒。FH の V2 の資料の
  とおりにはしていない（MA の測定だけがあるため）。
- 転送量と現在位置はステートの新しい節 `N80DMA` に入れる。この節がない
  古いファイルも読める。
- テスト: `vaeg_pc88_text_dma`（65h、折り返し、2 画面の交互）、
  主 CPU の役割テストの 65h の経路、セルフテストの
  `M213_*`（行の高さ、DMA の読み出し元、VA の 1 行目と停止時の色、
  古いステート）。
- vaeg の画面を写真と見比べ、MA の S1〜S6 と S8、VA と VA2 の S1〜S3、
  S5、S6 が同じ規則の絵になった。

合わせていない点（規則が読み取れない）:

- MA の S7（50 行、属性 1 組）。実機は行の色の帯で塗りつぶされるが、vaeg は
  S8 と同じ文字とセミグラフィックを出す。属性 20 組の S8 と 25 行の S5 は
  正しいので、属性 1 組と 8 ラインの組み合わせに限った現象。
- VA と VA2 の S4 と S8（D000h）。実機は決まった模様、vaeg は何も出さない。
- VA2 の S7 の下半分の白い横じま、S5 と S7 の色が時々変わる動き、S6 の
  32 行目より下に見える余分な行。

## G213（人のゲート）

標準のゲートに加えて、プローブの画面が実機の写真と合うこと、25 行と
20 行の普段の画面、VRTC と S モードの速さが変わらないことを確かめる。

2026-12-31 に保守者が合格とした（build 8cdfaa4b）。全メディアとデモの再ビルド
検証と、実画面の自動検証は **NOT_RUN (maintainer
opted out)**（保守者、2026-12-31）。
