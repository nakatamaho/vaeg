/*
 * maketextva.c: PC-88VA Text
 */
/*
ToDo:
	TEXTVA_ATR_UL	= 0x20,		// アンダーライン
	TEXTVA_ATR_DWID	= 0x40,		// ダブルウィドス
	TEXTVA_ATR_DWIDC= 0x80,		// ダブルウィドスコントロール

    アトリビュートモード2,3,4,5
*/

#include "compiler.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "iocore.h"
#include "scrnmng.h"
#include "scrndraw.h"
#include "scrndrawva.h"
//#include	"dispsync.h"

#include "cgromva.h"
#include "memoryva.h"
#include "tsp.h"
#include "videova.h"
#include "sysportva.h"
#include "maketextva.h"
#include "pcg88.h"
#include "io/n80_crtc.h"
#include "pc88_text.h"

//#define	USETABLE					// 返って遅くなってしまうようだ。
//#define	USETABLE2					// 効果がなさそうだ。
#define SLEEP_HACK

enum {
	TEXTVA_LINEHEIGHTMAX = 20,
	TEXTVA_CHARWIDTH = 8,
	TEXTVA_SURFACE_WIDTH = 1024, // テキストの座標系の幅(ドット)は、1024である。

	TEXTVA_FRAMES = 4, // 分割画面の最大数

	TEXTVA_ATR_ST = 0x01,    // シークレット
	TEXTVA_ATR_BL = 0x02,    // ブリンク
	TEXTVA_ATR_RV = 0x04,    // リバース
	TEXTVA_ATR_HL = 0x08,    // ホリゾンタルライン(mode 1)
	TEXTVA_ATR_HL2 = 0x10,   // ホリゾンタルライン(mode 2,3)
	TEXTVA_ATR_UL = 0x20,    // アンダーライン
	TEXTVA_ATR_DWID = 0x40,  // ダブルウィドス
	TEXTVA_ATR_DWIDC = 0x80, // ダブルウィドスコントロール
};

typedef struct {
	UINT8 bg;
	UINT8 fg;
	UINT8 attr;
} _CHARATTR, *CHARATTR;

typedef void (*SYNATTRFN)(BYTE, CHARATTR); // アトリビュート合成ルーチン

typedef struct {        // テキスト分割画面制御テーブル(のコピー)
	UINT16 vw;          // フレームバッファ横幅(バイト)
	UINT8 mode;         // 表示モード
	UINT8 fg;           // フォアグラウンドカラー
	UINT8 bg;           // バックグラウンドカラー
	UINT8 rasteroffset; // ラスタアドレスオフセット
	UINT32 rsa;         // 分割画面スタートアドレス(TVRAM先頭を0としたバイトアドレス)
	UINT16 rh;          // 分割画面の高さ(ラスタ) (16以上の偶数)
	UINT16 rw;          // 分割画面の横幅(ドット)(32の倍数、設定値/8+2文字が表示される)
	UINT16 rwchar;      // 分割画面の横幅(文字) = rw / 8 + 2
	UINT16 rxp;         // 分割画面水平開始位置(ドット)
} _TEXTVAFRAME, *TEXTVAFRAME;

typedef struct {
	UINT screeny; // 現在処理中のラスタ(画面共通の座標系で)
	UINT y;       // 現在処理中のラスタ(テキストの座標系で)
	UINT raster;
	UINT texty;
	UINT lineheight; // 1行のラスタ数
	                 /*
	UINT16	rsa;		// 分割画面スタートアドレス
	UINT16	vw;			// フレームバッファの横幅(バイト)
	UINT16	rw;			// 分割画面の横幅(ドット) 32の倍数 この値/8+2 文字表示される
	UINT16	rwchar;		// 分割画面の横幅(文字) = rw / 8 + 2 
*/
	BOOL linebitmap_ready;
#if defined(SLEEP_HACK)
	BOOL allzero; // 全て空白かつアンダーラインなしかつブリンクなしかつBG=0
	BOOL sleep;   // 前回allzeroなので表示休止
#endif

	UINT frameno;      // 現在参照している分割画面の番号
	UINT framelimit;   // 次の分割画面の開始位置(ラスタ)
	SYNATTRFN synattr; // アトリビュート合成ルーチン
	TEXTVAFRAME frame; // 現在参照している分割画面へのポインタ
	_TEXTVAFRAME _frame[TEXTVA_FRAMES];
	UINT8 emu_color;     // uPD3301 emulation: colour carried to the next row
	UINT8 emu_deco;      // uPD3301 emulation: decoration carried to the next row
	UINT8 glyphs_hidden; // M134: VA text off in V1/V2 mode: cells keep their background
	UINT8 m3_fg;         // attribute mode 3: colour and shape records in force (M117)
	UINT8 m3_bg;
	UINT8 m3_shape;
} _TEXTVAWORK;

static _TEXTVAWORK work;

static BYTE linebitmap[TEXTVA_SURFACE_WIDTH * TEXTVA_LINEHEIGHTMAX];
// テキスト1行分のbitmap

BYTE textraster[SURFACE_WIDTH]; // 1ラスタ分のピクセルデータ
                                // 各ピクセルはパレット番号(0～15)

// Per-pixel colour of the character cell (after reverse, before secret and
// blink) for the current text row and raster; multiplane 1 bit/pixel
// graphics are drawn in this colour.
static BYTE linecolor[TEXTVA_SURFACE_WIDTH];
static BYTE linebasecolor[TEXTVA_SURFACE_WIDTH];
BYTE textcolorraster[SURFACE_WIDTH];
BYTE textbasecolorraster[SURFACE_WIDTH];

/*
 * uPD72022 SYNC byte 1 bit 3 (RV): reverse the foreground and background of
 * the whole text screen, on top of each character's own reverse attribute.
 * The VA ROMs set it in V1/V2 mode when compatible code starts the uPD3301
 * display with its reverse bit (START DISPLAY, 21h).
 *
 * It applies whatever the graphics mode and on every machine: the
 * PC-8801mkIISR demonstration's CARIGRAPH is black lines on white on the
 * PC-88VA, the PC-88VA2 and a PC-8801mkIISR (M139; M129 had kept the PC-8801
 * models out of it with monochrome graphics, after a recording that showed
 * the scene white on black).
 */
static BOOL textva_global_reverse(void) {
	return (tsp.syncparam[1] & 0x08) ? TRUE : FALSE;
}

#if defined(USETABLE)
static DWORD font2bitmap[16][16][16]; // [fg][bg][4bit分のビットマップ]
#endif

#if defined(USETABLE2)
static DWORD font2bitmap[16];
#endif

