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

# M194 — 8087 の名前を uPD8087 から i8087 に直す

Status: **G194 PASSED（保守者、2026-12-30、Windows 版 c8632514）; merged to `main` with `--no-ff` at [44905693](https://github.com/nakatamaho/vaeg/commit/449056939002c53043c30d224b9d13f438dd5c92).**
Branch: `milestone/m194-i8087-rename`; commit prefix `M194:`.

## 依頼（保守者、2026-12-06）

数値演算プロセッサのコアは `uPD8087` と名付けてあるが、エミュレートして
いるのは Intel 8087 である（`docs/8087/` の実装契約も「Intel 8087」）。
積み残しとして、名前を `i8087` に直す。

## 範囲

- ソース: `cpu/upd8087/` → `cpu/i8087/`、`upd8087.c/.h` → `i8087.c/.h`。
  型・関数・定数の接頭辞 `UPD8087_` / `upd8087_` → `I8087_` / `i8087_`。
  呼び出し側（`cpu/upd9002/upd9002_mn.c`、`machine/pccore.*`、
  `machine/statsave.*`、`sdl2/ini.c`、`sdl2/gui/gui.cpp`、`sdl2/selftest.c`、
  `CMakeLists.txt`、`tools/8087/` など）。
- ステートファイルのセクション名 `UPD8087` も `I8087` に変えてよい
  （保守者、2026-12-06）。そのため、前の版で保存したステートファイルは
  8087 のセクションが読めなくなってよい。セクションの中身の形式は変えない。
- 文書の本文で「uPD8087」と書いている箇所（ROADMAP、タスクファイル、
  `docs/modernization/8087.md` など）は、現在の説明として読まれる所だけ
  直す。過去のマイルストーンの記録は書き換えない。

## 変えないもの（互換）

- 設定ファイルのキー `NDP8087`、`NDP8087Hz`、`NDP8087HostFPU`。
- 動作は変えない。改名だけのマイルストーン。

## 進め方

- AGENTS.md のとおり、`git mv` は改名だけのコミット、参照の書き換えは
  直後の別のコミットにする。
- 確認: Linux のビルド、`--selftest` 全件、CTest、`tools/repo/*.py`、
  新しいビルドでステートファイルを保存して読み戻せること。

## 実施（2026-12-29）

- `git mv` だけのコミットのあと、名前の書き換え、セクション名の変更を
  別々のコミットにした。
- 依頼の後（M142）に、ステートの読み込みは、知らないセクションが 1 つでも
  あるとファイル全体を拒否するようになっていた。改名だけでは、以前の
  ステートが 8087 を使っていないものも含めてすべて読めなくなるため、
  読むときだけ旧名 `UPD8087` を `I8087` とみなす。以前のステートは 8087 の
  状態も含めてそのまま読める。
- 逆に、新しいビルドで保存したステートは、以前のビルドでは読めない。
- 過去の記録（`docs/8087/v7/records/`、M110、M118、M123、台帳、
  `docs/recording-v1/`）の旧名は書き換えていない。

検証（Linux、`linux-ci-gcc`）:

- セクション名を変える前の改名だけの状態で、改名の前と後の
  オブジェクト 748 個を比べた。機械語はすべて同じ、データの違いは
  埋め込みの日付とコミット番号だけ。
- `--selftest` の `test_state_old_8087_section()`: セクション名を旧名に
  したステートが読め、8087 の状態が一致する（`M194_OLD_SECTION_LOAD`）。
  旧名の扱いを外すと `M142_STATE_UNSUPPORTED_SECTION` で失敗する。
- CTest（`ssts` と `zex` のラベルを除く）: 失敗は
  `vaeg_hostdrv_linux_retirement` の時間切れ 1 件（負荷の高いホスト、
  単独の再実行も時間切れ）で、90 秒の制限を外して実行し合格した。
  スキップ 16 件。`vaeg_upd9002_trace_equivalence`（`--selftest` 全件を
  3 回含む）は制限なしで別に実行し合格した。
- `tools/8087/audit_inventory.py` は合格（1597 件）。`tools/8087/gate.py` の
  `verify_runtime_backend()` は、M123 で入ったコメントの「atan(」に反応して
  `P02_HOST_FP_SOURCE` で失敗する。改名前のソースにも同じ文字列があり、
  この作業では直していない。
- `tools/repo` の encoding、eol、case、md_comments の検査は指摘なし。
  `clang_format.py` は、手元の clang-format 21 と一覧の並びの問題で
  実行できていない（BLOCKED。必要な版は 22）。整形は変えた行だけ。

## 統合キャンペーンの扱い

メディア／デモの回帰と、実際の表示・画面自動化の 2 種は、**NOT_RUN
（保守者が不要と決定、2026-12-30）**。PASS ではない。

## Gate

G194: 保守者が MinGW ビルドで、8087 を使うソフト（BASIC など）が以前と
同じに動くこと、以前のビルドの設定が読めること、新しいビルドでステート
ファイルを保存して読み戻せることを確かめる。標準の確認。

**合格（保守者、2026-12-30、Windows 版 c8632514、SHA-256
`dddfbf0d4f3ff913abbb1e348758190933ac664c188468cb9413f3ad129711ef`）。**
