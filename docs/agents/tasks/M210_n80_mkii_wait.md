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

# M210 — PC-8001 系と PC-8801 に PC-8801mkII のウェイトを使う・状態メニュー

Status: **G210 PASSED（保守者、2026-12-27、Windows 版 05daf72a）; merged to `main` with `--no-ff` at [849b0a84](https://github.com/nakatamaho/vaeg/commit/849b0a84b55dab91c4ea658b9f641f9506ae1f9b).**
Branch: `milestone/m210-n80-mkii-wait`（main `bb2ade68` から）; commit prefix `M210:`.

## 依頼（保守者、2026-12-26）

1. PC-8801／mkII で `NEW ON 1` として N-BASIC に入ったときの速さは、記憶では
   実機と合っていた。これを N、N80、N80SR に流用する。PC-8001mkII／mkIISR の
   実機は手元になく整備も必要で、測定は難しい。
2. 状態 > ファイルから読み込み で選んだら、窓を閉じてエミュレータに戻る。
3. クイックセーブした状態の読み込み方が分からない。クイックロードを付ける。
4. （G210 の確認中）PC-8001 用のゲームが、PC-8801 の N モードではわずかに速く、
   PC-8001 では速すぎ、どちらもビープが澄んでいる。やられたときの曲は「ドドド」で
   始まるはずだが、PC-8801／mkII でも「レレレ」に聞こえる。

## 変更

- PC-8001mkII／SR のバスウェイトを、M184 の推定（1 フレームの 27%、停止中 16%）
  から、M209 で PC-8801mkII を測った値に替える: M1 に 1 クロック、文字表示の DMA は
  表示期間だけ 28%、停止中は 0。IN 40h の VRTC も同じ CRTC の時刻から返す。
  `io/n80_crtc.c`（`n80_crtc_r2_timing()`、`n80_crtc_bus_stall()`）と
  `cpu/upd9002_upd70008.cpp`（`CurrentWaitProfile()`）。
- SW1-7 は使わない。GVRAM の待ちは変えない。
- 文字表示の DMA を「表示期間の 28%」から「文字 1 バイトあたり 6 クロック（4MHz）」に
  替える。M209 の実測は 24kHz・25 行だけで、15kHz や 20 行では待ちが足りなかった。
  PC-8801FH の公開測定 4 条件と M209 の実測が、この 1 つの値で合う。
- 素の PC-8001 と無印 PC-8801 にも、PC-8801mkII の待ちを使う（`[INFERRED]`）。
  PC-8001 は独立の CRTC 経路がないので、ポート 50h・51h・64h・68h への書き込みから
  行数と表示の有無を追い、VA のフレームの表示期間に待ちを入れる。
- 状態メニューに「クイックセーブ」と「クイックロード」を並べ、残りの 4 世代と
  「読み込む前の状態に戻す」は「クイックロードの一覧」に置く。
- ファイルから読み込みは、読み込めたら窓を閉じる。失敗したら開いたままにする。

値は `[INFERRED]`。PC-8001 系の実機では測っていない。従来値も、PC-8801 無印の
記憶に合わせた推定だった。値と比較の表は
[S モードのウェイト](../../modernization/pc8801-s-mode-waits.md#pc-8001-family-and-pc-8801-m210)。

## 確認

- 同じ BASIC のループの回数は、PC-8801mkII の N が 1058、PC-8001mkII の N が
  1103 から 1056 になった（1200 フレーム）。N80、N80SR は約 4% 遅くなる。
- selftest `88-bus-share` と ctest `vaeg_upd9002_brkem_upd70008` に項目を追加。
- 仮想の X11 画面で、クイックセーブ、クイックロード、ファイルから読み込み（成功と
  壊れたファイル）を操作し、読み込み後にキー入力がゲストへ届くことを確認。
- メディア／デモの回帰と画面の自動テスト: NOT_RUN（保守者の判断で省略、2026-12-27）。

## Gate

G210: 保守者が MinGW ビルドで、PC-8001mkII／SR の N、N80、N80SR の速さと音、
状態メニューの操作、標準の確認（V3 起動、VA デモ、OS）を行う。

**合格（保守者、2026-12-27、Windows 版 05daf72a、SHA-256
`d075efaa8c41f8497a5b1b02e92e8267ff380b441e9bdf7f9aca9120f35c79f0`）。**
保守者の所見: だいたい記憶どおりになった。15kHz と 24kHz で音の高さが違う。
記憶は 24kHz の画面だが、ゲームの作者の意図には 15kHz のほうが合うと思う。