void maketextva_initialize(void) {
#if defined(USETABLE)
	UINT8 fg;
	UINT8 bg;
	UINT8 dat;
	UINT8 fontdata;
	int i;

	for (fg = 0; fg < 16; fg++) {
		for (bg = 0; bg < 16; bg++) {
			for (dat = 0; dat < 0x10; dat++) {
				fontdata = dat;
				for (i = 0; i < 4; i++) {
					((BYTE *)&font2bitmap[fg][bg][dat])[i] = (fontdata & 0x08) ? fg : bg;
					fontdata <<= 1;
				}
			}
		}
	}
#endif

#if defined(USETABLE2)
	UINT8 dat;
	UINT8 fontdata;
	int i;

	for (dat = 0; dat < 0x10; dat++) {
		fontdata = dat;
		for (i = 0; i < 4; i++) {
			((BYTE *)&font2bitmap[dat])[i] = (fontdata & 0x08) ? 0xff : 0;
			fontdata <<= 1;
		}
	}

#endif
}

// attribute mode 0
static void synattr0(BYTE attr, CHARATTR charattr) {
	charattr->bg = attr >> 4;
	charattr->fg = attr & 0x0f;
	charattr->attr = 0;
}

// attribute mode 1
static void synattr1(BYTE attr, CHARATTR charattr) {
	charattr->bg = work.frame->bg;
	charattr->fg = attr >> 4;
	charattr->attr = attr & 0x0f;
}

/*
 * attribute mode 2 (M117): both colours from the split screen; bit 7 DWIDC,
 * 6 DWID, 5 underline, 4 horizontal line, 2 reverse, 1 blink, 0 secret
 * (Technical Manual). On a PC-88VA2 attribute 70h shows each character's
 * left half at double width with lines, F0h its right half.
 */
static void synattr2(BYTE attr, CHARATTR charattr) {
	charattr->bg = work.frame->bg;
	charattr->fg = work.frame->fg;
	charattr->attr = attr & (BYTE)~0x08;
}

/*
 * attribute mode 3 (M117): a stream of colour records (bit 3 set: bits 7-4
 * foreground, 2-0 background) and shape records (mode 2 bits). The state
 * starts black on black with no shape for each split screen and frame, so
 * shape records alone show nothing, as on a PC-88VA2.
 */
static void synattr3(BYTE attr, CHARATTR charattr) {
	if (attr & 0x08) {
		work.m3_fg = attr >> 4;
		work.m3_bg = attr & 0x07;
	} else {
		work.m3_shape = attr;
	}
	charattr->bg = work.m3_bg;
	charattr->fg = work.m3_fg;
	charattr->attr = work.m3_shape;
}

/*
 * attribute modes 4 and 5 (M117): bit 7 blink, bits 6-4 background, bits
 * 3-0 foreground (Technical Manual); mode 5 also draws the horizontal line
 * when (foreground & 7) == 1. Undocumented modes 6 and 7, measured with
 * attribute F0h on a PC-88VA2: a grey block without blinking, read as mode
 * 0 (bits 7-4 background, 3-0 foreground).
 */
static void synattr4(BYTE attr, CHARATTR charattr) {
	charattr->bg = (attr >> 4) & 0x07;
	charattr->fg = attr & 0x0f;
	charattr->attr = (attr & 0x80) ? TEXTVA_ATR_BL : 0;
}

static void synattr5(BYTE attr, CHARATTR charattr) {
	synattr4(attr, charattr);
	if ((charattr->fg & 0x07) == 1) {
		charattr->attr |= TEXTVA_ATR_HL;
	}
}

/* Attribute decoding per screen-table MODE (bits 2-0). */
static SYNATTRFN const synattrtbl[] = {synattr0, synattr1, synattr2, synattr3,
                                       synattr4, synattr5, synattr0, synattr0};

static void makeline(BYTE *v, UINT16 rwchar) {
	int x;
	UINT r;
	int i;
	BYTE *b;
	WORD hccode;
	BYTE *font;
	BYTE fontdata;
	BYTE attr;
	int fontw;
	UINT fonth;
	_CHARATTR charattr;
	UINT8 bg; //バックグラウンドカラー
	UINT8 fg; //フォアグラウンドカラー
	UINT8 ul; //アンダーラインのカラー
#if defined(USETABLE2)
	DWORD bg4;
	DWORD fg4;
	DWORD bitmap4;
#endif

	/*
	if (rwchar > SURFACE_WIDTH / TEXTVA_CHARWIDTH) {
		rwchar = SURFACE_WIDTH / TEXTVA_CHARWIDTH;
	}
*/
	if (rwchar > TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH) {
		rwchar = TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH;
	}

	ZeroMemory(linebitmap, sizeof(linebitmap));
	ZeroMemory(linecolor, sizeof(linecolor));
	ZeroMemory(linebasecolor, sizeof(linebasecolor));
	b = linebitmap;

	for (x = 0; x < rwchar; x++) {
		hccode = LOADINTELWORD(v);
		attr = *(v + tsp.attroffset);
		v += 2;
		work.synattr(attr, &charattr);

		if (((charattr.attr & TEXTVA_ATR_RV) ? TRUE : FALSE) != textva_global_reverse()) {
			bg = charattr.fg;
			fg = charattr.bg;
		} else {
			bg = charattr.bg;
			fg = charattr.fg;
		}
		ul = fg;
		FillMemory(linecolor + x * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH, fg);
		FillMemory(linebasecolor + x * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH, charattr.fg);
		if (charattr.attr & TEXTVA_ATR_ST) {
			fg = bg;
			// アンダーラインは表示される(シークレットにならない)
		} else if ((charattr.attr & TEXTVA_ATR_BL) && ((tsp.blinkcnt2 & 0x18) == 0x08)) {
			fg = bg;
			// アンダーラインはブリンクしない
		}

#if defined(USETABLE2)
		fg4 = fg | ((DWORD)fg << 8) | ((DWORD)fg << 16) | ((DWORD)fg << 24);
		bg4 = bg | ((DWORD)bg << 8) | ((DWORD)bg << 16) | ((DWORD)bg << 24);
#endif

		if ((hccode == 0 || hccode == 0x20) && bg == 0 &&
		    ((charattr.attr & (TEXTVA_ATR_HL | TEXTVA_ATR_HL2 | TEXTVA_ATR_UL)) == 0)) {
			// 空白、背景色0、アンダーラインなし
			b += TEXTVA_CHARWIDTH;
		} else {
#if defined(SLEEP_HACK)
			work.allzero = FALSE;
#endif

			font = cgromva_font(hccode);
			fontw = cgromva_width(hccode);
			fonth = (videova.txtmode & 0x04) ? 8 : 16;

			for (r = 0; r < work.lineheight; r++) {
				fontdata = *font;
				font += fontw;
				if (charattr.attr & TEXTVA_ATR_DWID) {
					/* M117: one half of the glyph at double width, the
					 * left half unless DWIDC */
					BYTE half =
					    (charattr.attr & TEXTVA_ATR_DWIDC) ? (BYTE)(fontdata << 4) : fontdata;
					fontdata = 0;
					for (i = 0; i < 4; i++) {
						fontdata = (BYTE)((fontdata << 2) | ((half & 0x80) ? 3 : 0));
						half <<= 1;
					}
				}
				if (((charattr.attr & (TEXTVA_ATR_HL | TEXTVA_ATR_HL2)) && r == tsp.hlinepos) ||
				    ((charattr.attr & TEXTVA_ATR_UL) && (r == work.lineheight - 1U))) {
					for (i = 0; i < 8; i++) {
						b[i] = ul;
					}
				} else if (r < fonth) {
#if defined(USETABLE)
					((DWORD *)b)[0] = font2bitmap[fg][bg][fontdata >> 4];
					((DWORD *)b)[1] = font2bitmap[fg][bg][fontdata & 0x0f];
#else
#if defined(USETABLE2)
					bitmap4 = font2bitmap[fontdata >> 4];
					*((DWORD *)b) = bitmap4 & fg4 | ~bitmap4 & bg4;
					bitmap4 = font2bitmap[fontdata & 0x0f];
					*((DWORD *)(b + 4)) = bitmap4 & fg4 | ~bitmap4 & bg4;
#else
					for (i = 0; i < 8; i++) {
						b[i] = (fontdata & 0x80) ? fg : bg;
						fontdata <<= 1;
					}
#endif
#endif
				} else {
					for (i = 0; i < 8; i++) {
						b[i] = bg;
					}
				}
				b += TEXTVA_SURFACE_WIDTH;
			}
			b -= TEXTVA_SURFACE_WIDTH * work.lineheight - TEXTVA_CHARWIDTH;
		}
	}
}

