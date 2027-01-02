#include "compiler.h"
#include "strres.h"
#include "dosio.h"
#include "soundmng.h"
#include "sysmng.h"
#include "timemng.h"
#include "cpucore.h"
#include "machine/pccore.h"
#include "io/hostdrv_lifecycle.h"
#include "iocore.h"
#include "cmt.h"
#include "pcg88.h"
#include "io/n80_crtc.h"
#include "memctrlva.h"
#include "cbuscore.h"
#include "mpu98ii.h"
#include "romva.h"
#include "biosmem.h"
#include "scrndraw.h"
#include "sound.h"
#include "fmboard.h"
#include "beep.h"
#include "font.h"
#include "diskdrv.h"
#include "fddfile.h"
#include "fdd_mtr.h"
#include "sxsi.h"
#include "np2ver.h"
#include "machine/calendar.h"
#include "machine/timing.h"
#include "machine/keystat.h"
#include "machine/debugsub.h"
#include "upd9002_diagnostic.h"
#include "diagnostics/upd9002_debug.h"

#include "bmsio.h"
#include "emsio.h"
#include "emjva.h"
#include "bkupmemva.h"
#include "sysportva.h"

#include "../vram/maketextva.h"
#include "../vram/makesprva.h"
#include "../vram/makegrphva.h"
#include "scrnmng.h"
#include "../vram/scrndrawva.h"
#include "recording/recording_native_tap.h"
#include "recording/recording_native_session.h"
#include "memoryva.h"
#include "tsp.h"
#include "sgp.h"
#include "videova.h"
#include "subsystemmx.h"
#include "va91.h"
#include "n88boot.h"

const OEMCHAR np2version[] = OEMTEXT(VAEGREL_DISPLAY);

#define PCBASEMULTIPLE PCCORE_STANDARD_MULTIPLE

NP2CFG np2cfg = {
    .KEY_MODE = 0,
    .td2_drives = 2,
    .td2_auto = 1,
    .XSHIFT = 0,
    .BTN_RAPID = 0,
    .BTN_MODE = 0,
    .dipsw = {0x3e, 0x73, 0x7b},
    .MOUSERAPID = 0,
    .calendar = 0,
    .usefd144 = 0,
    .i8087_enable = 1,
    .i8087_clock_hz = I8087_DEFAULT_CLOCK_HZ,
    .i8087_host_fpu = 1,
    .model = OEMTEXT("88VA2"),
    .baseclock = PCBASECLOCK40,
    .multiple = 2,
    .sgp_speed_mode = 0,
    .sgp_multiplier = 1,
    .memsw = {0x48, 0x05, 0x04, 0x00, 0x01, 0x00, 0x00, 0x6e},
    .main_ram = 640,
    .main_ram_auto = 1,
    .v1v2_eram_kb = 384,
    .boot_fixed_disk = 1,
    .v1v2_standard = 0,
    .boot_mode = BOOTMODE_AUTO,
    .v1v2_nmode_enable = 1,
    .n88_memory_wait = 0,
    .n88_clock = PCCORE_88_CLOCK_FOLLOW_HS,
    .model_dipsw = {0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL,
                    0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL},
    .model_jumper = {0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL,
                     0xffffffffUL, 0xffffffffUL, 0xffffffffUL, 0xffffffffUL},
    .ITF_WORK = 1,
    .EXTMEM = EMSIO_DEFAULT_MEGABYTES,
    .BG_COLOR = 0x000000,
    .FG_COLOR = 0xffffff,
    .samplingrate = 22050,
    .delayms = 500,
    .SOUND_SW = FMBOARD_VA_OPNA,
    .snd_x = 0,
    .snd14opt = {0, 0, 0},
    .spbopt = 0xd1,
    .spb_vrc = 0,
    .spb_vrl = 0,
    .spb_x = 1,
    .BEEP_VOL = 3,
    .beep_level = 0xff,
    .cmt_fast = 0,
    .cmt_vol = 48,
    .pcg_enable = 1,
    .pcg_vol = 48,
    .vol14 = {0x0c, 0x0c, 0x08, 0x06, 0x03, 0x0c},
    .vol_fm = 64,
    .vol_ssg = 64,
    .vol_adpcm = 64,
    .vol_rhythm = 64,
    .mpuenable = 1,
    .mpuopt = 0x82,
    .fddequip = 3,
    .MOTOR = 1,
    .MOTORVOL = 80,
    .CMTSND = 1,
    .lockedkey = 0,
    .sasihdd = {OEMTEXT(""), OEMTEXT("")},
    .scsihdd = {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT(""),
                OEMTEXT("")},
    .fontfile = OEMTEXT(""),
    .biospath = OEMTEXT("")};

PCCORE pccore = {PCBASECLOCK25,
                 PCBASEMULTIPLE,
                 0,
                 PCMODEL_VA1,
                 0,
                 0,
                 {0x3e, 0x73, 0x7b},
                 0,
                 0,
                 0,
                 PCBASECLOCK25 *PCBASEMULTIPLE};
CLOCKSCALE pccore_cpu_scale = {PCCORE_STANDARD_MULTIPLE, PCCORE_STANDARD_MULTIPLE, 0};
/* Main 8-bit execution: VA uPD70008-compatible mode or the independent
 * PC-8801/8001 uPD780. H/S is applied at instruction boundaries below. */
CLOCKSCALE pccore_compat_scale = {PCCORE_STANDARD_MULTIPLE, PCCORE_STANDARD_MULTIPLE, 0};
I8087_STATE i8087;
static UINT pccore_cpu_multiple_value = PCCORE_STANDARD_MULTIPLE;
static UINT pccore_cpu_speed_value = 100;

static UINT16 active_main_ram = 640;

