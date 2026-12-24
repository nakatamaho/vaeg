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

# M209 第2回 WAITPRB1-R2 — 測定前の予測と判定

[第1回の未分離点](M209_r1_results.md)の二つだけを調べる。診断用であり、B1 の独立原振の証明、B2 の採否、全機種の速度調整ではない。

|票|条件（R1 と同じ番号、各対は OFF / ON）|
|---|---|
|MA-1|MA V1S、MW 01/02=4 MHz、03/04=8 MHz|
|MA-2|MA V1H、MW 05/06=4 MHz、07/08=8 MHz|
|MKII|mkII V1S 4 MHz、SW1-7 13/14|

各票内は順不同。LSX 1.67a、AUTO、手入力はスイッチのみ、REC/LOG と WPMEDIA.ID、5 有効回・補充最大2回・再測定1組は R1 と共通。各セル4分以内を目標とする。V2 は R1 の V1H とほぼ同じ。VA/VA2 は別 CPU・別の待ちで MW/SW1-7 の対にならず、いずれの問いにも不要。

## Q1: 40h bit 5 の窓か、表示中の競合か

F（立上り間）、V（High）、D（Low）を別試行。通常 B/R/W/N とテキスト DMA 停止 B/R/W/N、以下の追加行を同一 PC=9000h で測る。B は空、他は両相とも本体4個。LSX の 68h 設定 E4h からチャネル2だけを止める（E0h）。DI 中、同期前に変更し、異常時も EI・保存前に E4h に戻す。CRTC の周期設定は変えない。DMA 再開後に CRTC の表示を再始動する。

**時間基準の補足（初期試作後・実機測定前）**：`io/n80_crtc.c` の S では停止時も一様に 16% のバス占有があり、内部 T 校正では失った時間を測れない。命令の反復数の代わりに公称 600 Hz（INT2）を標本時計にする。通常表示で立上り間128周期を5組、専用 IM2 で割込み総数 J と ISR 冒頭の IN 40h が High の回数 H を同時に取る。`F=J/(600×128)` 秒、`V=H/(600×128)` 秒、時間比 H/J。5組の合計で算出し、各組の比も併記する。通常 B の V/F は時間比ではなく仕事量比。LSX のベクタページとマスクを復帰し、計数ループでは従来通り DI。REC 85 に状態、86 から J/H の16 bit LE 5対。再試行で短い窓を選別しない。タイムアウト・別ベクタ・J が 1100～1500 外・J または H の S>5%・MA の A64 との F 差 >3% はこの比較を保留。以下の検査は偏りの兆候を探すもので、原振系統と ISR 遅延上限は B1 で別途要確認。

V2 起動時も AUTO は機種確定後に EROM2 の 6FA5h を読み、`EVIDENCE` に BASIC V1・V2 両版を表示する（[共通判定仕様](M209_waitprb_design.md)）。R2 は対象外のため `IDENT ERROR` で停止し、REC・LOG は作らない。

### 位相と誤差区間（build CF8BD840、B51EC800 共通）

**MA、mkII とも INT2 の 600 Hz が CRTC と独立した時計であることは未証明。** 別の割込み源でも共通の原振や分周比によって同じ位相ばかりを標本にできる。5組の S がゼロでも安全とは言えず、MA の OPN Timer A と F が合っても H の偏りを否定できない。独立性を別途示せるまでは、全検査が範囲内でも Q1 の原因判定は `INCONCLUSIVE: INT2_INDEPENDENCE_UNPROVEN`。mkII には Timer A を要求しない。

- 各128フレームで High 検出後の Low 待ちのポーリング回数 HL を ISR で標本化する。High の標本だけ、4 MHz は16回、8 MHz は32回ごとの区間に分け、区間番号 0～7（7以上は7）のビットを立てる。REC 106～110 は5組の占有マスク。境界の取りこぼしやバス待ちがあり、絶対時間や一様性の推定には使わない。1組でも先頭区間なし、または4区間未満なら `PHASE_LOCK_SUSPECTED` として保留。少数位相の反復を検出するための必要条件で、広く分布する同期もあり得る。
- 各 J、H、A64、停止 B の F/V/D はそれぞれ `[最小−1, 最大+1]`。正の比 X/Y は `[X下限/Y上限, X上限/Y下限]`。MA では A64×144/7987200 秒と J/(600×128) 秒の比、停止 B では F/(V+D) が 1±3% 内かを調べる。次に H/J と停止 B の V/F の差を `[前者下限−後者上限, 前者上限−後者下限]` として ±1 ポイントと比較する。判定は丸め前の区間全体が許容内なら `WITHIN`、全体が外なら `OUTSIDE`、境界をまたげば `STRADDLES`。後二者・欠測では比較を保留。停止 B は相ごとの費用が同じと仮定した検算で、独立時計の代用ではない。

### LSX と画面の復帰条件

固定 LSX-Dodgers 1.67a の BIN 先頭からの16進オフセット（7バイトのヘッダ込み）。LD8X、LD88 とも 000E で DI、IM 2。LD8X の 005A、LD88 の 0066 から E4 に FF を出して E4B7／EEB7 に保存し、E6 を 0、I を E3／ED に設定する。081D／0923 からの再開処理は WKE6（E4B8／EEB8）に 02 を OR して出力・保存し、直前のバイトから E4 を再設定する。AUTOEXEC も WKE6 の他ビットを残す。`vaeg_waitprb_r2_disks` がこの初期化・再開列を照合する。