/*
 * uPD3301 emulation (TSP EMUL 8Ch, V1/V2 mode). The split screen is read in
 * byte mode; each row holds `emul_chars` character bytes followed by
 * `emul_attrs` (column, attribute) pairs. `v` is the fetched row, which
 * starts two bytes before the logical row: the VA2 ROM programs the start
 * address two bytes early and hides them with rxp, matching the TSP's
 * rw/8 + 2 fetch. Attribute bytes follow the PC-8801 text format: bit 3 set
 * is colour (bits 7-5 G, R, B; bit 4 semigraphics), bit 3 clear is
 * decoration (bit 0 secret, 1 blink, 2 reverse, 4 upper line, 5 under
 * line). The eight colours become colour codes 8-15 (BNN manual 8.2.1).
 * Semigraphics carries with the colour, as in X88000; the BNN manual does
 * not list it among the 3301 functions the TSP leaves out (8.2.1).
 *
 * The VA ROM gives the split screen attribute mode 3 for the CRTC's colour
 * attribute mode and mode 2 for the others (13h, 93h), and the TSP reads the
 * bytes accordingly (M199, ATTRPRB2 on the PC-88VA and PC-88VA2).
 *
 * Pair walk (M199, same measurement): the pairs are taken in memory order,
 * each when the display reaches exactly its column. A column already passed
 * or never reached stops the walk for the rest of the row, and the cells
 * before the first column keep the previous row's state. N-88 BASIC's lists,
 * which end with 80h, need the X88000 1.5.3 (public domain,
 * X88ScreenDrawer.cpp) reading instead: when the first column is not zero,
 * each attribute takes effect from the previous pair's column and the first
 * from column 0. What makes the TSP choose is not known; vaeg goes by the
 * last pair's bit 7.
 *
 * Colour, secret, blink and reverse carry to the next row and frame; upper
 * and under lines start each row clear.
 */
enum {
	EMU3301_SECRET = 0x01,
	EMU3301_BLINK = 0x02,
	EMU3301_REVERSE = 0x04,
	EMU3301_UPPER = 0x10,
	EMU3301_UNDER = 0x20,
	EMU3301_RIGHT = 0x40,        /* the cell's right half at double width (TSP DWID, DWIDC) */
	EMU3301_RASTER_COLOR = 0x80, /* the colour is the glyph row number modulo 8 */
	EMU3301_DECO = 0x37,
	EMU3301_CARRY = EMU3301_SECRET | EMU3301_BLINK | EMU3301_REVERSE,
	EMU3301_GRAPHIC = 0x08, /* in color[]: semigraphics, beside colour bits 2-0 */
	EMU3301_BGSHIFT = 4,    /* in color[]: background colour, bits 6-4 */
	EMU3301_MAXCHARS = 128,
	EMU3301_MAXPAIRS = 32
};

/* The independent uPD3301 route: geometry, attributes and cursor come from
 * the device and its text-DMA view, not from the TSP EMUL state. The
 * attribute state continues from the end of the previous frame, kept in the
 * device (M203, M199). */
static UINT8 independent_carry;
static PC88_TEXT_ROW independent_row;
static UINT8 independent_color[80];
static UINT8 independent_deco[80];
static BYTE independent_code[80];

static void makeline_3301_raster(const BYTE *row, UINT chars, const UINT8 *color, const UINT8 *deco,
                                 UINT16 rwchar, BOOL independent);
static const BYTE *maketextva_3301_row(UINT32 local);

static BOOL independent_text_active(void) {
	return n80_crtc_active() && upd3301_display_active(&n80_crtc) != 0;
}

/* The original PC-8001 (model 0) stays on the VA firmware route. At the
 * 24 kHz CRT (an emulation-only presentation: the real machine has a
 * 15 kHz output only) its 10-raster rows show the 8x8 ANK font one-to-one
 * and every raster is presented twice, the doubled 16-of-20 look of the
 * screen mode table (docs/modernization/screen-mode-table.md). The
 * firmware leaves the 8x16 ANK mode selected at 24 kHz, so the glyph
 * source is overridden here. */
static BOOL pc8001_va_route_24k(void) {
	return memoryva_88_mode && memoryva_pc8001 && !n80_crtc_active() && tsp.emul &&
	       (videova_hsyncmode() == VIDEOVA_24_8KHZ);
}

/* The attribute state after every displayed row, decoded from start. */
static UINT8 independent_frame_carry(UINT8 start, BOOL mono) {
	const unsigned rows = upd3301_rows(&n80_crtc);
	PC88_TEXT_ROW row;
	unsigned y;

	for (y = 0; y < rows; y++) {
		if (pc88_text_decode_row_mono(&n80_crtc, &n80_crtc_dma, n80_crtc_memory(), y, start, mono,
		                              &row) != PC88_TEXT_OK) {
			return start;
		}
		start = row.carry;
	}
	return start;
}

