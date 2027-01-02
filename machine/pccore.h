
#include "machine/nevent.h"
#include "machine/statsave.h"
#include "machine/clockscale.h"
#include "i8087/i8087.h"

enum {
	PCBASECLOCK40 = 3993600,
	PCBASECLOCK25 = 2457600,
	PCBASECLOCK20 = 1996800,
	PCCORE_STANDARD_MULTIPLE = 2,
	PCCORE_CPU_MULTIPLE_MAX = 32
};

enum {
	CPUMODE_8MHZ = 0x20,
	CPUMODE_BASE4MHZ = 0x40,

	PCHDD_SASI = 0x01,
	PCHDD_SCSI = 0x02,

	PCROM_BIOS = 0x01,
	PCROM_SOUND = 0x02,
	PCROM_SASI = 0x04,
	PCROM_SCSI = 0x08,

	PCSOUND_NONE = 0x00,

	PCCBUS_MPU98 = 0x0002,

	PCMODEL_VA1 = 1,
	PCMODEL_VA2 = 2,

	/* M111: how reset chooses between V3 and V1/V2. */
	BOOTMODE_AUTO = 0, /* the ROM decides from the boot disk */
	BOOTMODE_V1V2 = 1, /* V1/V2 (B1FC5h and V1V2_Standard), skipping the V3 search */
	BOOTMODE_N = 2,    /* N-BASIC from a user-supplied ROM (vaeg extension) */

	FMBOARD_NONE = 0x0000,
	FMBOARD_VA_OPN = 0x0100,
	FMBOARD_VA_OPNA = 0x0200,
};

/* M207: models with DIP switches kept in np2cfg.model_dipsw[]. */
#define VAEG_DIPSW_SLOTS 9

