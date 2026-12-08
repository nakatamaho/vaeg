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

# M201 — PC-8801 FH 以降のモードとクロックを分ける

Status: **PLANNED; implementation NOT_STARTED; G201 human gate PENDING.**
Branch: `milestone/m201-mode-clock`（未作成）; commit prefix `M201:`.

## 依頼（保守者、2026-12-07）

M195 の G195 の前の話し合いで決めた積み残し。

- 実機の FH/MH 以降では、BASIC モード（V1S、V1H、V2）とクロック
  （4MHz、8MHzS、FE2／MC は 8MHzH も）は別のスイッチで、V1S 8MHz や
  V1H 4MHz も選べる。V2 に S/H の区別はない。メモリーウエイト（ON／OFF）は
  初期設定の別の項目（M198）。
- vaeg は一つの H/S の設定でモードとクロックを一緒に動かすので、選べるのは
  V1S 4MHz、V1H 8MHz、V2 4MHz、V2 8MHz だけ。M195 は表記だけを直した
  （`V2 (8MHz)` など）。

## 範囲（案、着手時に確定）

1. FH 以降で、モードとクロックを別々に選べるようにする（起動メニュー、
   設定、最近の起動、コマンドライン）。mkIISR〜MR の V1H（4MHz）も
   選べるようにする（M195 では灰色の項目）。
2. ゲストから見える値を確かめる: ポート 31H のビット 7（V1／V2）とビット 6
   （スタンダード V1S か、ハイスピード V1H／V2 か）、ポート 6EH の
   ビット 7（クロック、0 が 8MHz）。V2 のときのビット 6 も含む。
3. 8MHzH（FE2／MC だけ。4MHz、8MHzS、8MHzH の 3 つから選べ、既定は
   8MHzH。下の「機種ごとのクロック」）。
4. V1H はハイスピードモード（V1 のメモリマップのまま、V2 のように
   テキスト VRAM の DMA ウエイトなしでアクセスする）で、クロックとは別
   （保守者、2026-12-08）。vaeg の V1S と V1H が、この DMA ウエイトを
   実機どおりに分けているかを確かめる。mkIISR〜MR の V1H（4MHz）は、
   M195 では灰色の項目のまま残し、ここで選べるようにする（保守者の決定、
   2026-12-08）。
5. 待ちの数値は扱わない。`docs/agents/plans/z80-accuracy-wait-plan.md`
   （M192 のブランチ）のフェーズ B で扱う。そこでは、4MHz でのメモリー
   ウエイトの効きと、8MHzS の待ちとメモリーウエイトの待ちの重なりも測る。

## 速さの設定の整理（保守者の決定、2026-12-07）

今の vaeg には、実行速度（10〜400%、No Wait）、CPU クロック（倍率 × 速度）、
ホストの待ち時間（1 フレームの最小間隔）の 3 つがあり、違いがわかりにくい。
M201 で次のように分ける。

- **速度**（エミュレータの都合）: 実行速度（100%、No Wait、10〜400%）。
  ホストの待ち時間はこの中の詳細に移し、ふだんは見せない。
- **ハードウェア**（実機の部品にあたるもの）:
  - **CPU**: 2、4、6、8、12、16、20、32MHz と「任意」。PC-8801／8001 系
    だけでなく **VA の CPU にも同じ選択肢を使う**（保守者、2026-12-07。
    vaeg-speed セッション経由の指定 "CPU clock 2,4,6,8,12,16,20,32MHzで"
    を、このセッションで確認）。実機にある値（FH 以降の 4MHz と
    8MHzS、FE2／MC の 8MHzH、VA の S／H）には印を付ける。
  - **FDD**（サブシステムの CPU）: 今は設定の項目がない。要るかは着手時に
    決める。
  - **SGP**: 今の SGP 速度。
  - **8087**: 有無とクロック。
  - **メモリーウエイト**: ON／OFF（FH 以降、M198）。
- 実機の 4MHz と 8MHz は、ほかの値と区別できる正確な設定として持つ
  （待ちの計画のフェーズ B の計測が、この 2 つでだけ待ちを定義するため）。
  実機にない値を選んだときは、実機の待ちの数値を当てはめず、速さだけが
  変わる。
- 既存の設定（`clk_mult`、`CPU_Speed`、`PacingMs` など）とコマンドライン
  （`--cpumult` など）からの移し方、古い設定ファイルの読み込みは、
  着手時に決めて記録する。

## 機種ごとのクロック（保守者の提示、2026-12-08）