static void makeline_independent(void) {
	const unsigned rows = upd3301_rows(&n80_crtc);
	unsigned chars;
	unsigned i;
	int status;

	if (work.texty >= rows) {
		ZeroMemory(linebitmap, sizeof(linebitmap));
		ZeroMemory(linecolor, sizeof(linecolor));
		ZeroMemory(linebasecolor, sizeof(linebasecolor));
		return;
	}
	status = pc88_text_decode_row_mono(&n80_crtc, &n80_crtc_dma, n80_crtc_memory(), work.texty,
	                                   independent_carry, (videova.txtmode8 & 0x02) != 0,
	                                   &independent_row);
	if (status != PC88_TEXT_OK) {
		ZeroMemory(linebitmap, sizeof(linebitmap));
		ZeroMemory(linecolor, sizeof(linecolor));
		ZeroMemory(linebasecolor, sizeof(linebasecolor));
		return;
	}
	independent_carry = independent_row.carry;
	chars = independent_row.count;
	if (!n80_crtc.width80) {
		/* 40-column cells double over their odd neighbours, as the VA byte
		 * mode does: the cells occupy the even linebitmap columns and the
		 * widening merges each pair. */
		for (i = 0; i < chars; i++) {
			const unsigned flags = independent_row.cells[i].flags;
			independent_code[2 * i] = independent_row.cells[i].character;
			independent_code[2 * i + 1] = 0;
			independent_color[2 * i] = independent_color[2 * i + 1] =
			    (UINT8)((independent_row.cells[i].color & 7) |
			            ((flags & PC88_TEXT_GRAPHIC) ? EMU3301_GRAPHIC : 0));
			independent_deco[2 * i] = independent_deco[2 * i + 1] =
			    (UINT8)(((flags & PC88_TEXT_REVERSE) ? EMU3301_REVERSE : 0) |
			            ((flags & PC88_TEXT_OVERLINE) ? EMU3301_UPPER : 0) |
			            ((flags & PC88_TEXT_UNDERLINE) ? EMU3301_UNDER : 0) |
			            ((flags & PC88_TEXT_RASTER_COLOR) ? EMU3301_RASTER_COLOR : 0));
		}
		chars *= 2;
	} else {
		for (i = 0; i < chars; i++) {
			const unsigned flags = independent_row.cells[i].flags;
			independent_code[i] = independent_row.cells[i].character;
			independent_color[i] = (UINT8)((independent_row.cells[i].color & 7) |
			                               ((flags & PC88_TEXT_GRAPHIC) ? EMU3301_GRAPHIC : 0));
			independent_deco[i] =
			    (UINT8)(((flags & PC88_TEXT_REVERSE) ? EMU3301_REVERSE : 0) |
			            ((flags & PC88_TEXT_OVERLINE) ? EMU3301_UPPER : 0) |
			            ((flags & PC88_TEXT_UNDERLINE) ? EMU3301_UNDER : 0) |
			            ((flags & PC88_TEXT_RASTER_COLOR) ? EMU3301_RASTER_COLOR : 0));
		}
	}
	/* The VA byte-mode route shows two hidden lead cells; keep the same
	 * surface placement for the independent route. */
	makeline_3301_raster(independent_code, chars, independent_color, independent_deco,
	                     (UINT16)(chars + 2), TRUE);
}

/* The state after one attribute byte. `mode` is the split screen's attribute
 * mode; port 30h bit 1 selects the layout the bytes are read with. */
static void apply_3301_attribute(UINT8 attr, UINT mode, UINT8 *color, UINT8 *deco) {
	const BOOL mono = (videova.txtmode8 & 0x02) != 0;

	if (mode == 2) {
		/* M199: monochrome, mode 2's decorations. With port 30h bit 1 clear
		 * a byte with bit 3 set is still taken apart as a colour one, and
		 * the colour bits land on decorations: green (bit 7) the right half
		 * at double width, red (bit 6) the under line, blue (bit 5) the
		 * upper line; bit 4 is semigraphics. */
		*color = 7;
		if (!mono && (attr & 0x08)) {
			*color |= (attr & 0x10) ? EMU3301_GRAPHIC : 0;
			*deco =
			    (UINT8)(((attr & 0x80) ? EMU3301_RIGHT : 0) | ((attr & 0x40) ? EMU3301_UNDER : 0) |
			            ((attr & 0x20) ? EMU3301_UPPER : 0));
		} else {
			*color |= (mono && (attr & 0x80)) ? EMU3301_GRAPHIC : 0;
			*deco = (UINT8)(attr & EMU3301_DECO);
		}
	} else if (mono) {
		/* M203, issue #95: with port 30h bit 1 set bit 7 is semigraphics in
		 * every attribute. Bit 3 set: a colour, red from bit 5 and blue from
		 * bit 4, no green (E8h is red, F8h and B8h magenta, 98h blue, 88h,
		 * 48h and C8h black); M199: bits 2-0 are the background, as in
		 * attribute mode 3 (0Ch is black on green; bits 1 and 0 follow the
		 * Technical Manual and are not measured). Bit 3 clear: bits 5-0 the
		 * decorations, the colours stay. */
		if (attr & 0x08) {
			*color =
			    (UINT8)(((attr & 0x20) ? 2 : 0) | ((attr & 0x10) ? 1 : 0) |
			            ((attr & 0x80) ? EMU3301_GRAPHIC : 0) | ((attr & 0x07) << EMU3301_BGSHIFT));
		} else {
			*color = (UINT8)((*color & ~EMU3301_GRAPHIC) | ((attr & 0x80) ? EMU3301_GRAPHIC : 0));
			*deco = (UINT8)(attr & EMU3301_DECO);
		}
	} else if (attr & 0x08) {
		*color = (UINT8)((attr >> 5) | ((attr & 0x10) ? EMU3301_GRAPHIC : 0));
	} else {
		*deco = (UINT8)(attr & EMU3301_DECO);
	}
}

/* Colour and decoration of every cell of a row; `curcolor` and `curdeco` are
 * the state carried between rows. */
static void decode_3301(const BYTE *row, UINT mode, UINT chars, UINT8 *color, UINT8 *deco,
                        UINT8 *curcolor, UINT8 *curdeco) {
	const BYTE *pairs = row + tsp.emul_chars;
	const UINT npairs = (tsp.emul_attrs > EMU3301_MAXPAIRS) ? EMU3301_MAXPAIRS : tsp.emul_attrs;
	const BOOL shifted = (npairs > 0) && (pairs[0] != 0) && (pairs[(npairs - 1) * 2] & 0x80);
	UINT next = 0;
	UINT col;

	*curdeco &= EMU3301_CARRY;
	for (col = 0; col < chars; col++) {
		if (next < npairs) {
			const BOOL due = shifted ? ((next == 0) || (col >= pairs[(next - 1) * 2]))
			                         : (col == pairs[next * 2]);
			if (due) {
				apply_3301_attribute(pairs[next * 2 + 1], mode, curcolor, curdeco);
				next++;
			}
		}
		color[col] = *curcolor;
		deco[col] = *curdeco;
	}
}

static UINT emul_3301_chars(void) {
	return (tsp.emul_chars > EMU3301_MAXCHARS) ? EMU3301_MAXCHARS : tsp.emul_chars;
}

static void makeline_3301(const BYTE *v, UINT16 rwchar) {
	UINT8 color[EMU3301_MAXCHARS];
	UINT8 deco[EMU3301_MAXCHARS];
	const UINT chars = emul_3301_chars();

	decode_3301(v + 2, work.frame->mode & 0x07, chars, color, deco, &work.emu_color,
	            &work.emu_deco);
	makeline_3301_raster(v + 2, chars, color, deco, rwchar, FALSE);
}

/* M199: byte mode without EMUL. For a CRTC mode without attributes the VA
 * ROM leaves the emulation stopped (EXIT) with rows of characters only, 80
 * bytes apart (nontransparent B3h, ATTRPRB2 on the PC-88VA and PC-88VA2).
 * The characters show in the frame's colour. */
