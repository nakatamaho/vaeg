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

# PC-8001/8801 のテキスト・グラフィック VRAM の覚え書き

保守者が示した Web の解説記事
[テキストおよびグラフィック VRAM についての覚え書き](https://mydocuments.g2.xrea.com/html/p8/vraminfo.html)
（PC-80/88 系のテキスト VRAM、CRTC と DMAC、グラフィック VRAM について、
筆者が実機で試した結果を含む）の要点を、
vaeg の作業のために自分の言葉でまとめたもの。記事の筆者自身が、実機の
調子が怪しく結果をそのまま信じないよう書いているので、ここの内容も
**未確認の資料**として扱う。表記は記事に合わせ、V1 は PC-8001・
PC-8801／mkII と SR 以降の V1S をまとめた呼び方、V1H は V2 と同じ扱い。

関連: [M195](../agents/tasks/M195_8801_mode_labels.md)（モードの表記）、
[S モードの待ち](pc8801-s-mode-waits.md)（M180／M181）。

## モードと速さに関わる点

- **V1（V1S）のテキスト VRAM はメイン RAM の中**にあり、表示の間は
  DMA コントローラがそこを読むため、CPU が止められる。テキスト表示を
  止める（CRTC に `OUT 51h,0`、または DMAC のポート 68h に 0）と CPU が
  速くなる。V1 時代のゲームはこれを使った。
- この DMA で CPU の間隔が乱れ、CPU で作る BEEP の音程が濁る。N88-BASIC
  の `CMD SING` の `X0` や `CMD TEXT OFF` は、表示を止めて（ポート 51h に
  0）これを避ける。
- **V2（と V1H）ではテキスト VRAM が別のバンク（高速 RAM）**になる。
  ポート 32h のビット 4 が 0 で高速テキスト RAM、1 でメイン RAM。
  グラフィック VRAM を選んでいる間は、32h を変えても効かない。
- テキストの DMA の開始アドレスは、V1S では 0000h〜FFFFh のどこでもよい
  （0000h を含むと表示が乱れる）、V1H／V2 では F000h〜FFFFh に限られる。
  既定は F3C8h（N モードは F300h）、量は 3000 バイト（80 桁＋アトリ
  ビュート 40 バイト、×25 行）。
- **V1S では、C000h〜FFFFh にグラフィック VRAM を選んでいるだけで CPU が
  遅くなる**（記事の空ループで 22 秒対 6 秒）。V1H／V2 では変わらない。
- ポート 40h（出力）ビット 4 は **グラフィックのハイスピードモード**で、
  V1S のときだけ効く。BASIC（V1S）の `SCREEN` の第 2 引数が 1 で
  ビット 4＝1 になり、記事の塗りつぶしは 34 秒から 17 秒になった。
- ポート 31h（入力）ビット 7 が V1／V2（1 で V1）、ビット 6 がスピード
  （0 で標準＝V1S、1 で高速）。
- 垂直同期は 15 kHz で約 55 Hz、24 kHz で約 62 Hz（記事が引く別の測定）。

## 起動時の違い

- V2 は**アナログパレット**（ポート 32h ビット 5＝1）で起動する。V1S 用の
  ソフトをそのまま V2 で動かすと、デジタルのつもりの色 0〜7 が青の濃淡に
  なり、画面が青っぽくなる。
- V1 で電源を入れると、アナログの背景色（ポート 54h、ビット 7＝1）が
  初期化されず白になることがある。V2 で一度リセットするか、
  `OUT 54h,80h`、`OUT 54h,C0h` で黒に戻る。

## テキスト VRAM とアトリビュート

- 1 行 120 バイト（80 文字＋アトリビュート 40 バイト）。アトリビュートは
  「開始桁、属性」の 2 バイトの組で、1 行に最大 20 組（CRTC の設定で
  1〜20）。
- 属性: 白黒モードではビット 7 がセミグラフィック、5 がアンダーライン、
  4 がアッパーライン、2〜0 が反転・点滅・シークレット。カラーモードでは
  ビット 3 が 1 なら色（7〜5 が G・R・B、4 がセミグラフィック）、0 なら
  装飾（白黒と同じ並び）。
- 色と装飾は別の組で指定する。同じ開始桁に 2 組は置けない。行の最初の組の
  開始桁は、何を書いても 0 として扱われる。
- 記事の実験では、**開始桁は並べ替えてから順に、属性値は書いた順に**
  拾われる。例: 開始桁を 0、70、60、…、20 と逆順にし、属性値を順に
  書くと、0、20、30、… の順に属性値が割り当たった。
- アンダー／アッパーラインは、点滅とシークレットの影響を受けず、反転の
  影響は受ける。
- 40 桁では偶数アドレスだけが表示され、アトリビュートの奇数の桁も無視
  される。20 行では 25 行分のうち 20 行だけ使う。
- 初期のアトリビュートは白黒で `80h, 00h`、BASIC の `CONSOLE` でカラーに
  すると `80h, E8h`。
- セミグラフィックは 160×100 で、1 バイトが 2×4 ドット。属性は文字と
  同じに効く。

## CRTC（uPD3301、コマンド 51h・パラメータ 50h）と DMAC

- RESET（00h）の後にパラメータ 5 バイト: DMA キャラクタモード（必ず 1）と
  1 行の文字数−2、点滅の速さと行数−1、1 行おき表示・カーソルの形と
  1 文字のライン数−1、垂直帰線の行数−1 と水平帰線の文字数−2、
  アトリビュートの種類（白黒 000、カラー 010）と 1 行の最大組数−1。
- 1 文字のライン数: 25 行は 15 kHz で 8、24 kHz で 16。20 行は 10 と 20。
  垂直帰線: 25 行は 7 と 3、20 行は 6 と 2。水平帰線: 32 と 26。
- コマンドだけの 00h（STOP DISPLAY）はテキストもグラフィックも消す。
  再開には同期ビット（ポート 40h ビット 3）の操作がいる。
- START DISPLAY（20h／21h、ビット 0 で全画面の反転）、SET INTERRUPT MASK
  （40h〜43h、オートロードでは両方マスク）、LOAD CURSOR（80h／81h）、
  RESET INTERRUPT（A0h）、RESET COUNTERS（C0h）。51h を読むと
  ステータス（VE、U、N、E、LP）。
- 特殊制御文字（開始桁の位置に E0h／60h、次のバイトで I・V・D）は、
  オートロードでは割り込みもステータスも出なかった。
- DMAC（i8257）: ch2（60h〜67h のうち 64h／65h）がテキスト。開始
  アドレス 16 ビット、転送量−1 の 14 ビットとリードのモード。上下の
  バイトはフリップフロップで、ポート 68h に書くと下位からに戻る。
  68h（入力）のビット 4 が UPDATE、ビット 2 が ch2 の TC。TC は一度
  読むと 0 に戻る。記事の測定では、どちらも垂直帰線とは重ならない。
- ポート 40h（入力）ビット 5 が垂直帰線、ビット 1 が 24 kHz（0）か
  15 kHz（1）か。
- 転送量を 2 画面分にすると、2 つの画面が 1 フレームごとに交互に出る
  （27 色の擬似表示に使われた）。行数を 50（32）にして 1 文字のライン数を
  減らすと、セミグラフィックが 2×2（2×3）ドット単位で色付けできる。
- ポート 30h（出力）ビット 0 が 80／40 桁、ビット 1 が白黒／カラー。
  ポート 31h（出力）ビット 5 が 20／25 行。どちらも CRTC の設定と合わせる。
  31h と CRTC の行数を食い違わせると、文字の縦の大きさと画面全体の行数が
  別々に効く。

## グラフィック VRAM

- C000h〜FE7Fh に 80 バイト×200 ラインの B・R・G の 3 プレーン。
  FE80h〜FFFFh も VRAM で表示はされない（ALU は効く）。
- 独立アクセス: ポート 5Ch／5Dh／5Eh で B／R／G、5Fh でメイン RAM。
  5Ch を読むと選択中のプレーン。ALU モードにすると選択はメイン RAM に
  戻り、ALU を切っても元に戻らない。
- ALU（ポート 32h ビット 6）: 34h がプレーンごとの演算（AND NOT、OR、
  XOR、何もしない）、35h ビット 7 がグラフィック／メイン RAM、ビット 5〜4
  が書き込みの方法（34h の演算、3 プレーン同時のコピー、R→B、B→R）、
  ビット 2〜0 が比較の色。ALU で読むとレジスタには比較の結果が入り、
  VRAM の中身は 8 ビットの内部バッファに入る（16 ビットの読み書きでは
  同時コピーは働かない）。
- 400 ライン（24 kHz で白黒のときだけ）: B が上半分、R が下半分。
- 白黒モード: ポート 52h で黒の部分の色（デジタル）、54h のビット 7＝1 で
  アナログの背景色。白の部分はテキストのアトリビュートの色（と反転）を
  受け、アナログパレットを変えるとテキストの色もアナログになる。
  53h でプレーンとテキストの表示を消せる。53h のプレーンの設定は白黒の
  ときだけ効くが、**カラーのときに書いた値も、白黒に戻ったら効く**
  （記事は、ここを落とすエミュレータの不具合を挙げている）。
- パレット 54h〜5Bh: デジタルは GRB の 3 ビット。アナログはビット 7〜6
  が 00 で R・B、01 で G（各 3 ビット、512 色）。デジタルのときにアナログ
  の書き方をすると、00 として扱われる。白黒のときはパレットは効かない
  （値は残る）。SR で増えたポートは V1 でも使える。

## 表示の途中での変更（記事の実験）

- パレットの変更は水平帰線ごとに効く（ラスターで 8 色を超えられる）。
  タイミングはクロック、S/H の待ち、15／24 kHz で変わる。
- 表示の途中で 200／400 ラインの切り替え、グラフィックの表示のオン／オフ
  は効いた。
- 32h のデジタル／アナログの切り替えは、パレットの書き方を変えるだけで、
  表示は変わらなかった。30h の 80／40 桁、白黒／カラーの切り替えは、
  画面が乱れた。