static UINT16 pccore_normalize_mainram(UINT16 value) {
	switch (value) {
	case 256:
	case 384:
	case 512:
	case 640:
		return value;
	default:
		return 640;
	}
}

UINT16 pccore_mainram_kb(void) {
	return pccore_normalize_mainram(np2cfg.main_ram);
}

UINT32 pccore_mainram_limit(void) {
	/* Menu changes are pending until the next machine reset. */
	return (UINT32)active_main_ram * 1024;
}

void pccore_mainram_reset(void) {
	active_main_ram = pccore_normalize_mainram(np2cfg.main_ram);
	bkupmemva_sync_mainram();
}

UINT8 screenupdate = 3; // Bit 0 requests a partial redraw.
                        // Bit 1 requests a full redraw.
int screendispflag = 1;
int soundrenewal = 0;
BOOL drawframe;
UINT drawcount = 0;
BOOL hardwarereset = FALSE;
static BOOL pccore_debug_resume = FALSE;
static UINT64 pccore_guest_clock_high = 0;
static UINT32 pccore_guest_clock_last = 0;
static BOOL pccore_guest_clock_valid = FALSE;

// ---------------------------------------------------------------------------

BOOL pccore_cpu_multiple_valid(UINT multiple) {
	return ((multiple >= 1) && (multiple <= PCCORE_CPU_MULTIPLE_MAX));
}

void pccore_clockrestore(void) {
	UINT multiple;

	multiple = np2cfg.multiple;
	if (multiple == 0) {
		multiple = 1;
	} else if (multiple > PCCORE_CPU_MULTIPLE_MAX) {
		multiple = PCCORE_CPU_MULTIPLE_MAX;
	}
	/* M147: the PC-8001 family (N, N80, N80SR) runs at 4 MHz; the VA's
	 * default x2 (also the 8 MHz preset) is the 8 MHz hack there. The
	 * machine timeline stays at the VA's realclock, so sound, timers, the
	 * FDD CPU and the calibrated memory waits keep their units. */
	if (memoryva_pc8001 && (multiple == PCCORE_STANDARD_MULTIPLE)) {
		multiple = 1;
	}
	pccore.multiple = PCCORE_STANDARD_MULTIPLE;
	pccore.realclock = pccore.baseclock * pccore.multiple;
	pccore_cpu_multiple_value = multiple;
	pccore_set_cpu_speed(np2cfg.cpu_speed);
}

/* CPU speed 10-100 % (0 selects 100): cycles cost 100 / percent. */
void pccore_set_cpu_speed(UINT percent) {
	if ((percent == 0) || (percent > 100)) {
		percent = 100;
	} else if (percent < 10) {
		percent = 10;
	}
	pccore_cpu_speed_value = percent;
	clockscale_configure(&pccore_cpu_scale, PCCORE_STANDARD_MULTIPLE * 100,
	                     pccore_cpu_multiple_value * percent);
	/* H/S is applied at the instruction boundary, not baked into a ratio
	 * also used by native V3 BRKEM code or already charged bus waits. */
	clockscale_configure(&pccore_compat_scale, PCCORE_STANDARD_MULTIPLE * 100,
	                     pccore_cpu_multiple_value * percent);
}

UINT pccore_cpu_speed(void) {
	return (pccore_cpu_speed_value);
}

UINT pccore_cpu_multiple(void) {
	return (pccore_cpu_multiple_value);
}

UINT32 pccore_cpu_clock(void) {
	return (pccore.baseclock * pccore_cpu_multiple_value);
}

/* Use the restored/live input, rather than a pending reset preference. */
static UINT8 pccore_88_clock = PCCORE_88_CLOCK_FOLLOW_HS;
static BOOL pccore_88_mode_standard = FALSE;
static BOOL pccore_88_has_clock_switch = FALSE;
static BOOL pccore_88_v1_only_machine = FALSE;

/* H/S: the VA's speed input (port 1C9h bit 5), which the VA ROM also
 * reports as the clock in IN 6Eh. M203: on the FH and later that input
 * carries the clock switch, and H/S is the mode latched at reset. */
BOOL pccore_88_standard(void) {
	if (pccore_88_clock != PCCORE_88_CLOCK_FOLLOW_HS) {
		return pccore_88_mode_standard;
	}
	return (sysportva.a & 0x20) ? FALSE : TRUE;
}

static BOOL mkii_sw17, mkii_timing;

BOOL pccore_mkii_timing(void) {
	return mkii_timing;
}

void pccore_set_mkii_sw17(BOOL on) {
	mkii_timing = TRUE;
	mkii_sw17 = on;
}

BOOL pccore_mkii_sw17(void) {
	return mkii_sw17;
}

static UINT8 pccore_88_memwait = PCCORE_88_MEMWAIT_NONE;
static BOOL ma_timing, ma_no_wait_8mhz;

BOOL pccore_ma_timing(void) {
	return ma_timing;
}

BOOL pccore_ma_no_wait_8mhz(void) {
	return ma_no_wait_8mhz;
}

/* M198: called at reset, after the machine's ROMs are applied; the setting
 * is read then, as the setup item is on the machines that have it. */
void pccore_set_88_memory_wait(BOOL applicable) {
	pccore_88_memwait = (UINT8)(!applicable              ? PCCORE_88_MEMWAIT_NONE
	                            : np2cfg.n88_memory_wait ? PCCORE_88_MEMWAIT_ON
	                                                     : PCCORE_88_MEMWAIT_OFF);
	/* Latch the model even when the setup switch is OFF. M215: the machines
	 * with the setup item run as the measured PC-8801MA (inferred). The FE2
	 * and MC run their 8 MHz as 8MHzH, without the memory waits. */
	ma_timing = applicable;
	ma_no_wait_8mhz = applicable && (!milstr_cmp(np2cfg.extra_machine, "PC-8801FE2") ||
	                                 !milstr_cmp(np2cfg.extra_machine, "PC-8801MC"));
}

