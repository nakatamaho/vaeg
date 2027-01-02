/*
 * Copyright (c) 2026 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "gui/ui_text.h"

#include <iterator>
#include <string_view>
#include <unordered_map>

namespace {

struct Entry {
	const char *japanese;
	const char *english;
};

/* Rules for an entry (checked by vaeg_ui_text and vaeg_ui_text_coverage):
 * - the same printf conversions in the same order;
 * - the same "##"/"###" ID suffix;
 * - leading and trailing spaces kept, as fragments are joined. */
const Entry kEntries[] = {
    // Menu bar
    {"模擬", "Emulate"},
    {"編集", "Edit"},
    {"画面", "Screen"},
    {"音", "Sound"},
    {"状態", "State"},
    {"情報", "Info"},
    {"画面上端でメニュー表示", "Move to the top of the screen for the menu"},

    // Shared
    {"なし", "None"},
    {"自動", "Auto"},
    {"任意", "Custom"},
    {"任意…", "Custom…"},
    {"有効", "Enabled"},
    {"無効", "Disabled"},
    {"通常", "Normal"},
    {"標準", "Standard"},
    {"不明", "Unknown"},
    {"履歴", "History"},
    {"履歴を消す", "Clear history"},
    {"開く…", "Open…"},
    {"外す", "Remove"},
    {"取り出し", "Eject"},
    {"マウス", "Mouse"},
    {"ジョイスティック", "Joystick"},
    {"スクリーンショット", "Screenshot"},
    {"一時停止", "Pause"},
    {"一時停止中", "Paused"},
    {"再開", "Resume"},
    {"変更は次のリセットで反映", "Changes apply at the next reset"},
    {"変更は次のリセットから", "Changes apply from the next reset"},

    // Recording
    {"録画開始", "Record"},
    {"録画停止", "Stop recording"},
    {"保存中...", "Saving..."},
    {"録画開始###toggle", "Record###toggle"},
    {"録画停止###toggle", "Stop recording###toggle"},
    {"保存中...###toggle", "Saving...###toggle"},
    {"録画メニュー（詳細設定・状態）", "Recording menu (settings and status)"},
    {"詳細設定...", "Settings..."},
    {"保存処理中...", "Saving the recording..."},
    {"録画時間 %llums / %llu フレーム", "Recorded %llums / %llu frames"},
    {"このビルドでは録画を利用できません。", "Recording is not available in this build."},
    {"画面変更により録画を自動分割しました: ", "Recording split after a screen change: "},
    {"画面設定が変更されたため録画を停止・保存しました: ",
     "Recording stopped and saved because the screen settings changed: "},
    {"画面設定が変更されたため録画を停止しました（保存可能な区間なし）",
     "Recording stopped because the screen settings changed (nothing to save)"},
    {"録画を保存しました: ", "Recording saved: "},
    {"録画に失敗しました: ", "Recording failed: "},
    {"録画停止に失敗しました: ", "Could not stop recording: "},
    {"MP4変換中: %s", "Converting to MP4: %s"},
    {"変換済み %lld ms / 待機 %u 件", "Converted %lld ms / %u waiting"},
    {"MP4を作成しました: %s", "MP4 created: %s"},
    {"MP4変換は未完了です（元のMKVは保持）: %s",
     "MP4 conversion not completed (the original MKV is kept): %s"},
    {"MP4変換を中止", "Cancel MP4 conversion"},

    // Emulate
    {"リセット", "Reset"},
    {"終了", "Quit"},
    {"実行速度", "Emulation speed"},
    {"最大 (No Wait)", "Maximum (No Wait)"},
    {"実行速度を 100% に戻す", "Reset emulation speed to 100%"},
    {"CPU クロック (%s)###cpu-clock", "CPU clock (%s)###cpu-clock"},
    {"機種の既定", "Model default"},
    {"倍率", "Multiplier"},
    {"速度", "Speed"},
    {"3.9936 MHz × 倍率 × 速度", "3.9936 MHz × multiplier × speed"},

    // Emulate > Boot
    {"起動", "Boot"},
    {"V1 標準", "V1 Standard"},
    {"V2 標準", "V2 Standard"},
    {"V1 ﾊｲｽﾋﾟｰﾄﾞ", "V1 High speed"},
    {"V2 ﾊｲｽﾋﾟｰﾄﾞ", "V2 High speed"},
    {"N モード: feature not available\n"
     "模擬 > 詳細設定 > N モード（N-BASIC）を使う で on/off できます。",
     "N mode: feature not available\n"
     "Turn it on or off with Emulate > Advanced settings > Use N mode (N-BASIC)."},
    {"起動はまだできません", "This model cannot be started yet"},
    {"BASIC の ROM がありません", "The BASIC ROM is missing"},
    {"BASIC を使わないディスクを起動する、互換の起動 ROM です",
     "A compatible boot ROM for disks that do not use BASIC"},
    {"pbios00.lzh の n88.rom と disk.rom を extra/pbios/ に置いてください",
     "Put n88.rom and disk.rom of pbios00.lzh in extra/pbios/"},
    {"公式の BASIC ではない、自由な互換 ROM です", "A free compatible ROM, not the official BASIC"},
    {"n88.rom がありません", "n88.rom is missing"},
    {"ROM がありません", "No ROMs found"},
    {"%s/<機種名>/<役割>.rom", "%s/<model>/<role>.rom"},
    {"  [MAME と不一致]", "  [no MAME match]"},
    {"%s  (%u バイト)", "%s  (%u bytes)"},
    {"版表示: %s", "Version string: %s"},
    {"不足: %s", "Missing: %s"},
    {"使わない: %s (%s)", "Not used: %s (%s)"},
    {"名前が役割に合わない", "name matches no role"},
    {"大きさが違う", "wrong size"},
    {"中身が空", "blank contents"},
    {"読めない", "unreadable"},
    {" (機種不明)", " (unknown model)"},
    {" (不足あり)", " (ROMs missing)"},

    // Emulate > Recent boots
    {"最近の起動", "Recent boots"},
    {", 右 90°", ", right 90°"},
    {" (一部なし)", " (some media missing)"},
    {"以下を除いて起動します:", "Starts without:"},
    {"見つからないファイル:", "Files not found:"},
    {"起動できませんでした。見つからないファイル:\n", "Could not start. Files not found:\n"},
    {"起動できませんでした: ", "Could not start: "},
    {"見つからないメディアを除いて起動:\n", "Started without the missing media:\n"},

    // Emulate > Advanced settings
    {"詳細設定", "Advanced settings"},
    {"メインメモリ容量", "Main memory size"},
    {"現在の実装容量: %u KB", "Currently installed: %u KB"},
    {"V1/V2 拡張バンク RAM", "V1/V2 extended bank RAM"},
    {"バックアップメモリへ自動反映", "Write to backup memory automatically"},
    {"HDD から起動", "Boot from HDD"},
    {"2TD ドライブ数", "Number of 2TD drives"},
    {"1 台（内蔵）", "1 (internal)"},
    {"2 台（内蔵＋外付け）", "2 (internal + external)"},
    {"1 台", "1"},
    {"2 台", "2"},
    {"なし (3)", "None (3)"},
    {"現在の実装台数: %u", "Currently installed: %u"},
    {"BIOS 設定へ強制反映", "Force into the BIOS setup"},
    {"BIOS 設定: 未初期化", "BIOS setup: not initialized"},
    {"BIOS 設定: %s", "BIOS setup: %s"},
    {"VA2/VA3 のみ (ROM の INT B9h)", "VA2/VA3 only (INT B9h in ROM)"},
    {"メモリーウエイト (FH 以降・PC-98DO)", "Memory wait (FH and later, PC-98DO)"},
    {"次のリセットで反映 (FE2 と MC は 4MHz のときだけ速さが変わる)",
     "Applies at the next reset (the FE2 and MC change speed at 4MHz only)"},
    {"この機種の初期設定にはありません", "Not in this model's setup"},
    {"I/O バンクメモリ…", "I/O bank memory…"},
    {"EMS ボード…", "EMS board…"},
    {"PC-8801-17 ビデオアートボード", "PC-8801-17 Video Art Board"},
    {"右上に出力", "Output at the top right"},
    {"N モード（N-BASIC）を使う", "Use N mode (N-BASIC)"},
    {"SGP 速度…", "SGP speed…"},
    {"ホストの待ち時間…", "Host wait time…"},
    {"macOS では利用不可", "Not available on macOS"},

    // Edit
    {"画面の文字をコピー", "Copy screen text"},
    {"貼り付け", "Paste"},
    {"貼り付けの取り消し", "Cancel paste"},

    // FDD and 2TD
    {"FDD1 開く…", "FDD1 open…"},
    {"FDD1 履歴", "FDD1 history"},
    {"FDD1 取り出し", "FDD1 eject"},
    {"FDD2 開く…", "FDD2 open…"},
    {"FDD2 履歴", "FDD2 history"},
    {"FDD2 取り出し", "FDD2 eject"},
    {"FDD%d ディスク", "FDD%d disk"},
    {"FDD%d のアーカイブ: %s", "FDD%d archive: %s"},
    {"FDD%d のファイル: %s", "FDD%d file: %s"},
    {"(名前なし)", "(unnamed)"},
    {"FDD%d: なし", "FDD%d: none"},
    {" [アーカイブ ", " [archive "},
    {"FDD%d: %s (挿入中)", "FDD%d: %s (inserting)"},
    {"%s: なし", "%s: none"},
    {"新しい FDD/2TD イメージ", "New FDD/2TD image"},
    {"未フォーマット", "Unformatted"},
    {"2TD%d ディスク", "2TD%d disk"},
    {"2TD%d 開く…", "2TD%d open…"},
    {"2TD%d 履歴", "2TD%d history"},
    {"2TD%d 取り出し", "2TD%d eject"},
    {"%s: %s (ドライブなし)", "%s: %s (no drive)"},
    {"%s: ドライブなし", "%s: no drive"},
    {"%s: %s (%s 読み取り専用)", "%s: %s (%s read-only)"},
    {" (書込禁止)", " (write-protected)"},

    // HDD
    {" 開く…", " open…"},
    {" 履歴", " history"},
    {" 外す", " remove"},
    {"SCSI (使用中 %d 台)###scsi", "SCSI (%d in use)###scsi"},
    {"新しい SASI イメージ…", "New SASI image…"},
    {"新しい SCSI イメージ…", "New SCSI image…"},

    // Tape
    {"読み込み・録音…", "Load or record…"},
    {"巻き戻し", "Rewind"},
    {"録音を止める", "Stop recording"},
    {"テープ: %s", "Tape: %s"},
    {"%u / %u バイト", "%u / %u bytes"},
    {"テープなし", "No tape"},
    {"録音中: %s (%u バイト)", "Recording: %s (%u bytes)"},
    {"V1/V2 BASIC 用 (vaeg 独自)", "For V1/V2 BASIC (vaeg extension)"},

    // Printer
    {"15×11 インチ連続用紙", "15×11 inch continuous paper"},
    {"A4 縦", "A4 portrait"},
    {"PDF に印刷… (PC-PR201:160dpi)", "Print to PDF… (PC-PR201:160dpi)"},
    {"PDF を閉じる", "Close PDF"},
    {"用紙", "Paper"},
    {"印刷中: %s (%u ページ)", "Printing: %s (%u pages)"},
    {"用紙: %s", "Paper: %s"},
    {"用紙の変更は次の印刷から使います", "The new paper is used from the next print job"},
    {"PDF 出力なし", "No PDF output"},
    {"終了時 PDF を閉じます", "The PDF is closed on exit"},

    // Screen
    {"スクリーンショットを保存", "Save screenshot"},
    {"スクリーンショットを保存（加工前）", "Save screenshot (unprocessed)"},
    {"描画方式", "Renderer"},
    {"標準（SDL）", "Standard (SDL)"},
    {"CRT効果（librashader）", "CRT effect (librashader)"},
    {"加工なし（librashader）", "No effect (librashader)"},
    {"描画状態: %s", "Renderer status: %s"},
    {"CRT設定…", "CRT settings…"},
    {"エフェクト", "Effect"},
    {"加工なし", "No effect"},
    {"線形補間", "Linear interpolation"},
    {"走査線", "Scanlines"},
    {"CRT 簡易", "Simple CRT"},
    {"拡大方法", "Scaling"},
    {"等倍", "Actual size"},
    {"合わせる", "Fit"},
    {"合わせる (8 ドット単位)", "Fit (steps of 8 dots)"},
    {"整数倍", "Integer"},
    {"引き伸ばし", "Stretch"},
    {"ウィンドウサイズ", "Window size"},
    {"2倍", "2x"},
    {"3倍", "3x"},
    {"4倍", "4x"},
    {"縦横比の補正", "Correct aspect ratio"},
    {"右に 90° 回転", "Rotate 90° right"},
    {"全画面表示", "Full screen"},
    {"モニタ: 15 kHz", "Monitor: 15 kHz"},
    {"モニタ: 24 kHz", "Monitor: 24 kHz"},
    {"24 kHz (リセット)", "24 kHz (resets)"},
    {"15 kHz (リセット)", "15 kHz (resets)"},
    {"デジタル RGB (8色)", "Digital RGB (8 colors)"},
    {"15 kHz 走査線: 隙間あり (CRT)", "15 kHz scanlines: gaps (CRT)"},
    {"15 kHz 走査線: 埋める (液晶)", "15 kHz scanlines: filled (LCD)"},
    {"V1/V2 表示", "V1/V2 display"},
    {"VA 標準", "VA standard"},
    {"PC-8801 風", "PC-8801 style"},
    {"フレームスキップ", "Frame skip"},
    {"全フレーム", "Every frame"},
    {"1/2 フレーム", "1/2 of frames"},
    {"1/3 フレーム", "1/3 of frames"},
    {"1/4 フレーム", "1/4 of frames"},
    {"フォント", "Font"},
    {"98font 互換", "98font compatible"},
    {"ROM ディレクトリに %s がありません", "%s is not in the ROM directory"},
    {"ROM ディレクトリに 98font.rom がありません", "98font.rom is not in the ROM directory"},

    // Key
    {"カーソル割り当て", "Cursor key assignment"},
    {"テンキー 8/4/6/2", "Keypad 8/4/6/2"},
    {"ホストの配列", "Host keyboard layout"},
    {"カスタム", "Custom"},
    {"かな入力", "Kana input"},
    {"JIS かな", "JIS kana"},
    {"ローマ字かな", "Romaji kana"},
    {"テンキー代用 (YUI/HJK/NM,.)", "Letter keys as keypad (YUI/HJK/NM,.)"},
    {"Y U I = 7 8 9\nH J K = 4 5 6\nN M , = 1 2 3\n    . = 0\nカーソル割り当てとは独立",
     "Y U I = 7 8 9\nH J K = 4 5 6\nN M , = 1 2 3\n    . = 0\n"
     "Independent of the cursor key assignment"},
    {"F12 の割り当て", "F12 assignment"},
    {"テンキー =", "Keypad ="},
    {"テンキー ,", "Keypad ,"},
    {"PC キー", "PC key"},
    {"最大速度", "Maximum speed"},
    {"クイックセーブ (Shift+F12 で読み込み)", "Quick save (Shift+F12 loads)"},
    {"キーの割り当て…", "Key mapping…"},
    {"F12 / 中ボタン", "F12 / middle button"},
    {"中ボタン", "Middle button"},
    {"マウスを捕捉", "Capture mouse"},
    {"コントローラポート", "Controller port"},
    {"連射ボタン", "Rapid-fire buttons"},

    // Sound
    {"全体の音量", "Master volume"},
    {"ミュート", "Mute"},
    {"個別の音量", "Individual volumes"},
    {"音源 (FM/SSG/ADPCM/リズム)", "Sound chip (FM/SSG/ADPCM/rhythm)"},
    {"テープ", "Tape"},
    {"FM 音源ボード", "FM sound board"},
    {"OPNA (VA2/VA3、VA + サウンドボード II)", "OPNA (VA2/VA3, VA + Sound Board II)"},
    {"FM の方式", "FM engine"},
    {"ymfm の精度", "ymfm accuracy"},
    {"最小 (約 166 kHz、既定)", "Minimum (about 166 kHz, default)"},
    {"中 (約 333 kHz)", "Medium (about 333 kHz)"},
    {"最大 (約 998 kHz、高負荷)", "Maximum (about 998 kHz, high load)"},
    {"サンプリング周波数", "Sampling rate"},
    {"44.1 kHz (推奨)", "44.1 kHz (recommended)"},
    {"バッファ", "Buffer"},
    {"任意… (%u ms)", "Custom… (%u ms)"},
    {"シーク音", "Seek sound"},
    {"テープ音", "Tape sound"},

    // State
    {"保存", "Save"},
    {"読み込み", "Load"},
    {"共通 (メディアなし)", "Common (no media)"},
    {"スロット %d", "Slot %d"},
    {"空き", "Empty"},
    {"クイックセーブ", "Quick save"},
    {"クイックロード", "Quick load"},
    {"クイックロードの一覧", "Quick load list"},
    {"新しい順", "Newest first"},
    {"読み込む前の状態に戻す", "Undo the last quick load"},
    {"一覧…", "Overview…"},
    {"名前を付けて保存…", "Save as…"},
    {"ファイルから読み込み…", "Load from file…"},

    // Info
    {"機種・動作情報", "Machine status bar"},
    {"前面パネル (ランプ)", "Front panel (lamps)"},
    {"FDD を表示", "Show FDD"},
    {"FPS を表示", "Show FPS"},
    {"CPU クロックを表示", "Show CPU clock"},
    {"SGP クロックを表示", "Show SGP clock"},
    {"フレームを表示", "Show frames"},
    {"ビデオ情報を表示", "Show video information"},
    {"FB 情報を表示", "Show FB information"},
    {"テキストを表示", "Show text"},
    {"スプライトを表示", "Show sprites"},
    {"グラフィック 0 を表示", "Show graphics 0"},
    {"グラフィック 1 を表示", "Show graphics 1"},

    // DIP switches: the menu
    {"ディップスイッチ", "DIP switches"},
    {"スイッチ", "Switch"},
    {"ジャンパ", "Jumper"},
    {"位置", "Position"},
    {"出荷時", "Factory"},
    {"出荷時の設定に戻す", "Restore factory settings"},
    {"起動のモード項目で選びます", "Chosen with the mode items of the Boot menu"},
    {"未対応（vaeg ではまだ動きを再現していません）",
     "Not supported (vaeg does not emulate it yet)"},
    {"予約・未使用", "Reserved or unused"},
    {"表示メニューのモニタ設定と同じ（リセット）",
     "Same as the Monitor setting in the Screen menu (resets)"},
    {"起動のモード項目で N を選ぶと ON になります",
     "Turns ON when N is chosen in the mode items of the Boot menu"},

    // DIP switches: sdl2/dipsw.c
    {"未使用", "Unused"},
    {"使わない", "Not used"},
    {"未定義", "Undefined"},
    {"ユーザーは使えない", "Not for users"},
    {"OFF にしておく", "Keep it OFF"},
    {"ON にしておく", "Keep it ON"},
    {"あり", "Yes"},
    {"する", "Yes"},
    {"しない", "No"},
    {"禁止", "Prohibited"},
    {"使える", "Allowed"},
    {"メモリウェイト", "Memory wait"},
    {"1 ウェイト", "1 wait"},
    {"0000H-7FFFH で 1 ウェイト", "1 wait at 0000H-7FFFH"},
    {"ROM 選択", "ROM selection"},
    {"起動時の BASIC (1)", "BASIC at startup (1)"},
    {"起動時の BASIC (2)", "BASIC at startup (2)"},
    {"拡張スロットのバス信号", "Expansion slot bus signals"},
    {"mkII バス 1 互換", "mkII bus 1 compatible"},
    {"mkII バス 2 互換", "mkII bus 2 compatible"},
    {"SR バス 1、2 互換", "SR bus 1 and 2 compatible"},
    {"SR バス 3 互換", "SR bus 3 compatible"},
    {"スピードモード", "Speed mode"},
    {"高速", "High speed"},
    {"パリティチェック", "Parity check"},
    {"パリティ", "Parity"},
    {"偶数", "Even"},
    {"奇数", "Odd"},
    {"データビット長", "Data bits"},
    {"ストップビット長", "Stop bits"},
    {"X パラメータ", "X parameter"},
    {"S パラメータ", "S parameter"},
    {"通信方式", "Communication mode"},
    {"半二重", "Half duplex"},
    {"全二重", "Full duplex"},
    {"BASIC モード", "BASIC mode"},
    {"ターミナルモード", "Terminal mode"},
    {"ターミナル", "Terminal"},
    {"起動時の桁数", "Columns at startup"},
    {"起動時の行数", "Lines at startup"},
    {"DEL コード受信時", "On receiving a DEL code"},
    {"処理する", "Process"},
    {"無視する", "Ignore"},
    {"PC-Techknow8801 による（IN 30h ビット 5）。je1vuj の一覧では未使用",
     "According to PC-Techknow8801 (IN 30h bit 5). Unused in je1vuj's list"},
    {"バーコードリーダー / CMD SING", "Barcode reader / CMD SING"},
    {"バーコードリーダー", "Barcode reader"},
    {"内蔵 FDD", "Internal FDD"},
    {"内蔵 FDD のブート", "Boot from internal FDD"},
    {"内蔵 FDD の使用禁止", "Prohibit internal FDD"},
    {"内蔵 5.25 インチ FDD から BOOT", "Boot from internal 5.25-inch FDD"},
    {"BOOT する", "Boot"},
    {"BOOT しない", "Do not boot"},
    {"ディスプレイ解像度", "Display resolution"},
    {"ディスプレイの種類", "Display type"},
    {"専用高解像度ディスプレイ（24.8kHz）", "Dedicated high-resolution display (24.8kHz)"},
    {"標準ディスプレイ（15.7kHz）", "Standard display (15.7kHz)"},
    {"RS-232C の伝送速度のタイマ", "RS-232C baud rate timer"},
    {"モデムからのタイミング", "Timing from the modem"},
    {"本体の内蔵タイマ", "Built-in timer"},
    {"外部に供給しない", "Not supplied externally"},
    {"外部に供給する", "Supplied externally"},
    {"S（200 ドット、15kHz）", "S (200 dots, 15kHz)"},
    {"H（400 ドット、24kHz）", "H (400 dots, 24kHz)"},
    {"I（内部クロック）", "I (internal clock)"},
    {"E（外部クロック）", "E (external clock)"},
    {"M（テキスト＋グラフィック 1〜3）", "M (text + graphics 1-3)"},
    {"T（テキスト）", "T (text)"},
    {"0（グラフィック 1）", "0 (graphics 1)"},
    {"1（グラフィック 2）", "1 (graphics 2)"},
    {"2（グラフィック 3）", "2 (graphics 3)"},
    {"M（テキスト＋グラフィック）", "M (text + graphics)"},
    {"1（通常）", "1 (normal)"},
    {"2（外部クロック）", "2 (external clock)"},
    {"RS-232C ボーレート", "RS-232C baud rate"},
    {"ボーレートファクタ 16 のとき。64 では 3〜8 が 75〜2400bps",
     "With a baud rate factor of 16. With 64, 3-8 are 75-2400bps"},
    {"RS-232C クロック", "RS-232C clock"},
    {"グラフィックの縦の最大ドット数", "Maximum vertical graphics dots"},
    {"白黒モニタへの出力", "Output to monochrome monitor"},

    // Status bar
    {"%s一時停止", "%sPaused"},
    {" → 約%.1fMHz相当", " → about %.1fMHz"},
    {"%s▶▶ %.1f倍", "%s▶▶ %.1fx"},
    {"%s▶▶ 計測中", "%s▶▶ measuring"},
    {"%s描画 -- FPS", "%sDraws -- FPS"},
    {"%s描画 %u.%u FPS", "%sDraws %u.%u FPS"},
    {"CPU: %.6f MHz (設定)", "CPU: %.6f MHz (setting)"},
    {"実行速度: 一時停止", "Emulation speed: paused"},
    {"実行速度: 計測中", "Emulation speed: measuring"},
    {"実行速度: %.2f倍 (%.0f%%)", "Emulation speed: %.2fx (%.0f%%)"},
    {"実効クロック換算: 約%.2f MHz相当", "Effective clock: about %.2f MHz"},
    {"早送り: %s", "Fast forward: %s"},
    {"キー押下中", "key held"},
    {"設定上の描画間引き: 1/%u", "Configured frame skip: 1/%u"},
    {"設定上の描画間引き: 自動", "Configured frame skip: auto"},

    // Shared by dialogs
    {"閉じる", "Close"},
    {"キャンセル", "Cancel"},
    {"最近のフォルダ", "Recent folders"},
    {"未フォーマット (D88)", "Unformatted (D88)"},
    {"2TD1 (内蔵)", "2TD1 (internal)"},
    {"2TD2 (外付け)", "2TD2 (external)"},
    {"CRT設定###Shader settings", "CRT settings###Shader settings"},

    // Screenshots
    {"スクリーンショットの時刻取得に失敗しました。", "Could not get the time for the screenshot."},
    {"スクリーンショット名を確保できません。", "Could not find a free screenshot name."},
    {"スクリーンショット保存に失敗しました: ", "Could not save the screenshot: "},
    {"スクリーンショット（加工前）を保存しました: ", "Screenshot (unprocessed) saved: "},

    // Recording settings
    {"録画の詳細設定", "Recording settings"},
    {"形式: PCM音声 / MKV", "Format: PCM audio / MKV"},
    {"ゲスト時間基準。処理が追いつかない場合は実行速度が低下します。",
     "Based on guest time. Emulation slows down when the host cannot keep up."},
    {"圧縮方式", "Compression"},
    {"FFV1（可逆圧縮）", "FFV1 (lossless)"},
    {"H.264（ハードウェア・リアルタイム）", "H.264 (hardware, real time)"},
    {"リアルタイムH.264録画は未対応です。保存後のMP4変換は別の機能です。",
     "Real-time H.264 recording is not supported. MP4 conversion after saving is a separate feature."},
    {"圧縮する", "Compress"},
    {"変換方式: %s", "Converter: %s"},
    {"元のMKVを残し、同名のMP4を別途作成します。既存MP4は上書きしません。",
     "Keeps the original MKV and creates an MP4 with the same name. An existing MP4 is not overwritten."},
    {"H.264 / AAC、最大1280×720。変換はバックグラウンドで行います。",
     "H.264 / AAC, up to 1280×720. Conversion runs in the background."},
    {"アプリ終了時は変換を中止します（元のMKVは残ります）。",
     "Quitting cancels the conversion (the original MKV is kept)."},
    {"録画対象", "Source"},
    {"現在の描画方式ではDisplayed videoを利用できません。",
     "Displayed video is not available with the current renderer."},
    {"シェーダー・余白・OSD・GUIを含む実際のクライアント画面を録画します。",
     "Records the window contents as shown, with shaders, borders, OSD and GUI."},
    {"画面設定・サイズ変更・リセット時は保存して停止します。",
     "Changing the screen settings or size, or a reset, saves and stops the recording."},
    {"自動ファイル名", "Automatic file name"},
    {"実行ファイル横の recordings/ に日時付きで保存します。",
     "Saved with date and time in recordings/ next to the executable."},
    {"書き込めない場合はユーザーディレクトリを使用します。",
     "The user directory is used if that is not writable."},
    {"保存先 (.mkv)", "Save to (.mkv)"},
    {"OSDを含める", "Include OSD"},
    {"画面の回転に追従", "Follow screen rotation"},
    {"録画中に回転を変更すると、現在の動画を保存して停止します。",
     "Changing the rotation while recording saves the current video and stops."},
    {"フレーム数の上限（空欄は無制限）", "Frame limit (empty for no limit)"},
    {"圧縮する録画 (.mkv)", "Recording to compress (.mkv)"},
    {"MKVのフルパス", "Full path of the MKV"},
    {"保存済みの録画からMP4を作成", "Create MP4 from a saved recording"},
    {"録画用の時刻を取得できません。", "Could not get the time for the recording."},
    {"重複しない録画ファイル名を確保できません。", "Could not find a free recording file name."},
    {"現在の描画方式では表示後の画面を録画できません。",
     "The displayed screen cannot be recorded with the current renderer."},
    {"フレーム数は正の整数、または空欄を指定してください。",
     "Enter a positive whole number of frames, or leave it empty."},
    {"録画中は設定を変更できません。", "Settings cannot be changed while recording."},
    {"録画開始に失敗しました: ", "Could not start recording: "},
    {"録画中（Displayed video / FFV1 + PCM）", "Recording (Displayed video / FFV1 + PCM)"},
    {"録画中（Native video / FFV1 + PCM）", "Recording (Native video / FFV1 + PCM)"},

    // Compression notification
    {"圧縮を開始できませんでした。元の録画は残っています。",
     "Could not start compression. The original recording is kept."},
    {"圧縮できませんでした。元の録画は残っています。",
     "Compression failed. The original recording is kept."},
    {"圧縮を待機中…", "Waiting to compress…"},
    {"仕上げ中…", "Finishing…"},
    {"圧縮中… %.0f%%", "Compressing… %.0f%%"},
    {"圧縮中… %c", "Compressing… %c"},
    {"待機 %u 件", "%u waiting"},
    {"中止##compression", "Cancel##compression"},
    {"圧縮しました", "Compression finished"},
    {"保存先を開く", "Open folder"},
    {"保存先を開けませんでした。", "Could not open the folder."},
    {"圧縮を中止しました。元の録画は残っています。",
     "Compression cancelled. The original recording is kept."},
    {"詳細##compression", "Details##compression"},
    {"閉じる##compression_error", "Close##compression_error"},

    // N mode and host wait settings
    {"N モード (PC-88VA / VA2)", "N mode (PC-88VA / VA2)"},
    {"N モード（N-BASIC）を有効にします。", "N mode (N-BASIC) will be enabled."},
    {"N モード（N-BASIC）を無効にします。", "N mode (N-BASIC) will be disabled."},
    {"vaeg の拡張です。実機の VA に N-BASIC はありません。",
     "This is a vaeg extension. A real VA has no N-BASIC."},
    {"ROM ディレクトリの n80.rom などが必要です。off のときは",
     "Needs n80.rom or similar in the ROM directory. When off,"},
    {"起動メニューの N を選べず、N-BASIC は表に出ません。",
     "N cannot be chosen in the Boot menu and N-BASIC stays hidden."},
    {"OK でリセットして反映します。", "OK resets the machine and applies the change."},
    {"ホストの待ち時間", "Host wait time"},
    {"1 フレームごとの最小間隔 (ms)", "Minimum interval per frame (ms)"},
    {"0 で無効（ふつうは 0）。大きくするとホストの負荷は下がり、エミュレーションは遅くなります。",
     "0 disables it (normally 0). Larger values lower the host load and slow the emulation."},

    // EMS board
    {"EMS ボード##ems-config", "EMS board##ems-config"},
    {"NEC 互換（08E1H〜08E9H）", "NEC compatible (08E1H-08E9H)"},
    {"EMJ 互換（6nEEH〜7nEFH、メルコ EMJ-4000 など）",
     "EMJ compatible (6nEEH-7nEFH, Melco EMJ-4000 etc.)"},
    {"EMS ボードを使う", "Use the EMS board"},
    {"容量 (MB)", "Capacity (MB)"},
    {"ボード番号 (SW1)", "Board number (SW1)"},
    {"容量: %dMB", "Capacity: %dMB"},
    {"容量は %dMB から %dMB までです。", "The capacity must be from %dMB to %dMB."},
    {"容量: 使わない", "Capacity: not used"},
    {"EMJ 互換では、ボード番号 n が I/O 6nEEH〜7nEFH を決めます。"
     "ページフレームは I/O 153H が拡張スロットを選んでいるときだけ見えます。",
     "In EMJ mode, board number n selects I/O 6nEEH-7nEFH. "
     "The page frame is visible only while I/O 153H selects the expansion slot."},
    {"変更するとリセットし、EMS の内容は消えます。"
     "ゲスト側に、選んだ I/O に合う EMS ドライバが必要です。",
     "A change resets the machine and erases the EMS contents. "
     "The guest needs an EMS driver that matches the chosen I/O."},

    // HOSTDRV
    {"このパスは INI に保存できません。末尾の空白、二重引用符、制御文字のない短い絶対パスを選んでください。",
     "This path cannot be saved in the INI. Choose a short absolute path without trailing spaces, "
     "double quotes or control characters."},
    {"接続できません。対応するローカルのフォルダーを選んでください。",
     "Could not connect. Choose a supported local folder."},
    {"未接続", "Not connected"},
    {"接続済み（読み取り専用）", "Connected (read-only)"},
    {"接続済み（書き込み可）", "Connected (writable)"},
    {"ゲストで導入済み（読み取り専用）", "Installed in the guest (read-only)"},
    {"ゲストで導入済み（書き込み可）", "Installed in the guest (writable)"},
    {"接続解除済み（ゲストに常駐中）", "Disconnected (still resident in the guest)"},
    {"接続には VA のネイティブモードが必要です。", "Connecting needs the VA's native mode."},
    {"画面の収録中は共有先を表示・変更できません。",
     "The shared folder cannot be shown or changed while the screen is being captured."},
    {"フォルダーを選択…##hostdrv", "Choose folder…##hostdrv"},
    {"書き込みを許可##hostdrv", "Allow writes##hostdrv"},
    {"接続##hostdrv", "Connect##hostdrv"},
    {"切り離し##hostdrv", "Disconnect##hostdrv"},
    {"書き込み設定は、切り離してから変更できます。",
     "Disconnect first to change the write setting."},
    {"常駐情報が残っています。再接続するには、模擬 > リセットを実行してください。",
     "The guest still has resident data. To reconnect, use Emulate > Reset."},
    {"最後の拒否理由: %s", "Last refusal: %s"},
    {"接続後、ゲストで HOSTDRV /VAEG（オプションは大文字）を実行してください。"
     "常駐中は HOSTDRV /VAEG /U またはマシンのリセットで切り離します。",
     "After connecting, run HOSTDRV /VAEG in the guest (options in upper case). "
     "While it is resident, disconnect with HOSTDRV /VAEG /U or a machine reset."},
    {"HOSTDRV 書き込みの確認", "Confirm HOSTDRV writes"},
    {"書き込みを許可して接続", "Allow writes and connect"},
    {"取消", "Cancel"},
    {"書込を許可", "Allow writes"},
    {"ゲストは、このフォルダー内のファイルを変更・削除できます。",
     "The guest can change and delete the files in this folder."},
    {"HOSTDRV フォルダーの選択", "Select HOSTDRV folder"},

    // State dialogs and messages
    {"状態の一覧###state-overview", "State overview###state-overview"},
    {"名前を付けて保存###state-save-as", "Save as###state-save-as"},
    {"ファイルから読み込み###state-browser", "Load from file###state-browser"},
    {"同じ名前のときは上書きします", "A file with the same name is overwritten"},
    {"ダブルクリックで読み込み", "Double-click to load"},
    {"HOSTDRV が組み込まれているため、ステートを保存できません。\n"
     "DOS で HOSTDRV /VAEG /U を実行して外してから保存してください。\n",
     "The state cannot be saved while HOSTDRV is installed.\n"
     "Run HOSTDRV /VAEG /U in DOS to remove it, then save again.\n"},
    {"保存しました: ", "Saved: "},
    {"保存できませんでした: ", "Could not save: "},
    {"読み込みました: ", "Loaded: "},
    {"読み込めませんでした: ", "Could not load: "},
    {"クイックセーブしました", "Quick save done"},
    {"クイックセーブできませんでした", "Quick save failed"},
    {"クイックセーブがありません", "There is no quick save"},
    {"読み込みを中止しました [M142_STATE_UNDO_SAVE]", "Loading cancelled [M142_STATE_UNDO_SAVE]"},
    {"クイックセーブ ", "Quick save "},
    {" を読み込みました", " loaded"},
    {"取り消し用の状態を保護できません [M142_STATE_UNDO_HOLD]",
     "Could not protect the undo state [M142_STATE_UNDO_HOLD]"},
    {"取り消し用の保存に失敗しました [M142_STATE_UNDO_SAVE]",
     "Could not save the undo state [M142_STATE_UNDO_SAVE]"},
    {" (両方の状態を保存しています)", " (both states are kept)"},
    {"クイックロードの前に戻しました", "Quick load undone"},

    // Dropped media: sdl2/dropmedia.cpp
    {" more disk image(s) in the archive: choose them from FDD1/FDD2 ディスク.",
     " more disk image(s) in the archive: choose them from FDD1/FDD2 disk."},
    {" drive; set 模擬 > 詳細設定 > 2TD ドライブ数 and reset.",
     " drive; set Emulate > Advanced settings > Number of 2TD drives and reset."},
    {" more 2TD image(s) in the archive: choose them from 2TD1/2TD2 ディスク.",
     " more 2TD image(s) in the archive: choose them from 2TD1/2TD2 disk."},
    {" more: choose them from 2TD1/2TD2 ディスク)", " more: choose them from 2TD1/2TD2 disk)"},
};

