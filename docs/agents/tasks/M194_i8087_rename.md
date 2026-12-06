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

Status: **PLANNED; implementation NOT_STARTED; G194 human gate PENDING.**
Branch: `milestone/m194-i8087`（未作成）; commit prefix `M194:`.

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

## Gate

G194: 保守者が MinGW ビルドで、8087 を使うソフト（BASIC など）が以前と
同じに動くこと、以前のビルドの設定が読めること、新しいビルドでステート
ファイルを保存して読み戻せることを確かめる。標準の確認。