BOOL pccore_ma_memory_wait(void) {
	return ma_timing && pccore_88_memwait == PCCORE_88_MEMWAIT_ON;
}

UINT pccore_88_memory_wait(void) {
	return pccore_88_memwait;
}

static BOOL pccore_88_dip_applicable = FALSE;
static UINT8 pccore_88_dip_mask[2];
static UINT8 pccore_88_dip_value[2];

void pccore_set_88_dip_ports(BOOL applicable, UINT8 mask30, UINT8 value30, UINT8 mask31,
                             UINT8 value31) {
	/* Only the mkII subsequently applies SW1-7, including its OFF position. */
	mkii_timing = mkii_sw17 = FALSE;
	pccore_88_dip_applicable = applicable ? TRUE : FALSE;
	pccore_88_dip_mask[0] = applicable ? mask30 : 0;
	pccore_88_dip_value[0] = (UINT8)(value30 & pccore_88_dip_mask[0]);
	pccore_88_dip_mask[1] = applicable ? mask31 : 0;
	pccore_88_dip_value[1] = (UINT8)(value31 & pccore_88_dip_mask[1]);
}

/* IN 30h (port 0x30) or IN 31h with the latched switch bits in place. */
REG8 pccore_88_dip_port(UINT port, REG8 value) {
	const UINT i = (port & 1) ? 1 : 0;

	if (!pccore_88_dip_applicable) {
		return value;
	}
	return (REG8)((value & ~pccore_88_dip_mask[i]) | pccore_88_dip_value[i]);
}

/* Use the machine whose ROMs were actually applied, not a pending menu name
 * or an extra/ scan that fell back to VA ROMs. */
BOOL pccore_main_cpu_is_upd780(void) {
	return memoryva_pc8801 || memoryva_pc8001;
}

/* M203: called at reset, after the machine's ROMs are applied, as the
 * memory wait is; the FH and later read their clock switch then. The VA's
 * speed input then carries the clock (IN 6Eh), and H/S is kept apart. */
void pccore_set_88_clock(BOOL applicable) {
	pccore_88_has_clock_switch = applicable ? TRUE : FALSE;
	pccore_88_clock = (applicable && (np2cfg.n88_clock <= PCCORE_88_CLOCK_8MHZ))
	                      ? np2cfg.n88_clock
	                      : (UINT8)PCCORE_88_CLOCK_FOLLOW_HS;
	pccore_88_mode_standard = np2cfg.v1v2_standard ? TRUE : FALSE;
	sysportva.a = (sysportva.a & ~0x20) | (pccore_88_speed_input_standard() ? 0 : 0x20);
}

/* M203: the mkIISR, TR, FR and MR run at 4 MHz in V1S, V1H and V2; the
 * SPEED switch (H/S) only selects the text DMA wait and high-speed RAM, and
 * V2 runs as H whatever the switch says. */
void pccore_set_88_fixed_4mhz(void) {
	pccore_88_has_clock_switch = FALSE;
	pccore_88_clock = PCCORE_88_CLOCK_4MHZ;
	pccore_88_mode_standard = (np2cfg.v1v2_standard && bkupmemva_get_88v1()) ? TRUE : FALSE;
	sysportva.a &= (UINT8)~0x20;
}

BOOL pccore_88_clock_switch(void) {
	return pccore_88_has_clock_switch;
}

void pccore_set_88_v1_only(BOOL v1_only) {
	pccore_88_v1_only_machine = v1_only ? TRUE : FALSE;
}

BOOL pccore_88_v1_only(void) {
	return pccore_88_v1_only_machine;
}

/* The VA's speed input at reset: the FH's clock switch (4 MHz is S), else
 * the stored H/S. */
BOOL pccore_88_speed_input_standard(void) {
	if (pccore_88_clock != PCCORE_88_CLOCK_FOLLOW_HS) {
		return (pccore_88_clock == PCCORE_88_CLOCK_4MHZ) ? TRUE : FALSE;
	}
	return np2cfg.v1v2_standard ? TRUE : FALSE;
}

BOOL pccore_88_clock4(void) {
	return (sysportva.a & 0x20) ? FALSE : TRUE;
}

BOOL pccore_88_clock4_setting(void) {
	if ((np2cfg.n88_clock == PCCORE_88_CLOCK_FOLLOW_HS) ||
	    (np2cfg.n88_clock > PCCORE_88_CLOCK_8MHZ)) {
		return np2cfg.v1v2_standard ? TRUE : FALSE;
	}
	return (np2cfg.n88_clock == PCCORE_88_CLOCK_4MHZ) ? TRUE : FALSE;
}

/* Configured compatible clock, excluding CPU speed percent and host pace. */
UINT32 pccore_compat_cpu_clock(void) {
	return pccore_cpu_clock() / ((memoryva_88_mode && pccore_88_clock4() && !memoryva_pc8001) ? 2 : 1);
}

UINT64 pccore_compat_clocks(UINT32 clocks, BOOL native_wait) {
	UINT64 elapsed;

	if (native_wait) {
		/* Memory and I/O have already charged native machine-clock units. */
		return clocks;
	}
	elapsed = clockscale_apply(&pccore_compat_scale, clocks);
	if (memoryva_88_mode && pccore_88_clock4() && !memoryva_pc8001) {
		/* The PC-8001 family has no H/S input (M147). Two applications retain fractional carry without 32-bit doubling
		 * overflow, and leave V3's compatible instructions at their base rate. */
		elapsed += clockscale_apply(&pccore_compat_scale, clocks);
	}
	return elapsed;
}

