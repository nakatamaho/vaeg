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
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# p8suite（PC-88 の実機チェック用ツール集）をチェックに使う（メモ）

保守者が提示（2026-12-20）。vaeg の確認に使えそうな点のメモ。

- 配布ページ: [randd88.html](https://mydocuments.g2.xrea.com/html/p8/randd88.html)
  （同じ作者の [VRAM の覚え書き](pc8801-vram-notes.md) と同じサイト）
- 版: `p8suite_20240730.zip`（D88 とソース付き。アセンブラのソースは
  `source/*.z80`）。旧版 `p8suite_20220818.zip` も配布されている。
- README の条件は「改造・追加などは自由に」だけで、再配布の条件は
  書かれていない。**ディスクもソースも vaeg のリポジトリには入れない。**
  使うときは配布ページから各自で取る。

## 中身

起動するとメニューが出る。テンキーの 8・2 で選び、RETURN で実行する。
キーボードがなくても、内蔵 FM 音源の機種ならジョイスティックで操作できる。
Memory Test と CPU Clock 以外は、ESC でメニューに戻る。作者の確認機は 88MA2。

| 項目 | 内容 | vaeg で確かめられそうなこと |
|---|---|---|
| Keyboard Checker | 押したキーを画面に出す | キー配置とキーマトリクス |
| Memory Test（memtest88） | メイン RAM・テキスト VRAM・GVRAM・拡張 RAM（最大 256 バンク）の読み書き。ROM は CRC を出す（機種で値が違う）。カナロックで一時停止。メニューには戻らない | メモリマップ、バンク切り替え、ROM の割り当て（CRC を実機と比べる） |
| Linearity | 画面の縦横のずれと境界のテストパターン | 表示範囲 |
| Digital RGB | デジタル 8 色と中間色 | デジタルの色 |
| Analog RGB | アナログで RGB 各 8 階調。SR 以降で、1 画面に 8 色を超えるアナログ色（ラスターでパレットを書き換える）。**24 kHz だけ** | パレット変更のラスタータイミング（M206 のウェイトにも関係する） |
| Manual Lag Test | 中央のマークが重なったときにスペース（またはジョイスティックのボタン）。表示と音のずれを測る | 入力・表示・音の遅れ |
| Bounce | 旧 NEC ロゴが跳ね回る。VBLANK を見て描く | VBLANK（ポート 40h ビット 5）の取れ方 |
| Mouse | SR 以降の OPN ポートのバスマウス（作者は実機未確認） | マウス入力 |
| CPU Clock | 条件を変えながら CPU の速さをソフトで測る。V1/V2 で意味のない測定は飛ばす。一度実行するとリセット待ち。値は目安 | **M205／M206（SCF/CCF とウェイト）**: 4/8 MHz、S/H、V1/V2 ごとの値を実機と比べる |

## vaeg で最初に動かした結果（2026-12-20、M203 の作業中）

- **PC-8801MA の V2 では、起動してメニューが出る。**
- **PC-88VA2 の V2 では、画面が赤いセミグラフィックで埋まる。**
  - p8suite はポート 30h を BASIC が残した白黒（ビット 1＝1）のままにし、CRTC をカラーの属性モードにして、属性 E8h を書く。
  - M203 で実機（ATTRPRB）から取った VA の規則では、30h が白黒のとき、E8h は赤いセミグラフィックになる。LSX-Dodgers の不具合（issue #95）と同じ形。
  - **実機の VA/VA2 で同じように赤くなるかは、まだ確かめていない。** 確かめれば、M203 の規則を確認する材料になる。
- ヘッドレスの入力スクリプトにはテンキーの 8・2 がないので、メニューの項目を自動では選べない（カーソルの下キーでは動かなかった）。自動のチェックに使うには、テンキーを入力スクリプトに足すか、項目を直接起動する方法が要る。

## 使い道の案

- **CPU Clock を、実機と vaeg の同じ機種・モードで並べる。** M205（SCF/CCF と 4 MHz の CRC）と M206（ウェイトの調整）の材料にする。実機の値は保守者が撮る。
- **Memory Test の ROM の CRC**: 機種ごとの ROM の割り当てを確かめる。
- **Analog RGB**: ラスターでのパレット変更のタイミングを、24 kHz で実機と比べる。
- **VA/VA2 で起動したときの赤い画面**: 実機でも赤いかを確かめる。