static const BYTE *plain_3301_row(UINT32 local) {
	if (!memoryva_88_mode || n80_crtc_active() || tsp.emul || (work.frameno != 0)) {
		return NULL;
	}
	return maketextva_3301_row(local);
}

static void makeline_3301_plain(const BYTE *v, UINT16 rwchar) {
	UINT8 color[EMU3301_MAXCHARS];
	UINT8 deco[EMU3301_MAXCHARS];

	FillMemory(color, sizeof(color), 7);
	ZeroMemory(deco, sizeof(deco));
	makeline_3301_raster(v + 2, (rwchar > 82) ? 80 : ((rwchar > 2) ? rwchar - 2U : 0), color, deco,
	                     rwchar, FALSE);
}

/* M199: the state at the end of the previous frame, as for the independent
 * route: a frame is not composed for every guest frame, so this frame's rows
 * stand for the previous one's. */
static void begin_3301(void) {
	const TEXTVAFRAME f = &work._frame[tsp.emul_frame];
	const UINT chars = emul_3301_chars();
	UINT8 color[EMU3301_MAXCHARS];
	UINT8 deco[EMU3301_MAXCHARS];
	UINT y;

	for (y = 0; y < tsp.emul_rows; y++) {
		const BYTE *v = maketextva_3301_row((f->rsa >> 1) + (f->vw >> 1) * y);
		if (v != NULL) {
			decode_3301(v + 2, f->mode & 0x07, chars, color, deco, &work.emu_color, &work.emu_deco);
		}
	}
}

/*
 * Shared 3301 character-raster loop: glyphs, PCG, semigraphics, decorations
 * and reverse for both the VA TSP route and the independent device route.
 * The VA route folds the TSP global reverse into every cell; the independent
 * route's cells already carry the device reverse and its full-cell cursor.
 */
static void makeline_3301_raster(const BYTE *row, UINT chars, const UINT8 *color, const UINT8 *deco,
                                 UINT16 rwchar, BOOL independent) {
	UINT i;
	BYTE *b;

	ZeroMemory(linebitmap, sizeof(linebitmap));
	ZeroMemory(linecolor, sizeof(linecolor));
	ZeroMemory(linebasecolor, sizeof(linebasecolor));
	b = linebitmap;
	for (i = 0; i < rwchar; i++, b += TEXTVA_CHARWIDTH) {
		const int c = (int)i - 2;
		UINT8 fg;
		UINT8 bg;
		UINT8 d;
		BYTE code;
		const BYTE *font;
		const BYTE *pcg;
		UINT fonth;
		UINT r;
		int x;

		if ((c < 0) || ((UINT)c >= chars)) {
			continue;
		}
		code = row[c];
		pcg = pcg88_glyph(code);
		d = deco[c];
		fg = (UINT8)(8 + (color[c] & 0x07));
		/* The 8801-family text background is black; only the VA TSP route
		 * has a per-frame background colour. */
		bg = independent ? 0 : work.frame->bg;
		if (color[c] >> EMU3301_BGSHIFT) {
			bg = (UINT8)(8 + (color[c] >> EMU3301_BGSHIFT));
		}
		if (independent ? ((d & EMU3301_REVERSE) != 0)
		                : (((d & EMU3301_REVERSE) ? TRUE : FALSE) != textva_global_reverse())) {
			const UINT8 t = fg;
			fg = bg;
			bg = t;
		}
		FillMemory(linecolor + i * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH, fg);
		FillMemory(linebasecolor + i * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH, 8 + (color[c] & 7));
		/* PCG may replace conventional blank codes too. */
		if (!pcg && (code == 0 || ((code == 0x20) && !(color[c] & EMU3301_GRAPHIC))) && (bg == 0) &&
		    !(d & (EMU3301_UPPER | EMU3301_UNDER))) {
			continue;
		}
#if defined(SLEEP_HACK)
		work.allzero = FALSE;
#endif
		{
			const UINT8 linecolor = fg;
			UINT8 glyphfg = fg;
			if ((d & EMU3301_SECRET) || ((d & EMU3301_BLINK) && ((tsp.blinkcnt2 & 0x18) == 0x08)) ||
			    work.glyphs_hidden) {
				glyphfg = bg;
			}
			/* M115: a PCG character is an 8x8 glyph like the 8-dot ANK one.
			 * The independent N80 route shows the 8-row font one-to-one on the
			 * device scanlines at the 10-raster 15 kHz geometry (the PC-8001
			 * family); at the 24 kHz geometry (16 or more rasters, the
			 * PC-8801 N-BASIC programming) the real machine doubles the 8x8
			 * ANK font over the rasters instead of showing a clean 8x16
			 * glyph (the maintainer's PC-8801MH observation), matching the
			 * VA route's 8801-display doubling. */
			const BOOL n0_24k = !independent && pc8001_va_route_24k();
			const BOOL ank8 = !independent && !n0_24k &&
			                  (videova_8801_display() || ((pcg != NULL) && !(videova.txtmode & 0x04)));
			/* M213: more, lower rows (32 of 12 lines, 50 of 8) cut the
			 * doubled glyph off at the row's height (PC-8801MA). */
			const BOOL indep_double =
			    independent &&
			    ((work.lineheight >= 16) ||
			     ((videova_hsyncmode() == VIDEOVA_24_8KHZ) && !n80_crtc_lines_doubled()));
			/* The 10-raster rows keep the 8x8 font one-to-one at every CRT
			 * rate: the 15 kHz CRT shows the two blank rasters (the scanline
			 * look) and the 24 kHz CRT presents each raster twice
			 * (drawscreenva doubles the compose rasters), which already
			 * renders the doubled 16-of-20 look without intra-glyph gaps. */
			font = (pcg != NULL)
			           ? pcg
			           : ((ank8 || indep_double || n0_24k) ? cgromva_ank8(code) : cgromva_font(code));
			fonth = independent ? (indep_double ? 16 : 8)
			        : n0_24k    ? 8
			                    : ((ank8 || !(videova.txtmode & 0x04)) ? 16 : 8);
			for (r = 0; r < work.lineheight; r++) {
				BYTE *p = b + TEXTVA_SURFACE_WIDTH * r;
				const BOOL line =
				    !work.glyphs_hidden && (((d & EMU3301_UPPER) && (r == 0)) ||
				                            ((d & EMU3301_UNDER) && (r == work.lineheight - 1)));
				/* PC-8801 style: each 8x8 row on two rasters; the independent
				 * route doubles the same way at the 24 kHz geometry, where
				 * drawscreenva also presents every raster twice. */
				const UINT fontrow = (ank8 || indep_double) ? (r >> 1) : r;
				BYTE fontdata =
				    (r < fonth) ? font[fontrow * ((ank8 || n0_24k) ? 1 : cgromva_width(code))] : 0;
				if (color[c] & EMU3301_GRAPHIC) {
					/* 2x4 blocks: bits 0-3 left column, 4-7 right, top first. */
					const UINT block = (r < fonth) ? (r * 4) / fonth : 4;
					fontdata = (block < 4) ? (BYTE)((((code >> block) & 1) ? 0xf0 : 0) |
					                                (((code >> (block + 4)) & 1) ? 0x0f : 0))
					                       : 0;
				}
				if (d & EMU3301_RIGHT) {
					BYTE half = (BYTE)(fontdata << 4);
					fontdata = 0;
					for (x = 0; x < 4; x++) {
						fontdata = (BYTE)((fontdata << 2) | ((half & 0x80) ? 3 : 0));
						half <<= 1;
					}
				}
				for (x = 0; x < TEXTVA_CHARWIDTH; x++) {
					p[x] = line ? linecolor : ((fontdata & 0x80) ? glyphfg : bg);
					if ((d & EMU3301_RASTER_COLOR) && p[x]) {
						p[x] = (BYTE)(8 + (fontrow & 7));
					}
					fontdata <<= 1;
				}
			}
		}
	}
}