// ---------------------------------------------------------------------------

void getbiospath(OEMCHAR *path, const OEMCHAR *fname, int maxlen) {
	const OEMCHAR *p;

	p = np2cfg.biospath;
	if (p[0]) {
		file_cpyname(path, p, maxlen);
		file_setseparator(path, maxlen);
		file_catname(path, fname, maxlen);
	} else {
		file_cpyname(path, file_getcd(fname), maxlen);
	}
}

// ----

static void pccore_set(void) {
	UINT8 model;
	UINT8 extsize;

	ZeroMemory(&pccore, sizeof(pccore));
	model = PCMODEL_VA1;

	/* The active tree has only PC-88VA models.  Unknown legacy values
	 * deliberately fall back to the VA2 configuration. */
	pccore.model_va = PCMODEL_VA2;
	if (!milstr_cmp(np2cfg.model, str_VA1)) {
		pccore.model_va = PCMODEL_VA1;
	}
	pccore.model = model;

	if (np2cfg.baseclock >= ((PCBASECLOCK40 + PCBASECLOCK25) / 2)) {
		pccore.baseclock = PCBASECLOCK40; // 4.0MHz
		pccore.cpumode = CPUMODE_BASE4MHZ;
	} else if (np2cfg.baseclock >= ((PCBASECLOCK25 + PCBASECLOCK20) / 2)) {
		pccore.baseclock = PCBASECLOCK25; // 2.5MHz
		pccore.cpumode = 0;
	} else {
		pccore.baseclock = PCBASECLOCK20; // 2.0MHz
		pccore.cpumode = CPUMODE_8MHZ;
	}
	pccore_clockrestore();

	// Configure VA expansion memory.
	extsize = 0;
	if (!(np2cfg.dipsw[2] & 0x80)) {
		extsize = min(np2cfg.EXTMEM, EMSIO_MAX_MEGABYTES);
	}
	pccore.extmem = extsize;
	CopyMemory(pccore.dipsw, np2cfg.dipsw, 3);

	// Select the installed sound board.
	pccore.sound = np2cfg.SOUND_SW;

	// Select other supported expansion-bus devices.
	pccore.device = 0;
	if (np2cfg.mpuenable) {
		pccore.device |= PCCBUS_MPU98;
	}
}

// --------------------------------------------------------------------------

static void sound_init(void) {
	UINT rate;

	rate = np2cfg.samplingrate;
	if ((rate != 11025) && (rate != 22050) && (rate != 44100)) {
		rate = 0;
	}
	sound_create(rate, np2cfg.delayms);
	fddmtrsnd_initialize(rate);
	beep_initialize(rate);
	pcg88_setvol(np2cfg.pcg_vol);
	if (np2cfg.beep_level <= 128) {
		beep_setlevel(np2cfg.beep_level);
	} else {
		beep_setvol(np2cfg.BEEP_VOL);
	}
	opngen_initialize(rate);
	opngen_setvol(np2cfg.vol_fm);
	psggen_initialize(rate);
	psggen_setvol(np2cfg.vol_ssg);
	rhythm_initialize(rate);
	rhythm_setvol(np2cfg.vol_rhythm);
	adpcm_initialize(rate);
	adpcm_setvol(np2cfg.vol_adpcm);
}

static void sound_term(void) {
	soundmng_stop();
	rhythm_deinitialize();
	beep_deinitialize();
	fddmtrsnd_deinitialize();
	sound_destroy();
}

void pccore_init(void) {
	I8087_CONFIG i8087_config;

	i8087_config.enabled = np2cfg.i8087_enable != 0;
	i8087_config.clock_hz = np2cfg.i8087_clock_hz;
	i8087_initialize(&i8087, &i8087_config);
	i8087_set_host_fpu(np2cfg.i8087_host_fpu != 0);
	CPU_INITIALIZE();

	// VA rendering owns its palette and raster conversion.
	maketextva_initialize();
	makesprva_initialize();
	makegrphva_initialize();
	subsystemmx_initialize();
	sxsi_initialize();

	font_initialize();
	font_load(np2cfg.fontfile, TRUE);
	fddfile_initialize();

	sound_init();

	rs232c_construct();
	mpu98ii_construct();
	cmt_initialize();

	iocore_create();
}

void pccore_term(void) {
	hostdrv_reset(0);
	sound_term();

	fdd_eject(0);
	fdd_eject(1);
	fdd_eject(2);
	fdd_eject(3);

	iocore_destroy();

	mpu98ii_destruct();
	rs232c_destruct();
	cmt_deinitialize();

	sxsi_trash();

	CPU_DEINITIALIZE();
}

void pccore_cfgupdate(void) {
	BOOL renewal;
	int i;

	renewal = FALSE;
	for (i = 0; i < 8; i++) {
		if (np2cfg.memsw[i] != mem[MEMX_MSW + i * 4]) {
			np2cfg.memsw[i] = mem[MEMX_MSW + i * 4];
			renewal = TRUE;
		}
	}
	{
		UINT8 val;

		val = keystat_getlockedkey();
		if (np2cfg.lockedkey != val) {
			np2cfg.lockedkey = val;
			renewal = TRUE;
		}
	}
	if (renewal) {
		sysmng_update(SYS_UPDATECFG);
	}
}

UINT64 pccore_guest_clock(void) {
	UINT32 current;

	current = CPU_CLOCK + (UINT32)(CPU_BASECLOCK - CPU_REMCLOCK);
	if (!pccore_guest_clock_valid) {
		pccore_guest_clock_valid = TRUE;
		pccore_guest_clock_last = current;
		return (UINT64)current;
	}
	if (current < pccore_guest_clock_last) {
		pccore_guest_clock_high += (UINT64)UINT32_MAX + 1u;
	}
	pccore_guest_clock_last = current;
	return pccore_guest_clock_high + (UINT64)current;
}