typedef struct {
	UINT8 KEY_MODE;
	UINT8 XSHIFT;
	UINT8 BTN_RAPID;
	UINT8 BTN_MODE;

	UINT8 dipsw[3]; // DIP-switch values latched at reset.
	UINT8 MOUSERAPID;

	UINT8 calendar;
	UINT8 usefd144;
	UINT8 i8087_enable;
	UINT32 i8087_clock_hz;
	UINT8 i8087_host_fpu; /* M123: transcendentals on the host x87 (x86 hosts) */
	// Configuration values used during reset and infrequently thereafter.
	OEMCHAR model[8];
	UINT baseclock;
	UINT multiple;
	UINT8 sgp_speed_mode;
	UINT8 sgp_multiplier;

	UINT8 memsw[8];
	/* Installed conventional RAM ceiling; BIOS MEMswtch remains independent. */
	UINT16 main_ram;
	UINT8 main_ram_auto;
	UINT16 v1v2_eram_kb; /* V1/V2 extended RAM (E2h/E3h): 0 (none), 128 to 8192 */
	/* vaeg: keep the BIOS boot-disk setting on the fixed disk (M106). */
	UINT8 boot_fixed_disk;
	/* vaeg extension: report PC-8801 standard speed (S) in V1/V2 mode. */
	UINT8 v1v2_standard;
	/* vaeg extension: start in N-BASIC (needs a user-supplied n80.rom). */
	UINT8 boot_mode; /* BOOTMODE_*: how reset chooses V3 or V1/V2 (M111) */
	UINT8 n80_basic_mode; /* N80_BOOT_*: requested PC-8001-family startup */
	/* N-BASIC ROM file chosen in the menu; empty selects the first found. */
	OEMCHAR v1v2_n80rom[32];
	/* M137: N mode (N-BASIC) for VA/VA2 boots; off by default, as the VA has
	 * no N-BASIC. The PC-8801/8001 machines from extra/ do not depend on it. */
	UINT8 v1v2_nmode_enable;
	/* M112: revisions chosen under extra/, "<machine>/<role>=<revision>;"... */
	OEMCHAR extra_rom_select[512];
	/* M113: PC-8801 machine started from extra/<name>/; empty for the VA. */
	OEMCHAR extra_machine[64];
	/* M198: the setup item メモリーウエイト of the PC-8801 FH and later
	 * models (0 = OFF, 1 = ON), read at reset by a machine that has it. */
	UINT8 n88_memory_wait;
	/* M203: the clock of the PC-8801 FH and later, a switch apart from H/S
	 * (0 = follow H/S: S 4 MHz, H 8 MHz; 1 = 4 MHz; 2 = 8 MHz), read at
	 * reset by a machine that has it. */
	UINT8 n88_clock;
	/* M207: DIP switches per model (sdl2/dipsw.c slot order); a set bit is ON,
	 * 0xffffffff = factory positions. */
	UINT32 model_dipsw[VAEG_DIPSW_SLOTS];
	/* M207: jumper positions per model, 4 bits each (F = factory). */
	UINT32 model_jumper[VAEG_DIPSW_SLOTS];
	/* DIP switch SW1, monitor type, read at reset: 0 = 24.8 kHz, 1 = 15 kHz. */
	UINT8 monitor_15khz;
	/* Display on the digital RGB output (8 colours); a display-side policy. */
	UINT8 monitor_digital;
	/* 15 kHz scanlines: 0 = gaps (CRT), 1 = each line repeated (LCD). */
	UINT8 monitor_15khz_fill;
	/* V1/V2 at 24.8 kHz shown as a PC-8801 (vaeg extension): 8x8 text with
	 * each row doubled and 200-line graphics with scanline gaps. */
	UINT8 v1v2_8801_display;
	/* CPU speed in percent of the configured clock (10-100; 0 = 100):
	 * instruction cycles cost 100 / speed times as much, in V3 and in the
	 * V1/V2 compatible mode; frames, timers and sound are unchanged. */
	UINT8 cpu_speed;
	/* Cassette tape: deliver bytes 16 times faster than the baud rate. */
	UINT8 cmt_fast;
	/* Cassette tape sound volume, 0-128 (independent of the master volume). */
	UINT8 cmt_vol;
	/* M115: PCG-8100/8800 in V1/V2 mode, and its tone volume (0-128). */
	UINT8 pcg_enable;
	UINT8 pcg_vol;
	/* M149: Digital Arts HyPER-FRAME+ on the C bus (default off). */
	UINT8 hfplus_enable;
	/* M150: PC-8801-17 Video Art Board in 88-compatible sessions (off). */
	UINT8 vab_enable;

	UINT8 ITF_WORK;
	UINT8 EXTMEM;
	UINT32 BG_COLOR;
	UINT32 FG_COLOR;

	UINT16 samplingrate;
	UINT16 delayms;
	UINT16 SOUND_SW;
	UINT8 snd_x;

	UINT8 snd14opt[3];
	UINT8 spbopt;
	UINT8 spb_vrc;
	UINT8 spb_vrl;
	UINT8 spb_x;

	UINT8 BEEP_VOL;
	/* Fine beeper volume 0-128 (master volume); above 128 BEEP_VOL applies. */
	UINT8 beep_level;
	UINT8 vol14[6];
	UINT8 vol_fm;
	UINT8 vol_ssg;
	UINT8 vol_adpcm;
	UINT8 vol_rhythm;

	UINT8 mpuenable;
	UINT8 mpuopt;

	UINT8 fddequip;
	UINT8 MOTOR;
	UINT8 MOTORVOL;
	UINT8 CMTSND; /* tape sound on/off (the volume is cmt_vol) */

	UINT8 lockedkey;

	OEMCHAR sasihdd[2][MAX_PATH];
	OEMCHAR scsihdd[7][MAX_PATH];
	OEMCHAR fontfile[MAX_PATH];
	OEMCHAR biospath[MAX_PATH];

	/* M174: 2TD drives (0-2; 1 = the VA3 internal drive) and their images
	 * (slot 0 internal, slot 1 external). td2_auto forces the BIOS setup's
	 * drive count (B1FC7h bits 2-1) to td2_drives at every reset. */
	UINT8 td2_drives;
	UINT8 td2_auto;
	OEMCHAR td2img[2][MAX_PATH];
} NP2CFG;

typedef struct {
	UINT32 baseclock;
	UINT multiple;

	UINT8 cpumode;
	UINT8 model; // Serialized compatibility byte; active VA model is model_va.
	UINT8 hddif;
	UINT8 extmem;
	UINT8 dipsw[3]; // リセット時のDIPSW
	UINT8 rom;

	UINT32 sound;
	UINT32 device;

	UINT32 realclock;

	UINT8 model_va;
} PCCORE;

enum {
	COREEVENT_SHUT = 0,
	COREEVENT_RESET = 1,
	COREEVENT_EXIT = 2
};