/*
 * PC-8801 40-column text (port 30h 80CM clear) under 3301 emulation: the
 * characters stay at even byte columns of the 80-byte row and each is
 * shown twice as wide, covering its odd neighbour (as X88000 skips odd
 * columns). The two hidden lead cells keep even cells aligned with even
 * logical columns, so each even cell is stretched over itself and the next.
 */
static void widen40_3301(UINT16 rwchar) {
	UINT r;
	UINT i;
	int x;

	if (rwchar > TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH) {
		rwchar = TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH;
	}
	for (r = 0; r < work.lineheight; r++) {
		BYTE *row = linebitmap + TEXTVA_SURFACE_WIDTH * r;
		for (i = 0; i + 1 < rwchar; i += 2) {
			BYTE *cell = row + i * TEXTVA_CHARWIDTH;
			for (x = TEXTVA_CHARWIDTH * 2 - 1; x >= 0; x--) {
				cell[x] = cell[x / 2];
			}
		}
	}
	for (i = 0; i + 1 < rwchar; i += 2) {
		FillMemory(linecolor + (i + 1) * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH,
		           linecolor[i * TEXTVA_CHARWIDTH]);
		FillMemory(linebasecolor + (i + 1) * TEXTVA_CHARWIDTH, TEXTVA_CHARWIDTH,
		           linebasecolor[i * TEXTVA_CHARWIDTH]);
	}
}

/*
40桁に拡大する処理(linebitmapを加工)
*/
static void conv40cm(UINT16 rwchar) {
	BYTE *b;
	UINT r;
	UINT x;

	if (rwchar > TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH) {
		rwchar = TEXTVA_SURFACE_WIDTH / TEXTVA_CHARWIDTH;
	}

	b = linebitmap;
	for (r = 0; r < work.lineheight; r++) {
		for (x = 0; x < rwchar; x++) {
			BYTE tmp[4];
			if (x & 1) {
				// 80桁換算時に奇数桁→右半分を拡大
				*(DWORD *)tmp = *((DWORD *)(b + 4));
			} else {
				// 80桁換算時に偶数桁→左半分を拡大
				*(DWORD *)tmp = *(DWORD *)b;
			}
			*b++ = tmp[0];
			*b++ = tmp[0];
			*b++ = tmp[1];
			*b++ = tmp[1];
			*b++ = tmp[2];
			*b++ = tmp[2];
			*b++ = tmp[3];
			*b++ = tmp[3];
		}
		b += TEXTVA_SURFACE_WIDTH - rwchar * TEXTVA_CHARWIDTH;
	}
}

#if 0
void maketextva(void) {
	UINT	x;
	UINT	y;
	UINT	raster;
	UINT	texty;
	UINT16	rsa;		// 分割画面スタートアドレス
	UINT16	vw;			// フレームバッファの横幅(バイト)
	UINT16	rw;			// 分割画面の横幅(ドット) 32の倍数 この値/8+2 文字表示される
	UINT16	rwchar;		// 分割画面の横幅(文字) = rw / 8 + 2 
	BYTE	*v;			// TVRAM
	BYTE	*b;			// bitmap
	BYTE	*lb;		// linebitmap
	BOOL	linebitmap_ready;

	linebitmap_ready = FALSE;
	rsa = 0;
	vw = 80*2;
	rw = 640;
	rwchar = rw / 8 + 2;
	raster = 0;
	texty = 0;
	for (y=0; y<SURFACE_HEIGHT; y++) {
		if (!linebitmap_ready) {
			v = textmem + rsa + vw * texty;
			makeline(v, rwchar);

			texty++;
			linebitmap_ready = TRUE;
		}

		b = np2_tbitmap + SURFACE_WIDTH * y;
		lb = linebitmap + SURFACE_WIDTH * raster;
		for (x = 0; x < SURFACE_WIDTH; x++) {
			*b = *lb;
			b++;
			lb++;
		}

		raster++;
		if (raster >= tsp.lineheight) {
			linebitmap_ready = FALSE;
			raster = 0;
		}
	}


}
#endif

static void selectframe(int no) {
	work.frameno = no;
	work.frame = &work._frame[no];
	work.framelimit = work.y + work.frame->rh;
	if (no == TEXTVA_FRAMES - 1) { // 最後の分割画面なら
		work.framelimit = 0x1fe;   // rh に指定可能な最大値
	}
	work.texty = 0;
	work.raster = work.frame->rasteroffset;
	work.linebitmap_ready = FALSE;
	work.synattr = synattrtbl[work.frame->mode & 0x07];
	work.m3_fg = 0;
	work.m3_bg = 0;
	work.m3_shape = 0;
}

/* White, no decoration (X88000 starts from attribute E0h). M213: at a machine
 * reset only. The state outlives a stopped or restarted uPD3301: with OUT
 * 51h,00h or the DMA off the PC-88VA and PC-88VA2 keep drawing monochrome
 * graphics in the last colour. */
void maketextva_3301_reset(void) {
	work.emu_color = 7;
	work.emu_deco = 0;
}

/* The split-screen control table's fields. */
static void load_frames(void) {
	const BYTE *fbinfo = textmem + tsp.texttable;
	int i;

	for (i = 0; i < TEXTVA_FRAMES; i++) {
		TEXTVAFRAME f;
		WORD d;

		f = &work._frame[i];

		f->vw = LOADINTELWORD(fbinfo + 0x08) & 0x03ff;
		d = LOADINTELWORD(fbinfo + 0x0a);
		f->mode = d & 0x1f;
		f->bg = (d & 0x0f00) >> 8;
		f->fg = (d & 0xf000) >> 12;
		f->rasteroffset = fbinfo[0x0d] & 0x1f;
		f->rsa = LOADINTELWORD(fbinfo + 0x10); // ToDo: テクマニでは16bitだが、18bitではないか？
		f->rh = LOADINTELWORD(fbinfo + 0x14) & 0x01fe;
		if (f->rh == 0)
			f->rh = 0x01fe;
		f->rw = LOADINTELWORD(fbinfo + 0x16) & 0x03ff;
		f->rwchar = f->rw / TEXTVA_CHARWIDTH + 2;
		f->rxp = LOADINTELWORD(fbinfo + 0x1a) & 0x03ff;

		fbinfo += 0x0020;
	}
}