/* A SASI or SCSI hard disk (not a CD-ROM or MO) is attached. */
static BOOL pccore_fixed_disk_attached(void) {
	static const REG8 drives[] = {0x00, 0x01, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26};
	SXSIDEV sxsi;
	int i;

	for (i = 0; i < NELEMENTS(drives); i++) {
		sxsi = sxsi_getptr(drives[i]);
		if ((sxsi != NULL) && ((sxsi->type & SXSITYPE_DEVMASK) == SXSITYPE_HDD)) {
			return (TRUE);
		}
	}
	return (FALSE);
}

/* Only the initial firmware path from a full RAM-clearing reset can carry
 * a newly selected startup grant. No guest instruction can rearm it. */
static enum { HD_BOOT_NONE, HD_BOOT_RESET_VECTOR, HD_BOOT_IPL } hostdrv_cold_boot;

void pccore_reset(void) {
	int i;

	hostdrv_reset(0);
	vaeg_recording_native_session_before_reset();
	pccore_debug_resume = FALSE;
	pccore_guest_clock_high = 0;
	pccore_guest_clock_last = 0;
	pccore_guest_clock_valid = FALSE;
	pccore_mainram_reset();
	drawcount = 0;
	scrnmng_reset_metrics();
	soundmng_stop();
	if (soundrenewal) {
		soundrenewal = 0;
		sound_term();
		sound_init();
	}
	ZeroMemory(mem, 0x110000);
	ZeroMemory(memoryva_88_eram_extra, sizeof(memoryva_88_eram_extra));
	hostdrv_reset(1);
	ZeroMemory(mem + FONT_ADRS, 0x08000);

	// Copy configured memory-switch bytes into the VA work area.
	for (i = 0; i < 8; i++) {
		mem[0xa3fe2 + i * 4] = np2cfg.memsw[i];
	}

	/* Capture tape timing before the clock and event queue are reset. */
	cmt_reset();
	pccore_set();
	{
		I8087_CONFIG i8087_config;

		/* Configuration is intentionally applied only at machine reset. */
		i8087_config.enabled = np2cfg.i8087_enable != 0;
		i8087_config.clock_hz = np2cfg.i8087_clock_hz;
		i8087_apply_config(&i8087, &i8087_config);
	}
	sgp_configure_speed();
	bmsio_set();
	emjva_set();
	keystat_setlockedkey(np2cfg.lockedkey);
	nevent_allreset();

	// Reset the CPU after deriving the VA model and expansion-memory size.

	CPU_RESET();
	CPU_SETEXTSIZE((UINT32)pccore.extmem);

	// Open configured SASI and SCSI media.
	sxsi_open();
	if (sxsi_issasi()) {
		pccore.hddif |= PCHDD_SASI;
		TRACEOUT(("supported SASI"));
	}
	if (sxsi_isscsi()) {
		pccore.hddif |= PCHDD_SCSI;
		TRACEOUT(("supported SCSI"));
	}
	bkupmemva_sync_bootdisk(pccore_fixed_disk_attached());

	sound_changeclock();
	beep_changeclock();
	sound_reset();
	fddmtrsnd_bind();

	fddfile_reset2dmode();

	iocore_reset(); // Sound-board reset calls the native PIC interface.
	cbuscore_reset();
	fmboard_reset(pccore.sound);

	upd9002_memorymap_va();
	iocore_build();
	iocore_bind();
	cbuscore_bind();
	fmboard_bind();

	fddmtr_initialize();
	calendar_initialize();

	romva_initialize();
	/* M203: the clock flag IN 6Eh reports, after the machine hook latched
	 * the clock switch (the stored H/S on the VA and older models). */
	bkupmemva_sync_88speed(pccore_88_clock4());
	/* M147: the CPU clock follows the machine the hook applied (the PC-8001
	 * family at 4 MHz); pccore_set() ran before the machine was known. */
	pccore_clockrestore();
	/* Keep the FDD CPU in step with the final machine clock multiple. */
	subsystemmx_sync_clock();
	memctrlva_nmode_reset();
	va91_initialize();
	CS_BASE = 0xf0000;
	CPU_CS = 0xf000;
	CPU_IP = 0xfff0;
	hostdrv_cold_boot = HD_BOOT_RESET_VECTOR;
	n88boot_start(); /* M216: 88Behavior starts without the firmware */

	CPU_CLEARPREFETCH();
	sysmng_cpureset();

	timing_reset();
	soundmng_play();
}