#ifdef __cplusplus
extern "C" {
#endif

extern const OEMCHAR np2version[];

extern NP2CFG np2cfg;
extern PCCORE pccore;
extern CLOCKSCALE pccore_cpu_scale;
extern CLOCKSCALE pccore_compat_scale;
extern I8087_STATE i8087;
extern UINT8 screenupdate;
extern int soundrenewal;
extern BOOL drawframe;
extern UINT drawcount;
extern BOOL hardwarereset;

void getbiospath(OEMCHAR *path, const OEMCHAR *fname, int maxlen);
void screendispva(NEVENTITEM item);
void screenvsyncva(NEVENTITEM item);
//void screenvsyncva2(NEVENTITEM item);
void sysp4vsyncint(NEVENTITEM item);
void sysp4vsyncstart(NEVENTITEM item);
void sysp4vsyncend(NEVENTITEM item);

void pccore_cfgupdate(void);
BOOL pccore_cpu_multiple_valid(UINT multiple);
void pccore_clockrestore(void);
UINT pccore_cpu_multiple(void);
UINT pccore_cpu_speed(void);
void pccore_set_cpu_speed(UINT percent);
UINT32 pccore_cpu_clock(void);
UINT32 pccore_compat_cpu_clock(void);
/* Applied PC-8801/8001 machine: independent main uPD780, not VA emulation. */
BOOL pccore_main_cpu_is_upd780(void);
BOOL pccore_88_standard(void);
/* M203: the compatible CPU runs at 4 MHz (half the machine clock). On the
 * PC-8801 FH and later the clock switch (np2cfg.n88_clock, latched at
 * reset) decides, apart from H/S; elsewhere S is 4 MHz and H 8 MHz.
 * pccore_88_clock4_setting() is the same for the stored settings. */
enum {
	PCCORE_88_CLOCK_FOLLOW_HS = 0,
	PCCORE_88_CLOCK_4MHZ = 1,
	PCCORE_88_CLOCK_8MHZ = 2
};
void pccore_set_88_clock(BOOL applicable);
/* M203: a machine with the clock switch (FH and later), latched at reset;
 * it answers IN 6Eh itself. */
BOOL pccore_88_clock_switch(void);
/* M203: the mkIISR to MR: always 4 MHz, H/S apart (V2 as H). */
void pccore_set_88_fixed_4mhz(void);
/* M203: the PC-8801 and mkII (V1 only): no H/S, IN 31h bit 6 reads 1 and
 * IN 32h reads as IN 30h (PC-8801mkII hardware: F9h, D3h). Latched at
 * reset by the machine hook. */
void pccore_set_88_v1_only(BOOL v1_only);
BOOL pccore_88_v1_only(void);
BOOL pccore_88_speed_input_standard(void);
BOOL pccore_88_clock4(void);
BOOL pccore_88_clock4_setting(void);
/* M198: the memory-wait setting of the running PC-8801 machine, latched at
 * reset: NONE when the machine has no such setup item (the VA, the PC-8001
 * family and the PC-8801 models before the FH). */
enum {
	PCCORE_88_MEMWAIT_NONE = 0,
	PCCORE_88_MEMWAIT_OFF = 1,
	PCCORE_88_MEMWAIT_ON = 2
};
void pccore_set_88_memory_wait(BOOL applicable);
/* M207: DIP switch bits of IN 30h and IN 31h on the PC-8801 to mkIIMR,
 * latched at reset by the machine hook (mask: the bits the switches set). */
void pccore_set_88_dip_ports(BOOL applicable, UINT8 mask30, UINT8 value30, UINT8 mask31,
                             UINT8 value31);
REG8 pccore_88_dip_port(UINT port, REG8 value);
UINT pccore_88_memory_wait(void);
BOOL pccore_ma_memory_wait(void);
/* M215: the FH and later (the machines with the memory-wait item) use the
 * PC-8801MA's waits; the FE2 and MC have none at 8 MHz (8MHzH). */
BOOL pccore_ma_timing(void);
BOOL pccore_ma_no_wait_8mhz(void);
BOOL pccore_mkii_timing(void);
void pccore_set_mkii_sw17(BOOL on);
BOOL pccore_mkii_sw17(void);
void pccore_slice_begin(void);
SINT32 pccore_slice_elapsed(SINT32 remclock);
UINT64 pccore_compat_clocks(UINT32 clocks, BOOL native_wait);
UINT16 pccore_mainram_kb(void);
UINT32 pccore_mainram_limit(void);
/* Apply pending RAM settings only while the CPU is stopped for reset. */
void pccore_mainram_reset(void);

void pccore_init(void);
void pccore_term(void);
void pccore_reset(void);
void pccore_exec(BOOL draw);
void pccore_redraw(void);
UINT64 pccore_guest_clock(void);

void pccore_postevent(UINT32 event);

void pccore_debugint(UINT32 no);
void pccore_debugmem(UINT32 op, UINT32 addr, UINT16 data);

#ifdef __cplusplus
}
#endif