/* A guest frame that is not composed still moves the attribute state on. */
void maketextva_skip_frame(void) {
	if (tsp.emul && memoryva_88_mode && !n80_crtc_active()) {
		load_frames();
		begin_3301();
	}
}

void maketextva_begin(BOOL *scrn200) {
#if defined(SLEEP_HACK)
	/* M203: the independent uPD3301 route may read main RAM, whose writes
	 * do not mark textmem dirty; a blank frame must not stop its drawing. */
	if (work.allzero && !textmem_dirty && !tsp_dirty && !videova_textmerge() &&
	    !independent_text_active()) {
		work.sleep = TRUE;
	} else {
		work.sleep = FALSE;
	}
	textmem_dirty = FALSE;
	tsp_dirty = FALSE;
	work.allzero = TRUE;
#endif

	work.y = 0;
	work.screeny = 0;
	work.lineheight = tsp.lineheight;
	if (work.lineheight > TEXTVA_LINEHEIGHTMAX) {
		work.lineheight = TEXTVA_LINEHEIGHTMAX;
	}
	if (independent_text_active()) {
		/* The independent route carries its own attribute state and takes
		 * the character height from the device, not from stale TSP state.
		 * A 200-line screen occupies the doubled surface, as the VA route's
		 * 200-line modes do (X88000: a scanline count divisible by eight and
		 * 25 rows is the 400-line screen). At the 24 kHz CRT the
		 * 200-line screens present every raster twice (the doubled
		 * 16-of-20 text look), so their compose height doubles too;
		 * drawscreenva composes exactly this raster count. */
		/* M203, M199: the attribute state carries over from the previous
		 * frame (PC-8801MA, ATTRPRB and ATTRPRB2: a colour set in row 13
		 * only also colours the rows above it). Frames are not composed
		 * every guest frame, so the state at the end of this frame's rows,
		 * from the last start, stands for the previous one. */
		n80_crtc.last_attribute =
		    independent_frame_carry(n80_crtc.last_attribute, (videova.txtmode8 & 0x02) != 0);
		independent_carry = n80_crtc.last_attribute;
		work.lineheight = (int)upd3301_scanlines(&n80_crtc);
		if (n80_crtc_lines_doubled()) {
			work.lineheight *= 2;
		}
		if (work.lineheight > TEXTVA_LINEHEIGHTMAX) {
			work.lineheight = TEXTVA_LINEHEIGHTMAX;
		}
	}

	// 分割画面制御テーブルの情報をコピー
	load_frames();

	selectframe(0);
	if (tsp.emul) {
		begin_3301();
	}

	//*scrn200 = tsp.hsync15khz && ((tsp.syncparam[0] & 0xc0) != 0x40);
	*scrn200 = (videova_hsyncmode() != VIDEOVA_24_8KHZ) && ((tsp.syncparam[0] & 0xc0) != 0x40);
}

/*
 * TSP byte-access mode (V1/V2): BNN manual 8.2.1 maps the local word
 * addresses 3000h-37FFh and B000h-B7FFh to the byte addresses 3000h-3FFFh
 * and B000h-BFFFh, the 3000h range being TVRAM A6000h-A6FFFh. Keeping the
 * low 12 bits and doubling the upper four fits both ranges.
 */
UINT32 maketextva_bytelocal(UINT32 local) {
	return ((((local & 0xf000) << 1) | (local & 0x0fff)) & (sizeof(textmem) - 1));
}

/*
 * Only 3000h-3FFFh and B000h-BFFFh are usable in byte-access mode (BNN
 * manual 8.2.1); rows starting elsewhere are not displayed. After a uPD3301
 * RESET the VA2 ROM moves the emulated screen to local 0800h, so this also
 * leaves the text blank while the 3301 display is stopped. `[DERIVED]`: the
 * real TSP's output for these addresses is not documented.
 */
/*
 * Source of an emulated 3301 row at the local address `local`. M131 hardware
 * shows the CPU-bank-0 text in V1/V2, H and S, with either TMODE value.
 * TMODE selects the CPU bank only; underlying main RAM is not a display
 * source. Rendering and text copy share this selection.
 */
/* The two hidden lead cells are not shown and may lie outside the usable
 * range: M213, text from F000h (local 2FFEh) shows its first row on the
 * PC-88VA and PC-88VA2. NULL when the row is not displayed. */
static const BYTE *maketextva_3301_row(UINT32 local) {
	if (!maketextva_bytelocal_usable(local + 2)) {
		return NULL;
	}
	return textmem + maketextva_bytelocal(local + 2) - 2;
}

/*
 * Characters of row `row` of the emulated uPD3301 screen, as displayed (for
 * the GUI's text copy), or NULL past its last row or outside the usable
 * byte-mode ranges. The two hidden lead cells are skipped; tsp.emul_chars
 * bytes follow.
 */
const BYTE *maketextva_3301_text(UINT row) {
	static BYTE independent_text[80];
	const BYTE *frame;
	const unsigned rows = upd3301_rows(&n80_crtc);
	unsigned i;
	int status;
	UINT32 local;
	const BYTE *v;

	if (independent_text_active()) {
		if (row >= rows || upd3301_columns(&n80_crtc) != 80) {
			return NULL;
		}
		status = pc88_text_decode_row_mono(&n80_crtc, &n80_crtc_dma, n80_crtc_memory(), row, 0xe0,
		                                   (videova.txtmode8 & 0x02) != 0, &independent_row);
		if (status != PC88_TEXT_OK) {
			return NULL;
		}
		for (i = 0; i < independent_row.count; i++) {
			/* The GUI copy shows the stored character, not the blink phase. */
			independent_text[i] = (independent_row.cells[i].character == 0)
			                          ? 0x20
			                          : independent_row.cells[i].character;
		}
		return independent_text;
	}
	if (!tsp.emul || (row >= tsp.emul_rows)) {
		return NULL;
	}
	frame = textmem + ((tsp.texttable + tsp.emul_frame * 32) & (sizeof(textmem) - 32));
	local = (LOADINTELWORD(frame + 0x10) >> 1) + (LOADINTELWORD(frame + 0x08) >> 1) * row;
	v = maketextva_3301_row(local);
	return (v != NULL) ? v + 2 : NULL;
}

BOOL maketextva_bytelocal_usable(UINT32 local) {
	return ((local >= 0x3000) && (local < 0x4000)) || ((local >= 0xb000) && (local < 0xc000));
}

void maketextva_blankraster(void) {
	ZeroMemory(textraster, sizeof(textraster));
	ZeroMemory(textcolorraster, sizeof(textcolorraster));
	ZeroMemory(textbasecolorraster, sizeof(textbasecolorraster));
}