R2 は確認済みの BDOS 入口 C906（LD8X）／D906（LD88）でページを選ぶ。DI 中に I と E4/E6 の両シャドウを退避。IM は読み出せないので変更せず、LSX のベクタ表にも書かず、8800 の専用表に I だけ切り替える。通常終了・時間切れ・別ベクタとも E6 をマスクして I、E4、E6 の順で戻す。LSX 側のシャドウは変更しない。

テキスト DMA 停止は識別と時計測定の後、各試行の DI 区間だけ。RAM 2バイトとも復元し、照合結果はスタックに保留する。B51EC800 は同期失敗・復帰時の垂直帰線待ち時間切れでも 68:A0、64:C8/F3、65:B7/8B、51:43、68:E4、51:20 の順に画面用チャネルと表示を復帰してから処理する。照合失敗は復帰後に DI・HALT（BDOS 呼出しなし）。識別エラー・保存エラーの表示も DMA 停止区間の外に限る。

停止前に既に 40h bit 5 の High を待つが、停止区間は表示期間にも及ぶ。帰線待ちだけでは DMA 欠乏を防げない。CF8BD840 の復帰は 8257 の再設定までで、CRTC が表示を停止した場合に再始動できない。LSX `88INIT.ASM` の末尾と同じく割込みマスク、DMA 有効化、Start Display の順とする。初期化時と違って桁数・走査周期・属性は変更しておらず、同期の計測に使う CRTC のリセットやパラメータ再設定は行わない。実機での DU・VE の遷移は未確認。エミュレータのステータス値をその証明にしない。

B51EC800 の no-dma 群では復帰ごとに 68:A0 の直前で 51h を読み、群先頭から十進 +16 に最後の生値、+17 に復帰回数を記録する。LOG の `LAST51/N` は両方とも16進。停止前に時間切れなら回数に含めず、0回なら値は未測定。CF8BD840 はこの欄なしで復号する。

**バス待ちを除く実効時間の補助指標**は CPU 内部 T。停止時の N=NOP と A=ADD HL,BC（BC=0）は同一バイト数・同じ M1、追加バスなし、差が 7 T。区間 X の中央値 n に対し `T_X=28/(1/n_A−1/n_N)`。長い D で `b=T_D/n_B,D` を校正し、短い V は `b×n_B,V`、F は `b×n_B,F` でも求める。CPU 公称 4/8 MHz 換算は参考、まず T 数と V/F を比較する。MA は R1 の A64（64フレームの Timer A、64 tick）でも F を検算。mkII に OPN を仮定しない。内部差の一定性、停止時の相に依存しないバス費用を仮定する条件付き時計であり、原振の独立性や絶対時間の保証はない。

- 窓不足なら DMA 停止後も実機の V/F が vaeg より大きく、V 自体が長い。D の停止/通常の倍率は近い。
- 競合不足なら停止時の V/F と F は近く、実機 V1S の D だけが停止で大きく伸び、V はほぼ不変。MA V1H では伸びが小さいはず。両差があれば混合。
- 診断の目安：F 差 3% 以内、V/F 差 1 ポイント以内を近いとする。D の倍率差 5% 超を B/R/W の全てで確認し、V の変化は 5% 以内を要求。窓差は 1 ポイント超かつ V 差 5% 超。F のみ違う場合や行間の矛盾は保留。

## Q2: スイッチで増える待ち T 数

停止時 D の `c(row)=T_D/n_row,D` を使う。N−B は M1、P（LD A,11h）−N は即値、R/W（LD A,(HL) / LD (HL),A）−N は読/書、I40/I31（IN A,(n)）−P は入力だけが増える。各差を4で割り、公称 4/3/3/3/4 T を引く。主 RAM 6000h に対し RH/WH は A000h。出力や別デバイスに外挿しない。ON−OFF で固定費用を消す。MA 一律 M1 なら N−B だけ、データにも付くなら R−N、W−N も増す。mkII 読みだけなら R/RH のみ増え、P や W、入力は変わらない。両ポート、両配置で異なるなら別報告。

## 判定規則

REC/LOG 不整合、取り違え、欠測、タイムアウト、再測定後も S>5% は該当比較を無効とする。A≤N（時間差）、停止時の B の F と V+D の差 >3%、直接の T_F と B 校正 F の差 >5%、直接の T_V と B 校正 V の差 >15%、MA の A64 と公称換算 F の差 >5% は内部 T による絶対時計が不確定。J 時計の失格とはせず、Q2 は実効 T の対比のみとする。各中央値に最小～最大と端の±1反復を含め再計算し、閾値をまたぐ場合は判定不能。Q2 は差の区間全体が一整数の ±0.5 T 内ならその整数、他は範囲のみ。予測に合致すれば支持、反対方向または予測した差がない場合は棄却。保留を一致としない。実機一巡だけで設定変更の根拠にしない。
