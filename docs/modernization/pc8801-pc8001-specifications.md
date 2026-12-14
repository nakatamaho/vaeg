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
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->
# PC-8001 / PC-8801 / PC-88VA シリーズの公式仕様（NEC 商品情報）

NEC の商品情報ページ（`support.nec-lavie.jp` の「商品情報」）に載っている
PC-8001、PC-8801、PC-88VA 各機種の仕様を、機種ごとに記録する。保守者が
2026-12-06 に各ページの内容を書き写したものが元で、ここではその値を
変えずに表へ並べ直している（M192）。各機種の節に出典の URL を示す。
元のページの著作権表示は「Copyright(C) NEC Corporation, NEC Personal
Products,Ltd.」。

- 値は元のページのもの（`[DOC]`）。実機で確かめた値ではない。
- 元のページは項目の区切りが詰まっている（「μPD780C-14MHz」は
  「μPD780C-1」と「4MHz」、「MAIN128KBDISK2KB」は「MAIN 128KB」と
  「DISK 2KB」）。意味の切れ目で分けて記録した: CPU とクロックは別の
  行、ROM の内訳は読点で区切る。同じ理由で「FM3音PSG3音」、「標準:第一
  オプション:第二」、「μPD4990使用年サポートあり」、「2D2HD」にも区切りを
  入れ、「4K」は「4KB」、「文字フォント」は「文字フォント」、価格には
  「円」を付けた。型名も読みやすくそろえた（「PC8001」は「PC-8001」、
  「MKII」は「mkII」、「model30」の前に空白）。値そのものは変えていない。
- 空欄は元のページでも空欄。
- 記録したのは 20 ページ（シリーズごとに 1 機種。model 10/20 などの
  兄弟機種のページは含まない）。

この資料を使う計画:
[N / V1 / V2 accuracy plan](../agents/plans/z80-accuracy-wait-plan.md)。

## 一覧