int current_language = UI_LANGUAGE_JAPANESE;

const std::unordered_map<std::string_view, const char *> &english_table() {
	static const auto table = [] {
		std::unordered_map<std::string_view, const char *> map;
		map.reserve(std::size(kEntries));
		for (const Entry &entry : kEntries) {
			map.emplace(entry.japanese, entry.english);
		}
		return map;
	}();
	return table;
}

} // namespace

extern "C" void ui_text_set_language(int language) {
	current_language = (language > UI_LANGUAGE_JAPANESE && language < UI_LANGUAGE_COUNT)
	                       ? language
	                       : static_cast<int>(UI_LANGUAGE_JAPANESE);
}

extern "C" int ui_text_language(void) {
	return current_language;
}

extern "C" const char *ui_text(const char *japanese) {
	if (japanese == nullptr || current_language == UI_LANGUAGE_JAPANESE) {
		return japanese;
	}
	const auto &table = english_table();
	const auto found = table.find(japanese);
	return found != table.end() ? found->second : japanese;
}

extern "C" size_t ui_text_entry_count(void) {
	return std::size(kEntries);
}

extern "C" void ui_text_entry(size_t index, const char **japanese, const char **english) {
	*japanese = kEntries[index].japanese;
	*english = kEntries[index].english;
}