static void drawscreenva(BOOL guest_boundary) {
	int y;
	BOOL text200;
	BOOL grph200;
	UINT16 lines;

	//	if (videova.grmode & 0x1000) {
	//		// SYNCEN: horizontal-sync output enable.
	tsp_updateclock();
	//	}

	if (!vaeg_recording_native_tap_requires_guest_composition(drawframe) &&
	    !(guest_boundary && vaeg_recording_native_session_is_active())) {
		maketextva_skip_frame();
		return;
	}

	lines = tsp.screenlines;
	if (n80_crtc_active()) {
		/* The independent route composes exactly the CRTC raster count:
		 * the double of the scanlines at the 15 kHz CRT (the interleave)
		 * and at the 24 kHz CRT when the device runs the 10-raster rows
		 * (the doubled presentation), and the plain 400 rasters when the
		 * device runs the 20-raster rows. The VA route keeps its own
		 * TSP-driven line count. */
		const unsigned crtcrasters = upd3301_rows(&n80_crtc) * upd3301_scanlines(&n80_crtc);
		lines =
		    (UINT16)(crtcrasters *
		             ((videova_hsyncmode() == VIDEOVA_24_8KHZ && !n80_crtc_lines_doubled()) ? 1
		                                                                                    : 2));
	} else if (videova_hsyncmode() != VIDEOVA_24_8KHZ) {
		lines *= 2;
	}
	if (lines > SURFACE_HEIGHT)
		lines = SURFACE_HEIGHT;

	if ((tsp.flag & TSP_F_LINESCHANGED) && (videova.grmode & 0x1000)) {
		// Apply a TSP line-count change only while SYNCEN is enabled.
		scrnmng_setheight(0, lines);
		tsp.flag &= ~TSP_F_LINESCHANGED;
	}

	maketextva_begin(&text200);
	makesprva_begin();
	makegrphva_begin(&grph200);
	{
	}
	if (tsp.screenlines != 0) {
		VIDEOVA_GRAPHICS_WINDOW window;

		videova_graphics_window(videova_hsyncmode(), videova.grmode, tsp.syncparam, &window);
		makegrphva_setwindow(&window);
	}
	scrndrawva_compose_begin();

	/* The independent-route machines at the 24 kHz CRT show the 200-line
	 * graphics frame interleaved (one lit raster, one blank raster per
	 * GVRAM line; the maintainer's real-machine report), exactly like the
	 * grph200 presentation below. */
	const BOOL n80_200line_24k =
	    n80_crtc_active() && (videova_hsyncmode() == VIDEOVA_24_8KHZ) && (videova.grmode & 0x0002);
	if (videova_hsyncmode() != VIDEOVA_24_8KHZ) {
		// 15.7 kHz output.
		switch (videova.grmode & 0x00c0) {
		case 0x00: // Non-interlaced mode 0.
		case 0x40: // Non-interlaced mode 1.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				// Even output raster.
				maketextva_raster();
				makesprva_raster();
				makegrphva_raster();
				scrndrawva_compose_raster();
				y++;
				// Odd output raster: a scanline gap as on a CRT, or the line
				// again as an LCD shows a 15 kHz signal (display setting).
				if (!np2cfg.monitor_15khz_fill) {
					maketextva_blankraster();
					makesprva_blankraster();
					makegrphva_blankraster();
				}
				scrndrawva_compose_raster();
				y++;
			}
			break;

		case 0x80: // Interlaced mode 0.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				// Even output raster.
				maketextva_raster();
				makesprva_raster();
				makegrphva_raster();
				scrndrawva_compose_raster();
				y++;
				// Odd output raster; reuse the previous raster where noted.
				if (text200) {
					// Reuse the previous output raster.
				} else {
					maketextva_raster();
				}
				scrndrawva_compose_raster();
				y++;
			}
			break;
		case 0xc0: // Interlaced mode 1.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				// Even output raster.
				maketextva_raster();
				makesprva_raster();
				makegrphva_raster();
				scrndrawva_compose_raster();
				y++;
				// Odd output raster.
				if (text200) {
					// Reuse the previous output raster.
				} else {
					maketextva_raster();
				}
				// Sprites are always 200-line and retain the previous output raster.
				if (grph200) {
					// Reuse the previous output raster.
				} else {
					makegrphva_raster();
				}
				scrndrawva_compose_raster();
				y++;
			}
			break;
		}
	} else {
		// 24.8 kHz output. The PC-8801-style V1/V2 display shows 200-line
		// graphics as non-interlaced mode 0 (odd rasters blank).
		WORD rsm = videova.grmode & 0x00c0;

		if (videova_8801_display() && (rsm == 0x40)) {
			rsm = 0x00;
		}
		switch (rsm) {
		case 0x00: // Non-interlaced mode 0.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				// Even output raster.
				maketextva_raster();
				makesprva_raster();
				makegrphva_raster();
				scrndrawva_compose_raster();
				y++;
				// Odd output raster.
				maketextva_raster();
				makesprva_raster();
				if (grph200 || n80_200line_24k) {
					makegrphva_blankraster();
				} else {
					makegrphva_raster();
				}
				scrndrawva_compose_raster();
				y++;
			}
			break;
		case 0x40: // Non-interlaced mode 1.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				// Even output raster.
				maketextva_raster();
				makesprva_raster();
				makegrphva_raster();
				scrndrawva_compose_raster();
				y++;
				// Odd output raster.
				maketextva_raster();
				makesprva_raster();
				if (n80_200line_24k) {
					/* The independent route interleaves the 200-line
					 * graphics (one lit, one blank raster). */
					makegrphva_blankraster();
				} else if (grph200) {
					// Reuse the previous output raster (the VA line doubling).
				} else {
					makegrphva_raster();
				}
				scrndrawva_compose_raster();
				y++;
			}
			break;
		case 0x80: // Interlaced mode 0.
		case 0xc0: // Interlaced mode 1.
			// This mode combination is prohibited.
			for (y = 0; y < lines /*SURFACE_HEIGHT*/;) {
				maketextva_blankraster();
				makesprva_blankraster();
				makegrphva_blankraster();
				scrndrawva_compose_raster();
				y++;
				scrndrawva_compose_raster();
				y++;
			}
			break;
		}
	}

	screenupdate |= 2; // The VA renderer currently implements full redraws only.

	if (screenupdate) {
		screenupdate = scrndrawva_draw((BYTE)(screenupdate & 2));
		drawcount++;
		if (guest_boundary &&
		    (vaeg_recording_native_tap_is_active() || (vaeg_recording_native_session_is_active() &&
		                                               !vaeg_recording_session_is_displayed()))) {
			VAEG_RECORDING_NATIVE_FRAME frame;
			VAEG_RECORDING_OSD_SNAPSHOT snapshot;
			VAEG_RECORDING_NATIVE_TAP_ERROR error;

			vaeg_recording_native_frame_initialize(&frame);
			if (scrnmng_capture_native_recording_frame_with_snapshot(&frame, &snapshot) !=
			    SUCCESS) {
				vaeg_recording_native_tap_fail(VAEG_RECORDING_NATIVE_TAP_ERROR_CAPTURE_FAILED);
			} else {
				error = vaeg_recording_native_session_submit_frame(
				    (UINT64)drawcount, pccore_guest_clock(),
				    scrnmng_native_recording_descriptor_generation(), &frame, &snapshot);
				if (error != VAEG_RECORDING_NATIVE_TAP_OK) {
					fprintf(stderr, "Native recording tap failed: %s\n",
					        vaeg_recording_native_tap_error_name(error));
				}
			}
			vaeg_recording_native_frame_destroy(&frame);
		}
	}
}