[モードスイッチ（kiwi-us.com）の 8MHzH の節](https://www.kiwi-us.com/~ohta/pc88/mode.htm#8MHzH)
によれば、FE2 と MC だけが 4MHz、8MHzS、8MHzH の 3 つを持つ。
◎ は既定（その世代のふつうの設定）、○ は選べるもの、－ はないもの。

| 機種 | 4MHz | 8MHzS | 8MHzH | 設定方法 |
|---|---|---|---|---|
| PC-8001、mkII、mkIISR | ◎ | － | － | （mkII、mkIISR は DIPSW） |
| PC-8801、mkII | ◎ | － | － | DIPSW |
| mkIISR、TR、FR、MR | ◎ | － | － | SSW |
| FH、MH、FA、MA、FE、MA2 | ○ | ◎ | － | SETUP＋SSW |
| **FE2、MC** | ○ | ○ | ◎ | SETUP |
| PC-88VA | ○ | ◎ | － | SSW |
| PC-88VA2／3 | ○ | ◎ | － | SETUP |
| PC-98DO、DO+ | ○ | ◎ | － | SETUP |

- M201 では、FE2／MC で 8MHzH を選べるようにし、既定を 8MHzH にする。
  8MHzH は 8MHz で待ちを除いたモード（M198 の調査では、このときメモリー
  ウエイトは ON でも OFF として動く）。待ちの数値はフェーズ B で測る。
- 4MHz: PC-8001 系の全部と PC-8801〜mkIIMR のクロック（切り替えが
  なかったので明記されない）。8MHz（8MHzS）: FH/MH から。少し待ちが入る。
  MC／FE2 が出るまでは単に「8MHz」と呼ばれた。クロックは BASIC モードと
  独立なので、V1S 8MHz のような組み合わせも選べる（利用価値は小さい）。
- VA の S/H: VA は本体前面のスピードスイッチ、VA2／3 はセットアップの
  「スピード」で、S（標準）が 4MHz 相当、H（ハイスピード）が 8MHzS 相当。
- 8MHzH は対応していないソフトもあるので、8MHz で試すときは 8MHzS から
  試すのがよい（出典の推奨）。GUI のヒントにこの旨を書く。
- PC-98DO+ は vaeg の機種表（`sdl2/extrarom.c`）にまだない。

## ソフトウェアからの判別（保守者の提示、2026-12-08、kiwi-us.com）

ソフトはモードスイッチの状態を読めるので、複数の設定に対応したソフトも
ある。そのスイッチがある機種でだけ意味を持つ（V1／V2 の判別は SR 以降
など）。機種そのものの判別は、BASIC ROM の版の情報を見るのがふつう。

PC-8801 系（読み出し）:

| ポート | ビット | 内容 | 0 のとき | 1 のとき |
|---|---|---|---|---|
| 30H | 0 | BASIC モード | N-BASIC | N88-BASIC |
| 31H | 7 | V1／V2 | V2 | V1 |
| 31H | 6 | ハイスピード | スタンダード（V1S） | ハイスピード（V1H／V2） |
| 6EH | 7 | CPU クロック | 8MHz | 4MHz |

PC-8001 系（読み出し）:

| ポート | ビット | 内容 | 0 のとき | 1 のとき |
|---|---|---|---|---|
| 30H | 0 | 起動時の BASIC | N-BASIC | N80-BASIC |
| 33H | 7 | ROM モードの制御 | N80SR-BASIC | N/N80-BASIC |

- M201 の範囲 2 で、vaeg がこれらを実機どおりに返すかを確かめる。特に、
  モードとクロックを分けたあと、31H のビット 6（V2 では 1）と 6EH の
  ビット 7 が、選んだモードとクロックにそれぞれ従うこと。8MHzS と
  8MHzH は 6EH では区別されない（どちらも 0）。

### vaeg の今の値（vaeg-speed セッションの観測、2026-12-08）

M192 のブランチから作った vaeg の PC-8801MA で、小さなゲストの
プログラムで読んだ値:

| 設定 | 31H | 6EH |
|---|---|---|
| V1S（`V1V2_Standard` = true） | F9h | FFh |
| V1H（`V1V2_Standard` = false） | F9h | 7Fh |
| V2 | 79h | 7Fh |

- 31H のビット 6 は V1S でも 1 のまま（実機では 0）。S/H の設定は
  6EH のビット 7（クロック）だけを動かしている。
- M201 では、V1S でビット 6 を 0 にし（クロックに関係なく）、6EH の
  ビット 7 をクロックの設定だけに従わせる。M192 の結果の表は、M201 が
  入るまで vaeg の V1S を S/H の読み違いとして示す（M192 側で注記する）。

## 資料（保守者の提示、2026-12-06〜07）

- [モードスイッチ（kiwi-us.com）](https://www.kiwi-us.com/~ohta/pc88/mode.htm):
  ソフトの対応表記とスイッチの対応（N、N80、N80SR、V1S 4MHz、V2 4MHz、
  V2 8MHzS、V2 8MHzH）と、ポート 30H、31H、6EH での判別。
- [PC-8801 シリーズの解説（crazyunit）](https://www7b.biglobe.ne.jp/~crazyunit/pc88.html)
- [PC-8801 シリーズの解説（gamepres.org）](https://www.gamepres.org/pc88/library/8801_2.html)

## G201（人のゲート、案）

標準のゲートに加えて、FH 以降の機種で V1S 8MHz と V1H 4MHz を選んで
起動でき、ステータス表示と About が選んだ組み合わせを示すこと。
CPU クロックの 2〜32MHz と任意を、PC-8801 系と VA の両方で選べること。
速度とハードウェアの設定が、上の整理どおりに分かれていること。