| 型名 | 発表 | CPU | クロック | ROM | 標準RAM | 標準実装ドライブ | サウンド機能 |
|---|---|---|---|---|---|---|---|
| [PC-8001](#pc-8001) | 79/08 | μPD780C-1 | 4MHz | MAIN 24KB | 16KB |  |  |
| [PC-8801](#pc-8801) | 81/12 | μPD780C-1 | 4MHz | MAIN 72KB | 64KB |  | オプション |
| [PC-8001mkII](#pc-8001mkii) | 83/01 | μPD780C-1 | 4MHz | MAIN 32KB | 64KB |  |  |
| [PC-8801mkII model30](#pc-8801mkii-model30) | 83/11 | μPD780C-1 | 4MHz | MAIN 72KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ |  |
| [PC-8001mkIISR](#pc-8001mkiisr) | 85/01 | μPD780C-1 | 4MHz | N80SR-BASIC 40KB、N80-BASIC 32KB | 64KB |  | FM3音/PSG3音 |
| [PC-8801mkIISR model30](#pc-8801mkiisr-model30) | 85/01 | μPD780C-1 | 4MHz | MAIN 96KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801mkIITR](#pc-8801mkiitr) | 85/09 | μPD780C-1 | 4MHz | MAIN 96KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801mkIIFR model30](#pc-8801mkiifr-model30) | 85/11 | μPD780C-1 | 4MHz | MAIN 96KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801mkIIMR](#pc-8801mkiimr) | 85/11 | μPD780C-1 | 4MHz | MAIN 96KB、DISK 2KB | 192KB | 5インチ2D/2HD×2ドライブ | FM3音/SSG3音 |
| [PC-8801FH model30](#pc-8801fh-model30) | 86/11 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801MH](#pc-8801mh) | 86/11 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、DISK 8KB | 192KB | 5インチ2D/2HD×2ドライブ | FM3音/SSG3音 |
| [PC-88VA](#pc-88va) | 87/03 | μPD9002 | 8MHz/4MHz | MAIN 480KB、辞書 288KB、DISK 8KB | 512KB | 5インチ2D/2HD×2ドライブ | FM3音/SSG3音 |
| [PC-8801FA](#pc-8801fa) | 87/10 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、DISK 2KB | 64KB | 5インチ2D×2ドライブ | FM6/リズム6/SSG3/ADPCM |
| [PC-8801MA](#pc-8801ma) | 87/10 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、DISK 8KB | 192KB | 5インチ2D/2HD×2ドライブ | FM6/リズム6/SSG3/ADPCM |
| [PC-88VA2](#pc-88va2) | 88/03 | μPD9002 | 8MHz/4MHz | MAIN 768KB、辞書 512KB、DISK 16KB | 512KB | 5インチ2D/2HD×2ドライブ | FM6/リズム6/SSG3/ADPCM |
| [PC-88VA3](#pc-88va3) | 88/03 | μPD9002 | 8MHz/4MHz | MAIN 768KB、辞書 512KB、DISK 16KB | 512KB | 5インチ2D/2HD×2ドライブ<br>その他: 3.5インチ2TD(9.3MB)×1 | FM6/リズム6/SSG3/ADPCM |
| [PC-8801FE](#pc-8801fe) | 88/10 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、文字フォント 4KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801MA2](#pc-8801ma2) | 88/10 | μPD70008AC-8 | 8MHz/4MHz | MAIN 128KB、文字フォント 2KB | 192KB | 5インチ2D/2HD×2ドライブ | FM6/リズム6/SSG3/ADPCM |
| [PC-8801FE2](#pc-8801fe2) | 89/10 | μPD70008AC-8 | 8MHz/4MHz（メインメモリアクセス・ノーウエイト） | MAIN 128KB、文字フォント 4KB | 64KB | 5インチ2D×2ドライブ | FM3音/SSG3音 |
| [PC-8801MC model2](#pc-8801mc-model2) | 89/11 | μPD70008AC-8 | 8MHz/4MHz（メインメモリアクセス・ノーウエイト） | MAIN 128KB、文字フォント 2KB | 192KB | 5インチ2D/2HD×2ドライブ<br>その他: CD-ROMドライブ | FM6/リズム6/SSG3/ADPCM |

## 精度の計画に関わる点

- 主 CPU は、PC-8001 から PC-8801mkIIMR までが μPD780C-1（4MHz）、
  PC-8801FH/MH 以降（FA、MA、FE、MA2、FE2、MC）が μPD70008AC-8
  （8MHz/4MHz）、PC-88VA/VA2/VA3 が μPD9002（8MHz/4MHz）。
- PC-8801FE2 と PC-8801MC だけ、CPU の欄に「メインメモリアクセス・
  ノーウエイト」とある。FH、MH、FA、MA、FE、MA2 の欄にはこの記載が
  ない。8MHz でのメインメモリのウェイトがこの 2 世代で違う、と読める
  記載で、PC-8801MA は記載のない側（ウェイトの有無や数はページには
  ない。計画の B1/B2 で測る）。
- ROM の欄の「DISK」は、2D の機種（mkII、SR、TR、FR、FH、FA）と
  mkIIMR が 2KB、MH と MA と PC-88VA が 8KB、PC-88VA2/VA3 が 16KB。
  FE、MA2、FE2、MC の欄は「DISK」の代わりに「文字フォント」を挙げて
  いる。FDD ユニットの CPU の型番やクロックは、どのページにもない。
- PC-8801（81/12）と PC-8001 系には「標準実装ドライブ」の欄がない。

## 機種ごとの仕様

### PC-8001

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b020-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8001 |
| 価格 | 168000円 |
| 発表日 | 79/08 |
| 出荷日 | 79/08 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 24KB |
| 標準RAM | 16KB |
| 最大ユーザーズメモリ | 64KB |
| サウンドVRAM |  |
| テキストVRAM | 3KB |
| 拡張スロット数 |  |
| 内蔵インタフェースコネクタ | CMII/F, プリンタI/F, モノクロCRTI/F, デジタルCRTI/F |
| 漢字 |  |
| サウンド機能 |  |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 0～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 20<br>最大 (W) |
| 外形寸法 | 本体 (mm): W 430 × D 260 × H 80 |
| 重量 | 本体 (Kg): 4.0(キーボード一体型)<br>キーボード(Kg) |

### PC-8801

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b024-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801 |
| 価格 | 228000円 |
| 発表日 | 81/12 |
| 出荷日 | 81/12 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 72KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 576KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM |  |
| 拡張スロット数 | 4 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 内蔵インタフェースコネクタ | CMII/F, プリンタI/F, 汎用I/OI/F, RS-232CI/F, モノクロCRTI/F, デジタルCRTI/F |
| 漢字 | オプション:第一、第二 |
| サウンド機能 | オプション |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 40<br>最大 (W): 70 |
| 外形寸法 | 本体 (mm): W 496 × D 342 × H 107<br>キーボード(mm): W 464 × D 214 × H 73 |
| 重量 | 本体 (Kg): 7.1<br>キーボード(Kg): 2 |

### PC-8001mkII

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b021-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8001mkII |
| 価格 | 123000円 |
| 発表日 | 83/01 |
| 出荷日 | 83/01 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 32KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 320KB |
| グラフィックVRAM容量 | 16KB |
| サウンドVRAM |  |
| テキストVRAM | 3KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.6A<br>+12V: 0.08A<br>-12V: 0.13A |
| 内蔵インタフェースコネクタ | CMII/F, プリンタI/F, RS-232CI/F, 5'2DFDDI/F, モノクロCRTI/F, デジタルCRTI/F |
| 漢字 | オプション:第一 |
| サウンド機能 |  |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 0～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 20<br>最大 (W) |
| 外形寸法 | 本体 (mm): W 440 × D 295 × H 85 |
| 重量 | 本体 (Kg): 4<br>キーボード(Kg) |

### PC-8801mkII model30

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b038-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801mkII model30 |
| 価格 | 275000円 |
| 発表日 | 83/11 |
| 出荷日 | 83/11 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 72KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM |  |
| 拡張スロット数 | 3 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | CMTI/F, プリンタI/F, 汎用I/OI/F, RS-232CI/F, モノクロCRTI/F, デジタルCRTI/F |
| 漢字 | 標準:第一、オプション:第二、拡張 |
| サウンド機能 |  |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 46<br>最大 (W) |
| 外形寸法 | 本体 (mm): W 350 × D 345 × H 125<br>キーボード(mm): W 412 × D 195 × H 32 |
| 重量 | 本体 (Kg): 12.3<br>キーボード(Kg): 1.4 |

### PC-8001mkIISR

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b022-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8001mkIISR |
| 価格 | 108000円 |
| 発表日 | 85/01 |
| 出荷日 | 85/01 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | N80SR-BASIC 40KB、N80-BASIC 32KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 192KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 3KB |
| 拡張スロット数 | 1 |
| 拡張スロット電源容量 | +5V: 0.6A<br>+12V: 0.08A<br>-12V: 0.13A |
| 内蔵インタフェースコネクタ | CMII/F, プリンタI/F, RS-232CI/F, 5'2DFDDI/F, モノクロCRTI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT端子 |
| 漢字 | オプション:第一 |
| サウンド機能 | FM3音/PSG3音 |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 0～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 22<br>最大 (W) |
| 外形寸法 | 本体 (mm): W 440 × D 295 × H 85 |
| 重量 | 本体 (Kg): 3<br>キーボード(Kg) |

### PC-8801mkIISR model30

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b045-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801mkIISR model30 |
| 価格 | 258000円 |
| 発表日 | 85/01 |
| 出荷日 | 85/01 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 96KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 | 3 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | CMTI/F, プリンタI/F, 汎用I/OI/F, RS-232CI/F, モノクロCRTI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT端子 |
| 漢字 | 標準:第一、オプション:第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 54<br>最大 (W): 90 |
| 外形寸法 | 本体 (mm): W 406 × D 345 × H 127<br>キーボード(mm): W 412 × D 195 × H 32 |
| 重量 | 本体 (Kg): 9.2<br>キーボード(Kg): 1.4 |

### PC-8801mkIITR

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b046-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801mkIITR |
| 価格 | 288000円 |
| 発表日 | 85/09 |
| 出荷日 | 85/09 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 96KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 | 3 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | CMTI/F, プリンタI/F, 汎用I/OI/F, RS-232CI/F, モノクロCRTI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT端子 |
| 漢字 | 標準:第一、オプション:第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 54<br>最大 (W): 90 |
| 外形寸法 | 本体 (mm): W 406.5 × D 345 × H 127<br>キーボード(mm): W 412 × D 195 × H 32 |
| 重量 | 本体 (Kg): 9.2<br>キーボード(Kg): 1.4 |
| 備考 | 本機は、プッシュ回線(PB)をサポートしていません。 |

### PC-8801mkIIFR model30

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b041-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801mkIIFR model30 |
| 価格 | 178000円 |
| 発表日 | 85/11 |
| 出荷日 | 85/11 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 96KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 192KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 | 1 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | CMTI/F, プリンタI/F, 汎用I/OI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT端子 |
| 漢字 | 標準:第一 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 42<br>最大 (W): 70 |
| 外形寸法 | 本体 (mm): W 400 × D 345 × H 128.5<br>キーボード(mm): W 412 × D 195 × H 32 |
| 重量 | 本体 (Kg): 8.5<br>キーボード(Kg): 1.4 |

### PC-8801mkIIMR

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b042-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801mkIIMR |
| 価格 | 238000円 |
| 発表日 | 85/11 |
| 出荷日 | 85/11 |
| CPU | μPD780C-1 |
| クロック | 4MHz |
| ROM | MAIN 96KB、DISK 2KB |
| 標準RAM | 192KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, 汎用I/OI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | 年サポートなし |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 46<br>最大 (W): 80 |
| 外形寸法 | 本体 (mm): W 400 × D 345 × H 128.5<br>キーボード(mm): W 412 × D 195 × H 32 |
| 重量 | 本体 (Kg): 8.8<br>キーボード(Kg): 1.4 |

### PC-8801FH model30

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b030-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801FH model30 |
| 価格 | 168000円 |
| 発表日 | 86/11 |
| 出荷日 | 86/11 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 192KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 2KB |
| 拡張スロット数 | 1 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F, ヘッドホン端子, LINEOUT端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 46<br>最大 (W): 80 |
| 外形寸法 | 本体 (mm): W 385 × D 343 × H 110<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 9<br>キーボード(Kg): 1.5 |

### PC-8801MH

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b035-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801MH |
| 価格 | 208000円 |
| 発表日 | 86/11 |
| 出荷日 | 86/11 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、DISK 8KB |
| 標準RAM | 192KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 2KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F, ヘッドホン端子, LINEOUT端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 46<br>最大 (W): 80 |
| 外形寸法 | 本体 (mm): W 385 × D 343 × H 110<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 9<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*電源ケーブル*お客様登録カード*保証書<br>*パソコンご利用の手引き<br>*マニュアル4冊:N88-BASIC関連:プログラマーズガイド/リファレンス<br>マニュアル:本体関連:ユーザーズガイド<br>*FD2枚:N88-日本語BASICシステムディスク/N88-BASICシステムディスク |

### PC-88VA

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b047-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-88VA |
| 価格 | 298000円 |
| 発表日 | 87/03 |
| 出荷日 | 87/03 |
| CPU | μPD9002 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 480KB、辞書 288KB、DISK 8KB |
| 標準RAM | 512KB |
| 最大ユーザーズメモリ | 1.5MB |
| グラフィックVRAM容量 | 256KB |
| サウンドVRAM |  |
| テキストVRAM | 64KB(スプライト兼用) |
| 拡張スロット数 | 3(ビデオボード用含む) |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.05A<br>-12V: 0.07A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F, LINEOUT, ヘッドホン端子, ビデオ端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 55<br>最大 (W): 81 |
| 外形寸法 | 本体 (mm): W 440 × D 345 × H 150<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 11<br>キーボード(Kg): 1.5 |
| 備考 | 数値データプロセッサ(PC-88VA-07)は、PC-88VAでは使用不可。本機には実装<br>できない。ビデオボード(PC-88VA-11K)は、PC-88VAでは使用不可。本機には<br>PC-88VA-11使用。なお、PC-88VA2/VA3では、両ボードが使用可能である。<br>日本語MS-DOS(Ver2.11)ソフトウェア開発セットを使用しても、PC-9800<br>シリーズのソフトは動作しません。但し、一部のソフト(特に言語関係)で<br>利用できるものがあります。PC-88VA2/VA3には標準添付されている「アニメ<br>フレーマー」は本機では別売となっている |

### PC-8801FA

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b025-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801FA |
| 価格 | 168000円 |
| 発表日 | 87/10 |
| 出荷日 | 87/10 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、DISK 2KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 48KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM | 256KB |
| テキストVRAM | 4KB |
| 拡張スロット数 | 1 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, LINEIN(2ch), LINEOUT(2ch), ヘッドホン端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 31<br>最大 (W): 60 |
| 外形寸法 | 本体 (mm): W 385 × D 343 × H 110<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 8.5<br>キーボード(Kg): 1.5 |

### PC-8801MA

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b031-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801MA |
| 価格 | 198000円 |
| 発表日 | 87/10 |
| 出荷日 | 87/10 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、DISK 8KB |
| 標準RAM | 192KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM | 256KB |
| テキストVRAM | 4KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, デジタルCRTI/F, アナログCRTI/F), LINEIN(2ch), LINEOUT(2ch), ヘッドホン端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 39<br>最大 (W): 70 |
| 外形寸法 | 本体 (mm): W 385 × D 343 × H 110<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 8.5<br>キーボード(Kg): 1.5 |

### PC-88VA2

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b048-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-88VA2 |
| 価格 | 298000円 |
| 発表日 | 88/03 |
| 出荷日 | 88/03 |
| CPU | μPD9002 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 768KB、辞書 512KB、DISK 16KB |
| 標準RAM | 512KB |
| 最大ユーザーズメモリ | 1.5MB |
| グラフィックVRAM容量 | 256KB |
| グラフィックVRAM画素数 | 640*400 |
| グラフィックVRAM色数 | 4096色中16色指定 |
| サウンドVRAM | 256KB |
| テキストVRAM | 256KB(スプライト兼用) |
| 拡張スロット数 | 3(ビデオボード用含む) |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.05A<br>-12V: 0.07A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRT/I/F, LINEINI/F, LINEOUT, ヘッドホン端子, ビデオ端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 50<br>最大 (W): 80 |
| 外形寸法 | 本体 (mm): W 440 × D 345 × H 150<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 10.2<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*マウス*お客様登録カード*保証書<br>*NECサービス窓口(一覧表)*パソコンご利用の手引き<br>*マニュアル5冊:N88-日本語BASICV3関連:プログラマーズガイド/リファレンス<br>マニュアル:本体関連:ユーザーズガイド/オペレーションガイド:アプリケー<br>ションガイド<br>*FD1枚:PC-Engineシステムディスク |
| 備考 | 専用のビデオボードはPC-88VA-11Kですが、従来のビデオボードPC-88VA-11を<br>お持ちの場合、どちらも本機で使用可能です。<br>日本語MS-DOS(Ver2.11)ソフトウェア開発セットを使用しても、PC-9800<br>シリーズのソフトは動作しません。但し、一部のソフト(特に言語関係)で<br>利用できるものがあります。 |

### PC-88VA3

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b049-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-88VA3 |
| 価格 | 398000円 |
| 発表日 | 88/03 |
| 出荷日 | 88/03 |
| CPU | μPD9002 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 768KB、辞書 512KB、DISK 16KB |
| 標準RAM | 512KB |
| 最大ユーザーズメモリ | 1.5MB |
| グラフィックVRAM容量 | 256KB |
| グラフィックVRAM画素数 | 640*400 |
| グラフィックVRAM色数 | 4096色中16色指定 |
| サウンドVRAM | 256KB |
| テキストVRAM | 256KB(スプライト兼用) |
| 拡張スロット数 | 3(ビデオボード用含む) |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.05A<br>-12V: 0.07A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ<br>その他: 3.5インチ2TD(9.3MB)×1 |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, LINEIN, LINEOUT, ヘッドホン端子, ビデオ端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 58<br>最大 (W): 90 |
| 外形寸法 | 本体 (mm): W 440 × D 345 × H 150<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 10.8<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*マウス*お客様登録カード*保証書<br>*NECサービス窓口(一覧表)*パソコンご利用の手引き<br>*マニュアル5冊:N88-日本語BASICV3関連:プログラマーズガイド/リファレンス<br>マニュアル:本体関連:ユーザーズガイド/オペレーションガイドアプリケー<br>ションガイド<br>*FD2枚:PC-Engineシステムディスク/9.3MBタイプマイクロフロッピィー<br>ディスク |
| 備考 | 専用のビデオボードはPC-88VA-11Kですが、従来のビデオボードPC-88VA-11を<br>お持ちの場合、どちらも本機で使用可能です。<br>日本語MS-DOS(Ver2.11)ソフトウェア開発セットを使用しても、PC-9800シリーズ ：のソフトは動作しません。但し、一部のソフト(特に言語関係)で利用できる<br>ものがあります。<br>9.3MBタイプ3.5インチFDDを内蔵していますが、外付の同ユニットを接続する<br>ためには9.3MBマイクロフロッピィディスクインタフェースボード(PC-88VA-<br>22)が必要です。また、外付ドライブはVA3の場合、1台のみ利用可能です。 |

### PC-8801FE

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b026-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801FE |
| 価格 | 129000円 |
| 発表日 | 88/10 |
| 出荷日 | 88/10 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、文字フォント 4KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 64KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 |  |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, ビデオ出力端子, ヘッドホン端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 30<br>最大 (W): 42 |
| エネルギー消費効率 (W) | 30 |
| 外形寸法 | 本体 (mm): W 354 × D 345 × H 85<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 7<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*お客様登録カード*保証書<br>*NECサービス窓口(一覧表)*パソコンご利用の手引き<br>*マニュアル1冊:ユーザーズガイド<br>*FD1枚:システムディスク(デモンストレーション/ユーティリティ) |
| 備考 | ビデオ入力端子付テレビとの接続は市販のビデオ用ケーブル使用。ビデオには<br>録画不可。拡張スロットをもっていない為サウンドボードII(PC-8801-25)<br>以外のボードは拡張不可。添付ソフトはデモディスク1枚。内容はデモンスト<br>レーションとディスクフォーマット&バックアップユーティリティ。N88-日本語<br>BASICシステムディスク及びマニュアルは、別売のPC-88D41-2W\\16.000を使用<br>ディスプレイモードは次のキーを押しながらリセットを押すことにより切り<br>替えます。F・8で高解像度、F・9で標準解像度、F・10でビデオです。 |

### PC-8801MA2

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b032-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801MA2 |
| 価格 | 168000円 |
| 発表日 | 88/10 |
| 出荷日 | 88/10 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| ROM | MAIN 128KB、文字フォント 2KB |
| 標準RAM | 192KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| サウンドVRAM | 256KB |
| テキストVRAM | 4KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, LINEIN(2ch), LINEOUT(2ch), ヘッドホン端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 |  |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 45<br>最大 (W): 60 |
| 外形寸法 | 本体 (mm): W 385 × D 345 × H 105<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 8.5<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*お客様登録カード*保証書<br>*パソコンご利用の手引き*NECサービス窓口(一覧表)<br>*マニュアル3冊:N88-BASIC/N88-日本語BASIC関連:プログラマーズガイド/<br>リファレンスマニュアル本体関連:ユーザーズガイド<br>*FD1枚:N88-日本語BASICシステムディスク |

### PC-8801FE2

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b027-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801FE2 |
| 価格 | 119000円 |
| 発表日 | 89/10 |
| 出荷日 | 89/10 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| CPU の注記 | メインメモリアクセス・ノーウエイト |
| ROM | MAIN 128KB、文字フォント 4KB |
| 標準RAM | 64KB |
| 最大ユーザーズメモリ | 64KB |
| グラフィックVRAM容量 | 48KB |
| グラフィックVRAM画素数 | 640*400 |
| グラフィックVRAM色数 | 512色中8色1画面 |
| サウンドVRAM |  |
| テキストVRAM | 4KB |
| 拡張スロット数 |  |
| 標準実装ドライブ | FDD: 5インチ2D×2ドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, ヘッドホン端子, ビデオ出力端子 |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM3音/SSG3音 |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 | 基準レベル0 |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 30<br>最大 (W) |
| エネルギー消費効率 (W) | 30 |
| 外形寸法 | 本体 (mm): W 354 × D 343 × H 85<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 7<br>キーボード(Kg): 1.5 |
| 備考 | ビデオ入力端子テレビとの接続は、市販のビデオ用ケーブルを使用。ビデオ<br>には録画不可。拡張スロットをもっていない為、サウンドボードII(PC-8801<br>-25)以外のボードは拡張不可。添付ソフトはデモディスク1枚(内容はデモン<br>ストレーションとディスクフォーマット&バックアップユーティリティ)<br>N88-日本語BASICシステムディスク及びマニュアルは、別売のPC-88D41-2W<br>\16.000を使用。ディスプレイモードは、次のキーを押しながらリセットを<br>押すことにより切り替え可。F・8(高解像度)F・9(標準解像度)F・10(ビデオ) |

### PC-8801MC model2

出典: <https://support.nec-lavie.jp/support/product/data/spec/cpu/b034-1.html>

| 項目 | 内容 |
|---|---|
| 型名 | PC-8801MC model2 |
| 価格 | 199000円 |
| 発表日 | 89/11 |
| 出荷日 | 89/11 |
| CPU | μPD70008AC-8 |
| クロック | 8MHz/4MHz |
| CPU の注記 | メインメモリアクセス・ノーウエイト |
| ROM | MAIN 128KB、文字フォント 2KB |
| 標準RAM | 192KB |
| 最大ユーザーズメモリ | 448KB |
| グラフィックVRAM容量 | 48KB |
| グラフィックVRAM画素数 | 640*400 |
| グラフィックVRAM色数 | 512色中8色1画面 |
| サウンドVRAM | 256KB |
| テキストVRAM | 4KB |
| 拡張スロット数 | 2 |
| 拡張スロット電源容量 | +5V: 0.5A<br>+12V: 0.1A<br>-12V: 0.05A |
| 標準実装ドライブ | FDD: 5インチ2D/2HD×2ドライブ<br>その他: CD-ROMドライブ |
| 内蔵インタフェースコネクタ | プリンタI/F, マウスI/F, RS-232CI/F, アナログCRTI/F, ヘッドホン端子, LINEIN(2ch), LINEOUT(2ch) |
| 漢字 | 標準:第一、第二 |
| サウンド機能 | FM6/リズム6/SSG3/ADPCM |
| カレンダ時計 | μPD4990使用、年サポートあり |
| ＶＣＣＩ適合 | 基準レベル0 |
| 使用条件 | 電圧: AC100V±10%<br>周波数: 50/60<br>温度: 10～35<br>湿度: 20～80%(結露なし) |
| 消費電力 | 標準 (W): 40<br>最大 (W): 55 |
| エネルギー消費効率 (W) | 40 |
| 外形寸法 | 本体 (mm): W 158 × D 361.2 × H 334.6<br>キーボード(mm): W 462 × D 194.5 × H 33 |
| 重量 | 本体 (Kg): 9.3<br>キーボード(Kg): 1.5 |
| 添付品 | *キーボード*CD-ROMドライブ*お客様登録カード*保証書<br>*パソコンご利用の手引き<br>*マニュアル3冊:N88-BASIC/N88-日本語BASIC関連:プログラマーズガイド/<br>リファレンスマニュアル:本体関連:ユーザーズガイド<br>*FD1枚:N88-BASIC/N88-日本語BASICシステムディスク |
| 備考 | ゲーム機PCEngineのCD-ROMユニットを持っている場合、そのドライブがMCで<br>使用可能。但し、PCEngineのソフトは使用不可。<br>MCには、model1と2共に、CD-ROMインタフェースが内蔵されており、I/Oポート<br>の90h～9Fhを使用している。そのため従来の拡張ボード(特に自作のもの)を<br>使用する際にはこのアドレス間が使用できないので注意すること。 |