static void screendispva_setnevent() {
	nevent_set(NEVENT_FLAMES, tsp.dispclock, screenvsyncva, NEVENT_RELATIVE);
	nevent_set(NEVENT_FLAMES2, tsp.sysp4vsyncextension, sysp4vsyncend, NEVENT_RELATIVE);
}

// Begin the active-display period.
void screendispva(NEVENTITEM item) {
	/*
	PICITEM		pi;
*/
	tsp.vsync = 0;
	/*	Moved to sysp4vsyncstart.
	screendispflag = 0;
*/
	tsp_display_started();
	drawscreenva(TRUE);
	/*
	pi = &pic.pi[0];
	if (pi->irr & PIC_CRTV) {
		pi->irr &= ~PIC_CRTV;
	}
*/
	screendispva_setnevent();
}

// Begin the vertical-retrace period.
void screenvsyncva(NEVENTITEM item) {
	//	tsp.vsync = 0x20;
	tsp.vsync = 0x40;

	videova.blinkcnt++;
	if (--tsp.blinkcnt == 0) {
		tsp.blinkcnt = tsp.blink;
		tsp.blinkcnt2++;
	}
#if 0
	nevent_set(NEVENT_FLAMES, tsp.vsyncclock, screendispva, NEVENT_RELATIVE);
#else
	/*
	// Delay the interrupt by six clocks.
	// Software may observe VRTC at port 040H before the interrupt;
	// this ordering avoids a hang in Saishuu Heiki UPO.
	nevent_set(NEVENT_FLAMES, 6, screenvsyncva2, NEVENT_RELATIVE);
*/
	nevent_set(NEVENT_FLAMES, tsp.vsyncclock, screendispva, NEVENT_RELATIVE);
#endif
}

#if 1
/*
void screenvsyncva2(NEVENTITEM item) {
	pic_setirq(2);
	nevent_set(NEVENT_FLAMES, tsp.vsyncclock - 6, screendispva, NEVENT_RELATIVE);

}
*/
#endif

void sysp4vsyncint(NEVENTITEM item) {
	/* The independent uPD3301 raises VRTC from its own frame boundaries. */
	if (!n80_crtc_active()) {
		pic_setirq(2);
	}
}

void sysp4vsyncstart(NEVENTITEM item) {
	tsp.sysp4vsync = 0x20;
	keyboard_matrix_tick();

	// Delay the interrupt by six clocks.
	// Software may observe VRTC at port 040H before the interrupt;
	// this ordering avoids a hang in Saishuu Heiki UPO.
	nevent_set(NEVENT_FLAMES2, 6, sysp4vsyncint, NEVENT_RELATIVE);

	screendispflag = 0;
}

void sysp4vsyncend(NEVENTITEM item) {
	PICITEM pi;

	tsp.sysp4vsync = 0;

	pi = &pic.pi[0];
	if (pi->irr & PIC_CRTV) {
		pi->irr &= ~PIC_CRTV;
	}

	nevent_set(NEVENT_FLAMES2, tsp.sysp4dispclock, sysp4vsyncstart, NEVENT_RELATIVE);
}

// ---------------------------------------------------------------------------

//@@@@@@

// Debug breakpoints.
typedef struct {
	BOOL enabled;
	UINT16 seg;
	UINT16 off;
} BREAKADDR;

enum {
	BREAKADDR_MAX = 16,
};

BOOL stopexec = FALSE;      // Stop execution.
BOOL singlestep = FALSE;    // Execute one instruction.
BOOL breakpointflag = TRUE; //FALSE;				// Enable breakpoint checks.
BREAKADDR breakaddrx[BREAKADDR_MAX] = {
    // Debug breakpoints.
    {FALSE, 0xe000, 0x9213},
    {FALSE, 0xe000, 0xb577},
};

void pccore_debugmem(UINT32 op, UINT32 addr, UINT16 data) {
	/*
	int	x = 0;

    if (addr == 0x2d830+0xb955) {
		x=op+addr+data;
	}
*/
	(void)op;
	(void)addr;
	(void)data;
}

void pccore_debugint(UINT32 no) {
	if (no != 0x82 && !(no == 0x83 && CPU_AX == 0x2e00) && no != 0x96) {
		TRACEOUT((
		    "cpu: int 0x%02x %04x:%04x rom0=%02x AX=%04x BX=%04x CX=%04x DX=%04x SI=%04x DI=%04x BP=%04x SP=%04x DS=%04x ES=%04x SS=%04x",
		    no, CPU_CS, CPU_IP, memoryva.rom0_bank, CPU_AX, CPU_BX, CPU_CX, CPU_DX, CPU_SI, CPU_DI,
		    CPU_BP, CPU_SP, CPU_DS, CPU_ES, CPU_SS));
	}
	/*
	if (no == 0x8b && CPU_AH == 0x17) {
		int i;
		TRACEOUT(("Music BIOS (17h): CH=%x, DL=%x, ES:BP=%.4x:%.4x",CPU_CH, CPU_DL, CPU_ES, CPU_BP));
		for (i = 0; i < CPU_DL; i++) {
			TRACEOUT(("  %.2x",mem[(CPU_ES << 4) + CPU_BP + i]));
		}
	}
	*/
}