void maketextva_raster(void) {
	UINT x;
	BYTE *v;   // TVRAM
	const BYTE *row3301;
	BYTE *b;   // bitmap
	BYTE *lb;  // linebitmap
	BYTE *lbs; // linebitmap 当該ラインの左端
	TEXTVAFRAME f;
	BOOL text_hidden = FALSE;
	BOOL blank_text = FALSE;
	const BOOL pc88family = memoryva_pc8801 || memoryva_pc8001;
	const BOOL independent = independent_text_active();

	if (!independent && !tsp.dspon) {
		maketextva_blankraster();
		return;
	}

	/*
	 * 148h bit 7 hides the text; the ROM sets it for OUT 53h bit 0 in V1/V2
	 * mode. M134, PC-88VA and PC-88VA2 hardware (V2 N88-BASIC, SCREEN 1 then
	 * OUT &H53,1): the characters disappear, cells keep their background
	 * (the reversed function-key labels become blank white blocks, also
	 * while the PC-8801mkIISR demonstration starts) and the multiplane
	 * 1 bit/pixel graphics (G4) keep the cell colours. The maintainer states
	 * that the blocks belong to every V1/V2 boot of a VA or VA2, whatever
	 * the graphics mode, and to no other machine. A PC-8801 hides the
	 * characters and their backgrounds but its monochrome graphics keep the
	 * attribute colours (PR #56, shitamo; the PC-8801mkIIFR demonstration's
	 * fishing scene as M88 shows it), which the PC-8801 and PC-8001 models
	 * from extra/ follow. V3 mode hides the whole text as before.
	 */
	if (videova.txtmode & 0x80) {
		if (!memoryva_88_mode || (pc88family && !videova_textmerge())) {
			maketextva_blankraster();
			return;
		}
		text_hidden = TRUE;
	}
	work.glyphs_hidden = (text_hidden && !pc88family) ? 1 : 0;

#if defined(SLEEP_HACK)
	if (work.sleep) {
		maketextva_blankraster();
		return;
	}
#endif

	/* The independent route rasterizes every compose raster: the compose
	 * height already carries the per-raster presentation (the doubled
	 * height at the 24 kHz CRT with the sub-16-raster rows, the
	 * interleave otherwise, both driven by drawscreenva's blanking). The
	 * VA route keeps its parity gate; the original PC-8001 at the 24 kHz
	 * CRT rasterizes the even compose rasters only, so the odd raster
	 * repeats the previous one (each 200-line raster presented twice). */
	if (independent || (!tsp.textmg && !pc8001_va_route_24k()) || (work.screeny & 1) == 0) {
		if (work.y >= SURFACE_HEIGHT)
			return;

		while (work.y >= work.framelimit) {
			work.frameno++;
			selectframe(work.frameno);
		}

		f = work.frame;

		if (!work.linebitmap_ready) {
			if (independent) {
				makeline_independent();
				if (!n80_crtc.width80) {
					/* The port 30h switch doubles each of the 40 cells. */
					widen40_3301((UINT16)(2 * upd3301_columns(&n80_crtc) + 2));
				}
			} else if (tsp.emul && (work.frameno == tsp.emul_frame)) {
				/* Byte mode: the table's address and pitch are twice the
				 * local byte values; see maketextva_bytelocal(). */
				const UINT32 local = (f->rsa >> 1) + (f->vw >> 1) * work.texty;

				row3301 = maketextva_3301_row(local);
				if ((work.texty < tsp.emul_rows) && (row3301 != NULL)) {
					makeline_3301(row3301, f->rwchar);
					if (!(videova.txtmode8 & 0x01)) {
						widen40_3301(f->rwchar);
					}
				} else {
					/* M213: no text, but monochrome graphics keep the
					 * colour in force (the uPD3301 or its DMA stopped);
					 * a PC-8801MA shows them black. */
					const BYTE kept = n80_crtc_active() ? 0 : (BYTE)(8 + (work.emu_color & 7));

					ZeroMemory(linebitmap, sizeof(linebitmap));
					FillMemory(linecolor, sizeof(linecolor), kept);
					FillMemory(linebasecolor, sizeof(linebasecolor), kept);
				}
			} else if ((row3301 = plain_3301_row((f->rsa >> 1) + (f->vw >> 1) * work.texty)) !=
			           NULL) {
				makeline_3301_plain(row3301, f->rwchar);
				if (!(videova.txtmode8 & 0x01)) {
					widen40_3301(f->rwchar);
				}
			} else {
				v = textmem + f->rsa + f->vw * work.texty;
				makeline(v, f->rwchar);
				if (!videova.txtmode8 & 0x01) {
					// 40桁モード
					conv40cm(f->rwchar);
				}
			}

			work.texty++;
			work.linebitmap_ready = TRUE;
		}
		/*
		b = textraster;
		lb = linebitmap + SURFACE_WIDTH * work.raster;
		for (x = 0; x < SURFACE_WIDTH; x++) {
			*b = *lb;
			b++;
			lb++;
		}
	*/
		b = textraster;
		lbs = linebitmap + TEXTVA_SURFACE_WIDTH * work.raster;
		if (f->rxp) {
			lb = lbs + TEXTVA_SURFACE_WIDTH - f->rxp;
		} else {
			lb = lbs;
		}
		x = 0;
		if (f->rxp < SURFACE_WIDTH) {
			for (; x < f->rxp; x++) {
				textcolorraster[x] = linecolor[lb - lbs];
				textbasecolorraster[x] = linebasecolor[lb - lbs];
				*b = *lb;
				b++;
				lb++;
			}
			lb = lbs;
		}
		for (; x < SURFACE_WIDTH; x++) {
			textcolorraster[x] = linecolor[lb - lbs];
			textbasecolorraster[x] = linebasecolor[lb - lbs];
			*b = *lb;
			b++;
			lb++;
		}
		/* Hidden text without the VA's kept backgrounds: the PC-8801 models,
		 * and split screens outside the uPD3301 emulation. */
		blank_text = text_hidden && (pc88family || !tsp.emul || (work.frameno != tsp.emul_frame));
		if (blank_text) {
			ZeroMemory(textraster, sizeof(textraster));
		}

		work.raster++;
		if (work.raster >= work.lineheight) {
			work.linebitmap_ready = FALSE;
			work.raster = 0;
		}

		work.y++;
	}
	work.screeny++;
}

/* M117: attribute decoding of a screen-table MODE for the selftest; the
 * split screen gives frame_bg and a white foreground (modes 1 and 2). Mode 3
 * keeps its record state between calls until maketextva_decode_reset. */
void maketextva_decode_reset(void) {
	work.m3_fg = 0;
	work.m3_bg = 0;
	work.m3_shape = 0;
}

void maketextva_decode_attr(UINT mode, BYTE attr, BYTE frame_bg, BYTE *bg, BYTE *fg, BYTE *flags) {
	_TEXTVAFRAME frame;
	const TEXTVAFRAME saved = work.frame;
	_CHARATTR c;

	ZeroMemory(&frame, sizeof(frame));
	frame.bg = frame_bg;
	frame.fg = 7;
	work.frame = &frame;
	synattrtbl[mode & 0x07](attr, &c);
	work.frame = saved;
	*bg = c.bg;
	*fg = c.fg;
	*flags = c.attr;
}
