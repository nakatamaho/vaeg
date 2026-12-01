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

# M181 — PC-8801 のポートの音（40h ビット 7）が濁り、低く遅い

Status: **G181 PASSED (2026-12-01, build 47308c4c); merged into main.**
Branch: `milestone/m181-sing`（`milestone/m180-beep` の `e9eda72d` から）;
commit prefix `M181:`. G180 の判定待ちの間に、保守者の指示で始めた。

## 症状（保守者の報告、2026-12-01）

PC-8801mkII の V1S で、ポート 40h ビット 7 を CPU のループで切り替えて
鳴らす旋律が濁って聞こえる。音程はやや低く、
テンポもやや遅い。

## 原因（確認済み）

- 濁り: ポートの音は 0/1 のレベルをそのまま出す。M180 までは、各サンプル
  の中でレベルが 1 だった時間の割合を出していた（`oneshot`）。矩形波の
  ナイキスト周波数より上の倍音が可聴域に折り返し、音程と関係のない成分
  が音に対して約 −29 dB 残っていた（22050 Hz）。ポートへの書き込みの
  時刻そのものは正確だった（半周期の揺れは 2 µs 程度）。
- 濁り（フレーム周期の揺れ）: ビープのエッジの CPU のクロックをサンプルの
  位置に直す係数（1/65536 サンプル単位）が整数に切り捨てられていた
  （22050 Hz、7.9872 MHz で 180.92 が 180）。エッジの位置が 1 フレームの
  間に約 0.5% 前へずれ、次のフレームで戻るため、すべての倍音の横に
  フレーム周期の側波帯が倍音に対して約 −22 dB でできていた。ブザー
  （40h ビット 5）も同じ。
- 低く遅い: M180 のバスの待ち（27%）は、表示やテキストの DMA を止めて
  いても同じとしていた。グラフィックだけで描くプログラムは、CRTC を
  リセットしたまま再開しない（テキストの表示と DMA が止まる）。その
  状態の参照のタイミングでは、CPU で計るループは待ちなしの約 1.19 倍で、
  1.37 倍ではない（表示中は 1.36 倍で、M180 と合う）。止まっている間も
  27% をかけていたため、この状態で鳴らす音は約 1.15 倍低く遅かった。
  コードの置き場所（4000h〜F000h）や 64K RAM モード（ポート 31h ビット
  1）では変わらない。

## 修正

- `portsound_generate`（`sound/beepg.c`）: ポートの音の各エッジを帯域制限
  した段差にした（Blackman 窓の sinc、サンプリング周波数の 0.40 で切る、
  片側 8 サンプル、1/64 サンプルの位置）。折り返しは約 −70 dB。出力は
  8 サンプル（22050 Hz で 0.36 ms）遅れる。`beep_reset` で状態を消す
  （`beep_portsound_reset`）。各エッジは差分ではなく目標のレベル（0 か
  振幅）への段差とし、生成の呼び出しの境でエッジが欠けてもレベルが
  ずれたまま残らない。ブザー（40h ビット 5）の生成は変えない。
- `beep_clocks_to_position`（`sound/beepc.c`）: クロックからサンプルの位置
  への変換を、切り捨てのない 64 ビットの比にした（ポートの音とブザーの
  両方）。
- `n80_crtc_bus_stall`: 待ちの割合を、CRTC がテキストを DMA で表示して
  いる間（`upd3301_display_active`）は 27%（`N80_CRTC_BUS_SHARE`）、止めて
  いる間は 16%（`N80_CRTC_BUS_SHARE_STOPPED`、待ちなしの約 1.19 倍）にした。
  GVRAM の待ちは変えない。

## 確認

- 自己起動の試験ディスク（同じ形の遅延ループで音を鳴らし、VRTC 64 回の
  間のループ数も数える）で、参照のタイミングと音程の差は、表示中
  −0.5%、CRTC のリセット後 −0.05%。
- selftest `88-bus-share`（表示中 27%、DMA を止めて 16%、CRTC を止めて
  16%、VA は 0。負の確認 `M181_BUS_DMA_STOPPED_SHARE`、
  `M181_BUS_DISPLAY_STOPPED_SHARE`）、`88-portsound`（周期 46.5 サンプルの
  矩形で折り返しが −60 dB 未満、平均が振幅の半分。負の確認
  `M181_PORTSOUND_ALIASING`、`M181_PORTSOUND_LEVEL`、
  `M181_PORTSOUND_OFFSET`）、`beep-clock-position`（1 回の呼び出しと
  1 フレームの位置。負の確認 `M181_BEEP_CLOCK_POSITION`、
  `M181_BEEP_CLOCK_POSITION_FRAME`）。

## 残り

- 16% と 27% は実機では測っていない。実機の計測は Issue #91。
- ブザー（40h ビット 5、2.4 kHz との論理積）の折り返しは扱っていない。

## Gate

G181: 保守者が MinGW ビルドで、PC-8801mkII（V1S）のポートの音の旋律が
濁らず、音程と速さが基準と同じに聞こえることを確かめる。G180 で確かめた
音と速さ（表示を止める場合を含む）が許容の範囲にあること、標準の確認。

### G181 記録

- 2026-12-01: 保守者が **G181 合格** と判定。対象は
  `47308c4cb821ef937202435fde652555e1758bd2` の静的 MinGW ビルド
  （`vaeg.exe` SHA-256
  `1c71887404b8bbe154b1b9643e136422db37d65e5ff1d0b5391f3300c9538ad1`、
  Linux の MinGW クロス、トラック `m181`）。
- 統合検査（2026-12-01、保守者の判断）: メディア／デモの回帰
  **NOT_RUN（保守者が省略）**、画面の自動テスト **NOT_RUN（保守者が省略）**。
- 合格後、マージ前に保守者の指示で、ビルドに宣言する元のマイルストーンを
  `M180-dev` から `M181-dev` に直した（`cmake/release_identity.cmake`、表示用の
  情報だけ）。