#if defined(TRACE)
static int resetcnt = 0;
static int execcnt = 0;
int piccnt = 0;
int tr = 0;
UINT cflg;
#endif

void pccore_postevent(UINT32 event) { // yet!

	(void)event;
}

static void pccore_process_cpu_reset_request(void) {
	if (CPU_RESETREQ) {
		CPU_RESETREQ = 0;
		hostdrv_cold_boot = HD_BOOT_NONE;
		hostdrv_reset(0);
		CPU_SHUT();
	}
}

static void pccore_hostdrv_bootstrap_entry(UINT32 address) {
	/* Reaching a firmware reset or boot entry is enough to revoke authority,
	 * not enough to prove that DOS and its resident references are gone. */
	const UINT32 ipl = pccore.model_va == PCMODEL_VA1 ? 0xf16a0 : 0xf1f90;
	if (address != 0xffff0 && address != ipl)
		return;
	if (pccore_main_cpu_is_upd780() || memoryva_88_mode ||
	    CPU_COMPAT_MODE != UPD9002_COMPAT_NATIVE) {
		hostdrv_cold_boot = HD_BOOT_NONE;
		return;
	}
	if (address == 0xffff0 && hostdrv_cold_boot == HD_BOOT_RESET_VECTOR) {
		hostdrv_cold_boot = HD_BOOT_IPL;
		return;
	}
	const BOOL initial_ipl = address == ipl && hostdrv_cold_boot == HD_BOOT_IPL;
	hostdrv_cold_boot = HD_BOOT_NONE;
	if (!initial_ipl)
		hostdrv_reset(0);
}

/* Machine clocks of the current event period already run when the slice
 * began. An event that shortens the period (nevent_forceexit, nevent_set)
 * lowers CPU_BASECLOCK and CPU_REMCLOCK together, so the clocks run are
 * CPU_BASECLOCK - CPU_REMCLOCK, never the drop of CPU_REMCLOCK alone. */
static SINT32 slice_start;

void pccore_slice_begin(void) {
	slice_start = CPU_BASECLOCK - CPU_REMCLOCK;
}

/* M180: machine clocks run since the device clocks were last advanced. */
SINT32 pccore_slice_elapsed(SINT32 remclock) {
	return (CPU_BASECLOCK - remclock) - slice_start;
}

#if defined(VAEG_UPD9002_M42_TESTING)
void upd9002_m42_process_cpu_reset_request(void) {
	pccore_process_cpu_reset_request();
}
#endif

void pccore_exec(BOOL draw) {
	UINT32 fetch_address;
	BOOL resumed = pccore_debug_resume;

	if (upd9002_diagnostic_pending() || upd9002_debug_event_pending()) {
		return;
	}
	if (pccore_debug_resume) {
		pccore_debug_resume = FALSE;
		goto debug_resume_cpu;
	}

	drawframe = draw;
	//	keystat_sync();
	soundmng_sync();
	mouseif_sync();

	screendispflag = 1;
	if (!nevent_iswork(NEVENT_FLAMES)) {
		screendispva_setnevent();
	}

	while (screendispflag) {
#if defined(TRACE)
		resetcnt++;
#endif
		pic_irq();
		pccore_process_cpu_reset_request();

		pccore_slice_begin();
		while (CPU_REMCLOCK > 0) {
		debug_resume_cpu:
			if (!resumed) {
				fetch_address = (CS_BASE + CPU_IP) & CPU_ADRSMASK;
				if (fetch_address >= 0xf0000 && fetch_address <= 0xfffff)
					pccore_hostdrv_bootstrap_entry(fetch_address);
				else if (fetch_address < 0xe0000 || fetch_address > 0xfffff)
					hostdrv_cold_boot = HD_BOOT_NONE;
			}
			resumed = FALSE;
			if (upd9002_debug_step_begin()) {
				pccore_debug_resume = TRUE;
				return;
			}
			const BOOL was_inhibited = CPU_INTERRUPT_SHADOW != UPD9002_SHADOW_NONE;
			upd9002_core_step();
			if (upd9002_diagnostic_pending()) {
				return;
			}
			subsystemmx_exec();
			sgp_step();
			/* If the protected instruction completed within the slice, offer
			 * the retained request before executing another instruction. At
			 * a slice boundary the outer loop arbitrates as usual. */
			if (was_inhibited && !CPU_INTERRUPT_SHADOW && CPU_REMCLOCK > 0) {
				pic_irq();
			}
		}
		/* The independent uPD3301 is clocked by consumed machine time; on the
		 * independent 8801/8001 family it owns the VRTC raise instead of the
		 * VA display event. Debug returns above freeze the device with the
		 * CPU, matching the single-stepping contract. */
		n80_crtc_advance_machine(pccore_slice_elapsed(CPU_REMCLOCK));

		nevent_progress();
	}
	mpu98ii_callback();
	diskdrv_callback();
	calendar_inc();
	sound_sync(); // happy!

	if (hardwarereset) {
		hardwarereset = FALSE;
		pccore_cfgupdate();
		pccore_reset();
	}

#if defined(TRACE)
	execcnt++;
	if (execcnt >= 60) {
		//		TRACEOUT(("resetcnt = %d / pic %d", resetcnt, piccnt));
		execcnt = 0;
		resetcnt = 0;
		piccnt = 0;
	}
#endif
}

void pccore_redraw(void) {
	BOOL saved_drawframe;

	saved_drawframe = drawframe;
	drawframe = TRUE;
	drawscreenva(FALSE);
	drawframe = saved_drawframe;
}
