#ifndef VAEG_MEMORYVA_MEMORYVA_H
#define VAEG_MEMORYVA_MEMORYVA_H

#include "io/pc8001_video.h"

#ifndef MEMCALL
#define MEMCALL
#endif

/*
 * Runtime state for the native VA banked-memory decoder. Bank registers are
 * restored from save states before upd9002_memorymap_va() rebuilds optional
 * VA91 entries.
 */
typedef struct {
	UINT8 sysm_bank;
	UINT8 rom0_bank;
	UINT8 rom1_bank;
	UINT8 dma_sysm_bank;
	UINT8 dma_access;
	UINT8 backupmem_wp;
	UINT8 dmy0;
	UINT8 dmy1;

	UINT32 rom0exist;
	UINT32 rom1exist;
	UINT32 sysmromexist;
} _MEMORYVA;

#ifdef __cplusplus
extern "C" {
#endif

extern BYTE textmem[0x40000];
extern BYTE fontmem[0x50000];
extern BYTE backupmem[0x04000];
extern BYTE dicmem[0x80000];
extern BYTE rom0mem[0xa0000];
extern BYTE rom1mem[0x20000];

extern _MEMORYVA memoryva;
/* Independent of CPU execution mode: zero = V3, one = 88-mode request. */
extern UINT8 memoryva_88_mode;
extern UINT8 memoryva_88_port31;
extern UINT8 memoryva_88_xerom; /* 71h bit 0: one disables extension ROM. */
extern UINT8 memoryva_88_plane; /* 0..2 selected, 3 disables GVRAM access. */

/*
 * V1/V2-mode GVRAM extended access (BNN manual and tekumani, ports 32h,
 * 34h, 35h). Port 32h bit 6 (GVAM) selects it; port 35h bit 7 (GAM) maps
 * GVRAM at C000h-FFFFh, bits 5-4 (GDM) select the write data and bits 2-0
 * the read comparison colour; port 34h holds a two-bit ALU operation per
 * plane. Reads latch all three planes.
 */
typedef struct {
	UINT8 gvam;     /* port 32h bit 6 */
	UINT8 port034;  /* last value written to port 34h */
	UINT8 port035;  /* last value written to port 35h */
	UINT8 latch[3]; /* planes 0-2 latched by the last read */
	UINT8 padding[2];
} _MEMORYVA88ALU;

extern _MEMORYVA88ALU memoryva_88_alu;

/*
 * V1/V2 extended RAM (PC-8801-02N compatible). E2h: bit 0 RE, bit 4 WE;
 * E3h: bits 3-2 page, bits 1-0 bank. Page p, bank b appears at 0000h-7FFFh
 * from VA main RAM 20000h + p * 20000h + b * 8000h.
 */
typedef struct {
	UINT8 mode; /* E2h */
	UINT8 bank; /* E3h */
} _MEMORYVA88ERAM;

extern _MEMORYVA88ERAM memoryva_88_eram;

/*
 * M216: V1V2_Extended_RAM sets how many banks there are, none included. Banks
 * 0-15 are main RAM; those beyond the capacity read FFh. Above the 512 KB of
 * the hardware (a vaeg extension) E3h's upper bits select further banks, kept
 * here.
 */
enum {
	MEMORYVA_88_ERAM_BANK = 0x8000,
	MEMORYVA_88_ERAM_STANDARD = 16,
	MEMORYVA_88_ERAM_MAX = 256
};
extern UINT memoryva_88_eram_banks; /* 0, 4, 8, 12, or a power of two from 16 to 256 */
extern BYTE memoryva_88_eram_extra[(MEMORYVA_88_ERAM_MAX - MEMORYVA_88_ERAM_STANDARD) *
                                   MEMORYVA_88_ERAM_BANK];
UINT memoryva_88_eram_bank_mask(void); /* the bank bits E3h holds */
BOOL memoryva_88_eram_kb_valid(UINT kb);
BOOL memoryva_88_eram_install(UINT kb); /* at reset, or with a state file's capacity */

/* Optional user-supplied N-BASIC ROM (vaeg extension, bios/romva.c). */
extern BYTE memoryva_n80[0x8000];
extern BOOL memoryva_n80_exist;
/* M114: a PC-8001 model runs in N mode; port 31h has its PC-8001mkII meaning. */
extern BOOL memoryva_pc8001;
/* M144a: independent N80-family raw banking state; byte-only SAV payload.
 * model: 0 legacy/VA, 1 mkII, 2 mkIISR. ROMs are host inputs, not SAV data. */
typedef struct {
	UINT8 model;
	UINT8 port31;
	UINT8 port33;
	UINT8 port71;
} _MEMORYN80;
extern _MEMORYN80 memoryn80;
enum {
	N80_BOOT_AUTO = 0,
	N80_BOOT_N = 1,
	N80_BOOT_N80 = 2,
	N80_BOOT_SR = 3
};
/* Applied startup choice, independent of pending configuration and live banks.
 * Zero is the legacy/automatic fallback when the optional SAV section is absent. */
extern UINT8 memoryn80_boot;
BOOL memoryva_n80_boot_valid(UINT8 mode);
UINT8 memoryva_n80_boot_selection(void);
extern UINT8 memoryn80_video[2]; /* raw ports 52h, 53h; separate optional SAV section */
BOOL memoryva_n80_color(void);
extern BYTE memoryn80_srrom[0xa000];
extern BYTE memoryn80_fourth[0x2000];
extern BOOL memoryn80_sr_present;
/* M129: a PC-8801 model (not the PC-88VA/VA2 sets) started from extra/. */
extern BOOL memoryva_pc8801;
/* M203: FALSE where F000h-FFFFh has no high-speed text RAM (PC-8801 family at S). */
BOOL memoryva_n88_fast_text(void);
/* Timing classification for a translated 88-mode byte address. */
enum { N88_OTHER, N88_MAIN_RAM, N88_FAST_TEXT, N88_GVRAM };
UINT memoryva_n88_wait_region(UINT32 address, BOOL write);
extern char memoryva_n80_file[32]; /* file loaded, empty without a ROM */

/*
 * V1/V2 dictionary ROM window (PC-8801MA style, not in the VA manuals).
 * F0h selects a 16 KiB bank of the VA dictionary ROM; F1h bit 0 clear maps
 * it for reads at C000h-FFFFh.
 */
typedef struct {
	UINT8 bank;   /* F0h */
	UINT8 enable; /* F1h, bit 0 clear maps the window */
} _MEMORYVA88DIC;

extern _MEMORYVA88DIC memoryva_88_dic;
extern UINT8 memoryva_88_window; /* 70h: high byte of the 1KiB RAM-window origin. */
extern BOOL textmem_dirty;

/* Host-only physical span check under the native VA decoder. Callers must
 * establish native mode separately and validate guest ownership and aliases. */
BOOL memoryva_native_mainram_span(UINT32 address, UINT32 length);
BOOL memoryva_88_gvram_mapped(void);

void MEMCALL upd9002_memorymap_va(void);
void MEMCALL upd9002_memorywrite_va(UINT32 address, REG8 value);
void MEMCALL upd9002_memorywrite_va_w(UINT32 address, REG16 value);
REG8 MEMCALL upd9002_memoryread_va(UINT32 address);
REG16 MEMCALL upd9002_memoryread_va_w(UINT32 address);

#ifdef __cplusplus
}
#endif

#endif
