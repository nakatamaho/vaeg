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
#include "compiler.h"
#include <errno.h>
#include <math.h>
#include <stddef.h>
#if defined(_WIN32)
#include <direct.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif
#include "selftest.h"
#include "codecnv.h"
#include "commng.h"
#include "machine/clockscale.h"
#include "bmsio.h"
#include "emsio.h"
#include "bkupmemva.h"
#include "romva.h"
#include "subsystemmx.h"
#include "io/subsystem.h"
#include "extrarom.h"
#include "dipsw.h"
#include "pcg88.h"
#include "io/n80_crtc.h"
#include "n80rom.h"
#include "memctrlva.h"
#include "np2info.h"
#include "cliopts.h"
#include "debug_harness.h"
#include "dosio.h"
#include "dropmedia.h"
#include "fddfile.h"
#include "fdd_d88.h"
#include "fdd_xdf.h"
#include "framedisp.h"
#include "hostfat.h"
#include "hostdrv_wire.h"
#include "io/hostdrv_lifecycle.h"
#if defined(VAEG_HOSTDRV_SESSION)
#include "hostdrv_session.h"
#endif
#include "hostfat_snapshot.h"
#include "hostfat_manager.h"
#include "ini.h"
#include "machine/pccore.h"
#include "cpu/upd9002/memory.h"
#include "cpucore.h"
#include "diagnostics/upd9002_debug.h"
#include "iocore.h"
#include "iocoreva.h"
#include "kbdmap.h"
#include "machine/keystat.h"
#include "kbdpaste.h"
#include "memoryva.h"
#include "gvramva.h"
#include "makegrphva.h"
#include "machine/timing.h"
#include "mousestate.h"
#include "newdisk.h"
#include "np2.h"
#include "pacing.h"
#include "sound.h"
#include "sndcsec.h"
#include "beep.h"
#include "cmt.h"
extern BEEPCFG beepcfg;
#include "fmboard.h"
#include "profile.h"
#include "romcheck.h"
#include "romankana.h"
#include "sgp.h"
#include "sxsi.h"
#include "scsiio.h"
#include "scsicmd.h"
#include "scrnmng.h"
#include "splash.h"
#include "gui/gui.h"
#include "scrndraw.h"
#include "scrndrawva.h"
#include "maketextva.h"
#include "sdrawva.h"
#include "makesprva.h"
#include "va91.h"
#include "soundmng.h"
#include "soundopts.h"
#include "strres.h"
#include "taskmng.h"
#include "viewport.h"
#include "frontpanel.h"
#include "machine_status.h"
#include "printer_pdf.h"
#include "ymfmbridge.h"
#if defined(VAEG_UPD9002_M42_TESTING)
#include "tests/upd9002/direct_harness.h"
#include "tests/upd9002/fixtures.h"
#endif
#if defined(VAEG_UPD9002_M44_TESTING)
#include "tests/upd9002/state_scenario.h"
#include "tests/upd9002/statsave_boundary.h"
#endif
#if defined(VAEG_UPD9002_M46_TESTING)
#include "tests/upd9002/dispatch_normalization.h"
#endif
#include "io/upd9002_regs.h"
#if defined(VAEG_UPD780_INTEGRATION_TESTING)
#include "tests/upd780/subsystem_integration.h"
#endif

static int fail(const char *name, const char *detail) {
	fprintf(stderr, "selftest: %s failed: %s\n", name, detail);
	return (FAILURE);
}

/* Reset selects 8214 mode; V3 software selects 8259 mode with port 158H
 * before it relies on the uPD8259 slave, as these V3 fixtures do. The
 * port handler's function is called directly so that the fixtures' CPU
 * clock snapshots do not include an extra bus cycle. */
static void selftest_select_8259_mode(void) {
	pic_select_8259_mode();
}

static int test_codecnv(void) {
	const char sjis_wave[] = {(char)0x81, (char)0x60, '\0'};
	UINT16 utf[4];
	char euc[8];
	char sjis[8];

	ZeroMemory(utf, sizeof(utf));
	codecnv_sjis2utf(utf, NELEMENTS(utf), sjis_wave, sizeof(sjis_wave));
	if ((utf[0] != 0xff5e) || (utf[1] != 0)) {
		return (fail("codecnv", "CP932 wave-dash maps incorrectly"));
	}

	ZeroMemory(euc, sizeof(euc));
	ZeroMemory(sjis, sizeof(sjis));
	codecnv_sjis2euc(euc, sizeof(euc), sjis_wave, sizeof(sjis_wave));
	codecnv_euc2sjis(sjis, sizeof(sjis), euc, sizeof(euc));
	if ((memcmp(sjis, sjis_wave, 2) != 0) || (sjis[2] != '\0')) {
		return (fail("codecnv", "SJIS/EUC round-trip changed bytes"));
	}
	fprintf(stderr, "selftest: codecnv ok\n");
	return (SUCCESS);
}

static int test_romcheck(void) {
	static const char vector[] = "123456789";
	ROMCHECKSUM result;
	char sha1[41];

	romcheck_buffer(vector, sizeof(vector) - 1, &result);
	romcheck_sha1_string(result.sha1, sha1);
	if ((result.size != 9) || (result.crc32 != 0xcbf43926) ||
	    strcmp(sha1, "f7c3bc1d808e04732adf679965ccc34ca7ae3441")) {
		return (fail("romcheck", "CRC32/SHA-1 test vector failed"));
	}
	fprintf(stderr, "selftest: romcheck ok\n");
	return (SUCCESS);
}

static int test_cli_boot_model(void) {
	if ((np2_cli_boot_model("va") != str_VA1) || (np2_cli_boot_model("VA") != str_VA1) ||
	    (np2_cli_boot_model("va2") != str_VA2) || (np2_cli_boot_model("VA2") != str_VA2) ||
	    (np2_cli_boot_model("va1") != NULL) || (np2_cli_boot_model("va3") != NULL) ||
	    (np2_cli_boot_model("") != NULL) || (np2_cli_boot_model(NULL) != NULL)) {
		return (fail("CLI boot model", "model name parsing failed"));
	}
	fprintf(stderr, "selftest: CLI boot model ok\n");
	return (SUCCESS);
}

static int test_headless_audio_cli(void) {
	VAEG_CLI_OPTIONS options;
	char error[256];
	char *seed[] = {"vaeg", "--headless-input-script", "fixture.txt", "--headless-audio"};
	unsigned kind, audio, mute, order;
	/* Establish the passing context before testing removal of the script binding. */
	if (vaeg_cli_parse((int)NELEMENTS(seed), seed, &options, error, sizeof(error)) != SUCCESS ||
	    options.mute || !options.headless_audio)
		return fail("headless audio", "HEADLESS_AUDIO_SEED");
	for (kind = 0; kind < 3; kind++) {
		for (audio = 0; audio < 2; audio++) {
			for (mute = 0; mute < 2; mute++) {
				for (order = 0; order < 2; order++) {
					char *argv[12] = {"vaeg"};
					int argc = 1, result;
					if (kind != 0) {
						argv[argc++] = kind == 1 ? "--headless-input-script" : "--debug-script";
						argv[argc++] = "fixture.txt";
					}
					if (mute && !order)
						argv[argc++] = "--mute";
					if (audio)
						argv[argc++] = "--headless-audio";
					if (mute && order)
						argv[argc++] = "--mute";
					result = vaeg_cli_parse(argc, argv, &options, error, sizeof(error));
					if (audio && !kind) {
						if (result == SUCCESS || strcmp(error, "HEADLESS_AUDIO_REQUIRES_SCRIPT"))
							return fail("headless audio", "HEADLESS_AUDIO_CONTEXT");
					} else if (result != SUCCESS || options.headless_audio != audio ||
					           !!options.mute != !!(mute || (kind && !audio))) {
						return fail("headless audio", "HEADLESS_AUDIO_POLICY");
					}
				}
			}
		}
	}
	fprintf(stderr, "selftest: headless audio CLI 24 policy cases ok\n");
	return SUCCESS;
}

static int test_cli_options(void) {
	char *valid[] = {"vaeg",
	                 "--model",
	                 "VA",
	                 "--fmbackend",
	                 "NP2",
	                 "--fmsound",
	                 "OPNA",
	                 "--ymfm-fidelity",
	                 "MAXIMUM",
	                 "--samplerate",
	                 "44100",
	                 "--soundbuffer",
	                 "40",
	                 "--mute",
	                 "--fdd1",
	                 "boot.d88",
	                 "--fdd2",
	                 "none",
	                 "--sasi1",
	                 "disk.hdi",
	                 "--sasi2",
	                 "NONE",
	                 "--scsi0",
	                 "disk.hdd",
	                 "--scsi1",
	                 "none",
	                 "--scsi2",
	                 "none",
	                 "--scsi3",
	                 "none",
	                 "--scsi4",
	                 "none",
	                 "--scsi5",
	                 "none",
	                 "--scsi6",
	                 "disk6.hdi",
	                 "--hostfat-dir",
	                 "host-root",
	                 "--hostdrv-dir",
	                 "live-root",
	                 "--roms",
	                 "rom-root",
	                 "--cpumult",
	                 "32",
	                 "--sgp",
	                 "16",
	                 "--nowait",
	                 "--frameskip",
	                 "4",
	                 "--fullscreen",
	                 "--effect",
	                 "crt-lite",
	                 "--scaling",
	                 "fit-8dot",
	                 "--controller",
	                 "mouse",
	                 "--keyboard-layout",
	                 "custom",
	                 "--debug",
	                 "--fdctrace",
	                 "--pacelog",
	                 "--trace-cpu",
	                 "17",
	                 "--headless-input-script",
	                 "input.txt",
	                 "--debug-script",
	                 "debug.txt",
	                 "--debug-output-dir",
	                 "debug-output",
	                 "--screen-dump",
	                 "rendered.bmp",
	                 "--screenshot",
	                 "1800:frame.BMP",
	                 "--screenshot",
	                 "600:C:\\tmp\\frame.PNG",
	                 "--screen-tvram-dump",
	                 "tvram.bin",
	                 "--scsitrace-cmdreq-windows",
	                 "--scsitrace-jitter-seed",
	                 "1234",
	                 "--scsitrace-jitter-span",
	                 "200",
	                 "--cfg",
	                 "session.cfg",
	                 "--bkupmem",
	                 "session.bak",
	                 "--smoke"};
	char *positional[] = {"vaeg", "boot.d88"};
	char *invalid_model[] = {"vaeg", "--model", "va3"};
	char *invalid_backend[] = {"vaeg", "--fmbackend", "mame"};
	char *invalid_rate[] = {"vaeg", "--samplerate", "48000"};
	char *invalid_sgp[] = {"vaeg", "--sgp", "17"};
	char *invalid_scaling[] = {"vaeg", "--scaling", "nearest"};
	char *missing_value[] = {"vaeg", "--fdd1"};
	char *missing_config[] = {"vaeg", "--cfg"};
	char *disabled_persistence[] = {"vaeg", "--no-cfg", "--no-bkupmem"};
	char *config_conflict[] = {"vaeg", "--cfg", "test.cfg", "--no-cfg"};
	char *bkupmem_conflict[] = {"vaeg", "--bkupmem", "test.dat", "--no-bkupmem"};
	char *hostfat_disabled[] = {"vaeg", "--smoke"};
	char *invalid_screenshot_frame[] = {"vaeg", "--screenshot", "abc:a.png"};
	char *zero_screenshot_frame[] = {"vaeg", "--screenshot", "0:a.png"};
	char *negative_screenshot_frame[] = {"vaeg", "--screenshot", "-1:a.png"};
	char *empty_screenshot_path[] = {"vaeg", "--screenshot", "1:"};
	char *invalid_screenshot_format[] = {"vaeg", "--screenshot", "1:a.jpg"};
	char *device_files[] = {"vaeg",  "--printer-out", "printer.bin", "--printer-busy-frames",
	                        "42",    "--serial-in",   "rx.bin",      "--serial-out",
	                        "tx.bin"};
	char *empty_device_file[] = {"vaeg", "--printer-out", ""};
	char *missing_serial_file[] = {"vaeg", "--serial-in", "--serial-out", "tx.bin"};
	char *invalid_busy_frames[] = {"vaeg", "--printer-busy-frames", "-1"};
	char *aliased_files[] = {"vaeg", "--serial-in", "rx.bin", "--serial-out", "rx.bin"};
	VAEG_CLI_OPTIONS options;
	char error[256];

	if (vaeg_cli_parse((int)NELEMENTS(valid), valid, &options, error, sizeof(error)) != SUCCESS) {
		return (fail("CLI options", error));
	}
	if ((options.model != VAEG_CLI_MODEL_VA) || (options.fm_backend != VAEG_CLI_FM_BACKEND_NP2) ||
	    (options.fm_sound != VAEG_CLI_FM_SOUND_OPNA) ||
	    (options.ymfm_fidelity != VAEG_CLI_FIDELITY_MAXIMUM) || (options.sample_rate != 44100) ||
	    (options.sound_buffer != 40) || !options.mute ||
	    (options.fdd_mode[0] != VAEG_CLI_MEDIA_PATH) || strcmp(options.fdd_path[0], "boot.d88") ||
	    (options.fdd_mode[1] != VAEG_CLI_MEDIA_NONE) ||
	    (options.sasi_mode[0] != VAEG_CLI_MEDIA_PATH) || strcmp(options.sasi_path[0], "disk.hdi") ||
	    (options.sasi_mode[1] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[0] != VAEG_CLI_MEDIA_PATH) || strcmp(options.scsi_path[0], "disk.hdd") ||
	    (options.scsi_mode[1] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[2] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[3] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[4] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[5] != VAEG_CLI_MEDIA_NONE) ||
	    (options.scsi_mode[6] != VAEG_CLI_MEDIA_PATH) ||
	    strcmp(options.scsi_path[6], "disk6.hdi") || (options.hostfat_path == NULL) ||
	    strcmp(options.hostfat_path, "host-root") || !options.hostdrv_path ||
	    strcmp(options.hostdrv_path, "live-root") || (options.roms_path == NULL) ||
	    strcmp(options.roms_path, "rom-root") || (options.cpu_multiplier != 32) ||
	    (options.sgp_mode != VAEG_CLI_SGP_CUSTOM) || (options.sgp_multiplier != 16) ||
	    !options.nowait || (options.frame_skip != VAEG_CLI_FRAMESKIP_QUARTER) ||
	    (options.display_mode != VAEG_CLI_DISPLAY_FULLSCREEN) ||
	    (options.effect != VAEG_CLI_EFFECT_CRT_LITE) ||
	    (options.scaling != VAEG_CLI_SCALING_FIT_8DOT) ||
	    (options.controller != VAEG_CLI_CONTROLLER_MOUSE) ||
	    (options.keyboard_layout != VAEG_CLI_KEYBOARD_CUSTOM) || (options.trace_cpu != 17) ||
	    (options.headless_input_script == NULL) ||
	    strcmp(options.headless_input_script, "input.txt") || (options.debug_script == NULL) ||
	    strcmp(options.debug_script, "debug.txt") || (options.debug_output_dir == NULL) ||
	    strcmp(options.debug_output_dir, "debug-output") || (options.screen_dump_path == NULL) ||
	    strcmp(options.screen_dump_path, "rendered.bmp") || (options.screenshot_count != 2) ||
	    (options.screenshot_requests[0].frame != 1800) ||
	    strcmp(options.screenshot_requests[0].path, "frame.BMP") ||
	    (options.screenshot_requests[0].format != VAEG_SCREENSHOT_FORMAT_BMP) ||
	    (options.screenshot_requests[1].frame != 600) ||
	    strcmp(options.screenshot_requests[1].path, "C:\\tmp\\frame.PNG") ||
	    (options.screenshot_requests[1].format != VAEG_SCREENSHOT_FORMAT_PNG) ||
	    (options.screen_tvram_dump_path == NULL) ||
	    strcmp(options.screen_tvram_dump_path, "tvram.bin") || (options.config_path == NULL) ||
	    strcmp(options.config_path, "session.cfg") || (options.bkupmem_path == NULL) ||
	    strcmp(options.bkupmem_path, "session.bak") || !options.debug || !options.fdctrace ||
	    !options.pacelog || !options.scsitrace_cmdreq_windows || !options.scsitrace_jitter ||
	    (options.scsitrace_jitter_seed != 1234) || (options.scsitrace_jitter_span != 200) ||
	    !options.smoke) {
		return (fail("CLI options", "accepted values were parsed incorrectly"));
	}
	if ((vaeg_cli_parse((int)NELEMENTS(hostfat_disabled), hostfat_disabled, &options, error,
	                    sizeof(error)) != SUCCESS) ||
	    options.hostfat_path || options.hostdrv_path || options.scsitrace_cmdreq_windows) {
		return (fail("CLI options", "host-folder option was not disabled by default"));
	}
	if ((vaeg_cli_parse((int)NELEMENTS(disabled_persistence), disabled_persistence, &options, error,
	                    sizeof(error)) != SUCCESS) ||
	    !options.no_config || !options.no_bkupmem || (options.config_path != NULL) ||
	    (options.bkupmem_path != NULL)) {
		return (fail("CLI options", "persistence disable flags were parsed incorrectly"));
	}
	if ((vaeg_cli_parse((int)NELEMENTS(positional), positional, &options, error, sizeof(error)) ==
	     SUCCESS) ||
	    (strstr(error, "positional FDD arguments were removed") == NULL) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_model), invalid_model, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_backend), invalid_backend, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_rate), invalid_rate, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_sgp), invalid_sgp, &options, error, sizeof(error)) ==
	     SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_scaling), invalid_scaling, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(missing_value), missing_value, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(missing_config), missing_config, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(config_conflict), config_conflict, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(bkupmem_conflict), bkupmem_conflict, &options, error,
	                    sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_screenshot_frame), invalid_screenshot_frame,
	                    &options, error, sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(zero_screenshot_frame), zero_screenshot_frame, &options,
	                    error, sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(negative_screenshot_frame), negative_screenshot_frame,
	                    &options, error, sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(empty_screenshot_path), empty_screenshot_path, &options,
	                    error, sizeof(error)) == SUCCESS) ||
	    (vaeg_cli_parse((int)NELEMENTS(invalid_screenshot_format), invalid_screenshot_format,
	                    &options, error, sizeof(error)) == SUCCESS)) {
		return (fail("CLI options", "invalid input was accepted"));
	}
	if (vaeg_cli_parse((int)NELEMENTS(device_files), device_files, &options, error,
	                   sizeof(error)) != SUCCESS ||
	    options.printer_out == NULL || strcmp(options.printer_out, "printer.bin") ||
	    options.printer_busy_frames != 42 || options.serial_in == NULL ||
	    strcmp(options.serial_in, "rx.bin") || options.serial_out == NULL ||
	    strcmp(options.serial_out, "tx.bin")) {
		return fail("CLI options", "device file options were not parsed");
	}
	if (vaeg_cli_parse((int)NELEMENTS(empty_device_file), empty_device_file, &options, error,
	                   sizeof(error)) == SUCCESS ||
	    vaeg_cli_parse((int)NELEMENTS(missing_serial_file), missing_serial_file, &options, error,
	                   sizeof(error)) == SUCCESS ||
	    vaeg_cli_parse((int)NELEMENTS(invalid_busy_frames), invalid_busy_frames, &options, error,
	                   sizeof(error)) == SUCCESS ||
	    vaeg_cli_parse((int)NELEMENTS(aliased_files), aliased_files, &options, error,
	                   sizeof(error)) == SUCCESS) {
		return fail("CLI options", "invalid device file options were accepted");
	}
	fprintf(stderr, "selftest: CLI options ok\n");
	return (SUCCESS);
}

typedef struct {
	UINT32 frames[8];
	const char *paths[8];
	UINT count;
} SCREENSHOT_TEST_CAPTURE;

static BOOL test_screenshot_capture(UINT32 frame, const VAEG_SCREENSHOT_REQUEST *request,
                                    void *opaque) {
	SCREENSHOT_TEST_CAPTURE *capture = (SCREENSHOT_TEST_CAPTURE *)opaque;

	if ((capture == NULL) || (request == NULL) || (capture->count >= NELEMENTS(capture->frames))) {
		return FAILURE;
	}
	capture->frames[capture->count] = frame;
	capture->paths[capture->count] = request->path;
	capture->count++;
	return SUCCESS;
}

static int test_screenshot_scheduler(void) {
	VAEG_SCREENSHOT_REQUEST requests[] = {
	    {11, "eleven.png", VAEG_SCREENSHOT_FORMAT_PNG},
	    {3, "three.bmp", VAEG_SCREENSHOT_FORMAT_BMP},
	    {7, "seven-a.bmp", VAEG_SCREENSHOT_FORMAT_BMP},
	    {7, "seven-b.bmp", VAEG_SCREENSHOT_FORMAT_BMP},
	};
	VAEG_SCREENSHOT_SCHEDULER scheduler;
	SCREENSHOT_TEST_CAPTURE capture;
	char *expected_paths[] = {"three.bmp", "seven-a.bmp", "seven-b.bmp", "eleven.png"};
	UINT i;

	ZeroMemory(&capture, sizeof(capture));
	vaeg_screenshot_scheduler_init(&scheduler, requests, NELEMENTS(requests));
	if (!vaeg_screenshot_scheduler_wants_frame(&scheduler, 3) ||
	    (vaeg_screenshot_scheduler_after_frame(&scheduler, 3, test_screenshot_capture, &capture) !=
	     SUCCESS) ||
	    !vaeg_screenshot_scheduler_wants_frame(&scheduler, 7) ||
	    (vaeg_screenshot_scheduler_after_frame(&scheduler, 7, test_screenshot_capture, &capture) !=
	     SUCCESS) ||
	    !vaeg_screenshot_scheduler_wants_frame(&scheduler, 11) ||
	    (vaeg_screenshot_scheduler_after_frame(&scheduler, 11, test_screenshot_capture, &capture) !=
	     SUCCESS) ||
	    !vaeg_screenshot_scheduler_done(&scheduler) || (capture.count != 4)) {
		return (fail("screenshot scheduler", "frame ordering or completion failed"));
	}
	for (i = 0; i < capture.count; i++) {
		if ((capture.frames[i] != ((i == 0)  ? 3
		                           : (i < 3) ? 7
		                                     : 11)) ||
		    strcmp(capture.paths[i], expected_paths[i])) {
			return (fail("screenshot scheduler", "capture order was not stable"));
		}
	}
	ZeroMemory(&capture, sizeof(capture));
	vaeg_screenshot_scheduler_init(&scheduler, requests, NELEMENTS(requests));
	if (vaeg_screenshot_scheduler_after_frame(&scheduler, 4, test_screenshot_capture, &capture) ==
	    SUCCESS) {
		return (fail("screenshot scheduler", "missed frame was accepted"));
	}
	fprintf(stderr, "selftest: screenshot scheduler ok\n");
	return (SUCCESS);
}

static void hostfat_send_string(const char *value) {
	while (*value != '\0') {
		iocore_out8(0x07ef, (REG8)*value++);
	}
}

static void hostfat_send_string_generic(const char *value) {
	while (*value != '\0') {
		iocore_out8(0x07ef, (REG8)*value++);
	}
}

static void hostfat_send_far_pointer(UINT32 value) {
	int index;

	for (index = 0; index < 4; index++) {
		iocore_out8(0x07ed, (REG8)value);
		value >>= 8;
	}
}

static void hostdrv_test_command(const char *text) {
	iocore_out8(0x07ef, 0);
	hostfat_send_string(text);
}

static uint32_t hostdrv_test_reply(void) {
	uint32_t word = 0;
	unsigned i;
	for (i = 0; i < 4; ++i) {
		word |= (uint32_t)iocore_inp8(0x07ed) << (8 * i);
	}
	return word;
}

static BOOL hostdrv_test_string(const char *text) {
	do {
		if (iocore_inp8(0x07ef) != (UINT8)*text) {
			return FALSE;
		}
	} while (*text++);
	return TRUE;
}

static unsigned hostdrv_test_dispatch(void *context, const uint8_t request[HD_PACKET],
                                      uint8_t reply[HD_PACKET]) {
	unsigned *calls = context;
	++*calls;
	if (request[HD_OPCODE] != HD_QUERY) {
		return HD_BAD_PACKET;
	}
	hostdrv_response_init(reply, request, 0);
	hostdrv_put32(reply + HD_GENERATION, 1);
	hostdrv_put16(reply + HD_CAPS, 1);
	return HD_COMPLETED;
}

static int test_hostdrv_transport(void) {
	const uint32_t address = 0x10000;
	const uint32_t pointer = 0x10000000;
	const UINT8 saved_88 = memoryva_88_mode;
	const UINT8 saved_compat = CPU_COMPAT_MODE;
	const SINT32 saved_clock = CPU_REMCLOCK;
	uint8_t saved[HD_PACKET];
	uint8_t request[HD_PACKET] = {0};
	unsigned calls = 0;
	uint32_t reply;
	const char *error = "HD_PORT_SETUP";

	memcpy(saved, mem + address, HD_PACKET);
	memcpy(request, "HDR1", 4);
	request[HD_VERSION] = 1;
	hostdrv_put16(request + HD_SEQUENCE, 0xab12);
	memcpy(mem + address, request, HD_PACKET);
	iocore_create();
	if (iocore_build() != SUCCESS) {
		goto cleanup;
	}
	np2sysp_reset();
	np2sysp_bind();
	iocore_bind();
	memoryva_88_mode = 0;
	CPU_COMPAT_MODE = UPD9002_COMPAT_NATIVE;

	error = "HD_PORT_DEFAULT_ENABLED";
	hostdrv_test_command("NP2");
	if (!hostdrv_test_string("NP2")) {
		goto cleanup;
	}
	hostdrv_test_command("hostdrv?1");
	if (!hostdrv_test_string("")) {
		goto cleanup;
	}
	hostfat_send_far_pointer(pointer);
	hostdrv_test_command("hostdrv!1");
	if (hostdrv_test_reply() != (HD_REPLY_BASE | HD_DISABLED) ||
	    memcmp(mem + address, request, HD_PACKET)) {
		goto cleanup;
	}

	/* No guest CPU or other writer is running in this synthetic fixture. */
	hostdrv_bind_exclusive_transport(hostdrv_test_dispatch, &calls);
	error = "HD_PORT_DISCOVERY";
	hostdrv_test_command("hostdrv?1");
	if (!hostdrv_test_string("HDR1")) {
		goto cleanup;
	}
	error = "HD_PORT_QUERY";
	hostfat_send_far_pointer(pointer);
	hostdrv_test_command("hostdrv!1");
	reply = hostdrv_test_reply();
	if (!hostdrv_response_valid(reply, request, mem + address) || calls != 1) {
		goto cleanup;
	}

	error = "HD_PORT_STALE_SUCCESS";
	memcpy(mem + address, request, HD_PACKET);
	hostdrv_test_command("hostdrv!2");
	reply = hostdrv_test_reply();
	if (reply != (HD_REPLY_BASE | HD_COMPLETED) ||
	    hostdrv_response_valid(reply, request, mem + address) || calls != 1) {
		goto cleanup;
	}

	error = "HD_PORT_A20_ALIAS";
	hostfat_send_far_pointer(UINT32_C(0xffff0010));
	hostdrv_test_command("hostdrv!1");
	if (hostdrv_test_reply() != (HD_REPLY_BASE | HD_BAD_RANGE) || calls != 1 ||
	    memcmp(mem + address, request, HD_PACKET)) {
		goto cleanup;
	}

	error = "HD_PORT_COMPAT_ENABLED";
	CPU_COMPAT_MODE = UPD9002_COMPAT_UPD70008;
	hostdrv_test_command("hostdrv?1");
	if (!hostdrv_test_string("")) {
		goto cleanup;
	}
	hostfat_send_far_pointer(pointer);
	hostdrv_test_command("hostdrv!1");
	if (hostdrv_test_reply() != (HD_REPLY_BASE | HD_DISABLED) || calls != 1 ||
	    memcmp(mem + address, request, HD_PACKET)) {
		goto cleanup;
	}
	error = NULL;

cleanup:
	hostdrv_bind_exclusive_transport(NULL, NULL);
	iocore_destroy();
	np2sysp_reset();
	CPU_REMCLOCK = saved_clock;
	CPU_COMPAT_MODE = saved_compat;
	memoryva_88_mode = saved_88;
	memcpy(mem + address, saved, HD_PACKET);
	return error ? fail("HOSTDRV transport", error) : SUCCESS;
}

static int test_hostfat_transport(void) {
	BYTE *image;
	BYTE packet[22];
	BYTE saved_packet[sizeof(packet)];
	BYTE saved_destination[HOSTFAT_SECTOR_SIZE];
	BYTE unchanged[HOSTFAT_SECTOR_SIZE];
	UINT32 request_pointer;
	UINT32 packet_address;
	UINT32 destination_address;
	UINT8 result;
	SINT32 saved_remclock;
	int index;
	int status;

	image = (BYTE *)_MALLOC(HOSTFAT_IMAGE_SIZE, "hostfat-selftest-image");
	if (image == NULL) {
		return (fail("HOSTFAT transport", "image allocation failed"));
	}
	ZeroMemory(image, HOSTFAT_IMAGE_SIZE);
	for (index = 0; index < HOSTFAT_SECTOR_SIZE; index++) {
		image[(3 * HOSTFAT_SECTOR_SIZE) + index] = (BYTE)(index ^ 0x5a);
	}
	if (hostfat_mount_image(image, HOSTFAT_IMAGE_SIZE) != SUCCESS) {
		_MFREE(image);
		return (fail("HOSTFAT transport", "image mount failed"));
	}
	_MFREE(image);

	packet_address = 0x01000;
	destination_address = 0x02000;
	request_pointer = 0x01000000;
	MEML_READ(packet_address, saved_packet, sizeof(saved_packet));
	MEML_READ(destination_address, saved_destination, sizeof(saved_destination));
	ZeroMemory(packet, sizeof(packet));
	packet[0] = sizeof(packet);
	packet[2] = 4;
	/* Reserved header bytes must not be mistaken for IBM packet fields. */
	for (index = 5; index < 13; index++) {
		packet[index] = (BYTE)(0xa0 + index);
	}
	STOREINTELWORD(packet + 14, 0);
	STOREINTELWORD(packet + 16, 0x0200);
	STOREINTELWORD(packet + 18, 1);
	STOREINTELWORD(packet + 20, 3);
	MEML_WRITE(packet_address, packet, sizeof(packet));
	FillMemory(unchanged, sizeof(unchanged), 0xa5);
	MEML_WRITE(destination_address, unchanged, sizeof(unchanged));

	status = FAILURE;
	saved_remclock = CPU_REMCLOCK;
	iocore_create();
	if (iocore_build() != SUCCESS) {
		goto transport_cleanup;
	}
	np2sysp_reset();
	np2sysp_bind();
	iocore_bind();
	hostfat_send_string_generic("check_hostfat");
	if ((iocore_inp8(0x07ef) != 'H') || (iocore_inp8(0x07ef) != '1')) {
		goto transport_cleanup;
	}
	np2sysp_reset();
	hostfat_send_string("check_hostfat");
	if ((iocore_inp8(0x07ef) != 'H') || (iocore_inp8(0x07ef) != '1')) {
		goto transport_cleanup;
	}
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	result = iocore_inp8(0x07ed);
	if (result != HOSTFAT_RESULT_OK) {
		goto transport_cleanup;
	}
	for (index = 0; index < HOSTFAT_SECTOR_SIZE; index++) {
		if (upd9002_memoryread_nowait(destination_address + index) != (BYTE)(index ^ 0x5a)) {
			goto transport_cleanup;
		}
	}
	STOREINTELWORD(packet + 20, HOSTFAT_TOTAL_SECTORS);
	MEML_WRITE(packet_address, packet, sizeof(packet));
	MEML_WRITE(destination_address, unchanged, sizeof(unchanged));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	result = iocore_inp8(0x07ed);
	if (result != HOSTFAT_RESULT_RANGE) {
		goto transport_cleanup;
	}
	for (index = 0; index < HOSTFAT_SECTOR_SIZE; index++) {
		if (upd9002_memoryread_nowait(destination_address + index) != 0xa5) {
			goto transport_cleanup;
		}
	}
	packet[0] = sizeof(packet) - 1;
	STOREINTELWORD(packet + 20, 3);
	MEML_WRITE(packet_address, packet, sizeof(packet));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_BAD_REQUEST) {
		goto transport_cleanup;
	}
	packet[0] = sizeof(packet);
	packet[1] = 1;
	MEML_WRITE(packet_address, packet, sizeof(packet));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_BAD_REQUEST) {
		goto transport_cleanup;
	}
	packet[1] = 0;
	packet[2] = 5;
	MEML_WRITE(packet_address, packet, sizeof(packet));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_BAD_REQUEST) {
		goto transport_cleanup;
	}
	packet[2] = 4;
	STOREINTELWORD(packet + 18, 129);
	MEML_WRITE(packet_address, packet, sizeof(packet));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_RANGE) {
		goto transport_cleanup;
	}
	STOREINTELWORD(packet + 18, 1);
	STOREINTELWORD(packet + 14, 0);
	STOREINTELWORD(packet + 16, 0x9ff0);
	MEML_WRITE(packet_address, packet, sizeof(packet));
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_RANGE) {
		goto transport_cleanup;
	}
	for (index = 0; index < HOSTFAT_SECTOR_SIZE; index++) {
		if (upd9002_memoryread_nowait(destination_address + index) != 0xa5) {
			goto transport_cleanup;
		}
	}
	np2sysp_reset();
	if (!hostfat_is_mounted()) {
		goto transport_cleanup;
	}
	hostfat_unmount();
	hostfat_send_string("check_hostfat");
	if (iocore_inp8(0x07ef) != 0) {
		goto transport_cleanup;
	}
	hostfat_send_far_pointer(request_pointer);
	hostfat_send_string("read_hostfat1");
	if (iocore_inp8(0x07ed) != HOSTFAT_RESULT_NOT_MOUNTED) {
		goto transport_cleanup;
	}
	for (index = 0; index < HOSTFAT_SECTOR_SIZE; index++) {
		if (upd9002_memoryread_nowait(destination_address + index) != 0xa5) {
			goto transport_cleanup;
		}
	}
	status = SUCCESS;

transport_cleanup:
	iocore_destroy();
	CPU_REMCLOCK = saved_remclock;
	hostfat_unmount();
	MEML_WRITE(packet_address, saved_packet, sizeof(saved_packet));
	MEML_WRITE(destination_address, saved_destination, sizeof(saved_destination));
	if (status != SUCCESS) {
		return (fail("HOSTFAT transport", "VA 07EDH/07EFH read or atomic range rejection failed"));
	}
	fprintf(stderr, "selftest: HOSTFAT transport ok\n");
	return (SUCCESS);
}

static int test_hostfat_snapshot(void) {
	if ((hostfat_snapshot_selftest() != SUCCESS) || (hostfat_manager_selftest() != SUCCESS)) {
		return (fail("HOSTFAT snapshot",
		             "FAT generation, asynchronous commit, or rejection policy failed"));
	}
	fprintf(stderr, "selftest: HOSTFAT snapshot ok\n");
	return (SUCCESS);
}

static int test_va_tvram_window(void) {
	_MEMORYVA saved_memoryva;
	UINT8 saved_model_va;
	BYTE saved_bytes[4];
	BOOL saved_dirty;
	int result;

	saved_memoryva = memoryva;
	saved_model_va = pccore.model_va;
	saved_bytes[0] = textmem[0x0fffe];
	saved_bytes[1] = textmem[0x0ffff];
	saved_bytes[2] = textmem[0x10000];
	saved_bytes[3] = textmem[0x1fff0];
	saved_dirty = textmem_dirty;
	result = SUCCESS;

	memoryva.sysm_bank = 1;
	memoryva.dma_sysm_bank = 0;
	memoryva.dma_access = 0;
	pccore.model_va = PCMODEL_VA1;
	textmem[0x10000] = 0x5a;
	textmem[0x1fff0] = 0xa5;

	upd9002_memorywrite_va_w(0x0afffe, 0x1234);
	if (upd9002_memoryread_va_w(0x0afffe) != 0x1234) {
		result = fail("VA TVRAM", "valid word access failed");
	}
	upd9002_memorywrite_va_w(0x0affff, 0x5678);
	if ((upd9002_memoryread_va_w(0x0affff) != 0xff78) || (textmem[0x10000] != 0x5a)) {
		result = fail("VA TVRAM", "AFFFF boundary crossed into unused memory");
	}
	upd9002_memorywrite_va(0x0b0000, 0x6c);
	if ((upd9002_memoryread_va(0x0b0000) != 0xff) || (textmem[0x10000] != 0x5a)) {
		result = fail("VA TVRAM", "unused byte access did not use open bus");
	}
	upd9002_memorywrite_va_w(0x0bfff0, 0xabcd);
	if ((upd9002_memoryread_va_w(0x0bfff0) != 0xffff) || (textmem[0x1fff0] != 0xa5)) {
		result = fail("VA TVRAM", "B0000-DFFFF is not open bus");
	}

	pccore.model_va = PCMODEL_VA2;
	upd9002_memorywrite_va(0x0b0000, 0x6c);
	if ((upd9002_memoryread_va(0x0b0000) != 0x6c) || (textmem[0x10000] != 0x6c)) {
		result = fail("VA2 TVRAM", "legacy B0000 byte access was blocked");
	}
	upd9002_memorywrite_va_w(0x0bfff0, 0xabcd);
	if ((upd9002_memoryread_va_w(0x0bfff0) != 0xabcd) || (textmem[0x1fff0] != 0xcd)) {
		result = fail("VA2 TVRAM", "legacy B0000-DFFFF word access was blocked");
	}

	memoryva = saved_memoryva;
	pccore.model_va = saved_model_va;
	textmem[0x0fffe] = saved_bytes[0];
	textmem[0x0ffff] = saved_bytes[1];
	textmem[0x10000] = saved_bytes[2];
	textmem[0x1fff0] = saved_bytes[3];
	textmem_dirty = saved_dirty;
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: model-specific TVRAM window ok\n");
	}
	return (result);
}

static int test_hostdrv_native_ram_span(void) {
	const UINT16 saved_preference = np2cfg.main_ram;
	const UINT16 saved_active = (UINT16)(pccore_mainram_limit() / 1024);
	const _BMSIO saved_bmsio = bmsio;
	BYTE saved_backup[sizeof(backupmem)];
	const char *problem = NULL;

	CopyMemory(saved_backup, backupmem, sizeof(saved_backup));
	np2cfg.main_ram = 640;
	pccore_mainram_reset();
	bmsio.cfg.enabled = FALSE;
	bmsio.bank = 0;
	if (!memoryva_native_mainram_span(0x80000, 0x20000)) {
		problem = "HD_RAM_UNBOUND_BANK_ZERO";
		goto done;
	}
	bmsio.cfg.enabled = TRUE;
	if (!memoryva_native_mainram_span(0x80000, 0x20000)) {
		problem = "HD_RAM_BOUND_BANK_ZERO";
		goto done;
	}
	bmsio.bank = 1;
	if (memoryva_native_mainram_span(0x80000, 0x20000)) {
		problem = "HD_RAM_NONZERO_BANK";
		goto done;
	}
	bmsio.bank = 0;
	np2cfg.main_ram = 512;
	pccore_mainram_reset();
	if (memoryva_native_mainram_span(0x80000, 0x20000))
		problem = "HD_RAM_NOT_INSTALLED";

done:
	bmsio = saved_bmsio;
	np2cfg.main_ram = saved_active;
	pccore_mainram_reset();
	np2cfg.main_ram = saved_preference;
	CopyMemory(backupmem, saved_backup, sizeof(saved_backup));
	return problem ? fail("HOSTDRV native RAM span", problem) : SUCCESS;
}

static int test_va_bms_window(void) {
	_BMSIOCFG saved_bmsiocfg;
	_BMSIO saved_bmsio;
	_BMSIOWORK saved_bmsiowork;
	BYTE *retained_mem;
	BYTE saved_main[3];
	BOOL io_created;
	int result;

	saved_bmsiocfg = bmsiocfg;
	saved_bmsio = bmsio;
	saved_bmsiowork = bmsiowork;
	saved_main[0] = mem[0x080000];
	saved_main[1] = mem[0x09fffe];
	saved_main[2] = mem[0x09ffff];
	mem[0x080000] = 0xa1;
	mem[0x09fffe] = 0xb2;
	mem[0x09ffff] = 0xc3;
	ZeroMemory(&bmsio, sizeof(bmsio));
	ZeroMemory(&bmsiowork, sizeof(bmsiowork));
	io_created = FALSE;
	result = SUCCESS;

	bmsiocfg.enabled = FALSE;
	if ((BMSIO_DEFAULT_ENABLED != FALSE) || (BMSIO_PORT_DEFAULT != 0x01d0) ||
	    (BMSIO_PORT_COMPAT != 0x00ec) || (BMSIO_BANK_BYTES != 0x20000) ||
	    (BMSIO_DEFAULT_BANKS != 0x80) ||
	    (((UINT32)BMSIO_DEFAULT_BANKS * BMSIO_BANK_BYTES) != 0x01000000)) {
		result = fail("VA BMS", "unexpected default configuration");
		goto bms_test_cleanup;
	}
	bmsiocfg.port = BMSIO_PORT_DEFAULT;
	bmsiocfg.portmask = BMSIO_PORT_MASK;
	bmsiocfg.numbanks = BMSIO_DEFAULT_BANKS;
	bmsio_set();
	bmsio_reset();
	upd9002_memorywrite_va(0x080000, 0x12);
	upd9002_memorywrite_va_w(0x09fffe, 0x3456);
	if ((upd9002_memoryread_va(0x080000) != 0x12) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x3456) || (mem[0x080000] != 0x12) ||
	    (mem[0x09fffe] != 0x56) || (mem[0x09ffff] != 0x34) || (bmsiowork.bmsmem != NULL) ||
	    (bmsiowork.bmsmemsize != 0) || (bmsio.cfg.port != BMSIO_PORT_DEFAULT) ||
	    (bmsio.nomem != 0)) {
		result = fail("VA BMS", "disabled bank zero did not preserve main RAM");
		goto bms_test_cleanup;
	}

	bmsiocfg.enabled = TRUE;
	bmsiocfg.port = BMSIO_PORT_DEFAULT;
	bmsiocfg.numbanks = 2;
	bmsio_set();
	bmsio_reset();
	iocore_create();
	io_created = TRUE;
	if (iocore_build() != SUCCESS) {
		result = fail("VA BMS", "could not build selected-port I/O table");
		goto bms_test_cleanup;
	}
	bmsio_bind();
	iocore_out8(BMSIO_PORT_DEFAULT, 1);
	if ((bmsio.bank != 1) || (bmsio.nomem != 0) || (iocore_inp8(BMSIO_PORT_DEFAULT) != 1) ||
	    (iocore_inp8(BMSIO_PORT_COMPAT) != 0xff)) {
		result = fail("VA BMS", "native selection unexpectedly exposed another port");
		goto bms_test_cleanup;
	}
	iocore_destroy();
	iocore_create();
	if (iocore_build() != SUCCESS) {
		result = fail("VA BMS", "could not rebuild selected-port I/O table");
		goto bms_test_cleanup;
	}
	bmsiocfg.port = BMSIO_PORT_COMPAT;
	bmsio_set();
	bmsio_reset();
	bmsio_bind();
	iocore_out8(BMSIO_PORT_COMPAT, 2);
	if ((bmsio.bank != 2) || (bmsio.nomem != 0) || (iocore_inp8(BMSIO_PORT_COMPAT) != 2) ||
	    (iocore_inp8(BMSIO_PORT_DEFAULT) != 0xff)) {
		result = fail("VA BMS", "compatibility selection unexpectedly exposed another port");
		goto bms_test_cleanup;
	}
	iocore_destroy();
	io_created = FALSE;

	bmsiocfg.port = BMSIO_PORT_COMPAT;
	bmsio_set();
	bmsio_reset();
	if ((bmsiowork.bmsmem == NULL) || (bmsiowork.bmsmemsize != 0x40000) ||
	    (bmsio.cfg.enabled == FALSE) || (bmsio.cfg.port != BMSIO_PORT_COMPAT) ||
	    (bmsio.cfg.numbanks != 2) || (bmsio.bank != 0) || (bmsio.nomem != 0)) {
		result = fail("VA BMS", "enabled configuration was not applied");
		goto bms_test_cleanup;
	}
	ZeroMemory(bmsiowork.bmsmem, bmsiowork.bmsmemsize);
	if ((upd9002_memoryread_va(0x080000) != 0x12) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x3456) || (bmsiowork.bmsmem[0] != 0) ||
	    (LOADINTELWORD(bmsiowork.bmsmem + 0x1fffe) != 0) || (mem[0x080000] != 0x12) ||
	    (mem[0x09fffe] != 0x56) || (mem[0x09ffff] != 0x34)) {
		result = fail("VA BMS", "enabled bank zero did not preserve main RAM");
		goto bms_test_cleanup;
	}

	retained_mem = bmsiowork.bmsmem;
	bmsio_set();
	bmsio_reset();
	if ((bmsiowork.bmsmem != retained_mem) || (upd9002_memoryread_va(0x080000) != 0x12) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x3456)) {
		result = fail("VA BMS", "ordinary reset did not retain BMS contents");
		goto bms_test_cleanup;
	}

	bmsio.bank = 1;
	bmsio.nomem = 0;
	upd9002_memorywrite_va(0x080000, 0x78);
	upd9002_memorywrite_va_w(0x09fffe, 0x9abc);
	if ((upd9002_memoryread_va(0x080000) != 0x78) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x9abc) || (bmsiowork.bmsmem[0] != 0x78) ||
	    (LOADINTELWORD(bmsiowork.bmsmem + 0x1fffe) != 0x9abc) || (mem[0x080000] != 0x12) ||
	    (mem[0x09fffe] != 0x56) || (mem[0x09ffff] != 0x34)) {
		result = fail("VA BMS", "bank 1 access failed");
		goto bms_test_cleanup;
	}
	bmsio.bank = 0;
	if ((upd9002_memoryread_va(0x080000) != 0x12) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x3456)) {
		result = fail("VA BMS", "bank switch did not preserve bank 0");
		goto bms_test_cleanup;
	}

	bmsiocfg.enabled = FALSE;
	bmsio_set();
	bmsio_reset();
	if ((bmsiowork.bmsmem != NULL) || (bmsiowork.bmsmemsize != 0) || (bmsio.nomem != 0) ||
	    (upd9002_memoryread_va(0x080000) != 0x12) ||
	    (upd9002_memoryread_va_w(0x09fffe) != 0x3456) || (mem[0x080000] != 0x12) ||
	    (mem[0x09fffe] != 0x56) || (mem[0x09ffff] != 0x34)) {
		result = fail("VA BMS", "disable did not restore main RAM");
	}

bms_test_cleanup:
	if (io_created) {
		iocore_destroy();
	}
	if (bmsiowork.bmsmem != NULL) {
		_MFREE(bmsiowork.bmsmem);
	}
	bmsiocfg = saved_bmsiocfg;
	bmsio = saved_bmsio;
	bmsiowork = saved_bmsiowork;
	mem[0x080000] = saved_main[0];
	mem[0x09fffe] = saved_main[1];
	mem[0x09ffff] = saved_main[2];
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: VA BMS config/window lifecycle ok\n");
	}
	return (result);
}

static int test_va_ems_board(void) {
	_EMSIO saved_emsio;
	BYTE *saved_ems[4];
	BYTE *saved_extmem;
	UINT32 saved_extsize;
	UINT8 saved_pccore_extmem;
	SINT32 saved_remclock;
	BYTE saved_main;
	BYTE saved_high0;
	BYTE saved_high1;
	UINT8 saved_sysm_bank;
	UINT8 saved_dma_sysm_bank;
	UINT8 saved_dma_access;
	UINT8 bank_index;
	BYTE *page_ptr;
	BYTE saved_page;
	BYTE pattern;
	UINT32 page_addr;
	UINT32 page_count;
	UINT frame;
	UINT i;
	UINT page_port;
	UINT target;
	int result;

	saved_emsio = emsio;
	for (i = 0; i < 4; i++) {
		saved_ems[i] = CPU_EMSPTR[i];
	}
	saved_extmem = CPU_EXTMEM;
	saved_extsize = CPU_EXTMEMSIZE;
	saved_pccore_extmem = pccore.extmem;
	saved_remclock = CPU_REMCLOCK;
	saved_main = mem[0xc0000];
	saved_high0 = mem[0x100000];
	saved_high1 = mem[0x104000];
	saved_sysm_bank = memoryva.sysm_bank;
	saved_dma_sysm_bank = memoryva.dma_sysm_bank;
	saved_dma_access = memoryva.dma_access;
	/* The EMS board is in the bus slot: select it in the system memory area. */
	memoryva.sysm_bank = 0;
	memoryva.dma_sysm_bank = 0;
	memoryva.dma_access = 0;
	result = SUCCESS;
	iocore_create();
	if (iocore_build() != SUCCESS) {
		result = fail("VA EMS", "could not build isolated I/O tables");
		goto ems_test_cleanup;
	}

	if ((EMSIO_DEFAULT_MEGABYTES != 0) || (EMSIO_MIN_MEGABYTES != 1) ||
	    (EMSIO_MAX_MEGABYTES != 15)) {
		result = fail("VA EMS", "unexpected capacity bounds");
		goto ems_test_cleanup;
	}
	CPU_EXTMEM = NULL;
	CPU_EXTMEMSIZE = 0;
	CPU_SETEXTSIZE(EMSIO_MAX_MEGABYTES);
	if ((CPU_EXTMEM == NULL) || (CPU_EXTMEMSIZE != (EMSIO_MAX_MEGABYTES << 20))) {
		result = fail("VA EMS", "could not allocate isolated test memory");
		goto ems_test_cleanup;
	}

	pccore.extmem = 1;
	emsio_reset();
	emsio_bind();
	CPU_REMCLOCK = 0x100000;
	iocore_out8(0x08e9, 1);
	if ((iocore_inp8(0x08e9) != 0) || (emsio.target != 1)) {
		result = fail("VA EMS", "VA target register was not reachable");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e1, 0);
	upd9002_memorywrite_nowait(0x0c0000, 0x5a);
	if ((mem[0x100000] != 0x5a) || (emsio.addr[0] != 0x100000)) {
		result = fail("VA EMS", "first 16KB page did not map");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e1, 4);
	upd9002_memorywrite_nowait(0x0c0000, 0xa5);
	if ((mem[0x104000] != 0xa5) || (emsio.addr[0] != 0x104000) || (mem[0x100000] != 0x5a)) {
		result = fail("VA EMS", "page selection did not preserve distinct data");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e1, 0x10);
	upd9002_memorywrite_nowait(0x0c0000, 0x3c);
	if ((CPU_EXTMEM[0x10000] != 0x3c) || (emsio.addr[0] != 0x110000)) {
		result = fail("VA EMS", "page mapping failed above the 64KB boundary");
		goto ems_test_cleanup;
	}
	upd9002_memorywrite_nowait(0x0c0000, 0x96);
	if ((upd9002_memoryread_nowait(0x0c0000) != 0x96) || (CPU_EXTMEM[0x10000] != 0x96)) {
		result = fail("VA EMS", "native VA page-frame access did not map");
		goto ems_test_cleanup;
	}
	/* M146: TVRAM (1), GVRAM (4), kanji ROM #1 (8) and the dictionary ROM
	 * (C) keep C0000h in their own banks; only the bus slot (0) shows the
	 * frame. Byte and word accesses both. */
	for (bank_index = 0; bank_index < 4; bank_index++) {
		static const UINT8 banks[4] = {0x01, 0x04, 0x08, 0x0c};

		memoryva.sysm_bank = banks[bank_index];
		CPU_EXTMEM[0x10001] = 0x69;
		if ((upd9002_memoryread_nowait(0x0c0000) == 0x96) ||
		    (upd9002_memoryread_w(0x0c0000) == 0x6996)) {
			result = fail("VA EMS", "a non-bus-slot bank read the EMS page frame");
			goto ems_test_cleanup;
		}
		if (banks[bank_index] == 0x04) {
			upd9002_memorywrite_nowait(0x0c0000, 0x00);
			upd9002_memorywrite_w(0x0c0000, 0x0000);
		}
		if ((CPU_EXTMEM[0x10000] != 0x96) || (CPU_EXTMEM[0x10001] != 0x69)) {
			result = fail("VA EMS", "a non-bus-slot bank wrote the EMS page");
			goto ems_test_cleanup;
		}
	}
	memoryva.sysm_bank = 0;
	if ((upd9002_memoryread_nowait(0x0c0000) != 0x96) ||
	    (upd9002_memoryread_w(0x0c0000) != 0x6996)) {
		result = fail("VA EMS", "the bus slot lost the EMS page frame");
		goto ems_test_cleanup;
	}

	iocore_out8(0x08e9, 1);
	if (iocore_inp8(0x08e9) != 0) {
		result = fail("VA EMS", "native VA target register was not reachable");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e9, 2);
	if (iocore_inp8(0x08e9) != 0xff) {
		result = fail("VA EMS", "out-of-range target was accepted");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e1, 8);
	if (emsio.addr[0] != 0x110000) {
		result = fail("VA EMS", "out-of-range target changed the page frame");
		goto ems_test_cleanup;
	}
	iocore_out8(0x08e9, 0);
	iocore_out8(0x08e1, 0);
	if ((emsio.addr[0] != 0xc0000) || (CPU_EMSPTR[0] != mem + 0xc0000)) {
		result = fail("VA EMS", "target zero did not restore ordinary memory");
		goto ems_test_cleanup;
	}

	pccore.extmem = EMSIO_MAX_MEGABYTES;
	emsio_reset();
	emsio_bind();
	page_count = EMSIO_MAX_MEGABYTES << 6;
	for (i = 0; i < page_count; i++) {
		target = (i >> 6) + 1;
		frame = i & 3;
		page_port = 0x08e1 + (frame << 1);
		page_addr = (target << 20) + ((i & 0x3f) << 14);
		if (page_addr < USE_HIMEM) {
			page_ptr = mem + page_addr;
		} else {
			page_ptr = CPU_EXTMEM + page_addr - 0x100000;
		}
		iocore_out8(0x08e9, target);
		iocore_out8(page_port, (i & 0x3f) << 2);
		if ((iocore_inp8(0x08e9) != 0) || (emsio.addr[frame] != page_addr) ||
		    (CPU_EMSPTR[frame] != page_ptr)) {
			result = fail("VA EMS", "15MB page table did not map completely");
			goto ems_test_cleanup;
		}
		saved_page = *page_ptr;
		pattern = (BYTE)(i ^ (i >> 8) ^ 0xa5);
		if (pattern == saved_page) {
			pattern ^= 0xff;
		}
		upd9002_memorywrite_nowait(0x0c0000 + (frame << 14), pattern);
		if ((upd9002_memoryread_nowait(0x0c0000 + (frame << 14)) != pattern) ||
		    (*page_ptr != pattern)) {
			*page_ptr = saved_page;
			result = fail("VA EMS", "15MB native page-frame test failed");
			goto ems_test_cleanup;
		}
		upd9002_memorywrite_nowait(0x0c0000 + (frame << 14), saved_page);
		if (*page_ptr != saved_page) {
			result = fail("VA EMS", "15MB page test did not restore memory");
			goto ems_test_cleanup;
		}
	}

	pccore.extmem = 0;
	emsio_reset();
	emsio_bind();
	if ((emsio.maxmem != 0) || (emsio.target != 0) || (emsio.addr[0] != 0xc0000)) {
		result = fail("VA EMS", "disabled reset retained an EMS target");
	}

ems_test_cleanup:
	iocore_destroy();
	if (CPU_EXTMEM != saved_extmem) {
		if (CPU_EXTMEM != NULL) {
			_MFREE(CPU_EXTMEM);
		}
		CPU_EXTMEM = saved_extmem;
		CPU_EXTMEMSIZE = saved_extsize;
	}
	mem[0xc0000] = saved_main;
	pccore.extmem = saved_pccore_extmem;
	mem[0x100000] = saved_high0;
	mem[0x104000] = saved_high1;
	emsio = saved_emsio;
	for (i = 0; i < 4; i++) {
		CPU_EMSPTR[i] = saved_ems[i];
	}
	CPU_REMCLOCK = saved_remclock;
	memoryva.sysm_bank = saved_sysm_bank;
	memoryva.dma_sysm_bank = saved_dma_sysm_bank;
	memoryva.dma_access = saved_dma_access;
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: VA EMS board mapping/config lifecycle ok\n");
	}
	return (result);
}

typedef struct {
	UINT format;
	UINT8 d88_type;
	UINT8 cylinders;
	UINT8 heads;
	UINT8 sectors;
	UINT8 sector_n;
	UINT16 sector_size;
	UINT8 sectors_per_cluster;
	UINT8 media;
	UINT16 root_entries;
	UINT16 fat_sectors;
} SELFTESTFDDGEOMETRY;

static const SELFTESTFDDGEOMETRY selftest_fdd_geometry[] = {
    {NEWDISK_FDD_MSDOS_2HD, 0x20, 77, 2, 8, 3, 1024, 1, 0xfe, 192, 2},
    {NEWDISK_FDD_MSDOS_2DD, 0x10, 80, 2, 8, 2, 512, 2, 0xfb, 112, 2}};

/* M103j: unformatted 2DD 720 KB and 2D 320/360 KB D88 images: geometry,
 * E5h-filled sectors, no file system, accepted by the D88 loader; raw IMG
 * output refused. */
static int test_new_blank_fdd_images(void) {
	static const struct {
		UINT format;
		UINT8 d88_type;
		UINT cylinders;
		UINT sectors;
		UINT8 n;
		UINT size;
	} blank[] = {{NEWDISK_FDD_BLANK_2DD_720, 0x10, 80, 9, 2, 512},
	             {NEWDISK_FDD_BLANK_2D_320, 0x00, 40, 16, 1, 256},
	             {NEWDISK_FDD_BLANK_2D_360, 0x00, 40, 9, 2, 512},
	             {NEWDISK_FDD_BLANK_2HD_1200, 0x20, 77, 8, 3, 1024},
	             {NEWDISK_FDD_BLANK_2DD_640, 0x10, 80, 8, 2, 512}};
	_D88HEAD header;
	_D88SEC sector_header;
	_FDDFILE parsed;
	BYTE sector[1024];
	char path[MAX_PATH];
	const char *problem = NULL;
	FILEH fh;
	UINT i;
	UINT tracks;
	UINT32 expected;

	for (i = 0; (problem == NULL) && (i < NELEMENTS(blank)); i++) {
		SPRINTF(path, "vaeg-selftest-%lu-blank-%u.d88", (unsigned long)getpid(), blank[i].format);
		file_delete(path);
		tracks = blank[i].cylinders * 2;
		expected =
		    sizeof(header) + tracks * blank[i].sectors * (sizeof(sector_header) + blank[i].size);
		if (newdisk_fdd_msdos(path, blank[i].format) != SUCCESS) {
			problem = "blank D88 creation failed";
			break;
		}
		ZeroMemory(&parsed, sizeof(parsed));
		if ((fddd88_set(&parsed, path, 0) != SUCCESS) ||
		    newdisk_fdd_has_filesystem(blank[i].format)) {
			problem = "D88 loader rejected a blank image";
		}
		fh = file_open_rb(path);
		if ((problem == NULL) && (fh == FILEH_INVALID)) {
			problem = "blank D88 could not be opened";
		}
		if ((problem == NULL) &&
		    ((file_getsize(fh) != expected) ||
		     (file_read(fh, &header, sizeof(header)) != sizeof(header)) ||
		     (header.fd_type != blank[i].d88_type) ||
		     (LOADINTELDWORD(header.fd_size) != expected) ||
		     (LOADINTELDWORD(header.trackp[tracks - 1]) == 0) ||
		     (LOADINTELDWORD(header.trackp[tracks]) != 0) ||
		     (file_read(fh, &sector_header, sizeof(sector_header)) != sizeof(sector_header)) ||
		     (sector_header.r != 1) || (sector_header.n != blank[i].n) ||
		     (LOADINTELWORD(sector_header.sectors) != blank[i].sectors) ||
		     (LOADINTELWORD(sector_header.size) != blank[i].size) ||
		     (file_read(fh, sector, blank[i].size) != blank[i].size) || (sector[0] != 0xe5) ||
		     (sector[blank[i].size - 1] != 0xe5) || (sector[510 % blank[i].size] != 0xe5))) {
			problem = "blank D88 geometry or fill";
		}
		if (fh != FILEH_INVALID) {
			file_close(fh);
		}
		file_delete(path);
		SPRINTF(path, "vaeg-selftest-%lu-blank-%u.img", (unsigned long)getpid(), blank[i].format);
		file_delete(path);
		if ((problem == NULL) &&
		    (newdisk_fdd_msdos_ex(path, blank[i].format, NEWDISK_FDD_CONTAINER_RAW) != FAILURE)) {
			problem = "raw blank image was created";
		}
		file_delete(path);
	}
	if (problem != NULL) {
		return (fail("new blank fdd", problem));
	}
	fprintf(stderr, "selftest: new blank FDD images ok\n");
	return (SUCCESS);
}

static int test_new_fdd_image(void) {
	const SELFTESTFDDGEOMETRY *geometry;
	_D88HEAD header;
	_D88SEC sector_header;
	_FDDFILE parsed;
	BYTE sector[1024];
	char path[MAX_PATH];
	FILEH fh;
	UINT32 data_offset;
	UINT32 expected_size;
	UINT32 fat_sector;
	UINT32 total_sectors;
	UINT index;
	UINT tracks;
	int result;

	result = SUCCESS;
	for (index = 0; index < NELEMENTS(selftest_fdd_geometry); index++) {
		geometry = selftest_fdd_geometry + index;
		SPRINTF(path, "vaeg-selftest-%lu-fdd-%u.d88", (unsigned long)getpid(), geometry->format);
		file_delete(path);
		if (newdisk_fdd_msdos(path, geometry->format) != SUCCESS) {
			result = fail("new-fdd", "formatted D88 creation failed");
			break;
		}
		if (newdisk_fdd_msdos(path, geometry->format) != FAILURE) {
			result = fail("new-fdd", "existing image was overwritten");
			file_delete(path);
			break;
		}
		ZeroMemory(&parsed, sizeof(parsed));
		if ((fddd88_set(&parsed, path, 0) != SUCCESS) ||
		    (parsed.inf.d88.fdtype_major != (geometry->d88_type >> 4))) {
			result = fail("new-fdd", "active D88 loader rejected the image");
			file_delete(path);
			break;
		}
		fh = file_open_rb(path);
		if (fh == FILEH_INVALID) {
			result = fail("new-fdd", "created D88 could not be opened");
			file_delete(path);
			break;
		}
		total_sectors = geometry->cylinders * geometry->heads * geometry->sectors;
		tracks = geometry->cylinders * geometry->heads;
		expected_size =
		    sizeof(header) + total_sectors * (sizeof(sector_header) + geometry->sector_size);
		if ((file_getsize(fh) != expected_size) ||
		    (file_read(fh, &header, sizeof(header)) != sizeof(header)) ||
		    (header.fd_type != geometry->d88_type) ||
		    (LOADINTELDWORD(header.fd_size) != expected_size) ||
		    (LOADINTELDWORD(header.trackp[0]) != sizeof(header)) ||
		    (LOADINTELDWORD(header.trackp[tracks - 1]) !=
		     sizeof(header) + (tracks - 1) * geometry->sectors *
		                          (sizeof(sector_header) + geometry->sector_size)) ||
		    ((tracks < NELEMENTS(header.trackp)) && (LOADINTELDWORD(header.trackp[tracks]) != 0))) {
			result = fail("new-fdd", "D88 header or track table is invalid");
			file_close(fh);
			file_delete(path);
			break;
		}
		if ((file_read(fh, &sector_header, sizeof(sector_header)) != sizeof(sector_header)) ||
		    (file_read(fh, sector, geometry->sector_size) != geometry->sector_size) ||
		    (sector_header.c != 0) || (sector_header.h != 0) || (sector_header.r != 1) ||
		    (sector_header.n != geometry->sector_n) ||
		    (LOADINTELWORD(sector_header.sectors) != geometry->sectors) ||
		    (LOADINTELWORD(sector_header.size) != geometry->sector_size) ||
		    (LOADINTELWORD(sector + 11) != geometry->sector_size) ||
		    (sector[13] != geometry->sectors_per_cluster) || (LOADINTELWORD(sector + 14) != 1) ||
		    (sector[16] != 2) || (LOADINTELWORD(sector + 17) != geometry->root_entries) ||
		    (LOADINTELWORD(sector + 19) != total_sectors) || (sector[21] != geometry->media) ||
		    (LOADINTELWORD(sector + 22) != geometry->fat_sectors) ||
		    (LOADINTELWORD(sector + 24) != geometry->sectors) ||
		    (LOADINTELWORD(sector + 26) != geometry->heads) || (sector[510] != 0x55) ||
		    (sector[511] != 0xaa)) {
			result = fail("new-fdd", "D88 sector or FAT12 BPB is invalid");
			file_close(fh);
			file_delete(path);
			break;
		}
		fat_sector = 1 + geometry->fat_sectors;
		data_offset = sizeof(header) + fat_sector * (sizeof(sector_header) + geometry->sector_size);
		if ((file_seek(fh, data_offset + sizeof(sector_header), SEEK_SET) !=
		     (long)(data_offset + sizeof(sector_header))) ||
		    (file_read(fh, sector, 3) != 3) || (sector[0] != geometry->media) ||
		    (sector[1] != 0xff) || (sector[2] != 0xff)) {
			result = fail("new-fdd", "second FAT was not initialized");
			file_close(fh);
			file_delete(path);
			break;
		}
		file_close(fh);
		file_delete(path);

		SPRINTF(path, "vaeg-selftest-%lu-fdd-%u.img", (unsigned long)getpid(), geometry->format);
		file_delete(path);
		if (newdisk_fdd_msdos_ex(path, geometry->format, NEWDISK_FDD_CONTAINER_RAW) != SUCCESS) {
			result = fail("new-fdd", "formatted raw creation failed");
			break;
		}
		if (newdisk_fdd_msdos_ex(path, geometry->format, NEWDISK_FDD_CONTAINER_RAW) != FAILURE) {
			result = fail("new-fdd", "existing raw image was overwritten");
			file_delete(path);
			break;
		}
		ZeroMemory(&parsed, sizeof(parsed));
		if ((fddxdf_set(&parsed, path, 0) != SUCCESS) || (parsed.inf.xdf.headersize != 0) ||
		    (parsed.inf.xdf.tracks != tracks) || (parsed.inf.xdf.sectors != geometry->sectors) ||
		    (parsed.inf.xdf.n != geometry->sector_n) ||
		    (parsed.inf.xdf.disktype != (geometry->d88_type >> 4))) {
			result = fail("new-fdd", "active raw loader rejected the image");
			file_delete(path);
			break;
		}
		fh = file_open_rb(path);
		if (fh == FILEH_INVALID) {
			result = fail("new-fdd", "created raw image could not be opened");
			file_delete(path);
			break;
		}
		expected_size = total_sectors * geometry->sector_size;
		if ((file_getsize(fh) != expected_size) ||
		    (file_read(fh, sector, geometry->sector_size) != geometry->sector_size) ||
		    (LOADINTELWORD(sector + 11) != geometry->sector_size) ||
		    (sector[13] != geometry->sectors_per_cluster) ||
		    (LOADINTELWORD(sector + 17) != geometry->root_entries) ||
		    (LOADINTELWORD(sector + 19) != total_sectors) || (sector[21] != geometry->media) ||
		    (LOADINTELWORD(sector + 22) != geometry->fat_sectors) ||
		    (LOADINTELWORD(sector + 24) != geometry->sectors) ||
		    (LOADINTELWORD(sector + 26) != geometry->heads) || (sector[510] != 0x55) ||
		    (sector[511] != 0xaa)) {
			result = fail("new-fdd", "raw FAT12 BPB is invalid");
			file_close(fh);
			file_delete(path);
			break;
		}
		data_offset = fat_sector * geometry->sector_size;
		if ((file_seek(fh, data_offset, SEEK_SET) != (long)data_offset) ||
		    (file_read(fh, sector, 3) != 3) || (sector[0] != geometry->media) ||
		    (sector[1] != 0xff) || (sector[2] != 0xff)) {
			result = fail("new-fdd", "raw second FAT was not initialized");
			file_close(fh);
			file_delete(path);
			break;
		}
		file_close(fh);
		file_delete(path);
	}
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: formatted D88/raw images ok\n");
	}
	return (result);
}

typedef struct {
	const char *name;
	UINT8 d88_type;
	UINT8 cylinders;
	UINT8 sectors;
	UINT16 sector_size;
	UINT8 sector_n;
	UINT8 dskctl_2hd;
	UINT8 density_96;
	UINT8 clock_8mhz;
	UINT8 d88_track_stride;
} SELFTESTFDDPROFILE;

static const SELFTESTFDDPROFILE selftest_fdd_profiles[] = {
    {"2d-320", 0x00, 40, 8, 512, 2, 0, 0, 0, 2},
    {"2d-320-256-sector", 0x00, 40, 16, 256, 1, 0, 0, 0, 2},
    {"2d-360", 0x00, 40, 9, 512, 2, 0, 0, 0, 2},
    {"2d-320-double-step", 0x00, 40, 8, 512, 2, 0, 0, 0, 4},
    {"2dd-640", 0x10, 80, 8, 512, 2, 0, 1, 0, 2},
    {"2dd-720", 0x10, 80, 9, 512, 2, 0, 1, 0, 2},
    {"2hc-1200", 0x20, 80, 15, 512, 2, 1, 1, 1, 2},
    {"2hd-1232", 0x20, 77, 8, 1024, 3, 1, 1, 1, 2}};

/* M183: one byte of a nominal 360-rpm track, 500 kbit/s (2HD) or 300 kbit/s
 * MFM; the gaps are timed by the rotation. */
static SINT32 selftest_fdc_profile_interval(const SELFTESTFDDPROFILE *profile) {
	const int track_length = profile->dskctl_2hd ? 10416 : 6250;

	return (SINT32)((UINT64)pccore.realclock * 60 / 360 / track_length);
}

static BYTE selftest_fdd_profile_byte(UINT track, UINT sector, UINT offset) {
	return (BYTE)(0x5b + track * 31 + sector * 17 + offset * 13);
}

static BOOL selftest_fdd_create_profile(const char *path, const SELFTESTFDDPROFILE *profile) {
	_D88HEAD header;
	_D88SEC sector_header;
	BYTE data[1024];
	FILEH fh;
	UINT32 offset;
	UINT track;
	UINT sector;
	UINT index;
	UINT track_count;

	ZeroMemory(&header, sizeof(header));
	CopyMemory(header.fd_name, "VAEG test FDD", 13);
	header.fd_type = profile->d88_type;
	track_count = profile->cylinders * 2;
	offset = sizeof(header);
	for (track = 0; track < track_count; track++) {
		const UINT table_track = ((track >> 1) * profile->d88_track_stride) | (track & 1);
		STOREINTELDWORD(header.trackp[table_track], offset);
		offset += profile->sectors * (sizeof(sector_header) + profile->sector_size);
	}
	STOREINTELDWORD(header.fd_size, offset);

	fh = file_create(path);
	if (fh == FILEH_INVALID) {
		return (FAILURE);
	}
	if (file_write(fh, &header, sizeof(header)) != sizeof(header)) {
		file_close(fh);
		return (FAILURE);
	}
	for (track = 0; track < track_count; track++) {
		for (sector = 1; sector <= profile->sectors; sector++) {
			ZeroMemory(&sector_header, sizeof(sector_header));
			sector_header.c = (BYTE)(track >> 1);
			sector_header.h = (BYTE)(track & 1);
			sector_header.r = (BYTE)sector;
			sector_header.n = profile->sector_n;
			STOREINTELWORD(sector_header.sectors, profile->sectors);
			/* Match the controller's MFM lookup convention used by newdisk.c. */
			sector_header.mfm_flg = 0x00;
			STOREINTELWORD(sector_header.size, profile->sector_size);
			if (file_write(fh, &sector_header, sizeof(sector_header)) != sizeof(sector_header)) {
				file_close(fh);
				return (FAILURE);
			}
			for (index = 0; index < profile->sector_size; index++) {
				data[index] = selftest_fdd_profile_byte(track, sector, index);
			}
			if (file_write(fh, data, profile->sector_size) != profile->sector_size) {
				file_close(fh);
				return (FAILURE);
			}
		}
	}
	file_close(fh);
	return (SUCCESS);
}

static BYTE selftest_fdc_mode(const SELFTESTFDDPROFILE *profile, UINT drive, UINT density_96) {
	return (BYTE)((profile->dskctl_2hd ? (1 << drive) : 0) | (density_96 ? (4 << drive) : 0) |
	              (profile->clock_8mhz ? 0x20 : 0));
}

static BOOL selftest_fdd_profile_read(const SELFTESTFDDPROFILE *profile, UINT drive, UINT cylinder,
                                      UINT head, UINT sector, UINT physical_cylinder,
                                      UINT density_96, BOOL changed_data) {
	UINT index;
	UINT track;
	BYTE expected;

	fdc.us = (UINT8)drive;
	fdc.hd = (UINT8)head;
	fdc.ncn = (UINT8)physical_cylinder;
	fdc.C = (UINT8)cylinder;
	fdc.H = (UINT8)head;
	fdc.R = (UINT8)sector;
	fdc.N = profile->sector_n;
	fdc.mf = 0x40;
	fdc.rpm[drive] = 0;
	fdcsubsys_o_dskctl(selftest_fdc_mode(profile, drive, density_96));
	if (fdd_diskaccess() != SUCCESS) {
		fprintf(stderr, "selftest: %s media access rejected: CHS=%u/%u/%u\n", profile->name,
		        cylinder, head, sector);
		return (FAILURE);
	}
	if (fdd_seek() != SUCCESS) {
		fprintf(stderr, "selftest: %s seek failed: CHS=%u/%u/%u physical=%u TPI=%u\n",
		        profile->name, cylinder, head, sector, physical_cylinder, density_96 ? 96 : 48);
		return (FAILURE);
	}
	if ((fdd_read() != SUCCESS) || (fdc.bufcnt != profile->sector_size)) {
		fprintf(stderr, "selftest: %s read failed: spt=%u CHS=%u/%u/%u physical=%u TPI=%u\n",
		        profile->name, profile->sectors, cylinder, head, sector, physical_cylinder,
		        density_96 ? 96 : 48);
		return (FAILURE);
	}
	track = cylinder * 2 + head;
	for (index = 0; index < profile->sector_size; index++) {
		expected = changed_data ? (BYTE)(0x69 ^ (index * 7))
		                        : selftest_fdd_profile_byte(track, sector, index);
		if (fdc.buf[index] != expected) {
			return (FAILURE);
		}
	}
	return (SUCCESS);
}

static void selftest_fdc_send_command(const BYTE *command, UINT length) {
	UINT index;

	for (index = 0; index < length; index++) {
		fdc_datawrite(command[index]);
	}
}

static BOOL selftest_fdc_wait_rqm(void) {
	UINT attempt;

	for (attempt = 0; attempt < 64; attempt++) {
		if (fdc.status & FDCSTAT_RQM) {
			return (SUCCESS);
		}
		if (fdc.rqminterval <= 0) {
			return (FAILURE);
		}
		/* Skip the rotation: the byte, the end of a sector after its two
		 * data CRC bytes (M203), or a deferred result, is due now. */
		fdc.rqmlastclock = CPU_CLOCK - fdc.rqminterval * 2;
		fdc.mech.v.busyuntil = CPU_CLOCK;
		fdc_statewatch(NULL);
	}
	return (FAILURE);
}

static BOOL selftest_fdc_take_result(BYTE expected_st0, BYTE expected_st1) {
	BYTE result[7];
	UINT index;

	if ((fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO)) != (FDCSTAT_RQM | FDCSTAT_DIO)) {
		return (FAILURE);
	}
	for (index = 0; index < NELEMENTS(result); index++) {
		result[index] = fdc_dataread();
	}
	if (result[1] != expected_st1 ||
	    (!expected_st1 && ((result[0] != expected_st0) || (result[2] != 0)))) {
		fprintf(stderr,
		        "selftest: unexpected FDC result ST0=%02x ST1=%02x ST2=%02x expected ST1=%02x\n",
		        result[0], result[1], result[2], expected_st1);
		return (FAILURE);
	}
	return (SUCCESS);
}

/* M155: Seek/Recalibrate on head 1 end with ST0 = SE | drive, no head address. */
static BOOL selftest_fdc_seek_end(const BYTE *command, UINT length, BYTE expected_pcn) {
	const BYTE sense[] = {0x08};
	BYTE st0;
	BYTE pcn;

	_NEVENTITEM item;

	selftest_fdc_send_command(command, length);
	/* Complete the stepping (M183) or the interrupt delay as the event
	 * queue would. */
	ZeroMemory(&item, sizeof(item));
	item.flag = NEVENT_SETEVENT;
	if (fdc.mech.v.seeking) {
		UINT drive;
		for (drive = 0; drive < 4; drive++) {
			fdc.mech.v.seekend[drive] = CPU_CLOCK;
		}
		nevent_reset(NEVENT_FDCSEEK);
		fdc_seekend(&item);
	} else {
		nevent_reset(NEVENT_FDCINT);
		fdc_intwait(&item);
	}
	selftest_fdc_send_command(sense, NELEMENTS(sense));
	if ((fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO)) != (FDCSTAT_RQM | FDCSTAT_DIO)) {
		return (FAILURE);
	}
	st0 = fdc_dataread();
	pcn = fdc_dataread();
	if ((st0 != 0x20) || (pcn != expected_pcn)) {
		fprintf(stderr, "selftest: seek end ST0=%02x PCN=%02x expected 20/%02x\n", st0, pcn,
		        expected_pcn);
		return (FAILURE);
	}
	return (SUCCESS);
}

static void selftest_fdc_prepare(const SELFTESTFDDPROFILE *profile, UINT drive, UINT head,
                                 UINT physical_cylinder, UINT density_96) {
	const BYTE specify[] = {0x03, 0xdf, 0x01};
	BYTE seek[] = {0x0f, (BYTE)((head << 2) | drive), (BYTE)physical_cylinder};

	fdc.event = 0;
	fdc.status = FDCSTAT_RQM;
	fdc.rqm = FALSE;
	fdc.tcreserved = FALSE;
	fdc.cmdp = 0;
	fdc.cmdcnt = 0;
	fdc.bufp = 0;
	fdc.bufcnt = 0;
	fdc.intreq = 0;
	fdc.stat[0] = 0;
	fdc.ctrlreg = 0;
	fdc.equip |= (UINT8)(1 << drive);
	fdcsubsys_o_dskctl(selftest_fdc_mode(profile, drive, density_96));
	selftest_fdc_send_command(specify, NELEMENTS(specify));
	selftest_fdc_send_command(seek, NELEMENTS(seek));
}

static BOOL selftest_fdc_read_profile(const SELFTESTFDDPROFILE *profile, UINT drive, UINT cylinder,
                                      UINT head, UINT sector, UINT physical_cylinder,
                                      UINT density_96, BYTE *data, BYTE expected_st1) {
	BYTE command[9];
	UINT index;

	selftest_fdc_prepare(profile, drive, head, physical_cylinder, density_96);
	command[0] = 0x46;
	command[1] = (BYTE)((head << 2) | drive);
	command[2] = (BYTE)cylinder;
	command[3] = (BYTE)head;
	command[4] = (BYTE)sector;
	command[5] = profile->sector_n;
	command[6] = profile->sectors;
	command[7] = 0x2a;
	command[8] = 0xff;
	selftest_fdc_send_command(command, NELEMENTS(command));
	if (fdc.rqminterval != selftest_fdc_profile_interval(profile)) {
		fprintf(stderr, "selftest: %s FDC read interval=%d expected=%d\n", profile->name,
		        fdc.rqminterval, selftest_fdc_profile_interval(profile));
		return (FAILURE);
	}
	if (selftest_fdc_wait_rqm() != SUCCESS) {
		fprintf(stderr, "selftest: %s FDC read request wait failed status=%02x event=%d count=%d\n",
		        profile->name, fdc.status, fdc.event, fdc.bufcnt);
		return (FAILURE);
	}
	if (fdc.bufcnt == 7) {
		if (!expected_st1 ||
		    (selftest_fdc_take_result((BYTE)((head << 2) | drive), expected_st1) != SUCCESS)) {
			fprintf(stderr, "selftest: %s FDC read returned unexpected result ST0=%02x\n",
			        profile->name, fdc.buf[0]);
			return (FAILURE);
		}
		return (SUCCESS);
	}
	if (expected_st1 || (fdc.bufcnt != profile->sector_size)) {
		fprintf(stderr, "selftest: %s FDC read got count=%d expected=%u ST=%02x\n", profile->name,
		        fdc.bufcnt, profile->sector_size, fdc.status);
		return (FAILURE);
	}
	for (index = 0; index < profile->sector_size; index++) {
		if (selftest_fdc_wait_rqm() != SUCCESS) {
			fprintf(stderr, "%s FDC read byte wait failed index=%u status=%02x event=%d\n",
			        profile->name, index, fdc.status, fdc.event);
			return (FAILURE);
		}
		data[index] = fdc_dataread();
	}
	fdcsubsys_o_tc();
	if (selftest_fdc_take_result((BYTE)((head << 2) | drive), 0) != SUCCESS) {
		fprintf(stderr, "selftest: %s FDC read result invalid status=%02x event=%d count=%d\n",
		        profile->name, fdc.status, fdc.event, fdc.bufcnt);
		return (FAILURE);
	}
	return (SUCCESS);
}

/* M156: a multi-sector read that starts above EOT (R=2, EOT=1) does not end
 * after its first sector; the next sector follows until TC. */
static BOOL selftest_fdc_read_above_eot(const SELFTESTFDDPROFILE *profile) {
	BYTE command[9];
	UINT sector;
	UINT index;

	selftest_fdc_prepare(profile, 0, 0, 0, profile->density_96);
	command[0] = 0x46;
	command[1] = 0x00;
	command[2] = 0x00;
	command[3] = 0x00;
	command[4] = 0x02; /* R */
	command[5] = profile->sector_n;
	command[6] = 0x01; /* EOT below R */
	command[7] = 0x2a;
	command[8] = 0xff;
	selftest_fdc_send_command(command, NELEMENTS(command));
	for (sector = 2; sector <= 3; sector++) {
		if ((selftest_fdc_wait_rqm() != SUCCESS) || (fdc.bufcnt != profile->sector_size)) {
			fprintf(stderr, "selftest: %s read above EOT stopped before sector %u count=%d\n",
			        profile->name, sector, fdc.bufcnt);
			return (FAILURE);
		}
		for (index = 0; index < profile->sector_size; index++) {
			BYTE value;
			if (selftest_fdc_wait_rqm() != SUCCESS) {
				return (FAILURE);
			}
			value = fdc_dataread();
			if (value != selftest_fdd_profile_byte(0, sector, index)) {
				fprintf(stderr, "selftest: %s read above EOT sector %u byte %u wrong\n",
				        profile->name, sector, index);
				return (FAILURE);
			}
		}
	}
	fdcsubsys_o_tc();
	return (selftest_fdc_take_result(0x00, 0));
}

/* M203: a sector ends after its two data CRC bytes. TC one byte after the
 * last data byte still ends a multi-sector read normally; without TC the
 * FDC then looks for the next sector, here a missing one (No Data). */
static BOOL selftest_fdc_read_tc_after_sector(const SELFTESTFDDPROFILE *profile, BOOL tc) {
	BYTE command[9];
	UINT index;

	selftest_fdc_prepare(profile, 0, 0, 0, profile->density_96);
	command[0] = 0x46;
	command[1] = 0x00;
	command[2] = 0x00;
	command[3] = 0x00;
	command[4] = profile->sectors; /* R: the last sector */
	command[5] = profile->sector_n;
	command[6] = (BYTE)(profile->sectors + 1); /* EOT: R+1 is missing */
	command[7] = 0x2a;
	command[8] = 0xff;
	selftest_fdc_send_command(command, NELEMENTS(command));
	for (index = 0; index < profile->sector_size; index++) {
		if (selftest_fdc_wait_rqm() != SUCCESS) {
			return (FAILURE);
		}
		(void)fdc_dataread();
	}
	/* One byte after the last data byte: inside the data CRC. */
	fdc.rqmlastclock = CPU_CLOCK - fdc.rqminterval;
	fdc_statewatch(NULL);
	if (fdc.event != FDCEVENT_STARTBUFSEND2) {
		fprintf(stderr, "selftest: %s sector ended before its CRC event=%d\n", profile->name,
		        fdc.event);
		return (FAILURE);
	}
	if (tc) {
		fdcsubsys_o_tc();
		return (selftest_fdc_take_result(0x00, 0));
	}
	fdc.rqmlastclock = CPU_CLOCK - fdc.rqminterval * 2;
	fdc_statewatch(NULL);
	if (fdc.event != FDCEVENT_BUSY) {
		fprintf(stderr, "selftest: %s no next-sector search after the CRC event=%d\n",
		        profile->name, fdc.event);
		return (FAILURE);
	}
	if (selftest_fdc_wait_rqm() != SUCCESS) {
		return (FAILURE);
	}
	return (selftest_fdc_take_result(0x00, (BYTE)(FDCRLT_ND >> 8)));
}

static BOOL selftest_fdc_write_profile(const SELFTESTFDDPROFILE *profile, UINT drive, UINT cylinder,
                                       UINT head, UINT sector, UINT physical_cylinder,
                                       UINT density_96, const BYTE *data, BYTE expected_st1) {
	BYTE command[9];
	UINT index;

	selftest_fdc_prepare(profile, drive, head, physical_cylinder, density_96);
	command[0] = 0x45;
	command[1] = (BYTE)((head << 2) | drive);
	command[2] = (BYTE)cylinder;
	command[3] = (BYTE)head;
	command[4] = (BYTE)sector;
	command[5] = profile->sector_n;
	command[6] = profile->sectors;
	command[7] = 0x2a;
	command[8] = 0xff;
	selftest_fdc_send_command(command, NELEMENTS(command));
	if (fdc.rqminterval != selftest_fdc_profile_interval(profile)) {
		fprintf(stderr, "selftest: %s FDC write interval=%d expected=%d\n", profile->name,
		        fdc.rqminterval, selftest_fdc_profile_interval(profile));
		return (FAILURE);
	}
	if (selftest_fdc_wait_rqm() != SUCCESS) {
		return (FAILURE);
	}
	if (fdc.bufcnt == 7) {
		if (!expected_st1) {
			return (FAILURE);
		}
		return (selftest_fdc_take_result((BYTE)((head << 2) | drive), expected_st1));
	}
	if (expected_st1 || (fdc.bufcnt != profile->sector_size)) {
		return (FAILURE);
	}
	for (index = 0; index < profile->sector_size; index++) {
		if (selftest_fdc_wait_rqm() != SUCCESS) {
			return (FAILURE);
		}
		fdc_datawrite(data[index]);
	}
	fdcsubsys_o_tc();
	return (selftest_fdc_take_result((BYTE)((head << 2) | drive), 0));
}

/* Write a D88 whose first track starts at `first`, with tracks 0-2 at
 * `first`, 8000h and 10200h, and track 0's first sector ID C0 H0 R1 N0. */
static BOOL selftest_d88_table_image(const char *path, UINT32 first, UINT32 entry160) {
	static BYTE image[0x10400];
	FILEH fh;
	BOOL ok;

	ZeroMemory(image, sizeof(image));
	image[0x1b] = 0x20; /* 2HD */
	STOREINTELDWORD(image + 0x1c, sizeof(image));
	STOREINTELDWORD(image + 0x20, first);
	STOREINTELDWORD(image + 0x24, 0x8000);
	STOREINTELDWORD(image + 0x28, 0x10200);
	if (entry160) {
		STOREINTELDWORD(image + 0x20 + 160 * 4, entry160);
	}
	image[first + 2] = 1; /* R of track 0's first sector; overlaps entry 160 at 2A0h */
	fh = file_create(path);
	if (fh == FILEH_INVALID) {
		return FALSE;
	}
	ok = (file_write(fh, image, sizeof(image)) == sizeof(image));
	file_close(fh);
	return ok;
}

/* M103e: a 160-entry D88 table must not read track 0 data as pointers. */
/* M161: formatting a D88 track records the FDC density.  FORMAT TRACK with
 * MF clear (FM) must store the D88 FM flag (40h), so that READ ID in FM finds
 * the new sectors and READ ID in MFM does not; an MFM format stays MFM. */
static BOOL selftest_d88_format_track(UINT track, UINT8 mf, UINT8 n) {
	BYTE id[4];
	UINT r;

	fdc.us = 0;
	fdc.hd = (UINT8)(track & 1);
	fdc.treg[0] = (UINT8)(track >> 1);
	fdc.mf = mf;
	fdc.N = n;
	fdc.sc = 2;
	fdc.d = 0xe5;
	fdc.rpm[0] = 0;
	if (fdd_formatinit_d88() != SUCCESS) {
		return (FAILURE);
	}
	for (r = 1; r <= 2; r++) {
		id[0] = (BYTE)(track >> 1);
		id[1] = (BYTE)(track & 1);
		id[2] = (BYTE)r;
		id[3] = n;
		if (fdd_formating_d88(id) != SUCCESS) {
			return (FAILURE);
		}
	}
	return (fdd_isformating_d88() ? FAILURE : SUCCESS);
}

static BOOL selftest_d88_readid(UINT track, UINT8 mf) {
	fdc.us = 0;
	fdc.hd = (UINT8)(track & 1);
	fdc.treg[0] = (UINT8)(track >> 1);
	fdc.mf = mf;
	fdc.crcn = 0;
	fdc.R = 0;
	return ((fdd_readid_d88() == SUCCESS) && (fdc.R == 1)) ? SUCCESS : FAILURE;
}

static int test_fdd_d88_format_density(void) {
	_FDC saved_fdc;
	char path[MAX_PATH];
	const char *problem = NULL;

	SPRINTF(path, "vaeg-selftest-%lu-format-density.d88", (unsigned long)getpid());
	file_delete(path);
	CopyMemory(&saved_fdc, &fdc, sizeof(fdc));
	CTRL_FDMEDIA[0] = DISKTYPE_2DD; /* a 2D disk in a 2DD/2D drive at 48 TPI */
	fdc.trackdensity[0] = FDC_TRACKDENSITY_48TPI;
	if (newdisk_fdd_msdos(path, NEWDISK_FDD_BLANK_2D_320) != SUCCESS) {
		problem = "M161_D88_FORMAT_IMAGE";
	} else if (fddd88_set(fddfile + 0, path, 0) != SUCCESS) {
		problem = "M161_D88_FORMAT_MOUNT";
	} else if (selftest_d88_format_track(2, 0x00, 0) != SUCCESS) {
		problem = "M161_D88_FORMAT_FM_TRACK";
	} else if (selftest_d88_readid(2, 0x00) != SUCCESS) {
		problem = "M161_D88_FORMAT_FM_NOT_FM";
	} else if (selftest_d88_readid(2, 0x40) != FAILURE) {
		problem = "M161_D88_FORMAT_FM_READ_AS_MFM";
	} else if (selftest_d88_format_track(3, 0x40, 1) != SUCCESS) {
		problem = "M161_D88_FORMAT_MFM_TRACK";
	} else if (selftest_d88_readid(3, 0x40) != SUCCESS) {
		problem = "M161_D88_FORMAT_MFM_NOT_MFM";
	} else if (selftest_d88_readid(3, 0x00) != FAILURE) {
		problem = "M161_D88_FORMAT_MFM_READ_AS_FM";
	}
	fddd88_eject(fddfile + 0);
	CopyMemory(&fdc, &saved_fdc, sizeof(fdc));
	file_delete(path);
	if (problem != NULL) {
		return (fail("d88-format-density", problem));
	}
	printf("selftest: D88 format density ok\n");
	return (SUCCESS);
}

static int test_fdd_d88_short_table(void) {
	_FDDFILE parsed;
	char path[MAX_PATH];
	const char *problem;

	SPRINTF(path, "vaeg-selftest-%lu-d88-table.d88", (unsigned long)getpid());
	problem = NULL;
	ZeroMemory(&parsed, sizeof(parsed));
	if (!selftest_d88_table_image(path, 0x2a0, 0) || (fddd88_set(&parsed, path, 0) != SUCCESS)) {
		problem = "160-entry image did not load";
	} else if ((parsed.inf.d88.ptr[0] != 0x2a0) || (parsed.inf.d88.ptr[1] != 0x8000) ||
	           (parsed.inf.d88.ptr[2] != 0x10200) || (parsed.inf.d88.ptr[160] != 0) ||
	           (LOADINTELDWORD(parsed.inf.d88.head.trackp[160]) != 0x10000)) {
		problem = "track 0 data was used as a track pointer";
	}
	fddd88_eject(&parsed);
	if (problem == NULL) {
		ZeroMemory(&parsed, sizeof(parsed));
		if (!selftest_d88_table_image(path, 0x2b0, 0x9000) ||
		    (fddd88_set(&parsed, path, 0) != SUCCESS) || (parsed.inf.d88.ptr[160] != 0x9000)) {
			problem = "164-entry table lost entry 160";
		}
		fddd88_eject(&parsed);
	}
	file_delete(path);
	if (problem != NULL) {
		return (fail("D88 track table", problem));
	}
	fprintf(stderr, "selftest: D88 track table ok\n");
	return (SUCCESS);
}

/* Write two images back to back, the second named "B", as the first `size`
 * bytes of that pair followed by zeros (M120: a partial header or a cut
 * image is not counted). */
static BOOL selftest_d88_two_images(const char *path, UINT size) {
	static BYTE file[0x10400 * 2 + 0x100];
	FILEH fh;
	BOOL ok;

	if ((size > sizeof(file)) || !selftest_d88_table_image(path, 0x2a0, 0)) {
		return FALSE;
	}
	fh = file_open_rb(path);
	ok = (fh != FILEH_INVALID) && (file_read(fh, file, 0x10400) == 0x10400);
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	if (!ok) {
		return FALSE;
	}
	CopyMemory(file + 0x10400, file, 0x10400);
	file[0x10400] = 'B';
	ZeroMemory(file + 0x10400 * 2, 0x100);
	fh = file_create(path);
	ok = (fh != FILEH_INVALID) && (file_write(fh, file, size) == size);
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	return ok;
}

/* M103f: choose a disk inside a multi-image D88 file; M120: list them. */
static int test_fdd_d88_multi_image(void) {
	char path[MAX_PATH];
	char *pick_second[] = {"vaeg", "--fdd2-image", "2"};
	char *pick_none[] = {"vaeg", "--fdd1-image", "0"};
	char names[3][FDDD88_NAME_SIZE];
	VAEG_CLI_OPTIONS options;
	char error[256];
	_FDDFILE parsed;
	const char *problem;

	problem = NULL;
	SPRINTF(path, "vaeg-selftest-%lu-d88-multi.d88", (unsigned long)getpid());
	if (!selftest_d88_two_images(path, 0x10400 * 2 + 0x100)) {
		problem = "could not write the two-image file";
	}
	if (problem == NULL) {
		ZeroMemory(names, sizeof(names));
		if ((fddd88_images(path, names, 3) != 2) || (names[0][0] != '\0') || (names[1][0] != 'B') ||
		    (names[1][1] != '\0') || (names[2][0] != '\0')) {
			problem = "two images and their names (trailing bytes ignored)";
		}
	}
	if ((problem == NULL) && (fddd88_images(path, NULL, 0) != 2)) {
		problem = "count without names";
	}
	if (problem == NULL) {
		ZeroMemory(&parsed, sizeof(parsed));
		parsed.num = 1;
		if ((fddd88_set(&parsed, path, 0) != SUCCESS) || (parsed.inf.d88.base != 0x10400) ||
		    (parsed.inf.d88.head.fd_name[0] != 'B') || (parsed.inf.d88.ptr[1] != 0x8000)) {
			problem = "second image not selected";
		}
		fddd88_eject(&parsed);
	}
	if (problem == NULL) {
		ZeroMemory(&parsed, sizeof(parsed));
		parsed.num = 2;
		if (fddd88_set(&parsed, path, 0) != FAILURE) {
			problem = "a missing third image was accepted";
		}
	}
	if (problem == NULL) {
		/* the second image cut short is not counted */
		if (!selftest_d88_two_images(path, 0x10400 * 2 - 1)) {
			problem = "could not rewrite the two-image file";
		} else if (fddd88_images(path, NULL, 0) != 1) {
			problem = "a cut second image was counted";
		}
	}
	file_delete(path);
	if ((problem == NULL) && ((vaeg_cli_parse((int)NELEMENTS(pick_second), pick_second, &options,
	                                          error, sizeof(error)) != SUCCESS) ||
	                          (options.fdd_image[0] != 0) || (options.fdd_image[1] != 2))) {
		problem = "--fdd2-image was not parsed";
	}
	if ((problem == NULL) && (vaeg_cli_parse((int)NELEMENTS(pick_none), pick_none, &options, error,
	                                         sizeof(error)) != FAILURE)) {
		problem = "--fdd1-image 0 was accepted";
	}
	if (problem != NULL) {
		return (fail("D88 multi-image", problem));
	}
	fprintf(stderr, "selftest: D88 multi-image ok\n");
	return (SUCCESS);
}

static int test_fdd_d88_production_path(void) {
	const SELFTESTFDDPROFILE *profile;
	_FDC saved_fdc;
	_DMAC saved_dmac;
	_PIC saved_pic;
	_NEVENT saved_nevent;
	_FDDFILE saved_drives[2];
	BYTE saved_error;
	BYTE fdc_data[1024];
	UINT index;
	BYTE data[1024];
	char path[MAX_PATH];
	char path_b[MAX_PATH];
	UINT cylinder;
	UINT head;
	UINT sector;
	UINT profile_index;
	int result;

	saved_fdc = fdc;
	saved_dmac = dmac;
	saved_pic = pic;
	saved_nevent = nevent;
	saved_drives[0] = fddfile[0];
	saved_drives[1] = fddfile[1];
	saved_error = fddlasterror;
	path[0] = '\0';
	path_b[0] = '\0';
	result = SUCCESS;
	(void)fdd_eject(0);
	(void)fdd_eject(1);
	for (profile_index = 0; profile_index < NELEMENTS(selftest_fdd_profiles); profile_index++) {
		profile = selftest_fdd_profiles + profile_index;
		const UINT density = profile->density_96;
		const UINT write_cylinder = 2;
		const UINT write_sector = 5;

		SPRINTF(path, "vaeg-selftest-%lu-%s.d88", (unsigned long)getpid(), profile->name);
		file_delete(path);
		if (selftest_fdd_create_profile(path, profile) != SUCCESS) {
			result = fail("fdd-media", "synthetic D88 creation failed");
			goto fdd_2d_cleanup;
		}
		if (fdd_set(0, path, FTYPE_NONE, 0) != SUCCESS) {
			result = fail("fdd-media", "production D88 loader rejected synthetic media");
			goto fdd_2d_cleanup;
		}

		if ((selftest_fdd_profile_read(profile, 0, 0, 0, 1, 0, density, FALSE) != SUCCESS) ||
		    (selftest_fdd_profile_read(profile, 0, profile->cylinders - 1, 1, profile->sectors,
		                               profile->cylinders - 1, density, FALSE) != SUCCESS)) {
			result = fail("fdd-media", "first/last cylinder or head/sector boundary read failed");
			goto fdd_2d_cleanup;
		}

		if (profile->d88_type == 0x00) {
			/* 2D at 96 TPI reaches the recorded cylinder by stepping twice. */
			if (selftest_fdd_profile_read(profile, 0, 1, 1, profile->sectors, 2, 1, FALSE) !=
			    SUCCESS) {
				result = fail("fdd-2d", "96-TPI double-step 2D read failed");
				goto fdd_2d_cleanup;
			}
		}
		cylinder = (profile->d88_type == 0x00) ? write_cylinder : profile->cylinders - 1;
		head = (profile->d88_type == 0x00) ? 0 : 1;
		sector = (profile->d88_type == 0x00) ? write_sector : profile->sectors;
		if (selftest_fdc_read_profile(profile, 0, cylinder, head, sector, cylinder, density,
		                              fdc_data, 0) != SUCCESS) {
			result = fail("fdd-media", "FDC READ DATA command path rejected the profile");
			goto fdd_2d_cleanup;
		}
		for (index = 0; index < profile->sector_size; index++) {
			if (fdc_data[index] != selftest_fdd_profile_byte(cylinder * 2 + head, sector, index)) {
				result = fail("fdd-media", "FDC READ DATA returned incorrect bytes");
				goto fdd_2d_cleanup;
			}
		}
		if ((selftest_fdc_read_profile(profile, 0, profile->cylinders - 1, 1, profile->sectors,
		                               profile->cylinders - 1, density, fdc_data, 0) != SUCCESS)) {
			result = fail("fdd-media", "FDC READ DATA rejected the last track/head/sector");
			goto fdd_2d_cleanup;
		}
		for (index = 0; index < profile->sector_size; index++) {
			if (fdc_data[index] !=
			    selftest_fdd_profile_byte(profile->cylinders * 2 - 1, profile->sectors, index)) {
				result = fail("fdd-media", "FDC READ DATA returned incorrect last-sector bytes");
				goto fdd_2d_cleanup;
			}
		}
		if ((profile->sectors >= 3) && (selftest_fdc_read_above_eot(profile) != SUCCESS)) {
			result = fail("fdd-media", "a read starting above EOT ended after one sector");
			goto fdd_2d_cleanup;
		}
		if ((selftest_fdc_read_tc_after_sector(profile, TRUE) != SUCCESS) ||
		    (selftest_fdc_read_tc_after_sector(profile, FALSE) != SUCCESS)) {
			result = fail("fdd-media", "TC within a sector's CRC did not end the read normally");
			goto fdd_2d_cleanup;
		}
		/* The write checks below read the pacing left by the previous command. */
		if (selftest_fdc_read_profile(profile, 0, 0, 0, 1, 0, density, fdc_data, 0) != SUCCESS) {
			result = fail("fdd-media", "FDC READ DATA failed after the above-EOT read");
			goto fdd_2d_cleanup;
		}
		{
			const BYTE seek_head1[] = {0x0f, 0x04, 0x01};
			const BYTE recalibrate_head1[] = {0x07, 0x04};
			if ((selftest_fdc_seek_end(seek_head1, NELEMENTS(seek_head1), 0x01) != SUCCESS) ||
			    (selftest_fdc_seek_end(recalibrate_head1, NELEMENTS(recalibrate_head1), 0x00) !=
			     SUCCESS)) {
				result = fail("fdd-media", "seek end ST0 carried the head address");
				goto fdd_2d_cleanup;
			}
		}
		if (profile->d88_type == 0x00) {
			if (selftest_fdc_read_profile(profile, 0, 0, 0, 1, 1, 1, fdc_data, 0x04) != SUCCESS) {
				result = fail("fdd-2d", "FDC did not report an invalid 96-TPI half-track");
				goto fdd_2d_cleanup;
			}
		}
		for (index = 0; index < profile->sector_size; index++) {
			data[index] = (BYTE)(0xa5 ^ index);
		}
		fddfile[0].protect = TRUE;
		if (selftest_fdc_write_profile(profile, 0, 0, 0, 1, 0, density, data, 0x02) != SUCCESS) {
			fddfile[0].protect = FALSE;
			result = fail("fdd-media", "FDC WRITE DATA did not report write protection");
			goto fdd_2d_cleanup;
		}
		fddfile[0].protect = FALSE;
		if (selftest_fdc_read_profile(profile, 0, 0, 0, 1, 0, density, fdc_data, 0) != SUCCESS) {
			result = fail("fdd-media", "protected FDC write damaged the source sector");
			goto fdd_2d_cleanup;
		}
		for (index = 0; index < profile->sector_size; index++) {
			if (fdc_data[index] != selftest_fdd_profile_byte(0, 1, index)) {
				result = fail("fdd-media", "protected FDC write changed source bytes");
				goto fdd_2d_cleanup;
			}
		}
		for (index = 0; index < profile->sector_size; index++) {
			data[index] = (BYTE)(0x69 ^ (index * 7));
		}
		if ((selftest_fdc_write_profile(profile, 0, write_cylinder, 0, write_sector, write_cylinder,
		                                density, data, 0) != SUCCESS) ||
		    (fdd_eject(0) != SUCCESS) || (fdd_set(0, path, FTYPE_NONE, 0) != SUCCESS) ||
		    (selftest_fdc_read_profile(profile, 0, write_cylinder, 0, write_sector, write_cylinder,
		                               density, fdc_data, 0) != SUCCESS)) {
			result = fail("fdd-media", "FDC write did not persist after eject and reopen");
			goto fdd_2d_cleanup;
		}
		for (index = 0; index < profile->sector_size; index++) {
			if (fdc_data[index] != data[index]) {
				result = fail("fdd-media", "FDC writeback did not preserve bytes");
				goto fdd_2d_cleanup;
			}
		}
		if (fdd_eject(0) != SUCCESS) {
			result = fail("fdd-media", "synthetic media could not be cleanly ejected");
			goto fdd_2d_cleanup;
		}
		file_delete(path);
		path[0] = '\0';
	}

	/* Exercise every requested format on FDD2 while a different format remains on FDD1. */
	{
		const UINT profile_b_indices[] = {0, 2, 3, 4, 5};
		UINT pair_index;
		for (pair_index = 0; pair_index < NELEMENTS(profile_b_indices); pair_index++) {
			const SELFTESTFDDPROFILE *profile_b =
			    selftest_fdd_profiles + profile_b_indices[pair_index];
			const SELFTESTFDDPROFILE *profile_a =
			    selftest_fdd_profiles + ((profile_b_indices[pair_index] == 0) ? 2 : 0);
			const UINT cylinder_a = 1;
			const UINT cylinder_b = profile_b->cylinders - 1;
			const UINT head_b = 1;
			const UINT sector_b = profile_b->sectors;
			SPRINTF(path, "vaeg-selftest-%lu-drive-a-%s.d88", (unsigned long)getpid(),
			        profile_b->name);
			SPRINTF(path_b, "vaeg-selftest-%lu-drive-b-%s.d88", (unsigned long)getpid(),
			        profile_b->name);
			file_delete(path);
			file_delete(path_b);
			if ((selftest_fdd_create_profile(path, profile_a) != SUCCESS) ||
			    (selftest_fdd_create_profile(path_b, profile_b) != SUCCESS) ||
			    (fdd_set(0, path, FTYPE_NONE, 0) != SUCCESS) ||
			    (fdd_set(1, path_b, FTYPE_NONE, 0) != SUCCESS)) {
				result =
				    fail("fdd-drives", "different-format synthetic media could not be mounted");
				goto fdd_2d_cleanup;
			}
			if ((selftest_fdc_read_profile(profile_b, 1, cylinder_b, head_b, sector_b, cylinder_b,
			                               profile_b->density_96, fdc_data, 0) != SUCCESS) ||
			    (fdc_data[0] != selftest_fdd_profile_byte(cylinder_b * 2 + head_b, sector_b, 0)) ||
			    (selftest_fdc_read_profile(profile_a, 0, cylinder_a, 0, 1, cylinder_a,
			                               profile_a->density_96, fdc_data, 0) != SUCCESS) ||
			    (fdc_data[0] != selftest_fdd_profile_byte(cylinder_a * 2, 1, 0)) ||
			    (selftest_fdc_read_profile(profile_b, 1, cylinder_b, head_b, sector_b, cylinder_b,
			                               profile_b->density_96, fdc_data, 0) != SUCCESS) ||
			    (fdc_data[0] != selftest_fdd_profile_byte(cylinder_b * 2 + head_b, sector_b, 0))) {
				result = fail("fdd-drives", "alternating FDC selection mixed independent media");
				goto fdd_2d_cleanup;
			}
			for (index = 0; index < profile_b->sector_size; index++) {
				data[index] = (BYTE)(0x36 + index * 9);
			}
			if ((selftest_fdc_write_profile(profile_b, 1, cylinder_b, head_b, sector_b, cylinder_b,
			                                profile_b->density_96, data, 0) != SUCCESS) ||
			    (selftest_fdc_read_profile(profile_a, 0, cylinder_a, 0, 1, cylinder_a,
			                               profile_a->density_96, fdc_data, 0) != SUCCESS) ||
			    (fdc_data[0] != selftest_fdd_profile_byte(cylinder_a * 2, 1, 0)) ||
			    (fdd_eject(1) != SUCCESS) || (fdd_set(1, path_b, FTYPE_NONE, 0) != SUCCESS) ||
			    (selftest_fdc_read_profile(profile_b, 1, cylinder_b, head_b, sector_b, cylinder_b,
			                               profile_b->density_96, fdc_data, 0) != SUCCESS)) {
				result = fail("fdd-drives", "FDD2 writeback or non-target preservation failed");
				goto fdd_2d_cleanup;
			}
			for (index = 0; index < profile_b->sector_size; index++) {
				if (fdc_data[index] != data[index]) {
					result = fail("fdd-drives", "FDD2 write did not persist after reopen");
					goto fdd_2d_cleanup;
				}
			}
			if ((fdd_eject(0) != SUCCESS) || (fdd_eject(1) != SUCCESS)) {
				result = fail("fdd-drives", "concurrent FDD media could not be ejected");
				goto fdd_2d_cleanup;
			}
			file_delete(path);
			file_delete(path_b);
			path[0] = '\0';
			path_b[0] = '\0';
		}
	}

fdd_2d_cleanup:
	(void)fdd_eject(0);
	(void)fdd_eject(1);
	if (path[0]) {
		file_delete(path);
	}
	if (path_b[0]) {
		file_delete(path_b);
	}
	fddfile[0] = saved_drives[0];
	fddfile[1] = saved_drives[1];
	fdc = saved_fdc;
	dmac = saved_dmac;
	pic = saved_pic;
	nevent = saved_nevent;
	fddlasterror = saved_error;
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: floppy D88 production paths ok\n");
	}
	return (result);
}

/* M183: drive mechanics. A seek reports its end after SRT per step and
 * shows the drive busy meanwhile; a read loads the head (HLT) once, sends its
 * first byte when the sector's data field reaches the head of a 360-rpm disk,
 * and a missing sector fails with ND at the second index pulse. The state
 * stays in the former reserved bytes of the FDC state. */
static void selftest_fdc_mech_at(UINT32 clock) {
	CPU_CLOCK = clock;
	CPU_REMCLOCK = CPU_BASECLOCK;
}

static void selftest_fdc_mech_poll(void) {
	_NEVENTITEM item;

	ZeroMemory(&item, sizeof(item));
	item.flag = NEVENT_SETEVENT;
	fdc_statewatch(&item);
}

static const char *selftest_fdc_mech_seek(BOOL recalibrate) {
	const BYTE seek[] = {0x0f, 0x00, 0x0a};
	const BYTE recal[] = {0x07, 0x00};
	const BYTE sense[] = {0x08};
	const SINT32 step = (SINT32)((UINT64)pccore.realclock * 3 / 1000); /* SRT Dh */
	const UINT32 start = CPU_CLOCK;
	_NEVENTITEM item;
	BYTE st0;
	BYTE pcn;

	if (recalibrate) {
		selftest_fdc_send_command(recal, NELEMENTS(recal));
	} else {
		selftest_fdc_send_command(seek, NELEMENTS(seek));
	}
	if (fdc.stat[0] || fdc.intreq) {
		return "M183_SEEK_ENDED_AT_ONCE";
	}
	if (!(fdcsubsys_i_fdc0() & 0x01)) {
		return "M183_SEEK_NOT_BUSY";
	}
	if ((SINT32)(fdc.mech.v.seekend[0] - (SINT32)start) != 10 * step) {
		fprintf(stderr, "selftest: seek time %d expected %d\n",
		        (int)(fdc.mech.v.seekend[0] - (SINT32)start), (int)(10 * step));
		return recalibrate ? "M183_RECALIBRATE_TIME" : "M183_SEEK_TIME";
	}
	ZeroMemory(&item, sizeof(item));
	item.flag = NEVENT_SETEVENT;
	selftest_fdc_mech_at(start + (UINT32)(10 * step) - 1);
	fdc_seekend(&item);
	if (fdc.stat[0] || !(fdcsubsys_i_fdc0() & 0x01)) {
		return "M183_SEEK_ENDED_EARLY";
	}
	selftest_fdc_mech_at(start + (UINT32)(10 * step));
	fdc_seekend(&item);
	if (fdcsubsys_i_fdc0() & 0x01) {
		return "M183_SEEK_BUSY_STUCK";
	}
	selftest_fdc_send_command(sense, NELEMENTS(sense));
	st0 = fdc_dataread();
	pcn = fdc_dataread();
	if ((st0 != 0x20) || (pcn != (recalibrate ? 0x00 : 0x0a))) {
		fprintf(stderr, "selftest: seek result ST0=%02x PCN=%02x\n", st0, pcn);
		return "M183_SEEK_RESULT";
	}
	return NULL;
}

/* Send READ DATA for C0 H0 R`r` N3 and run it to its first data byte or its
 * deferred result; returns the clock at which the head was ready. */
static UINT32 selftest_fdc_mech_read(BYTE r) {
	const BYTE command[9] = {0x46, 0x00, 0x00, 0x00, r, 0x03, 0x08, 0x35, 0xff};
	UINT32 ready;

	selftest_fdc_send_command(command, NELEMENTS(command));
	ready = (UINT32)(fdc.rqmlastclock);
	selftest_fdc_mech_at(ready + (UINT32)fdc.rqminterval);
	selftest_fdc_mech_poll();
	return ready;
}

static const char *selftest_fdc_mech_body(void) {
	const SINT32 rev = (SINT32)((UINT64)pccore.realclock * 60 / 360);
	const SINT32 hlt = (SINT32)((UINT64)pccore.realclock * 2 / 1000); /* HLT 1 */
	const BYTE specify[] = {0x03, 0xdf, 0x03};
	UINT32 now;
	UINT32 ready;
	UINT32 index;
	SINT32 expected;
	const char *problem;

	if ((sizeof(fdc.mech) != 128) || (sizeof(_FDCMECH) > 128)) {
		return "M183_STATE_LAYOUT";
	}
	fdc.event = FDCEVENT_NEUTRAL;
	fdc.status = FDCSTAT_RQM;
	fdc.intreq = FALSE;
	fdc.equip |= 0x01;
	fdc.treg[0] = 0;
	ZeroMemory(&fdc.mech, sizeof(fdc.mech));
	fdcsubsys_o_dskctl(0x21); /* drive 0 2HD, 8 MHz FDC clock */
	selftest_fdc_send_command(specify, NELEMENTS(specify));

	problem = selftest_fdc_mech_seek(FALSE);
	if (problem == NULL) {
		problem = selftest_fdc_mech_seek(TRUE);
	}
	if (problem != NULL) {
		return problem;
	}

	/* The index hole passes now; R3 of 1024-byte sectors starts its data
	 * field 146 + 2 * (62 + 1024 + 116) + 60 bytes after it. */
	now = CPU_CLOCK;
	fdc.mech.v.rotref = (SINT32)now;
	ready = selftest_fdc_mech_read(0x03);
	if ((SINT32)(ready - now) != hlt) {
		return "M183_HEAD_LOAD";
	}
	if (fdc.event != FDCEVENT_BUFSEND2) {
		return "M183_READ_NOT_STARTED";
	}
	expected = (SINT32)((SINT64)rev * (146 + 2 * (62 + 1024 + 116) + 60) / 10416);
	if ((SINT32)(fdc.rqmlastclock + fdc.rqminterval - (SINT32)now) != expected) {
		fprintf(stderr, "selftest: first byte at %d expected %d\n",
		        (int)(fdc.rqmlastclock + fdc.rqminterval - (SINT32)now), (int)expected);
		return "M183_ROTATION_WAIT";
	}
	if (fdc.rqm) {
		return "M183_DATA_TOO_EARLY";
	}
	fdcsubsys_o_tc();
	if (selftest_fdc_take_result(0x00, 0) != SUCCESS) {
		return "M183_READ_RESULT";
	}

	/* The head is still loaded: no second head-load time. */
	now = CPU_CLOCK;
	ready = selftest_fdc_mech_read(0x01);
	if (ready != now) {
		return "M183_HEAD_RELOADED";
	}
	fdcsubsys_o_tc();
	if (selftest_fdc_take_result(0x00, 0) != SUCCESS) {
		return "M183_READ_RESULT";
	}

	/* A sector that is not on the track fails at the second index pulse. */
	(void)selftest_fdc_mech_read(0x14);
	now = CPU_CLOCK;
	if (fdc.event != FDCEVENT_BUSY) {
		return "M183_MISSING_SECTOR_AT_ONCE";
	}
	index = (UINT32)fdc.mech.v.rotref;
	while ((SINT32)(index - now) < 0) {
		index += (UINT32)rev;
	}
	if ((UINT32)fdc.mech.v.busyuntil != index + (UINT32)rev) {
		return "M183_MISSING_SECTOR_TIME";
	}
	selftest_fdc_mech_at((UINT32)fdc.mech.v.busyuntil - 1);
	selftest_fdc_mech_poll();
	if (fdc.event != FDCEVENT_BUSY) {
		return "M183_MISSING_SECTOR_EARLY";
	}
	selftest_fdc_mech_at((UINT32)fdc.mech.v.busyuntil);
	selftest_fdc_mech_poll();
	if (selftest_fdc_take_result(0x00, 0x04) != SUCCESS) {
		return "M183_MISSING_SECTOR_RESULT";
	}
	return NULL;
}

static int test_fdc_mechanics(void) {
	const SELFTESTFDDPROFILE *profile = &selftest_fdd_profiles[NELEMENTS(selftest_fdd_profiles) - 1];
	_FDC saved_fdc = fdc;
	_NEVENT saved_nevent = nevent;
	_FDDFILE saved_drive = fddfile[0];
	const UINT32 saved_clock = CPU_CLOCK;
	const SINT32 saved_base = CPU_BASECLOCK;
	const SINT32 saved_rem = CPU_REMCLOCK;
	char path[MAX_PATH];
	const char *problem;

	SPRINTF(path, "vaeg-selftest-%lu-fdc-mechanics.d88", (unsigned long)getpid());
	file_delete(path);
	(void)fdd_eject(0);
	selftest_fdc_mech_at(0x10000000);
	if (selftest_fdd_create_profile(path, profile) != SUCCESS) {
		problem = "M183_IMAGE";
	} else if (fdd_set(0, path, FTYPE_NONE, 0) != SUCCESS) {
		problem = "M183_MOUNT";
	} else {
		problem = selftest_fdc_mech_body();
	}
	(void)fdd_eject(0);
	file_delete(path);
	fddfile[0] = saved_drive;
	fdc = saved_fdc;
	nevent = saved_nevent;
	CPU_CLOCK = saved_clock;
	CPU_BASECLOCK = saved_base;
	CPU_REMCLOCK = saved_rem;
	if (problem != NULL) {
		return (fail("fdc-mechanics", problem));
	}
	fprintf(stderr, "selftest: FDC drive mechanics ok\n");
	return (SUCCESS);
}

static int test_sasi_image_validation(void) {
	char valid_path[MAX_PATH];
	char invalid_path[MAX_PATH];
	FILEH fh;
	SXSIDEV slot;
	_SXSIDEV saved_slot;
	HDIHDR valid_header;
	BOOL slot_overridden = FALSE;
	int result;

	SPRINTF(valid_path, "vaeg-selftest-%lu-sasi.hdi", (unsigned long)getpid());
	SPRINTF(invalid_path, "vaeg-selftest-%lu-invalid.hdi", (unsigned long)getpid());
	file_delete(valid_path);
	file_delete(invalid_path);
	newdisk_hdi(valid_path, 0);
	result = SUCCESS;
	if (sxsi_hddvalidate_sasi(valid_path) != SUCCESS) {
		result = fail("SASI image", "valid generated HDI was rejected");
		goto done;
	}
	fh = file_open_rb(valid_path);
	if ((fh == FILEH_INVALID) ||
	    (file_read(fh, &valid_header, sizeof(valid_header)) != sizeof(valid_header))) {
		if (fh != FILEH_INVALID) {
			file_close(fh);
		}
		result = fail("SASI image", "valid HDI header could not be read");
		goto done;
	}
	file_close(fh);
	fh = file_create(invalid_path);
	if ((fh == FILEH_INVALID) ||
	    (file_write(fh, &valid_header, sizeof(valid_header)) != sizeof(valid_header))) {
		if (fh != FILEH_INVALID) {
			file_close(fh);
		}
		result = fail("SASI image", "truncated test HDI could not be created");
		goto done;
	}
	file_close(fh);
	if (sxsi_hddvalidate_sasi(invalid_path) != FAILURE) {
		result = fail("SASI image", "truncated SASI HDI was accepted");
	}

	slot = sxsi_getptr(0);
	saved_slot = *slot;
	ZeroMemory(slot, sizeof(*slot));
	slot->fh = FILEH_INVALID;
	slot_overridden = TRUE;
	if ((result == SUCCESS) && (sxsi_hddopen(0, valid_path) != SUCCESS)) {
		result = fail("SASI image", "valid HDI could not be mounted");
	} else if ((result == SUCCESS) && ((slot->type & SXSITYPE_IFMASK) != SXSITYPE_SASI)) {
		result = fail("SASI image", "mounted HDI was not classified as SASI");
	}

done:
	if (slot_overridden) {
		if (slot->fh != FILEH_INVALID) {
			file_close(slot->fh);
		}
		*slot = saved_slot;
	}
	file_delete(valid_path);
	file_delete(invalid_path);
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: SASI image validation ok\n");
	}
	return (result);
}

static int test_profile_ini(void) {
	char path[MAX_PATH];
	char name[32];
	char read_name[32];
	UINT8 flag;
	UINT8 read_flag;
	UINT16 count;
	UINT16 read_count;
	UINT8 bytes[3];
	UINT8 read_bytes[3];
	UINT8 effect;
	UINT8 read_effect;
	UINT16 window_width;
	UINT16 read_window_width;
	UINT16 pacing_ms;
	UINT16 read_pacing_ms;
	UINT8 ndp8087_enable;
	UINT8 read_ndp8087_enable;
	UINT32 ndp8087_clock_hz;
	UINT32 read_ndp8087_clock_hz;
	_BMSIOCFG write_bms;
	UINT8 ems_megabytes;
	UINT8 read_ems_megabytes;
	UINT16 main_ram;
	UINT16 read_main_ram;
	_BMSIOCFG read_bms;
	PFTBL write_tbl[] = {
	    {"name", PFTYPE_STR, name, sizeof(name)}, {"flag", PFTYPE_BOOL, &flag, 0},
	    {"count", PFTYPE_UINT16, &count, 0},      {"bytes", PFTYPE_BIN, bytes, sizeof(bytes)},
	    {"effect", PFTYPE_UINT8, &effect, 0},     {"win_width", PFTYPE_UINT16, &window_width, 0}};
	PFTBL read_tbl[] = {{"name", PFTYPE_STR, read_name, sizeof(read_name)},
	                    {"flag", PFTYPE_BOOL, &read_flag, 0},
	                    {"count", PFTYPE_UINT16, &read_count, 0},
	                    {"bytes", PFTYPE_BIN, read_bytes, sizeof(read_bytes)},
	                    {"effect", PFTYPE_UINT8, &read_effect, 0},
	                    {"win_width", PFTYPE_UINT16, &read_window_width, 0}};
	INITBL write_bms_tbl[] = {{"Use_BMS_", INITYPE_BOOL, &write_bms.enabled, 0},
	                          {"BMS_Port", INITYPE_HEX16, &write_bms.port, 0},
	                          {"BMS_Size", INITYPE_UINT8, &write_bms.numbanks, 0},
	                          {"ExMemory", INITYPE_UINT8, &ems_megabytes, 0},
	                          {"Main_RAM", INITYPE_UINT16, &main_ram, 0},
	                          {"PacingMs", INITYPE_UINT16, &pacing_ms, 0},
	                          {"NDP8087", INITYPE_BOOL, &ndp8087_enable, 0},
	                          {"NDP8087Hz", INITYPE_UINT32, &ndp8087_clock_hz, 0}};
	INITBL read_bms_tbl[] = {{"Use_BMS_", INITYPE_BOOL, &read_bms.enabled, 0},
	                         {"BMS_Port", INITYPE_HEX16, &read_bms.port, 0},
	                         {"BMS_Size", INITYPE_UINT8, &read_bms.numbanks, 0},
	                         {"ExMemory", INITYPE_UINT8, &read_ems_megabytes, 0},
	                         {"Main_RAM", INITYPE_UINT16, &read_main_ram, 0},
	                         {"PacingMs", INITYPE_UINT16, &read_pacing_ms, 0},
	                         {"NDP8087", INITYPE_BOOL, &read_ndp8087_enable, 0},
	                         {"NDP8087Hz", INITYPE_UINT32, &read_ndp8087_clock_hz, 0}};

	SPRINTF(path, "vaeg-selftest-%lu.ini", (unsigned long)getpid());
	file_delete(path);
	file_cpyname(name, "portable", sizeof(name));
	flag = 1;
	count = 0x1234;
	bytes[0] = 0x12;
	bytes[1] = 0x34;
	bytes[2] = 0xab;
	effect = VAEG_EFFECT_CRT_LITE;
	window_width = 1280;
	pacing_ms = 64;
	ZeroMemory(read_name, sizeof(read_name));
	ems_megabytes = 7;
	read_flag = 0;
	read_count = 0;
	ZeroMemory(read_bytes, sizeof(read_bytes));
	read_effect = 0;
	read_window_width = 0;
	read_pacing_ms = 0;
	write_bms.enabled = TRUE;
	read_ems_megabytes = 0;
	main_ram = 384;
	read_main_ram = 0;
	write_bms.port = BMSIO_PORT_COMPAT;
	write_bms.portmask = BMSIO_PORT_MASK;
	write_bms.numbanks = 32;
	ndp8087_enable = 1;
	ndp8087_clock_hz = 12345678U;
	read_ndp8087_enable = 0;
	read_ndp8087_clock_hz = 0;
	ZeroMemory(&read_bms, sizeof(read_bms));
	read_bms.enabled = BMSIO_DEFAULT_ENABLED;
	read_ems_megabytes = EMSIO_DEFAULT_MEGABYTES;
	ini_read(path, "selftest-bms", read_bms_tbl, NELEMENTS(read_bms_tbl));
	if (read_bms.enabled || read_ems_megabytes)
		return fail("ini", "M142_ABSENT_MEMORY_SETTINGS");

	profile_iniwrite(path, "selftest", write_tbl, NELEMENTS(write_tbl), NULL);
	profile_iniread(path, "selftest", read_tbl, NELEMENTS(read_tbl), NULL);
	ini_write(path, "selftest-bms", write_bms_tbl, NELEMENTS(write_bms_tbl));
	ini_read(path, "selftest-bms", read_bms_tbl, NELEMENTS(read_bms_tbl));
	file_delete(path);

	if (strcmp(read_name, name) != 0) {
		return (fail("ini", "string value did not round-trip"));
	}
	if ((read_flag != flag) || (read_count != count) ||
	    (memcmp(read_bytes, bytes, sizeof(bytes)) != 0) || (read_effect != effect) ||
	    (read_window_width != window_width)) {
		return (fail("ini", "typed values did not round-trip"));
	}
	if ((read_bms.enabled != TRUE) || (read_bms.port != BMSIO_PORT_COMPAT) ||
	    (read_bms.numbanks != 32) || (read_pacing_ms != pacing_ms) ||
	    (read_ems_megabytes != ems_megabytes) || (read_main_ram != main_ram) ||
	    (read_ndp8087_enable != ndp8087_enable) || (read_ndp8087_clock_hz != ndp8087_clock_hz)) {
		return (fail("ini", "BMS/EMS settings did not round-trip"));
	}
	fprintf(stderr, "selftest: ini ok\n");
	return (SUCCESS);
}

static int test_persistence_controls(void) {
	char saved_crt[sizeof(np2oscfg.gui_shader_parameters)];
	const BYTE saved_recording_source = np2oscfg.recording_source;
	const BYTE saved_printer_paper = np2oscfg.printer_paper;
	const BYTE saved_machine_status = np2oscfg.machine_status;
	const BYTE saved_front_panel = np2oscfg.front_panel;
	const BYTE saved_info = np2oscfg.DISPCLK;
	const UINT8 saved_pcg = np2cfg.pcg_enable;
	const UINT8 saved_nmode = np2cfg.v1v2_nmode_enable;
	const UINT8 saved_n80_basic = np2cfg.n80_basic_mode;
	const UINT8 saved_memory_wait = np2cfg.n88_memory_wait;
	char read_crt[sizeof(np2oscfg.gui_shader_parameters)] = {0};
	INITBL crt_table[] = {{"NativeCRTParameters", INITYPE_STR, read_crt, sizeof(read_crt)}};
	char config_path[MAX_PATH];
	char backup_path[MAX_PATH];
	char missing_backup_path[MAX_PATH];
	BYTE saved_backup_memory[0x04000];
	UINT16 saved_main_ram;
	const char *detail;

	SPRINTF(config_path, "vaeg-selftest-%lu.cfg", (unsigned long)getpid());
	SPRINTF(backup_path, "vaeg-selftest-%lu-bkup.dat", (unsigned long)getpid());
	SPRINTF(missing_backup_path, "vaeg-selftest-%lu-missing-bkup.dat", (unsigned long)getpid());
	file_delete(config_path);
	file_delete(backup_path);
	file_delete(missing_backup_path);
	CopyMemory(saved_backup_memory, backupmem, sizeof(saved_backup_memory));
	saved_main_ram = np2cfg.main_ram;
	detail = NULL;

	initsetpath(config_path);
	initsetenabled(TRUE);
	initload();
	if (np2cfg.pcg_enable != saved_pcg || np2cfg.v1v2_nmode_enable != saved_nmode)
		detail = "M142_COMPAT_MISSING_CONFIG";
	milstr_ncpy(saved_crt, np2oscfg.gui_shader_parameters, sizeof(saved_crt));
	milstr_ncpy(np2oscfg.gui_shader_parameters,
	            "VAEG_SHADER_PARAMETERS 1;SCREEN_SIZE=96.5;CURVATURE=0.0299999993;",
	            sizeof(np2oscfg.gui_shader_parameters));
	initsave();
	if (file_attr(config_path) < 0) {
		detail = "explicit configuration path was not written";
	}
	ini_read(config_path, "NekoProjectII", crt_table, NELEMENTS(crt_table));
	if (strcmp(read_crt, np2oscfg.gui_shader_parameters) != 0) {
		detail = "CRT parameters did not round-trip through the main config";
	}
#if defined(VAEG_HOSTDRV_SESSION)
	{
		char saved_dir[MAX_PATH];
		const char test_dir[] = "C:/Synthetic Folder /nested  Folder";
		milstr_ncpy(saved_dir, np2oscfg.hostdrv_dir, sizeof(saved_dir));
		milstr_ncpy(np2oscfg.hostdrv_dir, test_dir, sizeof(np2oscfg.hostdrv_dir));
		initsave();
		np2oscfg.hostdrv_dir[0] = '\0';
		initload();
		if (memcmp(np2oscfg.hostdrv_dir, test_dir, sizeof(test_dir)))
			detail = "M193_HOSTDRV_INI_PATH_BYTES";
		if (vaeg_hostdrv_gui_available() || vaeg_hostdrv_session_status() != VAEG_HOSTDRV_DISCONNECTED)
			detail = "M193_HOSTDRV_PREFERENCE_NOT_GRANT";
		milstr_ncpy(np2oscfg.hostdrv_dir, saved_dir, sizeof(np2oscfg.hostdrv_dir));
	}
#endif
	/* Independent footer visibility and existing per-field choices survive
	 * the real production configuration writer/reader. */
	for (BYTE show = 0; show < 2; show++) {
		for (BYTE lamps = 0; lamps < 2; lamps++) {
			const BYTE info =
			    VAEG_DISPINFO_CPU_CLOCK | (show ? VAEG_DISPINFO_FRAME : VAEG_DISPINFO_FPS);
			np2oscfg.machine_status = show;
			np2oscfg.front_panel = lamps;
			np2oscfg.DISPCLK = info;
			initsave();
			np2oscfg.machine_status = !show;
			np2oscfg.front_panel = !lamps;
			np2oscfg.DISPCLK = 0;
			initload();
			if (np2oscfg.machine_status != show || np2oscfg.front_panel != lamps ||
			    np2oscfg.DISPCLK != info)
				detail = "independent information/panel settings did not round-trip";
		}
	}
	/* Exercise the production table and loader, not a parallel preference table. */
	for (BYTE source = VAEG_RECORDING_SOURCE_NATIVE; source < VAEG_RECORDING_SOURCE_COUNT;
	     source++) {
		np2oscfg.recording_source = source;
		initsave();
		np2oscfg.recording_source = (BYTE)(1 - source);
		initload();
		if (np2oscfg.recording_source != source) {
			detail = "recording source did not survive configuration reload";
		}
	}
	for (UINT8 mode = N80_BOOT_AUTO; mode <= N80_BOOT_SR; mode++) {
		np2cfg.n80_basic_mode = mode;
		initsave();
		np2cfg.n80_basic_mode = 0xff;
		initload();
		if (np2cfg.n80_basic_mode != mode)
			detail = "M144A_N80_BOOT_CONFIG";
	}
	np2cfg.n80_basic_mode = saved_n80_basic;
	/* M209: the mkII switch is saved independently of the M198 setup item. */
	const DIPSW_MODEL *mk2 = dipsw_model("PC-8801mkII");
	const UINT32 saved_mkii = dipsw_stored(mk2);
	for (UINT8 wait = 0; wait < 2; wait++) {
		const UINT32 bits = dipsw_factory(mk2) | (wait ? 0 : DIPSW_MKII_SW17);
		dipsw_set(mk2, bits);
		np2cfg.n88_memory_wait = wait;
		initsave();
		dipsw_set(mk2, DIPSW_UNSET);
		np2cfg.n88_memory_wait = (UINT8)!wait;
		initload();
		if (np2cfg.n88_memory_wait != wait)
			detail = "M198_MEMWAIT_CONFIG";
		if (dipsw_stored(mk2) != bits)
			detail = "M209_MKII_CONFIG";
	}
	dipsw_set(mk2, saved_mkii);
	np2cfg.n88_memory_wait = saved_memory_wait;
	/* Requested defaults must not replace explicit ON/OFF selections. */
	for (UINT8 pcg = 0; pcg < 2; pcg++) {
		for (UINT8 nmode = 0; nmode < 2; nmode++) {
			np2cfg.pcg_enable = pcg;
			np2cfg.v1v2_nmode_enable = nmode;
			initsave();
			np2cfg.pcg_enable = !pcg;
			np2cfg.v1v2_nmode_enable = !nmode;
			initload();
			if (np2cfg.pcg_enable != pcg || np2cfg.v1v2_nmode_enable != nmode)
				detail = "M142_COMPAT_EXPLICIT_SETTINGS";
		}
	}
	/* M164: the paper of the next printer PDF job; an invalid value is A4. */
	for (BYTE paper = PRINTER_PDF_PAPER_A4; paper < PRINTER_PDF_PAPER_COUNT; paper++) {
		np2oscfg.printer_paper = paper;
		initsave();
		np2oscfg.printer_paper = (BYTE)(1 - paper);
		initload();
		if (np2oscfg.printer_paper != paper)
			detail = "M164_PRINTER_PAPER_CONFIG";
	}
	np2oscfg.printer_paper = 7;
	initsave();
	np2oscfg.printer_paper = PRINTER_PDF_PAPER_C15;
	initload();
	if (np2oscfg.printer_paper != PRINTER_PDF_PAPER_A4)
		detail = "M164_PRINTER_PAPER_INVALID";
	np2oscfg.printer_paper = saved_printer_paper;
	np2oscfg.recording_source = 255;
	initsave();
	np2oscfg.recording_source = VAEG_RECORDING_SOURCE_DISPLAYED;
	initload();
	if (np2oscfg.recording_source != VAEG_RECORDING_SOURCE_NATIVE) {
		detail = "invalid recording source did not fall back to Native";
	}
	/* A pre-preference config keeps the startup Native default. */
	{
		FILEH legacy = file_create(config_path);
		const char section[] = "[NekoProjectII]\n";
		if (legacy == FILEH_INVALID) {
			detail = "legacy recording configuration fixture was not created";
		} else {
			if (file_write(legacy, section, sizeof(section) - 1) != sizeof(section) - 1) {
				detail = "legacy recording configuration fixture was not written";
			}
			file_close(legacy);
			np2oscfg.recording_source = VAEG_RECORDING_SOURCE_NATIVE;
			np2oscfg.machine_status = 1;
			np2oscfg.front_panel = saved_front_panel;
			np2oscfg.DISPCLK = saved_info;
			np2cfg.pcg_enable = saved_pcg;
			np2cfg.v1v2_nmode_enable = saved_nmode;
			initload();
			if (np2cfg.pcg_enable != saved_pcg || np2cfg.v1v2_nmode_enable != saved_nmode)
				detail = "M142_COMPAT_ABSENT_KEYS";
			if (np2oscfg.machine_status != 1 || np2oscfg.front_panel != saved_front_panel ||
			    np2oscfg.DISPCLK != saved_info)
				detail = "legacy config changed footer defaults or existing choices";
			if (np2oscfg.recording_source != VAEG_RECORDING_SOURCE_NATIVE) {
				detail = "missing recording preference changed the Native default";
			}
		}
	}
	np2oscfg.recording_source = saved_recording_source;
	np2oscfg.machine_status = saved_machine_status;
	np2oscfg.front_panel = saved_front_panel;
	np2oscfg.DISPCLK = saved_info;
	np2cfg.pcg_enable = saved_pcg;
	np2cfg.v1v2_nmode_enable = saved_nmode;
	np2cfg.n80_basic_mode = saved_n80_basic;
	milstr_ncpy(np2oscfg.gui_shader_parameters, saved_crt, sizeof(saved_crt));
	file_delete(config_path);
	initsetenabled(FALSE);
	initsave();
	if ((detail == NULL) && (file_attr(config_path) >= 0)) {
		detail = "disabled configuration persistence wrote a file";
	}
	initsetpath(NULL);
	initsetenabled(TRUE);

	bkupmemva_setpath(backup_path);
	bkupmemva_setenabled(TRUE);
	bkupmemva_save();
	if ((detail == NULL) && (file_attr(backup_path) < 0)) {
		detail = "explicit backup-memory path was not written";
	}
	file_delete(backup_path);
	bkupmemva_setenabled(FALSE);
	bkupmemva_save();
	if ((detail == NULL) && (file_attr(backup_path) >= 0)) {
		detail = "disabled backup-memory persistence wrote a file";
	}
	bkupmemva_setpath(missing_backup_path);
	bkupmemva_setenabled(TRUE);
	np2cfg.main_ram = 640;
	ZeroMemory(backupmem, sizeof(backupmem));
	backupmem[0] = 0xa5;
	bkupmemva_load();
	if ((detail == NULL) && ((backupmem[0] != 0) || (backupmem[0x1fc4] != 0x64) ||
	                         (backupmem[0x1fc8] != 0x4b) || (backupmem[0x1fc9] != 0x5a) ||
	                         (backupmem[0x1fca] != 0x4d) || (backupmem[0x1fcd] != 0x48))) {
		detail = "missing backup-memory image was not seeded from Main_RAM";
	}
	np2cfg.main_ram = saved_main_ram;
	CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
	bkupmemva_setpath(NULL);
	bkupmemva_setenabled(TRUE);
	file_delete(config_path);
	file_delete(backup_path);
	file_delete(missing_backup_path);

	if (detail != NULL) {
		return (fail("persistence controls", detail));
	}
	fprintf(stderr, "selftest: persistence controls ok\n");
	return (SUCCESS);
}

/* M106: on a signed record the boot-disk bit B1FC4h bit 7 is always cleared
 * without a fixed disk and, with Boot_FixedDisk on, set with one, with a
 * checksum the ROM accepts; unsigned records are left alone. */
static BYTE boot_fixed_disk_sum(void) {
	BYTE sum = 0;
	int j;

	for (j = 0; j < 8; j++) {
		sum = (BYTE)(sum + backupmem[0x1fc0 + j]);
	}
	return (sum);
}

static int test_boot_fixed_disk(void) {
	static BYTE saved[0x04000];
	const UINT8 saved_flag = np2cfg.boot_fixed_disk;
	const char *problem = NULL;

	CopyMemory(saved, backupmem, sizeof(saved));
	ZeroMemory(backupmem, sizeof(backupmem));
	backupmem[0x1fc4] = 0x64;
	backupmem[0x1fc6] = 0xf9;
	backupmem[0x1fc8] = 0x4b;
	backupmem[0x1fc9] = 0x5a;
	backupmem[0x1fca] = 0x4d;
	np2cfg.boot_fixed_disk = 0;
	bkupmemva_sync_bootdisk(TRUE);
	if (backupmem[0x1fc4] != 0x64) {
		problem = "set with Boot_FixedDisk off";
	}
	backupmem[0x1fc4] = 0xe4;
	bkupmemva_sync_bootdisk(FALSE);
	if ((problem == NULL) &&
	    ((backupmem[0x1fc4] != 0x64) || (backupmem[0x1fcd] != boot_fixed_disk_sum()))) {
		problem = "left set without a fixed disk with Boot_FixedDisk off";
	}
	np2cfg.boot_fixed_disk = 1;
	bkupmemva_sync_bootdisk(TRUE);
	if ((problem == NULL) &&
	    ((backupmem[0x1fc4] != 0xe4) || (backupmem[0x1fcd] != boot_fixed_disk_sum()))) {
		problem = "not set, or wrong checksum, with a fixed disk";
	}
	bkupmemva_sync_bootdisk(FALSE);
	if ((problem == NULL) &&
	    ((backupmem[0x1fc4] != 0x64) || (backupmem[0x1fcd] != boot_fixed_disk_sum()))) {
		problem = "not cleared, or wrong checksum, without a fixed disk";
	}
	backupmem[0x1fc8] = 0x00;
	bkupmemva_sync_bootdisk(TRUE);
	if ((problem == NULL) && (backupmem[0x1fc4] != 0x64)) {
		problem = "an unsigned record was changed";
	}
	np2cfg.boot_fixed_disk = saved_flag;
	CopyMemory(backupmem, saved, sizeof(saved));
	if (problem != NULL) {
		return (fail("boot fixed disk", problem));
	}
	fprintf(stderr, "selftest: boot fixed disk ok\n");
	return (SUCCESS);
}

static int test_main_ram_configuration(void) {
	static const UINT16 capacities[] = {256, 384, 512, 640};
	BYTE saved_backup_memory[0x04000];
	UINT16 saved_main_ram;
	UINT16 capacity;
	UINT32 limit;
	BYTE saved_below;
	BYTE saved_above;
	BYTE checksum;
	int i;
	int j;

	saved_main_ram = np2cfg.main_ram;
	CopyMemory(saved_backup_memory, backupmem, sizeof(saved_backup_memory));
	for (i = 0; i < NELEMENTS(capacities); i++) {
		capacity = capacities[i];
		np2cfg.main_ram = capacity;
		pccore_mainram_reset();
		limit = pccore_mainram_limit();
		if ((pccore_mainram_kb() != capacity) || (limit != (UINT32)capacity * 1024)) {
			np2cfg.main_ram = saved_main_ram;
			pccore_mainram_reset();
			CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
			return (fail("Main_RAM", "capacity normalization failed"));
		}

		/* Build a BIOS-shaped record only for this host-side configuration test. */
		ZeroMemory(backupmem, sizeof(backupmem));
		backupmem[0x1fc2] = 0xdb;
		backupmem[0x1fc3] = 0x02;
		backupmem[0x1fc4] = (BYTE)(0x60 | ((capacity / 128) - 1));
		backupmem[0x1fc5] = 0x04;
		backupmem[0x1fc6] = 0xf9;
		backupmem[0x1fc7] = 0x0a;
		backupmem[0x1fc8] = 0x4b;
		backupmem[0x1fc9] = 0x5a;
		backupmem[0x1fca] = 0x4d;
		backupmem[0x1fcb] = 0xff;
		backupmem[0x1fcc] = 0xff;
		checksum = 0;
		for (j = 0; j < 8; j++) {
			checksum = (BYTE)(checksum + backupmem[0x1fc0 + j]);
		}
		backupmem[0x1fcd] = checksum;
		if (backupmem[0x1fc4] != (BYTE)(0x60 | ((capacity / 128) - 1)) ||
		    backupmem[0x1fc8] != 0x4b || backupmem[0x1fc9] != 0x5a || backupmem[0x1fca] != 0x4d ||
		    backupmem[0x1fcd] != checksum) {
			np2cfg.main_ram = saved_main_ram;
			pccore_mainram_reset();
			CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
			return (fail("Main_RAM", "backup-memory capacity record failed"));
		}

		saved_below = mem[limit - 1];
		upd9002_mainram_write(limit - 1, 0x5a);
		if (upd9002_mainram_read(limit - 1) != 0x5a) {
			np2cfg.main_ram = saved_main_ram;
			pccore_mainram_reset();
			mem[limit - 1] = saved_below;
			CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
			return (fail("Main_RAM", "last installed byte was not writable"));
		}
		mem[limit - 1] = saved_below;
		if (limit < UPD9002_MAINRAM_LIMIT) {
			saved_above = mem[limit];
			upd9002_mainram_write(limit, 0xa5);
			if (upd9002_mainram_read(limit) != 0xff) {
				np2cfg.main_ram = saved_main_ram;
				pccore_mainram_reset();
				mem[limit] = saved_above;
				CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
				return (fail("Main_RAM", "uninstalled byte was accessible"));
			}
			mem[limit] = saved_above;
		}
	}
	np2cfg.main_ram = saved_main_ram;
	pccore_mainram_reset();
	CopyMemory(backupmem, saved_backup_memory, sizeof(saved_backup_memory));
	fprintf(stderr, "selftest: Main_RAM physical ceiling ok\n");
	return (SUCCESS);
}

static int test_va_layer_display(void) {
	BOOL saved[VAEG_VA_LAYER_COUNT];
	UINT layer;

	for (layer = 0; layer < VAEG_VA_LAYER_COUNT; layer++) {
		saved[layer] = scrndrawva_layer_enabled(layer);
		if (!saved[layer]) {
			return (fail("VA layer display", "default layer is disabled"));
		}
		scrndrawva_set_layer_enabled(layer, FALSE);
		if (scrndrawva_layer_enabled(layer)) {
			return (fail("VA layer display", "layer disable was ignored"));
		}
		scrndrawva_set_layer_enabled(layer, TRUE);
		if (!scrndrawva_layer_enabled(layer)) {
			return (fail("VA layer display", "layer enable was ignored"));
		}
	}
	if (scrndrawva_layer_enabled(VAEG_VA_LAYER_COUNT)) {
		return (fail("VA layer display", "invalid layer was accepted"));
	}
	for (layer = 0; layer < VAEG_VA_LAYER_COUNT; layer++) {
		scrndrawva_set_layer_enabled(layer, saved[layer]);
	}
	fprintf(stderr, "selftest: VA layer display ok\n");
	return (SUCCESS);
}

static int test_va_cursor_sprite_enable(void) {
	_TSP saved_tsp;
	BYTE saved_sprites[0x100];
	BYTE saved_pattern[4];
	BYTE saved_raster[0x400];
	BOOL saved_textmem_dirty;
	const UINT16 sprite_table = 0x4000;
	const UINT16 descriptor = sprite_table + 31 * 8;
	const UINT16 pattern = 0x2000;
	int result;

	saved_tsp = tsp;
	CopyMemory(saved_sprites, textmem + sprite_table, sizeof(saved_sprites));
	CopyMemory(saved_pattern, textmem + pattern, sizeof(saved_pattern));
	CopyMemory(saved_raster, sprraster, sizeof(saved_raster));
	saved_textmem_dirty = textmem_dirty;
	ZeroMemory(textmem + sprite_table, sizeof(saved_sprites));
	ZeroMemory(textmem + pattern, sizeof(saved_pattern));
	textmem[pattern] = 0x40;
	STOREINTELWORD(textmem + descriptor + 4, pattern / 2);

	ZeroMemory(&tsp, sizeof(tsp));
	tsp.spron = TRUE;
	tsp.sprtable = sprite_table;
	tsp.curn = 31;
	tsp.ce = TRUE;
	tsp.dspon = TRUE; /* M117: the cursor needs the text display */
	makesprva_blankraster();
	makesprva_begin();
	makesprva_raster();
	result = sprraster[0] == 4
	             ? SUCCESS
	             : fail("VA cursor sprite", "CURDEF.CE did not enable the selected sprite");

	if (result == SUCCESS) {
		tsp.ce = FALSE;
		makesprva_blankraster();
		makesprva_begin();
		makesprva_raster();
		if (sprraster[0] != 0) {
			result = fail("VA cursor sprite",
			              "disabled cursor remained visible with descriptor SW clear");
		}
	}

	if (result == SUCCESS) {
		STOREINTELWORD(textmem + descriptor, 0x0200);
		tsp.be = TRUE;
		tsp.blinkcnt2 = 0x08;
		makesprva_blankraster();
		makesprva_begin();
		makesprva_raster();
		if (sprraster[0] != 4) {
			result =
			    fail("VA cursor sprite", "cursor blink state changed an ordinary enabled sprite");
		}
	}

	tsp = saved_tsp;
	CopyMemory(textmem + sprite_table, saved_sprites, sizeof(saved_sprites));
	CopyMemory(textmem + pattern, saved_pattern, sizeof(saved_pattern));
	CopyMemory(sprraster, saved_raster, sizeof(saved_raster));
	textmem_dirty = saved_textmem_dirty;
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: VA cursor sprite enable ok\n");
	}
	return (result);
}

/* M168: exercise the real descriptor-to-raster path. Each case seeds the
 * legacy byte address, so a false alias cannot pass by reading blank TVRAM. */
static int test_va_sprite_spda(void) {
	static const struct {
		UINT16 spda;
		UINT16 bytes;
		BOOL missing;
	} cases[] = {
	    {0x0000, 0x0000, FALSE}, {0x0800, 0x1000, FALSE}, {0x3ffe, 0x7ffc, FALSE},
	    {0x4000, 0x8000, TRUE},  {0x5500, 0xaa00, TRUE},  {0x7f00, 0xfe00, TRUE},
	    {0x7fff, 0xfffe, TRUE},  {0x8000, 0x8000, FALSE}, {0x9500, 0xaa00, FALSE},
	    {0xbffe, 0xfffc, FALSE}, {0xc000, 0x0000, TRUE},  {0xc800, 0x1000, TRUE},
	    {0xfe00, 0x7c00, TRUE},  {0xffff, 0x7ffe, TRUE},
	};
	const _TSP saved_tsp = tsp;
	const UINT saved_model = pccore.model_va;
	const BOOL saved_88 = memoryva_88_mode;
	const BOOL saved_va91 = va91.cfg.enabled;
	const UINT16 table = 0x4000;
	BYTE saved_table[0x100], saved_raster[0x400];
	const char *problem = NULL;
	UINT model, i, md, row, x;

	CopyMemory(saved_table, textmem + table, sizeof(saved_table));
	CopyMemory(saved_raster, sprraster, sizeof(saved_raster));
	ZeroMemory(textmem + table, sizeof(saved_table));
	ZeroMemory(&tsp, sizeof(tsp));
	tsp.sprtable = table;
	tsp.spron = tsp.dspon = TRUE;
	STOREINTELWORD(textmem + table, 0x0200);
	STOREINTELWORD(textmem + table + 6, 0x0058); /* FG 5, BG 8 */

	for (model = 0; model < 4 && !problem; model++) {
		pccore.model_va = (model == 1) ? PCMODEL_VA2 : PCMODEL_VA1;
		va91.cfg.enabled = (model == 2);
		memoryva_88_mode = (model == 3);
		for (i = 0; i < NELEMENTS(cases) && !problem; i++) {
			BYTE *pattern = textmem + cases[i].bytes;
			BYTE saved_pattern[16];
			const BOOL missing = model < 2 && cases[i].missing;
			CopyMemory(saved_pattern, pattern, sizeof(saved_pattern));
			ZeroMemory(pattern, sizeof(saved_pattern));
			for (row = 0; row < 4; row++) {
				pattern[row * 4] = 0x80 >> row;
				pattern[row * 4 + 1] = 0x03;
			}
			STOREINTELWORD(textmem + table + 4, cases[i].spda);
			for (md = 0; md < 2 && !problem; md++) {
				const UINT width = md ? 32 : 8;
				STOREINTELWORD(textmem + table + 2, (md ? 0x0400 : 0) | 16);
				makesprva_begin();
				for (row = 0; row < 4 && !problem; row++) {
					makesprva_raster();
					for (x = 0; x < width; x++) {
						BYTE expected;
						if (md) {
							expected = (missing || x == row || x == 14 || x == 15) ? 5 : 8;
						} else {
							expected = missing ? 15 : (x == 0 ? 8 >> row : (x == 3 ? 3 : 0));
						}
						if (sprraster[16 + x] != expected) {
							fprintf(stderr, "SPDA %04x variant %u mode %u row %u x %u\n",
							        cases[i].spda, model, md, row, x);
							problem = missing ? "M168_SPDA_FALSE_ALIAS" : "M168_SPDA_VALID_FETCH";
							break;
						}
					}
					if (!problem && (sprraster[15] || sprraster[16 + width])) {
						problem = "M168_SPDA_RASTER_EXTENT";
					}
				}
			}
			CopyMemory(pattern, saved_pattern, sizeof(saved_pattern));
		}
	}
	if (!problem) {
		const UINT16 back_pattern = 0x2000;
		BYTE saved_back[16];
		CopyMemory(saved_back, textmem + back_pattern, sizeof(saved_back));
		FillMemory(textmem + back_pattern, sizeof(saved_back), 0x77);
		pccore.model_va = PCMODEL_VA2;
		va91.cfg.enabled = FALSE;
		memoryva_88_mode = FALSE;
		tsp.hspn = 31;
		STOREINTELWORD(textmem + table + 2, 0x0400 | 16);
		STOREINTELWORD(textmem + table + 4, 0x5500);
		STOREINTELWORD(textmem + table + 8, 0x0200);
		STOREINTELWORD(textmem + table + 10, 16);
		STOREINTELWORD(textmem + table + 12, back_pattern / 2);
		/* All-one mono data selects the transparent FG even if BC is on. */
		for (i = 0; i < 2 && !problem; ++i) {
			STOREINTELWORD(textmem + table + 6, i ? 8 : 0);
			tsp.sprov = 0;
			makesprva_begin();
			makesprva_raster();
			if (sprraster[16] != 7) {
				problem = "M168_SPDA_MONO_TRANSPARENCY";
			}
			makesprva_begin();
			if (!problem && (tsp.sprov & 0x20)) {
				problem = "M168_SPDA_MONO_COLLISION";
			}
		}
		CopyMemory(textmem + back_pattern, saved_back, sizeof(saved_back));
	}
	/* Publish/discard any fixture collision state before restoring tsp. */
	makesprva_begin();
	tsp = saved_tsp;
	pccore.model_va = saved_model;
	memoryva_88_mode = saved_88;
	va91.cfg.enabled = saved_va91;
	CopyMemory(textmem + table, saved_table, sizeof(saved_table));
	CopyMemory(sprraster, saved_raster, sizeof(saved_raster));
	if (problem) {
		return fail("VA sprite SPDA", problem);
	}
	fprintf(stderr, "selftest: VA sprite SPDA ok\n");
	return SUCCESS;
}

/* M141: sprites need DSPON; a raster line takes SPRVA_LINE_BYTES (300) of
 * image and a cost of 4 a sprite, from the front; collisions reach the
 * status's SC and SPROV at the next frame (TSPSPR, issue #67). */
static int test_va_sprite_line(void) {
	_TSP saved_tsp;
	BYTE saved_sprites[0x100];
	BYTE saved_pattern[0x100];
	BYTE saved_raster[0x400];
	BOOL saved_textmem_dirty;
	const UINT16 sprite_table = 0x4000;
	const UINT16 pattern = 0x2000;
	int result;
	int i;

	saved_tsp = tsp;
	CopyMemory(saved_sprites, textmem + sprite_table, sizeof(saved_sprites));
	CopyMemory(saved_pattern, textmem + pattern, sizeof(saved_pattern));
	CopyMemory(saved_raster, sprraster, sizeof(saved_raster));
	saved_textmem_dirty = textmem_dirty;

	/* 20 sprites of 32 dots, 16 colours (16 bytes a line), side by side
	 * on line 0: 15 x (16 + 4) = 300 fit, the 16th does not. */
	ZeroMemory(textmem + sprite_table, sizeof(saved_sprites));
	FillMemory(textmem + pattern, sizeof(saved_pattern), 0x11);
	for (i = 0; i < 20; i++) {
		STOREINTELWORD(textmem + sprite_table + i * 8, (3 << 10) | 0x0200);
		STOREINTELWORD(textmem + sprite_table + i * 8 + 2, (3 << 11) | (i * 32));
		STOREINTELWORD(textmem + sprite_table + i * 8 + 4, pattern / 2);
	}
	ZeroMemory(&tsp, sizeof(tsp));
	tsp.spron = TRUE;
	tsp.dspon = TRUE;
	tsp.sprtable = sprite_table;
	tsp.hspn = 31;
	tsp.curn = 31;
	makesprva_blankraster();
	makesprva_begin();
	makesprva_raster();
	result = (sprraster[14 * 32] == 1 && sprraster[15 * 32] == 0 && sprraster[19 * 32] == 0)
	             ? SUCCESS
	             : fail("VA sprite line", "the line's bytes did not stop the 16th sprite");

	if (result == SUCCESS) {
		tsp.dspon = FALSE;
		makesprva_blankraster();
		makesprva_begin();
		makesprva_raster();
		if (sprraster[0] != 0) {
			result = fail("VA sprite line", "a sprite showed without DSPON");
		}
	}

	if (result == SUCCESS) {
		/* Sprite 1 over sprite 0: a collision, reported at the next frame. */
		tsp.dspon = TRUE;
		STOREINTELWORD(textmem + sprite_table + 8 + 2, (3 << 11) | 8);
		makesprva_begin();
		makesprva_raster();
		makesprva_begin();
		if (!(tsp.status & 0x20) || !(tsp.sprov & 0x20)) {
			result = fail("VA sprite line", "a collision did not set SC and SPROV");
		}
	}

	tsp = saved_tsp;
	CopyMemory(textmem + sprite_table, saved_sprites, sizeof(saved_sprites));
	CopyMemory(textmem + pattern, saved_pattern, sizeof(saved_pattern));
	CopyMemory(sprraster, saved_raster, sizeof(saved_raster));
	textmem_dirty = saved_textmem_dirty;
	if (result == SUCCESS) {
		fprintf(stderr, "selftest: VA sprite line ok\n");
	}
	return (result);
}

static int test_runtime_speed(void) {
	VAEG_RUNTIME_SPEED speed;
	VAEG_MACHINE_STATUS status;
	char text[256], normal[256];
	UINT i;
	ZeroMemory(&status, sizeof(status));
	milstr_ncpy(status.machine, "PC-88VA2/3", sizeof(status.machine));
	milstr_ncpy(status.mode, "V2H", sizeof(status.mode));
	status.cpu_hz = 8000000;
	status.sgp_hz = 8000000;
	status.has_sgp = TRUE;
	vaeg_runtime_speed_reset(&speed);
	if (vaeg_runtime_speed_update(&speed, 0, 0, 8000000, 8000000, 1) || speed.valid ||
	    vaeg_runtime_speed_update(&speed, 0, 0, 8000000, 8000000, 1))
		return fail("runtime speed", "M143_WARMUP");
	if (!vaeg_runtime_speed_update(&speed, 1000, 64000000, 8000000, 8000000, 1) || !speed.valid ||
	    speed.speed != 8.0 || speed.equivalent_mhz != 64.0)
		return fail("runtime speed", "M143_GUEST_TIME_RATIO");
	machine_status_speed_line(text, sizeof(text), &status,
	                          VAEG_DISPINFO_CPU_CLOCK | VAEG_DISPINFO_FPS, 300, 480, &speed, TRUE,
	                          FALSE, 0);
	if (!strstr(text, "CPU 8MHz") || !strstr(text, "約64.0MHz相当") || !strstr(text, "8.0倍") ||
	    !strstr(text, "描画 30.0 FPS"))
		return fail("runtime speed", "M143_DISTINCT_DRAW_SPEED");
	machine_status_speed_line(text, sizeof(text), &status,
	                          VAEG_DISPINFO_CPU_CLOCK | VAEG_DISPINFO_FPS, 300, 480, &speed, TRUE,
	                          FALSE, 2);
	if (strstr(text, "相当") || strstr(text, "PC-88VA2/3") || !strstr(text, "8.0倍"))
		return fail("runtime speed", "M143_COMPACT");
	machine_status_speed_line(text, sizeof(text), &status, VAEG_DISPINFO_FPS, 300, 480, &speed,
	                          TRUE, TRUE, 0);
	if (!strstr(text, "一時停止") || strstr(text, "8.0倍") || strstr(text, "64.0"))
		return fail("runtime speed", "M143_PAUSED");
	machine_status_line(normal, sizeof(normal), &status, VAEG_DISPINFO_FPS, 600, 0);
	machine_status_speed_line(text, sizeof(text), &status, VAEG_DISPINFO_FPS, 600, 0, &speed, FALSE,
	                          FALSE, 0);
	if (strcmp(text, normal))
		return fail("runtime speed", "M143_NORMAL_COMPATIBILITY");
	/* Policy/CPU/domain transitions start a fresh window, never stale MHz. */
	for (i = 0; i < 3; ++i) {
		vaeg_runtime_speed_reset(&speed);
		vaeg_runtime_speed_update(&speed, 0, 0, 8000000, 8000000, 1);
		vaeg_runtime_speed_update(&speed, 1000, 64000000, 8000000, 8000000, 1);
		if (vaeg_runtime_speed_update(&speed, 1100, 65000000, i == 0 ? 4000000 : 8000000,
		                              i == 1 ? 4000000 : 8000000, i == 2 ? 0 : 1) ||
		    speed.valid)
			return fail("runtime speed", "M143_MIXED_EPOCH");
	}
	vaeg_runtime_speed_reset(&speed);
	vaeg_runtime_speed_update(&speed, UINT32_MAX - 499, 1000, 1000, 8000000, 0);
	if (!vaeg_runtime_speed_update(&speed, 500, 2000, 1000, 8000000, 0) || speed.speed != 1.0)
		return fail("runtime speed", "M143_HOST_WRAP");
	if (vaeg_runtime_speed_update(&speed, 1500, 0, 1000, 8000000, 0) || speed.valid)
		return fail("runtime speed", "M143_CLOCK_REWIND");
	if (vaeg_runtime_speed_update(&speed, 2500, 1000, 0, 8000000, 0) || speed.valid)
		return fail("runtime speed", "M143_ZERO_CLOCK");
	vaeg_runtime_speed_reset(&speed);
	vaeg_runtime_speed_update(&speed, 0, 0, 8000000, 8000000, 0);
	/* Irregular guest-time increments; no frame-count/rate assumption. */
	vaeg_runtime_speed_update(&speed, 200, 1000000, 8000000, 8000000, 0);
	vaeg_runtime_speed_update(&speed, 600, 6000000, 8000000, 8000000, 0);
	if (!vaeg_runtime_speed_update(&speed, 1000, 8000000, 8000000, 8000000, 0) ||
	    speed.speed != 1.0)
		return fail("runtime speed", "M143_VARIABLE_FRAMES");
	if (vaeg_runtime_speed_update(&speed, 12000, 16000000, 8000000, 8000000, 0) || speed.valid)
		return fail("runtime speed", "M143_STALE_WINDOW");
	vaeg_runtime_speed_reset(&speed);
	if (speed.valid || speed.started || speed.speed != 0.0)
		return fail("runtime speed", "M143_RESET");
	fprintf(stderr, "selftest: M143 runtime speed contracts ok\n");
	return SUCCESS;
}

static int test_framedisp(void) {
	VAEG_FRAMEDISP state;

	vaeg_framedisp_reset(&state, 1000, 100);
	if (vaeg_framedisp_update(&state, 2999, 220) != FALSE) {
		return (fail("framedisp", "measurement renewed before two seconds"));
	}
	if ((vaeg_framedisp_update(&state, 3000, 220) != TRUE) || (state.fps_tenths != 600)) {
		return (fail("framedisp", "60.0 FPS measurement is incorrect"));
	}
	if (vaeg_framedisp_update(&state, 4000, 280) != FALSE) {
		return (fail("framedisp", "measurement interval was not restarted"));
	}
	if ((vaeg_framedisp_update(&state, 5000, 280) != TRUE) || (state.fps_tenths != 300)) {
		return (fail("framedisp", "30.0 FPS measurement is incorrect"));
	}
	vaeg_framedisp_reset(&state, 0, 0);
	if ((vaeg_framedisp_update(&state, 2000, 0) != TRUE) || (state.fps_tenths != 0)) {
		return (fail("framedisp", "zero-draw interval is incorrect"));
	}
	vaeg_framedisp_reset(&state, 0xffffffffU - 1000U, 0xffffffffU - 3U);
	if ((vaeg_framedisp_update(&state, 999, 116) != TRUE) || (state.fps_tenths != 600)) {
		return (fail("framedisp", "counter wrap handling is incorrect"));
	}
	if (vaeg_framedisp_update(NULL, 0, 0) != FALSE) {
		return (fail("framedisp", "NULL state was accepted"));
	}
	/* M142: neither measurement nor decimal output may lose a hundreds digit. */
	{
		static const UINT32 rates[] = {320, 999, 1000, 1320, 9999, 10000};
		UINT i;
		for (i = 0; i < NELEMENTS(rates); i++) {
			VAEG_MACHINE_STATUS status;
			char text[256], expected[32];
			ZeroMemory(&status, sizeof(status));
			vaeg_framedisp_reset(&state, 0, 0);
			if (!vaeg_framedisp_update(&state, 10000, rates[i]) || state.fps_tenths != rates[i])
				return fail("framedisp", "M142_FPS_MEASUREMENT");
			machine_status_line(text, sizeof(text), &status, VAEG_DISPINFO_FPS, state.fps_tenths,
			                    0);
			snprintf(expected, sizeof(expected), " | %u.%uFPS", rates[i] / 10, rates[i] % 10);
			if (!strstr(text, expected))
				return fail("framedisp", "M142_FPS_DIGITS");
		}
	}
	vaeg_framedisp_reset(NULL, 0, 0);
	if (test_runtime_speed() != SUCCESS)
		return FAILURE;
	fprintf(stderr, "selftest: frame display ok\n");
	return (SUCCESS);
}

static int test_clockscale(void) {
	CLOCKSCALE scale;
	UINT64 total;
	UINT index;
	UINT saved_config_multiple;
	UINT saved_baseclock;
	static const UINT cpu_multipliers[] = {1, 2, 4, 8, 32};

	if ((clockscale_configure(&scale, 1, 0) != FAILURE) ||
	    (clockscale_configure(NULL, 1, 1) != FAILURE)) {
		return (fail("clockscale", "invalid ratio was accepted"));
	}
	if (clockscale_configure(&scale, 2, 3) != SUCCESS) {
		return (fail("clockscale", "x3 CPU ratio was rejected"));
	}
	total = 0;
	for (index = 0; index < 30000; index++) {
		total += clockscale_apply(&scale, 1);
	}
	if ((total != 20000) || (scale.remainder != 0)) {
		return (fail("clockscale", "fractional carry drifted"));
	}
	clockscale_configure(&scale, 2, 32);
	if ((clockscale_apply(&scale, 15) != 0) || (clockscale_apply(&scale, 1) != 1)) {
		return (fail("clockscale", "small CPU slices lost their remainder"));
	}
	clockscale_configure(&scale, 32, 1);
	if (clockscale_apply(&scale, 0xffffffffU) != (UINT64)0xffffffffU * 32) {
		return (fail("clockscale", "wide multiplication overflowed"));
	}
	clockscale_configure(&scale, 2, 3);
	(void)clockscale_apply(&scale, 1);
	clockscale_reset(&scale);
	if (scale.remainder != 0) {
		return (fail("clockscale", "reset retained a remainder"));
	}
	if (!pccore_cpu_multiple_valid(1) || !pccore_cpu_multiple_valid(2) ||
	    !pccore_cpu_multiple_valid(3) || !pccore_cpu_multiple_valid(4) ||
	    !pccore_cpu_multiple_valid(8) || !pccore_cpu_multiple_valid(32) ||
	    pccore_cpu_multiple_valid(0) || pccore_cpu_multiple_valid(33)) {
		return (fail("clockscale", "CPU multiplier validation failed"));
	}
	saved_config_multiple = np2cfg.multiple;
	saved_baseclock = pccore.baseclock;
	pccore.baseclock = PCBASECLOCK40;
	for (index = 0; index < NELEMENTS(cpu_multipliers); index++) {
		np2cfg.multiple = cpu_multipliers[index];
		pccore_clockrestore();
		if ((pccore.multiple != PCCORE_STANDARD_MULTIPLE) ||
		    (pccore.realclock != PCBASECLOCK40 * PCCORE_STANDARD_MULTIPLE) ||
		    (pccore_cpu_multiple() != cpu_multipliers[index]) ||
		    (pccore_cpu_clock() != PCBASECLOCK40 * cpu_multipliers[index])) {
			np2cfg.multiple = saved_config_multiple;
			pccore.baseclock = saved_baseclock;
			pccore_clockrestore();
			return (fail("clockscale", "CPU scaling changed machine time"));
		}
	}
	/* M105 CPU speed: cycles cost 100 / percent in V30 and compatible mode;
	 * the CPU clock multiplier applies to both modes, and V1/V2 S halves the
	 * compatible-mode clock (twice the cost). */
	{
		static const struct {
			UINT multiple;
			UINT percent;
			UINT32 v30;     /* scaled cost of 100 cycles */
			UINT32 compat;  /* scaled cost of 100 cycles */
			UINT8 standard; /* V1/V2 S */
		} speeds[] = {{2, 100, 100, 100, 0}, {2, 50, 200, 200, 0},  {2, 10, 1000, 1000, 0},
		              {4, 50, 100, 100, 0},  {2, 0, 100, 100, 0},   {2, 5, 1000, 1000, 0},
		              {2, 100, 100, 200, 1}, {1, 100, 200, 400, 1}, {4, 100, 50, 100, 1}};
		const UINT8 saved_speed = np2cfg.cpu_speed;
		const UINT8 saved_standard = np2cfg.v1v2_standard;
		const UINT8 saved_88 = memoryva_88_mode;
		const UINT8 saved_a = sysportva.a;

		for (index = 0; index < NELEMENTS(speeds); index++) {
			np2cfg.multiple = speeds[index].multiple;
			np2cfg.cpu_speed = (UINT8)speeds[index].percent;
			np2cfg.v1v2_standard = speeds[index].standard;
			memoryva_88_mode = 1;
			sysportva.a = (sysportva.a & ~0x20) | (speeds[index].standard ? 0 : 0x20);
			pccore_clockrestore();
			if ((clockscale_apply(&pccore_cpu_scale, 100) != speeds[index].v30) ||
			    (pccore_compat_clocks(100, FALSE) != speeds[index].compat) ||
			    (pccore_compat_clocks(7, TRUE) != 7) ||
			    (pccore_compat_cpu_clock() !=
			     pccore_cpu_clock() / (speeds[index].standard ? 2 : 1))) {
				np2cfg.cpu_speed = saved_speed;
				np2cfg.v1v2_standard = saved_standard;
				memoryva_88_mode = saved_88;
				sysportva.a = saved_a;
				np2cfg.multiple = saved_config_multiple;
				pccore.baseclock = saved_baseclock;
				pccore_clockrestore();
				return (fail("clockscale", "CPU speed did not scale the cycle cost"));
			}
			memoryva_88_mode = 0;
			if ((pccore_compat_clocks(100, FALSE) != speeds[index].v30) ||
			    (pccore_compat_cpu_clock() != pccore_cpu_clock())) {
				np2cfg.cpu_speed = saved_speed;
				np2cfg.v1v2_standard = saved_standard;
				memoryva_88_mode = saved_88;
				sysportva.a = saved_a;
				np2cfg.multiple = saved_config_multiple;
				pccore.baseclock = saved_baseclock;
				pccore_clockrestore();
				return fail("clockscale", "saved S selection slowed native V3 BRKEM code");
			}
		}
		/* The H/S factor retains fractional carry, even with native waits
		 * interleaved; it never multiplies an already charged wait. */
		np2cfg.multiple = 3;
		np2cfg.cpu_speed = 100;
		sysportva.a &= ~0x20;
		for (memoryva_88_mode = 0; memoryva_88_mode < 2; memoryva_88_mode++) {
			pccore_clockrestore();
			total = 0;
			for (index = 0; index < 30000; index++) {
				total += pccore_compat_clocks(1, FALSE);
				(void)pccore_compat_clocks(7, TRUE);
			}
			if (total != (memoryva_88_mode ? 40000 : 20000)) {
				np2cfg.cpu_speed = saved_speed;
				np2cfg.v1v2_standard = saved_standard;
				memoryva_88_mode = saved_88;
				sysportva.a = saved_a;
				np2cfg.multiple = saved_config_multiple;
				pccore.baseclock = saved_baseclock;
				pccore_clockrestore();
				return fail("clockscale", "H/S fractional instruction carry drifted");
			}
		}
		np2cfg.cpu_speed = saved_speed;
		np2cfg.v1v2_standard = saved_standard;
		memoryva_88_mode = saved_88;
		sysportva.a = saved_a;
	}
	np2cfg.multiple = saved_config_multiple;
	pccore.baseclock = saved_baseclock;
	pccore_clockrestore();
	fprintf(stderr, "selftest: clockscale ok\n");
	return (SUCCESS);
}

static int test_sgp_speed(void) {
	UINT32 numerator;
	UINT32 denominator;
	UINT64 total;
	UINT index;
	UINT saved_model_va;
	UINT saved_sgp_speed_mode;
	UINT saved_sgp_multiplier;
	UINT saved_config_multiple;
	UINT32 saved_baseclock;

	if (!sgp_speed_mode_valid(SGP_SPEED_MODEL_DEFAULT) ||
	    !sgp_speed_mode_valid(SGP_SPEED_FOLLOW_CPU) || !sgp_speed_mode_valid(SGP_SPEED_CUSTOM) ||
	    sgp_speed_mode_valid(SGP_SPEED_MODE_COUNT) || !sgp_speed_multiplier_valid(1) ||
	    !sgp_speed_multiplier_valid(2) || !sgp_speed_multiplier_valid(3) ||
	    !sgp_speed_multiplier_valid(16) || sgp_speed_multiplier_valid(0) ||
	    sgp_speed_multiplier_valid(17)) {
		return (fail("sgp-speed", "SGP setting validation failed"));
	}
	if ((sgp_speed_ratio(SGP_SPEED_MODEL_DEFAULT, 1, 32, &numerator, &denominator) != SUCCESS) ||
	    (numerator != 1) || (denominator != 1)) {
		return (fail("sgp-speed", "Model default ratio changed"));
	}
	if ((sgp_speed_ratio(SGP_SPEED_FOLLOW_CPU, 1, 1, &numerator, &denominator) != SUCCESS) ||
	    (numerator != 1) || (denominator != 2)) {
		return (fail("sgp-speed", "Follow CPU x1 ratio failed"));
	}
	if ((sgp_speed_ratio(SGP_SPEED_FOLLOW_CPU, 1, 4, &numerator, &denominator) != SUCCESS) ||
	    (numerator != 4) || (denominator != 2)) {
		return (fail("sgp-speed", "Follow CPU x4 ratio failed"));
	}
	if ((sgp_speed_ratio(SGP_SPEED_CUSTOM, 3, 2, &numerator, &denominator) != SUCCESS) ||
	    (numerator != 3) || (denominator != 1) ||
	    (sgp_speed_ratio(SGP_SPEED_CUSTOM, 0, 2, &numerator, &denominator) != FAILURE)) {
		return (fail("sgp-speed", "Custom ratio failed"));
	}
	if ((sgp_model_clock(PCMODEL_VA1) != PCBASECLOCK40) ||
	    (sgp_model_clock(PCMODEL_VA2) != (PCBASECLOCK40 * 2))) {
		return (fail("sgp-speed", "Model clock selection failed"));
	}

	saved_model_va = pccore.model_va;
	saved_sgp_speed_mode = np2cfg.sgp_speed_mode;
	saved_sgp_multiplier = np2cfg.sgp_multiplier;
	saved_config_multiple = np2cfg.multiple;
	saved_baseclock = pccore.baseclock;
	pccore.baseclock = PCBASECLOCK40;
	pccore.model_va = PCMODEL_VA1;
	np2cfg.sgp_speed_mode = SGP_SPEED_MODEL_DEFAULT;
	np2cfg.sgp_multiplier = 1;
	np2cfg.multiple = PCCORE_STANDARD_MULTIPLE;
	pccore_clockrestore();
	sgp_configure_speed();
	if ((pccore_cpu_clock() != PCBASECLOCK40 * PCCORE_STANDARD_MULTIPLE) ||
	    (sgp_effective_clock() != PCBASECLOCK40)) {
		return (fail("sgp-speed", "effective default clocks are incorrect"));
	}
	if (sgp_scale_elapsed(20000) != 20000) {
		return (fail("sgp-speed", "VA Model default timing changed"));
	}
	pccore.model_va = PCMODEL_VA2;
	sgp_configure_speed();
	if (sgp_scale_elapsed(20000) != 40000) {
		return (fail("sgp-speed", "VA2 Model default timing failed"));
	}

	np2cfg.sgp_speed_mode = SGP_SPEED_FOLLOW_CPU;
	np2cfg.sgp_multiplier = 1;
	np2cfg.multiple = 4;
	pccore_clockrestore();
	sgp_configure_speed();
	if ((pccore_cpu_clock() != PCBASECLOCK40 * 4) || (sgp_effective_clock() != PCBASECLOCK40 * 4)) {
		return (fail("sgp-speed", "full-speed clocks did not increase"));
	}
	np2cfg.multiple = 3;
	pccore_clockrestore();
	sgp_configure_speed();
	total = 0;
	for (index = 0; index < 20000; index++) {
		total += sgp_scale_elapsed(1);
	}
	if (total != 60000) {
		return (fail("sgp-speed", "Follow CPU fractional timing drifted"));
	}
	pccore.model_va = saved_model_va;
	np2cfg.sgp_speed_mode = saved_sgp_speed_mode;
	np2cfg.sgp_multiplier = saved_sgp_multiplier;
	np2cfg.multiple = saved_config_multiple;
	pccore.baseclock = saved_baseclock;
	pccore_clockrestore();
	sgp_configure_speed();
	fprintf(stderr, "selftest: SGP speed ok\n");
	return (SUCCESS);
}

static int test_pacing(void) {
	VAEG_PACING_STATE state;
	BOOL configured_nowait;
	UINT configured_drawskip;

	configured_nowait = FALSE;
	configured_drawskip = 3;
	vaeg_pacing_reset(&state);
	if (state.fast_forward_held || vaeg_pacing_effective_nowait(&state, configured_nowait) ||
	    (vaeg_pacing_effective_drawskip(&state, configured_drawskip) != 3)) {
		return (fail("pacing", "reset state changed configured pacing"));
	}
	if (!vaeg_pacing_key(&state, SDL_SCANCODE_F11, TRUE, FALSE) || !state.fast_forward_held ||
	    !vaeg_pacing_effective_nowait(&state, configured_nowait) ||
	    (vaeg_pacing_effective_drawskip(&state, configured_drawskip) != 16)) {
		return (fail("pacing", "F11 keydown did not enable fast-forward"));
	}
	if (!vaeg_pacing_key(&state, SDL_SCANCODE_F11, TRUE, TRUE) || !state.fast_forward_held) {
		return (fail("pacing", "F11 repeat damaged held state"));
	}
	if (!vaeg_pacing_key(&state, SDL_SCANCODE_F11, FALSE, FALSE) || state.fast_forward_held) {
		return (fail("pacing", "F11 keyup did not disable fast-forward"));
	}
	if (vaeg_pacing_key(&state, SDL_SCANCODE_RALT, FALSE, FALSE)) {
		return (fail("pacing", "unrelated keyup was consumed as a shortcut"));
	}
	if (!vaeg_pacing_key(&state, SDL_SCANCODE_F9, TRUE, FALSE) ||
	    !vaeg_pacing_key(&state, SDL_SCANCODE_F9, FALSE, FALSE)) {
		return (fail("pacing", "remapped fast-forward key was not accepted"));
	}
	vaeg_pacing_reset(&state);
	if (state.fast_forward_held || configured_nowait || (configured_drawskip != 3)) {
		return (fail("pacing", "focus/reset cleanup changed saved settings"));
	}
	fprintf(stderr, "selftest: pacing ok\n");
	return (SUCCESS);
}

static int expect_viewport(int drawable_width, int drawable_height, int menu_inset, int scaling,
                           BOOL aspect, int x, int y, int width, int height) {
	VAEG_VIEWPORT_INPUT input;
	VAEG_VIEWPORT viewport;

	input.guest_width = 640;
	input.guest_height = 400;
	input.drawable_width = drawable_width;
	input.drawable_height = drawable_height;
	input.menu_inset = menu_inset;
	input.bottom_inset = 0;
	input.scaling = scaling;
	input.aspect = aspect;
	input.rotate = FALSE;
	if ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) || (viewport.x != x) ||
	    (viewport.y != y) || (viewport.width != width) || (viewport.height != height)) {
		fprintf(stderr,
		        "selftest: viewport expected=%d,%d %dx%d actual=%d,%d %dx%d "
		        "drawable=%dx%d menu=%d mode=%d aspect=%d\n",
		        x, y, width, height, viewport.x, viewport.y, viewport.width, viewport.height,
		        drawable_width, drawable_height, menu_inset, scaling, aspect);
		return (FAILURE);
	}
	return (SUCCESS);
}

static void selftest_remove_dir(const char *path) {
#if defined(_WIN32)
	_rmdir(path);
#else
	rmdir(path);
#endif
}

static int test_screenshot_rotation(void) {
	char root[MAX_PATH];
	unsigned attempt;
	for (attempt = 0; attempt < 1000; ++attempt) {
		SPRINTF(root, "vaeg-selftest-%lu-screenshot-rotation-%u", (unsigned long)getpid(), attempt);
#if defined(_WIN32)
		if (_mkdir(root) == 0)
			break;
#else
		if (mkdir(root, 0700) == 0)
			break;
#endif
		if (errno != EEXIST)
			return fail("screenshot rotation", "cannot create fixture directory");
	}
	if (attempt == 1000)
		return fail("screenshot rotation", "fixture directory exhausted");
	if (scrnmng_screenshot_rotation_selftest(root) != SUCCESS)
		return fail("screenshot rotation", "SCREENSHOT_ROTATION_MISMATCH");
	fprintf(stderr, "selftest: screenshot rotation PNG/BMP 18 cases and state thumbnail ok\n");
	return SUCCESS;
}

static int test_viewport(void) {
	if (splash_selftest() != SUCCESS)
		return fail("splash", "fit geometry failed");
	if (scrnmng_display_capture_selftest() != SUCCESS)
		return FAILURE;
	if (test_screenshot_rotation() != SUCCESS)
		return FAILURE;
	if (scrnmng_thumbnail_png_selftest("vaeg-selftest-thumbnail.png") != SUCCESS) {
		return (fail("state thumbnail", "PNG did not read back"));
	}
	if (gui_overlay_selftest() != SUCCESS)
		return FAILURE;
	if (gui_file_filter_selftest() != SUCCESS)
		return FAILURE;
	{
		char printer_pdf[MAX_PATH];
		SPRINTF(printer_pdf, "vaeg-selftest-%lu-printer.pdf", (unsigned long)getpid());
		if (gui_printer_pdf_selftest(printer_pdf) != SUCCESS)
			return FAILURE;
	}
	{
		char root[MAX_PATH];
		char problem[128];
		SPRINTF(root, "vaeg-selftest-%lu-boot-media", (unsigned long)getpid());
		(void)file_dircreate(root);
		if (gui_recent_boot_media_selftest(root, problem, sizeof(problem)) != SUCCESS) {
			selftest_remove_dir(root);
			return fail("recent boot media", problem);
		}
		selftest_remove_dir(root);
		fprintf(stderr, "selftest: recent boot media ok\n");
	}
	{
		/* M122: each file window has its own recent folders */
		char root[MAX_PATH];
		char problem[128];
		SPRINTF(root, "vaeg-selftest-%lu-dirs", (unsigned long)getpid());
		(void)file_dircreate(root);
		if (gui_recent_dirs_selftest(root, problem, sizeof(problem)) != SUCCESS) {
			selftest_remove_dir(root);
			return (fail("recent folders", problem));
		}
#if !defined(__EMSCRIPTEN__)
		if (gui_settings_hostfat_guard_selftest(root) != SUCCESS) {
			selftest_remove_dir(root);
			return FAILURE;
		}
#endif
		selftest_remove_dir(root);
		fprintf(stderr, "selftest: recent folders ok\n");
	}
	{
		/* M125: five quick saves, newest first */
		char root[MAX_PATH];
		char problem[128];
		SPRINTF(root, "vaeg-selftest-%lu-quick", (unsigned long)getpid());
		(void)file_dircreate(root);
		if (gui_quick_rotate_selftest(root, problem, sizeof(problem)) != SUCCESS) {
			selftest_remove_dir(root);
			return (fail("quick save", problem));
		}
		selftest_remove_dir(root);
		fprintf(stderr, "selftest: quick save ok\n");
	}
	if (scrnmng_window_rebind_selftest() != SUCCESS)
		return FAILURE;
	if (scrnmng_guest_rows_selftest() != SUCCESS)
		return FAILURE;
	fprintf(stderr, "selftest: guest rows window ok\n");
	VAEG_VIEWPORT_INPUT input;
	VAEG_VIEWPORT viewport;
	BOOL masked;
	int guest_x;
	int guest_y;
	int width;
	int height;
	UINT value;

	if ((expect_viewport(640, 400, 0, VAEG_SCALING_FIT, FALSE, 0, 0, 640, 400) != SUCCESS) ||
	    (expect_viewport(800, 600, 0, VAEG_SCALING_FIT, FALSE, 0, 50, 800, 500) != SUCCESS) ||
	    (expect_viewport(1024, 768, 0, VAEG_SCALING_FIT, FALSE, 0, 64, 1024, 640) != SUCCESS) ||
	    (expect_viewport(1280, 720, 0, VAEG_SCALING_FIT, FALSE, 64, 0, 1152, 720) != SUCCESS) ||
	    (expect_viewport(1920, 1080, 0, VAEG_SCALING_FIT, FALSE, 96, 0, 1728, 1080) != SUCCESS)) {
		return (fail("viewport", "Fit geometry failed"));
	}
	if ((expect_viewport(800, 600, 0, VAEG_SCALING_NATIVE, FALSE, 80, 100, 640, 400) != SUCCESS) ||
	    (expect_viewport(1280, 900, 0, VAEG_SCALING_INTEGER, FALSE, 0, 50, 1280, 800) != SUCCESS) ||
	    (expect_viewport(1003, 700, 0, VAEG_SCALING_FIT_8DOT, FALSE, 1, 37, 1000, 625) !=
	     SUCCESS) ||
	    (expect_viewport(800, 600, 0, VAEG_SCALING_STRETCH, FALSE, 0, 0, 800, 600) != SUCCESS) ||
	    (expect_viewport(640, 422, 22, VAEG_SCALING_FIT, FALSE, 0, 22, 640, 400) != SUCCESS) ||
	    (expect_viewport(1280, 844, 44, VAEG_SCALING_FIT, FALSE, 0, 44, 1280, 800) != SUCCESS)) {
		return (fail("viewport", "mode or inset geometry failed"));
	}
	input.guest_width = 640;
	input.guest_height = 400;
	input.drawable_width = 800;
	input.drawable_height = 600;
	input.menu_inset = 0;
	input.bottom_inset = 0;
	input.scaling = VAEG_SCALING_FIT;
	input.aspect = FALSE;
	input.rotate = FALSE;
	if ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) ||
	    (vaeg_viewport_map_point(&viewport, 640, 400, 400, 300, &guest_x, &guest_y) != SUCCESS) ||
	    (guest_x != 320) || (guest_y != 200) ||
	    (vaeg_viewport_map_point(&viewport, 640, 400, 400, 25, &guest_x, &guest_y) != FAILURE)) {
		return (fail("viewport", "inverse coordinate transform failed"));
	}
	/* M117: turned right, 640x400 becomes a 400x640 picture; on 800x600 it
	 * fits as 375x600 at x 212 (3:4 with the aspect correction, 450x600 at
	 * 175). Shown 1:1, the top-left guest dot is at the top right and the
	 * bottom-left one at the top left. */
	input.rotate = TRUE;
	if ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) || (viewport.x != 212) ||
	    (viewport.y != 0) || (viewport.width != 375) || (viewport.height != 600)) {
		return (fail("viewport", "turned picture geometry failed"));
	}
	input.drawable_width = 400;
	input.drawable_height = 640;
	if ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) ||
	    (vaeg_viewport_map_point_rotated(&viewport, 640, 400, TRUE, 399, 0, &guest_x, &guest_y) !=
	     SUCCESS) ||
	    (guest_x != 0) || (guest_y != 0) ||
	    (vaeg_viewport_map_point_rotated(&viewport, 640, 400, TRUE, 0, 0, &guest_x, &guest_y) !=
	     SUCCESS) ||
	    (guest_x != 0) || (guest_y != 399) ||
	    (vaeg_viewport_map_point_rotated(&viewport, 640, 400, TRUE, 399, 639, &guest_x, &guest_y) !=
	     SUCCESS) ||
	    (guest_x != 639) || (guest_y != 0) ||
	    (vaeg_viewport_map_point_rotated(&viewport, 640, 400, TRUE, 400, 300, &guest_x, &guest_y) !=
	     FAILURE)) {
		return (fail("viewport", "turned inverse coordinate transform failed"));
	}
	input.drawable_width = 800;
	input.drawable_height = 600;
	input.aspect = TRUE;
	if ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) || (viewport.x != 175) ||
	    (viewport.width != 450) || (viewport.height != 600)) {
		return (fail("viewport", "turned aspect-corrected geometry failed"));
	}
	input.aspect = FALSE;
	input.rotate = FALSE;
	input.drawable_width = 0;
	if (vaeg_viewport_calculate(&input, &viewport) != FAILURE) {
		return (fail("viewport", "zero drawable size was accepted"));
	}
	for (value = 0; value <= 7; value++) {
		if ((vaeg_fscrnmod_sanitize(value, &masked) != value) || masked) {
			return (fail("viewport", "valid fscrnmod changed"));
		}
	}
	if ((vaeg_fscrnmod_sanitize(0x87, &masked) != 7) || !masked) {
		return (fail("viewport", "fscrnmod upper bits were not masked"));
	}
	vaeg_fullscreen_size(0, 0, 0, 1920, 1080, &width, &height);
	if ((width != 640) || (height != 400)) {
		return (fail("viewport", "legacy fullscreen fallback failed"));
	}
	vaeg_fullscreen_size(1280, 720, 4, 1920, 1080, &width, &height);
	if ((width != 1920) || (height != 1080)) {
		return (fail("viewport", "current display fallback failed"));
	}
	scrnmng_initialize();
	for (value = 0; value < VAEG_EFFECT_COUNT; value++) {
		scrnmng_set_effect((int)value);
		if (scrnmng_get_effect() != (int)value) {
			return (fail("viewport", "effect selection failed"));
		}
	}
	scrnmng_set_effect(VAEG_EFFECT_COUNT);
	if (scrnmng_get_effect() != VAEG_EFFECT_UNFILTERED) {
		return (fail("viewport", "invalid effect did not fall back"));
	}
	for (value = 0; value < VAEG_SCALING_COUNT; value++) {
		scrnmng_set_scaling((int)value);
		if (scrnmng_get_scaling() != (int)value) {
			return (fail("viewport", "scaling selection failed"));
		}
	}
	scrnmng_set_scaling(VAEG_SCALING_COUNT);
	if (scrnmng_get_scaling() != VAEG_SCALING_FIT) {
		return (fail("viewport", "invalid scaling did not fall back"));
	}
	fprintf(stderr, "selftest: viewport ok\n");
	return (SUCCESS);
}

static int test_va_raster_guard(void) {
	BYTE output[(SURFACE_WIDTH + SCRNMNG_SURFACE_GUARD_LEFT) * 2];
	SCRNSURF surf;
	_SDRAWVA draw;
	SDRAWFNVA drawfn;

	memset(output, 0x5a, sizeof(output));
	ZeroMemory(&surf, sizeof(surf));
	surf.bpp = 16;
	drawfn = sdrawva_getproctbl(&surf);
	if (drawfn == NULL) {
		return (fail("VA raster", "16bpp converter is unavailable"));
	}
	ZeroMemory(vabitmap, SURFACE_WIDTH * sizeof(vabitmap[0]));
	vabitmap[0] = 1;
	vabitmap[SURFACE_WIDTH - 1] = 2;
	drawcolor16[1] = 0x1234;
	drawcolor16[2] = 0xabcd;
	ZeroMemory(&draw, sizeof(draw));
	draw.dst = output;
	draw.width = SURFACE_WIDTH;
	draw.xbytes = SURFACE_WIDTH * 2;
	draw.xalign = 2;
	draw.yalign = sizeof(output);
	drawfn(&draw, 1);
	if ((LOADINTELWORD(output) != 0) ||
	    (LOADINTELWORD(output + (SCRNMNG_SURFACE_GUARD_LEFT * 2)) != 0x1234) ||
	    (LOADINTELWORD(output + ((SCRNMNG_SURFACE_GUARD_LEFT + SURFACE_WIDTH - 1) * 2)) !=
	     0xabcd)) {
		return (fail("VA raster", "guard or visible edge pixels are wrong"));
	}
	fprintf(stderr, "selftest: VA raster guard ok\n");
	return (SUCCESS);
}

static int read_whole_file(const char *path, BYTE **out, UINT *out_size) {
	FILEH fh;
	UINT size;
	BYTE *buf;
	int ret;

	*out = NULL;
	*out_size = 0;
	fh = file_open_rb(path);
	if (fh == FILEH_INVALID) {
		return (FAILURE);
	}
	size = file_getsize(fh);
	buf = (BYTE *)_MALLOC(size, "selftest-file");
	if (buf == NULL) {
		file_close(fh);
		return (FAILURE);
	}
	ret = SUCCESS;
	if (file_read(fh, buf, size) != size) {
		ret = FAILURE;
	}
	file_close(fh);
	if (ret != SUCCESS) {
		_MFREE(buf);
		return (FAILURE);
	}
	*out = buf;
	*out_size = size;
	return (SUCCESS);
}

static BOOL statsave_section_body_stable(const BYTE *hdr) {
	if (!memcmp(hdr, "CGWINDOW", 8) || !memcmp(hdr, "TEXTRAM", 7)) {
		return (FALSE);
	}
	return (TRUE);
}

static int make_statsave_with_unsupported_subcpu(const char *source, const char *destination) {
	BYTE *data;
	UINT size;
	UINT pos;
	BOOL found;
	FILEH fh;
	int ret;

	data = NULL;
	if (read_whole_file(source, &data, &size) != SUCCESS) {
		return (FAILURE);
	}
	found = FALSE;
	pos = 0x30;
	while ((pos + 16) <= size) {
		UINT body_size;
		UINT padded;

		body_size = LOADINTELDWORD(data + pos + 12);
		padded = (body_size + 15) & ~15U;
		if ((pos + 16 + padded) > size) {
			break;
		}
		if (!memcmp(data + pos, "SUBCPU", 6) && (body_size == 68)) {
			data[pos + 16 + 59] = 2;
			found = TRUE;
			break;
		}
		pos += 16 + padded;
	}
	ret = FAILURE;
	fh = file_create(destination);
	if (found && (fh != FILEH_INVALID) && (file_write(fh, data, size) == size)) {
		ret = SUCCESS;
	}
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	_MFREE(data);
	return (ret);
}

static int make_statsave_with_retired_fmboard(const char *source, const char *destination) {
	BYTE *data;
	UINT size;
	UINT pos;
	BOOL found;
	FILEH fh;
	int ret;

	data = NULL;
	if (read_whole_file(source, &data, &size) != SUCCESS) {
		return (FAILURE);
	}
	found = FALSE;
	pos = 0x30;
	while ((pos + 16) <= size) {
		UINT body_size;
		UINT padded;

		body_size = LOADINTELDWORD(data + pos + 12);
		padded = (body_size + 15) & ~15U;
		if ((pos + 16 + padded) > size) {
			break;
		}
		if (!memcmp(data + pos, "FMBOARD", 7) && (body_size >= sizeof(UINT32))) {
			data[pos + 16] = 0x04;
			data[pos + 17] = 0x00;
			data[pos + 18] = 0x00;
			data[pos + 19] = 0x00;
			found = TRUE;
			break;
		}
		pos += 16 + padded;
	}
	ret = FAILURE;
	fh = file_create(destination);
	if (found && (fh != FILEH_INVALID) && (file_write(fh, data, size) == size)) {
		ret = SUCCESS;
	}
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	_MFREE(data);
	return (ret);
}

static int compare_statsave_stable_sections(const char *left, const char *right) {
	BYTE *ldata;
	BYTE *rdata;
	UINT lsize;
	UINT rsize;
	UINT pos;
	int ret;

	ldata = NULL;
	rdata = NULL;
	if ((read_whole_file(left, &ldata, &lsize) != SUCCESS) ||
	    (read_whole_file(right, &rdata, &rsize) != SUCCESS)) {
		if (ldata != NULL) {
			_MFREE(ldata);
		}
		if (rdata != NULL) {
			_MFREE(rdata);
		}
		return (FAILURE);
	}
	ret = FAILURE;
	if ((lsize != rsize) || (lsize < 0x30) || memcmp(ldata, rdata, 0x30)) {
		goto cmp_done;
	}
	pos = 0x30;
	while (pos < lsize) {
		UINT size;
		UINT padded;
		UINT body;

		if ((pos + 16) > lsize) {
			goto cmp_done;
		}
		if (memcmp(ldata + pos, rdata + pos, 16)) {
			goto cmp_done;
		}
		size = LOADINTELDWORD(ldata + pos + 12);
		padded = (size + 15) & ~15U;
		body = pos + 16;
		if ((body + padded) > lsize) {
			goto cmp_done;
		}
		if (statsave_section_body_stable(ldata + pos) &&
		    memcmp(ldata + body, rdata + body, padded)) {
			UINT diff;

			for (diff = 0; diff < padded; diff++) {
				if (ldata[body + diff] != rdata[body + diff]) {
					fprintf(stderr, "selftest: statsave section %.10s differs at %u: %02x/%02x\n",
					        ldata + pos, diff, ldata[body + diff], rdata[body + diff]);
					break;
				}
			}
			goto cmp_done;
		}
		pos = body + padded;
	}
	ret = SUCCESS;

cmp_done:
	_MFREE(ldata);
	_MFREE(rdata);
	return (ret);
}

#if defined(VAEG_UPD9002_SSTS_TESTING)
static BOOL test_8087_documented_slot(unsigned opcode, unsigned modrm) {
	unsigned reg = (modrm >> 3) & 7;
	unsigned rm = modrm & 7;

	/* Keep this membership predicate independent from i8087_classify().
	 * It is the production-CPU coverage side of the frozen P01 inventory. */
#define MEMORY_FORM(op, r)                                                                         \
	(((op) == 0xd8) || ((op) == 0xda) || ((op) == 0xdc) || ((op) == 0xde) ||                       \
	 (((op) == 0xd9) && ((r) != 1)) ||                                                             \
	 (((op) == 0xdb) && ((r) == 0 || (r) == 2 || (r) == 3 || (r) == 5 || (r) == 7)) ||             \
	 (((op) == 0xdd) && ((r) == 0 || (r) == 2 || (r) == 3 || (r) == 4 || (r) == 6 || (r) == 7)) || \
	 (((op) == 0xdf) && ((r) != 1)))
#define REGISTER_FORM(op, r, m)                                                                    \
	(((op) == 0xd8) ||                                                                             \
	 (((op) == 0xd9) &&                                                                            \
	  (((r) == 0) || ((r) == 1) || ((r) == 2 && (m) == 0) ||                                       \
	   ((r) == 4 && ((m) == 0 || (m) == 1 || (m) == 4 || (m) == 5)) || ((r) == 5 && (m) <= 6) ||   \
	   ((r) == 6 && ((m) <= 4 || (m) >= 6)) ||                                                     \
	   ((r) == 7 && ((m) == 0 || (m) == 1 || (m) == 2 || (m) == 4 || (m) == 5)))) ||               \
	 (((op) == 0xdb) && (r) == 4 && (m) <= 3) ||                                                   \
	 (((op) == 0xdc) && ((r) == 0 || (r) == 1 || (r) == 4 || (r) == 5 || (r) == 6 || (r) == 7)) || \
	 (((op) == 0xdd) && ((r) == 0 || (r) == 2 || (r) == 3)) ||                                     \
	 (((op) == 0xde) && ((r) == 0 || (r) == 1 || (r) == 4 || (r) == 5 || (r) == 6 || (r) == 7 ||   \
	                     ((r) == 3 && (m) == 1))))

	BOOL result =
	    ((modrm & 0xc0) != 0xc0) ? MEMORY_FORM(opcode, reg) : REGISTER_FORM(opcode, reg, rm);

#undef MEMORY_FORM
#undef REGISTER_FORM
	return result;
}

static int test_8087_production_inventory(void) {
	NP2CFG saved_config;
	unsigned opcode;
	unsigned modrm;
	unsigned executed = 0;

	saved_config = np2cfg;
	upd9002_test_flat_memory_set(TRUE);
	np2cfg.i8087_enable = 1;
	np2cfg.i8087_clock_hz = I8087_DEFAULT_CLOCK_HZ;
	pccore_reset();

	for (opcode = 0xd8; opcode <= 0xdf; opcode++) {
		for (modrm = 0; modrm <= 0xff; modrm++) {
			BOOL memory_form;
			BOOL rewrites_saved_opcode;
			unsigned expected_ip;

			if (!test_8087_documented_slot(opcode, modrm)) {
				continue;
			}
			memory_form = (modrm & 0xc0) != 0xc0;
			rewrites_saved_opcode =
			    (memory_form &&
			     (((opcode == 0xd9) || (opcode == 0xdd)) && (((modrm >> 3) & 7) == 4))) ||
			    (memory_form && (opcode == 0xdd) && (((modrm >> 3) & 7) == 6)) ||
			    ((opcode == 0xdb) && (((modrm >> 3) & 7) == 4) && (((modrm & 7) == 3)));
			if (!memory_form) {
				expected_ip = 2U;
			} else {
				switch (modrm & 0xc0) {
				case 0x00:
					expected_ip = ((modrm & 7) == 6) ? 4U : 2U;
					break;
				case 0x40:
					expected_ip = 3U;
					break;
				default:
					expected_ip = 4U;
					break;
				}
			}

			/* Reset only the CPU/device architectural state between cases.
			 * The flat test bus remains the production memory callback used by
			 * _esc; no direct i8087_execute call is made here. */
			CPU_RESET();
			i8087_reset(&i8087);
			CPU_CS = 0;
			CPU_DS = 0;
			CPU_SS = 0;
			/* Keep every effective address away from the instruction bytes.  In
			 * particular FLDENV/FRSTOR legitimately replace the saved opcode
			 * from their memory image. */
			CPU_BX = 0x0100;
			CPU_BP = 0x0100;
			CPU_SI = 0x0100;
			CPU_DI = 0x0100;
			CS_BASE = 0;
			DS_BASE = 0;
			SS_BASE = 0;
			CPU_IP = 0;
			CPU_REMCLOCK = 1000000;
			memset(mem, 0, 0x1000);
			mem[0] = (BYTE)opcode;
			mem[1] = (BYTE)modrm;
			/* Safe displacement for mod=00/rm=110 and for mod=10. */
			mem[2] = 0x00;
			mem[3] = 0x03;
			upd9002_core_step();
			executed++;
			if ((CPU_IP != expected_ip) ||
			    (!rewrites_saved_opcode &&
			     (i8087.opcode != (UINT16)(((opcode & 7U) << 8) | modrm))) ||
			    (i8087.last_ndp_cycles == 0)) {
				fprintf(stderr,
				        "selftest: 8087 production inventory failed at %02x:%02x "
				        "ip=%u/%u op=%03x/%03x ndp=%u cpuclk=%u rem=%d\n",
				        opcode, modrm, (unsigned)CPU_IP, expected_ip, (unsigned)i8087.opcode,
				        (unsigned)(((opcode & 7U) << 8) | modrm), (unsigned)i8087.last_ndp_cycles,
				        (unsigned)pccore_cpu_clock(), (int)CPU_REMCLOCK);
				upd9002_test_flat_memory_set(FALSE);
				np2cfg = saved_config;
				pccore_reset();
				return fail("8087 production inventory",
				            "documented slot did not traverse native CPU/8087 seam");
			}
		}
	}

	upd9002_test_flat_memory_set(FALSE);
	np2cfg = saved_config;
	pccore_reset();
	if (executed != 1597U) {
		return fail("8087 production inventory", "documented slot count changed");
	}
	fprintf(stderr, "selftest: 8087 production inventory ok (%u slots)\n", executed);
	return SUCCESS;
}

static int test_8087_production_path(void) {
	static const BYTE program[] = {
	    0xd9, 0xe8,                  /* FLD1 */
	    0xd9, 0xe8,                  /* FLD1 */
	    0xd8, 0xc1,                  /* FADD ST(0),ST(1) */
	    0x2e, 0xd9, 0x1e, 0x00, 0x03 /* CS:FSTP dword ptr [0300h] */
	};
	NP2CFG saved_config;
	UINT32 ticks_at_5mhz;
	UINT32 ticks_at_10mhz;
	const unsigned program_steps = 4U;
	unsigned index;

	saved_config = np2cfg;
	upd9002_test_flat_memory_set(TRUE);
	np2cfg.i8087_enable = 1;
	np2cfg.i8087_clock_hz = 5000000U;
	pccore_reset();
	np2cfg.i8087_clock_hz = 10000000U;
	if (i8087.clock_hz != 5000000U) {
		upd9002_test_flat_memory_set(FALSE);
		np2cfg = saved_config;
		pccore_reset();
		return fail("8087 production path", "requested clock changed before reset");
	}
	pccore_reset();
	if (i8087.clock_hz != 10000000U) {
		upd9002_test_flat_memory_set(FALSE);
		np2cfg = saved_config;
		pccore_reset();
		return fail("8087 production path", "reset did not apply requested clock");
	}
	np2cfg.i8087_clock_hz = 5000000U;
	pccore_reset();
	CopyMemory(mem, program, sizeof(program));
	CPU_IP = 0;
	CPU_CS = 0;
	CPU_DS = 0;
	CS_BASE = 0;
	DS_BASE = 0;
	CPU_REMCLOCK = 1000000;
	for (index = 0; index < program_steps; index++) {
		upd9002_core_step();
	}
	if ((mem[0x300] != 0x00) || (mem[0x301] != 0x00) || (mem[0x302] != 0x00) ||
	    (mem[0x303] != 0x40)) {
		upd9002_test_flat_memory_set(FALSE);
		np2cfg = saved_config;
		pccore_reset();
		return fail("8087 production path", "native fetch did not store 2.0");
	}
	ticks_at_5mhz = i8087.last_cpu_ticks;

	np2cfg.i8087_clock_hz = 10000000U;
	pccore_reset();
	CopyMemory(mem, program, sizeof(program));
	CPU_IP = 0;
	CPU_CS = 0;
	CPU_DS = 0;
	CS_BASE = 0;
	DS_BASE = 0;
	CPU_REMCLOCK = 1000000;
	for (index = 0; index < program_steps; index++) {
		upd9002_core_step();
	}
	if ((mem[0x300] != 0x00) || (mem[0x301] != 0x00) || (mem[0x302] != 0x00) ||
	    (mem[0x303] != 0x40)) {
		upd9002_test_flat_memory_set(FALSE);
		np2cfg = saved_config;
		pccore_reset();
		return fail("8087 production path", "10 MHz native fetch did not store 2.0");
	}
	ticks_at_10mhz = i8087.last_cpu_ticks;

	upd9002_test_flat_memory_set(FALSE);
	np2cfg = saved_config;
	pccore_reset();
	if ((ticks_at_5mhz <= ticks_at_10mhz) || (ticks_at_10mhz == 0)) {
		return fail("8087 production path", "configured frequency did not affect service time");
	}
	fprintf(stderr, "selftest: 8087 production path ok\n");
	return SUCCESS;
}

static int test_8087_cpu_decode_seams(void) {
	NP2CFG saved_config;
	UINT64 saved_remainder;
	UINT32 saved_cycles;
	int result = SUCCESS;

	saved_config = np2cfg;
	upd9002_test_flat_memory_set(TRUE);
	np2cfg.i8087_enable = 0;
	np2cfg.i8087_clock_hz = 10000000U;
	pccore_reset();
	CPU_CS = 0;
	CPU_DS = 0;
	CS_BASE = 0;
	DS_BASE = 0;
	CPU_IP = 0;
	CPU_REMCLOCK = 1000000;

	/* A disabled FPO1 register form must consume only its native bytes and
	 * must not call the NDP or read an operand bus. */
	mem[0] = 0xd9;
	mem[1] = 0xe8; /* FLD1 */
	upd9002_test_flat_memory_reset_counters();
	i8087.last_ndp_cycles = 0;
	i8087.service_remainder = 0;
	upd9002_core_step();
	if (i8087.enabled || (CPU_IP != 2) || i8087.last_ndp_cycles != 0 ||
	    i8087.service_remainder != 0 || upd9002_test_flat_memory_read_count() != 2 ||
	    upd9002_test_flat_memory_write_count() != 0) {
		result = fail("8087 CPU decode seams", "disabled native FPO1 form reached the NDP");
		goto cleanup;
	}

	/* A disabled memory form still advances through the native EA decoder, but
	 * it must not perform the NDP first-word latch or a device-bus read. */
	mem[0] = 0xd9;
	mem[1] = 0x06; /* direct disp16 ModR/M */
	mem[2] = 0x34;
	mem[3] = 0x12;
	upd9002_test_flat_memory_reset_counters();
	CPU_IP = 0;
	upd9002_core_step();
	if ((CPU_IP != 4) || i8087.last_ndp_cycles != 0 || upd9002_test_flat_memory_read_count() != 4 ||
	    upd9002_test_flat_memory_write_count() != 0) {
		result =
		    fail("8087 CPU decode seams", "disabled memory FPO1 form performed an NDP bus access");
		goto cleanup;
	}

	/* 9Bh is the native CPU FWAIT/POLL seam.  With no device present, a
	 * POLL/FWAIT must consume its CPU instruction cost but must not wait on a
	 * nonexistent 8087 BUSY source. */
	mem[0] = 0x9b;
	upd9002_test_flat_memory_reset_counters();
	CPU_IP = 0;
	CPU_REMCLOCK = 1000;
	upd9002_core_step();
	if ((CPU_IP != 1) || (CPU_REMCLOCK <= 0) || i8087_wait_blocked(&i8087) ||
	    upd9002_test_flat_memory_read_count() != 1 || upd9002_test_flat_memory_write_count() != 0) {
		result = fail("8087 CPU decode seams",
		              "absent-device POLL/FWAIT waited on a nonexistent BUSY source");
		goto cleanup;
	}

	/* 0x66 is a native reserved/FPO2 byte, not an ESC prefix.  It must remain
	 * outside the sole optional 8087 even when that device is enabled. */
	np2cfg.i8087_enable = 1;
	pccore_reset();
	CPU_CS = 0;
	CPU_DS = 0;
	CS_BASE = 0;
	DS_BASE = 0;
	CPU_IP = 0;
	CPU_REMCLOCK = 1000000;
	mem[0] = 0x66;
	mem[1] = 0xc0;
	upd9002_test_flat_memory_reset_counters();
	i8087.last_ndp_cycles = 0;
	i8087.service_remainder = 0;
	upd9002_core_step();
	if (!i8087.enabled || (CPU_IP != 1) || i8087.last_ndp_cycles != 0 ||
	    i8087.service_remainder != 0 || upd9002_test_flat_memory_read_count() != 1 ||
	    upd9002_test_flat_memory_write_count() != 0) {
		result = fail("8087 CPU decode seams", "native FPO2 byte reached the 8087");
		goto cleanup;
	}

	/* An unmasked ESC exception keeps the CPU-side POLL/FWAIT seam blocked
	 * until the guest recovery path clears the 8087 condition. */
	mem[0] = 0xd9;
	mem[1] = 0xc0; /* FLD ST(0): unmasked empty-stack fault */
	CPU_IP = 0;
	CPU_REMCLOCK = 1000;
	i8087_set_control(&i8087, (uint16_t)(i8087.control & (uint16_t)~I8087_STATUS_IE));
	upd9002_core_step();
	if (!i8087_interrupt_pending(&i8087) || !i8087_wait_blocked(&i8087)) {
		result =
		    fail("8087 CPU decode seams", "unmasked ESC exception did not arm the POLL/FWAIT seam");
		goto cleanup;
	}
	mem[0] = 0x9b; /* POLL/FWAIT */
	CPU_IP = 0;
	CPU_REMCLOCK = 1000;
	upd9002_core_step();
	if ((CPU_IP != 1) || (CPU_REMCLOCK != 0)) {
		result =
		    fail("8087 CPU decode seams", "POLL/FWAIT did not yield to the pending 8087 condition");
		goto cleanup;
	}

	/* Enter the existing uPD70008 compatibility dispatch and execute an
	 * overlapping byte.  The compatibility path owns the step; no native ESC
	 * callback may be generated for it. */
	CPU_COMPAT_MODE = UPD9002_COMPAT_UPD70008;
	CPU_IP = 0;
	mem[0] = 0xd8;
	saved_remainder = i8087.service_remainder;
	saved_cycles = i8087.last_ndp_cycles;
	upd9002_test_flat_memory_reset_counters();
	upd9002_core_step();
	if (i8087.service_remainder != saved_remainder || i8087.last_ndp_cycles != saved_cycles) {
		result = fail("8087 CPU decode seams", "8080-compatible path reached the 8087");
		goto cleanup;
	}

	fprintf(stderr, "selftest: 8087 CPU decode seams ok\n");

cleanup:
	upd9002_test_flat_memory_set(FALSE);
	np2cfg = saved_config;
	pccore_reset();
	return result;
}

static int test_8087_guest_interrupt_route(void) {
	static const BYTE handler[] = {
	    0xdb, 0xe2,       /* FCLEX */
	    0xb0, 0x20,       /* MOV AL,20H */
	    0xba, 0x84, 0x01, /* MOV DX,0184H */
	    0xee,             /* OUT DX,AL: slave EOI */
	    0xba, 0x88, 0x01, /* MOV DX,0188H */
	    0xee,             /* OUT DX,AL: master EOI */
	    0xcf              /* IRET */
	};
	NP2CFG saved_config;
	unsigned index;
	int result = SUCCESS;

	saved_config = np2cfg;
	upd9002_test_flat_memory_set(TRUE);
	np2cfg.i8087_enable = 1;
	np2cfg.i8087_clock_hz = 10000000U;
	pccore_reset();
	selftest_select_8259_mode();
	CPU_IP = 0x0100;
	CPU_CS = 0;
	CPU_DS = 0;
	CPU_SS = 0;
	CPU_SP = 0x8000;
	CS_BASE = 0;
	DS_BASE = 0;
	SS_BASE = 0;
	CPU_FLAG |= I_FLAG;
	CPU_REMCLOCK = 1000000;
	i8087_set_control(&i8087, (uint16_t)(i8087.control & (uint16_t)~I8087_STATUS_IE));
	if (((pic.pi[1].icw[1] & 0xf8) != 0x10) || ((pic.pi[1].icw[2] & 7) != 7) ||
	    !(pic.pi[0].icw[2] & PIC_SLAVE)) {
		result = fail("8087 guest interrupt route",
		              "default VA PIC cascade is not PIC2 IR6 through PIC1 IR7");
		goto cleanup;
	}

	/* The default VA PIC maps slave IRQ6 (IRQ14) to vector 16H. */
	mem[0x0100] = 0xd9;
	mem[0x0101] = 0xc0; /* FLD ST(0): masked-off empty-stack fault */
	mem[0x0016 * 4 + 0] = 0x00;
	mem[0x0016 * 4 + 1] = 0x02;
	mem[0x0016 * 4 + 2] = 0x00;
	mem[0x0016 * 4 + 3] = 0x00;
	CopyMemory(mem + 0x0200, handler, sizeof(handler));
	/* Expose the NDP line on the VA slave PIC while retaining other masks. */
	iocore_out8(0x0186, (REG8)(pic.pi[1].imr & (REG8)~PIC_NDP));

	upd9002_core_step();
	if (!i8087_interrupt_pending(&i8087) || !PICEXISTINTR || !(pic.pi[1].irr & PIC_NDP)) {
		result = fail("8087 guest interrupt route", "NDP exception did not reach the PIC");
		goto cleanup;
	}
	/* The controller request is level-pending, but CPU IF still masks its
	 * delivery.  pic_irq() must leave both the guest PC and the request
	 * untouched until the native CPU enables maskable interrupts. */
	CPU_FLAG &= (UINT16)~I_FLAG;
	pic_irq();
	if ((CPU_IP != 0x0102) || !PICEXISTINTR) {
		result = fail("8087 guest interrupt route",
		              "CPU interrupt masking did not defer the NDP request");
		goto cleanup;
	}
	CPU_FLAG |= I_FLAG;
	pic_irq();
	if ((CPU_CS != 0) || (CPU_IP != 0x0200) || CPU_isEI) {
		result = fail("8087 guest interrupt route", "PIC did not vector the guest handler");
		goto cleanup;
	}
	if ((pic.pi[1].irr & PIC_NDP) || !(pic.pi[1].isr & PIC_NDP) || !(pic.pi[0].isr & PIC_SLAVE)) {
		result =
		    fail("8087 guest interrupt route", "PIC acknowledgement did not separate IRR from ISR");
		goto cleanup;
	}
	/* FCLEX releases the source input, but it is not a PIC EOI. */
	upd9002_core_step();
	if (i8087_interrupt_pending(&i8087) || (pic.pi[1].irr & PIC_NDP) ||
	    !(pic.pi[1].isr & PIC_NDP) || !(pic.pi[0].isr & PIC_SLAVE)) {
		result = fail("8087 guest interrupt route", "FCLEX incorrectly acknowledged the PIC");
		goto cleanup;
	}
	/* Run the remaining handler instructions; the two EOI writes are part of
	 * the production guest path, not a direct test-side PIC mutation. */
	for (index = 1; index < 7; index++) {
		upd9002_core_step();
	}
	if ((CPU_CS != 0) || (CPU_IP != 0x0102) || !CPU_isEI || PICEXISTINTR ||
	    i8087_interrupt_pending(&i8087) || i8087_wait_blocked(&i8087)) {
		result = fail("8087 guest interrupt route",
		              "guest handler did not clear and return from NDP IRQ");
		goto cleanup;
	}
	/* Edge-triggered PIC2 must not redeliver the held-high source after EOI. */
	CPU_FLAG |= I_FLAG;
	pic_irq();
	if ((CPU_IP != 0x0102) || (pic.pi[1].isr & PIC_NDP) || (pic.pi[0].isr & PIC_SLAVE)) {
		result =
		    fail("8087 guest interrupt route", "held NDP INT generated a spurious edge redelivery");
		goto cleanup;
	}
	fprintf(stderr, "selftest: 8087 guest interrupt route ok\n");

cleanup:
	upd9002_test_flat_memory_set(FALSE);
	np2cfg = saved_config;
	pccore_reset();
	selftest_select_8259_mode();
	return result;
}

static int test_8087_pic_input_modes(void) {
	NP2CFG saved_config;
	int result = SUCCESS;

	saved_config = np2cfg;
	upd9002_test_flat_memory_set(TRUE);
	np2cfg.i8087_enable = 1;
	np2cfg.i8087_clock_hz = 10000000U;
	pccore_reset();
	selftest_select_8259_mode();

	/* Rebase PIC2 through the guest-visible ICW path.  A direct vector
	 * injection would incorrectly continue to use vector 16H; the cascade
	 * must instead select base 40H + slave IR6 = vector 46H. */
	CPU_CS = 0;
	CPU_DS = 0;
	CPU_SS = 0;
	CPU_SP = 0x8000;
	CS_BASE = 0;
	DS_BASE = 0;
	SS_BASE = 0;
	CPU_FLAG |= I_FLAG;
	CPU_REMCLOCK = 1000000;
	i8087_set_control(&i8087, (uint16_t)(i8087.control & (uint16_t)~I8087_STATUS_IE));
	mem[0x0100] = 0xd9;
	mem[0x0101] = 0xc0; /* FLD ST(0): unmasked empty-stack fault */
	mem[0x16 * 4 + 0] = 0x00;
	mem[0x16 * 4 + 1] = 0x04; /* Distinguish an illegal direct 16H route. */
	mem[0x46 * 4 + 0] = 0x00;
	mem[0x46 * 4 + 1] = 0x03;
	CPU_IP = 0x0100;
	iocore_out8(0x0184, 0x11);
	iocore_out8(0x0186, 0x40);
	iocore_out8(0x0186, 0x07);
	iocore_out8(0x0186, 0x09);
	iocore_out8(0x0186, 0x00);
	upd9002_core_step();
	if (!i8087_interrupt_pending(&i8087) || !(pic.pi[1].irr & PIC_NDP)) {
		result = fail("8087 PIC input modes", "rebased NDP source did not reach PIC2");
		goto cleanup;
	}
	CPU_FLAG |= I_FLAG;
	pic_irq();
	if ((CPU_IP != 0x0300) || !(pic.pi[1].isr & PIC_NDP) || !(pic.pi[0].isr & PIC_SLAVE)) {
		result = fail("8087 PIC input modes", "PIC2 base 40H did not produce vector 46H");
		goto cleanup;
	}
	/* Source clear is separate from PIC acknowledgement, even after the
	 * vector has been rebased. */
	mem[0x0300] = 0xdb;
	mem[0x0301] = 0xe2; /* FCLEX */
	upd9002_core_step();
	if (i8087_interrupt_pending(&i8087) || !(pic.pi[1].isr & PIC_NDP) ||
	    !(pic.pi[0].isr & PIC_SLAVE)) {
		result = fail("8087 PIC input modes", "FCLEX acknowledged the rebased PIC request");
		goto cleanup;
	}
	iocore_out8(0x0184, 0x20);
	iocore_out8(0x0188, 0x20);

	/* Reinitialize PIC2 in level-triggered mode and hold the logical NDP input
	 * asserted across both EOIs.  The source must be presented again only by
	 * PIC arbitration, not by a second direct CPU vector call. */
	pccore_reset();
	selftest_select_8259_mode();
	CPU_CS = 0;
	CPU_DS = 0;
	CPU_SS = 0;
	CPU_SP = 0x8000;
	CS_BASE = 0;
	DS_BASE = 0;
	SS_BASE = 0;
	CPU_FLAG |= I_FLAG;
	CPU_REMCLOCK = 1000000;
	mem[0x16 * 4 + 0] = 0x00;
	mem[0x16 * 4 + 1] = 0x03;
	CPU_IP = 0x0300;
	iocore_out8(0x0184, 0x19); /* ICW1 + LTIM + ICW4 */
	iocore_out8(0x0186, 0x10);
	iocore_out8(0x0186, 0x07);
	iocore_out8(0x0186, 0x09);
	iocore_out8(0x0186, 0x00);
	pic_setirq_level(IRQ_NDP, TRUE);
	CPU_FLAG |= I_FLAG;
	pic_irq();
	if ((CPU_IP != 0x0300) || !(pic.pi[1].isr & PIC_NDP) || !(pic.pi[0].isr & PIC_SLAVE)) {
		result = fail("8087 PIC input modes", "level-triggered NDP input did not vector");
		goto cleanup;
	}
	iocore_out8(0x0184, 0x20);
	iocore_out8(0x0188, 0x20);
	if (!(pic.pi[1].irr & PIC_NDP) || !PICEXISTINTR) {
		result = fail("8087 PIC input modes", "held level did not reappear after PIC EOI");
		goto cleanup;
	}
	CPU_FLAG |= I_FLAG;
	CPU_IP = 0x0300;
	pic_irq();
	if ((CPU_IP != 0x0300) || !(pic.pi[1].isr & PIC_NDP) || !(pic.pi[0].isr & PIC_SLAVE)) {
		result = fail("8087 PIC input modes", "held level was not redelivered by PIC arbitration");
		goto cleanup;
	}
	pic_setirq_level(IRQ_NDP, FALSE);
	if (pic.pi[1].irr & PIC_NDP) {
		result = fail("8087 PIC input modes", "deasserted level remained in slave IRR");
		goto cleanup;
	}
	iocore_out8(0x0184, 0x20);
	iocore_out8(0x0188, 0x20);
	CPU_FLAG |= I_FLAG;
	pic_irq();
	if (PICEXISTINTR) {
		result = fail("8087 PIC input modes", "deasserted level remained deliverable");
		goto cleanup;
	}
	fprintf(stderr, "selftest: 8087 PIC input modes ok\n");

cleanup:
	upd9002_test_flat_memory_set(FALSE);
	np2cfg = saved_config;
	pccore_reset();
	selftest_select_8259_mode();
	return result;
}
#endif

/* Copy a state file without one named section, as an older build wrote it. */
static int strip_statsave_section(const char *source, const char *destination, const char *name) {
	BYTE *data;
	UINT size;
	UINT pos;
	UINT out;
	BOOL removed;
	FILEH fh;
	int ret;

	data = NULL;
	if (read_whole_file(source, &data, &size) != SUCCESS) {
		return (FAILURE);
	}
	removed = FALSE;
	pos = 0x30;
	out = 0x30;
	while ((pos + 16) <= size) {
		const UINT body = LOADINTELDWORD(data + pos + 12);
		const UINT padded = (body + 15) & ~15U;

		if ((pos + 16 + padded) > size) {
			break;
		}
		if (!strncmp((const char *)data + pos, name, 10)) {
			removed = TRUE;
		} else {
			memmove(data + out, data + pos, 16 + padded);
			out += 16 + padded;
		}
		pos += 16 + padded;
	}
	ret = FAILURE;
	fh = file_create(destination);
	if (removed && (pos == size) && (fh != FILEH_INVALID) && (file_write(fh, data, out) == out)) {
		ret = SUCCESS;
	}
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	_MFREE(data);
	return (ret);
}

/* Independent v2 fixture writer. Change foreign path spelling/RO in the
 * passing control, then exactly one invariant in each negative. */
static int rewrite_disk_state(const char *source, const char *destination, UINT pathbytes,
                              UINT version, UINT mutation) {
	BYTE *data = NULL, *result = NULL;
	UINT size, pos = 0x30, oldpad, newsize = STATSAVE_DISK_RECORD_BYTES * STATSAVE_DISK_COUNT;
	UINT newpad = (newsize + 15) & ~15U, total, i;
	FILEH file;
	int ret = FAILURE;

	if (read_whole_file(source, &data, &size) != SUCCESS)
		return FAILURE;
	while (pos + 16 <= size && memcmp(data + pos, "DISK", 4))
		pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U);
	if (pathbytes != STATSAVE_DISK_PATH_BYTES || pos + 16 > size ||
	    LOADINTELWORD(data + pos + 10) != 2 || LOADINTELDWORD(data + pos + 12) != newsize)
		goto done;
	oldpad = (newsize + 15) & ~15U;
	if (pos + 16 + oldpad > size)
		goto done;
	total = size - oldpad + newpad;
	result = (BYTE *)_MALLOC(total, "portable-disk-fixture");
	if (!result)
		goto done;
	CopyMemory(result, data, pos + 16);
	STOREINTELWORD(result + pos + 10, version);
	STOREINTELDWORD(result + pos + 12, newsize);
	ZeroMemory(result + pos + 16, newpad);
	for (i = 0; i < STATSAVE_DISK_COUNT; i++) {
		const BYTE *old = data + pos + 16 + i * STATSAVE_DISK_RECORD_BYTES;
		BYTE *record = result + pos + 16 + i * STATSAVE_DISK_RECORD_BYTES;
		if (old[0]) {
			/* The local files are relative names in this synthetic fixture. */
			snprintf((char *)record, pathbytes, "Q:\\foreign\\%s", (const char *)old);
		}
		CopyMemory(record + pathbytes, old + pathbytes, STATSAVE_DISK_RECORD_BYTES - pathbytes);
		if (i == 0 && old[0])
			record[pathbytes] |= 1; /* RO and multi-image index must both survive. */
	}
	CopyMemory(result + pos + 16 + newpad, data + pos + 16 + oldpad, size - pos - 16 - oldpad);
	if (mutation == 1) {
		STOREINTELWORD(result + pos + 10, 3);
	} else if (mutation == 2) {
		STOREINTELDWORD(result + pos + 12, newsize - 1);
	} else if (mutation == 3) {
		memset(result + pos + 16, 'x', pathbytes);
	} else if (mutation == 4) {
		result[pos + 16 + pathbytes] |= 2;
	} else if (mutation == 5) {
		result[pos + 16 + 4140] = 1;
	} else if (mutation == 6) {
		result[pos + 16 + 4108] ^= 1;
	} else if (mutation == 7) {
		ZeroMemory(result + pos + 16, pathbytes);
		strcpy((char *)result + pos + 16, "Q:\\foreign\\missing.d88");
	} else if (mutation == 8) {
		result[pos + 16 + pathbytes + 1] = 0xff;
	} else if (mutation == 9 || mutation == 10) {
		STOREINTELWORD(result + pos + 10, mutation - 9);
	}
	file = file_create(destination);
	if (file != FILEH_INVALID) {
		if (file_write(file, result, total) == total)
			ret = SUCCESS;
		file_close(file);
	}
done:
	if (result)
		_MFREE(result);
	if (data)
		_MFREE(data);
	return ret;
}

static int test_disk_state_formats(const char *source, const char *disk) {
	static const UINT widths[] = {4096};
	static const char *codes[] = {"",
	                              "M142_DISK_VERSION",
	                              "M142_DISK_SIZE",
	                              "M142_DISK_PATH",
	                              "M142_DISK_FLAGS",
	                              "M142_DISK_FLAGS",
	                              "M142_DISK_IDENTITY",
	                              "M142_DISK_MISSING",
	                              "M142_DISK_MEDIA",
	                              "M142_DISK_VERSION",
	                              "M142_DISK_VERSION"};
	char converted[MAX_PATH], saved[MAX_PATH], local[MAX_PATH], error[512];
	STATSAVE_DISK_RESOLVER previous = statsave_set_disk_resolver(np2_state_disk_resolve);
	UINT i, mutation;
	const char *problem = NULL;

	file_cpyname(saved, np2oscfg.fdd_image[0], sizeof(saved));
	file_cpyname(np2oscfg.fdd_image[0], disk, sizeof(np2oscfg.fdd_image[0]));
	snprintf(converted, sizeof(converted), "vaeg-selftest-%lu-portable.sts",
	         (unsigned long)getpid());
	if (np2_state_disk_resolve("Q:\\foreign\\missing.d88", local, sizeof(local)) ||
	    np2_state_disk_resolve("Q:\\foreign\\", local, sizeof(local)))
		problem = "M142_DISK_RESOLVER_EMPTY_NAME";
	for (i = 0; !problem && i < NELEMENTS(widths); i++) {
		if (rewrite_disk_state(source, converted, widths[i], 2, 0) != SUCCESS ||
		    statsave_check(converted, error, sizeof(error)) != STATFLAG_SUCCESS) {
			problem = "M142_DISK_FIXTURE_PREFLIGHT";
			break;
		}
		fdd_eject(0);
		fdd_eject(1);
		if (statsave_load(converted) != STATFLAG_SUCCESS || fdd_diskimage(0) != 1 ||
		    fddfile[0].inf.d88.head.fd_name[0] != 'B' || fdd_diskimage(1) != 0 ||
		    fddfile[1].inf.d88.base != 0 || strcmp(fdd_diskname(0), disk) || !fdd_diskprotect(0) ||
		    fdd_diskprotect(1)) {
			problem = "M142_DISK_CROSS_HOST_LOAD";
			break;
		}
	}
	if (!problem) {
		char directory[MAX_PATH], alias[MAX_PATH], foreign[MAX_PATH], saved_other[MAX_PATH];
		FILEH file;
		snprintf(directory, sizeof(directory), "vaeg-selftest-%lu-alias", (unsigned long)getpid());
		file_cpyname(alias, directory, sizeof(alias));
		file_setseparator(alias, sizeof(alias));
		file_catname(alias, disk, sizeof(alias));
		snprintf(foreign, sizeof(foreign), "Q:\\foreign\\%s", disk);
		file_cpyname(saved_other, np2oscfg.fdd_image[1], sizeof(saved_other));
		if (file_dircreate(directory) != SUCCESS)
			problem = "M142_DISK_ALIAS_FIXTURE";
		file = file_create(alias);
		if (file == FILEH_INVALID) {
			problem = "M142_DISK_ALIAS_FIXTURE";
		} else {
			file_close(file);
			file_cpyname(np2oscfg.fdd_image[1], alias, sizeof(np2oscfg.fdd_image[1]));
			if (!np2_state_disk_resolve(disk, local, sizeof(local)) || strcmp(local, disk) ||
			    np2_state_disk_resolve(foreign, local, sizeof(local)))
				problem = "M142_DISK_AMBIGUOUS_SELECTION";
		}
		file_cpyname(np2oscfg.fdd_image[1], saved_other, sizeof(np2oscfg.fdd_image[1]));
		file_delete(alias);
#if defined(WIN32)
		_rmdir(directory);
#else
		rmdir(directory);
#endif
	}
	for (mutation = 1; !problem && mutation < NELEMENTS(codes); mutation++) {
		UINT16 ip = CPU_IP;
		/* Re-establish a passing fixture before each single mutation. */
		if (rewrite_disk_state(source, converted, 4096, 2, 0) != SUCCESS ||
		    statsave_check(converted, error, sizeof(error)) != STATFLAG_SUCCESS) {
			problem = "M142_DISK_NEGATIVE_BASELINE";
			break;
		}
		if (rewrite_disk_state(source, converted, 4096, 2, mutation) != SUCCESS ||
		    statsave_check(converted, error, sizeof(error)) != STATFLAG_FAILURE) {
			problem = "M142_DISK_NEGATIVE_ACCEPTED";
			break;
		}
		error[strcspn(error, "\r\n")] = 0;
		if (strcmp(error, codes[mutation]) || statsave_load(converted) != STATFLAG_FAILURE ||
		    CPU_IP != ip || fdd_diskimage(0) != 1 || strcmp(fdd_diskname(0), disk))
			problem = "M142_DISK_NEGATIVE_CODE_OR_SIDE_EFFECT";
	}
	if (!problem) {
		FILEH file;
		BYTE original = 0, changed;
		UINT16 ip = CPU_IP;
		if (rewrite_disk_state(source, converted, 4096, 2, 0) != SUCCESS ||
		    statsave_check(converted, error, sizeof(error)) != STATFLAG_SUCCESS)
			problem = "M142_DISK_MEDIA_MUTATION_BASELINE";
		file = file_open(disk);
		if (file == FILEH_INVALID)
			problem = "M142_DISK_MEDIA_MUTATION_SETUP";
		else {
			if (file_read(file, &original, 1) != 1 || file_seek(file, 0, FSEEK_SET) != 0)
				problem = "M142_DISK_MEDIA_MUTATION_SETUP";
			changed = original ^ 0x20;
			if (!problem && file_write(file, &changed, 1) != 1)
				problem = "M142_DISK_MEDIA_MUTATION_SETUP";
			file_close(file);
			if (!problem &&
			    (statsave_check(converted, error, sizeof(error)) != STATFLAG_FAILURE ||
			     (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M142_DISK_IDENTITY")) ||
			     statsave_load(converted) != STATFLAG_FAILURE || CPU_IP != ip))
				problem = "M142_DISK_REAL_MEDIA_CHANGE_ACCEPTED";
			file = file_open(disk);
			if (file == FILEH_INVALID)
				problem = "M142_DISK_MEDIA_RESTORE";
			else {
				if (file_write(file, &original, 1) != 1)
					problem = "M142_DISK_MEDIA_RESTORE";
				file_close(file);
			}
			if (!problem && statsave_check(converted, error, sizeof(error)) != STATFLAG_SUCCESS)
				problem = "M142_DISK_MEDIA_RESTORE";
		}
	}
	file_cpyname(np2oscfg.fdd_image[0], saved, sizeof(np2oscfg.fdd_image[0]));
	statsave_set_disk_resolver(previous);
	file_delete(converted);
	if (problem)
		return fail("portable disk state", problem);
	fprintf(
	    stderr,
	    "selftest: DISK v2 identity/foreign remap/RO/multi-image, ambiguity and 10 exact negatives ok\n");
	return SUCCESS;
}

static int write_state_fixture(const char *path, const BYTE *data, UINT size) {
	FILEH fh = file_create(path);
	int ret;
	if (fh == FILEH_INVALID)
		return FAILURE;
	ret = file_write(fh, data, size) == size ? SUCCESS : FAILURE;
	file_close(fh);
	return ret;
}

/* Every HDD slot is restored/detached, including the three formerly omitted
 * SCSI IDs. Foreign paths can use currently mounted media directories. */
static int test_hdd_state_restore(void) {
	char empty[MAX_PATH], attached[MAX_PATH], foreign[MAX_PATH], hdi[MAX_PATH], vhd[MAX_PATH];
	const char *problem = NULL;
	STATSAVE_DISK_RESOLVER previous = statsave_set_disk_resolver(np2_state_disk_resolve);
	UINT i;
	SPRINTF(empty, "vaeg-selftest-%lu-empty.sts", (unsigned long)getpid());
	SPRINTF(attached, "vaeg-selftest-%lu-hdds.sts", (unsigned long)getpid());
	SPRINTF(foreign, "vaeg-selftest-%lu-hdds-foreign.sts", (unsigned long)getpid());
	SPRINTF(hdi, "vaeg-selftest-%lu-state.hdi", (unsigned long)getpid());
	SPRINTF(vhd, "vaeg-selftest-%lu-state.hdd", (unsigned long)getpid());
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	soundmng_stop();
	sxsi_trash();
	if (statsave_save(empty) != STATFLAG_SUCCESS)
		problem = "empty-media fixture failed";
	newdisk_hdi(hdi, 0);
	if (newdisk_vhd_create(vhd, 2048, 512, FALSE) != SUCCESS || sxsi_hddopen(0, hdi) != SUCCESS)
		problem = "synthetic HDD fixture failed";
	for (i = 0; i < 7 && !problem; i++)
		if (sxsi_hddopen((REG8)(0x20 + i), vhd) != SUCCESS)
			problem = "SCSI fixture failed";
	if (!problem && (statsave_save(attached) != STATFLAG_SUCCESS ||
	                 rewrite_disk_state(attached, foreign, 4096, 2, 0) != SUCCESS))
		problem = "HDD save/foreign fixture failed";
	sxsi_trash();
	if (sxsi_hddopen(1, hdi) != SUCCESS)
		problem = "stale-drive control failed";
	if (!problem && (statsave_load(foreign) != STATFLAG_SUCCESS || strcmp(sxsi_getname(0), hdi) ||
	                 sxsi_getname(1)[0]))
		problem = "SASI restore/detach failed";
	for (i = 0; i < 7 && !problem; i++)
		if (strcmp(sxsi_getname((REG8)(0x20 + i)), vhd))
			problem = "SCSI ID was omitted";
	if (!problem && statsave_load(empty) != STATFLAG_SUCCESS)
		problem = "empty-media load failed";
	for (i = 0; i < 9 && !problem; i++)
		if (sxsi_getname((REG8)(i < 2 ? i : 0x20 + i - 2))[0])
			problem = "stale HDD retained";
	sxsi_trash();
	pccore_term();
	soundmng_deinitialize();
	statsave_set_disk_resolver(previous);
	file_delete(empty);
	file_delete(attached);
	file_delete(foreign);
	file_delete(hdi);
	file_delete(vhd);
	if (problem)
		return fail("HDD state restore", problem);
	fprintf(stderr, "selftest: HDD state restore ok (SASI, all 7 SCSI IDs, 9 empty detachments)\n");
	return SUCCESS;
}

/* Saved BMS device/RAM must win over reset preferences, including resize,
 * OFF->ON, ON->OFF and selected-port changes. No private inputs needed. */
static int test_bms_state_restore(void) {
	static const UINT8 saved_banks[] = {0, 128, 1, 2, 1, 1, 1};
	static const UINT8 reader_banks[] = {2, 0, 0, 1, 128, 2, 0};
	static const UINT8 selected_bank[] = {0, 128, 1, 2, 1, 2, 0};
	static const UINT offsets[] = {10, 16, 17, 24, 28, 20, 19, 18};
	static const char *codes[] = {"M142_BMS_VERSION", "M142_BMS_PAYLOAD", "M142_BMS_PAYLOAD",
	                              "M142_BMS_PAYLOAD", "M142_BMS_PAYLOAD", "M142_BMS_PAYLOAD",
	                              "M142_BMS_PAYLOAD", "M142_BMS_PAYLOAD"};
	_BMSIOCFG preference = bmsiocfg;
	UINT8 absent_compat;
	char path[MAX_PATH], again[MAX_PATH], bad[MAX_PATH], error[512];
	const char *problem = NULL;
	UINT i, j, size, size2, pos, pos2, section = 0;
	BYTE *data = NULL, *data2 = NULL;
	SPRINTF(path, "vaeg-selftest-%lu-bms.sts", (unsigned long)getpid());
	SPRINTF(again, "vaeg-selftest-%lu-bms-again.sts", (unsigned long)getpid());
	SPRINTF(bad, "vaeg-selftest-%lu-bms-bad.sts", (unsigned long)getpid());
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	bmsiocfg.enabled = FALSE;
	pccore_reset();
	soundmng_stop();
	/* With BMS absent, 00ECh belongs to the normal Kanji-ROM interface;
	 * it is not an unbound FFh port. Capture that independent bus baseline. */
	absent_compat = (UINT8)iocore_inp8(BMSIO_PORT_COMPAT);
	for (i = 0; i < NELEMENTS(saved_banks) && !problem; i++) {
		UINT8 absent_bank = selected_bank[i] && selected_bank[i] > saved_banks[i];
		UINT8 expected = absent_bank        ? 0xff
		                 : selected_bank[i] ? (BYTE)((selected_bank[i] - 1) ^ 0x5a)
		                                    : 0x36;
		bmsiocfg.enabled = saved_banks[i] != 0;
		bmsiocfg.numbanks = saved_banks[i];
		bmsiocfg.port = BMSIO_PORT_COMPAT;
		bmsiocfg.portmask = BMSIO_PORT_MASK;
		bmsio_set();
		bmsio_reset();
		bmsio.bank = selected_bank[i];
		bmsio.nomem = absent_bank;
		mem[0x080000] = 0x36;
		for (j = 0; j < bmsiowork.bmsmemsize; j++)
			bmsiowork.bmsmem[j] = (BYTE)(j ^ (j >> 17) ^ 0x5a);
		if (statsave_save(path) != STATFLAG_SUCCESS ||
		    statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS) {
			problem = "positive BMS fixture did not pass";
			break;
		}
		bmsiocfg.enabled = reader_banks[i] != 0;
		bmsiocfg.numbanks = reader_banks[i];
		bmsiocfg.port = BMSIO_PORT_DEFAULT;
		bmsio_set();
		bmsio_reset();
		if (statsave_load(path) != STATFLAG_SUCCESS || bmsio.cfg.enabled != (saved_banks[i] != 0) ||
		    bmsio.cfg.numbanks != saved_banks[i] || bmsio.bank != selected_bank[i] ||
		    bmsio.nomem != absent_bank || bmsio.cfg.port != BMSIO_PORT_COMPAT ||
		    bmsiowork.bmsmemsize != (UINT32)saved_banks[i] * BMSIO_BANK_BYTES ||
		    (saved_banks[i] && !bmsiowork.bmsmem) || (!saved_banks[i] && bmsiowork.bmsmem) ||
		    bmsiocfg.enabled != (reader_banks[i] != 0) || bmsiocfg.numbanks != reader_banks[i] ||
		    bmsiocfg.port != BMSIO_PORT_DEFAULT) {
			problem = "saved allocation/device or reset preferences were not restored correctly";
			break;
		}
		for (j = 0; j < bmsiowork.bmsmemsize; j++) {
			if (bmsiowork.bmsmem[j] != (BYTE)(j ^ (j >> 17) ^ 0x5a)) {
				problem = "BMS RAM differs after load";
				break;
			}
		}
		if (iocore_inp8(BMSIO_PORT_COMPAT) != (saved_banks[i] ? selected_bank[i] : absent_compat) ||
		    iocore_inp8(BMSIO_PORT_DEFAULT) != 0xff ||
		    upd9002_memoryread_va(0x080000) != expected) {
			fprintf(
			    stderr,
			    "BMS case=%u banks=%u bank=%u nomem=%u compat=%02x native=%02x memory=%02x expected=%02x\n",
			    i, saved_banks[i], bmsio.bank, bmsio.nomem, iocore_inp8(BMSIO_PORT_COMPAT),
			    iocore_inp8(BMSIO_PORT_DEFAULT), upd9002_memoryread_va(0x080000), expected);
			problem = "guest-visible BMS bank/window/port was not restored";
		}
		if (statsave_save(again) != STATFLAG_SUCCESS ||
		    read_whole_file(path, &data, &size) != SUCCESS ||
		    read_whole_file(again, &data2, &size2) != SUCCESS) {
			problem = "could not inspect the actual BMS re-save";
			break;
		}
		for (pos = 0x30; pos + 16 <= size;
		     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
			if (!memcmp(data + pos, "BMSSTATE\0\0", 10))
				break;
		for (pos2 = 0x30; pos2 + 16 <= size2;
		     pos2 += 16 + ((LOADINTELDWORD(data2 + pos2 + 12) + 15) & ~15U))
			if (!memcmp(data2 + pos2, "BMSSTATE\0\0", 10))
				break;
		if (pos + 32 > size || pos2 + 32 > size2 ||
		    LOADINTELDWORD(data + pos + 12) != LOADINTELDWORD(data2 + pos2 + 12) ||
		    memcmp(data + pos + 16, data2 + pos2 + 16, LOADINTELDWORD(data + pos + 12)))
			problem = "re-saved BMS section differs";
		section = pos;
		if (i + 1 != NELEMENTS(saved_banks)) {
			_MFREE(data);
			data = NULL;
		}
		_MFREE(data2);
		data2 = NULL;
	}
	for (i = 0; i < NELEMENTS(offsets) && !problem; i++) {
		BYTE saved = data[section + offsets[i]];
		BYTE *memory = bmsiowork.bmsmem;
		UINT16 ip = CPU_IP;
		if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS) {
			problem = "negative BMS fixture was not initially valid";
			break;
		}
		data[section + offsets[i]] ^= (offsets[i] == 16 ? 3 : offsets[i] == 18 ? 2 : 1);
		if (write_state_fixture(bad, data, size) != SUCCESS ||
		    statsave_check(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    (error[strcspn(error, "\r\n")] = 0, strcmp(error, codes[i])) ||
		    statsave_load(bad) != STATFLAG_FAILURE || CPU_IP != ip || bmsiowork.bmsmem != memory ||
		    memory[0] != 0x5a)
			problem = "BMS negative missed its exact guard or mutated the running machine";
		data[section + offsets[i]] = saved;
	}
	if (!problem && (strip_statsave_section(path, bad, "BMSSTATE") != SUCCESS ||
	                 statsave_check(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
	                 (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M142_STATE_REQUIRED"))))
		problem = "missing BMS state was accepted";
	for (i = 0; i < 2 && !problem; i++) {
		UINT extra = i ? 16 + ((LOADINTELDWORD(data + section + 12) + 15) & ~15U) : 16;
		BYTE *changed = (BYTE *)_MALLOC(size + extra, "state section mutation");
		BYTE *memory = bmsiowork.bmsmem;
		UINT16 ip = CPU_IP;
		const char *code = i ? "M142_STATE_DUPLICATE" : "M142_STATE_UNSUPPORTED_SECTION";
		if (!changed || statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS) {
			if (changed)
				_MFREE(changed);
			problem = "section mutation has no passing fixture";
			break;
		}
		CopyMemory(changed, data, size - 16);
		ZeroMemory(changed + size - 16, extra);
		if (i)
			CopyMemory(changed + size - 16, data + section, extra);
		else
			CopyMemory(changed + size - 16, "UNKNOWN", 7);
		CopyMemory(changed + size - 16 + extra, data + size - 16, 16);
		if (write_state_fixture(bad, changed, size + extra) != SUCCESS ||
		    statsave_check(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    (error[strcspn(error, "\r\n")] = 0, strcmp(error, code)) ||
		    statsave_load_checked(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    (error[strcspn(error, "\r\n")] = 0, strcmp(error, code)) || CPU_IP != ip ||
		    bmsiowork.bmsmem != memory || memory[0] != 0x5a)
			problem = "section negative missed its exact guard or mutated the machine";
		_MFREE(changed);
	}
	if (!problem) {
		FILEH readonly;
		UINT wrote;
		if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS)
			problem = "M142_STATE_READ_ONLY_BASELINE";
		readonly = file_open_rb(path);
		if (readonly == FILEH_INVALID)
			problem = "M142_STATE_READ_ONLY_OPEN";
		else {
			/* Same existing byte: a broken writable open is detected without
			 * corrupting even this synthetic fixture. */
			wrote = file_write(readonly, data, 1);
			file_close(readonly);
			if (wrote != 0)
				problem = "M142_STATE_READ_ONLY";
		}
	}
	if (!problem) {
		UINT32 bytes = bmsiowork.bmsmemsize;
		int saved_result;
		/* The existing valid save is the protected positive fixture. Mutate
		 * only the live allocation length; a failed replacement must keep it. */
		if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS)
			problem = "M142_STATE_ATOMIC_BASELINE";
		bmsiowork.bmsmemsize = bytes - 1;
		saved_result = statsave_save_checked(path, error, sizeof(error));
		bmsiowork.bmsmemsize = bytes;
		if (saved_result != STATFLAG_FAILURE ||
		    (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M142_BMS_LIVE_STATE")) ||
		    read_whole_file(path, &data2, &size2) != SUCCESS || size2 != size ||
		    memcmp(data, data2, size))
			problem = "M142_STATE_ATOMIC_REPLACEMENT";
		if (data2) {
			_MFREE(data2);
			data2 = NULL;
		}
	}
	if (!problem) {
		char collision[MAX_PATH], directory[MAX_PATH];
		FILEH existing;
		BOOL owned_collision, owned_directory = FALSE;
		BYTE marker = 0xa7, observed = 0;
		SPRINTF(collision, "%s.tmp-%lu-0", again, (unsigned long)getpid());
		SPRINTF(directory, "vaeg-selftest-%lu-state-commit", (unsigned long)getpid());
		existing = file_create_exclusive(collision);
		owned_collision = existing != FILEH_INVALID;
		if (existing == FILEH_INVALID)
			problem = "M142_STATE_EXCLUSIVE_BASELINE";
		else {
			file_write(existing, &marker, 1);
			file_close(existing);
		}
		if (!problem && statsave_save_checked(again, error, sizeof(error)) != STATFLAG_SUCCESS)
			problem = "M142_STATE_EXCLUSIVE_COLLISION";
		existing = file_open_rb(collision);
		if (existing == FILEH_INVALID)
			problem = "M142_STATE_EXCLUSIVE_COLLISION";
		else {
			if (file_read(existing, &observed, 1) != 1 || observed != marker ||
			    file_getsize(existing) != 1)
				problem = "M142_STATE_EXCLUSIVE_COLLISION";
			file_close(existing);
		}
		if (owned_collision)
			file_delete(collision);
		if (!problem) {
			owned_directory = file_dircreate(directory) == SUCCESS;
			if (!owned_directory)
				problem = "M142_STATE_COMMIT_BASELINE";
		}
		if (!problem &&
		    (statsave_save_checked(directory, error, sizeof(error)) != STATFLAG_FAILURE ||
		     (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M142_STATE_COMMIT")) ||
		     !(file_attr(directory) & FILEATTR_DIRECTORY)))
			problem = "M142_STATE_COMMIT_GUARD";
#if defined(WIN32)
		if (owned_directory)
			_rmdir(directory);
#else
		if (owned_directory)
			rmdir(directory);
#endif
	}
	if (data)
		_MFREE(data);
	if (data2)
		_MFREE(data2);
	bmsiocfg = preference;
	pccore_reset();
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	file_delete(again);
	file_delete(bad);
	if (problem)
		return fail("BMS state restore", problem);
	fprintf(
	    stderr,
	    "selftest: BMS state restore ok (7 transitions, bank-zero/absent-bank access/re-save, 11 load guards, read-only/atomic-save guards)\n");
	return SUCCESS;
}

/* M120: a state keeps the disk of a multi-image D88 in each drive. */
static int test_fdd_multi_image_state(void) {
	char disk[MAX_PATH];
	char path[MAX_PATH];
	const char *problem = NULL;

	SPRINTF(disk, "vaeg-selftest-%lu-state-multi.d88", (unsigned long)getpid());
	SPRINTF(path, "vaeg-selftest-%lu-state-multi.sts", (unsigned long)getpid());
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	soundmng_stop();
	if (!selftest_d88_two_images(disk, 0x10400 * 2)) {
		problem = "could not write the two-image file";
	}
	if (problem == NULL) {
		fddfile[0].num = 1;
		fddfile[1].num = 0;
		if ((fdd_set(0, disk, FTYPE_NONE, 0) != SUCCESS) ||
		    (fdd_set(1, disk, FTYPE_NONE, 0) != SUCCESS) || (fdd_diskimage(0) != 1) ||
		    (fdd_diskimage(1) != 0) || (statsave_save(path) != STATFLAG_SUCCESS)) {
			problem = "two drives on one file could not be saved";
		}
	}
	if (problem == NULL) {
		/* stale selections that the load must replace */
		fdd_eject(0);
		fdd_eject(1);
		fddfile[0].num = 0;
		fddfile[1].num = 1;
		if (statsave_load(path) != STATFLAG_SUCCESS) {
			problem = "state did not load";
		} else if ((fdd_diskimage(0) != 1) || (fddfile[0].inf.d88.head.fd_name[0] != 'B') ||
		           (fdd_diskimage(1) != 0) || (fddfile[1].inf.d88.base != 0) ||
		           fdd_diskprotect(0) || fdd_diskprotect(1)) {
			problem = "the disks in the drives were not restored";
		}
	}
	if (problem == NULL && test_disk_state_formats(path, disk) != SUCCESS)
		problem = "portable/legacy disk formats failed";
	fdd_eject(0);
	fdd_eject(1);
	fddfile[0].num = 0;
	fddfile[1].num = 0;
	file_delete(path);
	file_delete(disk);
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("D88 multi-image state", problem));
	}
	fprintf(stderr, "selftest: D88 multi-image state ok\n");
	return (SUCCESS);
}

/* M103a: a state saved while compatible code waits in a native CALLN handler
 * resumes into compatible mode; older files saved that way are refused. */
static int test_compat_mode_state(void) {
	static const BYTE native_entry[] = {0x0f, 0xff, 0xe1}; /* BRKEM E1h */
	static const BYTE compat_code[] = {0xed, 0xed, 0xe0};  /* CALLN E0h */
	char path[MAX_PATH];
	char oldpath[MAX_PATH];
	char err[512];
	const char *problem;
	UINT i;

	SPRINTF(path, "vaeg-selftest-%lu-mode.sts", (unsigned long)getpid());
	SPRINTF(oldpath, "vaeg-selftest-%lu-mode-old.sts", (unsigned long)getpid());
	file_delete(path);
	file_delete(oldpath);
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;

	/* Native state without a UPD9MODE section still loads. */
	soundmng_stop();
	if ((statsave_save(path) != STATFLAG_SUCCESS) ||
	    (strip_statsave_section(path, oldpath, UPD9002_MODE_STATE_SECTION) != SUCCESS) ||
	    (statsave_load(oldpath) != STATFLAG_SUCCESS)) {
		problem = "native state without UPD9MODE did not load";
	}

	if (problem == NULL) {
		STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
		STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
		STOREINTELWORD(mem + 0xe0 * 4, 0x3000);
		STOREINTELWORD(mem + 0xe0 * 4 + 2, 0x2000);
		for (i = 0; i < sizeof(native_entry); i++) {
			mem[0x20100 + i] = native_entry[i];
		}
		for (i = 0; i < sizeof(compat_code); i++) {
			mem[0x21000 + i] = compat_code[i];
		}
		mem[0x23000] = 0xeb; /* JMP $ */
		mem[0x23001] = 0xfe;
		CPU_CS = 0x2000;
		CS_BASE = 0x20000;
		CPU_IP = 0x0100;
		CPU_SS = 0x3000;
		SS_BASE = 0x30000;
		CPU_SP = 0x0100;
		CPU_BP = 0x0200;
		CPU_FLAG = 0x0442;   /* DF=1, with no high bits in the flag cache. */
		upd9002_core_step(); /* BRKEM */
		upd9002_core_step(); /* CALLN: native handler, return pending */
		if ((CPU_COMPAT_MODE != UPD9002_COMPAT_NATIVE) || !CPU_COMPAT_RETURN_PENDING ||
		    (CPU_IP != 0x3000)) {
			problem = "fixture did not reach the pending CALLN handler";
		}
	}
	if (problem == NULL) {
		soundmng_stop();
		if (statsave_save(path) != STATFLAG_SUCCESS) {
			problem = "save in the CALLN handler failed";
		}
	}
	if (problem == NULL) {
		pccore_reset();
		if ((statsave_load(path) != STATFLAG_SUCCESS) || !CPU_COMPAT_RETURN_PENDING ||
		    (LOADINTELWORD(mem + SS_BASE + CPU_SP + 4) != 0x7442)) {
			problem = "pending CALLN return was not restored";
		}
	}
	if (problem == NULL) {
		mem[0x23000] = 0x9c; /* PUSHF */
		mem[0x23001] = 0x58; /* POP AX */
		mem[0x23002] = 0xcf; /* IRET */
		upd9002_core_step();
		upd9002_core_step();
		upd9002_core_step();
		if ((CPU_AX != 0xf442) || (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008) ||
		    (CPU_IP != 0x1003) || !(CPU_FLAG & D_FLAG)) {
			problem = "restored handler did not preserve native PUSHF or compatible DF";
		}
	}
	if ((problem == NULL) &&
	    (strip_statsave_section(path, oldpath, UPD9002_MODE_STATE_SECTION) != SUCCESS)) {
		problem = "could not build an old-format compatible state";
	}
	if (problem == NULL) {
		ZeroMemory(err, sizeof(err));
		if ((statsave_check(oldpath, err, sizeof(err)) != STATFLAG_FAILURE) ||
		    (strstr(err, "compatible mode by an older build") == NULL) ||
		    (statsave_load(oldpath) != STATFLAG_FAILURE)) {
			problem = "old-format compatible state was not refused";
		}
	}
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	file_delete(oldpath);
	if (problem != NULL) {
		return (fail("compatible mode state", problem));
	}
	fprintf(stderr, "selftest: compatible mode state ok\n");
	return (SUCCESS);
}

static int test_beep_state_rebase(void) {
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	char path[MAX_PATH];
	const char *problem = NULL;
	UINT16 hz_pit;
	UINT generators;
	SINT32 pcm[64] = {0};

	SPRINTF(path, "vaeg-selftest-%lu-beep.sts", (unsigned long)getpid());
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	beepcfg.rate = 22050;
	beep_changeclock();
	iocore_out8(0x1a6, 0x76);
	iocore_out8(0x1a2, 600 & 0xff);
	iocore_out8(0x1a2, 600 >> 8);
	hz_pit = beep.hz;
	generators = sound_registered_count();
	/* The saving session's state: an absolute event clock from another
	 * timeline, queued events, and a pitch that no longer matches the timer. */
	beep.clock = -1113455452;
	beep.events = 3;
	beep.event[0].clock = 12345;
	beep.hz = 1;
	CPU_CLOCK = 3170328785u; /* the saving session ran long: a large absolute clock */
	soundcfg.lastclock = CPU_CLOCK;
	soundmng_stop();
	if (hz_pit == 0 || statsave_save(path) != STATFLAG_SUCCESS) {
		problem = "M185_BEEP_STATE_SAVE";
	}
	pccore_reset();
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	/* Leave a fractional rise pending in the filter on the old timeline. */
	beep_setvol(2);
	fbeep.events = 1;
	fbeep.event[0].clock = 65536 + 32768;
	fbeep.event[0].enable = fbeep.enable = 1;
	beep_getpcm(&fbeep, pcm, 1);
	if (problem == NULL && statsave_load(path) != STATFLAG_SUCCESS) {
		problem = "M185_BEEP_STATE_LOAD";
	}
	if (!problem) {
		beep_setvol(2);
		ZeroMemory(pcm, sizeof(pcm));
		beep_getpcm(&fbeep, pcm, 32);
		for (int i = 0; i < 64; i++) {
			if (pcm[i]) {
				problem = "M209_PORTSOUND_STATE_TAIL";
			}
		}
	}
	if (problem == NULL && (beep.clock != (SINT32)soundcfg.lastclock || beep.events != 0)) {
		problem = "M185_BEEP_CLOCK_NOT_REBASED";
	}
	if (problem == NULL && beep.hz != hz_pit) {
		problem = "M185_BEEP_PITCH_NOT_REDERIVED";
	}
	if (problem == NULL && (generators == 0 || sound_registered_count() != generators)) {
		problem = "M185_SOUND_GENERATORS_NOT_REGISTERED";
	}
	if (problem == NULL && CPU_CLOCK != 3170328785u) {
		problem = "M185_BEEP_FIXTURE_CLOCK_NOT_RESTORED";
	}
	if (problem == NULL &&
	    (UINT32)(CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK - soundcfg.lastclock) > 100000) {
		problem = "M185_SOUND_TIMELINE_NOT_REBASED";
	}
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	if (problem != NULL) {
		return fail("beep state rebase", problem);
	}
	fprintf(stderr, "selftest: beep state rebase ok\n");
	return SUCCESS;
}

static int test_main_cpu_state(void) {
	static const BYTE entry[] = {0x0f, 0xff, 0xe1};
	static const BYTE bits[] = {0xcb, 0x47, 0xcb, 0x47};
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	BYTE fdc_before[256], fdc_after[256];
	char path[MAX_PATH], legacy[MAX_PATH], err[512];
	const char *problem = NULL;
	UINT role;
	SPRINTF(path, "vaeg-selftest-%lu-maincpu.sts", (unsigned long)getpid());
	SPRINTF(legacy, "vaeg-selftest-%lu-maincpu-old.sts", (unsigned long)getpid());
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	for (role = 0; role < 2 && problem == NULL; role++) {
		UINT n;
		pccore_reset();
		soundmng_stop();
		/* Synthetic applied-machine fixture: no private ROMs are required. */
		memoryva_pc8801 = role != 0;
		memoryva_pc8001 = FALSE;
		n = subsystem_getcpustatussize();
		if (n > sizeof(fdc_before) || !subsystem_savecpustatus(fdc_before)) {
			problem = "FDC fixture could not be saved";
			break;
		}
		STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
		STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
		CopyMemory(mem + 0x20100, entry, sizeof(entry));
		CopyMemory(mem + 0x21000, bits, sizeof(bits));
		CPU_CS = CPU_DS = 0x2000;
		CS_BASE = DS_BASE = 0x20000;
		CPU_SS = 0x3000;
		SS_BASE = 0x30000;
		CPU_IP = 0x100;
		CPU_SP = 0x100;
		CPU_BP = 0x200;
		CPU_AL = 1;
		CPU_FLAG = 0xf000;
		CPU_REMCLOCK = CPU_BASECLOCK = 100000;
		upd9002_core_step();
		upd9002_core_step();
		if ((CPU_FLAG & 0x10) != (role ? 0x10 : 0) || !subsystem_savecpustatus(fdc_after) ||
		    memcmp(fdc_before, fdc_after, n)) {
			problem = "selected main CPU flags or FDC isolation failed";
			break;
		}
		err[0] = '\0';
		if (statsave_save(path) != STATFLAG_SUCCESS ||
		    statsave_check(path, err, sizeof(err)) != STATFLAG_SUCCESS) {
			problem = "passing main-CPU state fixture failed";
			break;
		}
		/* One mutation: the selected CPU role. Preflight must reject this
		 * exact invariant before resetting or loading any machine state. */
		memoryva_pc8801 = !role;
		err[0] = '\0';
		if (statsave_check(path, err, sizeof(err)) != STATFLAG_FAILURE) {
			problem = "wrong main-CPU state role accepted";
		} else {
			err[strcspn(err, "\r\n")] = '\0';
			if (strcmp(err, "M139_MAIN_CPU_STATE_MACHINE_MISMATCH") != 0 ||
			    statsave_load(path) != STATFLAG_FAILURE || CPU_IP != 0x1002) {
				problem = "wrong-role state failure masked or mutated machine";
			}
		}
		memoryva_pc8801 = role != 0;
		if (problem != NULL) {
			break;
		}
		CPU_RESET();
		if (statsave_load(path) != STATFLAG_SUCCESS || CPU_IP != 0x1002 ||
		    (CPU_FLAG & 0x10) != (role ? 0x10 : 0) || !subsystem_savecpustatus(fdc_after) ||
		    memcmp(fdc_before, fdc_after, n)) {
			problem = "main/FDC state-file round trip failed";
			break;
		}
		upd9002_core_step();
		if (CPU_IP != 0x1004 || (CPU_FLAG & 0x10) != (role ? 0x10 : 0)) {
			problem = "restored main CPU executed with wrong profile";
			break;
		}
		if (strip_statsave_section(path, legacy, "MCPUROLE") != SUCCESS ||
		    statsave_load(legacy) != STATFLAG_SUCCESS) {
			problem = "legacy same-machine state without CPU identity failed";
		}
	}
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	file_delete(legacy);
	if (problem != NULL) {
		return fail("main CPU state", problem);
	}
	fprintf(
	    stderr,
	    "selftest: main CPU state files, role negatives, legacy restore and FDC isolation ok\n");
	return SUCCESS;
}

typedef struct {
	int resident;
	int grant;
	int cleared_while_live;
	int saw_cpu_shutdown;
	HD_MARKS marks;
} HOSTDRV_TEST_SESSION;

static int hostdrv_test_guarded(void *context) {
	return ((HOSTDRV_TEST_SESSION *)context)->resident;
}

static void hostdrv_test_reset(void *context, int discarded) {
	HOSTDRV_TEST_SESSION *session = context;

	if (!discarded && session->resident && session->grant && CPU_IP == 0x1234)
		session->saw_cpu_shutdown = 1;
	if (discarded) {
		session->cleared_while_live |= session->grant || mem[0x20000] != 0;
		session->resident = 0;
	}
	session->grant = 0;
}

static HD_MARKS hostdrv_test_marks(void *context) {
	return ((HOSTDRV_TEST_SESSION *)context)->marks;
}

static void hostdrv_test_load(void *context, HD_MARKS marks) {
	HOSTDRV_TEST_SESSION *session = context;

	session->grant = 0;
	session->marks = marks;
}

static const char *hostdrv_test_bootstrap(HOSTDRV_TEST_SESSION *session) {
	static const struct {
		UINT8 model;
		UINT16 cs;
		UINT16 ip;
		BOOL revoke;
	} cases[] = {{PCMODEL_VA2, 0xf000, 0x1f90, TRUE},
	             {PCMODEL_VA2, 0xf000, 0x1f91, FALSE},
	             {PCMODEL_VA1, 0xf000, 0x1f90, FALSE},
	             {PCMODEL_VA1, 0xf000, 0x16a0, TRUE},
	             {PCMODEL_VA1, 0xf000, 0xfff0, TRUE},
	             {PCMODEL_VA2, 0xffff, 0, TRUE}};
	UINT i;
	for (i = 0; i < 2 * NELEMENTS(cases); ++i) {
		const UINT target = i % NELEMENTS(cases);
		const int resident = i >= NELEMENTS(cases);
		pccore_reset();
		upd9002_debug_reset();
		pccore.model_va = cases[target].model;
		CPU_CS = 0x2000;
		CS_BASE = 0x20000;
		CPU_IP = 0;
		CPU_FLAG &= ~(I_FLAG | T_FLAG);
		CPU_COMPAT_MODE = UPD9002_COMPAT_NATIVE;
		mem[0x20000] = 0xea; // JMP ptr16:16; also a live-RAM sentinel.
		hostdrv_put16(mem + 0x20001, cases[target].ip);
		hostdrv_put16(mem + 0x20003, cases[target].cs);
		upd9002_core_queue_reset();
		session->grant = 1;
		session->resident = resident;
		if (upd9002_debug_wait_arm(cases[target].cs, cases[target].ip, 1) != SUCCESS)
			return "M173_HOSTDRV_BOOTSTRAP_FIXTURE";
		pccore_exec(FALSE);
		if (!upd9002_debug_event_pending() || CPU_CS != cases[target].cs || CPU_IP != cases[target].ip)
			return "M173_HOSTDRV_BOOTSTRAP_TARGET";
		if (session->grant == cases[target].revoke)
			return "M173_HOSTDRV_BOOTSTRAP_REVOCATION";
		if (session->resident != resident || mem[0x20000] != 0xea)
			return "M173_HOSTDRV_BOOTSTRAP_RESIDENCY";
	}
	upd9002_debug_reset();
	pccore_reset();
	return NULL;
}

static BOOL hostdrv_test_error(char *error, const char *code) {
	error[strcspn(error, "\r\n")] = 0;
	return !strcmp(error, code);
}

#if defined(VAEG_UPD9002_M42_TESTING)
void upd9002_m42_process_cpu_reset_request(void);
#endif

static int test_hostdrv_lifecycle(void) {
	static const HD_LIFECYCLE ops = {hostdrv_test_guarded, hostdrv_test_reset,
	                                 hostdrv_test_marks, hostdrv_test_load};
	static const char resident_code[] = "M173_HOSTDRV_RESIDENT";
	static const char state_code[] = "M173_HOSTDRV_STATE";
	static const unsigned mutations[] = {10, 16, 17}; // version, policy, reserved
	HOSTDRV_TEST_SESSION session = {0};
	char path[MAX_PATH], bad[MAX_PATH], error[256];
	BYTE *data = NULL;
	UINT size, pos, i;
	const char *problem = "could not prepare HOSTDRV state fixture";

	SPRINTF(path, "vaeg-hostdrv-%lu.sts", (unsigned long)getpid());
	SPRINTF(bad, "vaeg-hostdrv-%lu-bad.sts", (unsigned long)getpid());
	file_delete(path);
	file_delete(bad);
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	if (!hostdrv_bind_lifecycle(&ops, &session))
		goto done;
	session.marks.generation = 42;
	session.marks.serial = 9;
	if (statsave_save(path) != STATFLAG_SUCCESS || read_whole_file(path, &data, &size) != SUCCESS ||
	    statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS)
		goto done;
	for (pos = 0x30; pos + 16 <= size;
	     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
		if (!memcmp(data + pos, "HOSTDRV\0\0\0", 10))
			break;
	if (pos + 24 > size || LOADINTELDWORD(data + pos + 12) != 8 ||
	    hostdrv_get16(data + pos + 18) != 9 || hostdrv_get32(data + pos + 20) != 42)
		goto done;

	problem = "HOSTDRV busy reset or resident save/load guard failed";
	session.grant = session.resident = 1;
	CPU_IP = 0x1234;
	mem[0x20000] = 0x5a;
	for (i = 0; i < 2; ++i) {
		UINT16 ip = CPU_IP;
		if (statsave_save_checked(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, resident_code) || file_attr(bad) != -1 ||
		    statsave_check(path, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, resident_code) ||
		    statsave_check_hostfat_override(path, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, resident_code) ||
		    statsave_load_checked(path, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, resident_code) ||
		    statsave_load_hostfat_override_checked(path, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, resident_code) || CPU_IP != ip || mem[0x20000] != 0x5a ||
		    hostdrv_bind_lifecycle(NULL, NULL))
			goto done;
		if (!i) {
#if defined(VAEG_UPD9002_M42_TESTING)
			CPU_RESETREQ = 1;
			upd9002_m42_process_cpu_reset_request();
			if (!session.saw_cpu_shutdown || CPU_RESETREQ)
				goto done;
#else
			hostdrv_reset(0);
#endif
			if (!session.resident || session.grant)
				goto done;
		}
	}
	pccore_reset();
	if (session.resident || session.cleared_while_live || mem[0x20000] != 0)
		goto done;

	problem = hostdrv_test_bootstrap(&session);
	if (problem)
		goto done;

	problem = "invalid HOSTDRV state was not rejected before mutation";
	CPU_IP = 0x4321;
	mem[0x20000] = 0xa5;
	session.grant = 1;
	for (i = 0; i < NELEMENTS(mutations); ++i) {
		unsigned offset = pos + mutations[i];
		if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS)
			goto done;
		data[offset] ^= 1;
		if (write_state_fixture(bad, data, size) != SUCCESS ||
		    statsave_check(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, state_code) ||
		    statsave_load_hostfat_override_checked(bad, error, sizeof(error)) != STATFLAG_FAILURE ||
		    !hostdrv_test_error(error, state_code) || !session.grant || CPU_IP != 0x4321 ||
		    mem[0x20000] != 0xa5)
			goto done;
		data[offset] ^= 1;
	}
	problem = "uninstalled HOSTDRV state failed to merge marks or revoke the pending grant";
	session.marks.generation = 50;
	session.marks.serial = 3;
	if (statsave_load(path) != STATFLAG_SUCCESS || session.grant || session.resident ||
	    session.marks.generation != 50 || session.marks.serial != 9 || mem[0x20000] != 0 ||
	    !hostdrv_bind_lifecycle(NULL, NULL))
		goto done;
	problem = NULL;

done:
	upd9002_debug_reset();
	pccore_reset();
	hostdrv_bind_lifecycle(NULL, NULL);
	pccore_term();
	soundmng_deinitialize();
	if (data)
		_MFREE(data);
	file_delete(path);
	file_delete(bad);
	if (problem)
		return fail("HOSTDRV lifecycle", problem);
	fprintf(stderr, "selftest: HOSTDRV reset, bootstrap entry, resident guards and uninstalled state policy ok\n");
	return SUCCESS;
}

/* M194: a state from before the I8087 section was renamed holds it as UPD8087
 * and still loads, 8087 included. */
static int test_state_old_8087_section(const char *path, const char *oldpath) {
	BYTE saved[I8087_STATE_IMAGE_SIZE];
	BYTE loaded[I8087_STATE_IMAGE_SIZE];
	BYTE *data = NULL;
	char err[256];
	UINT size, pos;
	BOOL found = FALSE;
	int ret;

	i8087.service_remainder = 7654321;
	if (!i8087_store_machine_state(&i8087, saved, sizeof(saved)) ||
	    statsave_save(path) != STATFLAG_SUCCESS || read_whole_file(path, &data, &size) != SUCCESS)
		return fail("8087 statsave", "M194_OLD_SECTION_BASELINE");
	for (pos = 0x30; pos + 16 <= size;
	     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U)) {
		if (!memcmp(data + pos, "I8087\0\0\0\0\0", 10)) {
			CopyMemory(data + pos, "UPD8087", 7);
			found = TRUE;
			break;
		}
	}
	ret = found ? write_state_fixture(oldpath, data, size) : FAILURE;
	_MFREE(data);
	if (ret != SUCCESS)
		return fail("8087 statsave", "M194_OLD_SECTION_FIXTURE");
	i8087.service_remainder = 1;
	ZeroMemory(err, sizeof(err));
	if (statsave_check(oldpath, err, sizeof(err)) != STATFLAG_SUCCESS ||
	    statsave_load(oldpath) != STATFLAG_SUCCESS ||
	    !i8087_store_machine_state(&i8087, loaded, sizeof(loaded)) ||
	    memcmp(saved, loaded, sizeof(saved))) {
		fprintf(stderr, "selftest: old 8087 section: %s\n", err);
		return fail("8087 statsave", "M194_OLD_SECTION_LOAD");
	}
	fprintf(stderr, "selftest: a state with the UPD8087 section name loads\n");
	return SUCCESS;
}

static int test_statsave(void) {
	char path1[MAX_PATH];
	char path2[MAX_PATH];
	char pathbad[MAX_PATH];
	char err[256];
	BYTE *hostfat_image;
	UINT16 identity_ip;
	BYTE identity_memory;
	UINT8 saved_8087_enable;
	UINT32 saved_8087_config_clock;
	UINT32 expected_8087_clock;
	UINT64 expected_8087_remainder;
	int ret;
#if defined(VAEG_UPD780_INTEGRATION_TESTING)
	static const UINT8 f4_program[] = {0xaf, 0x3e, 0x5a, 0xd3, 0xf4, 0x00};
	VAEG_UPD780_INTEGRATION_TRACE_STATE upd780trace;
#endif

	SPRINTF(path1, "vaeg-selftest-%lu-1.sts", (unsigned long)getpid());
	SPRINTF(path2, "vaeg-selftest-%lu-2.sts", (unsigned long)getpid());
	SPRINTF(pathbad, "vaeg-selftest-%lu-bad.sts", (unsigned long)getpid());
	file_delete(path1);
	file_delete(path2);
	file_delete(pathbad);
	hostfat_image = NULL;
	saved_8087_enable = np2cfg.i8087_enable;
	saved_8087_config_clock = np2cfg.i8087_clock_hz;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	selftest_select_8259_mode();
	/* Exercise the actual state-save section with a nonzero clock residue and
	 * a pending unmasked exception, rather than only testing the codec directly. */
	np2cfg.i8087_enable = 1;
	np2cfg.i8087_clock_hz = 8000000U;
	pccore_reset();
	selftest_select_8259_mode();
	if (!i8087.enabled || (i8087.clock_hz != 8000000U)) {
		pccore_term();
		soundmng_deinitialize();
		return fail("8087 statsave", "reset did not apply enabled 8 MHz configuration");
	}
	i8087.service_remainder = 1234567;
	i8087.status |= I8087_STATUS_IE;
	i8087_set_control(&i8087, (uint16_t)(i8087.control & (uint16_t)~I8087_STATUS_IE));
	if (!i8087.busy || !i8087.pending_interrupt ||
	    (i8087.status & (I8087_STATUS_IR | I8087_STATUS_B)) != (I8087_STATUS_IR | I8087_STATUS_B)) {
		pccore_term();
		soundmng_deinitialize();
		return fail("8087 statsave", "pending exception was not armed");
	}
	pic_setirq(IRQ_NDP);
	expected_8087_clock = i8087.clock_hz;
	expected_8087_remainder = i8087.service_remainder;
#if defined(VAEG_UPD9002_M46_TESTING)
	if (upd9002_dispatch_normalization_verify_live() != SUCCESS) {
		pccore_term();
		soundmng_deinitialize();
		return fail("dispatch normalization", "initialization/reset changed tables");
	}
#endif

#if defined(VAEG_UPD9002_M44_TESTING)
	if (upd9002_state_scenario_requested()) {
		ret = upd9002_state_scenario_run();
		pccore_term();
		soundmng_deinitialize();
		return (ret == SUCCESS) ? SUCCESS : fail("statsave-scenario", "scenario operation failed");
	}
#endif
	ret = STATFLAG_SUCCESS;
	if ((pccore.multiple != PCCORE_STANDARD_MULTIPLE) ||
	    (pccore.realclock != pccore.baseclock * PCCORE_STANDARD_MULTIPLE) ||
	    (pccore_cpu_multiple() != np2cfg.multiple)) {
		ret = STATFLAG_FAILURE;
	}
#if defined(VAEG_UPD9002_M42_TESTING)
	if ((ret == STATFLAG_SUCCESS) &&
	    (upd9002_harness_run_manifest(VAEG_UPD9002_HARNESS_MANIFEST_PATH) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
	if ((ret == STATFLAG_SUCCESS) &&
	    (upd9002_fixture_verify(VAEG_UPD9002_FIXTURE_PATH) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
#endif

#if defined(VAEG_UPD780_INTEGRATION_TESTING)
	if (ret == STATFLAG_SUCCESS) {
		subsystem_upd780_test_reset();
		subsystem_upd780_test_install(0, f4_program, sizeof(f4_program));
		subsystem_upd780_test_set_pc(0);
		subsystem_upd780_test_set_clock(22);
		subsystem_exec();
		subsystem_upd780_test_get_trace(&upd780trace);
		if ((upd780trace.f4_count != 1) || (upd780trace.f4_last_value != 0x5a)) {
			ret = STATFLAG_FAILURE;
		}
	}
#endif

	if (ret == STATFLAG_SUCCESS) {
		hostfat_image = (BYTE *)_MALLOC(HOSTFAT_IMAGE_SIZE, "hostfat-state-selftest");
		if (hostfat_image == NULL) {
			ret = STATFLAG_FAILURE;
		} else {
			ZeroMemory(hostfat_image, HOSTFAT_IMAGE_SIZE);
			hostfat_image[0] = 0xf0;
			ret = (hostfat_mount_image(hostfat_image, HOSTFAT_IMAGE_SIZE) == SUCCESS)
			          ? STATFLAG_SUCCESS
			          : STATFLAG_FAILURE;
		}
	}
	if (ret == STATFLAG_SUCCESS) {
		/* Match the GUI save boundary so host audio cannot advance YMFM state mid-save. */
		soundmng_stop();
		ret = statsave_save(path1);
	}
#if defined(VAEG_UPD9002_M44_TESTING)
	if ((ret == STATFLAG_SUCCESS) && (upd9002_statsave_boundary_verify(path1) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
#endif
	if (ret == STATFLAG_SUCCESS) {
		ZeroMemory(err, sizeof(err));
		ret = statsave_check(path1, err, sizeof(err));
	}
	if (ret == STATFLAG_SUCCESS) {
		hostfat_image[HOSTFAT_SECTOR_SIZE] ^= 0x5a;
		if (hostfat_mount_image(hostfat_image, HOSTFAT_IMAGE_SIZE) != SUCCESS) {
			ret = STATFLAG_FAILURE;
		} else {
			UINT32 mismatched_digest;

			identity_ip = CPU_IP;
			identity_memory = upd9002_memoryread_nowait(0x0400);
			mismatched_digest = hostfat_image_digest();
			ZeroMemory(err, sizeof(err));
			if ((statsave_check(path1, err, sizeof(err)) != STATFLAG_FAILURE) ||
			    (strstr(err, "HOSTFAT snapshot") == NULL) || (CPU_IP != identity_ip) ||
			    (upd9002_memoryread_nowait(0x0400) != identity_memory)) {
				ret = STATFLAG_FAILURE;
			}
			ZeroMemory(err, sizeof(err));
			if (ret == STATFLAG_SUCCESS) {
				if (statsave_check_hostfat_override(path1, err, sizeof(err)) != STATFLAG_SUCCESS) {
					ret = STATFLAG_FAILURE;
				} else {
					CPU_IP ^= 0x0100;
					upd9002_memorywrite_nowait(0x0400, identity_memory ^ 0xff);
					if ((statsave_load_hostfat_override(path1) != STATFLAG_SUCCESS) ||
					    (CPU_IP != identity_ip) ||
					    (upd9002_memoryread_nowait(0x0400) != identity_memory) ||
					    (hostfat_image_digest() != mismatched_digest)) {
						ret = STATFLAG_FAILURE;
					}
				}
			}
		}
		hostfat_image[HOSTFAT_SECTOR_SIZE] ^= 0x5a;
		if ((ret == STATFLAG_SUCCESS) &&
		    (hostfat_mount_image(hostfat_image, HOSTFAT_IMAGE_SIZE) != SUCCESS)) {
			ret = STATFLAG_FAILURE;
		}
	}
	if ((ret == STATFLAG_SUCCESS) && (test_state_old_8087_section(path2, pathbad) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
	if ((ret == STATFLAG_SUCCESS) &&
	    (make_statsave_with_retired_fmboard(path1, pathbad) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS) {
		identity_ip = CPU_IP;
		identity_memory = upd9002_memoryread_nowait(0x0400);
		ZeroMemory(err, sizeof(err));
		if ((statsave_check(pathbad, err, sizeof(err)) != STATFLAG_FAILURE) ||
		    (strstr(err, "retired sound hardware") == NULL) || (CPU_IP != identity_ip) ||
		    (upd9002_memoryread_nowait(0x0400) != identity_memory) ||
		    (statsave_load(pathbad) != STATFLAG_FAILURE) || (CPU_IP != identity_ip) ||
		    (upd9002_memoryread_nowait(0x0400) != identity_memory)) {
			ret = STATFLAG_FAILURE;
		}
	}
	if ((ret == STATFLAG_SUCCESS) &&
	    (make_statsave_with_unsupported_subcpu(path1, pathbad) != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
	if ((ret == STATFLAG_SUCCESS) && (statsave_load(pathbad) != STATFLAG_FAILURE)) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS) {
		/* Force the loader to initialize a different baseline before the saved
		 * I8087 section is applied. */
		np2cfg.i8087_enable = 0;
		np2cfg.i8087_clock_hz = 5000000U;
		ret = statsave_load(path1);
	}
	if ((ret == STATFLAG_SUCCESS) && (!i8087.enabled || i8087.clock_hz != expected_8087_clock ||
	                                  i8087.service_remainder != expected_8087_remainder ||
	                                  !i8087.busy || !i8087.pending_interrupt ||
	                                  (i8087.status & (I8087_STATUS_IR | I8087_STATUS_B)) !=
	                                      (I8087_STATUS_IR | I8087_STATUS_B) ||
	                                  !(pic.pi[1].irr & PIC_NDP))) {
		ret = STATFLAG_FAILURE;
	}
#if defined(VAEG_UPD9002_M46_TESTING)
	if ((ret == STATFLAG_SUCCESS) && (upd9002_dispatch_normalization_verify_live() != SUCCESS)) {
		ret = STATFLAG_FAILURE;
	}
#endif
#if defined(VAEG_UPD780_INTEGRATION_TESTING)
	if (ret == STATFLAG_SUCCESS) {
		subsystem_upd780_test_get_trace(&upd780trace);
		if ((upd780trace.f4_count != 1) || (upd780trace.f4_last_value != 0x5a)) {
			ret = STATFLAG_FAILURE;
		}
	}
#endif
	if (ret == STATFLAG_SUCCESS) {
		/* statsave_load() resumes audio after restoring the captured state. */
		soundmng_stop();
		ret = statsave_save(path2);
	}
#if defined(VAEG_UPD9002_SSTS_TESTING)
	/* Keep the legacy trace selftest's first eight CPU steps stable: the
	 * existing M42/M60a trace contract runs before these additional 8087
	 * production fixtures.  The fixtures still use the real machine path and
	 * run while the machine is live; by this point the bounded trace window has
	 * already completed. */
	if (ret == STATFLAG_SUCCESS && test_8087_production_path() != SUCCESS) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS && test_8087_production_inventory() != SUCCESS) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS && test_8087_cpu_decode_seams() != SUCCESS) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS && test_8087_guest_interrupt_route() != SUCCESS) {
		ret = STATFLAG_FAILURE;
	}
	if (ret == STATFLAG_SUCCESS && test_8087_pic_input_modes() != SUCCESS) {
		ret = STATFLAG_FAILURE;
	}
#endif
	np2cfg.i8087_enable = saved_8087_enable;
	np2cfg.i8087_clock_hz = saved_8087_config_clock;
	pccore_term();
	soundmng_deinitialize();
	hostfat_unmount();
	if (hostfat_image != NULL) {
		_MFREE(hostfat_image);
	}

	if (ret != STATFLAG_SUCCESS) {
		file_delete(path1);
		file_delete(path2);
		file_delete(pathbad);
		return (fail("statsave", "save/check/load returned failure"));
	}
	if (compare_statsave_stable_sections(path1, path2) != SUCCESS) {
		file_delete(path1);
		file_delete(path2);
		file_delete(pathbad);
		return (fail("statsave", "save/load/save bytes differ"));
	}

	file_delete(path1);
	file_delete(path2);
	file_delete(pathbad);
	fprintf(stderr, "selftest: statsave ok\n");
	return (SUCCESS);
}

/* Drop every section named in names[] to emulate a state from an older build. */
static int make_statsave_without_sections(const char *source, const char *destination,
                                          const char *const *names, UINT count) {
	BYTE *data;
	UINT size;
	UINT pos;
	UINT out;
	UINT removed;
	FILEH fh;
	int ret;

	data = NULL;
	if (read_whole_file(source, &data, &size) != SUCCESS) {
		return (FAILURE);
	}
	removed = 0;
	pos = 0x30;
	out = 0x30;
	while ((pos + 16) <= size) {
		UINT body_size;
		UINT padded;
		UINT i;
		BOOL drop;

		body_size = LOADINTELDWORD(data + pos + 12);
		padded = (body_size + 15) & ~15U;
		if ((pos + 16 + padded) > size) {
			break;
		}
		drop = FALSE;
		for (i = 0; i < count; i++) {
			const UINT length = (UINT)strlen(names[i]);
			if (!memcmp(data + pos, names[i], length) &&
			    ((length >= 10) || (data[pos + length] == '\0'))) {
				drop = TRUE;
			}
		}
		if (drop) {
			removed++;
		} else {
			memmove(data + out, data + pos, 16 + padded);
			out += 16 + padded;
		}
		pos += 16 + padded;
	}
	ret = FAILURE;
	fh = file_create(destination);
	if ((removed == count) && (pos == size) && (fh != FILEH_INVALID) &&
	    (file_write(fh, data, out) == out)) {
		ret = SUCCESS;
	}
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
	_MFREE(data);
	return (ret);
}

static void v1v2_state_set_nondefault(void) {
	static const BYTE ranges[8] = {0x50, 0x00, 0x5b, 0x00, 0x60, 0x00, 0x6f, 0x00};
	UINT i;

	iocore_out8(0x153, 0x01);
	iocore_out8(0x031, 0x02);
	iocore_out8(0x071, 0xfe);
	iocore_out8(0x070, 0x37);
	iocore_out8(0x05d, 0x00);
	iocore_out8(0x034, 0x41);
	iocore_out8(0x035, 0x95);
	iocore_out8(0x032, iocore_inp8(0x032) | 0x40);
	/* GVAM transitions reset the plane; explicitly select the state fixture. */
	iocore_out8(0x05d, 0x00);
	for (i = 0; i < 8; i++) {
		iocore_out8(0xffe0 + i, ranges[i]);
	}
	iocore_out8(0xffef, 0x13);
}

static BOOL v1v2_state_is_nondefault(void) {
	static const BYTE ranges[8] = {0x50, 0x00, 0x5b, 0x00, 0x60, 0x00, 0x6f, 0x00};

	return memoryva_88_mode == 1 && !(iocore_inp8(0x153) & 0x40) && memoryva_88_port31 == 0x02 &&
	       iocore_inp8(0x071) == 0xfe && iocore_inp8(0x070) == 0x37 && iocore_inp8(0x05c) == 0xfa &&
	       iocore_inp8(0x034) == 0x41 && iocore_inp8(0x035) == 0x95 &&
	       (iocore_inp8(0x032) & 0x40) && !memcmp(upd9002_iotrap.ranges, ranges, sizeof(ranges)) &&
	       upd9002_iotrap.control == 0x13;
}

static int test_gvam_transition(void) {
	REG8 saved_port;
	const char *problem = NULL;
	UINT native;
	UINT old;
	UINT next;
	UINT plane;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	saved_port = iocore_inp8(0x032);

	/* Exercise the real port handler: both edges, both same-value writes,
	 * every independent selection, and unchanged native-mode behavior. */
	for (native = 0; native < 2; native++) {
		memoryva_88_mode = native ? 0 : 1;
		for (old = 0; old < 2; old++) {
			for (next = 0; next < 2; next++) {
				for (plane = 0; plane < 4; plane++) {
					const UINT expected = (!native && old != next) ? 3 : plane;
					memoryva_88_alu.gvam = (UINT8)old;
					iocore_out8(0x05c + plane, 0);
					iocore_out8(0x032, (saved_port & ~0x40) | (next << 6));
					if (memoryva_88_plane != expected || memoryva_88_alu.gvam != next) {
						problem = "GVAM transition/same-write/native selection mismatch";
					}
				}
			}
		}
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return fail("GVAM transitions", problem);
	}
	fprintf(stderr, "selftest: GVAM transitions 32 cases ok\n");
	return SUCCESS;
}

static BOOL v1v2_state_is_default(void) {
	static const BYTE zero[8] = {0};

	return memoryva_88_mode == 0 && (iocore_inp8(0x153) & 0x40) && memoryva_88_port31 == 0 &&
	       iocore_inp8(0x071) == 0xff && iocore_inp8(0x070) == 0x00 && iocore_inp8(0x05c) == 0xf8 &&
	       iocore_inp8(0x034) == 0 && iocore_inp8(0x035) == 0 && !memoryva_88_alu.gvam &&
	       !memcmp(upd9002_iotrap.ranges, zero, sizeof(zero)) && upd9002_iotrap.control == 0;
}

/* M103b: V1/V2 machine state survives a full save/load, and old files without
 * the optional sections load with V3 defaults. */
static int test_v1v2_state_sections(void) {
	static const char *const sections[] = {"MEM88MODE", "MEM88SYS", "MEM88EXT", "MEM88WIN",
	                                       "MEM88GFX",  "MEM88ALU", "UPD9TRAP"};
	char path[MAX_PATH];
	char oldpath[MAX_PATH];
	const char *problem;

	SPRINTF(path, "vaeg-selftest-%lu-v1v2.sts", (unsigned long)getpid());
	SPRINTF(oldpath, "vaeg-selftest-%lu-v1v2-old.sts", (unsigned long)getpid());
	file_delete(path);
	file_delete(oldpath);
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	if (!v1v2_state_is_default()) {
		problem = "reset did not select V3 defaults";
	}
	if (problem == NULL) {
		v1v2_state_set_nondefault();
		if (!v1v2_state_is_nondefault()) {
			problem = "nondefault fixture was not applied";
		}
	}
	if (problem == NULL) {
		soundmng_stop();
		if (statsave_save(path) != STATFLAG_SUCCESS) {
			problem = "save failed";
		}
	}
	if (problem == NULL) {
		pccore_reset();
		if (!v1v2_state_is_default() || (statsave_load(path) != STATFLAG_SUCCESS) ||
		    !v1v2_state_is_nondefault()) {
			problem = "new sections did not round-trip";
		}
	}
	if ((problem == NULL) &&
	    (make_statsave_without_sections(path, oldpath, sections,
	                                    sizeof(sections) / sizeof(sections[0])) != SUCCESS)) {
		problem = "could not build an old-format state";
	}
	if (problem == NULL) {
		v1v2_state_set_nondefault();
		if ((statsave_load(oldpath) != STATFLAG_SUCCESS) || !v1v2_state_is_default()) {
			problem = "old-format state did not load with V3 defaults";
		}
	}
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	file_delete(oldpath);
	if (problem != NULL) {
		return (fail("V1/V2 state sections", problem));
	}
	fprintf(stderr, "selftest: V1/V2 state sections ok\n");
	return (SUCCESS);
}

/* M155: two 8255s wired as the PC-8801 main and disk-unit ports. */
static _I8255CFG selftest_ppi_main_cfg;
static _I8255CFG selftest_ppi_sub_cfg;
static _I8255 selftest_ppi_main;
static _I8255 selftest_ppi_sub;

static void selftest_ppi_sub_to_main_a(BYTE dat) {
	i8255_businportb(&selftest_ppi_main_cfg, dat);
}

static void selftest_ppi_sub_to_main_b(BYTE dat) {
	i8255_businporta(&selftest_ppi_main_cfg, dat);
}

static void selftest_ppi_sub_to_main_c(BYTE dat) {
	i8255_businportc(&selftest_ppi_main_cfg, (BYTE)(dat >> 4));
}

static void selftest_ppi_main_to_sub_c(BYTE dat) {
	i8255_businportc(&selftest_ppi_sub_cfg, (BYTE)(dat >> 4));
}

static BYTE selftest_ppi_sub_driven_a(BOOL *driven) {
	return i8255_drivenporta(&selftest_ppi_sub_cfg, driven);
}

static BYTE selftest_ppi_sub_driven_b(BOOL *driven) {
	return i8255_drivenportb(&selftest_ppi_sub_cfg, driven);
}

/* A mode word resets the output latches and the peer sees the change. */
static int test_i8255_mode_reset(void) {
	const char *problem = NULL;

	i8255_init(&selftest_ppi_main_cfg, &selftest_ppi_main);
	i8255_init(&selftest_ppi_sub_cfg, &selftest_ppi_sub);
	selftest_ppi_sub_cfg.busoutporta = selftest_ppi_sub_to_main_a;
	selftest_ppi_sub_cfg.busoutportb = selftest_ppi_sub_to_main_b;
	selftest_ppi_sub_cfg.busoutportc = selftest_ppi_sub_to_main_c;
	selftest_ppi_main_cfg.busoutportc = selftest_ppi_main_to_sub_c;
	i8255_reset(&selftest_ppi_main_cfg);
	i8255_reset(&selftest_ppi_sub_cfg);
	i8255_outctrl(&selftest_ppi_main_cfg, 0x93); /* A, B, C lower in */
	i8255_outctrl(&selftest_ppi_sub_cfg, 0x81);  /* A, B, C upper out */
	i8255_outportc(&selftest_ppi_sub_cfg, 0x10); /* PC4 */
	i8255_outporta(&selftest_ppi_sub_cfg, 0x5a);
	i8255_outportb(&selftest_ppi_sub_cfg, 0xa5);
	if (((i8255_inportc(&selftest_ppi_main_cfg) & 0x01) != 0x01) ||
	    (i8255_inportb(&selftest_ppi_main_cfg) != 0x5a) ||
	    (i8255_inporta(&selftest_ppi_main_cfg) != 0xa5)) {
		problem = "sub outputs did not reach the main inputs";
	}
	if (problem == NULL) {
		i8255_outctrl(&selftest_ppi_sub_cfg, 0x91);
		if ((i8255_inportc(&selftest_ppi_sub_cfg) & 0xf0) ||
		    (i8255_inportc(&selftest_ppi_main_cfg) & 0x01) ||
		    (i8255_inporta(&selftest_ppi_main_cfg) != 0x00)) {
			problem = "a mode word did not reset the output latches";
		}
	}
	if (problem == NULL) {
		/* Bit set/reset words leave the other latches alone. */
		i8255_outctrl(&selftest_ppi_sub_cfg, 0x09); /* set PC4 */
		i8255_outportb(&selftest_ppi_sub_cfg, 0x3c);
		i8255_outctrl(&selftest_ppi_sub_cfg, 0x0b); /* set PC5 */
		if (((i8255_inportc(&selftest_ppi_main_cfg) & 0x03) != 0x03) ||
		    (i8255_inporta(&selftest_ppi_main_cfg) != 0x3c)) {
			problem = "a bit set/reset word changed another latch";
		}
	}
	/* M157: the peer drives A/B before this side switches them to input;
	 * the input ports then read the peer's pins, not a stale latch. */
	if (problem == NULL) {
		selftest_ppi_main_cfg.peekporta = selftest_ppi_sub_driven_b;
		selftest_ppi_main_cfg.peekportb = selftest_ppi_sub_driven_a;
		i8255_outctrl(&selftest_ppi_main_cfg, 0x80); /* all outputs */
		i8255_outporta(&selftest_ppi_main_cfg, 0xc0);
		i8255_outportb(&selftest_ppi_main_cfg, 0xf0);
		i8255_outctrl(&selftest_ppi_sub_cfg, 0x81);
		i8255_outporta(&selftest_ppi_sub_cfg, 0x12);
		i8255_outportb(&selftest_ppi_sub_cfg, 0x34);
		i8255_outctrl(&selftest_ppi_main_cfg, 0x93); /* A, B input now */
		if ((i8255_inportb(&selftest_ppi_main_cfg) != 0x12) ||
		    (i8255_inporta(&selftest_ppi_main_cfg) != 0x34)) {
			problem = "an input port missed data the peer drove before the mode change";
		}
	}
	if (problem != NULL) {
		fprintf(stderr, "selftest: i8255 mode failed: %s\n", problem);
		return (FAILURE);
	}
	printf("selftest: i8255 mode reset ok\n");
	return (SUCCESS);
}

/* M103c: program the ICU as the VA ROM does for 8214 mode (F000:1317). */
static void pic8214_test_icu_init(void) {
	iocore_out8(0x188, 0x11);
	iocore_out8(0x18a, 0x00);
	iocore_out8(0x18a, 0x80);
	iocore_out8(0x18a, 0x03);
	iocore_out8(0x18a, 0x7f);
}

static BOOL pic8214_test_offered(void) {
	return (pic.pi[0].irr & PIC_SLAVE) != 0;
}

/* M103c: 8214-mode interrupt controller (BNN manual 5.2.2). */
static int test_pic8214_mode(void) {
	static const BYTE z80_code[] = {
	    0xed, 0x5e, /* IM 2 */
	    0x3e, 0x30, /* LD A,30h */
	    0xed, 0x47, /* LD I,A */
	    0xfb,       /* EI */
	    0x00,       /* NOP */
	    0x18, 0xfe, /* JR $ (compatible 1008h) */
	};
	static const char *const sections[] = {"PIC8214"};
	char path[MAX_PATH];
	char oldpath[MAX_PATH];
	_NEVENTITEM item;
	_PIC8214 saved;
	const char *problem;
	UINT i;

	SPRINTF(path, "vaeg-selftest-%lu-8214.sts", (unsigned long)getpid());
	SPRINTF(oldpath, "vaeg-selftest-%lu-8214-old.sts", (unsigned long)getpid());
	file_delete(path);
	file_delete(oldpath);
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;

	/* Reset: 8214 mode, nothing enabled, general timer 2 idle. */
	if (pic8214.mode8259 || pic8214.inte || pic8214.mask || pic8214.irr ||
	    (pic8214.pending != PIC8214_NONE) || nevent_iswork(NEVENT_GENTIMER2)) {
		problem = "reset state is not idle 8214 mode";
	}
	pic8214_test_icu_init();
	/* All E6h transitions: only newly permitted source latches clear;
	 * unrelated levels, same-value writes and already offered vectors stay. */
	if (problem == NULL) {
		UINT old;
		UINT next;
		UINT pending;
		for (pending = 0; pending < 4; pending++) {
			for (old = 0; old < 8; old++) {
				for (next = 0; next < 8; next++) {
					REG8 expected = 0xff;
					UINT level;
					pic8214.mask = (UINT8)old;
					pic8214.irr = 0xff;
					pic8214.pending = pending < 3 ? (UINT8)pending : PIC8214_NONE;
					for (level = 0; level < 3; level++) {
						const UINT bit = 1U << (2 - level);
						if ((next & ~old & bit) && pending != level) {
							expected &= (REG8) ~(1U << level);
						}
					}
					iocore_out8(0xe6, (REG8)next);
					if (pic8214.irr != expected || pic8214.mask != next ||
					    pic8214.pending != (pending < 3 ? pending : PIC8214_NONE)) {
						problem = "E6h transition cleared wrong request or pending vector";
					}
				}
			}
		}
		/* Return to the ordinary production-path interrupt fixture. */
		pic8214.irr = 0;
		pic8214.pending = PIC8214_NONE;
		iocore_out8(0xe6, 0);
	}
	/* E6h masks levels 0-2 at the request input. */
	if (problem == NULL) {
		pic_setirq(0x02);
		if (pic8214.irr != 0) {
			problem = "masked VRTC was latched";
		}
	}
	if (problem == NULL) {
		iocore_out8(0xe6, 0x07);
		pic_setirq(0x02);
		if ((pic8214.irr != 0x02) || pic8214_test_offered()) {
			problem = "VRTC was not latched or was offered before E4h";
		}
		if ((problem == NULL) && !nevent_iswork(NEVENT_GENTIMER2)) {
			problem = "enabling level 2 did not start general timer 2";
		}
	}
	/* E4h arms; with XSGS clear only levels below the status pass. */
	if (problem == NULL) {
		iocore_out8(0xe4, 0x01);
		if (pic8214_test_offered()) {
			problem = "level 1 was offered at current status 1";
		}
		iocore_out8(0xe4, 0x02);
		if ((problem == NULL) && !pic8214_test_offered()) {
			problem = "level 1 was not offered at current status 2";
		}
		iocore_out8(0xe4, 0x09);
		if ((problem == NULL) && !pic8214_test_offered()) {
			problem = "XSGS did not disable the status comparison";
		}
	}
	/* M154: E6h prohibiting a latched level keeps the latch but stops
	 * offering it, so it cannot take the vector of the sound level 4. */
	if (problem == NULL) {
		iocore_out8(0xe6, 0x00);
		if ((pic8214.irr != 0x02) || pic8214_test_offered()) {
			problem = "prohibited VRTC latch was dropped or offered";
		}
		pic_setirq(0x0c); /* sound: level 4 */
		if ((problem == NULL) && !pic8214_test_offered()) {
			problem = "sound level 4 was not offered past a prohibited VRTC latch";
		}
		/* Back to the delivery fixture: VRTC latched and permitted. */
		pic8214.irr = 0x02;
		pic8214.mask = 0x07;
		iocore_out8(0xe4, 0x09);
	}
	/* Native delivery: V30 vector 40h + level, the lowest level first, AEOI. */
	if (problem == NULL) {
		pic_setirq(0x0c); /* sound: level 4 */
		STOREINTELWORD(mem + 0x41 * 4, 0x3000);
		STOREINTELWORD(mem + 0x41 * 4 + 2, 0x2000);
		mem[0x20200] = 0xeb; /* JMP $ */
		mem[0x20201] = 0xfe;
		CPU_CS = 0x2000;
		CS_BASE = 0x20000;
		CPU_IP = 0x0200;
		CPU_SS = 0x3000;
		SS_BASE = 0x30000;
		CPU_SP = 0x0100;
		CPU_FLAG = 0xf202;
		pic_irq();
		if ((CPU_CS != 0x2000) || (CPU_IP != 0x3000) || (pic8214.irr != 0x10) || pic8214.inte ||
		    (pic.pi[0].isr & PIC_SLAVE) || pic8214_test_offered()) {
			problem = "native delivery did not take vector 41h with AEOI";
		}
	}
	/* Nothing more until E4h is written again; then level 4 follows. */
	if (problem == NULL) {
		CPU_IP = 0x0200;
		CPU_FLAG = 0xf202;
		pic_irq();
		if (CPU_IP != 0x0200) {
			problem = "a second interrupt was accepted without re-arming";
		}
		iocore_out8(0xe4, 0x08);
		STOREINTELWORD(mem + 0x44 * 4, 0x3100);
		STOREINTELWORD(mem + 0x44 * 4 + 2, 0x2000);
		pic_irq();
		if ((problem == NULL) && ((CPU_IP != 0x3100) || pic8214.irr)) {
			problem = "re-armed level 4 did not take vector 44h";
		}
	}
	/* Compatible delivery: uPD780 vector 02h through Z80 IM 2. */
	if (problem == NULL) {
		STOREINTELWORD(mem + 0xe1 * 4, 0x1000);
		STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x2000);
		mem[0x20100] = 0x0f; /* BRKEM E1h */
		mem[0x20101] = 0xff;
		mem[0x20102] = 0xe1;
		for (i = 0; i < sizeof(z80_code); i++) {
			mem[0x21000 + i] = z80_code[i];
		}
		mem[0x23002] = 0x00; /* IM 2 table entry (I=30h, vector 02h) */
		mem[0x23003] = 0x20;
		mem[0x22000] = 0x18; /* handler: JR $ */
		mem[0x22001] = 0xfe;
		/* The firmware gives compatible code CS = DS (VA2 ROM F000:13A8). */
		CPU_DS = 0x2000;
		DS_BASE = 0x20000;
		CPU_IP = 0x0100;
		CPU_SP = 0x0100;
		CPU_BP = 0x0200;
		CPU_FLAG = 0xf002;
		/* M103g: with a request waiting, EI ends the CPU time slice one
		 * instruction later so that pic_irq runs in the enabled window. */
		iocore_out8(0xe4, 0x07);
		pic_setirq(0x02);
		CPU_REMCLOCK = 100000;
		for (i = 0; i < 6; i++) {
			upd9002_core_step();
			if ((CPU_IP == 0x1007) && (CPU_REMCLOCK > 1)) {
				problem = "EI with a waiting request did not end the time slice";
			}
		}
		if ((problem == NULL) &&
		    ((CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008) || (CPU_IP != 0x1008))) {
			problem = "compatible fixture did not reach its loop";
		}
	}
	if (problem == NULL) {
		iocore_out8(0xe4, 0x07);
		pic_setirq(0x02);
		pic_irq();
		if ((pic8214.pending != PIC8214_VRTC) || pic8214_test_offered()) {
			problem = "VRTC was not offered to compatible code";
		}
	}
	if (problem == NULL) {
		for (i = 0; (i < 4) && (CPU_IP != 0x2000); i++) {
			upd9002_core_step();
		}
		if ((CPU_IP != 0x2000) || (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008) ||
		    (pic8214.pending != PIC8214_NONE) || pic8214.irr || pic8214.inte ||
		    (CPU_BP != 0x01fe) || (LOADINTELWORD(mem + 0x201fe) != 0x1008)) {
			problem = "Z80 IM 2 did not take the uPD780 vector 02h";
		}
	}
	/* General timer 2 raises level 2 when E6h bit 0 enables it. */
	if (problem == NULL) {
		ZeroMemory(&item, sizeof(item));
		item.flag = NEVENT_SETEVENT;
		pic8214_timer2(&item);
		if ((pic8214.irr != 0x04) || !nevent_iswork(NEVENT_GENTIMER2)) {
			problem = "general timer 2 did not raise level 2";
		}
	}
	/* Save/load round trip, and an older file without PIC8214. */
	if (problem == NULL) {
		saved = pic8214;
		soundmng_stop();
		if (statsave_save(path) != STATFLAG_SUCCESS) {
			problem = "save failed";
		}
	}
	if (problem == NULL) {
		pccore_reset();
		if ((statsave_load(path) != STATFLAG_SUCCESS) || memcmp(&saved, &pic8214, sizeof(saved))) {
			problem = "PIC8214 did not round-trip";
		}
	}
	if ((problem == NULL) &&
	    ((make_statsave_without_sections(path, oldpath, sections, 1) != SUCCESS) ||
	     (statsave_load(oldpath) != STATFLAG_SUCCESS) || !pic8214.mode8259)) {
		problem = "an older state did not load as 8259 mode";
	}
	/* Port 158H selects 8259 mode until reset; the slave works again. */
	if (problem == NULL) {
		pccore_reset();
		iocore_out8(0x158, 0x00);
		pic_setirq(0x08);
		if (!pic8214.mode8259 || !(pic.pi[1].irr & PIC_SGP) || pic8214.irr ||
		    nevent_iswork(NEVENT_GENTIMER2)) {
			problem = "port 158H did not select 8259 mode";
		}
		iocore_out8(0xe4, 0x07);
		pic_setirq(0x02);
		if ((problem == NULL) && (pic8214.irr || pic8214_test_offered())) {
			problem = "8214 registers acted in 8259 mode";
		}
	}
	pccore_term();
	soundmng_deinitialize();
	file_delete(path);
	file_delete(oldpath);
	if (problem != NULL) {
		return (fail("8214 mode", problem));
	}
	fprintf(stderr, "selftest: 8214 mode ok\n");
	return (SUCCESS);
}

static BYTE *v1v2_plane(UINT plane, UINT offset) {
	return grphmem + ((UINT32)plane << 16) + 0x4000 + offset;
}

/* Render graphics rasters 0..y with the frame buffer the VA2 ROM sets up for
 * V1/V2 mode, leaving raster y in grph0_raster. */
static void v1v2_render_to_mode(UINT y, WORD pagemsk, WORD grmode, WORD grres);

static void v1v2_render_to(UINT y, WORD pagemsk, WORD grmode) {
	v1v2_render_to_mode(y, pagemsk, grmode, 0);
}

static void v1v2_render_to_mode(UINT y, WORD pagemsk, WORD grmode, WORD grres) {
	FRAMEBUFFER f = &videova.framebuffer[0];
	BOOL scrn200;
	UINT i;

	f->fsa = 0x10000;
	f->fbw = 0x140;
	f->fbl = 0x190;
	f->dot = 0;
	f->ofx = 0;
	f->ofy = 0;
	f->dsa = 0x10000;
	f->dsh = 0xc8;
	f->dsp = 0;
	videova.grmode = grmode;
	videova.grres = grres;
	videova.pagemsk = pagemsk;
	makegrphva_begin(&scrn200);
	for (i = 0; i <= y; i++) {
		makegrphva_raster();
	}
}

/* M103d: V1/V2 extended GVRAM access, port 31h display bits, palette mode. */
static int test_v1v2_graphics(void) {
	const char *problem;
	BYTE before;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	iocore_out8(0x153, 0x01); /* 88 mode */

	/* Independent access: 5Ch selects plane 0 at C000h. */
	iocore_out8(0x05c, 0);
	upd9002_memorywrite_va(0x1c010, 0xaa);
	if (*v1v2_plane(0, 0x10) != 0xaa) {
		problem = "independent plane write";
	}
	iocore_out8(0x05f, 0);

	/* ALU: plane 0 set, plane 1 reset, plane 2 invert. */
	if (problem == NULL) {
		*v1v2_plane(0, 0x20) = 0x0f;
		*v1v2_plane(1, 0x20) = 0xff;
		*v1v2_plane(2, 0x20) = 0x3c;
		iocore_out8(0x032, iocore_inp8(0x032) | 0x40);
		iocore_out8(0x034, 0x41);
		iocore_out8(0x035, 0x80);
		upd9002_memorywrite_va(0x1c020, 0xf0);
		if (!(iocore_inp8(0x032) & 0x40) || (*v1v2_plane(0, 0x20) != 0xff) ||
		    (*v1v2_plane(1, 0x20) != 0x0f) || (*v1v2_plane(2, 0x20) != 0xcc)) {
			problem = "ALU write";
		}
	}
	/* Comparison read with colour 5 (planes 0 and 2), then latch copies. */
	if (problem == NULL) {
		iocore_out8(0x035, 0x85);
		if (upd9002_memoryread_va(0x1c020) != 0xc0) {
			problem = "comparison read";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x035, 0x90);
		upd9002_memorywrite_va(0x1c030, 0x00);
		iocore_out8(0x035, 0xa0);
		upd9002_memorywrite_va(0x1c040, 0x00);
		iocore_out8(0x035, 0xb0);
		upd9002_memorywrite_va(0x1c050, 0x00);
		if ((*v1v2_plane(0, 0x30) != 0xff) || (*v1v2_plane(1, 0x30) != 0x0f) ||
		    (*v1v2_plane(2, 0x30) != 0xcc) || (*v1v2_plane(0, 0x40) != 0x0f) ||
		    (*v1v2_plane(1, 0x40) != 0) || (*v1v2_plane(1, 0x50) != 0xff) ||
		    (*v1v2_plane(0, 0x50) != 0)) {
			problem = "GDM latch copies";
		}
	}
	/* 34h/35h read back; GAM clear leaves C000h-FFFFh as RAM and TVRAM. */
	if ((problem == NULL) && ((iocore_inp8(0x034) != 0x41) || (iocore_inp8(0x035) != 0xb0))) {
		problem = "34h/35h read back";
	}
	if (problem == NULL) {
		iocore_out8(0x035, 0x00);
		before = *v1v2_plane(0, 0x60);
		upd9002_memorywrite_va(0x1c060, 0x5a);
		upd9002_memorywrite_va(0x1f000, 0x77);
		if ((*v1v2_plane(0, 0x60) != before) || (upd9002_memoryread_va(0x1c060) != 0x5a) ||
		    (textmem[0x6000] != 0x77)) {
			problem = "GAM clear mapping";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x035, 0x80);
		upd9002_memorywrite_va(0x1f000, 0x00);
		if ((textmem[0x6000] != 0x77) || (*v1v2_plane(0, 0x3000) != 0x00)) {
			problem = "GAM set did not map F000h to GVRAM";
		}
		iocore_out8(0x035, 0x00);
		iocore_out8(0x032, iocore_inp8(0x032) & ~0x40);
	}

	/* Port 31h: PM00, GDEN0 and VW1 drive 102h bit 0 and 100h bits 15, 1. */
	if (problem == NULL) {
		videova.grmode = 0x3060;
		videova.grres = 0;
		iocore_out8(0x031, 0x19);
		if ((videova.grmode != 0xb062) || (videova.grres != 0x0001)) {
			problem = "31h did not set the display bits";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x031, 0x00);
		if ((videova.grmode != 0x3060) || (videova.grres != 0)) {
			problem = "31h did not clear the display bits";
		}
	}

	/* Colour overrides 200LINE on the PC-8801 and in the VA's V1/V2 mode. */
	if (problem == NULL) {
		static const struct {
			BOOL pc8801;
			UINT8 model, dat;
			WORD grmode, grres;
		} cases[] = {
		    {TRUE, PCMODEL_VA1, 0x1c, 0xb062, 0x0001},
		    {TRUE, PCMODEL_VA1, 0x1a, 0xb062, 0x0001},
		    {TRUE, PCMODEL_VA1, 0x19, 0xb062, 0x0001},
		    {TRUE, PCMODEL_VA1, 0x08, 0xb060, 0x0000},
		    {TRUE, PCMODEL_VA1, 0x09, 0xb062, 0x0000},
		    {FALSE, PCMODEL_VA1, 0x1c, 0xb062, 0x0001},
		    {FALSE, PCMODEL_VA1, 0x08, 0xb060, 0x0000},
		    {FALSE, PCMODEL_VA2, 0x1c, 0xb062, 0x0001},
		    {FALSE, PCMODEL_VA2, 0x08, 0xb060, 0x0000},
		    {FALSE, PCMODEL_VA2, 0x1a, 0xb062, 0x0001},
		    {FALSE, PCMODEL_VA1, 0x09, 0xb062, 0x0000},
		    {FALSE, PCMODEL_VA1, 0x10, 0x3062, 0x0001},
		    {FALSE, PCMODEL_VA2, 0x18, 0xb062, 0x0001},
		};
		const BOOL saved_pc8801 = memoryva_pc8801, saved_pc8001 = memoryva_pc8001;
		const UINT8 saved_model = pccore.model_va, saved_port31 = memoryva_88_port31;
		const UINT8 saved_88 = memoryva_88_mode;
		const _VIDEOVA saved_video = videova;
		BOOL scrn200;

		memoryva_pc8001 = FALSE;
		memoryva_88_mode = 1;
		for (size_t i = 0; i < NELEMENTS(cases); i++) {
			memoryva_pc8801 = cases[i].pc8801;
			pccore.model_va = cases[i].model;
			videova.grmode = 0x3060;
			videova.grres = 0;
			iocore_out8(0x031, cases[i].dat);
			makegrphva_begin(&scrn200);
			if (memoryva_88_port31 != cases[i].dat || videova.grmode != cases[i].grmode ||
			    videova.grres != cases[i].grres || !!scrn200 != !!(cases[i].grmode & 2)) {
				problem = "M204_PORT31_DISPLAY_MODE";
				break;
			}
			if (cases[i].dat == 0x1c) {
				iocore_out8(0x031, 0x08);
				makegrphva_begin(&scrn200);
				if (memoryva_88_port31 != 0x08 || videova.grmode != 0xb060 || videova.grres ||
				    scrn200) {
					problem = "M204_PORT31_MONO_RELEASE";
					break;
				}
			}
		}
		videova = saved_video;
		memoryva_88_port31 = saved_port31;
		memoryva_88_mode = saved_88;
		pccore.model_va = saved_model;
		memoryva_pc8001 = saved_pc8001;
		memoryva_pc8801 = saved_pc8801;
	}

	/* Palette mode: PLTM2 set uses PLTM1-0, clear derives from PMODE/PM00. */
	if (problem == NULL) {
		videova.palmode = 0x01c0;
		if (videova_palettemode() != 3) {
			problem = "PLTM2 palette mode";
		}
	}
	if (problem == NULL) {
		videova.palmode = 0x00c0;
		iocore_out8(0x032, iocore_inp8(0x032) & ~0x20);
		iocore_out8(0x031, 0x00);
		if (videova_palettemode() != 1) {
			problem = "palette mode for digital monochrome";
		}
		iocore_out8(0x031, 0x10);
		if ((problem == NULL) && (videova_palettemode() != 2)) {
			problem = "palette mode for digital colour";
		}
		iocore_out8(0x032, iocore_inp8(0x032) | 0x20);
		if ((problem == NULL) && (videova_palettemode() != 2)) {
			problem = "palette mode for analogue colour";
		}
		iocore_out8(0x031, 0x00);
		if ((problem == NULL) && (videova_palettemode() != 0)) {
			problem = "palette mode for analogue monochrome";
		}
	}

	/* Multiplane 1 bit/pixel merges into text; 4 bit/pixel does not. */
	if (problem == NULL) {
		videova.grmode = 0x8000;
		videova.grres = 0;
		if (!videova_textmerge()) {
			problem = "1 bit/pixel multiplane not merged";
		}
		videova.grres = 1;
		if ((problem == NULL) && videova_textmerge()) {
			problem = "4 bit/pixel multiplane merged";
		}
	}

	/* Multiplane 4 bit/pixel: 110h G3MSK (bit 7) clear keeps plane 3 out of
	 * the pixel, as the VA2 ROM sets it for V1/V2 (7F47h). */
	if (problem == NULL) {
		*v1v2_plane(0, 0) = 0x80;
		*v1v2_plane(1, 0) = 0x00;
		*v1v2_plane(3, 0) = 0x80;
		v1v2_render_to_mode(0, 0x7f47, 0x8002, 1);
		if (grph0_noraster || (grph0_raster[0] != 0x01)) {
			problem = "plane 3 shown with G3MSK clear";
		}
	}
	if (problem == NULL) {
		v1v2_render_to_mode(0, 0x7fc7, 0x8002, 1);
		if (grph0_noraster || (grph0_raster[0] != 0x09)) {
			problem = "plane 3 hidden with G3MSK set";
		}
		*v1v2_plane(3, 0) = 0x00;
	}

	/* Multiplane 1 bit/pixel ORs the switched-on planes; with 88MD and 400
	 * lines plane 0 is the upper and plane 1 the lower 200 lines. */
	if (problem == NULL) {
		*v1v2_plane(0, 0) = 0x80;
		*v1v2_plane(1, 0) = 0x40;
		v1v2_render_to(0, 0x7f03, 0x8002);
		if (grph0_noraster || (grph0_raster[0] != 1) || (grph0_raster[1] != 1) || grph0_raster[2]) {
			problem = "1 bit/pixel plane OR";
		}
	}
	if (problem == NULL) {
		v1v2_render_to(0, 0x7f43, 0x8000);
		if (grph0_noraster || (grph0_raster[0] != 1) || grph0_raster[1]) {
			problem = "400-line upper half is not plane 0";
		}
	}
	if (problem == NULL) {
		v1v2_render_to(200, 0x7f43, 0x8000);
		if (grph0_noraster || grph0_raster[0] || (grph0_raster[1] != 1)) {
			problem = "400-line lower half is not plane 1";
		}
	}
	if (problem == NULL) {
		v1v2_render_to(200, 0x7f03, 0x8000);
		if (!grph0_noraster) {
			problem = "200-line frame displayed past its height without 88MD";
		}
	}

	/* 31h is V1/V2-only: in V3 mode it leaves the VA display alone. */
	if (problem == NULL) {
		iocore_out8(0x153, 0x41);
		videova.grmode = 0x3060;
		iocore_out8(0x031, 0x19);
		if (videova.grmode != 0x3060) {
			problem = "31h changed the display in V3 mode";
		}
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("V1/V2 graphics", problem));
	}
	fprintf(stderr, "selftest: V1/V2 graphics ok\n");
	return (SUCCESS);
}

/* M104: graphics lines shown in non-native TSP frames (measured rules). */
static int test_graphics_window(void) {
	static const UINT8 sync15[14] = {0xc1, 0x57, 0x1c, 0x00, 0x9f, 0x00, 0x10,
	                                 0x0f, 0x25, 0x00, 0xc8, 0x00, 0x0f, 0x08};
	FRAMEBUFFER f = &videova.framebuffer[0];
	VIDEOVA_GRAPHICS_WINDOW w;
	UINT8 sync[14];
	const char *problem;
	BOOL scrn200;
	UINT y;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;

	/* 15.98 kHz: graphics line 0 is shown 37 lines after sync, whatever TBL. */
	memcpy(sync, sync15, sizeof(sync));
	videova_graphics_window(VIDEOVA_15_98KHZ, 0x8402, sync, &w);
	if (w.startdelay || w.startskip || (w.linelimit != 0xffff)) {
		problem = "ROM 15.98 kHz vector changed the graphics window";
	}
	sync[8] = 32; /* V480PAT T: 235 of 240 lines shown */
	videova_graphics_window(VIDEOVA_15_98KHZ, 0x8402, sync, &w);
	if ((problem == NULL) && ((w.startdelay != 5) || w.startskip)) {
		problem = "15.98 kHz top 32 did not delay graphics by 5 lines";
	}
	sync[8] = 16; /* V480PAT U: 219 of 240 */
	videova_graphics_window(VIDEOVA_15_98KHZ, 0x8402, sync, &w);
	if ((problem == NULL) && (w.startdelay != 21)) {
		problem = "15.98 kHz top 16 did not delay graphics by 21 lines";
	}
	sync[8] = 45; /* V480PAT H45: the top 8 lines hidden */
	videova_graphics_window(VIDEOVA_15_98KHZ, 0x8402, sync, &w);
	if ((problem == NULL) && (w.startdelay || (w.startskip != 8))) {
		problem = "15.98 kHz top 45 did not hide 8 graphics lines";
	}
	videova_graphics_window(VIDEOVA_15_73KHZ, 0x8482, sync, &w);
	if ((problem == NULL) && (w.startdelay || w.startskip || (w.linelimit != 0xffff))) {
		problem = "unmodelled 15.73 kHz frame changed the graphics window";
	}
	/* 24.8 kHz, 200-line graphics: lines 0-200, then repeat (RSM 01) or blank. */
	videova_graphics_window(VIDEOVA_24_8KHZ, 0x8442, sync, &w);
	if ((problem == NULL) && ((w.linelimit != 201) || w.blankafterlimit)) {
		problem = "24.8 kHz RSM = 01 doubling did not stop after line 200";
	}
	videova_graphics_window(VIDEOVA_24_8KHZ, 0x8402, sync, &w);
	if ((problem == NULL) && ((w.linelimit != 201) || !w.blankafterlimit)) {
		problem = "24.8 kHz RSM = 00 did not blank after line 200";
	}
	videova_graphics_window(VIDEOVA_24_8KHZ, 0x8440, sync, &w);
	if ((problem == NULL) && (w.linelimit != 0xffff)) {
		problem = "24.8 kHz 400-line graphics were limited";
	}

	/* Rendering: single-plane 4 bits, graphics line n has colour n + 1. */
	ZeroMemory(f, sizeof(*f));
	f->fbw = 320;
	f->fbl = 0xffff;
	f->dsh = 480;
	for (y = 0; y < 8; y++) {
		grphmem[y * 320] = (BYTE)((y + 1) << 4);
	}
	videova.grmode = 0x8400;
	videova.grres = 0x0001;
	ZeroMemory(&w, sizeof(w));
	w.linelimit = 0xffff;
	w.startdelay = 2;
	makegrphva_begin(&scrn200);
	makegrphva_setwindow(&w);
	makegrphva_raster();
	if ((problem == NULL) && !grph0_noraster) {
		problem = "delayed graphics drew before line 0";
	}
	makegrphva_raster();
	makegrphva_raster();
	if ((problem == NULL) && (grph0_noraster || (grph0_raster[0] != 1))) {
		problem = "delayed graphics did not start with line 0";
	}
	w.startdelay = 0;
	w.startskip = 3;
	makegrphva_begin(&scrn200);
	makegrphva_setwindow(&w);
	makegrphva_raster();
	if ((problem == NULL) && (grph0_noraster || (grph0_raster[0] != 4))) {
		problem = "hidden graphics lines were shown";
	}
	w.startskip = 0;
	w.linelimit = 3;
	makegrphva_begin(&scrn200);
	makegrphva_setwindow(&w);
	for (y = 0; y < 5; y++) {
		makegrphva_raster();
	}
	if ((problem == NULL) && (grph0_noraster || (grph0_raster[0] != 3))) {
		problem = "graphics past the line limit did not repeat the last line";
	}
	w.blankafterlimit = TRUE;
	makegrphva_begin(&scrn200);
	makegrphva_setwindow(&w);
	for (y = 0; y < 5; y++) {
		makegrphva_raster();
	}
	if ((problem == NULL) && !grph0_noraster) {
		problem = "graphics past the line limit were not blank with RSM = 00";
	}
	ZeroMemory(grphmem, 8 * 320);
	ZeroMemory(f, sizeof(*f));
	videova.grmode = 0;
	videova.grres = 0;
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("graphics window", problem));
	}
	fprintf(stderr, "selftest: graphics window ok\n");
	return (SUCCESS);
}

/* Write `size` bytes of `fill` as `name` in directory `dir`. */
static BOOL selftest_write_rom(const char *dir, const char *name, UINT size, BYTE fill) {
	static BYTE data[0x8000];
	char path[MAX_PATH];
	FILEH fh;
	BOOL ok;

	if (size > sizeof(data)) {
		return FALSE;
	}
	FillMemory(data, size, fill);
	file_cpyname(path, dir, sizeof(path));
	file_setseparator(path, sizeof(path));
	file_catname(path, name, sizeof(path));
	fh = file_create(path);
	if (fh == FILEH_INVALID) {
		return FALSE;
	}
	ok = (file_write(fh, data, size) == size);
	file_close(fh);
	return ok;
}

static void selftest_delete_rom(const char *dir, const char *name) {
	char path[MAX_PATH];

	file_cpyname(path, dir, sizeof(path));
	file_setseparator(path, sizeof(path));
	file_catname(path, name, sizeof(path));
	file_delete(path);
}

/* Advance the guest clock without executing guest instructions or reading RX. */
static void cassette_advance(SINT32 clocks) {
	while (CPU_REMCLOCK <= clocks) {
		clocks -= CPU_REMCLOCK;
		CPU_REMCLOCK = 0;
		nevent_progress();
	}
	CPU_REMCLOCK -= clocks;
}

static void cassette_next_event(void) {
	const SINT32 clocks = nevent_getremain(NEVENT_CMT);

	if (clocks >= 0) {
		cassette_advance(clocks);
	}
}

/* Compensate for the I/O dispatcher's bus waits: these fixtures advance
 * the tape clock explicitly while driving the actual port handlers. */
static void cassette_out(UINT port, REG8 data) {
	CPU_REMCLOCK += pccore.multiple;
	iocore_out8(port, data);
}

static REG8 cassette_in(UINT port) {
	CPU_REMCLOCK += pccore.multiple;
	return iocore_inp8(port);
}

static void cassette_reset_8251(void) {
	cassette_out(0x021, 0x00);
	cassette_out(0x021, 0x00);
	cassette_out(0x021, 0x00);
	cassette_out(0x021, 0x40);
	cassette_out(0x021, 0x4e);
	cassette_out(0x021, 0x14);
}

typedef enum {
	CMT_TEST_RUNNING,
	CMT_TEST_PAUSE,
	CMT_TEST_CARRIER_RESTART,
	CMT_TEST_SHORT_RESTART
} CMTTESTSTOP;

/* M202: keep up, let the running tape overwrite RX, or stop at the first
 * end record and restart as a loader would. */
static const char *cassette_monitor_fixture(BOOL keep_up, BOOL mutate, CMTTESTSTOP stop,
                                           UINT scale) {
	static const BYTE first[] = {':', 0x12, 0x34, 0x46, ':', 1, 0x55, 0x56, ':', 0, ':', 0};
	static const BYTE second[] = {':', 0x56, 0x78, 0xce};
	static const char signature[] = "PC-8801 Tape Image(T88)";
	enum {
		BYTE_TICKS = 44,
		FIRST_TICKS = sizeof(first) * BYTE_TICKS,
		SPACE_TICKS = 39
	};
	const UINT mark_ticks = stop == CMT_TEST_SHORT_RESTART ? 240 : 480;
	const UINT blank_ticks = stop == CMT_TEST_SHORT_RESTART ? 0 : 88;
	BYTE t88[sizeof(signature) + 16 + sizeof(first) + 24 + 16 + sizeof(second) + 4] = {0};
	BYTE *tag = t88 + sizeof(signature);
	const SINT32 first_clocks = (SINT32)((UINT64)pccore.realclock * FIRST_TICKS / (4800 * scale));
	const SINT32 mark = (SINT32)((UINT64)pccore.realclock * mark_ticks / (4800 * scale));
	const SINT32 blank = (SINT32)((UINT64)pccore.realclock * blank_ticks / (4800 * scale));
	const SINT32 space = (SINT32)((UINT64)pccore.realclock * SPACE_TICKS / (4800 * scale));
	const SINT32 second_clocks = (SINT32)((UINT64)pccore.realclock * sizeof(second) * BYTE_TICKS /
	                                     (4800 * scale));
	const UINT read_count = keep_up ? sizeof(first) : sizeof(first) - 2;
	SINT32 offset = 0;
	BOOL bad_marker = FALSE;
	UINT i;

	CopyMemory(t88, signature, sizeof(signature));
	STOREINTELWORD(tag, 0x0101);
	STOREINTELWORD(tag + 2, 12 + sizeof(first));
	STOREINTELDWORD(tag + 8, FIRST_TICKS);
	STOREINTELWORD(tag + 12, sizeof(first));
	STOREINTELWORD(tag + 14, 0x01cc);
	CopyMemory(tag + 16, first, sizeof(first));
	tag += 16 + sizeof(first);
	STOREINTELWORD(tag, 0x0103);
	STOREINTELWORD(tag + 2, 8);
	STOREINTELDWORD(tag + 4, FIRST_TICKS);
	STOREINTELDWORD(tag + 8, mark_ticks);
	tag += 12;
	STOREINTELWORD(tag, 0x0102);
	STOREINTELWORD(tag + 2, 8);
	STOREINTELDWORD(tag + 4, FIRST_TICKS + mark_ticks);
	STOREINTELDWORD(tag + 8, SPACE_TICKS);
	tag += 12;
	STOREINTELWORD(tag, 0x0101);
	STOREINTELWORD(tag + 2, 12 + sizeof(second));
	STOREINTELDWORD(tag + 4, FIRST_TICKS + mark_ticks + SPACE_TICKS + blank_ticks);
	STOREINTELDWORD(tag + 8, sizeof(second) * BYTE_TICKS);
	STOREINTELWORD(tag + 12, sizeof(second));
	STOREINTELWORD(tag + 14, 0x01cc);
	CopyMemory(tag + 16, second, sizeof(second));
	if (mutate) {
		tag[16] = ';'; /* single bad record marker */
	}
	cassette_out(0x030, 0x00);
	np2cfg.cmt_fast = (scale == 16);
	if (cmt_open_memory(t88, sizeof(t88)) != SUCCESS) {
		return "M202_CMT_FIXTURE";
	}
	cassette_reset_8251();
	cassette_out(0x030, 0x18); /* motor on, cassette 1200 baud */
	for (i = 0; i < read_count; i++) {
		const SINT32 period = first_clocks * (SINT32)(i + 1) / (SINT32)sizeof(first) -
		                      first_clocks * (SINT32)i / (SINT32)sizeof(first);
		const SINT32 read_delay = stop ? 0 : period / 3;

		cassette_advance(period - offset - 1);
		if (i == 0 && !keep_up && !stop) {
			cassette_out(0x153, 0x40);
			cassette_advance(period * 2);
			if (cmt_position() != 0 || (cmt_status(0x04) & 0x02)) {
				return "M202_CMT_MODE_PAUSE";
			}
			cassette_out(0x153, 0x00);
			if (nevent_getremain(NEVENT_CMT) != 1) {
				return "M202_CMT_MODE_RESUME";
			}
		}
		if (cmt_status(0x04) & 0x02) {
			fprintf(stderr, "cassette early: i=%u keep=%d mutate=%d stop=%d scale=%u pos=%u rem=%d\n",
			        i, keep_up, mutate, stop, scale, cmt_position(), nevent_getremain(NEVENT_CMT));
			return "M202_CMT_EARLY_BYTE";
		}
		cassette_advance(1 + read_delay);
		if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != first[i]) {
			return "M202_CMT_FIRST_RECORD";
		}
		offset = read_delay;
	}
	if (stop == CMT_TEST_CARRIER_RESTART || stop == CMT_TEST_SHORT_RESTART) {
		cassette_out(0x030, 0x10);
		cassette_out(0x030, 0x18); /* no guest clocks pass with the motor off */
		cassette_reset_8251();
		/* Wait for the mark before arming reception, so the duplicate
		 * cannot linger in the latch while the loader polls port 40h. */
		cassette_out(0x021, 0x10);
		const BOOL carrier_in_data = !!(cassette_in(0x040) & 0x04);

		for (i = 0; i < 16 && !(cassette_in(0x040) & 0x04); i++) {
			cassette_next_event();
		}
		if (!(cassette_in(0x040) & 0x04)) {
			return "M202_CMT_CARRIER_MARK";
		}
		const UINT carrier_position = cmt_position();

		cassette_out(0x021, 0x14);
		for (i = 0; i < 16 && !(cassette_in(0x021) & 0x02); i++) {
			cassette_next_event();
		}
		if (!(cassette_in(0x021) & 0x02)) {
			return "M202_CMT_CARRIER_NO_BYTE";
		}
		const REG8 byte = cassette_in(0x020);

		if (carrier_in_data && cmt_position() == read_count + 1 && byte == first[read_count]) {
			return "M202_CMT_CARRIER_DATA";
		}
		if (carrier_in_data || carrier_position != sizeof(first)) {
			return "M202_CMT_CARRIER_POSITION";
		}
		if (cmt_position() != sizeof(first) + 1 || byte != second[0]) {
			return "M202_CMT_CARRIER_NEXT_BYTE";
		}
		return NULL;
	}
	if (stop == CMT_TEST_PAUSE) {
		/* Freeze halfway through the duplicate marker's byte time. */
		const SINT32 period = first_clocks * (SINT32)(read_count + 1) / (SINT32)sizeof(first) -
		                      first_clocks * (SINT32)read_count / (SINT32)sizeof(first);

		cassette_advance(period / 2);
		cassette_out(0x030, 0x10);
		cassette_advance(mark * 4);
		if (cmt_position() != read_count || (cassette_in(0x021) & 0x02) || cmt_carrier()) {
			return "M202_CMT_PAUSE_POSITION";
		}
		cassette_out(0x030, 0x18);
		cassette_advance(period - period / 2 - 1);
		if (cassette_in(0x021) & 0x02) {
			return "M202_CMT_QUICK_START_EARLY";
		}
		cassette_advance(1);
		if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != first[read_count]) {
			return "M202_CMT_QUICK_START_BYTE";
		}
		return NULL;
	}
	cassette_advance(first_clocks - first_clocks * (SINT32)read_count / (SINT32)sizeof(first) -
	                 offset + mark - 1);
	if (cmt_position() != sizeof(first) || !cmt_carrier()) {
		return "M202_CMT_DUPLICATE_DID_NOT_PASS";
	}
	cassette_advance(1);
	if (cmt_carrier()) {
		return "M202_CMT_GAP_START";
	}
	cassette_advance(space);
	if (cmt_carrier()) {
		return "M202_CMT_GAP_BLANK";
	}
	cassette_advance(blank);
	if (cmt_carrier() || cmt_position() != sizeof(first)) {
		return "M202_CMT_GAP_END";
	}
	if (!!(cmt_status(0x04) & 0x02) == keep_up) {
		return "M202_CMT_DUPLICATE_LATCH";
	}
	for (i = 0; i < sizeof(second); i++) {
		cassette_advance(second_clocks * (SINT32)(i + 1) / (SINT32)sizeof(second) -
		                 second_clocks * (SINT32)i / (SINT32)sizeof(second));
		if (!(cmt_status(0x04) & 0x02)) {
			return "M202_CMT_NEXT_READY";
		}
		const REG8 byte = cmt_read();

		if (i == 0) {
			bad_marker = (byte == ';');
			if (!bad_marker && byte != second[i]) {
				return "M202_CMT_NEXT_HEADER";
			}
		} else if (byte != second[i]) {
			return "M202_CMT_NEXT_BODY";
		}
	}
	return bad_marker ? "M202_CMT_NEXT_RECORD" : NULL;
}

static const char *cassette_edge_fixture(UINT scale) {
	static const char signature[] = "PC-8801 Tape Image(T88)";
	BYTE t88[sizeof(signature) + 17 + 12 + 4] = {0};
	BYTE *data = t88 + sizeof(signature);
	BYTE *gap = data + 17;
	const SINT32 second = (SINT32)pccore.realclock;
	const SINT32 byte_clocks = second / 120 / (SINT32)scale;
	const SINT32 retry = second / 600;

	CopyMemory(t88, signature, sizeof(signature));
	STOREINTELWORD(data, 0x0101);
	STOREINTELWORD(data + 2, 13);
	STOREINTELWORD(data + 12, 1);
	data[16] = 0xa5;
	cassette_out(0x030, 0x10);
	np2cfg.cmt_fast = (scale == 16);
	if (cmt_open_memory(t88, sizeof(t88)) != SUCCESS) {
		return "M202_CMT_DATA_ONLY_FIXTURE";
	}
	cassette_reset_8251();
	cassette_out(0x021, 0x10); /* receiver prepares after the motor starts */
	cassette_out(0x030, 0x18);
	if (scale == 1) {
		cassette_advance((second * 3) / 2 - 1);
		if (cmt_carrier() || cmt_position() != 0) {
			return "M202_CMT_DATA_ONLY_SPACE";
		}
		cassette_advance(1);
	}
	const SINT32 mark_clocks = second / (2 * (SINT32)scale);

	if (!cmt_carrier() || nevent_getremain(NEVENT_CMT) != mark_clocks) {
		return "M202_CMT_DATA_ONLY_MARK";
	}
	cassette_advance(mark_clocks);
	cassette_out(0x021, 0x14);
	cassette_advance(byte_clocks - 1);
	if (cmt_carrier() || cmt_position() != 0 || (cassette_in(0x021) & 0x02)) {
		return "M202_CMT_DATA_ONLY_EARLY";
	}
	if (scale == 16) {
		/* Real machine reset must preserve the one clock still owed. */
		pccore_reset();
		cassette_out(0x153, 0x00);
		cassette_reset_8251();
		cassette_out(0x030, 0x18);
		if (!cmt_carrier()) {
			return "M202_CMT_MACHINE_RESET_MARK";
		}
		cassette_advance(mark_clocks);
		if (nevent_getremain(NEVENT_CMT) != 1) {
			return "M202_CMT_MACHINE_RESET_DEADLINE";
		}
	}
	cassette_advance(1);
	if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != 0xa5) {
		return "M202_CMT_DATA_ONLY_BYTE";
	}

	STOREINTELWORD(gap, 0x0102);
	STOREINTELWORD(gap + 2, 8);
	for (UINT ticks = 1; ticks <= 41; ticks += 40) {
		const SINT32 gap_clocks = (SINT32)((UINT64)second * ticks / (4800 * scale));

		STOREINTELDWORD(gap + 8, ticks);
		if (cmt_open_memory(t88, sizeof(t88)) != SUCCESS) {
			return "M202_CMT_SPACE_FIXTURE";
		}
		if (scale == 1) {
			cassette_advance(second * 3 / 2);
		}
		if (!(cassette_in(0x040) & 0x04)) {
			return "M202_CMT_SPACE_FALLBACK_MARK";
		}
		cassette_advance(mark_clocks + byte_clocks);
		if (ticks > 1) {
			if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != 0xa5) {
				return "M202_CMT_SPACE_DATA";
			}
			cassette_advance(byte_clocks);
			if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != 0) {
				return "M202_CMT_SPACE_FULL_BYTE";
			}
			cassette_advance(gap_clocks - byte_clocks);
			if (cassette_in(0x021) & 0x02) {
				return "M202_CMT_SPACE_EXTRA_BYTE";
			}
		} else {
			cassette_advance(gap_clocks);
			if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != 0xa5) {
				return "M202_CMT_SHORT_SPACE_OVERWRITE";
			}
		}
	}

	/* Leave a byte in RX while a long mark is playing. The first request
	 * on re-enable is masked, so only the scheduled retry can latch IR0. */
	STOREINTELWORD(gap, 0x0103);
	STOREINTELDWORD(gap + 8, 9600);
	cassette_out(0x0e6, 0);
	pic8214_withdraw(PIC8214_RXRDY);
	if (cmt_open_memory(t88, sizeof(t88)) != SUCCESS) {
		return "M202_CMT_IRQ_FIXTURE";
	}
	cassette_advance(byte_clocks);
	cassette_out(0x021, 0x10);
	cassette_advance(retry);
	if (!(cassette_in(0x021) & 0x02) || !cmt_carrier() ||
	    nevent_getremain(NEVENT_CMT) <= retry || (pic8214.irr & 1)) {
		return "M202_CMT_IRQ_PRECONDITION";
	}
	cassette_out(0x021, 0x14);
	cassette_out(0x0e6, 4); /* enable RXRDY, level 0 */
	cassette_advance(retry);
	if (!(pic8214.irr & 1) || cassette_in(0x020) != 0xa5) {
		return "M202_CMT_IRQ_RETRY";
	}
	cassette_advance(second * 2 / (SINT32)scale - 2 * retry - 1);
	if (!cmt_carrier()) {
		return "M202_CMT_IRQ_MOVED_DEADLINE";
	}
	cassette_advance(1);
	if (cmt_carrier()) {
		return "M202_CMT_IRQ_MOVED_DEADLINE";
	}
	cassette_out(0x0e6, 0);
	pic8214_withdraw(PIC8214_RXRDY);
	return NULL;
}

/* No recorded mark: poll the synthetic leader on each motor start. */
static const char *cassette_fallback_restart(UINT scale, BOOL t88, BOOL space) {
	static const char signature[] = "PC-8801 Tape Image(T88)";
	static const BYTE raw[] = {0xa5, 0x5a};
	BYTE image[sizeof(signature) + 12 + 16 + sizeof(raw) + 4] = {0};
	BYTE *tag = image + sizeof(signature);
	const SINT32 clock = (SINT32)pccore.realclock;
	const SINT32 byte_clocks = clock / 120 / (SINT32)scale;
	const SINT32 mark_clocks = clock / (2 * (SINT32)scale);
	const SINT32 space_clocks = clock * 3 / 2;

	CopyMemory(image, signature, sizeof(signature));
	if (space) {
		STOREINTELWORD(tag, 0x0102);
		STOREINTELWORD(tag + 2, 8);
		STOREINTELDWORD(tag + 8, 41);
		tag += 12;
	}
	STOREINTELWORD(tag, 0x0101);
	STOREINTELWORD(tag + 2, 12 + sizeof(raw));
	STOREINTELWORD(tag + 12, sizeof(raw));
	CopyMemory(tag + 16, raw, sizeof(raw));
	cassette_out(0x030, 0x10);
	if (cmt_open_memory(t88 ? image : raw, t88 ? sizeof(image) : sizeof(raw)) != SUCCESS) {
		return "M202_CMT_FALLBACK_FIXTURE";
	}
	for (UINT pass = 0; pass < 2; pass++) {
		cassette_reset_8251();
		cassette_out(0x021, 0x10);
		cassette_out(0x030, 0x18);
		if (scale == 1) {
			cassette_advance(space_clocks - 1);
			if ((cassette_in(0x040) & 0x04) || cmt_position() != pass) {
				return "M202_CMT_FALLBACK_SPACE";
			}
			cassette_advance(1);
		}
		if (!(cassette_in(0x040) & 0x04) || cmt_position() != pass) {
			return pass ? "M202_CMT_FALLBACK_RESTART_MARK" : "M202_CMT_FALLBACK_FIRST_MARK";
		}
		cassette_out(0x021, 0x14);
		cassette_advance(mark_clocks);
		if (space && pass == 0) {
			cassette_advance(byte_clocks);
			if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != 0) {
				return "M202_CMT_FALLBACK_RECORDED_SPACE";
			}
			const SINT32 recorded = (SINT32)((UINT64)clock * 41 / (4800 * scale));

			cassette_advance(recorded - byte_clocks);
		}
		cassette_advance(byte_clocks - (pass ? byte_clocks / 2 : 0) - 1);
		if (cmt_position() != pass || (cassette_in(0x021) & 0x02)) {
			return "M202_CMT_FALLBACK_EARLY";
		}
		cassette_advance(1);
		if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != raw[pass]) {
			return "M202_CMT_FALLBACK_BYTE";
		}
		cassette_advance(byte_clocks / 2);
		cassette_out(0x030, 0x10);
		cassette_advance(clock);
	}
	return NULL;
}

/* At 1200 baud ten untimed bytes occupy 400 ticks. At 600 baud the
 * timestamp overlaps their 800 ticks, so the mark starts without a gap. */
static const char *cassette_mixed_timing(UINT scale, BOOL baud1200) {
	static const char signature[] = "PC-8801 Tape Image(T88)";
	BYTE image[sizeof(signature) + 26 + 12 + 4] = {0};
	BYTE *data = image + sizeof(signature);
	BYTE *mark = data + 26;
	const SINT32 byte_clocks = (SINT32)pccore.realclock / (baud1200 ? 120 : 60) / (SINT32)scale;
	const SINT32 gap = baud1200 ? byte_clocks : 0;
	const SINT32 start = byte_clocks * 10 + gap;

	CopyMemory(image, signature, sizeof(signature));
	STOREINTELWORD(data, 0x0101);
	STOREINTELWORD(data + 2, 22);
	STOREINTELWORD(data + 12, 10);
	STOREINTELWORD(mark, 0x0103);
	STOREINTELWORD(mark + 2, 8);
	STOREINTELDWORD(mark + 4, 440);
	STOREINTELDWORD(mark + 8, 240);
	cassette_out(0x030, 0x00);
	if (cmt_open_memory(image, sizeof(image)) != SUCCESS) {
		return "M202_CMT_MIXED_FIXTURE";
	}
	cassette_reset_8251();
	cassette_out(0x021, 0x10);
	cassette_out(0x030, baud1200 ? 0x18 : 0x08);
	cassette_advance(start - 1);
	if ((cassette_in(0x040) & 0x04) || cmt_position() != (baud1200 ? 10 : 9)) {
		return "M202_CMT_MIXED_EARLY_MARK";
	}
	cassette_advance(1);
	if (!(cassette_in(0x040) & 0x04) || cmt_position() != 10) {
		return "M202_CMT_MIXED_MARK_DEADLINE";
	}
	return NULL;
}

static const char *cassette_8251_reset_fixture(const BYTE *t88, UINT size) {
	static const BYTE control[] = {0x0e, 0x40, 0x4e, 0x14};
	static const BYTE expected[] = {0xd3, 0x42};
	const char *problem = NULL;

	cassette_out(0x030, 0x00);
	if (cmt_open_memory(t88, size) != SUCCESS) {
		return "M202A_CMT_8251_FIXTURE";
	}
	rs232c_reset();
	cassette_out(0x030, 0x08); /* motor on, cassette 600 baud */
	/* First from hardware reset, then from the command state without a reset. */
	for (UINT i = 0; i < NELEMENTS(expected); i++) {
		for (UINT j = 0; j < NELEMENTS(control); j++) {
			cassette_out(0x021, control[j]);
		}
		for (UINT j = 0; j < 64 && !(cassette_in(0x021) & 0x02); j++) {
			cassette_next_event();
		}
		if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != expected[i]) {
			problem = i ? "M202A_CMT_8251_REINIT" : "M202A_CMT_8251_RESET_MODE";
			break;
		}
	}
	/* A bare mode and command right after reset: neither discarded nor a command. */
	if (problem == NULL) {
		cassette_out(0x030, 0x00);
		if (cmt_open_memory(t88, size) != SUCCESS) {
			return "M202A_CMT_8251_FIXTURE";
		}
		rs232c_reset();
		cassette_out(0x030, 0x08);
		cassette_out(0x021, 0x4e);
		cassette_out(0x021, 0x14);
		for (UINT j = 0; j < 64 && !(cassette_in(0x021) & 0x02); j++) {
			cassette_next_event();
		}
		if (!(cassette_in(0x021) & 0x02) || cassette_in(0x020) != expected[0]) {
			problem = "M202A_CMT_8251_RESET_MODE";
		}
	}
	cassette_out(0x030, 0x00);
	return problem;
}

/* M103j: cassette tape through the 88-mode uPD8251: a T88 image's data
 * blocks, carrier and RXRDY, the byte read through port 20h, transmit to the
 * recording, and RS-232C selection leaving the tape alone. */
static int test_cassette_tape(void) {
	static const BYTE t88[] = {'P', 'C', '-', '8', '8', '0', '1', ' ', 'T', 'a', 'p', 'e', ' ', 'I',
	                           'm', 'a', 'g', 'e', '(', 'T', '8', '8', ')', 0,
	                           /* version tag */
	                           0x01, 0x00, 0x02, 0x00, 0x00, 0x01,
	                           /* blank tag */
	                           0x00, 0x01, 0x08, 0x00, 0, 0, 0, 0, 0x10, 0, 0, 0,
	                           /* data tag: begin, length, 2 bytes, type, then data */
	                           0x01, 0x01, 0x0e, 0x00, 0, 0, 0, 0, 0x20, 0, 0, 0, 0x02, 0x00, 0xcc,
	                           0x01, 0xd3, 0x42,
	                           /* end */
	                           0x00, 0x00, 0x00, 0x00};
	/* M106: space 0.5 s, mark 0.25 s, data 11h, mark 1 s, space 0.2 s,
	 * data 22h (T88 times are in 1/4800 s). */
	static const BYTE t88gaps[] = {
	    'P',  'C',  '-',  '8',  '8',  '0',  '1',  ' ',  'T',  'a',  'p',  'e',  ' ',  'I',
	    'm',  'a',  'g',  'e',  '(',  'T',  '8',  '8',  ')',  0,    0x02, 0x01, 0x08, 0x00,
	    0,    0,    0,    0,    0x60, 0x09, 0,    0,    0x03, 0x01, 0x08, 0x00, 0,    0,
	    0,    0,    0xb0, 0x04, 0,    0,    0x01, 0x01, 0x0d, 0x00, 0,    0,    0,    0,
	    0x10, 0,    0,    0,    0x01, 0x00, 0xcc, 0x01, 0x11, 0x03, 0x01, 0x08, 0x00, 0,
	    0,    0,    0,    0xc0, 0x12, 0,    0,    0x02, 0x01, 0x08, 0x00, 0,    0,    0,
	    0,    0xc0, 0x03, 0,    0,    0x01, 0x01, 0x0d, 0x00, 0,    0,    0,    0,    0x10,
	    0,    0,    0,    0x01, 0x00, 0xcc, 0x01, 0x22, 0x00, 0x00, 0x00, 0x00};
	static const BYTE raw[] = {0xd3, 0x42};
	const UINT8 saved_mode = memoryva_88_mode;
	const UINT8 saved_fast = np2cfg.cmt_fast;
	const char *problem = NULL;
	int i;

	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memoryva_88_mode = 1;
	np2cfg.cmt_fast = 1;
	cmt_reset();
	nevent_allreset();
	nevent_get1stevent();
	if ((cmt_open_memory(t88, sizeof(t88)) != SUCCESS) || (cmt_length() != 2)) {
		problem = "T88 data blocks";
	}
	iocore_out8(0x030, 0x08); /* motor on, cassette 600 baud */
	cassette_next_event(); /* fast synthetic mark precedes the recorded blank */
	if ((problem == NULL) && (iocore_inp8(0x040) & 0x04)) {
		problem = "carrier during a T88 blank block";
	}
	cassette_next_event(); /* the end of the short blank block before the data */
	if ((problem == NULL) && !cmt_selected()) {
		problem = "cassette channel selection";
	}
	iocore_out8(0x021, 0x00);
	iocore_out8(0x021, 0x00);
	iocore_out8(0x021, 0x00);
	iocore_out8(0x021, 0x40); /* 8251 reset */
	iocore_out8(0x021, 0x4e); /* mode */
	iocore_out8(0x021, 0x14); /* command: RXE */
	for (i = 0; (i < 64) && !(iocore_inp8(0x021) & 0x02); i++) {
		cassette_next_event();
	}
	if ((problem == NULL) && (!(iocore_inp8(0x021) & 0x02) || (iocore_inp8(0x020) != 0xd3))) {
		problem = "first tape byte through port 20h";
	}
	for (i = 0; (i < 64) && !(iocore_inp8(0x021) & 0x02); i++) {
		cassette_next_event();
	}
	if ((problem == NULL) && (iocore_inp8(0x020) != 0x42)) {
		problem = "second tape byte";
	}
	if ((problem == NULL) && (iocore_inp8(0x040) & 0x04)) {
		problem = "carrier after the end of the tape";
	}
	cmt_rewind(); /* start recording with the motor on during a playback blank */
	cmt_save_begin("");
	if ((problem == NULL) && (cmt_save_begin("vaeg-selftest-unused.cmt") != SUCCESS)) {
		problem = "recording start";
	}
	iocore_out8(0x020, 0x5a);
	if ((problem == NULL) && ((cmt_saved_bytes() != 1) || (cmt_saved_data()[0] != 0x5a))) {
		problem = "transmitted byte recorded";
	}
	cassette_advance((SINT32)(pccore.realclock / 8));
	if ((problem == NULL) && cmt_position() != 0) {
		problem = "playback advanced while recording";
	}
	iocore_out8(0x030, 0x28); /* RS-232C selected */
	iocore_out8(0x020, 0x11);
	if ((problem == NULL) && (cmt_saved_bytes() != 1)) {
		problem = "RS-232C output reached the tape";
	}
	cmt_rewind();
	if ((problem == NULL) && ((cmt_position() != 0) || cmt_selected())) {
		problem = "rewind";
	}
	/* Tape sound: audible while the motor runs, silence with it off or at
	 * volume 0. */
	if (problem == NULL) {
		static SINT32 pcm[2 * 64];
		const UINT saved_rate = soundcfg.rate;
		BOOL heard;

		soundcfg.rate = 22050;
		cmt_setvol(64);
		iocore_out8(0x030, 0x00);
		cmt_getpcm(NULL, pcm, 1); /* motor off drops queued bytes */
		iocore_out8(0x030, 0x08);
		ZeroMemory(pcm, sizeof(pcm));
		cmt_getpcm(NULL, pcm, 64);
		heard = (pcm[0] != 0) || (pcm[20] != 0);
		iocore_out8(0x030, 0x00);
		ZeroMemory(pcm, sizeof(pcm));
		cmt_getpcm(NULL, pcm, 64);
		if (!heard || (pcm[0] != 0)) {
			problem = "tape sound follows the motor";
		}
		iocore_out8(0x030, 0x08);
		cmt_setvol(0);
		ZeroMemory(pcm, sizeof(pcm));
		cmt_getpcm(NULL, pcm, 64);
		if ((problem == NULL) && (pcm[0] != 0)) {
			problem = "tape volume 0";
		}
		/* The tape sound switch: off is silent at a nonzero volume, on
		 * restores the sound. */
		np2cfg.CMTSND = 0;
		cmt_setvol(64);
		ZeroMemory(pcm, sizeof(pcm));
		cmt_getpcm(NULL, pcm, 64);
		if ((problem == NULL) && ((pcm[0] != 0) || (pcm[20] != 0))) {
			problem = "tape sound switch off";
		}
		np2cfg.CMTSND = 1;
		cmt_setvol(64);
		ZeroMemory(pcm, sizeof(pcm));
		cmt_getpcm(NULL, pcm, 64);
		if ((problem == NULL) && (pcm[0] == 0) && (pcm[20] == 0)) {
			problem = "tape sound switch on";
		}
		iocore_out8(0x030, 0x00);
		cmt_setvol(np2cfg.cmt_vol);
		soundcfg.rate = saved_rate;
	}
	/* M106 leader of a raw image without fast load: 1200 Hz for 1.5 s with
	 * no carrier, then 2400 Hz for 0.5 s with it, and no byte until both
	 * end. Fast load skips the space and shortens the mark. */
	cmt_save_discard();
	if ((problem == NULL) && (cmt_open_memory(raw, sizeof(raw)) != SUCCESS)) {
		problem = "raw tape image";
	}
	if (problem == NULL) {
		static SINT32 pcm[2 * 2205];
		const UINT saved_rate = soundcfg.rate;
		const SINT32 second = (SINT32)pccore.realclock;
		UINT edges[2];
		BOOL carrier[2];
		UINT k;

		soundcfg.rate = 22050;
		cmt_setvol(64);
		np2cfg.cmt_fast = 0;
		cmt_rewind();
		iocore_out8(0x030, 0x00);
		iocore_out8(0x021, 0x14); /* RXE */
		iocore_out8(0x030, 0x08);
		for (i = 0; i < 2; i++) {
			carrier[i] = cmt_carrier();
			/* zero crossings over 0.1 s: 1200 Hz gives 240, 2400 Hz 480 */
			ZeroMemory(pcm, sizeof(pcm));
			cmt_getpcm(NULL, pcm, 2205);
			edges[i] = 0;
			for (k = 1; k < 2205; k++) {
				if ((pcm[k * 2] > 0) != (pcm[(k - 1) * 2] > 0)) {
					edges[i]++;
				}
			}
			if (cmt_status(0x04) & 0x02) {
				problem = "tape leader did not hold the data back";
			}
			cassette_advance((i == 0 ? second * 3 : second) / 2 - 1);
			if (carrier[i] != cmt_carrier() || (cmt_status(0x04) & 0x02)) {
				problem = "tape leader was not 1.5 s then 0.5 s";
			}
			cassette_advance(1);
		}
		if ((problem == NULL) &&
		    ((edges[0] < 230) || (edges[0] > 250) || (edges[1] < 470) || (edges[1] > 490))) {
			problem = "tape leader was not low then high";
		}
		if ((problem == NULL) && (carrier[0] || !carrier[1])) {
			problem = "carrier during the tape leader";
		}
		if ((problem == NULL) && (iocore_inp8(0x021) & 0x02)) {
			problem = "tape leader end delivered a byte";
		}
		cassette_next_event();
		if ((problem == NULL) && (!(iocore_inp8(0x021) & 0x02) || (iocore_inp8(0x020) != 0xd3))) {
			problem = "first byte after the tape leader";
		}
		np2cfg.cmt_fast = 1;
		cassette_out(0x030, 0x00);
		cmt_rewind();
		cassette_out(0x030, 0x08);
		if ((problem == NULL) &&
		    (!(cassette_in(0x040) & 0x04) || nevent_getremain(NEVENT_CMT) != second / 32)) {
			problem = "fast load did not start with a shortened mark";
		}
		cassette_next_event();
		if ((problem == NULL) && (cassette_in(0x021) & 0x02)) {
			problem = "fast load delivered a byte during the mark";
		}
		cassette_next_event();
		if ((problem == NULL) && (!(iocore_inp8(0x021) & 0x02) || (iocore_inp8(0x020) != 0xd3))) {
			problem = "first fast-load byte after the mark";
		}
		iocore_out8(0x030, 0x00);
		cmt_setvol(np2cfg.cmt_vol);
		soundcfg.rate = saved_rate;
	}
	/* M106 T88 blocks without data come before the data that follows them:
	 * a space block delivers 00h at the baud rate (600 baud: 30 bytes in
	 * 0.5 s, 12 in 0.2 s) with no carrier; a mark block delivers nothing
	 * with the carrier up. Fast load shortens both like the bytes. */
	if ((problem == NULL) &&
	    ((cmt_open_memory(t88gaps, sizeof(t88gaps)) != SUCCESS) || (cmt_length() != 2))) {
		problem = "T88 with timed blocks";
	}
	for (i = 0; (i < 2) && (problem == NULL); i++) {
		UINT zeros[2] = {0, 0};
		UINT data = 0;
		BOOL carrier_in_space = FALSE;
		BOOL mark_seen = FALSE;
		int k;

		np2cfg.cmt_fast = (UINT8)i;
		cmt_rewind();
		iocore_out8(0x030, 0x00);
		iocore_out8(0x030, 0x08);
		iocore_out8(0x021, 0x14); /* RXE */
		for (k = 0; (k < 400) && (data < 2); k++) {
			const BOOL carrier = (iocore_inp8(0x040) & 0x04) ? TRUE : FALSE;

			cassette_next_event();
			if (iocore_inp8(0x021) & 0x02) {
				const REG8 dat = iocore_inp8(0x020);

				if (dat == 0x00) {
					zeros[data]++;
					carrier_in_space = carrier_in_space || carrier;
				} else if (dat == (data ? 0x22 : 0x11)) {
					data++;
				} else {
					problem = "T88 byte out of order";
					break;
				}
			} else if (carrier) {
				mark_seen = TRUE;
			}
		}
		if ((problem == NULL) && (data != 2)) {
			problem = "T88 data after its timed blocks";
		} else if ((problem == NULL) &&
		           ((zeros[0] < 29) || (zeros[0] > 31) || (zeros[1] < 11) || (zeros[1] > 13))) {
			problem = "T88 space blocks as 00h bytes";
		} else if ((problem == NULL) && (carrier_in_space || !mark_seen)) {
			problem = "T88 carrier during a block";
		}
		iocore_out8(0x030, 0x00);
	}
	if (problem == NULL) {
		problem = cassette_8251_reset_fixture(t88, sizeof(t88));
	}
	for (i = 1; i <= 16 && problem == NULL; i *= 16) {
		problem = cassette_monitor_fixture(FALSE, FALSE, CMT_TEST_CARRIER_RESTART, (UINT)i);
		if (problem == NULL) {
			problem = cassette_monitor_fixture(TRUE, FALSE, CMT_TEST_RUNNING, (UINT)i);
		}
		if (problem == NULL) {
			problem = cassette_monitor_fixture(FALSE, FALSE, CMT_TEST_RUNNING, (UINT)i);
		}
		if (problem == NULL) {
			const char *negative = cassette_monitor_fixture(FALSE, TRUE, CMT_TEST_RUNNING, (UINT)i);

			if (negative == NULL || strcmp(negative, "M202_CMT_NEXT_RECORD") != 0) {
				fprintf(stderr, "M202 cassette negative returned: %s\n",
				        negative != NULL ? negative : "PASS");
				problem = "M202_CMT_NEGATIVE_CONTRACT";
			}
		}
		if (problem == NULL) {
			problem = cassette_monitor_fixture(FALSE, FALSE, CMT_TEST_SHORT_RESTART, (UINT)i);
		}
		if (problem == NULL) {
			problem = cassette_monitor_fixture(FALSE, FALSE, CMT_TEST_PAUSE, (UINT)i);
		}
		if (problem == NULL) {
			problem = cassette_edge_fixture((UINT)i);
		}
		for (UINT format = 0; problem == NULL && format < 3; format++) {
			problem = cassette_fallback_restart((UINT)i, format != 0, format == 2);
		}
		if (problem == NULL) {
			problem = cassette_mixed_timing((UINT)i, TRUE);
		}
		if (problem == NULL) {
			problem = cassette_mixed_timing((UINT)i, FALSE);
		}
	}
	cmt_eject();
	iocore_out8(0x030, 0x00);
	memoryva_88_mode = saved_mode;
	np2cfg.cmt_fast = saved_fast;
	cmt_reset();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("cassette tape", problem));
	}
	fprintf(stderr, "selftest: cassette tape ok\n");
	return (SUCCESS);
}

/* M103i: the monitor setting is DIP switch SW1: sync frequency and port 40h
 * bit 1 (1 = 15 kHz) follow it from reset. */
static int test_monitor_switch(void) {
	const UINT8 saved = np2cfg.monitor_15khz;
	const char *problem = NULL;

	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	np2cfg.monitor_15khz = 1;
	videova_reset();
	if ((videova_hsyncmode() != VIDEOVA_15_98KHZ) || !(iocore_inp8(0x040) & 0x02)) {
		problem = "15 kHz monitor setting";
	}
	np2cfg.monitor_15khz = 0;
	videova_reset();
	if ((problem == NULL) &&
	    ((videova_hsyncmode() != VIDEOVA_24_8KHZ) || (iocore_inp8(0x040) & 0x02))) {
		problem = "24 kHz monitor setting";
	}
	np2cfg.monitor_15khz = saved;
	videova_reset();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("monitor switch", problem));
	}
	fprintf(stderr, "selftest: monitor switch ok\n");
	return (SUCCESS);
}

/* M103i: the 88-mode buzzer (40h bit 5) and port sound (40h bit 7, FBEN). */
static int test_port040_sound(void) {
	const char *problem = NULL;
	const UINT8 saved040 = sysportva.port040;
	const UINT8 saved190 = sysportva.port190;
	const UINT8 savedc = sysportva.c;

	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	/* M203: with no printer PBSY reads 1 (PC-8801MA, PC-88VA and PC-88VA2
	 * hardware: IN 40h bit 0 set). */
	if ((iocore_inp8(0x040) & 0x05) != 0x01) {
		problem = "40h default: PBSY set without a printer, cassette carrier clear";
	} else if (sysportva.port040 != 0) {
		problem = "40h default output latch must reset to zero";
	}
	iocore_out8(0x1cf, 0x07); /* XBEEP off */
	iocore_out8(0x190, 0x18); /* FBEN on */
	iocore_out8(0x040, 0x20);
	if ((problem == NULL) && !beep.buz) {
		problem = "40h bit 5 BEEP";
	}
	iocore_out8(0x040, 0x00);
	if ((problem == NULL) && beep.buz) {
		problem = "BEEP off";
	}
	iocore_out8(0x040, 0x80);
	if ((problem == NULL) && !fbeep.enable) {
		problem = "40h bit 7 FBEEP";
	}
	iocore_out8(0x190, 0x08); /* FBEN off masks the port sound */
	if ((problem == NULL) && fbeep.enable) {
		problem = "190h FBEN mask";
	}
	iocore_out8(0x190, saved190);
	iocore_out8(0x040, saved040);
	sysportva.c = savedc;
	beep_oneventset();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("port 40h sound", problem));
	}
	fprintf(stderr, "selftest: port 40h sound ok\n");
	return (SUCCESS);
}

/* M103i: the buzzer volume follows the master volume finely. */
static int test_beep_level(void) {
	const UINT saved = beepcfg.vol;
	const char *problem = NULL;

	beep_setlevel(16);
	if (beepcfg.vol == 0) {
		problem = "low master volume silences the buzzer";
	}
	beep_setlevel(128);
	if ((problem == NULL) && (beepcfg.vol != (3u << BEEPVOL_SHIFT))) {
		problem = "full level differs from the legacy maximum";
	}
	beep_setvol(2);
	if ((problem == NULL) && (beepcfg.vol != (2u << BEEPVOL_SHIFT))) {
		problem = "legacy BEEP_vol";
	}
	beep_setlevel(0);
	if ((problem == NULL) && (beepcfg.vol != 0)) {
		problem = "level 0";
	}
	beepcfg.vol = saved;
	if (problem != NULL) {
		return (fail("beep level", problem));
	}
	fprintf(stderr, "selftest: beep level ok\n");
	return (SUCCESS);
}

/* M132: public model identity, live mode and nominal clock formatting. */
static int test_machine_status(void) {
	const NP2CFG saved_cfg = np2cfg;
	const UINT saved_baseclock = pccore.baseclock;
	const UINT saved_model = pccore.model_va;
	const _SYSPORTVA saved_port = sysportva;
	const UINT8 saved_88 = memoryva_88_mode;
	const UINT8 saved_31 = memoryva_88_port31;
	const BOOL saved_n80 = memoryva_n80_exist;
	BOOL lamps[3];
	const char *problem = NULL;
	VAEG_MACHINE_STATUS status;
	char text[256], clock[32];
	UINT i;
	static const struct {
		const char *machine;
		const char *formal;
		const char *mode;
		BOOL n;
		BOOL high;
		BOOL sgp;
		BOOL v1;
	} cases[] = {
	    {"", "PC-88VA2/3", "V2 標準", FALSE, FALSE, TRUE, FALSE},
	    {"pc-8801mh", "PC-8801MH", "V2 (8MHz)", FALSE, TRUE, FALSE, FALSE},
	    {"PC-8801MA", "PC-8801MA", "V2 (8MHz)", FALSE, TRUE, FALSE, FALSE},
	    {"PC-8801mkIISR", "PC-8801mkIISR", "V2", FALSE, FALSE, FALSE, FALSE},
	    {"PC-8001", "PC-8001", "N", TRUE, FALSE, FALSE, FALSE},
	    {"PC-8001mkII", "PC-8001mkII", "N/N80", TRUE, FALSE, FALSE, FALSE},
	    {"PC-8001mkIISR", "PC-8001mkIISR", "N/N80/N80SR", TRUE, FALSE, FALSE, FALSE},
	    {"PC-8801MH", "PC-8801MH", "N", TRUE, TRUE, FALSE, FALSE},
	    /* M195: V1 carries S/H from the mkIISR on, not on the PC-8801/mkII. */
	    {"PC-8801", "PC-8801", "V1", FALSE, FALSE, FALSE, TRUE},
	    {"PC-8801mkII", "PC-8801mkII", "V1", FALSE, TRUE, FALSE, TRUE},
	    {"PC-8801mkIISR", "PC-8801mkIISR", "V1S", FALSE, FALSE, FALSE, TRUE},
	    {"PC-8801mkIIMR", "PC-8801mkIIMR", "V1H", FALSE, TRUE, FALSE, TRUE},
	    {"PC-8801FH", "PC-8801FH", "V1S (4MHz)", FALSE, FALSE, FALSE, TRUE},
	    {"", "PC-88VA2/3", "V1 ﾊｲｽﾋﾟｰﾄﾞ", FALSE, TRUE, TRUE, TRUE},
	};
	static const struct {
		UINT32 hz;
		const char *text;
	} clocks[] = {
	    {7987200, "8MHz"},    {3993600, "4MHz"},    {1996800, "2MHz"},
	    {122880, "0.123MHz"}, {999999, "1.000MHz"}, {0xffffffffU, "4295MHz"},
	};

	for (i = 0; i < 3; i++)
		lamps[i] = frontpanel_raw_mode_lit(i);
	pccore.baseclock = PCBASECLOCK40;
	pccore.model_va = PCMODEL_VA2;
	np2cfg.multiple = PCCORE_STANDARD_MULTIPLE;
	np2cfg.cpu_speed = 50;
	/* A stale boot route is deliberately opposite the actual ROM selector. */
	np2cfg.boot_mode = BOOTMODE_AUTO;
	memoryva_88_mode = 1;
	memoryva_n80_exist = TRUE;
	frontpanel_set_modeled(0, FALSE);
	frontpanel_set_modeled(1, TRUE);
	frontpanel_set_modeled(2, FALSE);
	for (i = 0; i < NELEMENTS(cases); i++) {
		milstr_ncpy(np2cfg.extra_machine, cases[i].machine, sizeof(np2cfg.extra_machine));
		memoryva_88_port31 = cases[i].n ? 4 : 0;
		frontpanel_set_modeled(0, cases[i].v1);
		frontpanel_set_modeled(1, !cases[i].v1);
		sysportva.a = (sysportva.a & ~0x20) | (cases[i].high ? 0x20 : 0);
		pccore_clockrestore();
		machine_status_get(&status);
		if (strcmp(status.machine, cases[i].formal) || strcmp(status.mode, cases[i].mode) ||
		    status.has_sgp != cases[i].sgp ||
		    (cases[i].n &&
		     (frontpanel_mode_lit(0) || frontpanel_mode_lit(1) || frontpanel_mode_lit(2)))) {
			problem = "model profile, N-family classification or shared lamp policy";
			goto done;
		}
		machine_status_line(text, sizeof(text), &status,
		                    VAEG_DISPINFO_CPU_CLOCK | VAEG_DISPINFO_SGP_CLOCK | VAEG_DISPINFO_FPS,
		                    600, 120);
		if ((strstr(text, "SGP") != NULL) != cases[i].sgp || strstr(text, "FRAME") != NULL ||
		    strstr(text, "60.0FPS") == NULL) {
			problem = "status field visibility";
			goto done;
		}
		if (i == 0 && (status.cpu_hz != 1996800 || status.base_hz != 3993600 ||
		               strcmp(text, "PC-88VA2/3 | V2 標準 | CPU 2MHz | SGP 8MHz | CRT 15kHz | 60.0FPS"))) {
			problem = "nominal clock or short English status";
			goto done;
		}
	}
	/* M195: About gets the model, its running mode and the stored mode in the
	 * model's labels. */
	{
		static const struct {
			const char *machine;
			BOOL v1;
			const char *about;
		} abouts[] = {
		    {"PC-8801mkIISR", FALSE, "emulating PC-8801mkIISR V2 mode/V2"},
		    {"PC-8801mkIISR", TRUE, "emulating PC-8801mkIISR V1S mode/V1S"},
		    {"PC-8801", TRUE, "emulating PC-8801 V1 mode/V1"},
		    {"PC-8801MA", TRUE, "emulating PC-8801MA V1S mode (4MHz)/V1S (4MHz)"},
		    {"", FALSE, "emulating PC-88VA2/3 V2 標準 mode/V2 標準"},
		};
		const BOOL saved_v1 = bkupmemva_get_88v1();
		char about[128];
		np2cfg.boot_mode = BOOTMODE_V1V2;
		np2cfg.v1v2_standard = 1;
		sysportva.a &= ~0x20;
		for (i = 0; (problem == NULL) && (i < NELEMENTS(abouts)); i++) {
			milstr_ncpy(np2cfg.extra_machine, abouts[i].machine, sizeof(np2cfg.extra_machine));
			memoryva_88_port31 = 0;
			frontpanel_set_modeled(0, abouts[i].v1);
			frontpanel_set_modeled(1, !abouts[i].v1);
			bkupmemva_set_88v1(abouts[i].v1);
			machine_status_publish_info();
			np2info(about, "%EMULATE%/%Z80MODE%", sizeof(about), NULL);
			if (strcmp(about, abouts[i].about)) {
				problem = "About model and mode labels";
			}
		}
		/* M198: the FH and later add their memory-wait setting after the
		 * clock; machines without the item add nothing (the cases above). */
		if (problem == NULL) {
			static const struct {
				UINT8 wait;
				const char *about;
			} waits[] = {
			    {1, "emulating PC-8801MA V1S mode (4MHz, memory wait on)/V1S (4MHz)"},
			    {0, "emulating PC-8801MA V1S mode (4MHz, memory wait off)/V1S (4MHz)"},
			};
			const UINT8 saved_wait = np2cfg.n88_memory_wait;
			milstr_ncpy(np2cfg.extra_machine, "PC-8801MA", sizeof(np2cfg.extra_machine));
			bkupmemva_set_88v1(TRUE);
			frontpanel_set_modeled(0, TRUE);
			frontpanel_set_modeled(1, FALSE);
			for (i = 0; (problem == NULL) && (i < NELEMENTS(waits)); i++) {
				np2cfg.n88_memory_wait = waits[i].wait;
				pccore_set_88_memory_wait(TRUE);
				machine_status_publish_info();
				np2info(about, "%EMULATE%/%Z80MODE%", sizeof(about), NULL);
				if (strcmp(about, waits[i].about)) {
					problem = "About memory-wait note";
				}
			}
			np2cfg.n88_memory_wait = saved_wait;
			pccore_set_88_memory_wait(FALSE);
		}
		bkupmemva_set_88v1(saved_v1);
		np2info_set_mode_labels(NULL, NULL, NULL);
		if (problem != NULL)
			goto done;
	}
	/* M195: the V1 cases above left V1 lit; the checks below expect V2. */
	frontpanel_set_modeled(0, FALSE);
	frontpanel_set_modeled(1, TRUE);
	{
		static const struct {
			int window, drawable, status, lamps, top, inset;
		} layouts[] = {{460, 460, 24, 14, 422, 38}, {460, 920, 24, 28, 422, 76},
		               {240, 480, 40, 14, 193, 94}, {460, 460, 24, 0, 436, 24},
		               {460, 460, 0, 14, 446, 14},  {460, 460, 0, 0, 460, 0},
		               {240, 240, 1000, 14, 0, 240}};
		int top, inset;
		UINT show, lamps_on;
		for (i = 0; i < NELEMENTS(layouts); i++) {
			if (!machine_status_layout(layouts[i].window, layouts[i].drawable, layouts[i].status,
			                           layouts[i].lamps, &top, &inset) ||
			    top != layouts[i].top || inset != layouts[i].inset) {
				problem = "footer DPI, narrow/tall-font or independent visibility geometry";
				goto done;
			}
		}
		if (machine_status_layout(0, 480, 24, 14, &top, &inset) ||
		    machine_status_layout(240, 0, 24, 14, &top, &inset)) {
			problem = "invalid footer geometry accepted";
			goto done;
		}
		for (show = 0; show < 2; show++) {
			for (lamps_on = 0; lamps_on < 2; lamps_on++) {
				VAEG_VIEWPORT_INPUT input = {0};
				VAEG_VIEWPORT viewport;
				const int height = 422 + (int)show * 24 + (int)lamps_on * 14;
				(void)machine_status_layout(height, height * 2, (int)show * 24, (int)lamps_on * 28,
				                            &top, &inset);
				input.guest_width = 640;
				input.guest_height = 400;
				input.drawable_width = 1280;
				input.drawable_height = height * 2;
				input.menu_inset = 44;
				input.bottom_inset = inset;
				input.scaling = VAEG_SCALING_FIT;
				if (vaeg_viewport_calculate(&input, &viewport) != SUCCESS || viewport.y != 44 ||
				    viewport.height != 800 || viewport.width != 1280) {
					problem = "footer toggles changed the HiDPI guest picture";
					goto done;
				}
			}
		}
	}
	{
		static const UINT mhz[] = {4, 8, 10, 12, 20};
		UINT domain, index;
		for (domain = 0; domain < 2; domain++) {
			for (index = 0; index < NELEMENTS(mhz); index++) {
				UINT multiple = 0, speed = 0;
				if (!machine_status_clock_settings(mhz[index], domain, &multiple, &speed) ||
				    (domain ? 2 : 4) * multiple * speed != mhz[index] * 100) {
					problem = "M142_CLOCK_PRESET_DOMAIN";
					goto done;
				}
			}
		}
		{
			UINT multiple, speed;
			if (machine_status_clock_settings(3, FALSE, &multiple, &speed) ||
			    machine_status_clock_settings(0, TRUE, &multiple, &speed) ||
			    machine_status_clock_settings(256, FALSE, &multiple, &speed) ||
			    machine_status_clock_settings(8, FALSE, NULL, &speed)) {
				problem = "M142_CLOCK_PRESET_INVALID";
				goto done;
			}
		}
	}
	for (i = 0; i < NELEMENTS(clocks); i++) {
		machine_status_clock(clock, sizeof(clock), clocks[i].hz);
		if (strcmp(clock, clocks[i].text)) {
			problem = "clock rounding or sub-MHz/overflow formatting";
			goto done;
		}
	}
	/* Merely choosing the internal N boot route is not runtime N evidence. */
	memoryva_88_port31 = 0;
	np2cfg.boot_mode = BOOTMODE_N;
	if (machine_status_mode() != VAEG_MODE_V2) {
		problem = "boot preference was mistaken for an active N ROM";
		goto done;
	}
	machine_status_line(text, sizeof(text), &status, VAEG_DISPINFO_FRAME, 600, 120);
	if (!strstr(text, "FRAME 120") || strstr(text, "FPS") || strstr(text, "CPU")) {
		problem = "FRAME and FPS settings are coupled";
		goto done;
	}
	{
		char tiny[8];
		memset(tiny, '!', sizeof(tiny));
		machine_status_line(tiny + 1, 6, &status, 0x7f, 600, 120);
		if (tiny[0] != '!' || tiny[7] != '!' || tiny[6] != '\0') {
			problem = "bounded status formatter";
			goto done;
		}
	}
done:
	np2cfg = saved_cfg;
	pccore.baseclock = saved_baseclock;
	pccore.model_va = saved_model;
	sysportva = saved_port;
	memoryva_88_mode = saved_88;
	memoryva_88_port31 = saved_31;
	memoryva_n80_exist = saved_n80;
	for (i = 0; i < 3; i++)
		frontpanel_set_modeled(i, lamps[i]);
	pccore_clockrestore();
	if (problem)
		return fail("machine status", problem);
	fprintf(stderr, "selftest: machine status profiles, nominal clocks and N lamps ok\n");
	return SUCCESS;
}

/* M106: the front panel lamp bar, its lamps and the room it takes. */
static int test_front_panel(void) {
	const BYTE saved_panel = np2oscfg.front_panel;
	const _FDDFILE saved_fdd = fddfile[0];
	char problem_text[96];
	const char *problem = NULL;
	VAEG_VIEWPORT_INPUT input;
	VAEG_VIEWPORT viewport;
	UINT32 now;

	np2oscfg.front_panel = FRONTPANEL_SIMPLE;
	if ((frontpanel_height(640) != 26) || (frontpanel_height(1280) != 52)) {
		problem = "lamp bar is not 26 rows (two lamp rows) per 640 dots";
	}
	np2oscfg.front_panel = FRONTPANEL_OFF;
	if ((problem == NULL) && (frontpanel_height(640) != 0)) {
		problem = "a turned-off panel took room";
	}
	np2oscfg.front_panel = FRONTPANEL_SIMPLE;
	/* the guest picture keeps its size above the bar */
	ZeroMemory(&input, sizeof(input));
	input.guest_width = 640;
	input.guest_height = 400;
	input.drawable_width = 640;
	input.drawable_height = 22 + 400 + frontpanel_height(640);
	input.menu_inset = 22;
	input.bottom_inset = frontpanel_height(640);
	input.scaling = VAEG_SCALING_FIT;
	if ((problem == NULL) && ((vaeg_viewport_calculate(&input, &viewport) != SUCCESS) ||
	                          (viewport.y != 22) || (viewport.height != 400))) {
		problem = "the panel changed the guest picture";
	}
	/* lamp state: drive 1 accessed (2HD), V2 on */
	ZeroMemory(&fddfile[0], sizeof(fddfile[0]));
	fddfile[0].type = DISKTYPE_D88;
	fddfile[0].inf.d88.fdtype_major = DISKTYPE_2DD;
	if ((problem == NULL) && frontpanel_drive_is_2hd(0)) {
		problem = "2DD media reported as 2HD";
	}
	fddfile[0].inf.d88.fdtype_major = DISKTYPE_2HD;
	if ((problem == NULL) && !frontpanel_drive_is_2hd(0)) {
		problem = "2HD media not reported as 2HD";
	}
	frontpanel_set_modeled(0, FALSE);
	frontpanel_set_modeled(1, TRUE);
	frontpanel_set_modeled(2, FALSE);
	frontpanel_fdd_access(0);
	now = SDL_GetTicks();
	if ((problem == NULL) && (!frontpanel_drive_lit(0, now) || frontpanel_drive_lit(1, now) ||
	                          frontpanel_drive_lit(0, now + 1000))) {
		problem = "access lamp timing";
	}
	/* M146: SASI1/SASI2 follow sxsi drives 0x00/0x01; SCSI (0x20) has none */
	frontpanel_hdd_access(0x00);
	frontpanel_hdd_access(0x20);
	now = SDL_GetTicks();
	if ((problem == NULL) && (!frontpanel_sasi_lit(0, now) || frontpanel_sasi_lit(0, now + 1000) ||
	                          frontpanel_sasi_lit(2, now))) {
		problem = "SASI lamp timing";
	}
	/* M174: the 2TD lamps light per slot and go out after the access time */
	frontpanel_td2_access(1);
	now = SDL_GetTicks();
	if ((problem == NULL) && (!frontpanel_td2_lit(1, now) || frontpanel_td2_lit(1, now + 1000) ||
	                          frontpanel_td2_lit(2, now))) {
		problem = "2TD lamp timing";
	}
	if ((problem == NULL) &&
	    (frontpanel_mode_lit(0) || !frontpanel_mode_lit(1) || frontpanel_mode_lit(2))) {
		problem = "mode lamp state";
	}
	/* M109: lock lamps follow the key matrix in V1/V2 (V2 lit here) and the
	 * BIOS shift-state byte 00AB0h in V3. */
	{
		const UINT8 saved_shift = mem[0xab0];
		const UINT8 saved_m08 = keybrd.keymap[0x08];
		const UINT8 saved_m0a = keybrd.keymap[0x0a];

		mem[0xab0] = 0x0c;
		keybrd.keymap[0x08] = 0xff;
		keybrd.keymap[0x0a] = 0x7f;
		if ((problem == NULL) && (frontpanel_lock_lit(FRONTPANEL_LOCK_KANA) ||
		                          !frontpanel_lock_lit(FRONTPANEL_LOCK_CAPS))) {
			problem = "V1/V2 lock lamps did not follow the key matrix";
		}
		frontpanel_set_modeled(1, FALSE);
		frontpanel_set_modeled(2, TRUE);
		mem[0xab0] = 0x08;
		if ((problem == NULL) && (!frontpanel_lock_lit(FRONTPANEL_LOCK_KANA) ||
		                          frontpanel_lock_lit(FRONTPANEL_LOCK_CAPS))) {
			problem = "V3 lock lamps did not follow the BIOS shift state";
		}
		frontpanel_set_modeled(2, FALSE);
		frontpanel_set_modeled(1, TRUE);
		mem[0xab0] = saved_shift;
		keybrd.keymap[0x08] = saved_m08;
		keybrd.keymap[0x0a] = saved_m0a;
	}
	/* Movie-clock formatting: floor whole seconds, never wrap minutes at 60. */
	{
		static const struct {
			UINT64 ticks;
			UINT64 clock;
			const char *expected;
		} times[] = {{0, 6000000, "00:00"},
		             {359999999, 6000000, "00:59"},
		             {360000000, 6000000, "01:00"},
		             {3599, 1, "59:59"},
		             {3600, 1, "60:00"},
		             {6000, 1, "100:00"},
		             {UINT64_MAX, 1, "307445734561825860:15"},
		             {UINT64_MAX, 0, "00:00"},
		             {0, 1, "00:00"}};
		char text[32];
		size_t i;

		for (i = 0; i < NELEMENTS(times) && problem == NULL; ++i) {
			frontpanel_recording_time(text, sizeof(text), times[i].ticks, times[i].clock);
			if (strcmp(text, times[i].expected) != 0) {
				problem = "recording movie-clock MM:SS formatting";
			}
		}
		frontpanel_recording_time(NULL, 0, 1, 1);
		frontpanel_recording_time(text, 1, UINT64_MAX, 1);
		if (problem == NULL && text[0] != '\0') {
			problem = "recording time truncation is not terminated";
		}
	}
	/* Actual software-rendered lamp/timer pixels, including portrait widths. */
	{
		static const int widths[] = {320, 400, 640, 1280};
		size_t i;

		for (i = 0; i < NELEMENTS(widths) && problem == NULL; ++i) {
			frontpanel_fdd_access(0);
			if (scrnmng_simple_panel_selftest(widths[i], NULL, problem_text,
			                                  sizeof(problem_text)) != SUCCESS) {
				problem = problem_text;
			}
			/* M146: SASI2 accessed: lit; SASI1 follows its own access */
			frontpanel_hdd_access(0x01);
			if ((problem == NULL) &&
			    (scrnmng_simple_panel_selftest(widths[i], NULL, problem_text,
			                                   sizeof(problem_text)) != SUCCESS)) {
				problem = problem_text;
			}
		}
	}
	frontpanel_set_modeled(1, FALSE);
	fddfile[0] = saved_fdd;
	np2oscfg.front_panel = saved_panel;
	if (problem != NULL) {
		return (fail("front panel", problem));
	}
	fprintf(stderr, "selftest: front panel ok\n");
	return (SUCCESS);
}

/* M105: 15 kHz odd rasters are a scanline gap, or the line again when filled. */
static int test_scanline_fill(void) {
	static const UINT8 sync15[14] = {0xc1, 0x57, 0x1c, 0x00, 0x9f, 0x00, 0x10,
	                                 0x0f, 0x25, 0x00, 0xc8, 0x00, 0x0f, 0x08};
	const UINT8 saved_fill = np2cfg.monitor_15khz_fill;
	FRAMEBUFFER f = &videova.framebuffer[0];
	const char *problem;
	UINT x;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	/* 15.98 kHz, single-plane 4-bit graphics in 200-line mode, all colour 1. */
	videova.crtmode = 0;
	memcpy(tsp.syncparam, sync15, sizeof(sync15));
	tsp.screenlines = 200;
	ZeroMemory(f, sizeof(*f));
	f->fbw = 320;
	f->fbl = 0xffff;
	f->dsh = 200;
	for (x = 0; x < 320; x++) {
		grphmem[x] = 0x11;
	}
	videova.palette[1] = 0x7fff;
	videova.colcomp = 0x0008 | VIDEOVA_GRAPHICSCREEN0; /* graphics 0 only */
	videova.xpar_g0 = 0;
	videova.mskmode = 0;
	videova.grmode = 0xb402; /* plus video output and sync enabled */
	videova.grres = 0x0001;
	np2cfg.monitor_15khz_fill = 0;
	pccore_redraw(); /* the first frame after reset composes nothing */
	pccore_redraw();
	if ((vabitmap[0] == 0) || (vabitmap[SURFACE_WIDTH] != 0)) {
		problem = "15 kHz odd raster was not a gap by default";
	}
	np2cfg.monitor_15khz_fill = 1;
	pccore_redraw();
	if ((problem == NULL) && ((vabitmap[0] == 0) || memcmp(vabitmap, vabitmap + SURFACE_WIDTH,
	                                                       SURFACE_WIDTH * sizeof(vabitmap[0])))) {
		problem = "filled 15 kHz odd raster did not repeat the line";
	}
	np2cfg.monitor_15khz_fill = saved_fill;
	ZeroMemory(grphmem, 320);
	ZeroMemory(f, sizeof(*f));
	videova.grmode = 0;
	videova.grres = 0;
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("scanline fill", problem));
	}
	fprintf(stderr, "selftest: scanline fill ok\n");
	return (SUCCESS);
}

/* M105: the PC-8801-style V1/V2 display at 24.8 kHz: 8x8 text with each row
 * on two rasters, and 200-line graphics with the odd rasters blank. */
static int test_8801_display(void) {
	const UINT8 saved_flag = np2cfg.v1v2_8801_display;
	const UINT8 saved_mode = memoryva_88_mode;
	FRAMEBUFFER f = &videova.framebuffer[0];
	BYTE saved16[16];
	BYTE saved8[8];
	const char *problem = NULL;
	BOOL scrn200;
	UINT r;
	UINT x;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	CopyMemory(saved16, fontmem + 0x40000 + 'A' * 16, sizeof(saved16));
	CopyMemory(saved8, fontmem + 0x41000 + 'A' * 8, sizeof(saved8));
	/* 'A': the 16-dot glyph has only row 1 set, the 8-dot glyph only row 1. */
	ZeroMemory(fontmem + 0x40000 + 'A' * 16, 16);
	ZeroMemory(fontmem + 0x41000 + 'A' * 8, 8);
	fontmem[0x40000 + 'A' * 16 + 1] = 0x80;
	fontmem[0x41000 + 'A' * 8 + 1] = 0x80;
	memoryva_88_mode = 1;
	videova.crtmode = 1; /* 24.8 kHz */
	/* One emulated row with 'A' in column 0 (white). */
	ZeroMemory(textmem, 0x8000);
	STOREINTELWORD(textmem + 0x08, 240);
	STOREINTELWORD(textmem + 0x0a, 0xf002);
	STOREINTELWORD(textmem + 0x10, 0x678c);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 656);
	STOREINTELWORD(textmem + 0x1a, 1008);
	textmem[0x63c8] = 'A';
	for (x = 0; x < 20; x++) {
		textmem[0x63c8 + 80 + x * 2] = 80;
	}
	tsp.dspon = TRUE;
	tsp.texttable = 0;
	tsp.lineheight = 16;
	tsp.emul = 1;
	tsp.emul_frame = 0;
	tsp.emul_chars = 80;
	tsp.emul_attrs = 20;
	tsp.emul_rows = 25;
	videova.txtmode = 0;
	videova.txtmode8 = 0x01;
	for (x = 0; (problem == NULL) && (x < 2); x++) {
		UINT lit = 0;

		np2cfg.v1v2_8801_display = (UINT8)x;
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		for (r = 0; r < 16; r++) {
			maketextva_raster();
			if (textraster[0] != 0) { /* column 0 (the two lead cells are hidden) */
				lit |= 1u << r;
			}
		}
		/* VA standard: 16-dot row 1 only; PC-8801 style: 8-dot row 1 on rasters 2-3. */
		if (lit != (x ? 0x000cu : 0x0002u)) {
			problem = x ? "8x8 text rows were not doubled" : "VA standard text changed";
		}
	}
	tsp.emul = 0;
	/* Graphics: 200-line, RSM = 01; odd rasters doubled, or blank (8801). */
	ZeroMemory(f, sizeof(*f));
	f->fbw = 320;
	f->fbl = 0xffff;
	f->dsh = 200;
	for (x = 0; x < 320; x++) {
		grphmem[x] = 0x11;
	}
	videova.palette[1] = 0x7fff;
	videova.colcomp = 0x0008 | VIDEOVA_GRAPHICSCREEN0;
	videova.xpar_g0 = 0;
	videova.mskmode = 0;
	videova.grmode = 0xb442;
	videova.grres = 0x0001;
	tsp.screenlines = 400; /* a 24.8 kHz 400-raster frame */
	for (x = 0; (problem == NULL) && (x < 2); x++) {
		np2cfg.v1v2_8801_display = (UINT8)x;
		ZeroMemory(vabitmap, SURFACE_WIDTH * 2 * sizeof(vabitmap[0]));
		pccore_redraw();
		pccore_redraw();
		if ((vabitmap[0] == 0) || ((vabitmap[SURFACE_WIDTH] == 0) != (x != 0))) {
			problem = x ? "200-line graphics kept the odd raster" : "VA standard doubling changed";
		}
	}
	/* Not at 15 kHz, and not in V3 mode. */
	np2cfg.v1v2_8801_display = 1;
	videova.crtmode = 0;
	if ((problem == NULL) && videova_8801_display()) {
		problem = "the PC-8801 style applied at 15 kHz";
	}
	videova.crtmode = 1;
	memoryva_88_mode = 0;
	if ((problem == NULL) && videova_8801_display()) {
		problem = "the PC-8801 style applied in V3 mode";
	}
	np2cfg.v1v2_8801_display = saved_flag;
	memoryva_88_mode = saved_mode;
	CopyMemory(fontmem + 0x40000 + 'A' * 16, saved16, sizeof(saved16));
	CopyMemory(fontmem + 0x41000 + 'A' * 8, saved8, sizeof(saved8));
	ZeroMemory(grphmem, 320);
	ZeroMemory(f, sizeof(*f));
	videova.grmode = 0;
	videova.grres = 0;
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("PC-8801 display", problem));
	}
	fprintf(stderr, "selftest: PC-8801 display ok\n");
	return (SUCCESS);
}

/* M129: the TSP SYNC global reverse (RV, byte 1 bit 3) on a blank text cell,
 * in the native renderer and the uPD3301 emulation, on every machine and in
 * every graphics mode (M139). Returns the colour of the first visible text
 * dot, or -1 when the frame was not set up. */
static int sync_reverse_dot(BOOL emul) {
	BOOL scrn200;

	ZeroMemory(textmem, 0x8000);
	STOREINTELWORD(textmem + 0x08, 240);
	STOREINTELWORD(textmem + 0x0a, 0xf002); /* mode 2, fg 15, bg 0 */
	STOREINTELWORD(textmem + 0x10, 0x678c);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 656);
	STOREINTELWORD(textmem + 0x1a, 1008);
	if (emul) {
		UINT i;

		for (i = 0; i < 20; i++) {
			textmem[0x63c8 + 80 + i * 2] = 80; /* no attribute changes */
		}
	}
	tsp.dspon = TRUE;
	tsp.texttable = 0;
	tsp.lineheight = 16;
	tsp.emul = emul ? 1 : 0;
	tsp.emul_frame = 0;
	tsp.emul_chars = 80;
	tsp.emul_attrs = 20;
	tsp.emul_rows = 25;
	videova.txtmode = 0;
	videova.txtmode8 = 0x01;
	tsp_dirty = TRUE;
	maketextva_begin(&scrn200);
	maketextva_raster();
	return textraster[32];
}

static int test_tsp_sync_reverse(void) {
	static const struct {
		BOOL pc8801;
		BOOL pc8001;
		UINT8 port31;
		BOOL reversed;
		const char *problem;
	} cases[] = {
	    {FALSE, FALSE, 0x00, TRUE, "the VA ignored RV with monochrome graphics"},
	    {FALSE, FALSE, 0x10, TRUE, "the VA ignored RV with colour graphics"},
	    {TRUE, FALSE, 0x00, TRUE, "a PC-8801 ignored RV with monochrome graphics"},
	    {TRUE, FALSE, 0x10, TRUE, "a PC-8801 ignored RV with colour graphics"},
	    {FALSE, TRUE, 0x05, TRUE, "a PC-8001 ignored RV"},
	};
	const UINT8 saved_mode = memoryva_88_mode;
	const UINT8 saved_port31 = memoryva_88_port31;
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	const char *problem = NULL;
	BYTE saved_ank8_blank[8];
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	/* The original PC-8001 at the 24 kHz CRT shows the 8x8 ANK glyph (the
	 * M144a screen mode table); keep its code 00h glyph blank, as in a real
	 * font ROM, whatever an earlier test or the romless fallback left. */
	CopyMemory(saved_ank8_blank, fontmem + 0x41000, sizeof(saved_ank8_blank));
	ZeroMemory(fontmem + 0x41000, sizeof(saved_ank8_blank));
	/* Native (V3) text: a blank cell is the background, or the foreground
	 * with RV. */
	memoryva_88_mode = 0;
	tsp.syncparam[1] = 0x57;
	if (sync_reverse_dot(FALSE) != 0) {
		problem = "native blank cell not the background";
	}
	tsp.syncparam[1] = 0x5f;
	if ((problem == NULL) && (sync_reverse_dot(FALSE) != 15)) {
		problem = "native text ignored RV";
	}
	/* uPD3301 emulation (V1/V2 mode). */
	memoryva_88_mode = 1;
	for (i = 0; (problem == NULL) && (i < NELEMENTS(cases)); i++) {
		memoryva_pc8801 = cases[i].pc8801;
		memoryva_pc8001 = cases[i].pc8001;
		memoryva_88_port31 = cases[i].port31;
		tsp.syncparam[1] = 0x57;
		if (sync_reverse_dot(TRUE) != 0) {
			problem = "emulated blank cell not the background without RV";
		} else {
			tsp.syncparam[1] = 0x5f;
			if (sync_reverse_dot(TRUE) != (cases[i].reversed ? 15 : 0)) {
				problem = cases[i].problem;
			}
		}
	}
	tsp.emul = 0;
	tsp.syncparam[1] = 0x57;
	memoryva_88_mode = saved_mode;
	memoryva_88_port31 = saved_port31;
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	ZeroMemory(textmem, 0x8000);
	CopyMemory(fontmem + 0x41000, saved_ank8_blank, sizeof(saved_ank8_blank));
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("TSP SYNC reverse", problem));
	}
	fprintf(stderr, "selftest: TSP SYNC reverse ok\n");
	return (SUCCESS);
}

/* M203, issue #95: on the VA and VA2 port 30h bit 1 selects another layout
 * of the text attributes in V1/V2 mode, here in the CRTC's colour attribute
 * mode (M199 covers the monochrome one). Code
 * 01h in column 4 (its glyph's top row cleared) under one attribute from
 * column 0; returns the first dot of the cell's top raster. */
static int mono_attribute_dot(BYTE port30, BYTE attr) {
	BOOL scrn200;
	UINT i;

	ZeroMemory(textmem, 0x8000);
	STOREINTELWORD(textmem + 0x08, 240);
	STOREINTELWORD(textmem + 0x0a, 0xf003);
	STOREINTELWORD(textmem + 0x10, 0x678c);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 656);
	STOREINTELWORD(textmem + 0x1a, 1008);
	textmem[0x63c8 + 4] = 0x01;
	for (i = 0; i < 20; i++) {
		textmem[0x63c8 + 80 + i * 2] = (BYTE)(i ? 80 : 0);
		textmem[0x63c8 + 81 + i * 2] = (BYTE)(i ? 0xe8 : attr);
	}
	tsp.dspon = TRUE;
	tsp.texttable = 0;
	tsp.lineheight = 16;
	tsp.emul = 1;
	tsp.emul_frame = 0;
	tsp.emul_chars = 80;
	tsp.emul_attrs = 20;
	tsp.emul_rows = 25;
	tsp.syncparam[1] = 0x57;
	videova.txtmode = 0;
	videova.txtmode8 = port30;
	tsp_dirty = TRUE;
	maketextva_begin(&scrn200);
	maketextva_raster();
	return textraster[32];
}

static int test_va_mono_attributes(void) {
	static const struct {
		BYTE port30;
		BYTE attr;
		BOOL lit;
		const char *problem;
	} cases[] = {
	    {0x01, 0xe8, FALSE, "M203_MONO_COLOUR_E8"},     /* colour: white text */
	    {0x03, 0xe8, TRUE, "M203_MONO_E8_GRAPHIC"},     /* LSX: semigraphics */
	    {0x03, 0x68, FALSE, "M203_MONO_BIT7_CLEAR"},    /* no semigraphics */
	    {0x01, 0xf8, TRUE, "M203_MONO_COLOUR_GRAPHIC"}, /* colour bit 4 */
	};
	/* ATTRPRB on the PC-88VA and PC-88VA2: E8h red, 98h blue, F8h magenta,
	 * 88h and C8h black (bit 6 gives no green). */
	static const struct {
		BYTE attr;
		int color;
		const char *problem;
	} colours[] = {
	    {0xe8, 8 + 2, "M203_MONO_E8_RED"},      {0x98, 8 + 1, "M203_MONO_98_BLUE"},
	    {0xf8, 8 + 3, "M203_MONO_F8_MAGENTA"},  {0x88, 8 + 0, "M203_MONO_88_BLACK"},
	    {0xc8, 8 + 0, "M203_MONO_C8_NO_GREEN"},
	};
	const UINT8 saved_mode = memoryva_88_mode;
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	const BYTE saved_port30 = videova.txtmode8;
	BYTE *glyph;
	BYTE *ank;
	BYTE saved_glyph;
	BYTE saved_ank;
	const char *problem = NULL;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	glyph = cgromva_font(0x01);
	ank = cgromva_ank8(0x01);
	saved_glyph = glyph[0];
	saved_ank = ank[0];
	glyph[0] = 0;
	ank[0] = 0;
	memoryva_88_mode = 1;
	memoryva_pc8801 = FALSE;
	memoryva_pc8001 = FALSE;
	for (i = 0; (problem == NULL) && (i < NELEMENTS(cases)); i++) {
		if ((mono_attribute_dot(cases[i].port30, cases[i].attr) != 0) != cases[i].lit) {
			problem = cases[i].problem;
		}
	}
	for (i = 0; (problem == NULL) && (i < NELEMENTS(colours)); i++) {
		const int dot = mono_attribute_dot(0x03, colours[i].attr);
		if (dot != colours[i].color) {
			fprintf(stderr, "selftest: %s dot=%d\n", colours[i].problem, dot);
			problem = colours[i].problem;
		}
	}
	/* The 3301 emulation carries the colour into the next frame: leave
	 * white (colour attribute E8h) for the tests that follow. */
	(void)mono_attribute_dot(0x01, 0xe8);
	glyph[0] = saved_glyph;
	ank[0] = saved_ank;
	tsp.emul = 0;
	videova.txtmode8 = saved_port30;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	ZeroMemory(textmem, 0x8000);
	pccore_term();
	soundmng_deinitialize();
	return problem ? fail("VA monochrome attributes", problem) : SUCCESS;
}

/* M134: text hidden by 148h bit 7 (OUT 53h bit 0) in V1/V2 mode. Row 0 of a
 * uPD3301 frame: reverse from column 0, normal from column 8, 'A' (top row
 * of its glyph set by the caller) in column 10. Renders one raster and
 * reports the text dot of reversed column 4, and the text dot and the cell
 * colour of column 10. */
static void text_hide_dots(BYTE *reversed_text, BYTE *glyph_text, BYTE *normal_colour) {
	BOOL scrn200;
	UINT i;

	ZeroMemory(textmem, 0x8000);
	STOREINTELWORD(textmem + 0x08, 240);
	STOREINTELWORD(textmem + 0x0a, 0xf002); /* mode 2, fg 15, bg 0 */
	STOREINTELWORD(textmem + 0x10, 0x678c);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 656);
	STOREINTELWORD(textmem + 0x1a, 1008);
	textmem[0x63c8 + 10] = 'A';
	textmem[0x63c8 + 80] = 0;
	textmem[0x63c8 + 81] = 0x04; /* reverse from column 0 */
	textmem[0x63c8 + 82] = 8;
	textmem[0x63c8 + 83] = 0x00; /* normal from column 8 */
	for (i = 2; i < 20; i++) {
		textmem[0x63c8 + 80 + i * 2] = 80;
	}
	tsp.dspon = TRUE;
	tsp.texttable = 0;
	tsp.lineheight = 16;
	tsp.emul = 1;
	tsp.emul_frame = 0;
	tsp.emul_chars = 80;
	tsp.emul_attrs = 20;
	tsp.emul_rows = 25;
	videova.txtmode8 = 0x01;
	tsp_dirty = TRUE;
	maketextva_begin(&scrn200);
	maketextva_raster();
	*reversed_text = textraster[4 * 8];
	*glyph_text = textraster[10 * 8];
	*normal_colour = textcolorraster[10 * 8];
}

static int test_tsp_text_hide(void) {
	static const struct {
		UINT8 mode88;
		BOOL pc8801;
		UINT8 port31;
		BYTE text;   /* reversed blank cell */
		BYTE colour; /* normal cell colour for monochrome graphics */
		const char *problem;
	} cases[] = {
	    {1, FALSE, 0x09, 15, 15,
	     "the VA did not keep backgrounds and colours with monochrome graphics"},
	    {1, FALSE, 0x19, 15, 15, "the VA lost backgrounds with colour graphics"},
	    {1, TRUE, 0x09, 0, 15, "a PC-8801 model kept backgrounds or lost colours"},
	    {1, TRUE, 0x19, 0, 0, "a PC-8801 model kept hidden text with colour graphics"},
	    {0, FALSE, 0x09, 0, 0, "V3 mode kept hidden text"},
	};
	const UINT8 saved_mode = memoryva_88_mode;
	const UINT8 saved_port31 = memoryva_88_port31;
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	const char *problem = NULL;
	BYTE saved_glyph[16];
	BYTE text;
	BYTE glyph;
	BYTE colour;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	CopyMemory(saved_glyph, fontmem + 0x40000 + 'A' * 16, sizeof(saved_glyph));
	ZeroMemory(fontmem + 0x40000 + 'A' * 16, 16);
	fontmem[0x40000 + 'A' * 16] = 0xff; /* top row lit */
	memoryva_pc8001 = FALSE;
	for (i = 0; (problem == NULL) && (i < NELEMENTS(cases)); i++) {
		memoryva_88_mode = cases[i].mode88;
		memoryva_pc8801 = cases[i].pc8801;
		memoryva_88_port31 = cases[i].port31;
		/* Graphics shown; 102h bit 0 mirrors port 31h bit 4 (colour). */
		videova.grmode = 0x8000;
		videova.grres = (cases[i].port31 & 0x10) ? 0x0001 : 0x0000;
		videova.txtmode = 0x00;
		text_hide_dots(&text, &glyph, &colour);
		if ((text != 15) || (glyph != 15) || (colour != 15)) {
			problem = "shown text: reversed cell, glyph or cell colour wrong";
			break;
		}
		videova.txtmode = 0x80;
		text_hide_dots(&text, &glyph, &colour);
		if (glyph != 0) {
			problem = "a hidden glyph was drawn";
		} else if ((text != cases[i].text) || (colour != cases[i].colour)) {
			problem = cases[i].problem;
		}
	}
	videova.txtmode = 0x00;
	videova.grmode = 0;
	videova.grres = 0;
	tsp.emul = 0;
	CopyMemory(fontmem + 0x40000 + 'A' * 16, saved_glyph, sizeof(saved_glyph));
	memoryva_88_mode = saved_mode;
	memoryva_88_port31 = saved_port31;
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	ZeroMemory(textmem, 0x8000);
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("TSP text hide", problem));
	}
	fprintf(stderr, "selftest: TSP text hide ok\n");
	return (SUCCESS);
}

/* M110: file_getappdir creates the named directory next to the executable
 * (where the build directory is writable) and ends it with a separator. */
static int test_app_directory(void) {
	char path[MAX_PATH];
	char *base;
	const char *problem = NULL;
	size_t length;

	base = SDL_GetBasePath();
	if (!file_getappdir(path, sizeof(path), "vaeg-selftest-appdir")) {
		problem = "executable directory not used";
	} else if ((base == NULL) || (strncmp(path, base, strlen(base)) != 0)) {
		problem = "directory not below the executable";
	} else {
		length = strlen(path);
		if ((length == 0) || ((path[length - 1] != '/') && (path[length - 1] != '\\'))) {
			problem = "no trailing separator";
		} else if (file_attr(path) < 0) {
			problem = "directory not created";
		}
	}
	if (base != NULL) {
		SDL_free(base);
	}
#if defined(_WIN32)
	_rmdir(path);
#else
	rmdir(path);
#endif
	if (problem != NULL) {
		return (fail("application directory", problem));
	}
	fprintf(stderr, "selftest: application directory ok\n");
	return (SUCCESS);
}

/* M111: the V1/V2 boot mode makes port 40h bit 3 (SW7) read 1, so the ROM
 * skips its V3 boot search, until compatible code first runs; 自動 leaves
 * it 0. */
static int test_boot_mode_sw7(void) {
	const UINT8 saved = np2cfg.boot_mode;
	BOOL automatic;
	BOOL v1v2_before;
	BOOL v1v2_after;

	np2cfg.boot_mode = BOOTMODE_AUTO;
	memctrlva_nmode_reset();
	automatic = memctrlva_nmode_boot_search();
	np2cfg.boot_mode = BOOTMODE_V1V2;
	memctrlva_nmode_reset();
	v1v2_before = memctrlva_nmode_boot_search();
	memctrlva_nmode_compat_entry();
	v1v2_after = memctrlva_nmode_boot_search();
	np2cfg.boot_mode = saved;
	memctrlva_nmode_reset();
	if (automatic || !v1v2_before || v1v2_after) {
		return (fail("boot mode", "SW7 for 自動 and V1/V2"));
	}
	fprintf(stderr, "selftest: boot mode ok\n");
	return (SUCCESS);
}

/* M110: カーソル割り当て > マウス (KEY_MODE 3) moves the guest mouse that
 * the VA's mouse interface reads, from the cursor keys. */
static int test_cursor_keys_as_mouse(void) {
	const UINT8 saved_mode = np2cfg.KEY_MODE;
	const UINT8 saved_device = mouseifvacfg.device;
	SINT16 x0;
	SINT16 x1;
	int i;

	np2cfg.KEY_MODE = 3;
	mouseifvacfg.device = MOUSEIFVA_MOUSE; /* M136: only with the mouse on the port */
	keystat_resetjoykey();
	mouseif_sync();
	mouseif_sync();
	x0 = mouseif.x;
	keystat_keydown(0x3c); /* cursor right */
	for (i = 0; i < 8; i++) {
		mouseif_sync();
	}
	keystat_keyup(0x3c);
	mouseif_sync();
	x1 = mouseif.x;
	np2cfg.KEY_MODE = saved_mode;
	mouseifvacfg.device = saved_device;
	keystat_resetjoykey();
	if (x1 <= x0) {
		return (fail("cursor keys as mouse", "cursor right did not move the mouse"));
	}
	fprintf(stderr, "selftest: cursor keys as mouse ok\n");
	return (SUCCESS);
}

/* M136: the controller port is empty by default and reads as released
 * lines; the cursor keys stay keys unless their device is on the port. */
static int test_controller_port_none(void) {
	const UINT8 saved_mode = np2cfg.KEY_MODE;
	const UINT8 saved_device = mouseifvacfg.device;
	const char *problem = NULL;
	UINT8 data4;
	UINT8 data2;

	mouseifvacfg.device = MOUSEIFVA_NONE;
	data4 = 0;
	data2 = 0;
	mouseifva_indata(&data4, &data2);
	if ((data4 != 0x0f) || (data2 != 0x03)) {
		problem = "an empty port did not read as released";
	}
	/* Cursor keys as joystick: with the joystick on the port a held cursor
	 * key reaches the joystick lines and not the keyboard. */
	if (problem == NULL) {
		np2cfg.KEY_MODE = 1;
		mouseifvacfg.device = MOUSEIFVA_JOYPAD;
		keystat_resetjoykey();
		keystat_keydown(0x3a); /* cursor up */
		if (keystat_getjoy() == 0xff) {
			problem = "cursor up did not reach the joystick";
		}
		keystat_keyup(0x3a);
		keystat_resetjoykey();
	}
	/* With nothing on the port the same key stays a key. */
	if (problem == NULL) {
		mouseifvacfg.device = MOUSEIFVA_NONE;
		keystat_resetjoykey();
		keystat_keydown(0x3a);
		if (keystat_getjoy() != 0xff) {
			problem = "cursor up drove an absent joystick";
		}
		keystat_keyup(0x3a);
		keystat_resetjoykey();
	}
	np2cfg.KEY_MODE = saved_mode;
	mouseifvacfg.device = saved_device;
	keystat_resetjoykey();
	if (problem != NULL) {
		return (fail("controller port", problem));
	}
	fprintf(stderr, "selftest: controller port ok\n");
	return (SUCCESS);
}

/* M103i: output levels for the analog and the digital RGB monitor; M109:
 * the digital monitor turns a component on above 1/31 of full scale. */
static int test_monitor_output_levels(void) {
	const char *problem = NULL;

	if ((scrndrawva_outputlevel(0, 5, FALSE) != 0x00) ||
	    (scrndrawva_outputlevel(31, 5, FALSE) != 0xff) ||
	    (scrndrawva_outputlevel(16, 5, FALSE) != 0x87) ||
	    (scrndrawva_outputlevel(63, 6, FALSE) != 0xff)) {
		problem = "analog output levels";
	} else if ((scrndrawva_outputlevel(0, 5, TRUE) != 0) ||
	           (scrndrawva_outputlevel(1, 5, TRUE) != 0) ||
	           (scrndrawva_outputlevel(2, 5, TRUE) != 0xff) ||
	           (scrndrawva_outputlevel(5, 5, TRUE) != 0xff) ||
	           (scrndrawva_outputlevel(2, 6, TRUE) != 0) ||
	           (scrndrawva_outputlevel(3, 6, TRUE) != 0xff) ||
	           (scrndrawva_outputlevel(7, 6, TRUE) != 0xff)) {
		problem = "digital RGB thresholds";
	}
	if (problem != NULL) {
		return (fail("monitor output levels", problem));
	}
	fprintf(stderr, "selftest: monitor output levels ok\n");
	return (SUCCESS);
}

/* M103h: N-BASIC ROM files: known dumps by SHA-1, the load order, the menu
 * choice, n80.rom as a catch-all, and size checking. */
static int test_n80_rom_files(void) {
	char dir[MAX_PATH];
	char saved_biospath[MAX_PATH];
	N80ROMENTRY entries[ROMVA_N80_NAMES];
	const UINT8 saved_nmode = np2cfg.v1v2_nmode_enable;
	const char *problem;
	UINT i;

	problem = NULL;
	np2cfg.v1v2_nmode_enable = 1; /* M137 */
	if (strcmp(n80rom_identify_sha1("063609dd518c124a4fc9ba35d1bae35771666a34"), "N-BASIC 1.2") ||
	    strcmp(n80rom_identify_sha1("06dae1db384aa29d81c5b6ed587877e7128fcb35"), "N-BASIC 1.8") ||
	    strcmp(n80rom_identify_sha1("0000000000000000000000000000000000000000"), "unknown dump")) {
		problem = "known N-BASIC SHA-1 identities";
	}
	SPRINTF(dir, "vaeg-selftest-%lu-n80", (unsigned long)getpid());
	file_dircreate(dir);
	file_cpyname(saved_biospath, np2cfg.biospath, sizeof(saved_biospath));
	file_cpyname(np2cfg.biospath, dir, sizeof(np2cfg.biospath));
	np2cfg.v1v2_n80rom[0] = '\0';
	if ((problem == NULL) && (!selftest_write_rom(dir, "n80.rom", 0x8000, 0x11) ||
	                          !selftest_write_rom(dir, "n80.1.2.rom", 0x8000, 0x22) ||
	                          !selftest_write_rom(dir, "n80.1.8.rom", 0x4000, 0x33))) {
		problem = "could not write test ROM files";
	}
	/* n80.1.8.rom has the wrong size: skipped; n80.1.2.rom comes first. */
	if (problem == NULL) {
		romva_initialize();
		if (!memoryva_n80_exist || strcmp(memoryva_n80_file, "n80.1.2.rom") ||
		    (memoryva_n80[0] != 0x22)) {
			problem = "N-BASIC ROM load order or size check";
		}
	}
	/* The menu choice wins; n80.rom is accepted whatever it holds. */
	if (problem == NULL) {
		milstr_ncpy(np2cfg.v1v2_n80rom, "n80.rom", sizeof(np2cfg.v1v2_n80rom));
		romva_initialize();
		if (!memoryva_n80_exist || strcmp(memoryva_n80_file, "n80.rom") ||
		    (memoryva_n80[0] != 0x11)) {
			problem = "menu choice of the N-BASIC ROM";
		}
	}
	/* M137: with N mode off in 詳細設定 no N-BASIC ROM is loaded, so RMODE
	 * cannot show it and an N boot is not available. */
	if (problem == NULL) {
		np2cfg.v1v2_nmode_enable = 0;
		romva_initialize();
		if (memoryva_n80_exist || (memoryva_n80_file[0] != '\0')) {
			problem = "N-BASIC ROM loaded with N mode off";
		}
		np2cfg.v1v2_nmode_enable = 1;
	}
	if (problem == NULL) {
		n80rom_scan(entries, ROMVA_N80_NAMES);
		if (entries[0].present || !entries[1].present || strcmp(entries[1].label, "unknown dump") ||
		    !entries[2].present) {
			problem = "N-BASIC ROM scan for the menu";
		}
	}
	/* Without any file N mode has no ROM. */
	if (problem == NULL) {
		for (i = 0; i < ROMVA_N80_NAMES; i++) {
			selftest_delete_rom(dir, romva_n80_names[i]);
		}
		romva_initialize();
		if (memoryva_n80_exist || (memoryva_n80_file[0] != '\0')) {
			problem = "N-BASIC ROM reported without a file";
		}
	}
	for (i = 0; i < ROMVA_N80_NAMES; i++) {
		selftest_delete_rom(dir, romva_n80_names[i]);
	}
#if defined(_WIN32)
	_rmdir(dir);
#else
	rmdir(dir);
#endif
	np2cfg.v1v2_n80rom[0] = '\0';
	np2cfg.v1v2_nmode_enable = saved_nmode;
	file_cpyname(np2cfg.biospath, saved_biospath, sizeof(np2cfg.biospath));
	romva_initialize();
	if (problem != NULL) {
		return (fail("N-BASIC ROM files", problem));
	}
	fprintf(stderr, "selftest: N-BASIC ROM files ok\n");
	return (SUCCESS);
}

/* Write `size` bytes from `data` as `dir`/`name`. */
static BOOL selftest_write_file(const char *dir, const char *name, const BYTE *data, UINT size) {
	char path[MAX_PATH];
	FILEH fh;
	BOOL ok;

	file_cpyname(path, dir, sizeof(path));
	file_setseparator(path, sizeof(path));
	file_catname(path, name, sizeof(path));
	fh = file_create(path);
	if (fh == FILEH_INVALID) {
		return FALSE;
	}
	ok = (file_write(fh, data, size) == size);
	file_close(fh);
	return ok;
}

/* A ROM image of `size` bytes, different for each `seed`, optionally with
 * a banner at offset 100h. */
static void selftest_fill_rom(BYTE *data, UINT size, BYTE seed, const char *banner) {
	UINT i;

	for (i = 0; i < size; i++) {
		data[i] = (BYTE)(seed + i * 7 + (i >> 8));
	}
	if (banner != NULL) {
		memcpy(data + 0x100, banner, strlen(banner) + 1);
	}
}

static const EXTRAROM_FILE *selftest_extra_file(const EXTRAROM_MACHINE *m, const char *file,
                                                UINT role) {
	UINT i;

	for (i = 0; i < m->count; i++) {
		if ((m->files[i].role == role) && (strcmp(m->files[i].file, file) == 0)) {
			return &m->files[i];
		}
	}
	return NULL;
}

/* M112: ROMs below extra/<machine>/: role and revision names, size and
 * blank checks, banners, MAME names, required roles, a combined PC88.ROM,
 * and the revision chosen in the menu. Synthetic data only. */
static int test_extra_roms(void) {
	static BYTE rom[0x1c000];
	static BYTE part[0x8000];
	static const char *const files88[] = {"n88.rom",        "n88_0.rom", "n80.rom",
	                                      "n80_vB.rom",     "font.rom",  "n88_vblank.rom",
	                                      "n88_vshort.rom", "other.rom"};
	static const char *const filessr[] = {"PC88.ROM"};
	char root[MAX_PATH];
	char base[MAX_PATH];
	char dir88[MAX_PATH];
	char dirsr[MAX_PATH];
	char saved_biospath[MAX_PATH];
	char saved_select[sizeof(np2cfg.extra_rom_select)];
	char banner[64];
	char mame[64];
	char bios[32];
	EXTRAROM_MACHINE *machines;
	const EXTRAROM_MACHINE *m88 = NULL;
	const EXTRAROM_MACHINE *msr = NULL;
	const EXTRAROM_FILE *f;
	const char *problem = NULL;
	BOOL bad;
	UINT count;
	UINT i;

	machines = (EXTRAROM_MACHINE *)malloc(sizeof(*machines) * EXTRAROM_MAX_MACHINES);
	if (machines == NULL) {
		return (fail("extra ROMs", "out of memory"));
	}
	/* Banners: two BASICs in one ROM are joined; a trailing '.' is dropped. */
	ZeroMemory(part, 0x400);
	memcpy(part + 0x10, "NEC PC-8001 BASIC Ver 1.3.", 26);
	memcpy(part + 0x200, "NEC N-80 BASIC Ver 1.0", 22);
	if ((extrarom_banner(part, 0x400, banner, sizeof(banner)) != 2) ||
	    strcmp(banner, "PC-8001 BASIC Ver 1.3 + N-80 BASIC Ver 1.0")) {
		problem = "version banners";
	}
	/* MAME names: this model's own entry is preferred; BAD_DUMP is kept. */
	if ((problem == NULL) &&
	    (!extrarom_mame_lookup("6d2d838de7fea20ddf6601660d0525d5b17bf8a3", "PC-8001", mame,
	                           sizeof(mame), bios, sizeof(bios), &bad) ||
	     strcmp(mame, "pc8001 n80v101.rom") || strcmp(bios, "N-BASIC v1.01") || !bad)) {
		problem = "MAME name of a PC-8001 N-BASIC ROM";
	}
	if ((problem == NULL) &&
	    (!extrarom_mame_lookup("82e11a177af6a5091dd67f50a2f4bafda84d6556", "PC-8801mkIISR", mame,
	                           sizeof(mame), bios, sizeof(bios), &bad) ||
	     strcmp(mame, "pc8801mk2sr kanji1.rom") || (bios[0] != '\0') || bad)) {
		problem = "MAME name preferring the model";
	}
	if ((problem == NULL) &&
	    extrarom_mame_lookup("0000000000000000000000000000000000000000", "PC-8801", mame,
	                         sizeof(mame), bios, sizeof(bios), &bad)) {
		problem = "MAME name of an unknown ROM";
	}

	SPRINTF(root, "vaeg-selftest-%lu-extra", (unsigned long)getpid());
	file_cpyname(base, root, sizeof(base));
	file_setseparator(base, sizeof(base));
	file_catname(base, "extra", sizeof(base));
	file_cpyname(dir88, base, sizeof(dir88));
	file_setseparator(dir88, sizeof(dir88));
	file_catname(dir88, "PC-8801", sizeof(dir88));
	file_cpyname(dirsr, base, sizeof(dirsr));
	file_setseparator(dirsr, sizeof(dirsr));
	file_catname(dirsr, "PC-8801mkIISR", sizeof(dirsr));
	file_dircreate(root);
	file_dircreate(base);
	file_dircreate(dir88);
	file_dircreate(dirsr);
	file_cpyname(saved_biospath, np2cfg.biospath, sizeof(saved_biospath));
	file_cpyname(np2cfg.biospath, root, sizeof(np2cfg.biospath));
	milstr_ncpy(saved_select, np2cfg.extra_rom_select, sizeof(saved_select));
	np2cfg.extra_rom_select[0] = '\0';

	/* PC-8801: no disk.rom (its FDD is external); two N-BASIC files with
	 * the same banner; a blank, a short and an unnamed file. */
	if (problem == NULL) {
		BOOL ok;
		selftest_fill_rom(part, 0x8000, 1, "NEC N-88 BASIC Version 1.0");
		ok = selftest_write_file(dir88, files88[0], part, 0x8000);
		selftest_fill_rom(part, 0x2000, 2, NULL);
		ok = ok && selftest_write_file(dir88, files88[1], part, 0x2000);
		selftest_fill_rom(part, 0x8000, 3, "NEC PC-8001 BASIC Ver 1.2");
		ok = ok && selftest_write_file(dir88, files88[2], part, 0x8000);
		selftest_fill_rom(part, 0x8000, 4, "NEC PC-8001 BASIC Ver 1.2");
		ok = ok && selftest_write_file(dir88, files88[3], part, 0x8000);
		selftest_fill_rom(part, 0x800, 5, NULL);
		ok = ok && selftest_write_file(dir88, files88[4], part, 0x800);
		FillMemory(part, 0x8000, 0xff);
		ok = ok && selftest_write_file(dir88, files88[5], part, 0x8000);
		selftest_fill_rom(part, 0x100, 6, NULL);
		ok = ok && selftest_write_file(dir88, files88[6], part, 0x100);
		ok = ok && selftest_write_file(dir88, files88[7], part, 0x100);
		/* mkIISR: one combined PC88.ROM with a 2 KiB DISK ROM, no kanji1. */
		selftest_fill_rom(rom, sizeof(rom), 9, "NEC N-88 BASIC Version 1.4");
		memcpy(rom + 0x10100, "<NEC N-88 BASIC Version 2.0", 28);
		FillMemory(rom + 0x14800, 0x1800, 0xff);
		ok = ok && selftest_write_file(dirsr, filessr[0], rom, sizeof(rom));
		if (!ok) {
			problem = "could not write test ROM files";
		}
	}
	count = 0;
	if (problem == NULL) {
		count = extrarom_scan(machines, EXTRAROM_MAX_MACHINES);
		for (i = 0; i < count; i++) {
			if (strcmp(machines[i].name, "PC-8801") == 0) {
				m88 = &machines[i];
			} else if (strcmp(machines[i].name, "PC-8801mkIISR") == 0) {
				msr = &machines[i];
			}
		}
		/* M216: the set beside the program is listed first. */
		if ((count != 0) && (strcmp(machines[0].name, EXTRAROM_PC88BEHAVIOR) == 0)) {
			if (machines[0].missing[0] != '\0') {
				problem = "roles of the bundled PC88Behavior set";
			}
			count--;
		}
		if ((count != 2) || (m88 == NULL) || (msr == NULL) || (m88 > msr)) {
			problem = "machine directories and their order";
		}
	}
	if ((problem == NULL) &&
	    (!m88->known || (m88->missing[0] != '\0') || (m88->count != 5) || (m88->ignored != 3))) {
		problem = "PC-8801 files, ignored files or required roles";
	}
	if (problem == NULL) {
		static const EXTRAROM_IGNORED reasons[] = {EXTRAROM_IGNORED_BLANK, EXTRAROM_IGNORED_SIZE,
		                                           EXTRAROM_IGNORED_NAME};
		for (i = 0; i < 3; i++) {
			if ((strcmp(m88->skipped[i].file, files88[5 + i]) != 0) ||
			    (m88->skipped[i].reason != reasons[i])) {
				problem = "reasons for ignored files";
			}
		}
	}
	if (problem == NULL) {
		f = selftest_extra_file(m88, "n88.rom", EXTRAROM_ROLE_N88);
		if ((f == NULL) || strcmp(f->banner, "N-88 BASIC Version 1.0") ||
		    strcmp(f->label, "N-88 BASIC Version 1.0") || (f->mame[0] != '\0')) {
			problem = "banner label of a ROM unknown to MAME";
		}
	}
	/* Equal banners, different contents: the SHA-1 prefix tells them apart. */
	if (problem == NULL) {
		const EXTRAROM_FILE *a = selftest_extra_file(m88, "n80.rom", EXTRAROM_ROLE_N80);
		const EXTRAROM_FILE *b = selftest_extra_file(m88, "n80_vB.rom", EXTRAROM_ROLE_N80);
		char expect[96];
		if ((a == NULL) || (b == NULL) || strcmp(b->revision, "B")) {
			problem = "revision file name";
		} else {
			SPRINTF(expect, "PC-8001 BASIC Ver 1.2 [%.8s]", b->sha1);
			if (strcmp(b->label, expect) || !strcmp(a->label, b->label)) {
				problem = "labels of revisions with equal banners";
			}
		}
	}
	/* The default is <role>.rom; a choice is remembered per machine and role. */
	if (problem == NULL) {
		f = extrarom_choice(m88, EXTRAROM_ROLE_N80);
		if ((f == NULL) || strcmp(f->file, "n80.rom")) {
			problem = "default revision";
		}
	}
	if (problem == NULL) {
		extrarom_select("PC-8801", EXTRAROM_ROLE_N88, "X");
		extrarom_select("PC-8801", EXTRAROM_ROLE_N80, "B");
		extrarom_select("PC-8801", EXTRAROM_ROLE_N88, "");
		f = extrarom_choice(m88, EXTRAROM_ROLE_N80);
		if (strcmp(np2cfg.extra_rom_select, "PC-8801/n80=B") || (f == NULL) ||
		    strcmp(f->file, "n80_vB.rom") ||
		    strcmp(extrarom_selected("PC-8801", EXTRAROM_ROLE_N80), "B")) {
			problem = "revision choice";
		}
		extrarom_select("PC-8801", EXTRAROM_ROLE_N80, "");
		if ((problem == NULL) && (np2cfg.extra_rom_select[0] != '\0')) {
			problem = "revision choice reset";
		}
	}
	/* PC88.ROM: parts at the M88 offsets, N-BASIC joined from two pieces,
	 * a 2 KiB DISK ROM, and kanji1.rom reported missing. */
	if (problem == NULL) {
		f = selftest_extra_file(msr, "PC88.ROM", EXTRAROM_ROLE_N88_2);
		if (!msr->known || strcmp(msr->missing, "kanji1") || (msr->count != 7) || (f == NULL) ||
		    (f->offset != 0x10000) || strcmp(f->banner, "N-88 BASIC Version 2.0")) {
			problem = "split of a combined PC88.ROM";
		}
	}
	if (problem == NULL) {
		f = selftest_extra_file(msr, "PC88.ROM", EXTRAROM_ROLE_DISK);
		if ((f == NULL) || (f->size != 0x800) || !extrarom_read(msr, f, part, 0x800) ||
		    memcmp(part, rom + 0x14000, 0x800)) {
			problem = "2 KiB DISK ROM in PC88.ROM";
		}
	}
	if (problem == NULL) {
		f = selftest_extra_file(msr, "PC88.ROM", EXTRAROM_ROLE_N80);
		if ((f == NULL) || (f->size != 0x8000) || !extrarom_read(msr, f, part, 0x8000) ||
		    memcmp(part, rom + 0x16000, 0x6000) || memcmp(part + 0x6000, rom + 0x8000, 0x2000)) {
			problem = "N-BASIC from PC88.ROM";
		}
	}
	/* A file changed after the scan is not read. */
	if (problem == NULL) {
		f = selftest_extra_file(m88, "n88_0.rom", EXTRAROM_ROLE_N88_0);
		selftest_fill_rom(part, 0x2000, 7, NULL);
		if ((f == NULL) || !selftest_write_file(dir88, "n88_0.rom", part, 0x2000) ||
		    extrarom_read(m88, f, part, 0x2000)) {
			problem = "ROM changed after the scan";
		}
	}

	for (i = 0; i < NELEMENTS(files88); i++) {
		selftest_delete_rom(dir88, files88[i]);
	}
	selftest_delete_rom(dirsr, filessr[0]);
#if defined(_WIN32)
	_rmdir(dir88);
	_rmdir(dirsr);
	_rmdir(base);
	_rmdir(root);
#else
	rmdir(dir88);
	rmdir(dirsr);
	rmdir(base);
	rmdir(root);
#endif
	file_cpyname(np2cfg.biospath, saved_biospath, sizeof(np2cfg.biospath));
	milstr_ncpy(np2cfg.extra_rom_select, saved_select, sizeof(np2cfg.extra_rom_select));
	free(machines);
	if (problem != NULL) {
		return (fail("extra ROMs", problem));
	}
	fprintf(stderr, "selftest: extra ROMs ok\n");
	return (SUCCESS);
}

/* Write `dir`/`name` filled by selftest_fill_rom; returns FALSE on error. */
static BOOL selftest_put_rom(const char *dir, const char *name, UINT size, BYTE seed) {
	static BYTE data[0x80000];

	selftest_fill_rom(data, size, seed, NULL);
	return selftest_write_file(dir, name, data, size);
}

/* M113: a PC-8801 model directory replaces the ROM images V1/V2 mode reads:
 * N88-BASIC and its banks (absent banks FFh), N-BASIC, a 2 KiB FDD ROM
 * repeated over 8 KiB or no FDD unit, the kanji ROMs in port order, the 8x8
 * characters from kanji1.rom, no dictionary, and 自動 started as V1/V2. A
 * missing role still starts; a directory without n88.rom leaves the VA ROMs.
 * Synthetic data only. */
static int test_extra_machine(void) {
	static const char *const sr_files[] = {"n88.rom",   "n88_0.rom", "n88_1.rom", "n88_2.rom",
	                                       "n88_3.rom", "n80.rom",   "disk.rom",  "kanji1.rom"};
	static const UINT sr_sizes[] = {0x8000, 0x2000, 0x2000, 0x2000, 0x2000, 0x8000, 0x800, 0x20000};
	static const char *const pc_files[] = {"n88.rom", "n88_0.rom", "n80.rom", "font.rom"};
	static const UINT pc_sizes[] = {0x8000, 0x2000, 0x8000, 0x800};
	static BYTE expect[0x20000];
	static EXTRAROM_MACHINE scanned;
	char root[MAX_PATH];
	char base[MAX_PATH];
	char dirsr[MAX_PATH];
	char dirpc[MAX_PATH];
	char saved_biospath[MAX_PATH];
	char saved_machine[sizeof(np2cfg.extra_machine)];
	const UINT8 saved_boot_mode = np2cfg.boot_mode;
	void (*const saved_hook)(void) = romva_machine_hook;
	EXTRAROM_PROFILE profile;
	const char *problem = NULL;
	BOOL ok = TRUE;
	UINT i;

	if (!extrarom_profile("PC-8801MA", &profile) || !profile.startable || !profile.v2 ||
	    !profile.high || strcmp(profile.base_model, str_VA2) ||
	    !extrarom_profile("PC-8801", &profile) || profile.v2 || profile.high ||
	    !extrarom_profile("PC-88VA", &profile) || strcmp(profile.base_model, str_VA1) ||
	    !extrarom_profile("PC-8001", &profile) || !profile.startable ||
	    (profile.n_role != EXTRAROM_ROLE_N80) || !extrarom_profile("PC-8001mkII", &profile) ||
	    (profile.n_role != EXTRAROM_ROLE_N80_2) || !extrarom_profile("PC-8801MA", &profile) ||
	    profile.n_role || profile.compatible_rom ||
	    !extrarom_profile(EXTRAROM_PC88BEHAVIOR, &profile) || !profile.startable || !profile.v2 ||
	    !profile.high || profile.n_role || !profile.compatible_rom ||
	    !extrarom_profile(EXTRAROM_PBIOS, &profile) || !profile.startable ||
	    !profile.compatible_rom || extrarom_profile("PC-9801", &profile)) {
		problem = "model profiles";
	}
	SPRINTF(root, "vaeg-selftest-%lu-machine", (unsigned long)getpid());
	file_cpyname(base, root, sizeof(base));
	file_setseparator(base, sizeof(base));
	file_catname(base, "extra", sizeof(base));
	file_cpyname(dirsr, base, sizeof(dirsr));
	file_setseparator(dirsr, sizeof(dirsr));
	file_catname(dirsr, "PC-8801mkIISR", sizeof(dirsr));
	file_cpyname(dirpc, base, sizeof(dirpc));
	file_setseparator(dirpc, sizeof(dirpc));
	file_catname(dirpc, "PC-8801", sizeof(dirpc));
	file_dircreate(root);
	file_dircreate(base);
	file_dircreate(dirsr);
	file_dircreate(dirpc);
	for (i = 0; i < NELEMENTS(sr_files); i++) {
		ok = ok && selftest_put_rom(dirsr, sr_files[i], sr_sizes[i], (BYTE)(0x10 + i));
	}
	for (i = 0; i < NELEMENTS(pc_files); i++) {
		ok = ok && selftest_put_rom(dirpc, pc_files[i], pc_sizes[i], (BYTE)(0x40 + i));
	}
	if ((problem == NULL) && !ok) {
		problem = "could not write test ROM files";
	}
	file_cpyname(saved_biospath, np2cfg.biospath, sizeof(saved_biospath));
	file_cpyname(np2cfg.biospath, root, sizeof(np2cfg.biospath));
	milstr_ncpy(saved_machine, np2cfg.extra_machine, sizeof(saved_machine));
	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	romva_machine_hook = extrarom_apply;

	/* mkIISR: every role but jisyo. */
	if (problem == NULL) {
		milstr_ncpy(np2cfg.extra_machine, "PC-8801mkIISR", sizeof(np2cfg.extra_machine));
		np2cfg.boot_mode = BOOTMODE_AUTO;
		romva_initialize();
		selftest_fill_rom(expect, 0x8000, 0x10, NULL);
		if (memcmp(rom1mem + 0x10000, expect, 0x8000) || (extrarom_last_error[0] != '\0')) {
			problem = "N88-BASIC from n88.rom";
		}
		selftest_fill_rom(expect, 0x2000, 0x13, NULL);
		if ((problem == NULL) && memcmp(rom1mem + 0x18000 + 2 * 0x2000, expect, 0x2000)) {
			problem = "extension bank 2";
		}
		selftest_fill_rom(expect, 0x8000, 0x15, NULL);
		if ((problem == NULL) && (!memoryva_n80_exist || memcmp(memoryva_n80, expect, 0x8000))) {
			problem = "N-BASIC from n80.rom";
		}
		selftest_fill_rom(expect, 0x800, 0x16, NULL);
		if ((problem == NULL) &&
		    (memcmp(subsystem.rom, expect, 0x800) ||
		     memcmp(subsystem.rom + 0x1800, expect, 0x800) || subsystemmxcfg.absent)) {
			problem = "2 KiB FDD ROM repeated over 8 KiB";
		}
		selftest_fill_rom(expect, 0x20000, 0x17, NULL);
		if (problem == NULL) {
			iocore_out8(0x0e8, 0x34);
			iocore_out8(0x0e9, 0x12);
			if ((cgrom88_kanji[0] == NULL) || (iocore_inp8(0x0e9) != expect[0x2468]) ||
			    (iocore_inp8(0x0e8) != expect[0x2469])) {
				problem = "kanji1.rom on ports E8h/E9h";
			}
		}
		if ((problem == NULL) && ((cgrom88_kanji[1] == NULL) || (cgrom88_kanji[1][0] != 0xff) ||
		                          memcmp(fontmem + 0x41000, expect + 0x1000, 0x800))) {
			problem = "missing kanji2 or 8x8 characters from kanji1.rom";
		}
		if ((problem == NULL) && ((dicmem[0] != 0xff) || (dicmem[0x7ffff] != 0xff))) {
			problem = "missing dictionary";
		}
		if ((problem == NULL) && (np2cfg.boot_mode != BOOTMODE_V1V2)) {
			problem = "自動 started as V1/V2";
		}
	}
	/* PC-8801: no disk.rom means no FDD unit; banks 1-3 read FFh. */
	if (problem == NULL) {
		milstr_ncpy(np2cfg.extra_machine, "PC-8801", sizeof(np2cfg.extra_machine));
		romva_initialize();
		selftest_fill_rom(expect, 0x800, 0x43, NULL);
		if (!subsystemmxcfg.absent || (iocore_inp8(0x0fc) != 0xff) ||
		    (rom1mem[0x18000 + 0x2000] != 0xff) || (rom1mem[0x1ffff] != 0xff) ||
		    memcmp(fontmem + 0x41000, expect, 0x800)) {
			problem = "PC-8801 without an FDD unit";
		}
	}
	/* A missing role does not prevent a start: without kanji1.rom the port
	 * reads FFh. Without n88.rom the VA ROMs stay and the reason is kept. */
	if (problem == NULL) {
		selftest_delete_rom(dirsr, "kanji1.rom");
		milstr_ncpy(np2cfg.extra_machine, "PC-8801mkIISR", sizeof(np2cfg.extra_machine));
		romva_initialize();
		iocore_out8(0x0e8, 0x34);
		iocore_out8(0x0e9, 0x12);
		if ((extrarom_last_error[0] != '\0') || (rom1mem[0x10000] != 0x10) ||
		    (cgrom88_kanji[0] == NULL) || (iocore_inp8(0x0e9) != 0xff)) {
			problem = "machine with a missing role";
		}
	}
	if (problem == NULL) {
		selftest_delete_rom(dirsr, "n88.rom");
		FillMemory(rom1mem + 0x10000, 0x8000, 0x5a);
		romva_initialize();
		if ((extrarom_last_error[0] == '\0') || (cgrom88_kanji[0] != NULL) ||
		    subsystemmxcfg.absent || (rom1mem[0x10000] == 0x10)) {
			problem = "machine without n88.rom";
		}
		/* The 起動 entries are disabled for it. */
		if ((problem == NULL) && (!extrarom_scan_machine(dirsr, "PC-8801mkIISR", &scanned) ||
		                          extrarom_startable(&scanned))) {
			problem = "start entries without n88.rom";
		}
	}
	for (i = 0; i < NELEMENTS(sr_files); i++) {
		selftest_delete_rom(dirsr, sr_files[i]);
	}
	for (i = 0; i < NELEMENTS(pc_files); i++) {
		selftest_delete_rom(dirpc, pc_files[i]);
	}
#if defined(_WIN32)
	_rmdir(dirsr);
	_rmdir(dirpc);
	_rmdir(base);
	_rmdir(root);
#else
	rmdir(dirsr);
	rmdir(dirpc);
	rmdir(base);
	rmdir(root);
#endif
	milstr_ncpy(np2cfg.extra_machine, saved_machine, sizeof(np2cfg.extra_machine));
	np2cfg.boot_mode = saved_boot_mode;
	file_cpyname(np2cfg.biospath, saved_biospath, sizeof(np2cfg.biospath));
	romva_machine_hook = saved_hook;
	romva_initialize();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("PC-8801 machine", problem));
	}
	fprintf(stderr, "selftest: PC-8801 machine ok\n");
	return (SUCCESS);
}

/* M114: a PC-8001 model runs in N mode: its 24 KiB N-BASIC with the
 * 6000h-7FFFh socket reading FFh, the 8x8 characters from font.rom, no FDD
 * unit without disk.rom, the monitor setting in charge of the CRT rate (no
 * 15 kHz forcing; 24 kHz is an emulation-only presentation), and port 31h
 * with its PC-8001mkII meaning (N-BASIC and 200 lines kept, bit 1 all-RAM
 * and bit 3 graphics passed on). Synthetic data only. */
/* M147: the PC-8801's 40/80-column display follows port 30h bit 0 with
 * the CRTC kept at 80 columns (N88-BASIC WIDTH 40 writes 22h, the boot 23h),
 * as on the PC-8001mkII/SR. */
static int test_pc8801_width40(void) {
	const BOOL saved_pc8801 = memoryva_pc8801;
	const BOOL saved_pc8001 = memoryva_pc8001;
	const UINT8 saved_mode = memoryva_88_mode;
	const char *problem = NULL;

	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	memoryva_88_mode = 1;
	n80_crtc_reset();
	if ((upd3301_columns(&n80_crtc) < 80) || !n80_crtc.width80) {
		problem = "reset is not the 80-column display";
	}
	n80_crtc_notify_port30(0x22);
	if ((problem == NULL) && (n80_crtc.width80 || upd3301_columns(&n80_crtc) < 80)) {
		problem = "port 30h 22h did not select 40 columns over the 80-column CRTC";
	}
	n80_crtc_notify_port30(0x23);
	if ((problem == NULL) && !n80_crtc.width80) {
		problem = "port 30h 23h did not return to 80 columns";
	}
	memoryva_pc8801 = saved_pc8801;
	memoryva_pc8001 = saved_pc8001;
	memoryva_88_mode = saved_mode;
	n80_crtc_reset();
	if (problem != NULL) {
		return (fail("PC-8801 WIDTH 40", problem));
	}
	fprintf(stderr, "selftest: PC-8801 WIDTH 40 ok\n");
	return (SUCCESS);
}

static int test_pc8001_machine(void) {
	static BYTE expect[0x6000];
	char root[MAX_PATH];
	char base[MAX_PATH];
	char dir[MAX_PATH];
	char saved_biospath[MAX_PATH];
	char saved_machine[sizeof(np2cfg.extra_machine)];
	const UINT8 saved_boot_mode = np2cfg.boot_mode;
	void (*const saved_hook)(void) = romva_machine_hook;
	const char *problem = NULL;

	SPRINTF(root, "vaeg-selftest-%lu-pc8001", (unsigned long)getpid());
	file_cpyname(base, root, sizeof(base));
	file_setseparator(base, sizeof(base));
	file_catname(base, "extra", sizeof(base));
	file_cpyname(dir, base, sizeof(dir));
	file_setseparator(dir, sizeof(dir));
	file_catname(dir, "PC-8001", sizeof(dir));
	file_dircreate(root);
	file_dircreate(base);
	file_dircreate(dir);
	if (!selftest_put_rom(dir, "n80.rom", 0x6000, 0x31) ||
	    !selftest_put_rom(dir, "font.rom", 0x800, 0x32)) {
		problem = "could not write test ROM files";
	}
	file_cpyname(saved_biospath, np2cfg.biospath, sizeof(saved_biospath));
	file_cpyname(np2cfg.biospath, root, sizeof(np2cfg.biospath));
	milstr_ncpy(saved_machine, np2cfg.extra_machine, sizeof(saved_machine));
	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	romva_machine_hook = extrarom_apply;
	if (problem == NULL) {
		milstr_ncpy(np2cfg.extra_machine, "PC-8001", sizeof(np2cfg.extra_machine));
		np2cfg.boot_mode = BOOTMODE_V1V2;
		/* A 24 kHz monitor setting must survive the machine hook. */
		videova.crtmode = 1;
		romva_initialize();
		if (videova.crtmode != 1) {
			problem = "the monitor setting keeps the 24 kHz CRT";
		}
		videova.crtmode = 0;
		selftest_fill_rom(expect, 0x6000, 0x31, NULL);
		if (!memoryva_n80_exist || memcmp(memoryva_n80, expect, 0x6000) ||
		    (memoryva_n80[0x6000] != 0xff) || (memoryva_n80[0x7fff] != 0xff)) {
			problem = "24 KiB N-BASIC with an empty socket";
		}
		selftest_fill_rom(expect, 0x800, 0x32, NULL);
		if ((problem == NULL) && memcmp(fontmem + 0x41000, expect, 0x800)) {
			problem = "8x8 characters from font.rom";
		}
		/* The M144a compose model removed the 15 kHz crtmode forcing: the
		 * monitor setting (the DIP switch and Monitor15kHz) stays in
		 * charge of the CRT rate for the PC-8001 family too. */
		if ((problem == NULL) &&
		    (!memoryva_pc8001 || (np2cfg.boot_mode != BOOTMODE_N) || !subsystemmxcfg.absent)) {
			problem = "N mode and no FDD unit";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x031, 0x10);
		if (memoryva_88_port31 != 0x05) {
			problem = "port 31h keeps N-BASIC and 200 lines";
		}
		iocore_out8(0x031, 0x0a);
		if ((problem == NULL) && (memoryva_88_port31 != 0x0f)) {
			problem = "port 31h passes all-RAM and graphics bits";
		}
	}
	if (problem == NULL) {
		/* M147: a full machine reset keeps the VA machine timeline (sound,
		 * timers, memory waits and the FDD CPU), and runs the CPU at 4 MHz
		 * through the CPU clock: the default x2 (the 8 MHz preset) maps to
		 * x1, a leftover S selection does not halve it, and an explicit
		 * higher multiple stays. */
		const UINT8 saved_multiple = np2cfg.multiple;
		const UINT8 saved_standard = np2cfg.v1v2_standard;

		np2cfg.multiple = PCCORE_STANDARD_MULTIPLE;
		np2cfg.v1v2_standard = 1;
		pccore_reset();
		if ((pccore.multiple != PCCORE_STANDARD_MULTIPLE) ||
		    (subsystem_clock_multiple() != pccore.multiple)) {
			problem = "the PC-8001 family keeps the VA machine clock and FDD CPU";
		} else if ((pccore_cpu_multiple() != 1) ||
		           (pccore_compat_cpu_clock() != pccore.baseclock)) {
			problem = "the PC-8001 family runs its CPU at 4 MHz";
		}
		np2cfg.multiple = 4;
		pccore_clockrestore();
		if ((problem == NULL) && (pccore_cpu_multiple() != 4)) {
			problem = "an explicit higher CPU multiple is kept";
		}
		np2cfg.multiple = PCCORE_STANDARD_MULTIPLE;
		np2cfg.v1v2_standard = saved_standard;
		/* back to the VA: x2 again, not a stale PC-8001 x1 */
		milstr_ncpy(np2cfg.extra_machine, "", sizeof(np2cfg.extra_machine));
		pccore_reset();
		if ((problem == NULL) && (memoryva_pc8001 || (pccore_cpu_multiple() != 2))) {
			problem = "the VA after a PC-8001 session runs at its default x2";
		}
		np2cfg.multiple = saved_multiple;
	}
	selftest_delete_rom(dir, "n80.rom");
	selftest_delete_rom(dir, "font.rom");
#if defined(_WIN32)
	_rmdir(dir);
	_rmdir(base);
	_rmdir(root);
#else
	rmdir(dir);
	rmdir(base);
	rmdir(root);
#endif
	milstr_ncpy(np2cfg.extra_machine, saved_machine, sizeof(np2cfg.extra_machine));
	np2cfg.boot_mode = saved_boot_mode;
	file_cpyname(np2cfg.biospath, saved_biospath, sizeof(np2cfg.biospath));
	romva_machine_hook = saved_hook;
	romva_initialize();
	pccore_term();
	soundmng_deinitialize();
	if ((problem == NULL) && memoryva_pc8001) {
		problem = "PC-8001 state left after reset";
	}
	if (problem != NULL) {
		return (fail("PC-8001 machine", problem));
	}
	fprintf(stderr, "selftest: PC-8001 machine ok\n");
	return (SUCCESS);
}

/* M144a: the independent uPD3301 owns the VRTC raise on the 8801/8001
 * family. Synthetic clock/IRQ contract; not a guest firmware qualification. */
static int test_n80_crtc_irq(void) {
	/* One device frame = 18050us at 3993600Hz = 72083 device ticks;
	 * pccore.realclock is baseclock x2, so one frame consumes 144166
	 * machine clocks. */
	const SINT32 frame_machine_clocks = 144166;
	const BOOL saved_88 = memoryva_88_mode, saved_pc8001 = memoryva_pc8001;
	const _MEMORYN80 saved_bank = memoryn80;
	const UINT16 saved_flag = CPU_FLAG;
	const BYTE saved_compat = CPU_COMPAT_MODE;
	const _PIC8214 saved_8214 = pic8214;
	const REG8 saved_irr = pic.pi[0].irr, saved_isr = pic.pi[0].isr;
	const char *problem = NULL;
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	/* VA control: the display event owns VRTC, the device is inert. */
	memoryva_88_mode = FALSE;
	memoryva_pc8001 = TRUE;
	memoryn80.model = 1;
	n80_crtc_reset();
	n80_crtc_advance_machine(frame_machine_clocks);
	if (pic8214.irr || pic8214.pending != PIC8214_NONE || n80_crtc.interrupt_request) {
		problem = "VA advance raised the independent device";
	}
	/* Active mkII: E6h enables VRTC; one frame raises the request. */
	memoryva_88_mode = TRUE;
	n80_crtc_reset();
	pic8214.irr = 0;
	pic8214.pending = PIC8214_NONE;
	iocore_out8(0xe6, 0x02);
	if (!problem) {
		/* A half frame must not raise; the boundary raises exactly once. */
		n80_crtc_advance_machine(frame_machine_clocks / 2);
		if (pic8214.irr || n80_crtc.interrupt_request)
			problem = "half frame raised VRTC";
	}
	if (!problem) {
		n80_crtc_advance_machine(frame_machine_clocks - frame_machine_clocks / 2);
		if (!(pic8214.irr & (1 << PIC8214_VRTC)) || !(n80_crtc.interrupt_request & 1))
			problem = "frame boundary did not raise VRTC";
	}
	/* The compat acknowledge returns vector 2 and clears the device request.
	 * pic_irq() arbitrates like the per-slice entry does (EI required). */
	if (!problem) {
		/* A programmed ICU in 8214 mode and the compatible-CPU mode, as the
		 * per-slice pic_irq() arbitration sees them. */
		CPU_FLAG |= I_FLAG;
		CPU_COMPAT_MODE = UPD9002_COMPAT_UPD70008;
		pic8214.inte = 1;
		pic8214.status = 0x08;
		pic_irq();
		if (pic8214.pending != PIC8214_VRTC)
			problem = "offer not pending for acknowledge";
	}
	if (!problem) {
		const REG8 vect = pic8214_acknowledge_compat();
		if (vect != 0x02 || (n80_crtc.interrupt_request & 1))
			problem = "acknowledge vector or request clear";
	}
	/* An empty acknowledge returns the idle bus without touching the device. */
	if (!problem) {
		pic8214.pending = PIC8214_NONE;
		if (pic8214_acknowledge_compat() != 0xff)
			problem = "idle acknowledge";
	}
	/* E6h mask: requests are dropped while prohibited. */
	if (!problem) {
		pic8214.irr = 0;
		iocore_out8(0xe6, 0x00);
		n80_crtc_reset();
		n80_crtc_advance_machine(frame_machine_clocks);
		if (pic8214.irr & (1 << PIC8214_VRTC))
			problem = "masked VRTC raise";
	}
	/* Device command withdrawal: RESET after a raised request withdraws it. */
	if (!problem) {
		iocore_out8(0xe6, 0x02);
		n80_crtc_reset();
		pic8214.irr = 0;
		n80_crtc_advance_machine(frame_machine_clocks);
		if (!(pic8214.irr & (1 << PIC8214_VRTC)))
			problem = "withdraw fixture";
		iocore_out8(0x51, 0x00);
		if ((pic8214.irr & (1 << PIC8214_VRTC)) || (n80_crtc.interrupt_request & 1) ||
		    (pic.pi[0].irr & PIC_SLAVE))
			problem = "RESET did not withdraw VRTC";
	}
	/* Command 0xa0 (RESET INTERRUPT) withdraws too. */
	if (!problem) {
		n80_crtc_reset();
		pic8214.irr = 0;
		n80_crtc_advance_machine(frame_machine_clocks);
		iocore_out8(0x51, 0xa0);
		if ((pic8214.irr & (1 << PIC8214_VRTC)) || (n80_crtc.interrupt_request & 1))
			problem = "RESET INTERRUPT did not withdraw VRTC";
	}
	/* The traced selftest compares the canonical CPU trace: this test steps
	 * no CPU, so every global it touches must be restored exactly. */
	memoryva_88_mode = saved_88;
	memoryva_pc8001 = saved_pc8001;
	memoryn80 = saved_bank;
	CPU_FLAG = saved_flag;
	CPU_COMPAT_MODE = saved_compat;
	pic8214 = saved_8214;
	pic.pi[0].irr = saved_irr;
	pic.pi[0].isr = saved_isr;
	n80_crtc_reset();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("N80 CRTC IRQ", problem));
	}
	fprintf(stderr, "selftest: N80 CRTC IRQ ok\n");
	return (SUCCESS);
}

/* M144a: synthetic production ROM/I/O/banking and real SAV-file boundary.
 * This is not yet a guest-executed SR startup/display qualification. */
static int test_n80_fm_mask(void) {
	const BOOL saved_pc8001 = memoryva_pc8001;
	const BYTE saved_mode = memoryva_88_mode;
	const _MEMORYN80 saved_bank = memoryn80;
	const char *problem = NULL;
	unsigned model, active, family, legacy, value, controller, timer, cases = 0;
	_NEVENTITEM item;
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	for (model = 0; model < 3 && !problem; model++)
		for (active = 0; active < 2 && !problem; active++)
			for (family = 0; family < 2 && !problem; family++)
				for (legacy = 0; legacy < 2 && !problem; legacy++)
					for (value = 0; value < 256 && !problem; value++) {
						const BYTE expected = model == 2 && active && family
						                          ? ((value & 2) ? 0x80 : 0)
						                          : legacy * 0x80;
						memoryn80.model = model;
						memoryn80.port33 = value;
						memoryva_88_mode = active;
						memoryva_pc8001 = family;
						fmboardva.sintm = legacy * 0x80;
						if (fmboard_getintmask() != expected)
							problem = "M144A_N80_FM_MASK_SELECTION";
						cases++;
					}
	for (controller = 0; controller < 2 && !problem; controller++) {
		for (timer = 0; timer < 2 && !problem; timer++) {
			pccore_reset();
			memoryva_pc8001 = TRUE;
			memoryva_88_mode = TRUE;
			memoryn80.model = 2;
			memoryn80.port33 = 0;
			pic8214.mode8259 = controller;
			pic8214.inte = 0; /* inspect queued requests, not CPU delivery */
			fmtimer_reset(0xc0);
			fmtimer_setreg(0x27, timer ? 8 : 4);
			fmboard_setintmask(0);
			iocore_out8(0x33, 2);
			iocore_out8(0x33, 0);
			if (pic8214.irr || pic.pi[1].irr)
				problem = "M144A_N80_FM_EMPTY_UNMASK";
			iocore_out8(0x33, 2);
			ZeroMemory(&item, sizeof(item));
			item.flag = NEVENT_SETEVENT;
			if (timer)
				fmport_b(&item);
			else
				fmport_a(&item);
			if (!problem && (fmtimer.status != (timer ? 2 : 1) || pic8214.irr || pic.pi[1].irr))
				problem = "M144A_N80_FM_MASKED_TIMER";
			if (!problem) {
				iocore_out8(0x33, 0);
				if ((controller ? pic.pi[1].irr : pic8214.irr) != 0x10 ||
				    fmtimer.status != (timer ? 2 : 1))
					problem = "M144A_N80_FM_UNMASK_PENDING";
			}
			if (!problem) {
				fmboard_setintmask(0x80); /* VA's saved mask must not own SR's gate. */
				if (fmboard_getintmask() || (controller ? pic.pi[1].irr : pic8214.irr) != 0x10)
					problem = "M144A_N80_FM_MASK_OWNER";
			}
			if (!problem) {
				pic8214.irr = pic.pi[1].irr = 0;
				iocore_out8(0x33, 1); /* unrelated bit: do not re-offer a consumed request */
				if (pic8214.irr || pic.pi[1].irr)
					problem = "M144A_N80_FM_UNCHANGED_MASK";
				/* Release the held /IRQ so that the next overflow is a new
				 * request (M158: a flag still set issues none). */
				fmtimer_setreg(0x27, timer ? 0x28 : 0x14);
				if (timer)
					fmport_b(&item);
				else
					fmport_a(&item);
				if (!controller)
					pic8214.pending = PIC8214_SOUND;
			}
			if (!problem) {
				iocore_out8(0x33, 2);
				/* Retain the existing PIC semantics: 8214 requests already
				 * latched are not revoked by the legacy reset-IRQ helper. */
				if (fmboard_getintmask() != 0x80 || pic.pi[1].irr ||
				    pic8214.irr != (controller ? 0 : 0x10) ||
				    (!controller && pic8214.pending != PIC8214_SOUND))
					problem = "M144A_N80_FM_REMASK";
			}
		}
	}
	if (!problem) {
		memoryva_pc8001 = FALSE;
		memoryva_88_mode = FALSE;
		pic8214.mode8259 = TRUE;
		fmtimer.irq = 0x0c;
		fmtimer.status = 1;
		fmboardva.sintm = 0;
		pic.pi[1].irr = 0x10;
		fmboard_setintmask(0x80);
		if (fmboard_getintmask() != 0x80 || pic.pi[1].irr)
			problem = "M144A_N80_FM_LEGACY_MASK";
		fmboard_setintmask(0);
		if (!problem && (fmboard_getintmask() || pic.pi[1].irr != 0x10))
			problem = "M144A_N80_FM_LEGACY_UNMASK";
		pic.pi[1].irr = 0;
		fmboard_setintmask(1); /* reserved bits still do not change the VA gate */
		if (!problem && (fmboard_getintmask() || pic.pi[1].irr))
			problem = "M144A_N80_FM_LEGACY_UNCHANGED";
	}
	nevent_reset(NEVENT_FMTIMERA);
	nevent_reset(NEVENT_FMTIMERB);
	memoryva_pc8001 = saved_pc8001;
	memoryva_88_mode = saved_mode;
	memoryn80 = saved_bank;
	pccore_term();
	soundmng_deinitialize();
	if (problem)
		return fail("N80 FM mask", problem);
	fprintf(stderr, "selftest: N80 FM mask %u selections and 4 timer/controller cases ok\n", cases);
	return SUCCESS;
}

/* M158: the OPN /IRQ output is a level, so an overflow while a timer flag
 * is still set issues no new 8214 request; resetting the flag re-arms it. */
static int test_fm_irq_edge(void) {
	const BOOL saved_pc8001 = memoryva_pc8001;
	const BYTE saved_mode = memoryva_88_mode;
	const _MEMORYN80 saved_bank = memoryn80;
	const char *problem = NULL;
	_NEVENTITEM item;
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memoryva_pc8001 = TRUE;
	memoryva_88_mode = TRUE;
	memoryn80.model = 2;
	memoryn80.port33 = 0;
	pic8214.mode8259 = 0;
	pic8214.inte = 0; /* inspect queued requests, not CPU delivery */
	fmtimer_reset(0xc0);
	fmtimer_setreg(0x27, 0x0c); /* enable the flags of timers A and B */
	iocore_out8(0x33, 0);
	ZeroMemory(&item, sizeof(item));
	item.flag = NEVENT_SETEVENT;
	pic8214.irr = 0;
	fmport_b(&item);
	if (fmtimer.status != 2 || pic8214.irr != 0x10)
		problem = "M158_FM_IRQ_FIRST";
	if (!problem) {
		pic8214.irr = 0; /* accepted by the CPU */
		fmport_b(&item);
		if (fmtimer.status != 2 || pic8214.irr)
			problem = "M158_FM_IRQ_HELD";
	}
	if (!problem) {
		fmport_a(&item);
		if (fmtimer.status != 3 || pic8214.irr)
			problem = "M158_FM_IRQ_OTHER_FLAG";
	}
	if (!problem) {
		fmtimer_setreg(0x27, 0x0c | 0x10); /* reset A only: /IRQ stays active */
		fmport_a(&item);
		if (fmtimer.status != 3 || pic8214.irr)
			problem = "M158_FM_IRQ_PARTIAL_RESET";
	}
	if (!problem) {
		fmtimer_setreg(0x27, 0x0c | 0x30);
		if (fmtimer.status || pic8214.irr)
			problem = "M158_FM_IRQ_RESET";
		fmport_b(&item);
		if (!problem && (fmtimer.status != 2 || pic8214.irr != 0x10))
			problem = "M158_FM_IRQ_REARM";
	}
	pic8214.irr = 0;
	nevent_reset(NEVENT_FMTIMERA);
	nevent_reset(NEVENT_FMTIMERB);
	memoryva_pc8001 = saved_pc8001;
	memoryva_88_mode = saved_mode;
	memoryn80 = saved_bank;
	pccore_term();
	soundmng_deinitialize();
	if (problem)
		return fail("FM IRQ edge", problem);
	fprintf(stderr, "selftest: FM IRQ edge ok\n");
	return SUCCESS;
}

static int test_pcg_phase_codec(void) {
	BYTE saved[PCG88_PHASE_STATE_SIZE], data[PCG88_PHASE_STATE_SIZE];
	BYTE actual[PCG88_PHASE_STATE_SIZE];
	const char *problem = NULL;
	UINT channel, sign, exponent, fraction, byte, cases = 0;
	if (!pcg88_phase_state_save(saved, sizeof(saved)))
		return fail("PCG phase codec", "M144A_PCG_PHASE_CODEC_SEED");
	for (channel = 0; channel < 3 && !problem; channel++)
		for (sign = 0; sign < 2 && !problem; sign++)
			for (exponent = 0; exponent < 2048 && !problem; exponent++)
				for (fraction = 0; fraction < 2 && !problem; fraction++) {
					UINT64 bits = ((UINT64)sign << 63) | ((UINT64)exponent << 52);
					if (fraction)
						bits |= ((UINT64)1 << 52) - 1;
					ZeroMemory(data, sizeof(data));
					for (byte = 0; byte < 8; byte++)
						data[channel * 8 + byte] = (BYTE)(bits >> (byte * 8));
					if (!!pcg88_phase_state_valid(data, sizeof(data)) != (!sign && exponent < 1023))
						problem = "M144A_PCG_PHASE_CODEC_DOMAIN";
					cases++;
				}
	ZeroMemory(data, sizeof(data));
	/* Independently specified LE encodings: 0.5, 0.25, 0.75. */
	data[6] = 0xe0;
	data[7] = 0x3f;
	data[14] = 0xd0;
	data[15] = 0x3f;
	data[22] = 0xe8;
	data[23] = 0x3f;
	if (!problem &&
	    (!pcg88_phase_state_load(data, sizeof(data)) ||
	     !pcg88_phase_state_save(actual, sizeof(actual)) || memcmp(data, actual, sizeof(data))))
		problem = "M144A_PCG_PHASE_CODEC_ENDIAN";
	if (!problem) {
		BYTE candidate[PCG88_PHASE_STATE_SIZE] = {0};
		if (!pcg88_phase_state_valid(candidate, sizeof(candidate)))
			problem = "M144A_PCG_PHASE_CODEC_SEED";
		candidate[23] = 0x80; /* one mutation: -0 in the last channel */
		if (!problem &&
		    (pcg88_phase_state_load(candidate, sizeof(candidate)) ||
		     !pcg88_phase_state_save(actual, sizeof(actual)) || memcmp(data, actual, sizeof(data))))
			problem = "M144A_PCG_PHASE_CODEC_ATOMIC";
		for (byte = 0; byte < 49 && !problem; byte++)
			if (byte != sizeof(data) &&
			    (pcg88_phase_state_valid(data, byte) || pcg88_phase_state_load(data, byte) ||
			     pcg88_phase_state_save(actual, byte)))
				problem = "M144A_PCG_PHASE_CODEC_LENGTH";
		if (pcg88_phase_state_valid(NULL, sizeof(data)) ||
		    pcg88_phase_state_load(NULL, sizeof(data)) ||
		    pcg88_phase_state_save(NULL, sizeof(data)))
			problem = "M144A_PCG_PHASE_CODEC_NULL";
	}
	if (!problem) {
		const _PCG88 saved_controller = pcg88;
		const UINT32 saved_rate = soundcfg.rate;
		const UINT8 saved_enable = np2cfg.pcg_enable;
		const BOOL saved_mode = memoryva_88_mode;
		SINT32 pcm[2] = {0};
		np2cfg.pcg_enable = 1;
		memoryva_88_mode = TRUE;
		soundcfg.rate = 200;
		pcg88_setvol(64);
		for (channel = 0; channel < 3; channel++) {
			pcg88.sound_on[channel] = 1;
			pcg88.mode[channel] = 3;
			pcg88.bcd[channel] = 0;
			pcg88.counter[channel] = 39936;
		}
		/* 3,993,600 / 39,936 / 200 = exactly half a cycle per sample.
		 * This checks numeric meaning, not just encode/decode symmetry. */
		pcg88_getpcm(NULL, pcm, 1);
		ZeroMemory(data, 8);
		data[14] = 0xe8;
		data[22] = 0xd0;
		if (!pcg88_phase_state_save(actual, sizeof(actual)) || memcmp(data, actual, sizeof(data)))
			problem = "M144A_PCG_PHASE_CODEC_NUMERIC";
		pcg88 = saved_controller;
		soundcfg.rate = saved_rate;
		np2cfg.pcg_enable = saved_enable;
		memoryva_88_mode = saved_mode;
		pcg88_setvol(np2cfg.pcg_vol);
	}
	pcg88_phase_state_load(saved, sizeof(saved));
	if (problem)
		return fail("PCG phase codec", problem);
	fprintf(stderr, "selftest: PCG phase codec %u classifications, endian and atomic guards ok\n",
	        cases);
	return SUCCESS;
}

static const char *test_pcg_phase_sav(const char *path, const char *oldpath) {
	SINT32 fresh[512], continued[512], restored[512], warmup[346];
	BYTE before_phase[PCG88_PHASE_STATE_SIZE], after_phase[PCG88_PHASE_STATE_SIZE];
	_PCG88 before;
	const UINT32 saved_rate = soundcfg.rate;
	const BOOL playback_enabled = soundmng_isenabled();
	const UINT reloads[3] = {10000, 0x1234, 0};
	const char *problem = NULL;
	char error[256];
	BYTE *data = NULL;
	UINT channel, size = 0, pos, mutation;
	/* Only the explicit PCM calls below should advance this fixture's phase. */
	soundmng_setenabled(FALSE);
	pcg88_reset();
	memoryva_88_mode = TRUE;
	soundcfg.rate = 44100;
	pcg88_setvol(64);
	for (channel = 0; channel < 3; channel++) {
		iocore_out8(0x0f, (channel << 6) | 0x36 | (channel == 1));
		iocore_out8(0x0c + channel, reloads[channel] & 0xff);
		iocore_out8(0x0c + channel, reloads[channel] >> 8);
	}
	iocore_out8(0x02, 0xc8);
	ZeroMemory(fresh, sizeof(fresh));
	pcg88_getpcm(NULL, fresh, 256);
	iocore_out8(0x02, 0);
	iocore_out8(0x02, 0xc8);
	ZeroMemory(warmup, sizeof(warmup));
	pcg88_getpcm(NULL, warmup, 173);
	before = pcg88;
	if (statsave_save(path) != STATFLAG_SUCCESS ||
	    statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS ||
	    !pcg88_phase_state_save(before_phase, sizeof(before_phase)))
		problem = "M144A_N80_PCG_PHASE_FIXTURE";
	ZeroMemory(continued, sizeof(continued));
	pcg88_getpcm(NULL, continued, 256);
	ZeroMemory(warmup, sizeof(warmup));
	pcg88_getpcm(NULL, warmup, 173);
	if (!problem &&
	    (statsave_load(path) != STATFLAG_SUCCESS || memcmp(&before, &pcg88, sizeof(before)) ||
	     !pcg88_phase_state_save(after_phase, sizeof(after_phase)) ||
	     memcmp(before_phase, after_phase, sizeof(before_phase))))
		problem = "M144A_N80_PCG_PHASE_RESTORE";
	soundcfg.rate = 44100;
	pcg88_setvol(64);
	ZeroMemory(restored, sizeof(restored));
	pcg88_getpcm(NULL, restored, 256);
	if (!problem &&
	    (!memcmp(fresh, continued, sizeof(fresh)) || memcmp(continued, restored, sizeof(restored))))
		problem = "M144A_N80_PCG_PHASE_PCM";
	if (!problem && read_whole_file(path, &data, &size) != SUCCESS)
		problem = "M144A_PCG_PHASE_SAV_FIXTURE";
	if (!problem) {
		const UINT16 before_ip = CPU_IP;
		pcg88_phase_state_save(before_phase, sizeof(before_phase));
		for (pos = 0x30; pos + 16 <= size;
		     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
			if (!memcmp(data + pos, "PCGPHASE\0\0", 10))
				break;
		if (pos + 16 + PCG88_PHASE_STATE_SIZE > size ||
		    LOADINTELDWORD(data + pos + 12) != PCG88_PHASE_STATE_SIZE)
			problem = "M144A_PCG_PHASE_SAV_FIXTURE";
		for (mutation = 0; mutation < 8 && !problem; mutation++) {
			const UINT offset = pos + (mutation < 6    ? 16 + (mutation / 2) * 8 + 7
			                           : mutation == 6 ? 10
			                                           : 12);
			const BYTE original = data[offset];
			if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS) {
				problem = "M144A_PCG_PHASE_SAV_SEED";
				break;
			}
			data[offset] = mutation < 6 ? (mutation & 1 ? 0x7f : 0xbf) : mutation == 6 ? 2 : 23;
			if (write_state_fixture(oldpath, data, size) != SUCCESS ||
			    statsave_check(oldpath, error, sizeof(error)) != STATFLAG_FAILURE ||
			    (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M144A_PCG_PHASE_STATE")) ||
			    statsave_load(oldpath) != STATFLAG_FAILURE || CPU_IP != before_ip ||
			    memcmp(&before, &pcg88, sizeof(before)) ||
			    !pcg88_phase_state_save(after_phase, sizeof(after_phase)) ||
			    memcmp(before_phase, after_phase, sizeof(before_phase)))
				problem = "M144A_PCG_PHASE_SAV_GUARD";
			data[offset] = original;
		}
	}
	if (data)
		_MFREE(data);
	if (!problem && (strip_statsave_section(path, oldpath, "PCGPHASE") != SUCCESS ||
	                 statsave_load(oldpath) != STATFLAG_SUCCESS))
		problem = "M144A_PCG_PHASE_LEGACY_LOAD";
	if (!problem) {
		soundcfg.rate = 44100;
		pcg88_setvol(64);
		ZeroMemory(restored, sizeof(restored));
		pcg88_getpcm(NULL, restored, 256);
		if (memcmp(fresh, restored, sizeof(fresh)))
			problem = "M144A_PCG_PHASE_LEGACY_RESET";
	}
	soundcfg.rate = saved_rate;
	pcg88_setvol(np2cfg.pcg_vol);
	soundmng_setenabled(playback_enabled);
	return problem;
}

static const char *test_n80_startup_sav(const char *path, const char *oldpath) {
	const UINT8 saved_request = np2cfg.n80_basic_mode;
	const UINT8 model = memoryn80.model;
	const char *problem = NULL;
	char error[256];
	UINT requested;
	for (requested = 0; requested <= 3 && !problem; requested++) {
		UINT value;
		const UINT8 expected = requested == N80_BOOT_N                   ? N80_BOOT_N
		                       : requested == N80_BOOT_N80 || model == 1 ? N80_BOOT_N80
		                                                                 : N80_BOOT_SR;
		const UINT8 bits = expected == N80_BOOT_N ? 2 : expected == N80_BOOT_N80 ? 3 : 1;
		np2cfg.n80_basic_mode = requested;
		romva_initialize();
		memctrlva_nmode_reset();
		memoryva_88_mode = TRUE;
		memctrlva_nmode_compat_entry();
		if (memoryn80_boot != expected || (iocore_inp8(0x30) & 3) != bits ||
		    !!(memoryn80.port33 & 0x80) != (expected == N80_BOOT_SR))
			problem = "M144A_N80_STARTUP_APPLY";
		for (value = 0; value < 256 && !problem; value++) {
			const BOOL valid = value == 0 || value == 1 || value == 2 || (value == 3 && model == 2);
			if (!!memoryva_n80_boot_valid((UINT8)value) != valid)
				problem = "M144A_N80_STARTUP_DOMAIN";
		}
		/* Pending settings and live ROM-bank writes must not rewrite switches. */
		np2cfg.n80_basic_mode = expected == N80_BOOT_N ? N80_BOOT_AUTO : N80_BOOT_N;
		if (model == 2)
			iocore_out8(0x33, expected == N80_BOOT_SR ? 0 : 0x80);
		if (!problem && (iocore_inp8(0x30) & 3) != bits)
			problem = "M144A_N80_STARTUP_PENDING";
		if (!problem && (statsave_save(path) != STATFLAG_SUCCESS ||
		                 statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS))
			problem = "M144A_N80_STARTUP_SAV_SEED";
		memoryn80_boot = expected == N80_BOOT_N ? N80_BOOT_N80 : N80_BOOT_N;
		if (!problem && (statsave_load(path) != STATFLAG_SUCCESS || memoryn80_boot != expected ||
		                 (iocore_inp8(0x30) & 3) != bits))
			problem = "M144A_N80_STARTUP_RESTORE";
		if (!problem) {
			BYTE *data = NULL;
			UINT size = 0, pos;
			const UINT16 ip = CPU_IP;
			if (read_whole_file(path, &data, &size) != SUCCESS)
				problem = "M144A_N80_STARTUP_SAV_SEED";
			if (!problem) {
				for (pos = 0x30; pos + 16 <= size;
				     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
					if (!memcmp(data + pos, "N80BOOT\0\0\0", 10))
						break;
				if (pos + 17 > size || LOADINTELDWORD(data + pos + 12) != 1)
					problem = "M144A_N80_STARTUP_SAV_SEED";
				else {
					data[pos + 16] = 0xff;
					if (write_state_fixture(oldpath, data, size) != SUCCESS ||
					    statsave_check(oldpath, error, sizeof(error)) != STATFLAG_FAILURE ||
					    (error[strcspn(error, "\r\n")] = 0,
					     strcmp(error, "M144A_N80_BOOT_STATE")) ||
					    statsave_load(oldpath) != STATFLAG_FAILURE || CPU_IP != ip ||
					    memoryn80_boot != expected)
						problem = "M144A_N80_STARTUP_SAV_GUARD";
				}
			}
			if (data)
				_MFREE(data);
		}
		if (!problem &&
		    (strip_statsave_section(path, oldpath, "N80BOOT") != SUCCESS ||
		     statsave_load(oldpath) != STATFLAG_SUCCESS || memoryn80_boot != N80_BOOT_AUTO ||
		     memoryva_n80_boot_selection() != (model == 2 ? N80_BOOT_SR : N80_BOOT_N80)))
			problem = "M144A_N80_STARTUP_LEGACY";
	}
	np2cfg.n80_basic_mode = saved_request;
	romva_initialize();
	memoryva_88_mode = TRUE;
	return problem;
}

/* The independent display device SAV: codec round trip with an interrupted
 * command and clock phase, malformed-section rejection and the legacy
 * missing-section behavior. Guest firmware compatibility is not claimed. */
static const char *test_n80_disp_sav(const char *path, const char *oldpath) {
	static const struct {
		UINT offset;
		BYTE value;
	} mutations[] = {
	    {26, 6},    /* undefined command */
	    {27, 5},    /* RESET parameter out of range */
	    {28, 4},    /* interrupt request out of range */
	    {29, 0xe8}, /* attribute bit 3 */
	    {43, 1},    /* clock phase beyond the cycle */
	    {46, 2},    /* DMA byte phase out of range */
	    {47, 0x81}, /* DMA mode and controller gate disagree */
	    {10, 2},    /* header version */
	    {12, 7},    /* header size */
	};
	char error[256];
	const char *problem = NULL;
	BYTE *data = NULL;
	UINT size = 0, i, pos;
	uint64_t crossed;
	BOOL scrn200;
	/* Interrupted RESET (two parameters), DMA byte phase mid-address, and a
	 * clock countdown that must survive the round trip exactly. */
	/* Programmed directly: guest port routing is covered by the CPU-role
	 * selftests, and traced I/O events would depend on the chain. */
	upd3301_command(&n80_crtc, 0x00);
	upd3301_parameter_write(&n80_crtc, 0x4e);
	upd3301_parameter_write(&n80_crtc, 0x18);
	pc88_text_dma_write(&n80_crtc_dma, 0x65, 0x6f); /* M213: two screens, on the second */
	pc88_text_dma_write(&n80_crtc_dma, 0x65, 0x97);
	pc88_text_dma_advance(&n80_crtc_dma, 1, 3000);
	pc88_text_dma_write(&n80_crtc_dma, 0x68, 0x84);
	n80_crtc.dma_started = (uint8_t)pc88_text_dma_enabled(&n80_crtc_dma);
	pc88_text_dma_write(&n80_crtc_dma, 0x64, 0x37);
	if (!upd3301_advance(&n80_crtc, 1000, &crossed) || crossed) {
		problem = "M144A_N80_DISP_SAV_FIXTURE";
	}
	/* Snapshot the exact state the file is written from. */
	const UPD3301 before = n80_crtc;
	const PC88_TEXT_DMA dma_before = n80_crtc_dma;
	if (!problem && (statsave_save(path) != STATFLAG_SUCCESS ||
	                 statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS)) {
		problem = "M144A_N80_DISP_SAV_FIXTURE";
	}
	if (!problem) {
		n80_crtc_reset();
		if (statsave_load(path) != STATFLAG_SUCCESS || memcmp(&before, &n80_crtc, sizeof(before)) ||
		    memcmp(&dma_before, &n80_crtc_dma, sizeof(dma_before))) {
			problem = "M144A_N80_DISP_SAV_CONTINUATION";
		}
		/* Files from before M213 have no transfer block. */
		if (!problem &&
		    (strip_statsave_section(path, oldpath, "N80DMA") != SUCCESS ||
		     statsave_load(oldpath) != STATFLAG_SUCCESS || n80_crtc_dma.block.programmed ||
		     n80_crtc_dma.block.position || n80_crtc_dma.address != dma_before.address)) {
			problem = "M213_N80_DMA_SAV_OLD";
		}
	}
	if (!problem && read_whole_file(path, &data, &size) != SUCCESS) {
		problem = "M144A_N80_DISP_SAV_FIXTURE";
	}
	if (!problem) {
		for (pos = 0x30; pos + 16 <= size;
		     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
			if (!memcmp(data + pos, "N80DISP\0\0\0", 10))
				break;
		if (pos + 16 > size || LOADINTELDWORD(data + pos + 12) != N80_DISP_STATE_SIZE) {
			problem = "M144A_N80_DISP_SAV_FIXTURE";
		} else {
			for (i = 0; i < NELEMENTS(mutations) && !problem; i++) {
				const UINT at = pos + mutations[i].offset;
				const BYTE original = data[at];
				const UPD3301 guard = n80_crtc;
				data[at] = mutations[i].value;
				if (write_state_fixture(oldpath, data, size) != SUCCESS ||
				    statsave_check(oldpath, error, sizeof(error)) != STATFLAG_FAILURE ||
				    (error[strcspn(error, "\r\n")] = 0, strcmp(error, "M144A_N80_DISP_STATE")) ||
				    statsave_load(oldpath) != STATFLAG_FAILURE ||
				    memcmp(&guard, &n80_crtc, sizeof(guard))) {
					problem = "M144A_N80_DISP_SAV_GUARD";
				}
				data[at] = original;
			}
		}
	}
	if (data)
		_MFREE(data);
	(void)scrn200;
	romva_initialize();
	memoryva_88_mode = TRUE;
	return problem;
}

static int test_pc8001_banks(void) {
	char root[MAX_PATH], base[MAX_PATH], dir[MAX_PATH], path[MAX_PATH], oldpath[MAX_PATH];
	char saved_biospath[MAX_PATH], saved_machine[sizeof(np2cfg.extra_machine)];
	const UINT8 saved_boot = np2cfg.boot_mode;
	void (*const saved_hook)(void) = romva_machine_hook;
	char error[256];
	const char *problem = NULL;
	_MEMORYN80 saved_bank;
	_PCG88 saved_pcg;
	const UINT8 saved_pcg_enable = np2cfg.pcg_enable;
	const UPD9002_IOTRAP saved_pcg_trap = upd9002_iotrap;
	unsigned model;
	SPRINTF(root, "vaeg-selftest-%lu-n80banks", (unsigned long)getpid());
	SPRINTF(path, "vaeg-selftest-%lu-n80banks.sav", (unsigned long)getpid());
	SPRINTF(oldpath, "vaeg-selftest-%lu-n80legacy.sav", (unsigned long)getpid());
	file_cpyname(base, root, sizeof(base));
	file_setseparator(base, sizeof(base));
	file_catname(base, "extra", sizeof(base));
	file_dircreate(root);
	file_dircreate(base);
	file_cpyname(saved_biospath, np2cfg.biospath, sizeof(saved_biospath));
	file_cpyname(np2cfg.biospath, root, sizeof(np2cfg.biospath));
	milstr_ncpy(saved_machine, np2cfg.extra_machine, sizeof(saved_machine));
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	romva_machine_hook = extrarom_apply;
	for (model = 1; model <= 2 && !problem; model++) {
		const char *name = model == 1 ? "PC-8001mkII" : "PC-8001mkIISR";
		const char *basic = model == 1 ? "n80_2.rom" : "n80_2sr.rom";
		file_cpyname(dir, base, sizeof(dir));
		file_setseparator(dir, sizeof(dir));
		file_catname(dir, name, sizeof(dir));
		file_dircreate(dir);
		if (!selftest_put_rom(dir, basic, 0x8000, 0x61) ||
		    !selftest_put_rom(dir, "e8.rom", 0x2000, 0x72) ||
		    !selftest_put_rom(dir, "n80_3.rom", 0xa000, 0x83) ||
		    !selftest_put_rom(dir, "font80sr.rom", 0x1000, 0xb2) ||
		    !selftest_put_rom(dir, "fonthira.rom", 0x800, 0xc3) ||
		    !selftest_put_rom(dir, "font.rom", 0x800, 0x94)) {
			problem = "synthetic ROM creation";
		} else {
			milstr_ncpy(np2cfg.extra_machine, name, sizeof(np2cfg.extra_machine));
			romva_initialize();
			memoryva_88_mode = TRUE;
			iocore_out8(0x31, 1);
			if (memoryn80.model != model || sizeof(memoryn80) != 4 ||
			    memoryn80_sr_present != (model == 2) || memoryva_n80[0] != 0x61 ||
			    memoryn80_fourth[0] != 0x72 || upd9002_memoryread_va(0x10000) != 0x61 ||
			    upd9002_memoryread_va(0x16000) != memoryva_n80[0x6000])
				problem = "applied model or BASIC bank";
			iocore_out8(0x31, 0);
			if (!problem && (upd9002_memoryread_va(0x16000) != 0x72 ||
			                 upd9002_memoryread_va(0x17fff) != memoryn80_fourth[0x1fff]))
				problem = "fourth ROM bank";
			if (model == 2) {
				iocore_out8(0x33, 0x80);
				iocore_out8(0x71, 1);
				if (!problem && (upd9002_memoryread_va(0x10000) != 0x83 ||
				                 upd9002_memoryread_va(0x16000) != memoryn80_srrom[0x6000]))
					problem = "SR BASIC bank";
				iocore_out8(0x71, 0);
				if (!problem && upd9002_memoryread_va(0x16000) != memoryn80_srrom[0x8000])
					problem = "SR IE bank";
			}
			if (!problem) {
				const BYTE saved_switch = backupmem[0x1fc2];
				const BOOL saved_present = memoryn80_sr_present;
				const UINT8 saved_selection = memoryn80_boot;
				unsigned value, present;
				memoryn80_boot = N80_BOOT_AUTO;
				for (present = 0; present < 2 && !problem; present++) {
					memoryn80_sr_present = present;
					for (value = 0; value < 256 && !problem; value++) {
						const REG8 expected = (value & 0xfc) | ((model == 2 && present) ? 1 : 3);
						backupmem[0x1fc2] = (BYTE)value;
						if (iocore_inp8(0x30) != expected)
							problem = "M144A_N80_BOOT_SWITCH_BITS";
						memoryva_88_mode = FALSE;
						if (!problem && iocore_inp8(0x30) != value)
							problem = "M144A_N80_BOOT_SWITCH_NATIVE";
						memoryva_88_mode = TRUE;
						memoryva_pc8001 = FALSE;
						if (!problem && iocore_inp8(0x30) != value)
							problem = "M144A_N80_BOOT_SWITCH_OTHER";
						memoryva_pc8001 = TRUE;
						memoryn80.model = 0;
						if (!problem && iocore_inp8(0x30) != value)
							problem = "M144A_N80_BOOT_SWITCH_BASE";
						memoryn80.model = model;
					}
				}
				backupmem[0x1fc2] = saved_switch;
				memoryn80_sr_present = saved_present;
				memoryn80_boot = saved_selection;
			}
			/* Production aperture/plane/word-edge paths, not just the pure
			 * decoder. C000h must remain ordinary RAM on these models. */
			{
				unsigned plane;
				for (plane = 0; plane < 3 && !problem; plane++) {
					iocore_out8(0x5c + plane, 0);
					upd9002_memorywrite_va(0x18000, (REG8)(0xa0 + plane));
					upd9002_memorywrite_va(0x1c000, (REG8)(0xb0 + plane));
					if (grphmem[(plane << 16) + 0x4000] != 0xa0 + plane ||
					    upd9002_memoryread_va(0x18000) != 0xa0 + plane ||
					    upd9002_memoryread_va(0x1c000) != 0xb0 + plane)
						problem = "N80 GVRAM lower aperture or C000h isolation";
					upd9002_memorywrite_va_w(0x1bfff, 0x5137);
					if (grphmem[(plane << 16) + 0x7fff] != 0x37 ||
					    upd9002_memoryread_va_w(0x1bfff) != 0x5137 ||
					    upd9002_memoryread_va(0x1c000) != 0x51)
						problem = "N80 GVRAM word boundary";
				}
				if (model == 2 && !problem) {
					iocore_out8(0x33, 0xc0);
					iocore_out8(0x35, 0x80);
					iocore_out8(0x34, 0x07);
					upd9002_memorywrite_va(0x18001, 0x5a);
					for (plane = 0; plane < 3; plane++)
						if ((grphmem[(plane << 16) + 0x4001] & 0x5a) != 0x5a)
							problem = "N80SR extended ALU aperture";
					(void)upd9002_memoryread_va(0x18001);
					iocore_out8(0x35, 0x90);
					upd9002_memorywrite_va(0x18002, 0);
					for (plane = 0; plane < 3; plane++)
						if (grphmem[(plane << 16) + 0x4002] != memoryva_88_alu.latch[plane])
							problem = "N80SR latched ALU copy";
				}
			}
			if (!problem) {
				/* Final compositor pixels, not a reimplementation of the decoder. */
				iocore_out8(0x31, 0x1c);
				iocore_out8(0x53, 0);
				if (model == 1 && (videova.palette[0] != 0x001f || videova.palette[1] != 0x03ff ||
				                   videova.palette[2] != 0xfc1f || videova.palette[3] != 0))
					problem = "M144A_N80_VIDEO_AUTO_PALETTE";
				ZeroMemory(grphmem, sizeof(grphmem));
				grphmem[0x4000] = model == 1 ? 0xc0 : 0x80;
				grphmem[0x16000] = 0x80;
				iocore_out8(0x54, 0);
				iocore_out8(0x55, 1);
				iocore_out8(0x56, 2);
				iocore_out8(0x57, 4);
				iocore_out8(0x31, 0x1c);
				iocore_out8(0x33, memoryn80.port33);
				if (videova.palette[1] != 0x001f)
					problem = "M144A_N80_VIDEO_PALETTE_PERSIST";
				videova.palette[15] = 0xffff;
				ZeroMemory(textraster, SURFACE_WIDTH);
				textraster[0] = 15;
				v1v2_render_to(0, 0, 0xb002);
				if (grph0_noraster || grph0_raster[0] != (model == 1 ? 3 : 1))
					problem = "M144A_N80_VIDEO_RASTER";
				scrndrawva_compose_begin();
				scrndrawva_compose_raster();
				if (vabitmap[0] != 0xffff || vabitmap[1] != (model == 1 ? 0xfc00 : 0x001f))
					problem = "M144A_N80_VIDEO_TEXT_FRONT";
				if (model == 2) {
					iocore_out8(0x33, 0xcc);
					v1v2_render_to(0, 0, 0xb002);
					scrndrawva_compose_begin();
					scrndrawva_compose_raster();
					if (grph0_raster[0] != 2 || vabitmap[0] != 0x03e0)
						problem = "M144A_N80_VIDEO_PRIORITY";
					iocore_out8(0x53, 4);
					v1v2_render_to(0, 0, 0xb002);
					if (grph0_raster[0] != 1)
						problem = "M144A_N80_VIDEO_PAGE_DISABLE";
				}
				iocore_out8(0x52, 0x30);
				iocore_out8(0x53, 7);
				v1v2_render_to(0, 0, 0xb002);
				scrndrawva_compose_begin();
				scrndrawva_compose_raster();
				if (vabitmap[0] != 0x03ff)
					problem = "M144A_N80_VIDEO_BACKGROUND";
			}
			if (!problem) {
				unsigned bit, reverse, glyph, hidden;
				const UINT8 port31 = memoryn80.port31, port33 = memoryn80.port33;
				unsigned code;
				for (code = 0; code < 256; code++) {
					iocore_out8(0x33, 0x90);
					if (cgromva_n80sr_font_present != (model == 2) ||
					    (model == 2 && cgromva_n80sr_font[0] != 0xb2) ||
					    cgromva_ank8((BYTE)code) != (model == 2
					                                     ? cgromva_n80sr_font + 0x800 + code * 8
					                                     : fontmem + 0x41000 + code * 8))
						problem = "M144A_N80_SR_FONT_BANK";
					iocore_out8(0x33, 0x80);
					if (cgromva_ank8((BYTE)code) != fontmem + 0x41000 + code * 8)
						problem = "M144A_N80_NORMAL_FONT_BANK";
					if (model == 2 && machine_status_mode() != VAEG_MODE_N80SR)
						problem = "M144A_N80_SR_MODE_STATUS";
				}
				iocore_out8(0x31, model == 2 ? 0x0c : 8);
				for (bit = 0; bit < 2; bit++) {
					ZeroMemory(grphmem, sizeof(grphmem));
					grphmem[model == 2 ? 0x26000 : 0x4000] = bit ? 0x80 : 0;
					for (reverse = 0; reverse < 2; reverse++)
						for (glyph = 0; glyph < 2; glyph++)
							for (hidden = 0; hidden < 2; hidden++) {
								const BOOL lit = hidden ? bit != 0 : ((bit || glyph) != reverse);
								iocore_out8(0x52, 0);
								iocore_out8(0x53, hidden);
								textraster[0] = (glyph != reverse) ? 15 : 0;
								textcolorraster[0] = reverse ? 0 : 15;
								textbasecolorraster[0] = 15;
								v1v2_render_to(0, 0, 0xb002);
								scrndrawva_compose_begin();
								scrndrawva_compose_raster();
								if (grph0_raster[0] != bit || vabitmap[0] != (lit ? 0xffff : 0))
									problem = "M144A_N80_MONO_REVERSE_COMPOSE";
							}
				}
				if (model == 2 && !problem) {
					/* Source-model consistency, not a hardware polarity oracle:
					 * write 33h, read it with IN, and read the selected ROM.
					 * Bits 0/5 exercise the current read mask independently. */
					static const BYTE switch_code[] = {
					    0x3e, 0xa3, 0xd3, 0x33, 0xdb, 0x30, 0x32, 0x20, 0xc1, 0xdb, 0x33, 0x32,
					    0x10, 0xc1, 0x3a, 0,    0,    0x32, 0,    0xc1, 0x3e, 0x21, 0xd3, 0x33,
					    0xdb, 0x30, 0x32, 0x21, 0xc1, 0xdb, 0x33, 0x32, 0x11, 0xc1, 0x3a, 0,
					    0,    0x32, 1,    0xc1, 0x3e, 0x82, 0xd3, 0x33, 0xdb, 0x30, 0x32, 0x22,
					    0xc1, 0xdb, 0x33, 0x32, 0x12, 0xc1, 0x3a, 0,    0,    0x32, 2,    0xc1};
					unsigned step;
					CPU_RESET();
					memoryva_88_mode = FALSE;
					STOREINTELWORD(mem + 0xe1 * 4, 0xc000);
					STOREINTELWORD(mem + 0xe1 * 4 + 2, 0x1000);
					mem[0x20100] = 0x0f;
					mem[0x20101] = 0xff;
					mem[0x20102] = 0xe1;
					CopyMemory(mem + 0x1c000, switch_code, sizeof(switch_code));
					FillMemory(mem + 0x1c100, 3, 0xee);
					FillMemory(mem + 0x1c110, 3, 0xee);
					FillMemory(mem + 0x1c120, 3, 0xee);
					ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
					upd9002_iotrap.control = 3;
					upd9002_iotrap.ranges[2] = 0xff;
					STOREINTELWORD(mem + 0x7c * 4, 0x3000);
					STOREINTELWORD(mem + 0x7c * 4 + 2, 0x2000);
					STOREINTELWORD(mem + 0x7d * 4, 0x3000);
					STOREINTELWORD(mem + 0x7d * 4 + 2, 0x2000);
					CPU_CS = 0x2000;
					CS_BASE = 0x20000;
					CPU_DS = 0x1000;
					DS_BASE = 0x10000;
					CPU_SS = 0x3000;
					SS_BASE = 0x30000;
					CPU_IP = 0x100;
					CPU_SP = 0x100;
					CPU_BP = 0xd000;
					CPU_FLAG = 0xf000;
					CPU_REMCLOCK = CPU_BASECLOCK = 100000;
					upd9002_core_step();
					memoryva_88_mode = TRUE;
					iocore_out8(0x31, 1);
					for (step = 0;
					     step < 24 && !problem && CPU_COMPAT_MODE == UPD9002_COMPAT_UPD70008;
					     step++) {
						upd9002_core_step();
						if ((step & 7) == 7 && fmboard_getintmask() != (step == 15 ? 0 : 0x80))
							problem = "M144A_N80_FM_GUEST_MASK";
					}
					if (!problem &&
					    (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc03c))
						problem = "M144A_N80_MODE_READ_ROUTE";
					for (step = 0; step < 3 && !problem; step++)
						if (mem[0x1c120 + step] != ((backupmem[0x1fc2] & 0xfc) | 1))
							problem = "M144A_N80_BOOT_SWITCH_LIVE_MAP";
					if (!problem &&
					    (mem[0x1c110] != 0x82 || mem[0x1c111] != 0 || mem[0x1c112] != 0x82))
						problem = "M144A_N80_MODE_READBACK";
					if (!problem && (mem[0x1c100] != 0x83 || mem[0x1c101] != 0x61 ||
					                 mem[0x1c102] != 0x83 || memoryn80.port33 != 0x82))
						problem = "M144A_N80_GUEST_MODE_CONTINUATION";
					if (!problem)
						fprintf(
						    stderr,
						    "selftest: N80 port33 guest OUT/IN/map 3 transitions ok (source-model contract)\n");
				}
				iocore_out8(0x33, port33);
				iocore_out8(0x31, port31);
				iocore_out8(0x55, 1);
				iocore_out8(0x52, 0x30);
				iocore_out8(0x53, 7);
			}
			if (!problem) {
				/* Original RAM programs: prepare timers, then program both glyph
				 * banks. Resume glyph and pending timer writes after restoration. */
				static const BYTE timer_code[] = {
				    0x3e, 0x36, 0xd3, 0x0f, 0x3e, 0x10, 0xd3, 0x0c,
				    0x3e, 0x27, 0xd3, 0x0c,                         /* counter 0: binary 10000 */
				    0x3e, 0x77, 0xd3, 0x0f, 0x3e, 0x34, 0xd3, 0x0d, /* counter 1: pending BCD */
				    0x3e, 0xb6, 0xd3, 0x0f, 0x3e, 0x00, 0xd3, 0x0e,
				    0x3e, 0x00, 0xd3, 0x0e, /* counter 2: binary zero */
				    0xc3, 0x00, 0xc0};      /* JP C000h */
				static const BYTE pcg_code[] = {0x3e, 0x08, 0xd3, 0x03, 0x3e, 0x3c, 0xd3, 0x00,
				                                0x3e, 0x3f, 0xd3, 0x01, 0x3e, 0x12, 0xd3, 0x02,
				                                0x3e, 0x1c, 0xd3, 0x03, 0x3e, 0xc3, 0xd3, 0x00,
				                                0x3e, 0x3f, 0xd3, 0x01, 0x3e, 0x12, 0xd3, 0x02,
				                                0x3e, 0x18, 0xd3, 0x03, 0x3e, 0x96, 0xd3, 0x00,
				                                0x3e, 0x37, 0xd3, 0x01, 0x3e, 0x12, 0xd3, 0x02,
				                                0x3e, 0x01, 0xd3, 0x00, 0x3e, 0x3f, 0xd3, 0x01,
				                                0x3e, 0x12, /* save before the following OUT */
				                                0xd3, 0x02, 0x3e, 0x1c, 0xd3, 0x03, 0x3e, 0x12,
				                                0xd3, 0x0d,                    /* finish BCD 1234 */
				                                0x3e, 0xc8, 0xd3, 0x02, 0x76}; /* enable tones */
				unsigned step;
				np2cfg.pcg_enable = 1;
				pcg88_reset();
				CPU_RESET();
				memoryva_88_mode = FALSE;
				ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
				upd9002_iotrap.control = 2;
				upd9002_iotrap.ranges[2] = 0x0f;
				STOREINTELWORD(mem + 0x7d * 4, 0x3000);
				STOREINTELWORD(mem + 0x7d * 4 + 2, 0x2000);
				CopyMemory(mem + 0x1c000, pcg_code, sizeof(pcg_code));
				CopyMemory(mem + 0x1c100, timer_code, sizeof(timer_code));
				mem[0x20100] = 0x0f;
				mem[0x20101] = 0xff;
				mem[0x20102] = 0x40;
				STOREINTELWORD(mem + 0x100, 0xc100);
				STOREINTELWORD(mem + 0x102, 0x1000);
				CPU_CS = 0x2000;
				CS_BASE = 0x20000;
				CPU_DS = 0x1000;
				DS_BASE = 0x10000;
				CPU_SS = 0x3000;
				SS_BASE = 0x30000;
				CPU_IP = CPU_SP = 0x100;
				CPU_BP = 0xd000;
				CPU_FLAG = 0xf000;
				CPU_REMCLOCK = CPU_BASECLOCK = 100000;
				upd9002_core_step();
				memoryva_88_mode = TRUE;
				for (step = 0; step < 46 && CPU_COMPAT_MODE == UPD9002_COMPAT_UPD70008; step++)
					upd9002_core_step();
				if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc03a) {
					fprintf(stderr, "selftest: PCG guest mode=%u ip=%04x steps=%u\n",
					        CPU_COMPAT_MODE, CPU_IP, step);
					problem = "M144A_N80_PCG_GUEST_CHECKPOINT";
				}
				if (!problem && (pcg88.ram[0][0x23f] != 0x3c || pcg88.ram[1][0x23f] != 0xc3 ||
				                 pcg88.ram[1][0x237] != 0x96 || pcg88.address != 0x123f ||
				                 pcg88.data != 0x01 || pcg88.setbank != 1)) {
					fprintf(stderr,
					        "selftest: PCG guest data=%02x expected=01 grmode=%04x ip=%04x\n",
					        pcg88.data, videova.grmode, CPU_IP);
					problem = "M144A_N80_PCG_GUEST_SETUP";
				}
				if (!problem && (pcg88.counter[0] != 10000 || pcg88.counter[1] != 0x34 ||
				                 pcg88.counter[2] != 0 || pcg88.msb[0] || !pcg88.msb[1] ||
				                 pcg88.msb[2] || pcg88.bcd[0] || !pcg88.bcd[1] || pcg88.bcd[2]))
					problem = "M144A_N80_PCG_TIMER_SETUP";
				for (step = 0; step < 3 && !problem; step++)
					if (pcg88.rl[step] != 3 || pcg88.mode[step] != 3 || pcg88.sound_on[step])
						problem = "M144A_N80_PCG_TIMER_SETUP";
				CopyMemory(&saved_pcg, &pcg88, sizeof(saved_pcg));
			}
			if (!problem && model == 2) {
				fmboard_setintmask(0);
				iocore_out8(0x33, memoryn80.port33 | 2);
				if (fmboard_getintmask() != 0x80)
					problem = "M144A_N80_FM_SAV_SETUP";
			}
			saved_bank = memoryn80;
			if (!problem && (statsave_save(path) != STATFLAG_SUCCESS ||
			                 statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS))
				problem = "bank SAV save/preflight";
			if (!problem) {
				/* Advance beyond the checkpoint so a no-op CPU restore cannot pass. */
				upd9002_core_step();
				upd9002_core_step();
				upd9002_core_step();
				if (CPU_IP != 0xc040 || CPU_AL != 0x1c || pcg88.ram[1][0x23f] != 0x01)
					problem = "M144A_N80_PCG_GUEST_PROGRESS";
				if (!problem) {
					upd9002_core_step();
					upd9002_core_step();
					upd9002_core_step();
					upd9002_core_step();
					if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc048 ||
					    pcg88.counter[1] != 0x1234 || pcg88.msb[1])
						problem = "M144A_N80_PCG_TIMER_PROGRESS";
				}
			}
			if (!problem) {
				iocore_out8(0x31, 2);
				iocore_out8(0x52, 0);
				iocore_out8(0x53, 0);
				iocore_out8(0x55, 7);
				iocore_out8(0x33, 0);
				iocore_out8(0x71, 1);
				ZeroMemory(&upd9002_iotrap, sizeof(upd9002_iotrap));
				pcg88_reset();
				if (statsave_load(path) != STATFLAG_SUCCESS ||
				    memcmp(&saved_bank, &memoryn80, sizeof(memoryn80)) ||
				    memoryn80_video[0] != 0x30 || memoryn80_video[1] != 7 ||
				    videova.palette[1] != 0x001f ||
				    upd9002_memoryread_va(0x16000) != (model == 2 ? memoryn80_srrom[0x8000] : 0x72))
					problem = "bank SAV restore and mapped byte";
				if (!problem && model == 2 &&
				    (fmboard_getintmask() != 0x80 || fmboardva.sintm != 0))
					problem = "M144A_N80_FM_SAV_RESTORE";
				v1v2_render_to(0, 0, 0xb002);
				scrndrawva_compose_begin();
				scrndrawva_compose_raster();
				if (!problem && vabitmap[0] != 0x03ff)
					problem = "M144A_N80_VIDEO_RESTORE";
				if (!problem && (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc03a ||
				                 CPU_AL != 0x12))
					problem = "M144A_N80_PCG_GUEST_CPU_STATE";
				if (!problem && (upd9002_iotrap.control != 2 || upd9002_iotrap.ranges[0] != 0 ||
				                 upd9002_iotrap.ranges[2] != 0x0f))
					problem = "M144A_N80_PCG_GUEST_TRAP_STATE";
				if (!problem && memcmp(&saved_pcg, &pcg88, sizeof(pcg88)))
					problem = "M144A_N80_PCG_PENDING_STATE";
			}
			if (!problem) {
				const BYTE *glyph;
				/* Resume the pending guest OUT without reloading its data,
				 * address or bank from the host. */
				upd9002_core_step();
				if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc03c)
					problem = "M144A_N80_PCG_GUEST_CONTINUATION";
				glyph = pcg88_glyph(0xc7);
				if (!problem && (pcg88.ram[0][0x23f] != 0x3c || pcg88.ram[1][0x23f] != 0x01 ||
				                 pcg88.ram[1][0x237] != 0x96 || !glyph || glyph[7] != 0x3c))
					problem = "M144A_N80_PCG_PENDING_CONTINUATION";
				upd9002_core_step(); /* LD A,1Ch */
				upd9002_core_step(); /* OUT (03h),A */
				if (!problem && CPU_IP != 0xc040)
					problem = "M144A_N80_PCG_GUEST_CONTINUATION";
				glyph = pcg88_glyph(0xc7);
				if (!problem && (!glyph || glyph[7] != 0x01))
					problem = "M144A_N80_PCG_PENDING_DISPLAY";
			}
			if (!problem) {
				upd9002_core_step(); /* LD A,12h */
				upd9002_core_step(); /* OUT (0Dh),A: pending high byte */
				if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc044 ||
				    pcg88.counter[0] != 10000 || pcg88.counter[1] != 0x1234 ||
				    pcg88.counter[2] != 0 || pcg88.msb[1])
					problem = "M144A_N80_PCG_TIMER_CONTINUATION";
				if (!problem) {
					upd9002_core_step(); /* LD A,C8h */
					upd9002_core_step(); /* OUT (02h),A: all three gates */
					if (CPU_COMPAT_MODE != UPD9002_COMPAT_UPD70008 || CPU_IP != 0xc048 ||
					    pcg88_frequency(0) != 3993600 / 10000 ||
					    pcg88_frequency(1) != 3993600 / 1234 ||
					    pcg88_frequency(2) != 3993600 / 65536)
						problem = "M144A_N80_PCG_TIMER_TONES";
				}
			}
			if (!problem) {
				BYTE *data = NULL;
				UINT size = 0, pos = 0, mutation;
				if (read_whole_file(path, &data, &size) != SUCCESS) {
					problem = "read bank SAV fixture";
				} else {
					for (pos = 0x30; pos + 16 <= size;
					     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
						if (!memcmp(data + pos, "N80BANK\0\0\0", 10))
							break;
					if (pos + 20 > size || LOADINTELDWORD(data + pos + 12) != 4)
						problem = "bank SAV section layout";
				}
				for (mutation = 0; mutation < 3 && !problem; mutation++) {
					const UINT offset = pos + 16 + (mutation == 2 ? 3 : 0);
					const BYTE original = data[offset];
					const UINT16 saved_ip = CPU_IP;
					if (statsave_check(path, error, sizeof(error)) != STATFLAG_SUCCESS) {
						problem = "bank negative fixture is not initially valid";
						break;
					}
					data[offset] = mutation == 0 ? 3 : mutation == 1 ? (BYTE)(3 - model) : 2;
					if (write_state_fixture(oldpath, data, size) != SUCCESS ||
					    statsave_check(oldpath, error, sizeof(error)) != STATFLAG_FAILURE ||
					    (error[strcspn(error, "\r\n")] = 0,
					     strcmp(error, "M144A_N80_BANK_STATE")) ||
					    statsave_load(oldpath) != STATFLAG_FAILURE || CPU_IP != saved_ip ||
					    memcmp(&saved_bank, &memoryn80, sizeof(memoryn80)))
						problem = "bank invalid state guard or live state mutation";
					data[offset] = original;
				}
				if (data)
					_MFREE(data);
			}
			if (!problem) {
				static const struct {
					size_t offset;
					UINT count;
					BYTE maximum;
				} fields[] = {{offsetof(_PCG88, bank), 2, 1},    {offsetof(_PCG88, display), 2, 1},
				              {offsetof(_PCG88, setbank), 1, 1}, {offsetof(_PCG88, sound_on), 3, 1},
				              {offsetof(_PCG88, rl), 3, 3},      {offsetof(_PCG88, mode), 3, 5},
				              {offsetof(_PCG88, msb), 3, 1},     {offsetof(_PCG88, bcd), 3, 1}};
				BYTE *data = NULL;
				UINT size = 0, pos, field, byte, mutation;
				_PCG88 before;
				const UINT16 before_ip = CPU_IP;
				const BYTE before_ram = mem[0x1c000];
				CopyMemory(&before, &pcg88, sizeof(before));
				{
					_PCG88 candidate;
					BYTE *bytes = (BYTE *)&candidate;
					UINT value;
					FillMemory(&candidate, sizeof(candidate), 0xff);
					for (field = 0; field < NELEMENTS(fields); field++)
						FillMemory(bytes + fields[field].offset, fields[field].count,
						           fields[field].maximum);
					if (pcg88_state_valid(NULL) || !pcg88_state_valid(&candidate))
						problem = "M144A_PCG_STATE_DOMAIN_FIXTURE";
					for (field = 0; field < NELEMENTS(fields) && !problem; field++) {
						for (byte = 0; byte < fields[field].count && !problem; byte++) {
							for (value = 0; value < 256 && !problem; value++) {
								bytes[fields[field].offset + byte] = (BYTE)value;
								if (!!pcg88_state_valid(&candidate) !=
								    (value <= fields[field].maximum))
									problem = "M144A_PCG_STATE_DOMAIN";
								bytes[fields[field].offset + byte] = fields[field].maximum;
							}
						}
					}
				}
				if (!problem && read_whole_file(path, &data, &size) != SUCCESS) {
					problem = "M144A_PCG_STATE_FIXTURE";
				} else if (!problem) {
					for (pos = 0x30; pos + 16 <= size;
					     pos += 16 + ((LOADINTELDWORD(data + pos + 12) + 15) & ~15U))
						if (!memcmp(data + pos, "PCG88\0\0\0\0\0", 10))
							break;
					if (pos + 16 + sizeof(pcg88) > size ||
					    LOADINTELDWORD(data + pos + 12) != sizeof(pcg88))
						problem = "M144A_PCG_STATE_FIXTURE";
					for (field = 0; field < NELEMENTS(fields) && !problem; field++) {
						for (byte = 0; byte < fields[field].count && !problem; byte++) {
							const size_t offset = pos + 16 + fields[field].offset + byte;
							const BYTE original = data[offset];
							for (mutation = 0; mutation < 2 && !problem; mutation++) {
								if (statsave_check(path, error, sizeof(error)) !=
								    STATFLAG_SUCCESS) {
									problem = "M144A_PCG_STATE_POSITIVE";
									break;
								}
								data[offset] = mutation ? 0xff : fields[field].maximum + 1;
								if (write_state_fixture(oldpath, data, size) != SUCCESS ||
								    statsave_check(oldpath, error, sizeof(error)) !=
								        STATFLAG_FAILURE ||
								    (error[strcspn(error, "\r\n")] = 0,
								     strcmp(error, "M144A_PCG_STATE")) ||
								    statsave_load(oldpath) != STATFLAG_FAILURE ||
								    CPU_IP != before_ip || mem[0x1c000] != before_ram ||
								    memcmp(&before, &pcg88, sizeof(before)) ||
								    memcmp(&saved_bank, &memoryn80, sizeof(memoryn80))) {
									fprintf(stderr,
									        "selftest: PCG state field=%u byte=%u mutation=%u\n",
									        field, byte, mutation);
									problem = "M144A_PCG_STATE_GUARD";
								}
								data[offset] = original;
							}
						}
					}
				}
				if (data)
					_MFREE(data);
			}
			if (!problem &&
			    (strip_statsave_section(path, oldpath, "N80BANK") != SUCCESS ||
			     statsave_load(oldpath) != STATFLAG_SUCCESS || memoryn80.model != model ||
			     memoryn80.port31 != 1 || memoryn80.port33 || memoryn80.port71 != 1))
				problem = "legacy state bank baseline";
		}
		if (!problem)
			problem = test_pcg_phase_sav(path, oldpath);
		if (!problem)
			problem = test_n80_startup_sav(path, oldpath);
		if (!problem)
			problem = test_n80_disp_sav(path, oldpath);
		if (!problem && model == 2) {
			/* Test-only fixture removal: the complete-font precedence was
			 * exercised above with a deliberately different fallback input. */
			selftest_delete_rom(dir, "font80sr.rom");
			romva_initialize();
			memoryva_88_mode = TRUE;
			iocore_out8(0x33, 0x90);
			if (!cgromva_n80sr_font_present || cgromva_ank8(0)[0] != 0xc3 ||
			    cgromva_n80sr_font[0] != fontmem[0x41000])
				problem = "M144A_N80_HIRA_FALLBACK";
			iocore_out8(0x33, 0x80);
			if (cgromva_ank8(0) != fontmem + 0x41000)
				problem = "M144A_N80_HIRA_FALLBACK_NORMAL";
		}
		selftest_delete_rom(dir, basic);
		selftest_delete_rom(dir, "e8.rom");
		selftest_delete_rom(dir, "n80_3.rom");
		selftest_delete_rom(dir, "font80sr.rom");
		selftest_delete_rom(dir, "fonthira.rom");
		selftest_delete_rom(dir, "font.rom");
#if defined(_WIN32)
		_rmdir(dir);
#else
		rmdir(dir);
#endif
	}
	file_delete(path);
	file_delete(oldpath);
#if defined(_WIN32)
	_rmdir(base);
	_rmdir(root);
#else
	rmdir(base);
	rmdir(root);
#endif
	milstr_ncpy(np2cfg.extra_machine, saved_machine, sizeof(np2cfg.extra_machine));
	np2cfg.boot_mode = saved_boot;
	file_cpyname(np2cfg.biospath, saved_biospath, sizeof(np2cfg.biospath));
	romva_machine_hook = saved_hook;
	romva_initialize();
	pccore_term();
	soundmng_deinitialize();
	np2cfg.pcg_enable = saved_pcg_enable;
	upd9002_iotrap = saved_pcg_trap;
	if (problem)
		return fail("N80 ROM banks", problem);
	fprintf(stderr, "selftest: N80 PCG pending-write SAV continuation 2 models ok\n");
	fprintf(stderr, "selftest: N80 guest PCG timer SAV continuation 2 models ok\n");
	fprintf(stderr, "selftest: PCG state domains 10240 and malformed SAV cases 80 ok\n");
	fprintf(stderr, "selftest: N80 boot switches 1024 cases and native/other/base guards ok\n");
	fprintf(
	    stderr,
	    "selftest: PCG phase SAV PCM continuation, 16 malformed states and legacy reset, 2 models ok\n");
	fprintf(stderr, "selftest: N80 production ROM banks and SAV round trips ok\n");
	return SUCCESS;
}

/* M115: PCG-8100/8800: character writes and ROM copies into the two banks,
 * the halves shown from PCG RAM, the 8253 counters and their tones (MSB-only
 * loads, BCD, short counts silent), the tone output, and nothing while the
 * PCG is disabled or outside 88 mode. */
/* Synthetic PCG -> attribute decoder -> colour/monochrome compositor contract.
 * No prepared text raster is injected: both colours and glyph pixels must
 * come from the production character path. */
static int test_n80_pcg_composition(void) {
	static const BYTE pattern[8] = {0x81, 0x42, 0x24, 0x18, 0xa5, 0x5a, 0xc3, 0x3c};
	static const BYTE codes[3] = {0x80, 0x00, 0x20};
	/* Independent expected indices: packed 00/01/10/11 pairs, or three
	 * planes A5h/3Ch/69h. Palette zero is deliberately nonblack, while
	 * index one is black: priority must depend on indices, not RGB. */
	static const BYTE packed[8] = {0, 0, 1, 1, 2, 2, 3, 3};
	static const BYTE planar[8] = {1, 4, 7, 2, 6, 3, 0, 5};
	/* Second page: A5h/93h/39h, with a different transparent position. */
	static const BYTE second_page[8] = {3, 0, 5, 6, 4, 1, 2, 7};
	static const WORD colors[8] = {0x001f, 0, 0x03ff, 0x03e0, 0xfc1f, 0xfc00, 0xffff, 0xffe0};
	const UINT8 saved_enable = np2cfg.pcg_enable;
	const BOOL saved_88 = memoryva_88_mode;
	const BOOL saved_machine = memoryva_pc8001;
	const _MEMORYN80 saved_bank = memoryn80;
	const BOOL saved_font_present = cgromva_n80sr_font_present;
	BYTE saved_font[3][8];
	const char *problem = NULL;
	unsigned test, r, x;
	BOOL scrn200;

	for (r = 0; r < NELEMENTS(codes); r++)
		CopyMemory(saved_font[r], cgromva_n80sr_font + 0x800 + codes[r] * 8, 8);
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	np2cfg.pcg_enable = 1;
	memoryva_88_mode = TRUE;
	memoryva_pc8001 = TRUE;
	pcg88_reset();
	cgromva_n80sr_font_present = TRUE;
	for (r = 0; r < NELEMENTS(codes); r++)
		FillMemory(cgromva_n80sr_font + 0x800 + codes[r] * 8, 8, 0xe7);
	ZeroMemory(grphmem, sizeof(grphmem));
	ZeroMemory(textmem, 0x8000);
	STOREINTELWORD(textmem + 0x08, 240);
	STOREINTELWORD(textmem + 0x0a, 0xf002);
	STOREINTELWORD(textmem + 0x10, 0x678c);
	STOREINTELWORD(textmem + 0x14, 400);
	STOREINTELWORD(textmem + 0x16, 656);
	STOREINTELWORD(textmem + 0x1a, 1008);
	textmem[0x63ca] = textmem[0x63cb] = 0x80;
	textmem[0x6418] = 0;
	textmem[0x6419] = 0xe8;
	textmem[0x641a] = 2;
	for (r = 2; r < 20; r++)
		textmem[0x6418 + r * 2] = 80;
	tsp.dspon = TRUE;
	tsp.texttable = 0;
	tsp.lineheight = 16;
	tsp.textmg = 0;
	tsp.emul_frame = 0;
	tsp.emul_chars = 80;
	tsp.emul_attrs = 20;
	tsp.emul_rows = 25;
	videova.txtmode = 0;

	for (test = 0; test < 196608 && !problem; test++) {
		const unsigned code_case = test >> 16;
		const BYTE code = codes[code_case];
		/* Each code has a separate SR 320-dot profile. Bits formerly
		 * selecting model/colour select front page/page-1 visibility there. */
		const BOOL paged = (test >> 15) & 1;
		const unsigned flags = test & 31;
		const BOOL blink = (test >> 5) & 1;
		const BOOL global = (test >> 6) & 1;
		const BOOL hidden = (test >> 7) & 1;
		const BOOL graphics = (test >> 8) & 1;
		const BOOL wide = (test >> 9) & 1;
		const unsigned model = paged ? 2 : 1 + ((test >> 10) & 1);
		const unsigned front_page = paged ? (test >> 10) & 1 : 0;
		const unsigned bank = (test >> 11) & 1;
		const BOOL color = paged || ((test >> 12) & 1);
		const BOOL page1_hidden = paged && ((test >> 12) & 1);
		const BOOL behind = (test >> 13) & 1;
		const BOOL graphic_hidden = (test >> 14) & 1;
		const BOOL reverse = ((flags & 4) != 0) != global;
		const BOOL secret = (flags & 1) || ((flags & 2) && blink);
		const BYTE invert = bank ? 0xff : 0;
		memoryn80.model = (UINT8)model;
		iocore_out8(0x31, color ? (model == 1 || paged ? 0x1c : 0x18) : 8);
		iocore_out8(0x33, model == 2 ? (0x90 | (behind ? 8 : 0) | (front_page << 2)) : 0);
		iocore_out8(0x52, 0);
		iocore_out8(0x53, hidden | (graphic_hidden ? 2 : 0) | (page1_hidden ? 4 : 0));
		for (r = 0; r < 8; r++)
			iocore_out8(0x54 + r, r ^ 1);
		iocore_out8(0x03, code < 0x80 ? (bank ? 0x13 : 0x02) : (bank ? 0x1c : 0x08));
		for (r = 0; r < 8; r++) {
			const unsigned address = (code & 0x7f) * 8 + r;
			iocore_out8(0x00, pattern[r] ^ invert);
			iocore_out8(0x01, address & 0xff);
			iocore_out8(0x02, 0x10 | (address >> 8));
		}
		textmem[0x63ca] = textmem[0x63cb] = code;
		textmem[0x641b] = (BYTE)((flags & 7) | ((flags & 24) << 1));
		tsp.blinkcnt2 = blink ? 8 : 0;
		tsp.syncparam[1] = global ? 8 : 0;
		videova.txtmode8 = wide ? 0 : 1;
		videova.palette[15] = 0xffff;
		for (r = 0; r < 16; r++) {
			const BYTE first = graphics ? (color && model == 1 ? 0x1b : 0xa5) : 0;
			const BYTE second = graphics && color && model == 2 ? 0x3c : 0;
			const BYTE third = graphics && color && model == 2 ? 0x69 : 0;
			if (paged) {
				grphmem[0x4000 + r * 40 + 1] = first;
				grphmem[0x14000 + r * 40 + 1] = second;
				grphmem[0x24000 + r * 40 + 1] = third;
				grphmem[0x6000 + r * 40 + 1] = graphics ? 0xa5 : 0;
				grphmem[0x16000 + r * 40 + 1] = graphics ? 0x93 : 0;
				grphmem[0x26000 + r * 40 + 1] = graphics ? 0x39 : 0;
			} else {
				grphmem[0x4000 + r * 80 + 2] = grphmem[0x4000 + r * 80 + 3] = first;
				grphmem[0x14000 + r * 80 + 2] = grphmem[0x14000 + r * 80 + 3] = second;
				grphmem[0x24000 + r * 80 + 2] = grphmem[0x24000 + r * 80 + 3] = third;
			}
		}
		v1v2_render_to(0, 0, 0xb002);
		tsp.emul = 0;
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		tsp.emul = 1;
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		scrndrawva_compose_begin();
		for (r = 0; r < 16 && !problem; r++) {
			const BOOL line = ((flags & 8) && r == 0) || ((flags & 16) && r == 15);
			if (r)
				makegrphva_raster();
			maketextva_raster();
			scrndrawva_compose_raster();
			for (x = 0; x < 16; x++) {
				const BOOL dot = graphics && !graphic_hidden && ((0xa5 >> (7 - x % 8)) & 1);
				const BOOL glyph =
				    ((pattern[r / 2] ^ invert) >> (7 - (x / (wide ? 2 : 1)) % 8)) & 1;
				const BOOL ink = line || (!secret && glyph);
				const BOOL lit = hidden ? dot : ((dot || ink) != reverse);
				WORD expected = lit ? 0xffff : 0;
				if (color) {
					unsigned index = graphics && !graphic_hidden
					                     ? (model == 1 ? packed[x % 8] : planar[x % 8])
					                     : 0;
					BOOL disabled = graphic_hidden;
					if (paged) {
						const unsigned page0 = graphics && !graphic_hidden ? planar[x / 2] : 0;
						const unsigned page1 = graphics && !page1_hidden ? second_page[x / 2] : 0;
						/* Select the visible front value, then the other page if zero. */
						index = front_page ? page1 : page0;
						if (!index)
							index = front_page ? page0 : page1;
						disabled = graphic_hidden && page1_hidden;
					}
					expected = disabled ? 0 : colors[index];
					if (!hidden && (ink != reverse) && !(model == 2 && behind && index))
						expected = 0xffff;
				}
				if (vabitmap[r * SURFACE_WIDTH + 16 + x] != expected) {
					fprintf(stderr, "selftest: N80 PCG case=%u raster=%u pixel=%u\n", test, r, x);
					if (code_case) {
						const BYTE *glyph_data = pcg88_glyph(code);
						fprintf(stderr, "selftest: PCG code=%02x selected=%u row=%02x\n", code,
						        glyph_data != NULL, glyph_data ? glyph_data[r / 2] : 0);
					}
					problem = code_case ? "M144A_N80_PCG_LOW_CODES"
					          : paged   ? "M144A_N80_PCG_PAGE_COMPOSITION"
					          : color   ? "M144A_N80_PCG_COLOR_COMPOSITION"
					                    : "M144A_N80_PCG_COMPOSITION";
					break;
				}
			}
		}
	}
	/* Consecutive frame starts, with no caller-forced text refresh after
	 * the first frame. A zero glyph must not put a live PCG row to sleep. */
	for (test = 0; test < 16 && !problem; test++) {
		static const BYTE expected_byte[9] = {0, 0x3c, 0x81, 0x81, 0x66, 0, 0x66, 0, 0x66};
		const BYTE code = (test & 4) ? 0x20 : 0;
		const BOOL wide = (test & 2) != 0;
		const BOOL graphics = (test & 8) != 0;
		unsigned frame;
		memoryn80.model = 1 + (test & 1);
		iocore_out8(0x31, graphics ? 0x1c : 0x14);
		iocore_out8(0x33, memoryn80.model == 2 ? 0x90 : 0);
		iocore_out8(0x52, 0);
		iocore_out8(0x53, 6);
		pcg88_reset();
		iocore_out8(0x03, 0x13); /* prepare bank 1; bank 0 remains zero */
		for (r = 0; r < 8; r++) {
			const unsigned address = code * 8 + r;
			iocore_out8(0x00, 0x81);
			iocore_out8(0x01, address & 0xff);
			iocore_out8(0x02, 0x10 | (address >> 8));
		}
		textmem[0x63ca] = textmem[0x63cb] = code;
		textmem[0x641b] = 0;
		tsp.blinkcnt2 = tsp.syncparam[1] = 0;
		videova.txtmode8 = wide ? 0 : 1;
		videova.palette[15] = 0xffff;
		tsp.emul = 0;
		textmem_dirty = tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		tsp.emul = 1;
		for (frame = 0; frame < 9 && !problem; frame++) {
			/* Bank 0 is always the write bank, even while bank 1 is shown. */
			if (frame == 0 || frame == 2 || (frame >= 4 && frame <= 6))
				iocore_out8(0x03, frame == 5 ? 0 : frame == 2 ? 0x03 : 0x02);
			if (frame == 7) {
				/* A complete counter and a pending low-byte load must survive. */
				iocore_out8(0x0f, 0x36);
				iocore_out8(0x0c, 0x34);
				iocore_out8(0x0c, 0x12);
				iocore_out8(0x0f, 0x76);
				iocore_out8(0x0d, 0x78);
			}
			if (frame >= 7) {
				_PCG88 before_toggle;
				CopyMemory(&before_toggle, &pcg88, sizeof(pcg88));
				/* The menu's configuration change must not reset the board. */
				pcg88_set_enabled(frame == 8);
				if (memcmp(&before_toggle, &pcg88, sizeof(pcg88))) {
					problem = "M144A_N80_PCG_CONFIG_PRESERVATION";
					break;
				}
				if (frame == 8) {
					iocore_out8(0x0d, 0x9a);
					if (pcg88.counter[0] != 0x1234 || pcg88.counter[1] != 0x9a78 || pcg88.msb[1]) {
						problem = "M144A_N80_PCG_CONFIG_TIMER_CONTINUATION";
						break;
					}
				}
			}
			if (frame == 1 || frame == 3) {
				for (r = 0; r < 8; r++) {
					const unsigned address = code * 8 + r;
					iocore_out8(0x00, frame == 1 ? 0x3c : 0x66);
					iocore_out8(0x01, address & 0xff);
					iocore_out8(0x02, 0x10 | (address >> 8));
				}
			}
			if (!frame)
				tsp_dirty = TRUE;
			v1v2_render_to(0, 0, graphics ? 0xb002 : 0x3002);
			maketextva_begin(&scrn200);
			scrndrawva_compose_begin();
			for (r = 0; r < 16 && !problem; r++) {
				if (r)
					makegrphva_raster();
				maketextva_raster();
				scrndrawva_compose_raster();
				for (x = 0; x < 16; x++) {
					const unsigned bit = 7 - (x / (wide ? 2 : 1)) % 8;
					const WORD expected = (expected_byte[frame] >> bit) & 1 ? 0xffff : 0;
					if (vabitmap[r * SURFACE_WIDTH + 16 + x] != expected) {
						fprintf(stderr, "selftest: PCG live profile=%u frame=%u row=%u x=%u\n",
						        test, frame, r, x);
						problem = frame >= 7 ? "M144A_N80_PCG_CONFIG_REFRESH"
						                     : "M144A_N80_PCG_LIVE_FRAME";
						break;
					}
				}
			}
		}
	}
	/* Graphics controls are sampled at subsequent raster calls. This is
	 * not a claim about the hardware's within-raster sampling cycle. */
	if (!problem) {
		memoryn80.model = 2;
		iocore_out8(0x31, 0x1c);
		iocore_out8(0x33, 0x90);
		iocore_out8(0x52, 0x30);
		iocore_out8(0x53, 1);
		iocore_out8(0x55, 1);
		iocore_out8(0x56, 2);
		for (r = 0; r < 16; r++) {
			grphmem[0x4000 + r * 40 + 1] = 0xff;
			grphmem[0x14000 + r * 40 + 1] = grphmem[0x24000 + r * 40 + 1] = 0;
			grphmem[0x6000 + r * 40 + 1] = grphmem[0x26000 + r * 40 + 1] = 0;
			grphmem[0x16000 + r * 40 + 1] = 0xff;
		}
		v1v2_render_to(0, 0, 0xb002);
		maketextva_begin(&scrn200);
		scrndrawva_compose_begin();
		for (r = 0; r < 16 && !problem; r++) {
			const WORD expected = r < 4    ? 0x001f
			                      : r < 6  ? 0x03e0
			                      : r < 8  ? 0xfc00
			                      : r < 12 ? 0x001f
			                               : 0xfc1f;
			if (r == 4)
				iocore_out8(0x33, 0x94);
			if (r == 6)
				iocore_out8(0x56, 4);
			if (r == 8)
				iocore_out8(0x53, 5);
			if (r == 10)
				iocore_out8(0x52, 0x50);
			if (r == 12)
				iocore_out8(0x53, 7);
			if (r)
				makegrphva_raster();
			maketextva_raster();
			scrndrawva_compose_raster();
			for (x = 0; x < 16; x++) {
				if (vabitmap[r * SURFACE_WIDTH + 16 + x] != expected) {
					problem = "M144A_N80_LIVE_RASTER_CONTROLS";
					break;
				}
			}
		}
	}
	pccore_term();
	soundmng_deinitialize();
	np2cfg.pcg_enable = saved_enable;
	memoryva_88_mode = saved_88;
	memoryva_pc8001 = saved_machine;
	memoryn80 = saved_bank;
	cgromva_n80sr_font_present = saved_font_present;
	for (r = 0; r < NELEMENTS(codes); r++)
		CopyMemory(cgromva_n80sr_font + 0x800 + codes[r] * 8, saved_font[r], 8);
	if (problem)
		return fail("N80 PCG composition", problem);
	fprintf(stderr, "selftest: N80 PCG composition 196608 cases ok\n");
	fprintf(stderr, "selftest: N80 PCG 144 frame starts and SR raster controls ok\n");
	return SUCCESS;
}

/* The independent uPD3301 text route: device-driven decode through the
 * text-DMA view, with a full-cell cursor and no CURDEF bridge. The guest
 * programs the device through its own ports. */
static int test_n80_text_composition(void) {
	const BOOL saved_88 = memoryva_88_mode, saved_machine = memoryva_pc8001;
	const _MEMORYN80 saved_bank = memoryn80;
	const WORD saved_grmode = videova.grmode;
	const UINT8 saved_txtmode = videova.txtmode;
	const UINT8 saved_pcg = np2cfg.pcg_enable;
	const int saved_crtmode = videova.crtmode;
	const char *problem = NULL;
	UINT width;
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memoryva_88_mode = memoryva_pc8001 = TRUE;
	memoryn80.model = 1;
	/* Earlier tests leave PCG/VA text state behind; the independent route
	 * must not observe it. */
	np2cfg.pcg_enable = 0;
	videova.txtmode = 0;
	/* The native-raster contract: pin the 15 kHz CRT so the 10-raster
	 * rows render one-to-one (the 24 kHz CRT doubles the compose height). */
	videova.crtmode = 0;
	ZeroMemory(textmem, sizeof(textmem));
	videova.grmode = 0x3000;
	videova.palette[15] = 0x1111;
	grph0_noraster = TRUE;
	scrndrawva_set_layer_enabled(VAEG_VA_LAYER_TEXT, TRUE);
	scrndrawva_set_layer_enabled(VAEG_VA_LAYER_SPRITE, TRUE);
	for (width = 0; width < 2 && !problem; width++) {
		/* Program the device as the guest would: RESET with 80 columns, 20
		 * rows, 10 scanlines (the PC-8001 family 15 kHz geometry),
		 * nontransparent mode, START, DMA on, cursor to cell 0 of row 0, and
		 * nine frames so the cursor phase is on. */
		UINT i;
		iocore_out8(0x51, 0x00);
		iocore_out8(0x50, 0x4e);
		iocore_out8(0x50, 0x13);
		iocore_out8(0x50, 0x69);
		iocore_out8(0x50, 0x13);
		iocore_out8(0x50, 0x34);
		iocore_out8(0x51, 0x20);
		iocore_out8(0x68, 0x84);
		iocore_out8(0x30, width ? 0x00 : 0x01);
		iocore_out8(0x51, 0x81);
		iocore_out8(0x50, 0x00);
		iocore_out8(0x50, 0x00);
		for (i = 0; i < 9; i++) {
			upd3301_frame_boundary(&n80_crtc);
		}
		for (i = 0; i < 80; i++) {
			mem[0xf300 + i] = 0x20;
		}
		if (!problem) {
			BOOL scrn200;
			maketextva_begin(&scrn200);
			/* Exactly the 10 rasters of text row 0: the cursor row must be
			 * the last rasterized scanline. */
			for (i = 0; i < 10; i++) {
				maketextva_raster();
			}
			/* The cursor reverses its whole cell: the eight (80-column) or
			 * sixteen (40-column, widened) pixels of cell 0 are uniform
			 * foreground while the neighbouring space stays background. */
			const unsigned cell = 16;
			const unsigned span = width ? 16 : 8;
			for (i = 0; i < span; i++) {
				if (textraster[cell + i] != 15) {
					problem = "M144A_N80_TEXT_CURSOR_CELL";
					break;
				}
			}
			if (!problem && (textraster[0] || textraster[cell + span]))
				problem = "M144A_N80_TEXT_CURSOR_CELL";
		}
	}
	/* The CURDEF bridge is gone: no device, no cursor raster. */
	if (!problem) {
		makesprva_begin();
		makesprva_raster();
	}
	pccore_term();
	soundmng_deinitialize();
	memoryva_88_mode = saved_88;
	memoryva_pc8001 = saved_machine;
	memoryn80 = saved_bank;
	videova.grmode = saved_grmode;
	videova.txtmode = saved_txtmode;
	videova.crtmode = saved_crtmode;
	np2cfg.pcg_enable = saved_pcg;
	if (problem)
		return fail("N80 text composition", problem);
	fprintf(stderr, "selftest: N80 text composition full-cell cursor PASS\n");
	return SUCCESS;
}

/* M203: a PC-8801 at S shows text from main RAM (DMA at C000h): a frame
 * with nothing visible must not stop the drawing of the next one, although
 * the CPU's main-RAM writes do not mark the text memory dirty. */
static BOOL n88_main_text_lit(void) {
	BOOL scrn200;
	UINT i, x;

	maketextva_begin(&scrn200);
	for (i = 0; i < 20; i++) {
		maketextva_raster();
		for (x = 0; x < 8; x++) {
			if (textraster[x]) {
				return TRUE;
			}
		}
	}
	return FALSE;
}

static int test_n88_main_text_after_blank(void) {
	const BOOL saved_88 = memoryva_88_mode, saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_a = sysportva.a;
	const WORD saved_grmode = videova.grmode;
	const UINT8 saved_txtmode = videova.txtmode;
	const UINT8 saved_pcg = np2cfg.pcg_enable;
	const int saved_crtmode = videova.crtmode;
	const char *problem = NULL;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	sysportva.a = (UINT8)(sysportva.a & ~0x20); /* S */
	np2cfg.pcg_enable = 0;
	videova.txtmode = 0;
	videova.crtmode = 0;
	videova.grmode = 0x3000;
	videova.palette[15] = 0x1111;
	/* As the LSX-Dodgers INIT at 15 kHz: RESET with 80 columns, 25 rows,
	 * colour attributes; DMA from C000h; START. */
	iocore_out8(0x51, 0x00);
	iocore_out8(0x68, 0xa0);
	iocore_out8(0x64, 0x00);
	iocore_out8(0x64, 0xc0);
	iocore_out8(0x50, 0xce);
	iocore_out8(0x50, 0x98);
	iocore_out8(0x50, 0x6f);
	iocore_out8(0x50, 0x58);
	iocore_out8(0x50, 0x53);
	iocore_out8(0x51, 0x43);
	iocore_out8(0x68, 0xe4);
	iocore_out8(0x51, 0x20);
	iocore_out8(0x30, 0x01);
	for (i = 0; i < 120; i++) {
		upd9002_mainram_write(0x1c000 + i, i < 80 ? 0x20 : (i & 1) ? 0xe8 : 0x80);
	}
	upd3301_frame_boundary(&n80_crtc);
	if (n88_main_text_lit()) {
		problem = "M203_N88_BLANK_FIXTURE";
	}
	/* Semigraphics need no character ROM: FFh lights the whole cell. */
	upd9002_mainram_write(0x1c000, 0xff);
	upd9002_mainram_write(0x1c000 + 80, 0x00); /* from column 0: */
	upd9002_mainram_write(0x1c000 + 81, 0xf8); /* white semigraphics */
	upd3301_frame_boundary(&n80_crtc);
	if (!problem && !n88_main_text_lit()) {
		problem = "M203_N88_TEXT_AFTER_BLANK";
	}
	/* M213: the row heights at 24 kHz, and the DMA source of V1H and V2. */
	videova.crtmode = 1;
	n80_crtc.reset[1] = 0x98;
	n80_crtc.reset[2] = 0x67; /* 25 rows of 8 lines */
	if (!problem && !n80_crtc_lines_doubled()) {
		problem = "M213_N88_200_LINES";
	}
	n80_crtc.reset[1] = 0x9f;
	n80_crtc.reset[2] = 0x6b; /* 32 rows of 12 lines */
	if (!problem && n80_crtc_lines_doubled()) {
		problem = "M213_N88_384_LINES";
	}
	textmem[0x6123] = 0x5a;
	upd9002_mainram_write(0x1d123, 0xa5);
	if (!problem && n80_crtc_memory()->peek(NULL, 0xd123) != 0xa5) {
		problem = "M213_N88_V1S_DMA_SOURCE";
	}
	sysportva.a = (UINT8)(sysportva.a | 0x20); /* H */
	if (!problem && n80_crtc_memory()->peek(NULL, 0xd123) != 0x5a) {
		problem = "M213_N88_V2_DMA_SOURCE";
	}
	pccore_term();
	soundmng_deinitialize();
	memoryva_88_mode = saved_88;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	sysportva.a = saved_a;
	videova.grmode = saved_grmode;
	videova.txtmode = saved_txtmode;
	videova.crtmode = saved_crtmode;
	np2cfg.pcg_enable = saved_pcg;
	if (problem)
		return fail("N88 main-RAM text after a blank frame", problem);
	return SUCCESS;
}

static int test_pcg88(void) {
	const UINT8 saved_enable = np2cfg.pcg_enable;
	const BOOL saved_88 = memoryva_88_mode;
	const UINT32 saved_rate = soundcfg.rate;
	const BYTE saved_rom = fontmem[0x41000 + 0x400];
	SINT32 pcm[2 * 64];
	const BYTE *g;
	const char *problem = NULL;
	UINT i;
	BOOL sound;
	BOOL edge;

	/* a live machine of its own: earlier tests end with pccore_term() */
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	fontmem[0x41000 + 0x400] = 0x3c;
	np2cfg.pcg_enable = 1;
	memoryva_88_mode = TRUE;
	pcg88_reset();
	pcg88_initfont();
	if ((pcg88.ram[0][0] != 0x3c) || (pcg88.ram[1][0] != 0x3c)) {
		problem = "banks start as the ROM's codes 80h-FFh";
	}
	if (problem == NULL) {
		iocore_out8(0x00, 0x5a);
		iocore_out8(0x01, 0x08);
		iocore_out8(0x02, 0x10);
		g = pcg88_glyph(0x81);
		if ((pcg88.ram[0][8] != 0x5a) || (g == NULL) || (g[0] != 0x5a) ||
		    (pcg88_glyph(0x01) != NULL)) {
			problem = "character write and the upper half shown";
		}
		/* M115a (as QUASI88): with bit 12 set, writes to 00h and 01h do not
		 * store; the next write to 02h does. */
		iocore_out8(0x00, 0x66);
		iocore_out8(0x01, 0x0a);
		if ((problem == NULL) && ((pcg88.ram[0][8] != 0x5a) || (pcg88.ram[0][10] == 0x66))) {
			problem = "store by a write to port 00h or 01h";
		}
		iocore_out8(0x02, 0x10);
		if ((problem == NULL) && (pcg88.ram[0][10] != 0x66)) {
			problem = "store by a write to port 02h";
		}
		iocore_out8(0x02, 0x00); /* write bit clear: no write */
		iocore_out8(0x01, 0x09);
		iocore_out8(0x00, 0x99);
		if ((problem == NULL) && (pcg88.ram[0][9] == 0x99)) {
			problem = "write without address bit 12";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x03, 0x12); /* lower half from bank 0, write bank 1 */
		pcg88.ram[0][0] = 0x77;
		pcg88.ram[1][0] = 0x00;
		iocore_out8(0x01, 0x00);
		iocore_out8(0x02, 0x30); /* copy the ROM */
		g = pcg88_glyph(0x00);
		if ((pcg88.ram[1][0] != 0x3c) || (g == NULL) || (g[0] != 0x77) ||
		    (pcg88_glyph(0x80) != NULL)) {
			problem = "bank select, ROM copy and port 03h";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x0f, 0x36); /* counter 0, LSB then MSB */
		iocore_out8(0x0c, 0xe8);
		iocore_out8(0x0c, 0x03);
		iocore_out8(0x0f, 0x66); /* counter 1, MSB only */
		iocore_out8(0x0d, 0x10);
		iocore_out8(0x0f, 0xb7); /* counter 2, LSB then MSB, BCD 2000 */
		iocore_out8(0x0e, 0x00);
		iocore_out8(0x0e, 0x20);
		if (pcg88_frequency(0) != 0) {
			problem = "tone before its enable bit";
		}
		iocore_out8(0x02, 0xc8);
		if ((problem == NULL) &&
		    ((pcg88_frequency(0) != 3993600 / 1000) || (pcg88_frequency(1) != 3993600 / 0x1000) ||
		     (pcg88_frequency(2) != 3993600 / 2000))) {
			problem = "8253 counts and tones";
		}
		iocore_out8(0x0f, 0x76); /* counter 1: 266 silent, 267 sounds */
		iocore_out8(0x0d, 0x0a);
		iocore_out8(0x0d, 0x01);
		if ((problem == NULL) && (pcg88_frequency(1) != 0)) {
			problem = "a count of 266 is silent";
		}
		iocore_out8(0x0d, 0x0b);
		iocore_out8(0x0d, 0x01);
		if ((problem == NULL) && (pcg88_frequency(1) != 3993600 / 267)) {
			problem = "a count of 267 sounds";
		}
		iocore_out8(0x0f, 0x34); /* counter 0 in mode 2: no tone */
		if ((problem == NULL) && (pcg88_frequency(0) != 0)) {
			problem = "a counter outside mode 3 is silent";
		}
		iocore_out8(0x0f, 0x36);
	}
	if (problem == NULL) {
		soundcfg.rate = 44100;
		pcg88_setvol(64);
		ZeroMemory(pcm, sizeof(pcm));
		iocore_out8(0x02, 0x40); /* counter 1 alone, 267: near 15 kHz */
		pcg88_getpcm(NULL, pcm, 64);
		sound = FALSE;
		edge = FALSE;
		for (i = 0; i < NELEMENTS(pcm); i++) {
			sound = sound || (pcm[i] != 0);
			/* band-limited edges: samples between the two levels */
			edge = edge || ((pcm[i] != 0) && (pcm[i] != 64 * 32) && (pcm[i] != -64 * 32));
		}
		if (!sound || !edge) {
			problem = "band-limited tone output";
		}
	}
	if (problem == NULL) {
		static const BYTE gates[3] = {0x08, 0x40, 0x80};
		UINT channel, decimal, bcd;
		/* The 8253 zero reload denotes the modulus: 65536 in binary,
		 * 10000 in four-digit BCD. Preserve the existing short-count mute. */
		for (channel = 0; channel < 3 && !problem; channel++) {
			iocore_out8(0x02, gates[channel]);
			iocore_out8(0x0f, (channel << 6) | 0x36);
			iocore_out8(0x0c + channel, 0);
			iocore_out8(0x0c + channel, 0);
			if (pcg88_frequency(channel) != 3993600 / 65536)
				problem = "M144A_PCG_BINARY_ZERO";
			for (decimal = 0; decimal < 10000 && !problem; decimal++) {
				const UINT divisor = decimal ? decimal : 10000;
				const UINT expected = divisor > 266 ? 3993600 / divisor : 0;
				const UINT packed = ((decimal / 1000) << 12) | (((decimal / 100) % 10) << 8) |
				                    (((decimal / 10) % 10) << 4) | (decimal % 10);
				for (bcd = 0; bcd < 2 && !problem; bcd++) {
					const UINT raw = bcd ? packed : divisor;
					iocore_out8(0x0f, (channel << 6) | 0x36 | bcd);
					iocore_out8(0x0c + channel, raw & 0xff);
					iocore_out8(0x0c + channel, raw >> 8);
					if (pcg88.counter[channel] != raw || pcg88_frequency(channel) != expected) {
						fprintf(
						    stderr,
						    "selftest: PCG count channel=%u decimal=%u bcd=%u got=%u expected=%u\n",
						    channel, decimal, bcd, pcg88_frequency(channel), expected);
						problem = "M144A_PCG_COUNT_ENCODING";
					}
				}
			}
		}
		/* Check the actual generator as well as its integer-Hz query. */
		soundcfg.rate = 44100;
		pcg88_setvol(64);
		for (channel = 0; channel < 3 && !problem; channel++) {
			SINT32 reference[2 * 1024], actual[2 * 1024];
			BOOL audible = FALSE;
			for (bcd = 0; bcd < 2; bcd++) {
				SINT32 *samples = bcd ? actual : reference;
				iocore_out8(0x02, 0);
				iocore_out8(0x0f, (channel << 6) | 0x36 | bcd);
				iocore_out8(0x0c + channel, bcd ? 0 : 0x10);
				iocore_out8(0x0c + channel, bcd ? 0 : 0x27);
				iocore_out8(0x02, gates[channel]);
				ZeroMemory(samples, sizeof(reference));
				pcg88_getpcm(NULL, samples, 1024);
			}
			for (i = 0; i < NELEMENTS(reference); i++)
				audible = audible || reference[i] != 0;
			/* Exact integer phase predicts the sign of an even mode-3
			 * waveform. No noninitial sample in this window hits an edge. */
			for (i = 1; i < 1024 && !problem; i++) {
				const UINT64 phase = ((UINT64)i * 3993600) % 441000000;
				if (!reference[2 * i] || (reference[2 * i] > 0) != (phase < 220500000) ||
				    reference[2 * i] != reference[2 * i + 1])
					problem = "M144A_PCG_PCM_PERIOD";
			}
			if (!problem && (!audible || memcmp(reference, actual, sizeof(reference))))
				problem = "M144A_PCG_BCD_ZERO_PCM";
		}
		if (!problem)
			fprintf(stderr,
			        "selftest: PCG counter encodings 60003 and zero-reload PCM 3 channels ok\n");
	}
	if (problem == NULL) {
		np2cfg.pcg_enable = 0;
		iocore_out8(0x00, 0x11);
		iocore_out8(0x01, 0x08);
		iocore_out8(0x02, 0x10);
		if ((pcg88.ram[1][8] == 0x11) || (pcg88_glyph(0x81) != NULL) || (pcg88_frequency(0) != 0)) {
			problem = "PCG disabled";
		}
		np2cfg.pcg_enable = 1;
		memoryva_88_mode = FALSE;
		if ((problem == NULL) && ((pcg88_glyph(0x81) != NULL) || (pcg88_frequency(0) != 0))) {
			problem = "PCG outside 88 mode";
		}
	}
	np2cfg.pcg_enable = saved_enable;
	memoryva_88_mode = saved_88;
	soundcfg.rate = saved_rate;
	pcg88_setvol(np2cfg.pcg_vol);
	fontmem[0x41000 + 0x400] = saved_rom;
	pcg88_reset();
	pcg88_initfont();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("PCG-8100/8800", problem));
	}
	fprintf(stderr, "selftest: PCG-8100/8800 ok\n");
	return (SUCCESS);
}

/* M117: TSP attribute modes. Modes 4 and 5 read bit 7 as blink, bits 6-4
 * as background and 3-0 as foreground; mode 5 adds the line for foreground
 * 1/9; with F0h modes 6 and 7 are grey without blinking; mode 2 takes
 * shape bits and mode 3 colour/shape records (PC-88VA2 TSPMODE); modes 0
 * and 1 are unchanged. The cursor needs DSPON. */
static int test_tsp_attribute_modes(void) {
	BYTE bg;
	BYTE fg;
	BYTE flags;
	const char *problem = NULL;

	maketextva_decode_attr(4, 0xf0, 0, &bg, &fg, &flags);
	if ((bg != 7) || (fg != 0) || !(flags & 0x02)) {
		problem = "mode 4 blink, background and foreground";
	}
	maketextva_decode_attr(4, 0x35, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 3) || (fg != 5) || (flags != 0))) {
		problem = "mode 4 without blink";
	}
	maketextva_decode_attr(5, 0x09, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((fg != 9) || !(flags & 0x08) || (flags & 0x02))) {
		problem = "mode 5 horizontal line for foreground 9";
	}
	maketextva_decode_attr(5, 0x82, 0, &bg, &fg, &flags);
	if ((problem == NULL) && (!(flags & 0x02) || (flags & 0x08))) {
		problem = "mode 5 blink without the line";
	}
	maketextva_decode_attr(6, 0xf0, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 0x0f) || (flags & 0x02))) {
		problem = "mode 6 grey background without blink";
	}
	maketextva_decode_attr(2, 0x70, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 0) || (fg != 7) || (flags != 0x70))) {
		problem = "mode 2 DWID, underline and line from 70h";
	}
	maketextva_decode_attr(2, 0x8f, 0, &bg, &fg, &flags);
	if ((problem == NULL) && (flags != 0x87)) {
		problem = "mode 2 DWIDC, reverse, blink and secret without bit 3";
	}
	maketextva_decode_reset();
	maketextva_decode_attr(3, 0x70, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((fg != 0) || (bg != 0) || (flags != 0x70))) {
		problem = "mode 3 shape record alone stays black";
	}
	maketextva_decode_attr(3, 0xab, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((fg != 0x0a) || (bg != 3) || (flags != 0x70))) {
		problem = "mode 3 colour record keeps the shape";
	}
	maketextva_decode_reset();
	maketextva_decode_attr(7, 0xf0, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 0x0f) || (flags & 0x02))) {
		problem = "mode 7 grey background without blink";
	}
	maketextva_decode_attr(0, 0xf0, 0, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 0x0f) || (fg != 0) || (flags != 0))) {
		problem = "mode 0 unchanged";
	}
	maketextva_decode_attr(1, 0xf2, 3, &bg, &fg, &flags);
	if ((problem == NULL) && ((bg != 3) || (fg != 0x0f) || (flags != 0x02))) {
		problem = "mode 1 unchanged";
	}
	{
		/* the CURDEF cursor needs the text display (DSPON): SYNC alone
		 * leaves it hidden, as on the hardware with a commercial game */
		const UINT8 saved_ce = tsp.ce;
		const BOOL saved_dspon = tsp.dspon;

		tsp.ce = 1;
		tsp.dspon = FALSE;
		if ((problem == NULL) && makesprva_cursor_shown()) {
			problem = "cursor shown without DSPON";
		}
		tsp.dspon = TRUE;
		if ((problem == NULL) && !makesprva_cursor_shown()) {
			problem = "cursor hidden with CE and DSPON";
		}
		tsp.ce = saved_ce;
		tsp.dspon = saved_dspon;
	}
	if (problem != NULL) {
		return (fail("TSP attribute modes", problem));
	}
	fprintf(stderr, "selftest: TSP attribute modes ok\n");
	return (SUCCESS);
}

/* M174: TD2_Auto forces the setup menu's 2TD drive count (B1FC7h bits
 * 2-1) and the checksum; off, or without the BIOS signature, the record is
 * left alone. */
static int test_td2_bios_sync(void) {
	const UINT8 saved_auto = np2cfg.td2_auto;
	BYTE saved_record[16];
	BYTE before[16];
	const char *problem = NULL;
	UINT automatic, valid, stored, drives, i;

	memcpy(saved_record, backupmem + 0x1fc0, sizeof(saved_record));
	for (automatic = 0; automatic < 2; automatic++) {
		np2cfg.td2_auto = (UINT8)automatic;
		for (valid = 0; valid < 2; valid++) {
			for (stored = 0; stored < 3; stored++) {
				for (drives = 0; drives < 4; drives++) {
					BYTE sum = 0;
					memset(backupmem + 0x1fc0, 0, sizeof(before));
					backupmem[0x1fc6] = 0x79;
					backupmem[0x1fc7] = (BYTE)(0xa1 | (stored << 1));
					if (valid) {
						backupmem[0x1fc8] = 0x4b;
						backupmem[0x1fc9] = 0x5a;
						backupmem[0x1fca] = 0x4d;
					}
					memcpy(before, backupmem + 0x1fc0, sizeof(before));
					bkupmemva_sync_td2(drives);
					if (!automatic || !valid) {
						if (memcmp(before, backupmem + 0x1fc0, sizeof(before))) {
							problem = automatic ? "changed a record without the BIOS signature"
							                    : "changed the setup value with TD2_Auto off";
							goto done;
						}
						if (bkupmemva_get_td2() != (valid ? (int)stored : -1)) {
							problem = "getter disagrees with the stored drive count";
							goto done;
						}
						continue;
					}
					for (i = 0; i < 8; i++) {
						sum = (BYTE)(sum + backupmem[0x1fc0 + i]);
					}
					if ((bkupmemva_get_td2() != (int)((drives > 2) ? 2 : drives)) ||
					    ((backupmem[0x1fc7] & ~0x06) != 0xa1) ||
					    (backupmem[0x1fcd] != (BYTE)(sum + 0x80))) {
						problem = "forced drive count, other bits or checksum wrong";
						goto done;
					}
				}
			}
		}
	}
done:
	memcpy(backupmem + 0x1fc0, saved_record, sizeof(saved_record));
	np2cfg.td2_auto = saved_auto;
	if (problem != NULL) {
		return fail("2TD BIOS drive count", problem);
	}
	fprintf(stderr, "selftest: 2TD BIOS drive count ok\n");
	return SUCCESS;
}

/* M103h/M131: the V1/V2 memory switch, checksum and VA H/S identification. */
static int test_88speed_identification(void) {
	const NP2CFG saved_cfg = np2cfg;
	const _SYSPORTVA saved_port = sysportva;
	const UINT8 saved_88 = memoryva_88_mode;
	const UINT8 saved_31 = memoryva_88_port31;
	BYTE saved_record[16];
	BYTE before[16];
	const char *problem = NULL;
	UINT model, automatic, valid, v1, standard, repeat, i;

	/* The preceding ROM-port fixture terminates its core/I/O table. Own a
	 * fresh table before binding ports, rather than using its freed map. */
	iocore_create();
	if (iocore_build() != SUCCESS) {
		iocore_destroy();
		return fail("88 speed identification", "I/O fixture allocation failed");
	}
	memcpy(saved_record, backupmem + 0x1fc0, sizeof(saved_record));
	for (model = 0; model < 2; model++) {
		milstr_ncpy(np2cfg.model, model ? str_VA2 : str_VA1, sizeof(np2cfg.model));
		for (automatic = 0; automatic < 2; automatic++) {
			np2cfg.main_ram_auto = (BYTE)automatic;
			for (valid = 0; valid < 3; valid++) {
				for (v1 = 0; v1 < 2; v1++) {
					/* H -> S -> H, starting with a stale opposite latch. */
					for (repeat = 0; repeat < 3; repeat++) {
						BYTE sum = 0;
						standard = repeat == 1;
						np2cfg.v1v2_standard = (BYTE)standard;
						memset(backupmem + 0x1fc0, 0, sizeof(before));
						backupmem[0x1fc5] = (BYTE)(0x34 | v1 | (standard ? 2 : 0));
						backupmem[0x1fc6] = v1 ? 0xf9 : 0x79;
						if (valid) {
							backupmem[0x1fc8] = 0x4b;
							backupmem[0x1fc9] = 0x5a;
							backupmem[0x1fca] = valid == 1 ? 0x4d : 0x00;
						}
						memcpy(before, backupmem + 0x1fc0, sizeof(before));
						bkupmemva_sync_88speed(standard);
						if (valid != 1) {
							if (memcmp(before, backupmem + 0x1fc0, sizeof(before))) {
								problem = "H/S manufactured or changed an invalid BIOS record";
								goto done;
							}
						} else {
							for (i = 0; i < 8; i++) {
								sum = (BYTE)(sum + backupmem[0x1fc0 + i]);
							}
							if (((backupmem[0x1fc5] & 2) != (standard ? 0 : 2)) ||
							    ((backupmem[0x1fc5] & ~2) != (before[5] & ~2)) ||
							    (backupmem[0x1fc6] != before[6]) ||
							    (backupmem[0x1fcd] != (BYTE)(sum + (v1 ? 0 : 0x80)))) {
								problem = "H/S damaged valid BIOS fields or checksum";
								goto done;
							}
						}
						sysportva.a = (BYTE)(0xc5 | (standard ? 0x20 : 0));
						systemportva_reset();
						if (((sysportva.a & 0x20) != (standard ? 0 : 0x20)) ||
						    ((sysportva.a & ~0x20) != 0xc5)) {
							problem = "VA reset retained stale H/S or damaged unrelated input bits";
							goto done;
						}
						/* VA2 firmware writes a default S record on its first boot.
						 * Its mode output must not undo the selected H/S input. */
						if (model) {
							systemportva_bind();
							iocore_out8(0x1c6, 0x04 | v1);
							if ((iocore_inp8(0x1c9) & 0x20) != (standard ? 0 : 0x20)) {
								problem = "VA2 first-boot defaults overrode selected H/S";
								goto done;
							}
						}
					}
				}
			}
		}
	}
	/* Original-VA manual-RAM first boot: firmware creates its default
	 * signature after reset and never writes 1C6h. Reconcile that new record
	 * on 88 entry, but do not change it for native V3 BRKEM. */
	for (standard = 0; standard < 2; standard++) {
		np2cfg.v1v2_standard = (BYTE)standard;
		np2cfg.boot_mode = BOOTMODE_V1V2;
		systemportva_reset();
		memctrlva_nmode_reset();
		memset(backupmem + 0x1fc0, 0, sizeof(before));
		backupmem[0x1fc5] = 0x04;
		backupmem[0x1fc6] = 0x79;
		backupmem[0x1fc8] = 0x4b;
		backupmem[0x1fc9] = 0x5a;
		backupmem[0x1fca] = 0x4d;
		memoryva_88_mode = 0;
		memctrlva_nmode_compat_entry();
		if (backupmem[0x1fc5] != 0x04) {
			problem = "V3 BRKEM reconciled an 88-mode BIOS record";
			goto done;
		}
		memoryva_88_mode = 1;
		memctrlva_nmode_compat_entry();
		if ((backupmem[0x1fc5] & 2) != (standard ? 0 : 2)) {
			problem = "original-VA first boot left the new BIOS record at the wrong H/S";
			goto done;
		}
	}
	/* Bind after state loading must retain the restored latch, not replace
	 * it with a different pending reset selection. */
	for (standard = 0; standard < 2; standard++) {
		np2cfg.v1v2_standard = (BYTE)!standard;
		sysportva.a = (BYTE)(0xc5 | (standard ? 0 : 0x20));
		systemportva_bind();
		if ((iocore_inp8(0x1c9) & 0x20) != (standard ? 0 : 0x20)) {
			problem = "binding replaced a restored H/S latch with a pending selection";
			break;
		}
	}
done:
	np2cfg = saved_cfg;
	sysportva = saved_port;
	memcpy(backupmem + 0x1fc0, saved_record, sizeof(saved_record));
	memctrlva_nmode_reset();
	memoryva_88_mode = saved_88;
	memoryva_88_port31 = saved_31;
	systemportva_bind();
	iocore_destroy();
	if (problem != NULL) {
		return fail("88 speed identification", problem);
	}
	fprintf(stderr, "selftest: 88 speed identification matrix ok\n");
	return SUCCESS;
}

static int test_v1v2_memory_switch(void) {
	const char *problem;
	UINT8 sum;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	/* Record as the ROM leaves it after a V2 boot: B1FC6h bit 7 clear. */
	backupmem[0x1fc0] = 0x00;
	backupmem[0x1fc1] = 0x00;
	backupmem[0x1fc2] = 0xdb;
	backupmem[0x1fc3] = 0x02;
	backupmem[0x1fc4] = 0x64;
	backupmem[0x1fc5] = 0x04;
	backupmem[0x1fc6] = 0x79;
	backupmem[0x1fc7] = 0x0a;
	bkupmemva_set_88v1(TRUE);
	sum = 0;
	for (i = 0; i < 8; i++) {
		sum = (UINT8)(sum + backupmem[0x1fc0 + i]);
	}
	/* The ROM sums the record with B1FC6h bit 7 set (F000:23B7). */
	if ((backupmem[0x1fc5] != 0x05) || !bkupmemva_get_88v1() ||
	    (backupmem[0x1fcd] != (UINT8)(sum + 0x80))) {
		problem = "V1 selection or the ROM-rule checksum";
	}
	if (problem == NULL) {
		bkupmemva_set_88v1(FALSE);
		if ((backupmem[0x1fc5] != 0x04) || bkupmemva_get_88v1()) {
			problem = "V2 selection";
		}
	}
	/* Port 150h starts from the selection at reset (the original VA's ROM
	 * reads it without writing 1C6h). */
	if (problem == NULL) {
		bkupmemva_set_88v1(TRUE);
		pccore_reset();
		if (iocore_inp8(0x150) != 0xfe) {
			problem = "port 150h did not report V1 after reset";
		}
		bkupmemva_set_88v1(FALSE);
		pccore_reset();
		if ((problem == NULL) && (iocore_inp8(0x150) != 0xfd)) {
			problem = "port 150h did not report V2 after reset";
		}
	}
	/* M131 hardware: IN 31h is F9h in V1 and 79h in V2, including S.
	 * The selected H/S preference must not mask the memory-switch readback. */
	if (problem == NULL) {
		UINT v1, standard, compat;

		for (v1 = 0; v1 < 2; v1++) {
			const BYTE expected = (BYTE)(0x79 | (v1 << 7));

			backupmem[0x1fc6] = expected;
			for (standard = 0; standard < 2; standard++) {
				np2cfg.v1v2_standard = (UINT8)standard;
				for (compat = 0; compat < 2; compat++) {
					iocore_out8(0x153, compat ? 0x01 : 0x41);
					if ((problem == NULL) &&
					    ((iocore_inp8(0x031) != expected) || (backupmem[0x1fc6] != expected))) {
						problem = "H/S changed VA IN 31h or its memory switch";
					}
				}
			}
		}
		backupmem[0x1fc6] = 0x79;
		np2cfg.v1v2_standard = 0;
	}
	/* M203 PC-8801MA hardware: IN 31h bit 6 reports H (V1H F9h, V1S B9h)
	 * without changing the stored switch; the VA keeps it at S. */
	if (problem == NULL) {
		const BOOL saved_pc8801 = memoryva_pc8801;
		const BOOL saved_pc8001 = memoryva_pc8001;
		const UINT8 saved_a = sysportva.a;
		UINT v1, standard, pc8801;

		memoryva_pc8001 = FALSE;
		for (pc8801 = 0; pc8801 < 2; pc8801++) {
			memoryva_pc8801 = pc8801 ? TRUE : FALSE;
			for (v1 = 0; v1 < 2; v1++) {
				const BYTE stored = (BYTE)(0x79 | (v1 << 7));

				backupmem[0x1fc6] = stored;
				for (standard = 0; standard < 2; standard++) {
					const BYTE expected = (pc8801 && standard) ? (BYTE)(stored & ~0x40) : stored;

					sysportva.a = (UINT8)((saved_a & ~0x20) | (standard ? 0 : 0x20));
					if ((problem == NULL) &&
					    ((iocore_inp8(0x031) != expected) || (backupmem[0x1fc6] != stored))) {
						problem = pc8801 ? "PC-8801 IN 31h bit 6 did not follow H/S"
						                 : "S changed VA IN 31h";
					}
				}
			}
		}
		memoryva_pc8801 = saved_pc8801;
		memoryva_pc8001 = saved_pc8001;
		sysportva.a = saved_a;
		backupmem[0x1fc6] = 0x79;
	}
	/* N-BASIC ROM (vaeg extension): RMODE shows it at 0000h-7FFFh in 88
	 * mode; without it RMODE keeps N-88 BASIC below 6000h. */
	if (problem == NULL) {
		const BOOL saved_exist = memoryva_n80_exist;
		const BYTE saved0 = memoryva_n80[0x0000];
		const BYTE saved1 = memoryva_n80[0x5fff];
		const REG8 n88_0 = upd9002_memoryread_va(0x10000);

		iocore_out8(0x153, 0x01);
		iocore_out8(0x031, 0x04); /* RMODE, ROM/RAM mode */
		memoryva_n80[0x0000] = (BYTE)(n88_0 ^ 0xff);
		memoryva_n80[0x5fff] = 0xa5;
		memoryva_n80_exist = FALSE;
		if (upd9002_memoryread_va(0x10000) == memoryva_n80[0x0000]) {
			problem = "RMODE showed N-BASIC without a ROM";
		}
		memoryva_n80_exist = TRUE;
		if ((problem == NULL) && ((upd9002_memoryread_va(0x10000) != memoryva_n80[0x0000]) ||
		                          (upd9002_memoryread_va(0x15fff) != 0xa5))) {
			problem = "RMODE did not show the N-BASIC ROM";
		}
		iocore_out8(0x031, 0x00);
		if ((problem == NULL) && (upd9002_memoryread_va(0x10000) == memoryva_n80[0x0000])) {
			problem = "N-BASIC ROM shown with RMODE clear";
		}
		iocore_out8(0x031, 0x06); /* RMODE with all-RAM mode */
		if ((problem == NULL) && (upd9002_memoryread_va(0x15fff) == 0xa5)) {
			problem = "N-BASIC ROM shown in all-RAM mode";
		}
		/* About shows whether the ROM was found and the stored Z80 mode. */
		{
			char info[96];

			np2info_set_mode_labels(NULL, NULL, NULL);
			bkupmemva_set_88v1(TRUE);
			np2cfg.v1v2_standard = 1;
			milstr_ncpy(memoryva_n80_file, "n80.1.8.rom", sizeof(memoryva_n80_file));
			np2info(info, "%BIOSN80%/%Z80MODE%", sizeof(info), NULL);
			if ((problem == NULL) && strcmp(info, "n80.1.8.rom/V1 標準")) {
				problem = "About did not report the N-BASIC ROM and V1 標準";
			}
			memoryva_n80_exist = FALSE;
			bkupmemva_set_88v1(FALSE);
			np2cfg.v1v2_standard = 0;
			np2info(info, "%BIOSN80%/%Z80MODE%", sizeof(info), NULL);
			if ((problem == NULL) && strcmp(info, "not exist/V2 ﾊｲｽﾋﾟｰﾄﾞ")) {
				problem = "About did not report a missing N-BASIC ROM and V2 ﾊｲｽﾋﾟｰﾄﾞ";
			}
			/* M195: frontend labels replace the VA's, and clear back. */
			np2info_set_mode_labels("PC-8801mkIISR", "V2", "V1S");
			np2info(info, "%EMULATE%/%Z80MODE%", sizeof(info), NULL);
			if ((problem == NULL) && strcmp(info, "emulating PC-8801mkIISR V2 mode/V1S")) {
				problem = "About did not use the frontend model and mode labels";
			}
			np2info_set_mode_labels("PC-8801MA", "V2 (8MHz)", "V1S (4MHz)");
			np2info(info, "%EMULATE%/%Z80MODE%", sizeof(info), NULL);
			if ((problem == NULL) &&
			    strcmp(info, "emulating PC-8801MA V2 mode (8MHz)/V1S (4MHz)")) {
				problem = "About did not move the clock after the mode";
			}
			np2info_set_mode_labels(NULL, "", NULL);
			np2info(info, "%Z80MODE%", sizeof(info), NULL);
			if ((problem == NULL) && strcmp(info, "V2 ﾊｲｽﾋﾟｰﾄﾞ")) {
				problem = "About kept a cleared frontend mode label";
			}
		}
		/* N mode: RMODE at reset, port 40h bit 3, and the 8801 reset state of
		 * the ROM's emulated port 53h (text on) at the first compat entry. */
		memoryva_n80_exist = TRUE;
		np2cfg.boot_mode = BOOTMODE_N;
		memoryva_88_port31 = 0;
		memctrlva_nmode_reset();
		if ((problem == NULL) && ((memoryva_88_port31 != 0x04) || !memctrlva_nmode_active() ||
		                          !(iocore_inp8(0x040) & 0x08))) {
			problem = "N mode did not set RMODE or port 40h bit 3";
		}
		upd9002_mainram_write(0x4e8, 0x89);
		iocore_out8(0x148, 0x89);
		memctrlva_nmode_compat_entry();
		if ((problem == NULL) &&
		    ((upd9002_mainram_read(0x4e8) != 0x09) || (videova.txtmode & 0x80))) {
			problem = "N mode did not turn the text on at the compat entry";
		}
		upd9002_mainram_write(0x4e8, 0x89);
		iocore_out8(0x148, 0x89);
		memctrlva_nmode_compat_entry();
		if ((problem == NULL) && (upd9002_mainram_read(0x4e8) != 0x89)) {
			problem = "N mode changed the text state more than once";
		}
		/* N-BASIC reads bit 3 set as "no disk unit" and would skip booting
		 * drive 1, so the bit is reported only during the VA ROM's boot. */
		if ((problem == NULL) && (iocore_inp8(0x040) & 0x08)) {
			problem = "N mode kept port 40h bit 3 after the compat entry";
		}
		memoryva_n80_exist = FALSE;
		memoryva_88_port31 = 0;
		memctrlva_nmode_reset();
		if ((problem == NULL) && ((memoryva_88_port31 != 0) || (iocore_inp8(0x040) & 0x08))) {
			problem = "N mode acted without an N80 ROM";
		}
		np2cfg.boot_mode = BOOTMODE_AUTO;
		memoryva_n80_exist = saved_exist;
		memoryva_n80[0x0000] = saved0;
		memoryva_n80[0x5fff] = saved1;
		iocore_out8(0x031, 0x00);
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("V1/V2 memory switch", problem));
	}
	fprintf(stderr, "selftest: V1/V2 memory switch ok\n");
	return (SUCCESS);
}

/* M103e: kanji ROM ports, extended RAM and the dictionary ROM window. */
static int test_v1v2_rom_ports(void) {
	const char *problem;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	iocore_out8(0x153, 0x01); /* 88 mode */

	/* Level 1 kanji: JIS 323Ch is PC-8801 word address 65C0h + row (byte
	 * CB80h); the VA font image keeps it at byte 8B80h (bit 14 inverted).
	 * Non-kanji addresses below 4000h index the image directly. Level 2 is
	 * not inverted (M113): word address 65C0h reads byte CB80h. */
	fontmem[0x8b80 + 2 * 3] = 0x5a;
	fontmem[0x8b80 + 2 * 3 + 1] = 0xa5;
	fontmem[0x0420] = 0x11;
	fontmem[0x20000 + 0xcb80] = 0x77;
	fontmem[0x20000 + 0x8b80] = 0x66;
	iocore_out8(0x0e8, 0xc3);
	iocore_out8(0x0e9, 0x65);
	if ((iocore_inp8(0x0e9) != 0x5a) || (iocore_inp8(0x0e8) != 0xa5)) {
		problem = "level 1 kanji raster";
	}
	if (problem == NULL) {
		iocore_out8(0x0e8, 0x10);
		iocore_out8(0x0e9, 0x02);
		if (iocore_inp8(0x0e9) != 0x11) {
			problem = "non-kanji raster";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x0ec, 0xc0);
		iocore_out8(0x0ed, 0x65);
		if (iocore_inp8(0x0ed) != 0x77) {
			problem = "level 2 raster";
		}
	}

	/* Extended RAM: E3h page 1 bank 2, E2h WE then RE. */
	if (problem == NULL) {
		upd9002_mainram_write(0x20000 + 0x20000 + 2 * 0x8000 + 0x123, 0x00);
		iocore_out8(0x0e3, 0x06);
		iocore_out8(0x0e2, 0x10);
		upd9002_memorywrite_va(0x10123, 0x3c);
		iocore_out8(0x0e2, 0x00);
		if ((upd9002_mainram_read(0x20000 + 0x20000 + 2 * 0x8000 + 0x123) != 0x3c) ||
		    (upd9002_memoryread_va(0x10123) == 0x3c)) {
			problem = "extended RAM write or unmapped read";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x0e2, 0x01);
		if ((upd9002_memoryread_va(0x10123) != 0x3c) || (iocore_inp8(0x0e2) != 0xfe) ||
		    (iocore_inp8(0x0e3) != 0xf6)) {
			problem = "extended RAM read or port read back";
		}
		iocore_out8(0x0e2, 0x00);
	}

	/* M216: every capacity has distinct banks, absent ones read FFh, and E3h
	 * reads its unused bits as ones. Without the RAM the main memory stays. */
	if (problem == NULL) {
		static const UINT16 capacities[] = {0, 128, 256, 384, 512, 1024, 2048, 4096, 8192};
		const UINT saved_kb = memoryva_88_eram_banks * 32;
		const UINT8 saved_vab = np2cfg.vab_enable;
		UINT n;

		np2cfg.vab_enable = 0;
		for (n = 0; n < NELEMENTS(capacities) && problem == NULL; n++) {
			const UINT banks = capacities[n] / 32;
			const UINT held = (banks > 16) ? banks : 16;
			UINT bank;

			if (!memoryva_88_eram_install(capacities[n]) || memoryva_88_eram_banks != banks) {
				problem = "extended RAM capacity";
				break;
			}
			iocore_out8(0x0e2, 0x00);
			upd9002_memorywrite_va(0x17fff, 0x77);
			iocore_out8(0x0e2, 0x10);
			for (bank = 0; bank < held; bank++) {
				iocore_out8(0x0e3, (REG8)bank);
				upd9002_memorywrite_va(0x17fff, (REG8)(bank ^ 0x5a));
			}
			iocore_out8(0x0e2, 0x01);
			for (bank = 0; bank < 256 && banks != 0; bank++) {
				const UINT selected = bank % held;
				iocore_out8(0x0e3, (REG8)bank);
				if (upd9002_memoryread_va(0x17fff) !=
				        (REG8)((selected < banks) ? (selected ^ 0x5a) : 0xff) ||
				    iocore_inp8(0x0e3) != (REG8)((256 - held) | selected)) {
					problem = "extended RAM banks of a capacity";
				}
			}
			if (banks == 0 && (iocore_inp8(0x0e2) != 0xff || iocore_inp8(0x0e3) != 0xff ||
			                   upd9002_mainram_read(0x17fff) != ((held - 1) ^ 0x5a))) {
				problem = "no extended RAM";
			}
			iocore_out8(0x0e2, 0x00);
		}
		if (memoryva_88_eram_install(768)) {
			problem = "extended RAM capacity check";
		}
		np2cfg.vab_enable = saved_vab;
		(void)memoryva_88_eram_install(saved_kb);
		iocore_out8(0x0e3, 0x00);
	}

	/* Dictionary ROM: F0h bank, F1h bit 0 clear maps it at C000h. */
	if (problem == NULL) {
		dicmem[3 * 0x4000 + 0x10] = 0x99;
		iocore_out8(0x0f0, 0x03);
		iocore_out8(0x0f1, 0x00);
		if (upd9002_memoryread_va(0x1c010) != 0x99) {
			problem = "dictionary ROM bank";
		}
		iocore_out8(0x0f1, 0x01);
		if ((problem == NULL) && (upd9002_memoryread_va(0x1c010) == 0x99)) {
			problem = "dictionary ROM still mapped";
		}
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("V1/V2 ROM ports", problem));
	}
	fprintf(stderr, "selftest: V1/V2 ROM ports ok\n");
	return (SUCCESS);
}

/* M104: SYNC stops the text display until DSPON (uPD72022 data sheet). */
static int test_tsp_sync_display(void) {
	static const BYTE sync[] = {0x10, 0xc1, 0x57, 0x10, 0x00, 0x9f, 0x00, 0x10,
	                            0x0f, 0x19, 0x00, 0x90, 0x40, 0x07, 0x08};
	static const BYTE dspon[] = {0x12, 0x7f, 0x00, 0x00};
	const char *problem;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;
	iocore_out8(0x142, dspon[0]);
	for (i = 1; i < sizeof(dspon); i++) {
		iocore_out8(0x146, dspon[i]);
	}
	if (!tsp.dspon) {
		problem = "DSPON did not start the display";
	}
	tsp.spron = TRUE;
	iocore_out8(0x142, sync[0]);
	for (i = 1; i < sizeof(sync); i++) {
		iocore_out8(0x146, sync[i]);
	}
	if ((problem == NULL) && tsp.dspon) {
		problem = "SYNC left the text display running";
	}
	if ((problem == NULL) && !tsp.spron) {
		problem = "SYNC stopped the sprite controller";
	}
	iocore_out8(0x142, dspon[0]);
	for (i = 1; i < sizeof(dspon); i++) {
		iocore_out8(0x146, dspon[i]);
	}
	if ((problem == NULL) && !tsp.dspon) {
		problem = "DSPON after SYNC did not restart the display";
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("TSP SYNC display", problem));
	}
	fprintf(stderr, "selftest: TSP SYNC display ok\n");
	return (SUCCESS);
}

/* M105: the frame length counts a sync field under 4 lines as written. */
static int test_tsp_short_sync(void) {
	/* V480PAT 480 S K: top 17, 480 lines, bottom 1, sync 1 (499 lines) */
	static const UINT8 sync1[14] = {0xc1, 0x57, 0x10, 0x00, 0x9f, 0x00, 0x10,
	                                0x0f, 0x11, 0x00, 0xe0, 0x41, 0x01, 0x01};
	UINT8 saved[14];
	UINT32 frame1;
	UINT32 frame4;
	const char *problem = NULL;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	memcpy(saved, tsp.syncparam, sizeof(saved));
	videova.crtmode = 1;
	videova.grmode = 0;
	memcpy(tsp.syncparam, sync1, sizeof(sync1));
	tsp_updateclock();
	frame1 = tsp.dispclock + tsp.vsyncclock;
	tsp.syncparam[13] = 0x04; /* the same frame with a 4-line sync: 502 lines */
	tsp_updateclock();
	frame4 = tsp.dispclock + tsp.vsyncclock;
	/* 499 / 502 within 0.1% */
	if ((frame1 >= frame4) || ((UINT64)frame1 * 502 * 1000 < (UINT64)frame4 * 499 * 999) ||
	    ((UINT64)frame1 * 502 * 1000 > (UINT64)frame4 * 499 * 1001)) {
		problem = "a 1-line sync was counted as 4 lines";
	}
	memcpy(tsp.syncparam, saved, sizeof(saved));
	tsp_updateclock();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("TSP short sync", problem));
	}
	fprintf(stderr, "selftest: TSP short sync ok\n");
	return (SUCCESS);
}

/* M105: the emulation speed scales the guest frames due per host second. */
static int test_emulation_speed(void) {
	static const struct {
		UINT percent;
		UINT frames; /* a 440-line 24.8 kHz frame is 56.42 Hz */
	} cases[] = {{100, 56}, {50, 28}, {10, 5}, {400, 225}, {0, 56}, {5, 5}, {1000, 225}};
	const char *problem = NULL;
	UINT i;

	for (i = 0; (problem == NULL) && (i < sizeof(cases) / sizeof(cases[0])); i++) {
		timing_setrate(440, 24826);
		timing_setspeed(cases[i].percent);
		timing_reset();
		timing_addspan(500);
		if (timing_addspan(500) != cases[i].frames) {
			problem = "frames due in one second do not follow the speed";
		}
	}
	timing_setspeed(100);
	timing_reset();
	if (problem != NULL) {
		return (fail("emulation speed", problem));
	}
	fprintf(stderr, "selftest: emulation speed ok\n");
	return (SUCCESS);
}

/* M103c: TSP uPD3301 emulation commands and the 88-mode TVRAM window. */
/* M199: one row of the emulated screen, `list` its first pairs (the rest at
 * column 80); returns the colour of cell `cell` at raster `line`. */
static BYTE attribute_mode_dot(BYTE code, const BYTE *list, UINT count, UINT mode, BYTE port30,
                               UINT cell, UINT dot, UINT line) {
	BOOL scrn200;
	UINT i;

	ZeroMemory(textmem + 0x63c8, 25 * 120);
	FillMemory(textmem + 0x63c8, 80, code);
	for (i = 0; i < 20; i++) {
		textmem[0x63c8 + 80 + i * 2] = 80;
	}
	CopyMemory(textmem + 0x63c8 + 80, list, count);
	STOREINTELWORD(textmem + 0x0a, 0xf000 | mode);
	videova.txtmode8 = port30;
	maketextva_3301_reset();
	tsp_dirty = TRUE;
	maketextva_begin(&scrn200);
	for (i = 0; i <= line; i++) {
		maketextva_raster();
	}
	return textraster[cell * 8 + dot];
}

/* ATTRPRB2 on the PC-88VA and PC-88VA2: the split screen's attribute mode
 * and port 30h bit 1 both select how the bytes are read. */
static const char *check_3301_attribute_modes(void) {
	static const struct {
		const char *name;
		BYTE code, attr, mode, port30, dot, line, expected;
	} cases[] = {
	    /* Mode 2, colour layout: E8h lines above and below, 28h above. */
	    {"mode 2 E8h upper line", 0x20, 0xe8, 2, 0x01, 0, 0, 15},
	    {"mode 2 E8h under line", 0x20, 0xe8, 2, 0x01, 0, 15, 15},
	    {"mode 2 28h upper line", 0x20, 0x28, 2, 0x01, 0, 0, 15},
	    {"mode 2 28h no under line", 0x20, 0x28, 2, 0x01, 0, 15, 0},
	    {"mode 2 48h under line", 0x20, 0x48, 2, 0x01, 0, 15, 15},
	    /* 98h: semigraphics, the right blocks over the whole cell. */
	    {"mode 2 98h left blocks hidden", 0x0f, 0x98, 2, 0x01, 0, 1, 0},
	    {"mode 2 98h right blocks doubled", 0xf0, 0x98, 2, 0x01, 0, 1, 15},
	    {"mode 2 18h not doubled", 0x0f, 0x18, 2, 0x01, 0, 1, 15},
	    {"mode 2 0Ch not reversed", 0x20, 0x0c, 2, 0x01, 0, 1, 0},
	    /* Mode 2, port 30h bit 1: every byte a decoration. */
	    {"mode 2 mono 0Ch reversed", 0x20, 0x0c, 2, 0x03, 0, 1, 15},
	    {"mode 2 mono E8h semigraphics", 0x0f, 0xe8, 2, 0x03, 0, 1, 15},
	    {"mode 2 mono E8h not doubled", 0x0f, 0xe8, 2, 0x03, 4, 1, 0},
	    /* Mode 3, port 30h bit 1: bit 2 a green background. */
	    {"mode 3 mono 0Ch green", 0x20, 0x0c, 3, 0x03, 0, 1, 12},
	    {"mode 3 0Ch black", 0x20, 0x0c, 3, 0x01, 0, 1, 0},
	};
	/* The next pair waits for its own column: 20 after 40 is passed. */
	static const BYTE passed[] = {0, 0x04, 40, 0x00, 20, 0x04};
	/* A first column other than 0 leaves the cells before it alone. */
	static const BYTE late[] = {10, 0x04};
	BOOL scrn200;
	UINT i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		const BYTE list[2] = {0, cases[i].attr};
		if (attribute_mode_dot(cases[i].code, list, 2, cases[i].mode, cases[i].port30, 3,
		                       cases[i].dot, cases[i].line) != cases[i].expected) {
			return cases[i].name;
		}
	}
	if ((attribute_mode_dot(0x20, passed, sizeof(passed), 3, 0x01, 39, 0, 1) != 15) ||
	    (attribute_mode_dot(0x20, passed, sizeof(passed), 3, 0x01, 40, 0, 1) != 0) ||
	    (attribute_mode_dot(0x20, passed, sizeof(passed), 3, 0x01, 79, 0, 1) != 0)) {
		return "a passed column did not stop the attribute walk";
	}
	if ((attribute_mode_dot(0x20, late, sizeof(late), 3, 0x01, 9, 0, 1) != 0) ||
	    (attribute_mode_dot(0x20, late, sizeof(late), 3, 0x01, 10, 0, 1) != 15)) {
		return "the first column was not waited for";
	}
	/* The state continues from the previous frame: yellow in row 1 only. */
	{
		static const BYTE reversed[] = {0, 0x04};
		attribute_mode_dot(0x20, reversed, sizeof(reversed), 3, 0x01, 0, 0, 0);
		textmem[0x63c8 + 120 + 80] = 0;
		textmem[0x63c8 + 120 + 81] = 0xc8;
		maketextva_3301_reset();
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		if (textraster[0] != 14) {
			return "the colour did not continue from the previous frame";
		}
	}
	/* M213: text from F000h: only the hidden lead cells lie below the usable
	 * range, so row 0 is shown (reversed blanks). */
	{
		const UINT16 saved_rsa = LOADINTELWORD(textmem + 0x10);
		const BOOL saved_88 = memoryva_88_mode;
		BOOL shown;

		ZeroMemory(textmem + 0x6000, 120);
		textmem[0x6000 + 81] = 0x04;
		STOREINTELWORD(textmem + 0x10, 0x5ffc);
		maketextva_3301_reset();
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		shown = (textraster[0] == 15) && (maketextva_3301_text(0) == textmem + 0x6000);
		/* The uPD3301 stopped: no text, the graphics colour stays. */
		textmem[0x6000 + 81] = 0xc8;
		memoryva_88_mode = TRUE;
		maketextva_skip_frame();
		memoryva_88_mode = saved_88;
		STOREINTELWORD(textmem + 0x10, 0x2800);
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		if (shown &&
		    ((textraster[0] != 0) || (textcolorraster[0] != 14) || (textcolorraster[639] != 14))) {
			return "M213_VA_STOPPED_COLOUR";
		}
		STOREINTELWORD(textmem + 0x10, saved_rsa);
		if (!shown) {
			return "M213_VA_FIRST_ROW";
		}
	}
	/* Emulation stopped, 80-byte rows: one byte a character, no attributes. */
	{
		const BOOL saved_88 = memoryva_88_mode;
		BYTE *font = cgromva_font('A');
		const BYTE saved_font = *font;
		BOOL plain;

		ZeroMemory(textmem + 0x63c8, 25 * 120);
		textmem[0x63c8 + 80] = 'A';
		STOREINTELWORD(textmem + 0x08, 160);
		STOREINTELWORD(textmem + 0x0a, 0xf002);
		tsp.emul = 0;
		memoryva_88_mode = TRUE;
		*font = 0x80;
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		for (i = 0; i < 17; i++) {
			maketextva_raster(); /* row 1, raster 0 */
		}
		plain = (textraster[0] == 15) && (textraster[1] == 0) && (textraster[8] == 0);
		*font = saved_font;
		memoryva_88_mode = saved_88;
		tsp.emul = 1;
		STOREINTELWORD(textmem + 0x08, 240);
		if (!plain) {
			return "rows without attributes were not drawn byte by byte";
		}
	}
	return NULL;
}

static int test_tsp_3301_emulation(void) {
	const UINT8 saved_standard = np2cfg.v1v2_standard;
	const UINT8 saved_ms26 = backupmem[0x1fc6];
	static const BYTE emul[] = {0x8c, 0x00, 0x4e, 0x13, 0x18};
	static const BYTE tvwrite[] = {0x8e, 0x10, 0x00, 0x00, 0x8f, 0x01,
	                               0x00, 0x00, 0x97, 0x8c, 0x67, 0x88};
	const char *problem;
	BOOL scrn200;
	UINT i;
	UINT r;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	problem = NULL;

	/* EMUL keeps its geometry; EXIT and SYNC stop the emulation. */
	iocore_out8(0x142, emul[0]);
	for (i = 1; i < sizeof(emul); i++) {
		iocore_out8(0x146, emul[i]);
	}
	if (!tsp.emul || (tsp.emul_frame != 0) || (tsp.emul_chars != 80) || (tsp.emul_attrs != 20) ||
	    (tsp.emul_rows != 25)) {
		problem = "EMUL parameters were not decoded";
	}
	/* 8Eh/97h write TVRAM bytes until the next command; EXIT ends it. */
	if (problem == NULL) {
		iocore_out8(0x142, tvwrite[0]);
		for (i = 1; i < 4; i++) {
			iocore_out8(0x146, tvwrite[i]);
		}
		iocore_out8(0x142, tvwrite[4]);
		for (i = 5; i < 8; i++) {
			iocore_out8(0x146, tvwrite[i]);
		}
		iocore_out8(0x142, tvwrite[8]);
		iocore_out8(0x146, tvwrite[9]);
		iocore_out8(0x146, tvwrite[10]);
		iocore_out8(0x142, tvwrite[11]);
		iocore_out8(0x146, 0x55); /* after EXIT: not written */
		if ((textmem[0x10] != 0x8c) || (textmem[0x11] != 0x67) || (textmem[0x12] == 0x55) ||
		    tsp.emul) {
			problem = "8Eh/97h did not write TVRAM or EXIT did not stop emulation";
		}
	}
	if (problem == NULL) {
		iocore_out8(0x142, emul[0]);
		for (i = 1; i < sizeof(emul); i++) {
			iocore_out8(0x146, emul[i]);
		}
		iocore_out8(0x142, 0x10); /* SYNC */
		if (tsp.emul) {
			problem = "SYNC did not stop emulation";
		}
	}

	/* Render: frame 0 as the VA2 ROM programs it for N88-BASIC. */
	if (problem == NULL) {
		ZeroMemory(textmem, 0x8000);
		STOREINTELWORD(textmem + 0x08, 240);    /* vw */
		STOREINTELWORD(textmem + 0x0a, 0xf003); /* mode 3 (colour), fg 15, bg 0 */
		STOREINTELWORD(textmem + 0x10, 0x678c); /* rsa: (33C8h - 2) * 2 */
		STOREINTELWORD(textmem + 0x14, 400);    /* rh */
		STOREINTELWORD(textmem + 0x16, 656);    /* rw: 84 fetched characters */
		STOREINTELWORD(textmem + 0x1a, 1008);   /* rxp hides two characters */
		/* Row 0: 'A' red, 'B' reverse red; the state carries to row 1. */
		textmem[0x63c8] = 'A';
		textmem[0x63c9] = 'B';
		textmem[0x63c8 + 80] = 0x00;
		textmem[0x63c8 + 81] = 0x48; /* colour 2 (red) */
		textmem[0x63c8 + 82] = 0x01;
		textmem[0x63c8 + 83] = 0x04; /* reverse */
		for (i = 2; i < 20; i++) {
			textmem[0x63c8 + 80 + i * 2] = 0x50; /* column 80: no effect */
			textmem[0x63c8 + 81 + i * 2] = 0x04;
		}
		textmem[0x63c8 + 120] = 'C'; /* row 1, no effective pairs */
		for (i = 0; i < 20; i++) {
			textmem[0x63c8 + 200 + i * 2] = 0x50;
			textmem[0x63c8 + 201 + i * 2] = 0x04;
		}
		/* Row 2, as N-88 BASIC's function-key row: the first column is not
		 * zero, so each attribute applies from the previous pair's column
		 * (X88000). Reverse covers 5-16, then reverse + under line from 19. */
		{
			static const BYTE fkey[] = {5, 0x00, 17, 0x04, 19, 0x00, 80, 0x24};
			for (i = 0; i < 20; i++) {
				textmem[0x63c8 + 320 + i * 2] = 0x80;
				textmem[0x63c8 + 321 + i * 2] = 0x00;
			}
			for (i = 0; i < sizeof(fkey); i++) {
				textmem[0x63c8 + 320 + i] = fkey[i];
			}
		}
		/* Row 3: a colour attribute only; reverse carries, the under line
		 * does not. */
		for (i = 0; i < 20; i++) {
			textmem[0x63c8 + 440 + i * 2] = 80;
			textmem[0x63c8 + 441 + i * 2] = 0x48;
		}
		/* Row 4 (M103g semigraphics): decoration cleared at column 0, cyan
		 * semigraphics (B8h) from column 1, where code 11h sets the top
		 * left (bit 0) and top right (bit 4) blocks. */
		textmem[0x63c8 + 480 + 1] = 0x11;
		textmem[0x63c8 + 560] = 0;
		textmem[0x63c8 + 561] = 0x00;
		textmem[0x63c8 + 562] = 1;
		textmem[0x63c8 + 563] = 0xb8;
		for (i = 2; i < 20; i++) {
			textmem[0x63c8 + 560 + i * 2] = 80;
			textmem[0x63c8 + 561 + i * 2] = 0xb8;
		}
		tsp.dspon = TRUE;
		tsp.texttable = 0;
		tsp.lineheight = 16;
		tsp.emul = 1;
		tsp.emul_frame = 0;
		tsp.emul_chars = 80;
		tsp.emul_attrs = 20;
		tsp.emul_rows = 25;
		videova.txtmode = 0;
		videova.txtmode8 = 0x01; /* 80 columns */
		/* A new emulation starts white: a reversed space in row 0 shows the
		 * initial colour (8 + 7) before the real row 0 is restored. */
		{
			BYTE saved[25 * 120];
			CopyMemory(saved, textmem + 0x63c8, sizeof(saved));
			ZeroMemory(textmem + 0x63c8, sizeof(saved));
			textmem[0x63c8 + 81] = 0x04;
			for (i = 1; i < 20; i++) {
				textmem[0x63c8 + 80 + i * 2] = 80;
			}
			tsp.emul = 0;
			tsp_dirty = TRUE;
			maketextva_begin(&scrn200);
			tsp.emul = 1;
			tsp_dirty = TRUE;
			maketextva_begin(&scrn200);
			maketextva_raster();
			if (textraster[0] != 15) {
				problem = "a new emulation did not start white";
			}
			CopyMemory(textmem + 0x63c8, saved, sizeof(saved));
			tsp.emul = 0;
			tsp_dirty = TRUE;
			maketextva_begin(&scrn200);
			tsp.emul = 1;
		}
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		/* M103h: text copy reads the emulated rows as displayed. */
		{
			const BYTE *chars = maketextva_3301_text(0);

			if ((problem == NULL) &&
			    ((chars == NULL) || (chars[0] != 'A') || (chars[1] != 'B') ||
			     (maketextva_3301_text(1) == NULL) || (maketextva_3301_text(1)[0] != 'C') ||
			     (maketextva_3301_text(25) != NULL))) {
				problem = "3301 text rows for copying";
			}
		}
		/* Reverse red fills column 1 with colour 8 + 2; column 0 stays bg. */
		for (i = 0; i < 8; i++) {
			if ((problem == NULL) && ((textraster[i] != 0) || (textraster[8 + i] != 10))) {
				problem = "row 0 colours or the hidden two-character lead are wrong";
			}
		}
		for (r = 1; r < 16; r++) {
			maketextva_raster();
		}
		maketextva_raster(); /* row 1, raster 0 */
		if ((problem == NULL) && (textraster[0] != 10)) {
			problem = "reverse red did not carry to the next row";
		}
		for (r = 1; r < 16; r++) {
			maketextva_raster();
		}
		maketextva_raster(); /* row 2, raster 0 */
		if ((problem == NULL) && ((textraster[4 * 8] != 0) || (textraster[5 * 8] != 10) ||
		                          (textraster[16 * 8] != 10) || (textraster[17 * 8] != 0) ||
		                          (textraster[18 * 8] != 0) || (textraster[19 * 8] != 10))) {
			problem = "a row whose first pair is not column 0 was not shifted";
		}
		for (r = 1; r < 16; r++) {
			maketextva_raster();
		}
		if ((problem == NULL) && ((textraster[19 * 8] != 0) || (textraster[5 * 8] != 10))) {
			problem = "the under line was not drawn on the last raster";
		}
		maketextva_raster(); /* row 3, raster 0 */
		if ((problem == NULL) && (textraster[0] != 10)) {
			problem = "reverse did not carry into a colour-only row";
		}
		for (r = 1; r < 16; r++) {
			maketextva_raster();
		}
		if ((problem == NULL) && (textraster[0] != 10)) {
			problem = "the under line carried to the next row";
		}
		maketextva_raster(); /* row 4, raster 0: top blocks */
		for (i = 0; i < 8; i++) {
			if ((problem == NULL) && (textraster[8 + i] != 13)) {
				problem = "semigraphics top blocks were not drawn in cyan";
			}
		}
		for (r = 1; r < 5; r++) {
			maketextva_raster(); /* raster 4: second block row, bits 1 and 5 clear */
		}
		for (i = 0; i < 8; i++) {
			if ((problem == NULL) && (textraster[8 + i] != 0)) {
				problem = "semigraphics drew a clear block";
			}
		}
		/* 40 columns (port 30h 80CM clear): column 0 covers the cell of
		 * column 1, whose reverse red no longer shows. */
		videova.txtmode8 = 0x00;
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		for (i = 0; i < 8; i++) {
			if ((problem == NULL) && (textraster[8 + i] != 0)) {
				problem = "40 columns did not widen column 0 over column 1";
			}
		}
		videova.txtmode8 = 0x01;
		if (problem == NULL) {
			BYTE saved[25 * 120];
			CopyMemory(saved, textmem + 0x63c8, sizeof(saved));
			problem = check_3301_attribute_modes();
			CopyMemory(textmem + 0x63c8, saved, sizeof(saved));
			STOREINTELWORD(textmem + 0x0a, 0xf003);
			videova.txtmode8 = 0x01;
		}
		/* M131 hardware: all four VA modes display fast text independently
		 * of TMODE. CPU banking remains available in V1S as well as H/V2. */
		{
			UINT v1, standard, tmode;

			CopyMemory(mem + 0x1f000, textmem + 0x6000, 0x1000);
			ZeroMemory(textmem + 0x6000, 0x1000);
			iocore_out8(0x153, 0x01);
			iocore_out8(0x5f, 0x00);
			for (v1 = 0; v1 < 2; v1++) {
				backupmem[0x1fc6] = (BYTE)((backupmem[0x1fc6] & 0x7f) | (v1 << 7));
				for (standard = 0; standard < 2; standard++) {
					np2cfg.v1v2_standard = (UINT8)standard;
					for (tmode = 0; tmode < 2; tmode++) {
						const BOOL cpu_fast = !tmode;
						const BYTE *row;

						iocore_out8(0x32, 0x08 | (tmode << 4));
						tsp_dirty = TRUE;
						maketextva_begin(&scrn200);
						maketextva_raster();
						for (i = 0; i < 8; i++) {
							if ((problem == NULL) && (textraster[8 + i] != 0)) {
								problem = "VA display source depends on V1/V2, H/S or TMODE";
							}
						}
						row = maketextva_3301_text(0);
						if ((problem == NULL) && ((row == NULL) || (row[0] != 0))) {
							problem = "text copy differs from mode-selected display source";
						}
						/* Unused tail bytes keep this CPU check out of the displayed row. */
						textmem[0x6ff8] = 0x12;
						mem[0x1fff8] = 0x34;
						if ((problem == NULL) &&
						    (upd9002_memoryread_va(0x1fff8) != (cpu_fast ? 0x12 : 0x34))) {
							problem = "VA CPU text bank does not follow TMODE independently of H/S";
						}
						upd9002_memorywrite_va(0x1fff8, 0x56);
						if ((problem == NULL) && ((textmem[0x6ff8] != (cpu_fast ? 0x56 : 0x12)) ||
						                          (mem[0x1fff8] != (cpu_fast ? 0x34 : 0x56)))) {
							problem = "CPU text write reached the wrong bank";
						}
					}
				}
			}
		}
		/* A saved S-mode preference must not change V3 text sourcing. */
		iocore_out8(0x32, 0x18);
		iocore_out8(0x153, 0x41);
		tsp_dirty = TRUE;
		maketextva_begin(&scrn200);
		maketextva_raster();
		if ((problem == NULL) && ((textraster[8] != 0) || (maketextva_3301_text(0) == NULL) ||
		                          (maketextva_3301_text(0)[0] != 0))) {
			problem = "V3 with an S-mode preference displayed 88-mode main RAM";
		}
		np2cfg.v1v2_standard = saved_standard;
	}
	/* M103h: ACTSCR and CURS move the cursor sprite (original VA ROM). Split 1
	 * with RXP 1008 (two hidden cells) and RYP 0, 20-raster rows, no sprite
	 * doubling: row 4, cell 6 is dot (32, 80). */
	if (problem == NULL) {
		static const BYTE curs[] = {0x1e, 0x04, 0x00, 0x06, 0x00};
		BYTE *frame1 = textmem + tsp.texttable + 32;
		BYTE *spr;

		STOREINTELWORD(frame1 + 0x18, 0);
		STOREINTELWORD(frame1 + 0x1a, 1008);
		tsp.sprtable = 0x100;
		tsp.curn = 2;
		tsp.lineheight = 20;
		tsp.mg = FALSE;
		spr = textmem + 0x100 + 2 * 8;
		STOREINTELWORD(spr, 0xfe00);
		STOREINTELWORD(spr + 2, 0xfc00);
		iocore_out8(0x142, 0x16);
		iocore_out8(0x146, 0x20); /* split 1 */
		iocore_out8(0x142, curs[0]);
		for (i = 1; i < sizeof(curs); i++) {
			iocore_out8(0x146, curs[i]);
		}
		if ((LOADINTELWORD(spr) != (0xfe00 | 80)) || (LOADINTELWORD(spr + 2) != (0xfc00 | 32))) {
			problem = "CURS did not move the cursor sprite";
		}
	}
	/* The H-mode window: F000h-FFFFh is TVRAM 6000h with TMODE clear. */
	if (problem == NULL) {
		np2cfg.v1v2_standard = 0;
		iocore_out8(0x153, 0x01); /* 88-mode memory */
		iocore_out8(0x5f, 0x00);  /* no GVRAM plane */
		iocore_out8(0x32, 0xa8);  /* TMODE 0 */
		upd9002_memorywrite_va(0x1f3c8, 0x5a);
		if ((textmem[0x63c8] != 0x5a) || (upd9002_memoryread_va(0x1f3c8) != 0x5a)) {
			problem = "88-mode F3C8h did not reach TVRAM 63C8h";
		}
		iocore_out8(0x32, 0xb8); /* TMODE 1: main RAM */
		upd9002_memorywrite_va(0x1f3c8, 0x11);
		if ((problem == NULL) && (textmem[0x63c8] != 0x5a)) {
			problem = "TMODE 1 still wrote TVRAM";
		}
		iocore_out8(0x32, 0xa8);
		iocore_out8(0x5c, 0x00); /* GVRAM plane 0 takes precedence */
		upd9002_memorywrite_va(0x1f3c8, 0x22);
		if ((problem == NULL) && (textmem[0x63c8] != 0x5a)) {
			problem = "a selected GVRAM plane did not take precedence over TVRAM";
		}
		iocore_out8(0x5f, 0x00);
		iocore_out8(0x153, 0x41); /* V3 */
		if ((problem == NULL) && (upd9002_memoryread_va(0x1f3c8) == 0x5a)) {
			problem = "V3 mode still mapped TVRAM at 1F3C8h";
		}
	}
	np2cfg.v1v2_standard = saved_standard;
	backupmem[0x1fc6] = saved_ms26;
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("TSP 3301 emulation", problem));
	}
	fprintf(stderr, "selftest: TSP 3301 emulation ok\n");
	return (SUCCESS);
}

/* M103c: key-matrix pacing for V1/V2 matrix scanning (io/serial.c). */
static BOOL matrix_a_down(void) {
	return (keybrd.keymap[0x02] & 0x02) == 0; /* VA code 1Dh, 'A' */
}

static BOOL matrix_shift_down(void) {
	return (keybrd.keymap[0x08] & 0x40) == 0; /* derived SHIFT, 86h */
}

static void matrix_scan_frame(void) {
	UINT row;
	for (row = 0; row < 12; row++) {
		(void)iocore_inp8(row);
	}
	keyboard_matrix_tick();
}

static const char *test_matrix_typing(UINT phase) {
	UINT i, t;

	keyboard_matrix_tap(TRUE);
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	keyboard_matrix_tap(FALSE);
	for (i = 0; i < 12; i++) {
		keyboard_send(0x70);
		keyboard_send(0x1d);
		keyboard_send(i & 1 ? 0xf0 : 0x9d);
		keyboard_send(i & 1 ? 0x9d : 0xf0);
		for (t = 0; t < 2 * phase + (i == 0); t++) {
			matrix_scan_frame();
		}
		if (!matrix_a_down() || !matrix_shift_down()) {
			return "M209_MATRIX_TYPING_CHORD";
		}
	}
	for (t = 0; t < 3 * phase; t++) {
		matrix_scan_frame();
	}
	if (keyboard_matrix_busy() || matrix_shift_down() || matrix_a_down()) {
		return "M209_MATRIX_TYPING_DRAIN";
	}
	/* Reading Shift alone must not release A in the same chord. */
	keyboard_matrix_tap(TRUE);
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	keyboard_matrix_tap(FALSE);
	for (t = 0; t < 2 * phase; t++) {
		matrix_scan_frame();
	}
	keyboard_send(0x70);
	keyboard_send(0x1d);
	if (!matrix_shift_down() || matrix_a_down()) {
		return "M209_MATRIX_TYPING_SHIFT";
	}
	keyboard_send(0xf0);
	keyboard_send(0x9d);
	for (t = 0; t < phase; t++) {
		(void)iocore_inp8(8);
		keyboard_matrix_tick();
	}
	if (!matrix_a_down() || !matrix_shift_down()) {
		return "M209_MATRIX_TYPING_ROW";
	}
	for (t = 0; t < phase + 2; t++) {
		matrix_scan_frame();
	}
	if (matrix_a_down() || matrix_shift_down()) {
		return "M209_MATRIX_TYPING_RELEASE";
	}
	for (t = 0; t < phase; t++) {
		matrix_scan_frame();
	}
	keyboard_send(0x1d);
	keyboard_send(0x70); /* Shift for the next symbol, before A is released. */
	if (matrix_shift_down() || !matrix_a_down()) {
		return "M209_MATRIX_TYPING_CASE";
	}
	keyboard_send(0x9d);
	keyboard_send(0xf0);
	keyboard_matrix_finish_taps();
	/* One make applied and 65 changes behind it: overflow must leave
	 * the remaining 32 presses visible, even without any more input. */
	keyboard_matrix_tap(TRUE);
	for (i = 0; i < 33; i++) {
		keyboard_send(0x1d);
		keyboard_send(0x9d);
	}
	keyboard_matrix_tap(FALSE);
	for (t = 0; t < 65 * phase; t++) {
		if (matrix_a_down() != !!((t / phase) & 1)) {
			return "M209_MATRIX_TYPING_OVERFLOW";
		}
		matrix_scan_frame();
	}
	keyboard_matrix_finish_taps();
	return NULL;
}

static const char *test_matrix_repeat(UINT phase) {
	UINT t;

	kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
	kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
	kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
	for (t = 0; t < 10 * phase; t++) {
		if (!(t % 2)) {
			kbdmap_keydown(SDL_SCANCODE_A, 0, 0, TRUE);
		}
		matrix_scan_frame();
	}
	if (!matrix_a_down() || keyboard_matrix_busy()) {
		return "M209_MATRIX_REPEAT_BUSY";
	}
	kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
	if (matrix_a_down()) {
		return "M209_MATRIX_REPEAT_RELEASE";
	}
	keyboard_matrix_finish_taps();
	keyboard_matrix_tap(TRUE);
	keyboard_send(0x1d);
	keyboard_matrix_tap(FALSE);
	keyboard_send(0x9d);
	keyboard_send(0x9d);
	keyboard_send(0x1d); /* A queued break makes this a new press. */
	keyboard_send(0x9d);
	for (t = 0; t <= 3 * phase; t++) {
		if (matrix_a_down() != (t < phase || (t >= 2 * phase && t < 3 * phase))) {
			return "M209_MATRIX_PROJECTED_PRESS";
		}
		matrix_scan_frame();
	}
	keyboard_matrix_finish_taps();
	kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
	for (t = 0; t < 20 * phase; t++) {
		if (!(t % 2)) {
			kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, TRUE);
		}
		matrix_scan_frame();
	}
	kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
	for (t = 0; t < 4 * phase; t++) {
		matrix_scan_frame();
	}
	if (keyboard_matrix_busy() || matrix_shift_down() || !(iocore_inp8(5) & 0x80)) {
		return "M209_MATRIX_REPEAT_TAP";
	}
	keyboard_matrix_finish_taps();
	return NULL;
}

static const char *test_matrix_roman_repeat(UINT phase) {
	UINT t;
	const char *problem = NULL;

	kbdmap_set_kana_input("roman");
	kbdmap_keydown(SDL_SCANCODE_RALT, 0, 0, FALSE);
	kbdmap_keyup(SDL_SCANCODE_RALT, 0, 0);
	keyboard_matrix_finish_taps();
	kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
	if (!keyboard_matrix_busy()) {
		problem = "M209_MATRIX_ROMAN_PRESS";
	}
	for (t = 0; t < 90; t++) {
		if (t >= 30 && !(t % 2)) {
			kbdmap_keydown(SDL_SCANCODE_A, 0, 0, TRUE);
		}
		matrix_scan_frame();
	}
	kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
	for (t = 0; t < 2 * phase; t++) {
		matrix_scan_frame();
	}
	if (!problem && keyboard_matrix_busy()) {
		problem = "M209_MATRIX_ROMAN_REPEAT";
	}
	kbdmap_keydown(SDL_SCANCODE_RALT, 0, 0, FALSE);
	kbdmap_keyup(SDL_SCANCODE_RALT, 0, 0);
	kbdmap_set_kana_input("jis-kana");
	keyboard_matrix_finish_taps();
	return problem;
}

static const char *test_matrix_shifts(UINT phase) {
	UINT side, t;

	for (side = 1; side <= 3; side++) {
		if (side & 1) {
			kbdmap_keydown(SDL_SCANCODE_LSHIFT, 0, KMOD_LSHIFT, FALSE);
		}
		if (side & 2) {
			kbdmap_keydown(SDL_SCANCODE_RSHIFT, 0, KMOD_RSHIFT, FALSE);
		}
		for (t = 0; t < phase; t++) {
			matrix_scan_frame();
		}
		kbdmap_keydown(SDL_SCANCODE_APOSTROPHE, 0, KMOD_SHIFT, FALSE);
		kbdmap_keyup(SDL_SCANCODE_APOSTROPHE, 0, KMOD_SHIFT);
		if (!matrix_shift_down() || (iocore_inp8(6) & 4)) {
			return "M209_MATRIX_SHIFT_CHORD";
		}
		kbdmap_keydown(SDL_SCANCODE_SEMICOLON, 0, KMOD_SHIFT, FALSE);
		kbdmap_keyup(SDL_SCANCODE_SEMICOLON, 0, KMOD_SHIFT);
		for (t = 0; t < 6 * phase; t++) {
			const BOOL colon = !(iocore_inp8(7) & 4);
			if (colon != (t >= 3 * phase && t < 4 * phase) || (colon && matrix_shift_down())) {
				return "M209_MATRIX_SHIFT_SUSPEND";
			}
			matrix_scan_frame();
		}
		if ((~keybrd.keymap[14] & 12) != (side << 2)) {
			return "M209_MATRIX_SHIFT_RESTORE";
		}
		/* Release the physical shifts while both restores are pending. */
		kbdmap_keydown(SDL_SCANCODE_SEMICOLON, 0, KMOD_SHIFT, FALSE);
		kbdmap_keyup(SDL_SCANCODE_SEMICOLON, 0, KMOD_SHIFT);
		if (side & 1) {
			kbdmap_keyup(SDL_SCANCODE_LSHIFT, 0, 0);
		}
		if (side & 2) {
			kbdmap_keyup(SDL_SCANCODE_RSHIFT, 0, 0);
		}
		for (t = 0; t < 3 * phase; t++) {
			matrix_scan_frame();
		}
		if (matrix_shift_down() || keyboard_matrix_busy()) {
			return "M209_MATRIX_SHIFT_RELEASE";
		}
		keyboard_matrix_finish_taps();
	}
	return NULL;
}

static const char *test_matrix_scan_wait(UINT phase) {
	UINT t;

	keyboard_matrix_tap(TRUE);
	keyboard_send(0x27); /* ':' */
	keyboard_send(0xa7);
	keyboard_matrix_tap(FALSE);
	for (t = 0; t < phase; t++) {
		(void)iocore_inp8(8);
		if (t == phase - 1) {
			(void)iocore_inp8(7);
			(void)iocore_inp8(7);
		}
		keyboard_matrix_tick();
	}
	if (iocore_inp8(7) & 4) {
		return "M209_MATRIX_SINGLE_SCAN";
	}
	keyboard_matrix_tick();
	if (!(iocore_inp8(7) & 4)) {
		return "M209_MATRIX_SECOND_SCAN";
	}
	for (t = 0; t < 39; t++) {
		matrix_scan_frame();
	}
	keyboard_send(0x1d);
	matrix_scan_frame();
	keyboard_send(0x9d);
	for (t = 1; t <= phase; t++) {
		if (matrix_a_down() != (t < phase)) {
			return "M209_MATRIX_TAIL_RELEASE";
		}
		matrix_scan_frame();
	}
	keyboard_matrix_finish_taps();
	keyboard_matrix_tap(TRUE);
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	keyboard_matrix_tap(FALSE);
	for (t = 0; t < 15; t++) {
		if (!matrix_a_down()) {
			return "M209_MATRIX_EARLY_TIMEOUT";
		}
		keyboard_matrix_tick();
	}
	if (matrix_a_down()) {
		return "M209_MATRIX_TIMEOUT";
	}
	keyboard_matrix_finish_taps();
	/* The frame-only sender must retry, not enqueue or skip the delayed break. */
	if (!kbdpaste_start_debug_text("a")) {
		return "M209_MATRIX_PASTE_FIXTURE";
	}
	for (t = 0; t <= 2 * phase; t++) {
		keyboard_matrix_tick();
		kbdpaste_frame();
	}
	if (!kbdpaste_active() || !matrix_a_down()) {
		return "M209_MATRIX_PASTE_BACKPRESSURE";
	}
	for (t = 0; t < 2; t++) {
		matrix_scan_frame();
		kbdpaste_frame();
	}
	if (kbdpaste_active() || matrix_a_down()) {
		return "M209_MATRIX_PASTE_RETRY";
	}
	keyboard_matrix_finish_taps();
	return NULL;
}

static const char *test_matrix_plain_repeat(void) {
	/* Repeat before scanning, between scans (before the tick), or long after. */
	for (UINT period = 0; period <= 4; period++) {
		for (UINT stage = 0; stage < 3; stage++) {
			const UINT first = period ? period - 1 : 4;
			const UINT repeat = stage == 2 ? 30 : first;
			const UINT ready = period ? 2 * period : 10;
			const UINT release = ready > repeat + 2 ? ready : repeat + 2;
			keyboard_resetsignal();
			keyboard_send(0x1d);
			for (UINT t = 0; t <= release; t++) {
				if (t == repeat + 1) {
					keyboard_send(0x9d);
				}
				if (matrix_a_down() != (t < release)) {
					return "M209_MATRIX_PLAIN_REPEAT_RELEASE";
				}
				if (t == repeat && !stage) {
					keyboard_send(0x1d);
				}
				if (period && (t + 1) % period == 0) {
					iocore_inp8(2);
				}
				if (t == repeat && stage) {
					keyboard_send(0x1d);
				}
				keyboard_matrix_tick();
			}
		}
	}
	return NULL;
}

static const char *test_matrix_short_press(void) {
	for (UINT shift = 0; shift < 2; shift++) {
		keyboard_resetsignal();
		if (shift) {
			keyboard_send(0x70);
		}
		keyboard_send(0x1d); /* A, scanned only in frames 0 and 2 */
		matrix_scan_frame();
		keyboard_send(0x9d);
		if (shift) {
			keyboard_send(0xf0);
		}
		keyboard_matrix_tick();
		keyboard_send(0x2d); /* B */
		if (iocore_inp8(2) != (shift ? 0xfd : 0xf9) || matrix_shift_down() != shift) {
			return "M209_MATRIX_SHORT_ORDER";
		}
		keyboard_matrix_tick();
		if (iocore_inp8(2) != 0xfb || matrix_shift_down()) {
			return "M209_MATRIX_SHORT_RELEASE";
		}
		keyboard_send(0xad);
		for (UINT t = 0; t < 10; t++) {
			keyboard_matrix_tick();
		}
	}
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	for (UINT t = 0; t < 10; t++) {
		if (t == 2) {
			keyboard_send(0x1d);
			keyboard_send(0x9d);
			keyboard_send(0x2d);
		}
		if ((keybrd.keymap[2] & 6) != (t < 2 ? 4 : 0)) {
			return "M209_MATRIX_SHORT_INDEPENDENT";
		}
		keyboard_matrix_tick();
	}
	matrix_scan_frame();
	if (!matrix_a_down()) {
		return "M209_MATRIX_SHORT_REPRESS";
	}
	matrix_scan_frame();
	if (matrix_a_down()) {
		return "M209_MATRIX_SHORT_TIMEOUT";
	}
	keyboard_send(0xad);
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	for (UINT t = 0; t < 10; t++) {
		if (!matrix_a_down()) {
			return "M209_MATRIX_SHORT_EARLY";
		}
		keyboard_matrix_tick();
	}
	if (matrix_a_down()) {
		return "M209_MATRIX_SHORT_UNREAD";
	}
	keyboard_send(0x70);
	keyboard_send(0x3c); /* Right must not delay Shift. */
	keyboard_send(0xf0);
	keyboard_matrix_tick();
	keyboard_matrix_tick();
	if (matrix_shift_down()) {
		return "M209_MATRIX_SHORT_BUTTON";
	}
	keyboard_send(0xbc);
	keyboard_reset();
	if (!(keybrd.keymap[8] & 4)) {
		return "M209_MATRIX_SHORT_RESET";
	}
	for (UINT i = 0; i < 2; i++) {
		kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
		kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		if (i) {
			kbdmap_reset_frontend_state();
		} else {
			kbdmap_focus_lost();
		}
		if (matrix_a_down()) {
			return "M209_MATRIX_SHORT_CANCEL";
		}
	}
	return NULL;
}

static const char *test_matrix_symbols(void) {
	const NP2OSCFG saved = np2oscfg;
	const UINT8 mode = memoryva_88_mode, input = sysportva.a;
	const BOOL n80 = memoryva_pc8001;
	const char *problem = NULL;
	UINT phase, t, i;

	memoryva_88_mode = 1;
	memoryva_pc8001 = FALSE;
	kbdmap_set_layout("us");
	for (phase = 3; phase <= 5 && !problem; phase += 2) {
		sysportva.a = (input & ~0x20) | (phase == 3 ? 0x20 : 0);
		keyboard_resetsignal();
		for (t = 0; t < phase; t++) {
			keyboard_matrix_tick();
		}
		problem = test_matrix_plain_repeat();
		if (!problem) {
			problem = test_matrix_short_press();
		}
		if (!problem) {
			problem = test_matrix_typing(phase);
		}
		if (!problem) {
			problem = test_matrix_shifts(phase);
		}
		if (!problem) {
			problem = test_matrix_repeat(phase);
		}
		if (!problem) {
			problem = test_matrix_roman_repeat(phase);
		}
		if (!problem) {
			problem = test_matrix_scan_wait(phase);
		}
		if (problem) {
			break;
		}
		/* Paste releases the guest Shift even if the host still holds it. */
		kbdmap_keydown(SDL_SCANCODE_LSHIFT, 0, KMOD_LSHIFT, FALSE);
		if (!kbdpaste_start_text("a")) {
			problem = "M209_SHIFT_PASTE_FIXTURE";
		}
		for (t = 0; t < 40; t++) {
			matrix_scan_frame();
			kbdpaste_frame();
			kbdpaste_tick(SDL_GetTicks() + 1000 + t * 30, FALSE);
		}
		if (!problem && (kbdpaste_active() || matrix_shift_down())) {
			problem = "M209_SHIFT_PASTE_RELEASE";
		}
		kbdmap_keydown(SDL_SCANCODE_APOSTROPHE, 0, KMOD_LSHIFT, FALSE);
		kbdmap_keyup(SDL_SCANCODE_APOSTROPHE, 0, KMOD_LSHIFT);
		for (t = 0; t < phase; t++) {
			matrix_scan_frame();
		}
		if (!problem && ((iocore_inp8(6) & 4) || !matrix_shift_down())) {
			problem = "M209_SHIFT_AFTER_PASTE";
		}
		kbdmap_keyup(SDL_SCANCODE_LSHIFT, 0, 0);
		kbdmap_focus_lost();
		/* A finite '=' tap, then a short ordinary key behind it. */
		kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
		kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
		kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
		for (t = 0; t < 6 * phase && !problem; t++) {
			const BOOL minus = !(iocore_inp8(5) & 0x80);
			if (minus != (t >= phase && t < 2 * phase) || matrix_shift_down() != (t < 3 * phase)) {
				problem = "M209_US_PHASE";
			} else if (matrix_a_down() != (t >= 4 * phase && t < 5 * phase)) {
				problem = "M209_US_ORDER";
			}
			matrix_scan_frame();
		}
		kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
		/* Empty FIFO at frame 20: start immediately but stretch a short key. */
		kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
		kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
		for (t = 0; t < 20; t++) {
			matrix_scan_frame();
		}
		kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
		for (t = 0; t <= 42 && !problem; t++) {
			if (t == 3) {
				kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
			}
			/* The ordinary key must not renew the tail. */
			if (t == 36) {
				kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
				kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
			}
			if (matrix_a_down() != (t < phase || (t >= 36 && t < 38))) {
				problem = "M209_MATRIX_TAIL";
			}
			matrix_scan_frame();
		}
		/* A physical minus and '=' use the same matrix position. */
		kbdmap_keydown(SDL_SCANCODE_MINUS, 0, 0, FALSE);
		kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
		kbdmap_keyup(SDL_SCANCODE_MINUS, 0, 0);
		kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
		for (t = 0; t < 6 * phase && !problem; t++) {
			if (!(iocore_inp8(5) & 0x80) != (t < 2 * phase || (t >= 3 * phase && t < 4 * phase))) {
				problem = "M209_US_REPRESS";
			}
			matrix_scan_frame();
		}
		for (i = 0; i < 6 && !problem; i++) {
			const UINT sc = i == 5 ? SDL_SCANCODE_INSERT : SDL_SCANCODE_F6 + i;
			kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
			kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
			kbdmap_keydown(sc, 0, 0, FALSE);
			kbdmap_keyup(sc, 0, 0);
			for (t = 0; t < 6 * phase && !problem; t++) {
				if (t == 4 * phase && (iocore_inp8(8) & 0x40)) {
					problem = "M209_DERIVED_SHIFT";
				}
				matrix_scan_frame();
			}
		}
		for (i = 0; i < 4 && !problem; i++) {
			kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, FALSE);
			kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
			kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
			kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
			if (i == 0) {
				keyboard_reset();
			} else if (i == 1) {
				kbdmap_focus_lost();
			} else if (i == 2) {
				kbdmap_reset_frontend_state();
			} else {
				if (!kbdpaste_start_text("a")) {
					problem = "M209_CANCEL_FIXTURE";
				}
				kbdpaste_cancel();
			}
			for (t = 0; t < 7 * phase && !problem; t++) {
				if (matrix_shift_down() || matrix_a_down() || !(iocore_inp8(5) & 0x80)) {
					problem = "M209_MATRIX_CANCEL";
				}
				keyboard_matrix_tick();
			}
		}
		for (i = 0; i < 80 && !problem; i++) {
			kbdmap_keydown(SDL_SCANCODE_EQUALS, 0, 0, i != 0);
		}
		kbdmap_keyup(SDL_SCANCODE_EQUALS, 0, 0);
		kbdmap_keydown(SDL_SCANCODE_A, 0, 0, FALSE);
		kbdmap_keydown(SDL_SCANCODE_A, 0, 0, TRUE);
		kbdmap_keyup(SDL_SCANCODE_A, 0, 0);
		/* A full FIFO drains even without scans, at worst one timeout per entry. */
		for (t = 0; t < 65 * 15; t++) {
			keyboard_matrix_tick();
		}
		if (!problem && (matrix_shift_down() || matrix_a_down() || !(iocore_inp8(5) & 0x80))) {
			problem = "M209_MATRIX_DRAIN";
		}
	}
	kbdmap_focus_lost();
	np2oscfg = saved;
	kbdmap_apply_config();
	memoryva_88_mode = mode;
	memoryva_pc8001 = n80;
	sysportva.a = input;
	return problem;
}

static int test_keyboard_paste_speed_pacing(void);

static int test_keyboard_matrix_pacing(void) {
	const char *problem;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	keystat_initialize();   /* no host keys held, as main() starts */
	keyboard_resetsignal(); /* all keys released, as after the firmware's RESET */
	problem = NULL;
	if (matrix_a_down() || matrix_shift_down()) {
		problem = "the matrix did not start with all keys released";
	}

	/* A tap stays visible across two VRTC boundaries. */
	keyboard_send(0x1d);
	keyboard_send(0x9d);
	if ((problem == NULL) && !matrix_a_down()) {
		problem = "a tap was not visible before the next VRTC";
	}
	keyboard_matrix_tick();
	if ((problem == NULL) && !matrix_a_down()) {
		problem = "a tap was released after one VRTC";
	}
	keyboard_matrix_tick();
	if ((problem == NULL) && matrix_a_down()) {
		problem = "a tap was not released after two VRTCs";
	}
	/* A chord (SHIFT + key) keeps its order. */
	if (problem == NULL) {
		keyboard_send(0x70);
		keyboard_send(0x1d);
		keyboard_send(0x9d);
		keyboard_send(0xf0);
		if (!matrix_a_down() || !matrix_shift_down()) {
			problem = "a chord was not visible as SHIFT + key";
		}
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		if ((problem == NULL) && (matrix_a_down() || matrix_shift_down())) {
			problem = "a chord was not released";
		}
	}
	/* Host SHIFT held: SHIFT is lifted around an unshifted tap, then back. */
	if (problem == NULL) {
		keyboard_send(0x70);
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		keyboard_send(0xf0);
		keyboard_send(0x1d);
		keyboard_send(0x9d);
		keyboard_send(0x70);
		if (!matrix_a_down() || matrix_shift_down()) {
			problem = "an unshifted tap was visible with SHIFT";
		}
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		if ((problem == NULL) && (matrix_a_down() || !matrix_shift_down())) {
			problem = "SHIFT was not restored after the tap";
		}
		keyboard_matrix_tick(); /* the user lets go of SHIFT later */
		keyboard_matrix_tick();
		keyboard_send(0xf0);
		if ((problem == NULL) && matrix_shift_down()) {
			problem = "a long-held key was not released at once";
		}
	}
	/* Real key timing is not delayed. */
	if (problem == NULL) {
		keyboard_send(0x1d);
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		keyboard_send(0x9d);
		if (matrix_a_down()) {
			problem = "a release after two VRTCs was delayed";
		}
	}
	if (!problem) {
		problem = test_matrix_symbols();
	}
	if (!problem && test_keyboard_paste_speed_pacing() != SUCCESS) {
		problem = "paste pacing failed";
	}
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return (fail("keyboard matrix pacing", problem));
	}
	fprintf(stderr, "selftest: keyboard matrix pacing ok\n");
	return (SUCCESS);
}

static BOOL dispatch_keyboard_event(SDL_Event *event) {
	if (SDL_PushEvent(event) != 1) {
		return FALSE;
	}
	taskmng_rol();
	return TRUE;
}

static int test_japanese_keys(void) {
	static const struct {
		const char *layout;
		SDL_Scancode host;
		SDL_Keymod mod;
		BYTE guest;
	} keys[] = {{"jis", SDL_SCANCODE_INTERNATIONAL5, KMOD_NONE, 0x51},
	            {"jis", SDL_SCANCODE_INTERNATIONAL4, KMOD_NONE, 0x35},
	            {"jis", SDL_SCANCODE_RALT, KMOD_RALT, 0x5b},
	            {"jis", SDL_SCANCODE_LANG5, KMOD_NONE, 0x5b},
	            {"jis", SDL_SCANCODE_RCTRL, KMOD_RCTRL, KBDMAP_NC},
	            {"custom", SDL_SCANCODE_RCTRL, KMOD_RCTRL, KBDMAP_NC},
	            {"custom", SDL_SCANCODE_LANG5, KMOD_NONE, 0x5b},
	            {"custom", SDL_SCANCODE_F8, KMOD_NONE, 0x5b},
	            {"us", SDL_SCANCODE_RCTRL, KMOD_RCTRL, 0x5b},
	            {"us", SDL_SCANCODE_LCTRL, KMOD_LCTRL, 0x74}};
	const NP2OSCFG saved = np2oscfg;
	const BYTE saved_key_mode = np2cfg.KEY_MODE;
	const char *problem = NULL;

	if (SDL_InitSubSystem(SDL_INIT_EVENTS) < 0) {
		return fail("Japanese keys", "M167_EVENT_INIT");
	}
	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	np2cfg.KEY_MODE = 0;
	np2oscfg.keyboard_custom_map[0] = '\0';
	kbdmap_set_kana_input("roman");
	kbdmap_initialize();
	taskmng_initialize();

	for (size_t i = 0; i < NELEMENTS(keys); i++) {
		UINT8 made[sizeof(keybrd.keymap)];
		UINT8 released[sizeof(keybrd.keymap)];
		SDL_Event key = {0};
		SDL_Event focus = {0};
		const BOOL mapped = keys[i].guest != KBDMAP_NC;
		const BOOL us = !strcmp(keys[i].layout, "us");
		if (keys[i].host == SDL_SCANCODE_F8) {
			milstr_ncpy(np2oscfg.keyboard_custom_map, "zenkaku=F8;",
			            sizeof(np2oscfg.keyboard_custom_map));
		}
		kbdmap_set_layout(keys[i].layout);
		keystat_initialize();
		keyboard_resetsignal();
		memcpy(released, keybrd.keymap, sizeof(released));
		if (mapped) {
			keystat_senddata(keys[i].guest);
		}
		memcpy(made, keybrd.keymap, sizeof(made));
		keystat_initialize();
		keyboard_resetsignal();

		key.type = SDL_KEYDOWN;
		key.key.keysym.scancode = keys[i].host;
		key.key.keysym.sym = SDL_GetKeyFromScancode(keys[i].host);
		key.key.keysym.mod = keys[i].mod;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
			break;
		}
		/* Whole-matrix comparison also rules out a second make, such as
		 * GRPH from JIS Right Alt or guest CTRL from US Right Ctrl. */
		if ((mapped && memcmp(made, released, sizeof(made)) == 0) ||
		    memcmp(made, keybrd.keymap, sizeof(made)) != 0 || kbdmap_textinput("probe")) {
			problem = us ? "M170_US_MAKE" : "M167_JIS_MAKE";
			break;
		}
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		key.type = SDL_KEYUP;
		key.key.keysym.mod = KMOD_NONE;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
			break;
		}
		if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
			problem = us ? "M170_US_BREAK" : "M167_JIS_BREAK";
			break;
		}

		key.type = SDL_KEYDOWN;
		key.key.keysym.mod = keys[i].mod;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
			break;
		}
		if (memcmp(made, keybrd.keymap, sizeof(made)) != 0) {
			problem = us ? "M170_US_REMAKE" : "M167_JIS_REMAKE";
			break;
		}
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		focus.type = SDL_WINDOWEVENT;
		focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
		if (!dispatch_keyboard_event(&focus)) {
			problem = "M167_EVENT_QUEUE";
			break;
		}
		if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
			problem = us ? "M170_US_FOCUS_RELEASE" : "M167_JIS_FOCUS_RELEASE";
			break;
		}
	}
	/* A shortcut would consume V or Shift+C instead of delivering its make.
	 * Set repeat so the test never reads/writes the host clipboard. */
	for (int i = 0; i < 2 && problem == NULL; i++) {
		UINT8 made[sizeof(keybrd.keymap)];
		SDL_Event key = {0};
		const BYTE guest = i ? 0x2b : 0x2c;
		keystat_initialize();
		keyboard_resetsignal();
		keystat_senddata(0x5b);
		keystat_senddata(guest);
		memcpy(made, keybrd.keymap, sizeof(made));
		keystat_initialize();
		keyboard_resetsignal();

		key.type = SDL_KEYDOWN;
		key.key.keysym.scancode = SDL_SCANCODE_RCTRL;
		key.key.keysym.mod = KMOD_RCTRL;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
			break;
		}
		key.key.keysym.scancode = i ? SDL_SCANCODE_C : SDL_SCANCODE_V;
		key.key.keysym.mod = KMOD_RCTRL | (i ? KMOD_LSHIFT : 0);
		key.key.repeat = 1;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
		} else if (memcmp(made, keybrd.keymap, sizeof(made)) != 0) {
			problem = "M170_US_CTRL_SHORTCUT";
		}
		key.type = SDL_WINDOWEVENT;
		key.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
		if (!dispatch_keyboard_event(&key)) {
			problem = "M167_EVENT_QUEUE";
		}
	}
	taskmng_exit();
	SDL_QuitSubSystem(SDL_INIT_EVENTS);
	pccore_term();
	soundmng_deinitialize();
	np2cfg.KEY_MODE = saved_key_mode;
	np2oscfg = saved;
	kbdmap_initialize();
	if (problem != NULL) {
		return fail("Japanese keys", problem);
	}
	fprintf(stderr, "selftest: JIS Japanese keys and US Right Ctrl ok\n");
	return SUCCESS;
}

/* M127: test the real make/break route against independently injected VA
 * keypad codes, including US punctuation and active Roman-Kana. */
static int test_letter_keypad(void) {
	static const struct {
		SDL_Scancode host;
		BYTE guest;
	} keys[] = {{SDL_SCANCODE_Y, 0x42},     {SDL_SCANCODE_U, 0x43}, {SDL_SCANCODE_I, 0x44},
	            {SDL_SCANCODE_H, 0x46},     {SDL_SCANCODE_J, 0x47}, {SDL_SCANCODE_K, 0x48},
	            {SDL_SCANCODE_N, 0x4a},     {SDL_SCANCODE_M, 0x4b}, {SDL_SCANCODE_COMMA, 0x4c},
	            {SDL_SCANCODE_PERIOD, 0x4e}};
	static const char *layouts[] = {"jis", "us", "custom"};
	const NP2OSCFG saved = np2oscfg;
	const BYTE saved_key_mode = np2cfg.KEY_MODE;
	const char *problem = NULL;
	UINT8 expected[sizeof(keybrd.keymap)];
	UINT8 released[sizeof(keybrd.keymap)];
	UINT layout;
	UINT key;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	np2cfg.KEY_MODE = 0;
	np2oscfg.keyboard_custom_map[0] = '\0';
	for (layout = 0; layout < NELEMENTS(layouts) && problem == NULL; layout++) {
		kbdmap_set_layout(layouts[layout]);
		kbdmap_set_kana_input("roman");
		for (key = 0; key < NELEMENTS(keys) && problem == NULL; key++) {
			keystat_initialize();
			keyboard_resetsignal();
			kbdmap_initialize();
			/* Activate the host's Roman-Kana mirror before enabling the
			 * overlay: these letters must bypass the parser. */
			const SDL_Scancode kana = kbdmap_binding(KBDROLE_KANA);
			kbdmap_keydown(kana, 0, 0, FALSE);
			kbdmap_keyup(kana, 0, 0);
			/* The oracle uses explicit VA codes through keystat, which
			 * also materializes the active KANA lock in the matrix. */
			keystat_senddata(keys[key].guest);
			memcpy(expected, keybrd.keymap, sizeof(expected));
			keyboard_matrix_tick();
			keyboard_matrix_tick();
			keystat_senddata(keys[key].guest | 0x80);
			memcpy(released, keybrd.keymap, sizeof(released));
			kbdmap_set_letter_keypad(TRUE);
			kbdmap_apply_config();
			if (!kbdmap_letter_keypad_enabled()) {
				problem = "M127_SETTING: letter keypad did not stay enabled";
				break;
			}
			kbdmap_keydown(keys[key].host, 0, 0, FALSE);
			if (memcmp(expected, keybrd.keymap, sizeof(expected)) != 0) {
				problem = "M127_MAPPING: letter did not make the expected keypad digit";
				break;
			}
			keyboard_matrix_tick();
			keyboard_matrix_tick();
			kbdmap_keyup(keys[key].host, 0, 0);
			if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
				problem = "M127_KEYUP: keypad digit remained pressed";
				break;
			}
			kbdmap_keydown(keys[key].host, 0, 0, FALSE);
			keyboard_matrix_tick();
			keyboard_matrix_tick();
			kbdmap_set_letter_keypad(FALSE);
			if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
				problem = "M127_DISABLE: disabling did not release a held keypad digit";
				break;
			}
			kbdmap_set_letter_keypad(TRUE);
			kbdmap_keydown(keys[key].host, 0, 0, TRUE);
			if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
				problem = "M127_REPEAT: enabling remapped a held key's autorepeat";
				break;
			}
			kbdmap_keydown(keys[key].host, 0, 0, FALSE);
			keyboard_matrix_tick();
			keyboard_matrix_tick();
			kbdmap_reset_frontend_state();
			if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
				problem = "M127_RESET: frontend reset left a keypad digit pressed";
			}
		}
	}
	if (problem == NULL) {
		/* Switching the letter overlay must not change cursor assignment. */
		kbdmap_set_tenkey_overlay(TRUE);
		kbdmap_set_letter_keypad(TRUE);
		kbdmap_set_letter_keypad(FALSE);
		if (!kbdmap_tenkey_overlay_enabled() || np2cfg.KEY_MODE != 0) {
			problem = "M127_INDEPENDENCE: letter overlay changed cursor assignment";
		}
		/* Up and U both hold keypad 8: releasing either source, or
		 * disabling one overlay, must not release the other source. */
		keystat_initialize();
		keyboard_resetsignal();
		memcpy(released, keybrd.keymap, sizeof(released));
		keystat_senddata(0x43);
		memcpy(expected, keybrd.keymap, sizeof(expected));
		keystat_initialize();
		keyboard_resetsignal();
		kbdmap_set_letter_keypad(TRUE);
		kbdmap_keydown(SDL_SCANCODE_UP, 0, 0, FALSE);
		kbdmap_keydown(SDL_SCANCODE_U, 0, 0, FALSE);
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		kbdmap_keyup(SDL_SCANCODE_U, 0, 0);
		if (memcmp(expected, keybrd.keymap, sizeof(expected)) != 0) {
			problem = "M127_SHARED_HOLD: letter release also released the cursor-held digit";
		}
		kbdmap_keydown(SDL_SCANCODE_U, 0, 0, FALSE);
		keyboard_matrix_tick();
		keyboard_matrix_tick();
		kbdmap_set_tenkey_overlay(FALSE);
		if (memcmp(expected, keybrd.keymap, sizeof(expected)) != 0) {
			problem = "M127_SHARED_DISABLE: cursor disable released the letter-held digit";
		}
		kbdmap_set_letter_keypad(FALSE);
		if (memcmp(released, keybrd.keymap, sizeof(released)) != 0) {
			problem = "M127_SHARED_RELEASE: last overlay did not release the digit";
		}
		kbdmap_set_kana_input("jis-kana");
		keystat_initialize();
		keyboard_resetsignal();
		keystat_senddata(kbdmap_lookup(SDL_SCANCODE_Y));
		memcpy(expected, keybrd.keymap, sizeof(expected));
		keystat_initialize();
		keyboard_resetsignal();
		kbdmap_keydown(SDL_SCANCODE_Y, 0, 0, FALSE);
		if (memcmp(expected, keybrd.keymap, sizeof(expected)) != 0) {
			problem = "M127_DISABLED: ordinary typing was not restored";
		}
	}
	kbdmap_reset_frontend_state();
	keystat_allrelease();
	np2oscfg = saved;
	np2cfg.KEY_MODE = saved_key_mode;
	kbdmap_apply_config();
	pccore_term();
	soundmng_deinitialize();
	if (problem != NULL) {
		return fail("letter keypad", problem);
	}
	fprintf(stderr, "selftest: letter keypad ok\n");
	return SUCCESS;
}

typedef struct {
	char text[256];
} TOKENBUF;

static void tokenbuf_emit(const char *token, void *arg) {
	TOKENBUF *buf;

	buf = (TOKENBUF *)arg;
	if (buf->text[0] != '\0') {
		milstr_ncat(buf->text, ",", sizeof(buf->text));
	}
	milstr_ncat(buf->text, token, sizeof(buf->text));
}

static int test_romankana(void) {
	ROMANKANA_STATE state;
	TOKENBUF buf;

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "AkaShi", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "a,ka,shi") != 0) {
		return (fail("romankana", "uppercase/basic syllables failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "shi si tsu tu", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "shi,?,shi,?,tsu,?,tsu") != 0) {
		return (fail("romankana", "shi/si and tsu/tu aliases failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "nn n' nka kko", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "nn,?,nn,?,nn,ka,?,xtsu,ko") != 0) {
		return (fail("romankana", "n and doubled-consonant handling failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "gaza daba papa", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "ga,za,?,da,ba,?,pa,pa") != 0) {
		return (fail("romankana", "voiced syllables failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "nya nyu nyo kya sha syo chu tyo ryo gya ja pyo", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "nya,?,nyu,?,nyo,?,kya,?,sha,?,sho,?,chu,?,cho,?,ryo,?,gya,?,ja,?,pyo") !=
	    0) {
		return (fail("romankana", "yoon syllables failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "xya lyu xyo xa li xo xtu ltu", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "xya,?,xyu,?,xyo,?,xa,?,xi,?,xo,?,xtsu,?,xtsu") != 0) {
		return (fail("romankana", "small kana aliases failed"));
	}

	romankana_reset(&state);
	ZeroMemory(&buf, sizeof(buf));
	romankana_feed(&state, "va vi vu ve vo", tokenbuf_emit, &buf);
	romankana_flush(&state, tokenbuf_emit, &buf);
	if (strcmp(buf.text, "va,?,vi,?,vu,?,ve,?,vo") != 0) {
		return (fail("romankana", "vu syllables failed"));
	}
	fprintf(stderr, "selftest: romankana ok\n");
	return (SUCCESS);
}

static int test_keyboard_paste_speed_pacing(void) {
	const BOOL saved_n80 = memoryva_pc8001;
	const UINT8 saved_mode = memoryva_88_mode;
	const UINT8 saved_input = sysportva.a;
	const UINT8 saved_preference = np2cfg.v1v2_standard;
	const char *problem = NULL;
	UINT mode;

	/* The live/restored latch, not a pending menu choice, owns the interval. */
	for (mode = 0; mode < 6 && problem == NULL; mode++) {
		static const UINT floors[] = {2, 2, 3, 5, 2, 4};
		const UINT expected = floors[mode];
		UINT frame;
		UINT32 now = SDL_GetTicks() + 1000;

		memoryva_88_mode = mode >= 2;
		memoryva_pc8001 = mode >= 4;
		sysportva.a = (saved_input & ~0x20) | ((mode & 1) ? 0 : 0x20);
		np2cfg.v1v2_standard = (mode & 1) ? 0 : 1;
		if (kbdpaste_frames_per_event() != expected || kbdpaste_interval_ms() != 20) {
			problem = "M132_PASTE_SPEED_POLICY";
			break;
		}
		/* Do not carry a preceding mode's last transition into the timed run. */
		for (frame = 0; frame < 5; frame++) {
			matrix_scan_frame();
		}
		if (!kbdpaste_start_text("CLS:PRINT \"RUNTIME SPEED QA\":PRINT \"QAEND0\"")) {
			problem = "M132_PASTE_FIXTURE_START";
			break;
		}
		/* 43 characters; each shifted one also has Shift make/break. */
		const UINT end = expected * (43 + 36) * 2;
		for (frame = 1; frame <= end; frame++) {
			matrix_scan_frame();
			kbdpaste_frame();
			now += kbdpaste_interval_ms();
			kbdpaste_tick(now, TRUE);
			if (kbdpaste_active() != (frame < end)) {
				problem = "M132_PASTE_PHASE_FRAME_FLOOR";
				break;
			}
		}
		kbdpaste_cancel();
	}
	kbdpaste_cancel();
	memoryva_pc8001 = saved_n80;
	memoryva_88_mode = saved_mode;
	sysportva.a = saved_input;
	np2cfg.v1v2_standard = saved_preference;
	if (problem != NULL) {
		return fail("keyboard-paste", problem);
	}
	return SUCCESS;
}

static int test_keyboard_mapping(void) {
	char printable[96];
	KBDPASTE_ACTION actions[96];
	size_t count;
	UINT skipped;
	UINT index;

	if (kbdmap_selftest() != SUCCESS) {
		return (fail("keyboard-map", "mapping lookup/persistence failed"));
	}
	if (test_romankana() != SUCCESS) {
		return (FAILURE);
	}
	for (index = 0; index < 95; index++) {
		printable[index] = (char)(0x20 + index);
	}
	printable[95] = '\0';
	count = kbdpaste_map_text(printable, actions, NELEMENTS(actions), &skipped);
	if ((count != 95) || (skipped != 0)) {
		return (fail("keyboard-paste", "printable ASCII coverage failed"));
	}
	count = kbdpaste_map_text("aA0@\"=_\\~", actions, NELEMENTS(actions), &skipped);
	if ((count != 9) || (skipped != 0) || (actions[0].guest_code != kbdmap_guest_code(KBDROLE_A)) ||
	    actions[0].shift || (actions[1].guest_code != kbdmap_guest_code(KBDROLE_A)) ||
	    !actions[1].shift || (actions[2].guest_code != kbdmap_guest_code(KBDROLE_0)) ||
	    actions[2].shift || (actions[3].guest_code != kbdmap_guest_code(KBDROLE_AT)) ||
	    actions[3].shift || (actions[4].guest_code != kbdmap_guest_code(KBDROLE_2)) ||
	    !actions[4].shift || (actions[5].guest_code != kbdmap_guest_code(KBDROLE_MINUS)) ||
	    !actions[5].shift || (actions[6].guest_code != kbdmap_guest_code(KBDROLE_UNDERSCORE)) ||
	    !actions[6].shift || (actions[7].guest_code != kbdmap_guest_code(KBDROLE_YEN)) ||
	    actions[7].shift || (actions[8].guest_code != kbdmap_guest_code(KBDROLE_AT)) ||
	    !actions[8].shift) {
		return (fail("keyboard-paste", "guest chord mapping failed"));
	}
	count = kbdpaste_map_text("a\rb\nc\r\nd", actions, NELEMENTS(actions), &skipped);
	if ((count != 7) || (skipped != 0) || (actions[0].guest_code != kbdmap_guest_code(KBDROLE_A)) ||
	    (actions[1].guest_code != kbdmap_guest_code(KBDROLE_RETURNL)) ||
	    (actions[3].guest_code != kbdmap_guest_code(KBDROLE_RETURNL)) ||
	    (actions[5].guest_code != kbdmap_guest_code(KBDROLE_RETURNL))) {
		return (fail("keyboard-paste", "CR/LF normalization failed"));
	}
	count = kbdpaste_map_text("a\t\xc3\xa9", actions, NELEMENTS(actions), &skipped);
	if ((count != 1) || (skipped != 2) || (actions[0].guest_code != kbdmap_guest_code(KBDROLE_A)) ||
	    (kbdpaste_interval_ms() != 20)) {
		return (fail("keyboard-paste", "UTF-8 skip or pacing failed"));
	}
	/* M106: a scripted paste runs even while the GUI holds the keyboard.
	 * M115: each key event also waits for guest frames, so that a released
	 * key is seen before the same key is pressed again. */
	if (kbdpaste_start_text("ab")) {
		UINT32 now = SDL_GetTicks() + 4 * kbdpaste_interval_ms();
		UINT frame;

		for (index = 0; index < 8; index++) {
			kbdpaste_tick(now, TRUE);
			now += kbdpaste_interval_ms();
		}
		if (!kbdpaste_active()) {
			kbdpaste_cancel();
			return (fail("keyboard-paste", "key events without guest frames"));
		}
		for (index = 0; (index < 16) && kbdpaste_active(); index++) {
			for (frame = 0; frame < kbdpaste_frames_per_event(); frame++) {
				kbdpaste_frame();
			}
			kbdpaste_tick(now, TRUE);
			now += kbdpaste_interval_ms();
		}
		if (kbdpaste_active()) {
			kbdpaste_cancel();
			return (fail("keyboard-paste", "scripted paste held by GUI keyboard focus"));
		}
	} else {
		return (fail("keyboard-paste", "scripted paste did not start"));
	}
	fprintf(stderr, "selftest: keyboard paste mapping ok\n");
	fprintf(stderr, "selftest: keyboard mapping ok\n");
	return (SUCCESS);
}

static int test_mouse_state(void) {
	VAEG_MOUSE_STATE state;
	SINT16 x;
	SINT16 y;
	BYTE buttons;
	BYTE saved_f12;

	vaeg_mouse_state_initialize(&state);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 1);
	if ((x != 0) || (y != 0) || (buttons != VAEG_MOUSE_RELEASED)) {
		return (fail("mouse", "initial state is not released"));
	}
	vaeg_mouse_state_motion(&state, 20, -20);
	vaeg_mouse_state_button(&state, VAEG_MOUSE_BUTTON_LEFT, TRUE);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 1);
	if ((x != 0) || (y != 0) || (buttons != VAEG_MOUSE_RELEASED)) {
		return (fail("mouse", "inactive input was accepted"));
	}

	vaeg_mouse_state_set_active(&state, TRUE);
	vaeg_mouse_state_motion(&state, 3, -5);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 0);
	if ((x != 1) || (y != -2)) {
		return (fail("mouse", "relative movement scaling failed"));
	}
	vaeg_mouse_state_getstat(&state, &x, &y, 1);
	vaeg_mouse_state_motion(&state, 1, -1);
	vaeg_mouse_state_getstat(&state, &x, &y, 1);
	if ((x != 1) || (y != -1)) {
		return (fail("mouse", "relative movement remainder was lost"));
	}

	vaeg_mouse_state_button(&state, VAEG_MOUSE_BUTTON_LEFT, TRUE);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 0);
	if (buttons != VAEG_MOUSE_RIGHTBIT) {
		return (fail("mouse", "left button is not active-low"));
	}
	vaeg_mouse_state_button(&state, VAEG_MOUSE_BUTTON_RIGHT, TRUE);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 0);
	if (buttons != 0) {
		return (fail("mouse", "right button is not active-low"));
	}
	vaeg_mouse_state_button(&state, VAEG_MOUSE_BUTTON_LEFT, FALSE);
	vaeg_mouse_state_button(&state, VAEG_MOUSE_BUTTON_RIGHT, FALSE);
	buttons = vaeg_mouse_state_getstat(&state, &x, &y, 0);
	if (buttons != VAEG_MOUSE_RELEASED) {
		return (fail("mouse", "button release failed"));
	}

	state.x = ((SINT64)INT16_MAX + 1) * 2;
	vaeg_mouse_state_getstat(&state, &x, &y, 1);
	if (x != INT16_MAX) {
		return (fail("mouse", "large movement was not clamped"));
	}
	vaeg_mouse_state_getstat(&state, &x, &y, 1);
	if (x != 1) {
		return (fail("mouse", "clamped movement remainder was lost"));
	}
	state.x = INT64_MAX - 1;
	vaeg_mouse_state_motion(&state, INT32_MAX, 0);
	if (state.x != INT64_MAX) {
		return (fail("mouse", "movement accumulator overflowed"));
	}
	vaeg_mouse_state_reset(&state);
	if (!state.active || (state.x != 0) || (state.y != 0) ||
	    (state.buttons != VAEG_MOUSE_RELEASED)) {
		return (fail("mouse", "reset did not release active state"));
	}
	vaeg_mouse_state_set_active(&state, FALSE);
	if (state.active || (state.buttons != VAEG_MOUSE_RELEASED)) {
		return (fail("mouse", "capture disable did not release state"));
	}

	saved_f12 = np2oscfg.F12KEY;
	np2oscfg.F12KEY = 0;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != KBDMAP_NC) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 Mouse binding leaked a guest key"));
	}
	np2oscfg.F12KEY = 1;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != 0x61) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 COPY binding changed"));
	}
	np2oscfg.F12KEY = 2;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != 0x60) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 STOP binding changed"));
	}
	np2oscfg.F12KEY = 3;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != 0x4d) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 keypad-equal binding changed"));
	}
	np2oscfg.F12KEY = 4;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != 0x4f) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 keypad-comma binding changed"));
	}
	np2oscfg.F12KEY = 5;
	if (kbdmap_lookup(SDL_SCANCODE_F12) != 0x5a) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 PC-key binding changed"));
	}
	np2oscfg.F12KEY = KBDMAP_F12_FULL_SPEED;
	if ((kbdmap_lookup(SDL_SCANCODE_F12) != KBDMAP_NC) ||
	    (kbdmap_special_action(SDL_SCANCODE_F12) != KBDMAP_SPECIAL_FAST_FORWARD)) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 full-speed binding changed"));
	}
	np2oscfg.F12KEY = KBDMAP_F12_SCREENSHOT;
	if ((kbdmap_lookup(SDL_SCANCODE_F12) != KBDMAP_NC) ||
	    (kbdmap_special_action(SDL_SCANCODE_F12) != KBDMAP_SPECIAL_SCREENSHOT)) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 screenshot binding changed"));
	}
	/* M110: F12 can pause and resume instead of the menu-bar button. */
	np2oscfg.F12KEY = KBDMAP_F12_PAUSE;
	if ((kbdmap_lookup(SDL_SCANCODE_F12) != KBDMAP_NC) ||
	    (kbdmap_special_action(SDL_SCANCODE_F12) != KBDMAP_SPECIAL_PAUSE)) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 pause binding changed"));
	}
	/* M125: F12 as クイックセーブ (Shift+F12 loads) */
	np2oscfg.F12KEY = KBDMAP_F12_QUICKSAVE;
	if ((kbdmap_lookup(SDL_SCANCODE_F12) != KBDMAP_NC) ||
	    (kbdmap_special_action(SDL_SCANCODE_F12) != KBDMAP_SPECIAL_QUICKSAVE)) {
		np2oscfg.F12KEY = saved_f12;
		return (fail("mouse", "F12 quick-save binding changed"));
	}
	np2oscfg.F12KEY = saved_f12;
	fprintf(stderr, "selftest: mouse state ok\n");
	return (SUCCESS);
}

static void program_opn_test_voice(void) {
	static const REG8 slots[] = {0x00, 0x04, 0x08, 0x0c};
	UINT index;

	for (index = 0; index < NELEMENTS(slots); index++) {
		opngen_setreg(0, 0x30 + slots[index], 0x01);
		opngen_setreg(0, 0x40 + slots[index], 0x00);
		opngen_setreg(0, 0x50 + slots[index], 0x1f);
		opngen_setreg(0, 0x60 + slots[index], 0x00);
		opngen_setreg(0, 0x70 + slots[index], 0x00);
		opngen_setreg(0, 0x80 + slots[index], 0x0f);
		opngen_setreg(0, 0x90 + slots[index], 0x00);
	}
	opngen_setreg(0, 0xa0, 0x98);
	opngen_setreg(0, 0xa4, 0x22);
	opngen_setreg(0, 0xb0, 0x07);
	opngen_setreg(0, 0xb4, 0xc0);
	opngen_keyon(0, 0xf0);
}

static int test_sound_options(void) {
	if (!vaeg_sound_rate_valid(11025) || !vaeg_sound_rate_valid(22050) ||
	    !vaeg_sound_rate_valid(44100) || vaeg_sound_rate_valid(0) || vaeg_sound_rate_valid(48000)) {
		return (fail("sound-options", "sampling-rate validation failed"));
	}
	if (!vaeg_sound_buffer_valid(40) || !vaeg_sound_buffer_valid(1000) ||
	    vaeg_sound_buffer_valid(39) || vaeg_sound_buffer_valid(1001) ||
	    (vaeg_sound_buffer_clamp(39) != 40) || (vaeg_sound_buffer_clamp(1001) != 1000) ||
	    (vaeg_sound_buffer_clamp(200) != 200)) {
		return (fail("sound-options", "buffer validation failed"));
	}
	if ((vaeg_sound_buffer_samples(44100, 40, 2) != 1024) ||
	    (vaeg_sound_buffer_samples(22050, 500, 2) != 8192) ||
	    (vaeg_sound_buffer_samples(48000, 40, 2) != 0) ||
	    (vaeg_sound_buffer_samples(44100, 39, 2) != 0) ||
	    (vaeg_sound_buffer_samples(44100, 40, 0) != 0)) {
		return (fail("sound-options", "buffer sample calculation failed"));
	}
	fprintf(stderr, "selftest: sound options ok\n");
	return (SUCCESS);
}

static int opn_backend_produces_audio(UINT backend, REG8 channels, UINT flags) {
	SINT32 pcm[4096 * 2];
	UINT index;

	opngen_setbackend(backend);
	opngen_reset();
	opngen_setcfg(channels, flags);
	opngen_setvol(64);
	program_opn_test_voice();
	ZeroMemory(pcm, sizeof(pcm));
	opngen_getpcm(NULL, pcm, NELEMENTS(pcm) / 2);
	for (index = 0; index < NELEMENTS(pcm); index++) {
		if (pcm[index] != 0) {
			return (SUCCESS);
		}
	}
	return (FAILURE);
}

/* M177: the VA's YM2203 has no ID register: software that reads FFh to
 * find an OPNA must get 01h only from the OPNA board. */
static REG8 va_sound_read(REG8 reg) {
	iocore_out8(0x44, reg);
	return (iocore_inp8(0x45));
}

static int test_va_opn_id_register(void) {
	int result = SUCCESS;

	iocore_create();
	if (iocore_build() != SUCCESS) {
		return (fail("va-opn-id", "iocore build failed"));
	}
	fmboard_reset(FMBOARD_VA_OPN);
	fmboard_bind();
	if ((va_sound_read(0xff) != 0x00) || (va_sound_read(0x10) != 0x00) ||
	    (va_sound_read(0xb0) != 0x00)) {
		result = fail("va-opn-id", "OPN answered with an OPNA ID or an FM register");
	}
	iocore_out8(0x44, 0x08);
	iocore_out8(0x45, 0x0c);
	if ((result == SUCCESS) && (va_sound_read(0x08) != 0x0c)) {
		result = fail("va-opn-id", "OPN SSG register read-back failed");
	}
	iocore_create();
	if ((result == SUCCESS) && (iocore_build() == SUCCESS)) {
		fmboard_reset(FMBOARD_VA_OPNA);
		fmboard_bind();
		if (va_sound_read(0xff) != 0x01) {
			result = fail("va-opn-id", "OPNA ID register did not read 01h");
		}
	}
	sound_reset();
	fmboard_reset(FMBOARD_VA_OPN);
	return (result);
}

/* M180: the PC-8801 family's averaged S memory waits. */
/*
 * PC-8801 BEEP (M180): the non-VA PC-8801 gets the 0/1 AND of a free-running
 * 2.4 kHz oscillator and the BEEP bit; the VA keeps its symmetric buzzer.
 */
static int test_88_beep_unipolar(void) {
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT saved_vol = beepcfg.vol;
	_BEEP saved_beep;
	SINT32 pcm[2 * 64];
	SINT32 low;
	SINT32 high;
	UINT i;
	int pass;
	const char *problem = NULL;

	saved_beep = beep;
	beepcfg.vol = 2 << BEEPVOL_SHIFT;
	for (pass = 0; pass < 2; pass++) {
		memoryva_pc8801 = (pass == 0);
		memoryva_pc8001 = FALSE;
		beep.mode = 1;
		beep.hz = 0x1000; /* a period of four samples */
		beep.cnt = 0;
		beep.lastenable = 1;
		beep.events = 0;
		ZeroMemory(pcm, sizeof(pcm));
		beep_getpcm(&beep, pcm, 64);
		low = high = pcm[0];
		for (i = 0; i < 64; i++) {
			low = min(low, pcm[i * 2]);
			high = max(high, pcm[i * 2]);
		}
		if ((pass == 0) && ((low != 0) || (high <= 0)))
			problem = "M180_BEEP_PC8801_NOT_UNIPOLAR";
		if ((pass == 1) && !problem && ((low >= 0) || (high <= 0)))
			problem = "M180_BEEP_VA_NOT_SYMMETRIC";
	}
	memoryva_pc8801 = TRUE;
	beep.lastenable = 0;
	beep.events = 0;
	beep.cnt = 0;
	ZeroMemory(pcm, sizeof(pcm));
	beep_getpcm(&beep, pcm, 16);
	if (!problem && (beep.cnt != (UINT16)(16 * 4 * 0x1000)))
		problem = "M180_BEEP_OSCILLATOR_NOT_FREE_RUNNING";
	for (i = 0; i < 16 && !problem; i++) {
		if (pcm[i * 2] != 0)
			problem = "M180_BEEP_OFF_NOT_SILENT";
	}
	beep = saved_beep;
	beepcfg.vol = saved_vol;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-beep", problem) : SUCCESS;
}

/*
 * M182: the sound stream is shared by the emulation thread and the SDL audio
 * callback. Its critical section is a real lock, and an underrun at the
 * callback is covered with silence: no generator runs there and the guest
 * sound clock is left alone.
 */
static UINT stream_lock_generator_calls;

static void SOUNDCALL stream_lock_count_generator(void *hdl, SINT32 *pcm, UINT count) {
	stream_lock_generator_calls++;
	(void)hdl;
	(void)pcm;
	(void)count;
}

static int test_sound_stream_lock(void) {
	const char *problem = NULL;
	SOUNDSTREAMSTATE before;
	SOUNDSTREAMSTATE after;
	const SINT32 *pcm;
	UINT32 saved_lastclock;
	UINT fill;
	UINT i;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	soundmng_stop();
	if (sound_get_stream_state(&before) != SUCCESS) {
		problem = "M182_STREAM_MISSING";
	}
#if !defined(SOUND_CRITICAL)
	if (!problem) {
		problem = "M182_SNDCSEC_EMPTY";
	}
#else
	if (!problem) {
		SNDCSEC_ENTER;
		if (pthread_mutex_trylock(&sndcsec) != EBUSY) {
			problem = "M182_SNDCSEC_NOT_EXCLUSIVE";
		}
		SNDCSEC_LEAVE;
	}
#endif
	if (!problem) {
		/* An empty stream: everything beyond the reserve is an underrun. */
		sound_reset();
		sound_streamregist(NULL, stream_lock_count_generator);
		stream_lock_generator_calls = 0;
		saved_lastclock = soundcfg.lastclock;
		soundcfg.lastclock = saved_lastclock + 12345;
		(void)sound_get_stream_state(&before);
		fill = before.remain_samples - before.reserve_samples;
		/* The stream lock is held from sound_pcmlock to sound_pcmunlock:
		 * inspect the filled block in between, the counters after. */
		pcm = sound_pcmlock();
		if (pcm == NULL) {
			problem = "M182_STREAM_MISSING";
		} else {
			for (i = 0; (i < fill * 2) && !problem; i++) {
				if (pcm[i] != 0) {
					problem = "M182_UNDERRUN_NOT_SILENT";
				}
			}
			sound_pcmunlock(pcm);
			(void)sound_get_stream_state(&after);
			if (!problem && (stream_lock_generator_calls != 0)) {
				problem = "M182_UNDERRUN_GENERATED";
			}
			if (!problem && (soundcfg.lastclock != saved_lastclock + 12345)) {
				problem = "M182_UNDERRUN_MOVED_CLOCK";
			}
			if (!problem &&
			    (after.generated_sample_count != before.generated_sample_count + fill)) {
				problem = "M182_UNDERRUN_NOT_FILLED";
			}
		}
		soundcfg.lastclock = saved_lastclock;
		sound_reset();
	}
	pccore_term();
	return problem ? fail("sound-stream-lock", problem) : SUCCESS;
}

/*
 * M181: machine clocks convert to sample positions without truncating the
 * ratio: a second of clocks is a second of samples, and a frame of clocks
 * lands within 1/65536 sample of its exact position.
 */
static int test_beep_clock_position(void) {
	const UINT saved_rate = beepcfg.rate;
	const UINT32 saved_clock = pccore.realclock;
	const char *problem = NULL;
	SINT64 frame_exact;
	SINT32 position;

	beepcfg.rate = 22050;
	pccore.realclock = 7987200;
	position = beep_clocks_to_position((SINT32)pccore.realclock);
	if ((position < 22050 * 65536 - 1) || (position > 22050 * 65536 + 1)) {
		problem = "M181_BEEP_CLOCK_POSITION";
	}
	/* an 18.05 ms frame: 144169.96 clocks, 398.0 samples */
	frame_exact = (SINT64)144170 * 22050 * 65536 / 7987200;
	position = beep_clocks_to_position(144170);
	if (!problem && ((position < frame_exact - 1) || (position > frame_exact + 1))) {
		problem = "M181_BEEP_CLOCK_POSITION_FRAME";
	}
	beepcfg.rate = saved_rate;
	pccore.realclock = saved_clock;
	return problem ? fail("beep-clock-position", problem) : SUCCESS;
}

/* Compare a sync at sample 32 with uninterrupted synthesis. The sync can
 * already know about edges in [32,33); subsequent clocks start at 32. */
static int test_portsound_sync(void) {
	enum { ONE = 65536, CUT = 32, N = 80 };
	static const int offsets[] = {-ONE / 4, 0, 1, ONE / 4, ONE / 2, ONE - 1, ONE + ONE / 4};
	const _BEEP saved_beep = beep, saved_fbeep = fbeep;
	const BEEPCFG saved_cfg = beepcfg;
	const char *problem = NULL;
	SINT32 reference[2 * N], split[2 * N];
	UINT i;

	beep_setvol(2);
	for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]) && !problem; i++) {
		const int edge = CUT * ONE + offsets[i];
		const int times[] = {edge - 13 * ONE, edge, edge + 13 * ONE, edge + 26 * ONE};
		int j, pass;

		for (pass = 0; pass < 2; pass++) {
			SINT32 *pcm = pass ? split : reference;
			int start = 0, previous = 0;

			ZeroMemory(pcm, sizeof(split));
			ZeroMemory(&fbeep, sizeof(fbeep));
			beep_portsound_reset();
			for (j = 0; j < 4; j++) {
				if (pass && !start && times[j] >= (CUT + 1) * ONE) {
					beep_getpcm(&fbeep, pcm, CUT);
					beep_eventreset();
					start = CUT;
					previous = CUT * ONE;
				}
				fbeep.enable ^= 1;
				fbeep.event[fbeep.events].clock = times[j] - previous;
				fbeep.event[fbeep.events++].enable = fbeep.enable;
				previous = times[j];
			}
			beep_getpcm(&fbeep, pcm + 2 * start, N - start);
		}
		if (memcmp(reference, split, sizeof(split))) {
			problem = "M209_PORTSOUND_SYNC_PCM";
		}
		/* The filter delays each midpoint by eight samples; output index
		 * zero is the end of sample one. Check all four crossings. */
		j = 0;
		for (int k = 1; k < N && !problem; k++) {
			const double a = split[2 * k - 2], b = split[2 * k];
			if ((a < 1024) != (b < 1024)) {
				const double at = k - 8 + (1024 - a) / (b - a);
				if (j >= 4 || fabs(at - (double)times[j] / ONE) > 0.1) {
					problem = "M209_PORTSOUND_SYNC_POSITION";
				}
				j++;
			}
		}
		if (!problem && j != 4) {
			problem = "M209_PORTSOUND_SYNC_COUNT";
		}
	}
	/* Two edges in the remainder, then a distant rise in the same
	 * recording request. A buffer boundary is not an event reset. */
	for (int pass = 0; pass < 2 && !problem; pass++) {
		SINT32 *pcm = pass ? split : reference;

		ZeroMemory(pcm, sizeof(split));
		ZeroMemory(&fbeep, sizeof(fbeep));
		beep_portsound_reset();
		fbeep.events = 3;
		fbeep.event[0].clock = CUT * ONE + ONE / 4;
		fbeep.event[0].enable = 1;
		fbeep.event[1].clock = 3 * ONE / 4 - 1;
		fbeep.event[2].clock = 24 * ONE;
		fbeep.event[2].enable = fbeep.enable = 1;
		if (pass) {
			beep_getpcm(&fbeep, pcm, CUT);
			if (fbeep.events != 1 || fbeep.lastenable) {
				problem = "M209_PORTSOUND_SYNC_QUEUE";
			}
			beep_getpcm(&fbeep, pcm + 2 * CUT, N - CUT);
		} else {
			beep_getpcm(&fbeep, pcm, N);
		}
	}
	if (!problem && (memcmp(reference, split, sizeof(split)) || split[2 * N - 2] != 2048)) {
		problem = "M209_PORTSOUND_SYNC_CHUNK";
	}
	if (!problem) {
		ZeroMemory(split, sizeof(split));
		beep_setvol(1);
		beep_getpcm(&fbeep, split, CUT);
		if (split[2 * CUT - 2] != 1024) {
			problem = "M209_PORTSOUND_VOLUME";
		}
		beep_setlevel(0);
		beep_getpcm(&fbeep, split, CUT);
		fbeep.enable = 0;
		beep_eventreset(); /* low while muted */
		beep_setvol(2);
		ZeroMemory(split, sizeof(split));
		beep_getpcm(&fbeep, split, CUT);
		if (!problem && (split[0] || split[2 * CUT - 2])) {
			problem = "M209_PORTSOUND_MUTE";
		}
	}
	beep_portsound_reset();
	beep = saved_beep;
	fbeep = saved_fbeep;
	beepcfg = saved_cfg;
	return problem ? fail("portsound-sync", problem) : SUCCESS;
}

/*
 * M181: the port sound (40h bit 7) is synthesised as band-limited steps.
 * A square wave of 46.5 samples a period repeats every 93 samples: its own
 * harmonics fall on the even multiples of rate / 93, the harmonics folded
 * at the Nyquist frequency on the odd ones. Averaging the level over each
 * sample leaves those about -29 dB below the tone; require -60 dB. The
 * mean level is half the amplitude.
 */
static int test_88_portsound_bandlimit(void) {
	enum { CHUNK = 128, SKIP = 512, BLOCKS = 40, SEGMENT = 93 * BLOCKS, TOTAL = SKIP + SEGMENT + CHUNK };
	const UINT saved_vol = beepcfg.vol;
	const SINT32 half_period = 23 * 65536 + 16384; /* 23.25 samples, in 1/65536 sample */
	static SINT32 samples[TOTAL];
	_BEEP saved_fbeep;
	SINT32 pcm[2 * CHUNK];
	SINT64 next_edge = 7 * 65536 + 12345; /* an arbitrary phase */
	SINT32 amplitude;
	double harmonic = 0.0;
	double folded = 0.0;
	double mean = 0.0;
	const char *problem = NULL;
	int enable = 0;
	int filled = 0;
	int j;
	int i;

	saved_fbeep = fbeep;
	beepcfg.vol = 2 << BEEPVOL_SHIFT;
	amplitude = (SINT32)((beepcfg.vol << 10) >> BEEPVOL_SHIFT);
	ZeroMemory(&fbeep, sizeof(fbeep));
	beep_portsound_reset();
	while (filled + CHUNK <= TOTAL) {
		const SINT64 start = (SINT64)filled * 65536;
		const SINT64 end = start + (SINT64)CHUNK * 65536;
		SINT64 previous = start;

		fbeep.events = 0;
		while ((next_edge < end) && (fbeep.events < BEEPEVENT_MAX)) {
			enable ^= 1;
			fbeep.event[fbeep.events].clock = (SINT32)(next_edge - previous);
			fbeep.event[fbeep.events].enable = enable;
			fbeep.events++;
			previous = next_edge;
			next_edge += half_period;
		}
		ZeroMemory(pcm, sizeof(pcm));
		beep_getpcm(&fbeep, pcm, CHUNK);
		for (i = 0; i < CHUNK; i++) {
			samples[filled + i] = pcm[i * 2];
		}
		filled += CHUNK;
	}
	for (i = 0; i < SEGMENT; i++) {
		mean += samples[SKIP + i];
	}
	mean /= SEGMENT;
	for (j = 1; j <= 46; j++) { /* up to the Nyquist frequency */
		const double w = 2.0 * 3.14159265358979323846 * j / 93.0;
		double re = 0.0;
		double im = 0.0;
		for (i = 0; i < SEGMENT; i++) {
			const double v = samples[SKIP + i] - mean;
			re += v * cos(w * i);
			im += v * sin(w * i);
		}
		if (j & 1) {
			folded += re * re + im * im;
		} else {
			harmonic += re * re + im * im;
		}
	}
	if ((harmonic <= 0.0) || (folded > harmonic * 1e-6)) {
		problem = "M181_PORTSOUND_ALIASING";
	} else if (fabs(mean - amplitude / 2.0) > amplitude / 100.0) {
		problem = "M181_PORTSOUND_LEVEL";
	}
	/* A falling edge lost between calls (as when a call is split and the
	 * remaining events are dropped): the next edges still end at zero. */
	if (!problem) {
		beep_portsound_reset();
		ZeroMemory(&fbeep, sizeof(fbeep));
		fbeep.events = 1;
		fbeep.event[0].clock = 10 * 65536;
		fbeep.event[0].enable = 1;
		ZeroMemory(pcm, sizeof(pcm));
		beep_getpcm(&fbeep, pcm, CHUNK);
		fbeep.lastenable = 0; /* the fall was dropped */
		fbeep.events = 2;
		fbeep.event[0].clock = 5 * 65536;
		fbeep.event[0].enable = 1;
		fbeep.event[1].clock = 15 * 65536;
		fbeep.event[1].enable = 0;
		ZeroMemory(pcm, sizeof(pcm));
		beep_getpcm(&fbeep, pcm, CHUNK);
		if ((pcm[(CHUNK - 1) * 2] > amplitude / 100) || (pcm[(CHUNK - 1) * 2] < -amplitude / 100)) {
			problem = "M181_PORTSOUND_OFFSET";
		}
	}
	beep_portsound_reset();
	fbeep = saved_fbeep;
	beepcfg.vol = saved_vol;
	return problem ? fail("88-portsound", problem) : SUCCESS;
}

/*
 * M215: at S the PC-8801's main CPU loses 6 clocks of 4 MHz per text byte
 * (n80_crtc_bus_stall) in the display period; nothing at H, once the text
 * display stops, with the DMA or the CRTC, or on the VA.
 */
/*
 * M185: the display state of the independent CRTC saves and loads at both
 * frame profiles. At 24 kHz (PC-8801, hires = 1) the save failed with
 * M144A_N80_DISP_STATE because the clock binding fixed hires = 0.
 */
static int test_88_disp_state_hires(void) {
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_crt = videova.crtmode;
	const UPD3301 saved_crtc = n80_crtc;
	const char *problem = NULL;
	uint8_t state[N80_DISP_STATE_SIZE];
	uint8_t bad[N80_DISP_STATE_SIZE];
	int hires;

	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	for (hires = 0; hires <= 1 && !problem; hires++) {
		videova.crtmode = (UINT8)hires;
		n80_crtc_reset();
		n80_crtc_advance_machine(1000); /* the monitor profile is applied as the device runs */
		if (n80_crtc.hires != hires) {
			problem = hires ? "M185_DISP_STATE_PROFILE_24K" : "M185_DISP_STATE_PROFILE_15K";
		} else if (n80_crtc_state_encode(state, sizeof(state)) != PC88_STATE_OK) {
			problem = hires ? "M185_DISP_STATE_24K_SAVE" : "M185_DISP_STATE_15K_SAVE";
		} else if (!n80_crtc_disp_state_valid(state, sizeof(state))) {
			problem = hires ? "M185_DISP_STATE_24K_VALID" : "M185_DISP_STATE_15K_VALID";
		} else {
			/* Load into a device left at the other profile. */
			upd3301_clock_configure(&n80_crtc, 3993600u, !hires); /* the CRTC crystal */
			if (n80_crtc_state_decode(state, sizeof(state)) != PC88_STATE_OK) {
				problem = hires ? "M185_DISP_STATE_24K_LOAD" : "M185_DISP_STATE_15K_LOAD";
			} else if (n80_crtc.hires != hires) {
				problem = "M185_DISP_STATE_HIRES_LOST";
			} else {
				/* Single mutation: another crystal is refused, and the device is untouched. */
				memcpy(bad, state, sizeof(bad));
				bad[16] ^= 1;
				if (n80_crtc_disp_state_valid(bad, sizeof(bad)) ||
				    n80_crtc_state_decode(bad, sizeof(bad)) != PC88_STATE_BINDING) {
					problem = "M185_DISP_STATE_CLOCK_ACCEPTED";
				}
			}
		}
	}
	n80_crtc_reset();
	n80_crtc = saved_crtc;
	videova.crtmode = saved_crt;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-disp-state-hires", problem) : SUCCESS;
}

static int test_88_bus_share(void) {
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UPD3301 saved_crtc = n80_crtc;
	const char *problem = NULL;
	UINT8 saved_model;
	UINT64 frame;
	UINT64 expected;
	UINT64 total;
	const UINT8 saved_a = sysportva.a;
	int i;

	sysportva.a &= (UINT8)~0x20; /* S */
	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	n80_crtc_reset(); /* 80 columns, 25 rows, 20 attribute pairs, 15 kHz */
	n80_crtc.dma_started = 1;
	n80_crtc.display_started = 1;
	frame = (UINT64)pccore.realclock * upd3301_cycle_us(&n80_crtc) / 1000000u;
	expected = (UINT64)pccore.realclock * (25 * 120 * 6) / 3993600u;
	(void)n80_crtc_bus_stall(0);
	total = 0;
	for (i = 1; i <= 100; i++) {
		total += n80_crtc_bus_stall((SINT32)(frame * i / 100));
	}
	if ((pccore.realclock == 0) || (total + expected / 100 < expected) || (total > expected + expected / 100))
		problem = "M215_BUS_FRAME_SHARE";
	n80_crtc.dma_started = 0;
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 2)) != 0)
		problem = "M215_BUS_DMA_STOPPED_CHARGED";
	n80_crtc.dma_started = 1;
	n80_crtc.display_started = 0; /* a CRTC reset left unrestarted */
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 3)) != 0)
		problem = "M215_BUS_DISPLAY_STOPPED_CHARGED";
	n80_crtc.display_started = 1;
	sysportva.a |= 0x20; /* H */
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 4)) != 0)
		problem = "M215_BUS_H_CHARGED";
	sysportva.a &= (UINT8)~0x20;
	memoryva_pc8801 = FALSE; /* the VA */
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 6)) != 0)
		problem = "M180_BUS_VA_CHARGED";
	/* M210: the PC-8001mkII/SR lose 6 clocks of 4 MHz per text byte, in the
	 * display period only and none once stopped; the plain PC-8001 has no
	 * independent CRTC route and takes none here. */
	memoryva_pc8001 = TRUE;
	saved_model = memoryn80.model;
	memoryn80.model = 1;
	n80_crtc_reset();
	n80_crtc.dma_started = 1;
	n80_crtc.display_started = 1;
	expected = (UINT64)pccore.realclock * (25 * 120 * 6) / 3993600u;
	(void)n80_crtc_bus_stall(0);
	total = 0;
	for (i = 1; i <= 100; i++) {
		total += n80_crtc_bus_stall((SINT32)(frame * i / 100));
	}
	if (!problem && ((total + expected / 100 < expected) || (total > expected + expected / 100)))
		problem = "M210_BUS_PC8001_DISPLAY_SHARE";
	n80_crtc.dma_started = 0;
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 2)) != 0)
		problem = "M210_BUS_PC8001_STOPPED_CHARGED";
	n80_crtc.dma_started = 1;
	memoryn80.model = 0;
	if (!problem && n80_crtc_bus_stall((SINT32)(frame * 6)) != 0)
		problem = "M184_BUS_PC8001_PLAIN_CHARGED";
	memoryn80.model = saved_model;
	sysportva.a = saved_a;
	n80_crtc_reset();
	n80_crtc = saved_crtc;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-bus-share", problem) : SUCCESS;
}

/*
 * M203: a PC-8801 at S (V1S) has no high-speed text RAM: with TMODE clear,
 * F000h-FFFFh is still main RAM and the text DMA reads main RAM. At H, and on
 * the VA in every mode (M131), the high-speed RAM stays.
 */
static int test_88_v1s_text_ram(void) {
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_a = sysportva.a;
	const UINT8 saved_032 = sysportva.port032;
	const UINT8 saved_plane = memoryva_88_plane;
	const BYTE saved_fast = textmem[0x63c8];
	const REG8 saved_main = upd9002_mainram_read(0x1f3c8);
	const PC88_TEXT_MEMORY *text = n80_crtc_memory();
	const char *problem = NULL;
	int pass;

	memoryva_88_mode = TRUE;
	memoryva_pc8001 = FALSE;
	memoryva_88_plane = 3; /* no GVRAM plane */
	sysportva.port032 = (UINT8)(saved_032 & ~0x10); /* TMODE 0 */
	for (pass = 0; pass < 3 && problem == NULL; pass++) {
		/* pass 0: PC-8801 at S; 1: PC-8801 at H; 2: the VA at S */
		const BOOL fast = pass != 0;

		memoryva_pc8801 = pass != 2;
		sysportva.a = (UINT8)(pass == 1 ? (saved_a | 0x20) : (saved_a & ~0x20));
		textmem[0x63c8] = 0x11;
		upd9002_mainram_write(0x1f3c8, 0x22);
		if (memoryva_n88_fast_text() != fast) {
			problem = "M203_V1S_FAST_TEXT_STATE";
		} else if (upd9002_memoryread_va(0x1f3c8) != (fast ? 0x11 : 0x22)) {
			problem = "M203_V1S_CPU_READ";
		} else {
			upd9002_memorywrite_va(0x1f3c8, 0x33);
			if (textmem[0x63c8] != (fast ? 0x33 : 0x11) || upd9002_mainram_read(0x1f3c8) != (fast ? 0x22 : 0x33)) {
				problem = "M203_V1S_CPU_WRITE";
			} else if (text->peek(text->peek_opaque, 0xf3c8) != 0x33) {
				problem = "M203_V1S_DMA_SOURCE";
			}
		}
	}
	textmem[0x63c8] = saved_fast;
	upd9002_mainram_write(0x1f3c8, saved_main);
	memoryva_88_plane = saved_plane;
	sysportva.port032 = saved_032;
	sysportva.a = saved_a;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-v1s-text-ram", problem) : SUCCESS;
}

/*
 * M203: with a PC-8801 model the VA ROM's power-on read of the PC key
 * (port 0Dh bit 2) sees it released, so a held PC key does not start the
 * VA's own setup in V3; from the first compatible-mode entry, and on the
 * VA itself, the key reads as it is.
 */
static int test_88_pc_key_hidden(void) {
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_mode = memoryva_88_mode;
	const UINT8 saved_boot = np2cfg.boot_mode;
	const UINT8 saved_row = keybrd.keymap[0x0d];
	const char *problem = NULL;

	np2cfg.boot_mode = BOOTMODE_V1V2;
	memoryva_88_mode = FALSE;
	keybrd.keymap[0x0d] = (UINT8)(saved_row & ~0x04); /* PC held */
	memoryva_pc8801 = FALSE;
	memctrlva_nmode_reset();
	if ((iocore_inp8(0x0d) & 0x04) != 0) {
		problem = "M203_PC_KEY_VA";
	}
	memoryva_pc8801 = TRUE;
	memctrlva_nmode_reset();
	if ((problem == NULL) && ((iocore_inp8(0x0d) & 0x04) == 0)) {
		problem = "M203_PC_KEY_HIDDEN";
	}
	memctrlva_nmode_compat_entry();
	if ((problem == NULL) && ((iocore_inp8(0x0d) & 0x04) != 0)) {
		problem = "M203_PC_KEY_AFTER_ENTRY";
	}
	keybrd.keymap[0x0d] = saved_row;
	memoryva_pc8801 = saved_8801;
	memoryva_88_mode = saved_mode;
	np2cfg.boot_mode = saved_boot;
	memctrlva_nmode_reset();
	memctrlva_nmode_compat_entry();
	return problem ? fail("88-pc-key-hidden", problem) : SUCCESS;
}

/*
 * M203: the FH and later have a clock switch apart from H/S. Latched at
 * reset for a machine that has it: H/S (IN 31h bit 6, high-speed text RAM)
 * and the clock (IN 6Eh through the VA's speed input, the compatible clock)
 * are independent; elsewhere the clock follows H/S.
 */
static int test_88_clock_switch(void) {
	static const struct {
		BOOL applicable;
		UINT8 standard;
		UINT8 clock;
		BOOL expect_standard;
		BOOL expect_clock4;
	} cases[] = {
	    {TRUE, 1, PCCORE_88_CLOCK_8MHZ, TRUE, FALSE},       /* V1S 8 MHz */
	    {TRUE, 0, PCCORE_88_CLOCK_4MHZ, FALSE, TRUE},       /* V1H 4 MHz */
	    {TRUE, 1, PCCORE_88_CLOCK_4MHZ, TRUE, TRUE},        /* V1S 4 MHz */
	    {TRUE, 0, PCCORE_88_CLOCK_FOLLOW_HS, FALSE, FALSE}, /* H follows: 8 MHz */
	    {FALSE, 1, PCCORE_88_CLOCK_8MHZ, TRUE, TRUE},       /* no switch: S is 4 MHz */
	    {FALSE, 0, PCCORE_88_CLOCK_4MHZ, FALSE, FALSE},     /* no switch: H is 8 MHz */
	};
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_a = sysportva.a;
	const UINT8 saved_standard = np2cfg.v1v2_standard;
	const UINT8 saved_clock = np2cfg.n88_clock;
	const char *problem = NULL;
	UINT i;

	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	for (i = 0; (i < NELEMENTS(cases)) && (problem == NULL); i++) {
		np2cfg.v1v2_standard = cases[i].standard;
		np2cfg.n88_clock = cases[i].clock;
		pccore_set_88_clock(cases[i].applicable);
		if (pccore_88_standard() != cases[i].expect_standard) {
			problem = "M203_CLOCK_HS";
		} else if (pccore_88_clock4() != cases[i].expect_clock4 ||
		           (cases[i].applicable && pccore_88_clock4_setting() != cases[i].expect_clock4) ||
		           ((sysportva.a & 0x20) == 0) != cases[i].expect_clock4) {
			problem = "M203_CLOCK_SPEED";
		} else if (memoryva_n88_fast_text() == cases[i].expect_standard) {
			problem = "M203_CLOCK_TEXT_RAM";
		} else if ((pccore_compat_cpu_clock() * (cases[i].expect_clock4 ? 2u : 1u)) !=
		           pccore_cpu_clock()) {
			problem = "M203_CLOCK_COMPAT";
		}
	}
	/* IN 6Eh on a machine with the switch (PC-8801MA: 90h, 10h); none on
	 * the others. */
	if (problem == NULL) {
		np2cfg.n88_clock = PCCORE_88_CLOCK_4MHZ;
		pccore_set_88_clock(TRUE);
		if (iocore_inp8(0x6e) != 0x90) {
			problem = "M203_CLOCK_6E_4MHZ";
		}
		np2cfg.n88_clock = PCCORE_88_CLOCK_8MHZ;
		pccore_set_88_clock(TRUE);
		if ((problem == NULL) && (iocore_inp8(0x6e) != 0x10)) {
			problem = "M203_CLOCK_6E_8MHZ";
		}
		pccore_set_88_clock(FALSE);
		if ((problem == NULL) && (iocore_inp8(0x6e) != 0xff)) {
			problem = "M203_CLOCK_6E_NONE";
		}
	}
	/* The mkIISR to MR: 4 MHz in every mode; S/H selects the text RAM only
	 * and V2 runs as H. */
	if (problem == NULL) {
		const BOOL saved_v1 = bkupmemva_get_88v1();
		static const struct {
			UINT8 standard;
			BOOL v1;
			BOOL expect_standard;
		} sr[] = {{1, TRUE, TRUE}, {0, TRUE, FALSE}, {1, FALSE, FALSE}};
		UINT j;

		np2cfg.n88_clock = PCCORE_88_CLOCK_FOLLOW_HS;
		for (j = 0; (j < NELEMENTS(sr)) && (problem == NULL); j++) {
			np2cfg.v1v2_standard = sr[j].standard;
			bkupmemva_set_88v1(sr[j].v1);
			pccore_set_88_clock(FALSE);
			pccore_set_88_fixed_4mhz();
			if (pccore_88_standard() != sr[j].expect_standard ||
			    memoryva_n88_fast_text() == sr[j].expect_standard) {
				problem = "M203_SR_HS";
			} else if (!pccore_88_clock4() || pccore_88_clock_switch() ||
			           iocore_inp8(0x6e) != 0xff) {
				problem = "M203_SR_CLOCK";
			} else if (((iocore_inp8(0x31) & 0x40) == 0) != sr[j].expect_standard) {
				problem = "M203_SR_PORT31";
			}
		}
		bkupmemva_set_88v1(saved_v1);
		pccore_set_88_clock(FALSE);
	}
	/* The PC-8801/mkII (V1 only): IN 31h bit 6 set at S, IN 32h as IN 30h
	 * (PC-8801mkII hardware: F9h, D3h). */
	if (problem == NULL) {
		np2cfg.v1v2_standard = 1;
		np2cfg.n88_clock = PCCORE_88_CLOCK_FOLLOW_HS;
		pccore_set_88_clock(FALSE);
		pccore_set_88_v1_only(TRUE);
		if (!(iocore_inp8(0x31) & 0x40) || (iocore_inp8(0x32) != iocore_inp8(0x30))) {
			problem = "M203_V1_ONLY_PORTS";
		}
		pccore_set_88_v1_only(FALSE);
		if ((problem == NULL) && (iocore_inp8(0x31) & 0x40)) {
			problem = "M203_V1S_PORT31";
		}
	}
	np2cfg.v1v2_standard = saved_standard;
	np2cfg.n88_clock = saved_clock;
	pccore_set_88_clock(FALSE);
	sysportva.a = saved_a;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-clock-switch", problem) : SUCCESS;
}

/*
 * M207: DIP switches. Factory positions give IN 30h/31h bits 0-5 of the
 * PC-8801 (F3h/D9h), mkII (D3h/F9h, as the M203 hardware) and mkIISR
 * (SW1-1 to 5 on bits 1-5, D3h/F9h); a changed switch reaches the port; the
 * 起動 N entry overrides SW1-1 on the PC-8801; the モニタ setting is the CRT
 * switch; models without DIP switches keep the stored memory switches.
 */
static int test_88_dip_switches(void) {
	static const struct {
		const char *machine;
		UINT8 port30;
		UINT8 port31;
	} cases[] = {{"PC-8801", 0x33, 0x19},
	             {"PC-8801mkII", 0x13, 0x39},
	             {"PC-8801mkIISR", 0x13, 0x39},
	             {"PC-8801mkIIMR", 0x13, 0x39}};
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_30 = backupmem[0x1fc2];
	const UINT8 saved_31 = backupmem[0x1fc6];
	const UINT8 saved_boot = np2cfg.boot_mode;
	const UINT8 saved_monitor = np2cfg.monitor_15khz;
	const UINT8 saved_compat = CPU_COMPAT_MODE;
	UINT32 saved_dip[VAEG_DIPSW_SLOTS];
	const char *problem = NULL;
	UINT i;

	memcpy(saved_dip, np2cfg.model_dipsw, sizeof(saved_dip));
	for (i = 0; i < VAEG_DIPSW_SLOTS; i++) {
		np2cfg.model_dipsw[i] = DIPSW_UNSET;
	}
	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	CPU_COMPAT_MODE = UPD9002_COMPAT_UPD70008; /* the PC-8801 code reads */
	backupmem[0x1fc2] = 0xc0; /* bits 0-5 must come from the switches */
	backupmem[0x1fc6] = 0xc0;
	np2cfg.boot_mode = BOOTMODE_V1V2;
	pccore_set_88_v1_only(TRUE); /* keep IN 31h bit 6 out of the way */
	for (i = 0; (i < NELEMENTS(cases)) && (problem == NULL); i++) {
		const UINT8 low30 = (i >= 2) ? 0x3e : 0x3f; /* SR: bit 0 is the slide switch */
		dipsw_apply_88(cases[i].machine);
		if ((iocore_inp8(0x30) & low30) != (cases[i].port30 & low30)) {
			problem = "M207_DIP_FACTORY_30";
		} else if ((iocore_inp8(0x31) & 0x3f) != cases[i].port31) {
			problem = "M207_DIP_FACTORY_31";
		}
	}
	if (problem == NULL) {
		const DIPSW_MODEL *mk2 = dipsw_model("PC-8801mkII");
		dipsw_set(mk2, dipsw_factory(mk2) & ~(UINT32)0x08); /* SW1-4 OFF: 20 lines */
		dipsw_apply_88("PC-8801mkII");
		if ((iocore_inp8(0x30) & 0x3f) != 0x1b) {
			problem = "M207_DIP_CHANGED";
		}
		dipsw_set(mk2, dipsw_get(mk2) | DIPSW_MKII_SW17);
		if (!problem && pccore_mkii_sw17())
			problem = "M209_MKII_EARLY";
		dipsw_apply_88("PC-8801mkII");
		dipsw_set(mk2, dipsw_get(mk2) & ~DIPSW_MKII_SW17);
		if (!problem && (!pccore_mkii_sw17() || (iocore_inp8(0x30) & 0x3f) != 0x1b))
			problem = "M209_MKII_LATCH";
		dipsw_apply_88("PC-8801");
		if (!problem && pccore_mkii_sw17())
			problem = "M209_MKII_LEAK";
	}
	if (problem == NULL) {
		np2cfg.boot_mode = BOOTMODE_N;
		dipsw_apply_88("PC-8801");
		if (iocore_inp8(0x30) & 0x01) {
			problem = "M207_DIP_N_OVERRIDE";
		}
		backupmem[0x1fc2] = 0xc1;
		dipsw_apply_88("PC-8801mkIISR"); /* bit 0 is the slide switch, not SW1-1 */
		if ((problem == NULL) && !(iocore_inp8(0x30) & 0x01)) {
			problem = "M207_DIP_SR_BIT0";
		}
		backupmem[0x1fc2] = 0xc0;
		np2cfg.boot_mode = BOOTMODE_V1V2;
	}
	if (problem == NULL) {
		const DIPSW_MODEL *sr = dipsw_model("PC-8801mkIISR");
		const DIPSW_MODEL *va = dipsw_model("PC-88VA");
		np2cfg.monitor_15khz = 1;
		if ((sr == NULL) || (va == NULL) || (dipsw_get(sr) & 0x80) || (dipsw_get(va) & 0x01)) {
			problem = "M207_DIP_MONITOR_15";
		}
		np2cfg.monitor_15khz = 0;
		if ((problem == NULL) && (!(dipsw_get(sr) & 0x80) || !(dipsw_get(va) & 0x01))) {
			problem = "M207_DIP_MONITOR_24";
		}
		if ((problem == NULL) &&
		    ((dipsw_model("PC-8801MA") != NULL) || (dipsw_model("PC-88VA2") != NULL))) {
			problem = "M207_DIP_MODELS";
		}
	}
	if (problem == NULL) {
		/* M208: the VA ROM beneath (native mode) reads the memory switches. */
		dipsw_apply_88("PC-8801");
		CPU_COMPAT_MODE = UPD9002_COMPAT_NATIVE;
		if ((iocore_inp8(0x30) != backupmem[0x1fc2]) || (iocore_inp8(0x31) != backupmem[0x1fc6])) {
			problem = "M208_DIP_VA_ROM";
		}
		CPU_COMPAT_MODE = UPD9002_COMPAT_UPD70008;
	}
	if (problem == NULL) {
		dipsw_apply_88("PC-8801MA");
		if ((iocore_inp8(0x30) != backupmem[0x1fc2]) ||
		    ((iocore_inp8(0x31) & 0x3f) != (backupmem[0x1fc6] & 0x3f))) {
			problem = "M207_DIP_NONE";
		}
	}
	pccore_set_88_dip_ports(FALSE, 0, 0, 0, 0);
	pccore_set_88_v1_only(FALSE);
	memcpy(np2cfg.model_dipsw, saved_dip, sizeof(saved_dip));
	np2cfg.boot_mode = saved_boot;
	np2cfg.monitor_15khz = saved_monitor;
	backupmem[0x1fc2] = saved_30;
	backupmem[0x1fc6] = saved_31;
	CPU_COMPAT_MODE = saved_compat;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-dip-switches", problem) : SUCCESS;
}

/*
 * M198: the FH-and-later setup item メモリーウエイト. The models that have it,
 * the state latched at reset from the setting (NONE on the others), and
 * isolation of M180 display contention from the M209 memory wait.
 */
static UINT64 memory_wait_bus_frame(UINT64 frame) {
	UINT64 total = 0;
	int i;

	n80_crtc_reset();
	n80_crtc.dma_started = 1;
	n80_crtc.display_started = 1;
	(void)n80_crtc_bus_stall(0);
	for (i = 1; i <= 100; i++) {
		total += n80_crtc_bus_stall((SINT32)(frame * i / 100));
	}
	return total;
}

/* These tests read ports, so they need a built port map. */
static int test_88_ports(void) {
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	int result = FAILURE;

	soundmng_initialize();
	commng_initialize();
	pccore_init();
	pccore_reset();
	if (test_88_clock_switch() == SUCCESS && test_88_dip_switches() == SUCCESS &&
	    test_88_pc_key_hidden() == SUCCESS) {
		result = SUCCESS;
	}
	pccore_term();
	soundmng_deinitialize();
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return result;
}

static int test_88_memory_wait(void) {
	static const char *const with_item[] = {"PC-8801FH", "PC-8801MH",  "PC-8801FA",  "PC-8801MA",
	                                        "PC-8801FE", "PC-8801MA2", "PC-8801FE2", "PC-8801MC",
	                                        "PC-98DO",   "pc-8801ma"};
	static const char *const without_item[] = {"PC-8801",       "PC-8801mkII", "PC-8801mkIISR",
	                                           "PC-8801mkIIMR", "PC-98DO+",    "PC-88VA",
	                                           "PC-88VA2",      "PC-8001mkII", "",
	                                           "PC-8801M"};
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_setting = np2cfg.n88_memory_wait;
	const UINT saved_state = pccore_88_memory_wait();
	const UPD3301 saved_crtc = n80_crtc;
	const UINT8 saved_a = sysportva.a;
	const char *problem = NULL;
	UINT64 frame;
	UINT64 off_total;
	UINT64 on_total;
	UINT32 off_gvram;
	UINT32 on_gvram;
	UINT i;

	for (i = 0; i < NELEMENTS(with_item); i++) {
		if (!extrarom_memory_wait_item(with_item[i]))
			problem = "M198_MEMWAIT_ITEM_MISSING";
	}
	for (i = 0; i < NELEMENTS(without_item); i++) {
		if (!problem && extrarom_memory_wait_item(without_item[i]))
			problem = "M198_MEMWAIT_ITEM_UNEXPECTED";
	}
	if (!problem && extrarom_memory_wait_item(NULL))
		problem = "M198_MEMWAIT_ITEM_NULL";
	np2cfg.n88_memory_wait = 1;
	pccore_set_88_memory_wait(TRUE);
	if (!problem && pccore_88_memory_wait() != PCCORE_88_MEMWAIT_ON)
		problem = "M198_MEMWAIT_LATCH_ON";
	/* The setting is read at reset only. */
	np2cfg.n88_memory_wait = 0;
	if (!problem && pccore_88_memory_wait() != PCCORE_88_MEMWAIT_ON)
		problem = "M198_MEMWAIT_NOT_LATCHED";
	pccore_set_88_memory_wait(TRUE);
	if (!problem && pccore_88_memory_wait() != PCCORE_88_MEMWAIT_OFF)
		problem = "M198_MEMWAIT_LATCH_OFF";
	np2cfg.n88_memory_wait = 1;
	pccore_set_88_memory_wait(FALSE);
	if (!problem && pccore_88_memory_wait() != PCCORE_88_MEMWAIT_NONE)
		problem = "M198_MEMWAIT_NOT_APPLICABLE";
	/* M209 charges the extra cycles in the CPU adapter, not the CRTC. */
	sysportva.a &= (UINT8)~0x20; /* S */
	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	n80_crtc_reset();
	frame = (UINT64)pccore.realclock * upd3301_cycle_us(&n80_crtc) / 1000000u;
	np2cfg.n88_memory_wait = 0;
	pccore_set_88_memory_wait(TRUE);
	off_total = memory_wait_bus_frame(frame);
	n80_crtc_reset();
	off_gvram = n80_crtc_gvram_wait((SINT32)(frame / 4));
	np2cfg.n88_memory_wait = 1;
	pccore_set_88_memory_wait(TRUE);
	on_total = memory_wait_bus_frame(frame);
	n80_crtc_reset();
	on_gvram = n80_crtc_gvram_wait((SINT32)(frame / 4));
	if (!problem && ((off_total == 0) || (off_total != on_total)))
		problem = "M198_MEMWAIT_BUS_TIMING_CHANGED";
	if (!problem && (off_gvram != on_gvram))
		problem = "M198_MEMWAIT_GVRAM_TIMING_CHANGED";
	n80_crtc_reset();
	n80_crtc = saved_crtc;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	np2cfg.n88_memory_wait = (UINT8)(saved_state == PCCORE_88_MEMWAIT_ON);
	pccore_set_88_memory_wait(saved_state != PCCORE_88_MEMWAIT_NONE);
	np2cfg.n88_memory_wait = saved_setting;
	sysportva.a = saved_a;
	return problem ? fail("88-memory-wait", problem) : SUCCESS;
}

/*
 * M180: the clocks a slice has run are the guest clocks, not the drop of
 * CPU_REMCLOCK: an event that ends the slice early (nevent_forceexit, as an
 * 8214 E4h write does) must not count the clocks left unrun.
 */
static int test_slice_elapsed(void) {
	const SINT32 saved_base = CPU_BASECLOCK;
	const SINT32 saved_rem = CPU_REMCLOCK;
	const char *problem = NULL;

	CPU_BASECLOCK = 1000;
	CPU_REMCLOCK = 1000;
	pccore_slice_begin();
	CPU_REMCLOCK -= 100;
	if (pccore_slice_elapsed(CPU_REMCLOCK) != 100)
		problem = "M180_SLICE_ELAPSED";
	nevent_forceexit();
	if (!problem && pccore_slice_elapsed(CPU_REMCLOCK) != 100)
		problem = "M180_SLICE_FORCEEXIT_COUNTED";
	CPU_BASECLOCK = saved_base;
	CPU_REMCLOCK = saved_rem;
	pccore_slice_begin();
	return problem ? fail("slice-elapsed", problem) : SUCCESS;
}

/*
 * M180: with the graphics displayed and GVRAM selected, a memory access of
 * the PC-8801 waits 30 clocks (4 MHz) in the display period, 16 with the
 * 24 kHz monitor, 3 in VRTC, and nothing with the graphics off.
 */
static UINT32 gvram_wait_sum(SINT32 at, int count) {
	UINT32 total = 0;
	int i;

	for (i = 0; i < count; i++) {
		total += n80_crtc_gvram_wait(at);
	}
	return total;
}

static BOOL gvram_wait_near(UINT32 total, UINT32 clocks4mhz, int count) {
	const UINT32 expected = (UINT32)((UINT64)clocks4mhz * count * pccore.realclock / 3993600u);
	return (total + 1 >= expected) && (total <= expected + 1);
}

static int test_88_gvram_wait(void) {
	const BOOL saved_mode = memoryva_88_mode;
	const BOOL saved_8801 = memoryva_pc8801;
	const BOOL saved_8001 = memoryva_pc8001;
	const UINT8 saved_31 = memoryva_88_port31;
	const UPD3301 saved_crtc = n80_crtc;
	const char *problem = NULL;
	SINT32 display;

	memoryva_88_mode = TRUE;
	memoryva_pc8801 = TRUE;
	memoryva_pc8001 = FALSE;
	n80_crtc_reset(); /* 15 kHz; the frame starts with VRTC */
	display = (SINT32)((UINT64)pccore.realclock * (upd3301_sync_us(&n80_crtc) + 1000u) / 1000000u);
	memoryva_88_port31 = 0x08;
	if ((pccore.realclock == 0) || !gvram_wait_near(gvram_wait_sum(display, 4), 30, 4))
		problem = "M180_GVRAM_DISPLAY";
	if (!problem && !gvram_wait_near(gvram_wait_sum(0, 4), 3, 4))
		problem = "M180_GVRAM_VRTC";
	memoryva_88_port31 = 0;
	if (!problem && n80_crtc_gvram_wait(display) != 0)
		problem = "M180_GVRAM_GRAPHICS_OFF";
	memoryva_88_port31 = 0x08;
	upd3301_clock_configure(&n80_crtc, 3993600u, 1); /* 24 kHz */
	display = (SINT32)((UINT64)pccore.realclock * (upd3301_sync_us(&n80_crtc) + 1000u) / 1000000u);
	if (!problem && !gvram_wait_near(gvram_wait_sum(display, 4), 16, 4))
		problem = "M180_GVRAM_HIRES";
	n80_crtc_reset();
	n80_crtc = saved_crtc;
	memoryva_88_port31 = saved_31;
	memoryva_88_mode = saved_mode;
	memoryva_pc8801 = saved_8801;
	memoryva_pc8001 = saved_8001;
	return problem ? fail("88-gvram-wait", problem) : SUCCESS;
}

/* M179: CSM on the NP2 generator: a timer A overflow with register 27h =
 * 80h keys channel 3's slots on, and one generated step later they follow
 * register 28h again (here: off). */
static int test_np2_csm(void) {
	const UINT saved_backend = opngen_getbackend();
	SINT32 pcm[8];
	int result = SUCCESS;
	UINT i;

	opngen_setbackend(OPN_BACKEND_NP2);
	opngen_reset();
	opngen_setcfg(3, OPN_MONORAL | 0x007);
	program_opn_test_voice();
	opngen_keyon(0, 0x00);
	opngen_keyon(2, 0x02);
	opngen_setcontrol(0, 0x27, 0x80);
	opngen_timerover(0);
	for (i = 0; i < 4; i++) {
		if (opnch[2].slot[i].env_mode != EM_ATTACK) {
			result = fail("np2-csm", "timer A in CSM mode did not key channel 3 on");
		}
	}
	ZeroMemory(pcm, sizeof(pcm));
	opngen_getpcm(NULL, pcm, NELEMENTS(pcm) / 2);
	for (i = 0; (result == SUCCESS) && (i < 4); i++) {
		if (opnch[2].slot[i].env_mode != EM_RELEASE) {
			result = fail("np2-csm", "the CSM key-on outlived one step");
		}
	}
	opngen_setcontrol(0, 0x27, 0x00);
	opngen_timerover(0);
	if ((result == SUCCESS) && (opnch[2].slot[0].env_mode != EM_RELEASE)) {
		result = fail("np2-csm", "timer A keyed channel 3 on outside CSM mode");
	}
	opngen_setbackend(saved_backend);
	opngen_reset();
	return (result);
}

static int test_opn_backends(void) {
	BOOL saved_sound_enabled;

	if ((np2_default_sound_for_model(str_VA1) != FMBOARD_VA_OPN) ||
	    (np2_default_sound_for_model(str_VA2) != FMBOARD_VA_OPNA) ||
	    (np2_sound_for_model_selection(str_VA1, FMBOARD_VA_OPNA) != FMBOARD_VA_OPNA) ||
	    (np2_sound_for_model_selection(str_VA2, FMBOARD_VA_OPN) != FMBOARD_VA_OPNA) ||
	    (np2_sound_for_model_selection(str_VA1, FMBOARD_NONE) != FMBOARD_VA_OPN) ||
	    (np2_sound_hardware_valid(str_VA1, FMBOARD_NONE) != FALSE) ||
	    (np2_sound_hardware_valid(str_VA1, FMBOARD_VA_OPN) != TRUE) ||
	    (np2_sound_hardware_valid(str_VA1, FMBOARD_VA_OPNA) != TRUE) ||
	    (np2_sound_hardware_valid(str_VA2, FMBOARD_VA_OPN) != FALSE) ||
	    (np2_sound_hardware_valid(str_VA2, FMBOARD_VA_OPNA) != TRUE)) {
		return (fail("opn-backend", "VA sound hardware policy failed"));
	}
	saved_sound_enabled = soundmng_isenabled();
	soundmng_setenabled(FALSE);
	if (soundmng_isenabled()) {
		return (fail("opn-backend", "host audio disable was ignored"));
	}
	soundmng_setenabled(TRUE);
	if (!soundmng_isenabled()) {
		return (fail("opn-backend", "host audio enable was ignored"));
	}
	soundmng_setenabled(saved_sound_enabled);
	opngen_initialize(44100);
	if ((ymfm_opn_parsefidelity("minimum") != YMFMBRIDGE_FIDELITY_MINIMUM) ||
	    (ymfm_opn_parsefidelity("medium") != YMFMBRIDGE_FIDELITY_MEDIUM) ||
	    (ymfm_opn_parsefidelity("maximum") != YMFMBRIDGE_FIDELITY_MAXIMUM) ||
	    (ymfm_opn_parsefidelity("invalid") != YMFMBRIDGE_FIDELITY_DEFAULT)) {
		return (fail("opn-backend", "ymfm fidelity parsing failed"));
	}
	ymfm_opn_setfidelity(YMFMBRIDGE_FIDELITY_MEDIUM);
	if ((ymfm_opn_getfidelity() != YMFMBRIDGE_FIDELITY_MEDIUM) ||
	    strcmp(ymfm_opn_fidelityname(ymfm_opn_getfidelity()), "medium")) {
		return (fail("opn-backend", "ymfm fidelity selection failed"));
	}
	ymfm_opn_setfidelity(YMFMBRIDGE_FIDELITY_MAXIMUM);
	if ((ymfm_opn_getfidelity() != YMFMBRIDGE_FIDELITY_MAXIMUM) ||
	    strcmp(ymfm_opn_fidelityname(ymfm_opn_getfidelity()), "maximum")) {
		return (fail("opn-backend", "maximum ymfm fidelity selection failed"));
	}
	ymfm_opn_setfidelity(99);
	if (ymfm_opn_getfidelity() != YMFMBRIDGE_FIDELITY_DEFAULT) {
		return (fail("opn-backend", "invalid ymfm fidelity did not fallback"));
	}
	if (opngen_parsebackend("np2") != OPN_BACKEND_NP2 ||
	    opngen_parsebackend("ymfm") != OPN_BACKEND_YMFM ||
	    opngen_parsebackend("invalid") != OPN_BACKEND_YMFM ||
	    opngen_parsebackend("") != OPN_BACKEND_YMFM ||
	    opngen_parsebackend(NULL) != OPN_BACKEND_YMFM) {
		return (fail("opn-backend", "backend name parsing failed"));
	}
	if (opn_backend_produces_audio(OPN_BACKEND_NP2, 3, OPN_MONORAL | 0x007) != SUCCESS) {
		return (fail("opn-backend", "NP2 YM2203 path was silent"));
	}
	if (opn_backend_produces_audio(OPN_BACKEND_YMFM, 3, OPN_MONORAL | 0x007) != SUCCESS) {
		return (fail("opn-backend", "ymfm YM2203 path was silent"));
	}
	ymfm_opn_setfidelity(YMFMBRIDGE_FIDELITY_MAXIMUM);
	if (opn_backend_produces_audio(OPN_BACKEND_YMFM, 6, OPN_STEREO | 0x03f) != SUCCESS) {
		return (fail("opn-backend", "ymfm YM2608 path was silent"));
	}
	opngen_setbackend(OPN_BACKEND_YMFM);
	ymfm_opn_setfidelity(YMFMBRIDGE_FIDELITY_DEFAULT);
	opngen_reset();
	fprintf(stderr, "selftest: OPN backends ok\n");
	return (SUCCESS);
}

int vaeg_selftest_run(void) {
	/* --selftest runs before initload: inspect actual startup initializers. */
	if (np2cfg.pcg_enable != 1 || np2cfg.v1v2_nmode_enable != 1 ||
	    np2cfg.boot_mode != BOOTMODE_AUTO)
		return fail("startup defaults", "M142_COMPAT_FEATURE_DEFAULTS");
	if (SDL_getenv("VAEG_SELFTEST_STATE_ONLY")) {
		if (!gui_state_save_result_selftest())
			return fail("GUI state result", "M175_STATE_SAVE_RESULT");
		if (!gui_state_load_result_selftest())
			return fail("GUI state result", "M142_STATE_LOAD_RESULT");
		if (!gui_state_boot_medium_selftest())
			return fail("GUI state boot medium", "M208_STATE_BOOT_MEDIUM");
		if (test_statsave() != SUCCESS || test_bms_state_restore() != SUCCESS ||
		    test_hdd_state_restore() != SUCCESS || test_fdd_multi_image_state() != SUCCESS)
			return FAILURE;
		return SUCCESS;
	}
	if (SDL_getenv("VAEG_SELFTEST_KEYBOARD_ONLY") != NULL) {
		if (kbdmap_selftest() != SUCCESS || test_japanese_keys() != SUCCESS ||
		    test_keyboard_matrix_pacing() != SUCCESS)
			return FAILURE;
		return SUCCESS;
	}
	if (SDL_getenv("VAEG_SELFTEST_CASSETTE_ONLY") != NULL) {
		return test_cassette_tape();
	}
	if (SDL_getenv("VAEG_SELFTEST_HOSTDRV_TRANSPORT_ONLY") != NULL) {
		if (test_hostfat_transport() != SUCCESS) {
			return FAILURE;
		}
		if (test_hostdrv_transport() != SUCCESS || test_hostdrv_native_ram_span() != SUCCESS)
			return FAILURE;
		return test_hostdrv_lifecycle();
	}
	if (SDL_getenv("VAEG_SELFTEST_SCREENSHOT_ROTATION_ONLY") != NULL)
		return test_screenshot_rotation();
	if (SDL_getenv("VAEG_SELFTEST_DISPLAY_CAPTURE_ONLY") != NULL) {
		/* Keep the SDL final-client probe independent of unrelated full-suite teardown. */
		return scrnmng_display_capture_selftest();
	}
#if defined(VAEG_UPD9002_M44_TESTING)
	if (upd9002_state_scenario_requested()) {
		return (test_statsave() == SUCCESS ? SUCCESS : FAILURE);
	}
#endif

	if (sxsi_image_selftest() != SUCCESS) {
		return (fail("SCSI image backing", "creation or boundary tests failed"));
	}
	if (scsicmd_backend_selftest() != SUCCESS) {
		return (fail("SCSI backend", "compiled LUN/INQUIRY tests failed"));
	}
	if (scsiio_transfer_selftest() != SUCCESS) {
		return (fail("SCSI Transfer Info", "compiled controller-path tests failed"));
	}
	if (test_codecnv() != SUCCESS) {
		return (FAILURE);
	}
	if (test_romcheck() != SUCCESS) {
		return (FAILURE);
	}
	if (test_cli_boot_model() != SUCCESS) {
		return (FAILURE);
	}
	if (test_headless_audio_cli() != SUCCESS) {
		return FAILURE;
	}
	if (test_cli_options() != SUCCESS) {
		return (FAILURE);
	}
	if (test_screenshot_scheduler() != SUCCESS) {
		return (FAILURE);
	}
	if ((upd9002_debug_selftest() != SUCCESS) || (debug_harness_selftest() != SUCCESS)) {
		return (fail("debug harness", "counter, ordinal, or script test failed"));
	}
	fprintf(stderr, "selftest: debug harness ok\n");
	if (test_hostfat_snapshot() != SUCCESS) {
		return (FAILURE);
	}
	if (np2_cli_override_selftest() != TRUE) {
		return (fail("CLI options", "session override restoration failed"));
	}
	fprintf(stderr, "selftest: CLI override restoration ok\n");
	if (test_va_tvram_window() != SUCCESS) {
		return (FAILURE);
	}
	if (test_profile_ini() != SUCCESS) {
		return (FAILURE);
	}
	if (test_persistence_controls() != SUCCESS) {
		return (FAILURE);
	}
	if (test_boot_fixed_disk() != SUCCESS) {
		return (FAILURE);
	}
	if (test_main_ram_configuration() != SUCCESS) {
		return (FAILURE);
	}
	if (test_va_layer_display() != SUCCESS) {
		return (FAILURE);
	}
	if (test_va_cursor_sprite_enable() != SUCCESS) {
		return (FAILURE);
	}
	if (test_va_sprite_spda() != SUCCESS) {
		return (FAILURE);
	}
	if (test_va_sprite_line() != SUCCESS) {
		return (FAILURE);
	}
	if (test_framedisp() != SUCCESS) {
		return (FAILURE);
	}
	if (test_new_blank_fdd_images() != SUCCESS) {
		return (FAILURE);
	}
	if (test_new_fdd_image() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdd_d88_format_density() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdd_d88_short_table() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdd_d88_multi_image() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdd_multi_image_state() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdd_d88_production_path() != SUCCESS) {
		return (FAILURE);
	}
	if (test_fdc_mechanics() != SUCCESS) {
		return (FAILURE);
	}
	if (test_sasi_image_validation() != SUCCESS) {
		return (FAILURE);
	}
	if (test_clockscale() != SUCCESS) {
		return (FAILURE);
	}
	if (test_sgp_speed() != SUCCESS) {
		return (FAILURE);
	}
	if (sgp_manual_commands_selftest() != SUCCESS) {
		return (fail("SGP manual commands", "descriptor, LINE, ROP, TP=2, or SCAN test failed"));
	}
	fprintf(stderr, "selftest: SGP manual commands ok\n");
	if (test_pacing() != SUCCESS) {
		return (FAILURE);
	}
	{
		if (test_n80_crtc_irq() != SUCCESS) {
			return FAILURE;
		}
		if (test_viewport() != SUCCESS) {
			return (FAILURE);
		}
		if (test_va_raster_guard() != SUCCESS) {
			return (FAILURE);
		}
		if (dropmedia_selftest() != SUCCESS) {
			return (fail("dropmedia", "extension, path, or sorting policy failed"));
		}
		fprintf(stderr, "selftest: dropmedia ok\n");
		if (test_mouse_state() != SUCCESS) {
			return (FAILURE);
		}
		if (test_sound_options() != SUCCESS) {
			return (FAILURE);
		}
		if (test_keyboard_mapping() != SUCCESS) {
			return (FAILURE);
		}
		if (test_opn_backends() != SUCCESS) {
			return (FAILURE);
		}
		if (!gui_state_save_result_selftest())
			return fail("GUI state result", "M175_STATE_SAVE_RESULT");
		if (!gui_state_load_result_selftest())
			return fail("GUI state result", "M142_STATE_LOAD_RESULT");
		if (!gui_state_boot_medium_selftest())
			return fail("GUI state boot medium", "M208_STATE_BOOT_MEDIUM");
		if (test_statsave() != SUCCESS || test_bms_state_restore() != SUCCESS ||
		    test_hdd_state_restore() != SUCCESS) {
			return (FAILURE);
		}
		if (test_compat_mode_state() != SUCCESS) {
			return (FAILURE);
		}
		if (test_beep_state_rebase() != SUCCESS) {
			return FAILURE;
		}
		if (test_main_cpu_state() != SUCCESS) {
			return (FAILURE);
		}
		if (test_v1v2_state_sections() != SUCCESS) {
			return (FAILURE);
		}
		if (test_pic8214_mode() != SUCCESS) {
			return (FAILURE);
		}
		if (test_i8255_mode_reset() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_3301_emulation() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_sync_display() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_short_sync() != SUCCESS) {
			return (FAILURE);
		}
		if (test_emulation_speed() != SUCCESS) {
			return (FAILURE);
		}
		if ((maketextva_bytelocal(0x33c6) != 0x63c6) || (maketextva_bytelocal(0x3fff) != 0x6fff) ||
		    (maketextva_bytelocal(0xb000) != 0x16000) || (maketextva_bytelocal(0x0800) != 0x0800) ||
		    !maketextva_bytelocal_usable(0x33c6) || !maketextva_bytelocal_usable(0xbfff) ||
		    maketextva_bytelocal_usable(0x0800) || maketextva_bytelocal_usable(0x4000)) {
			return (fail("TSP byte mode", "local byte address does not follow BNN 8.2.1"));
		}
		if (test_gvam_transition() != SUCCESS) {
			return FAILURE;
		}
		if (test_v1v2_graphics() != SUCCESS) {
			return (FAILURE);
		}
		if (test_graphics_window() != SUCCESS) {
			return (FAILURE);
		}
		if (test_v1v2_rom_ports() != SUCCESS) {
			return (FAILURE);
		}
		if (test_88speed_identification() != SUCCESS) {
			return FAILURE;
		}
		if (test_td2_bios_sync() != SUCCESS) {
			return FAILURE;
		}
		if (test_v1v2_memory_switch() != SUCCESS) {
			return (FAILURE);
		}
		if (test_n80_rom_files() != SUCCESS) {
			return (FAILURE);
		}
		if (test_extra_roms() != SUCCESS) {
			return (FAILURE);
		}
		if (test_extra_machine() != SUCCESS) {
			return (FAILURE);
		}
		if (test_pc8001_machine() != SUCCESS) {
			return (FAILURE);
		}
		if (test_pc8801_width40() != SUCCESS) {
			return (FAILURE);
		}
		if (test_n80_fm_mask() != SUCCESS) {
			return FAILURE;
		}
		if (test_fm_irq_edge() != SUCCESS) {
			return FAILURE;
		}
		if (test_88_beep_unipolar() != SUCCESS) {
			return (FAILURE);
		}
		if (test_88_disp_state_hires() != SUCCESS) {
			return FAILURE;
		}
		if (test_88_bus_share() != SUCCESS) {
			return (FAILURE);
		}
		if (test_88_v1s_text_ram() != SUCCESS) {
			return FAILURE;
		}
		if (test_88_ports() != SUCCESS) {
			return FAILURE;
		}
		if (test_n88_main_text_after_blank() != SUCCESS) {
			return FAILURE;
		}
		if (test_88_memory_wait() != SUCCESS) {
			return (FAILURE);
		}
		if (test_88_portsound_bandlimit() != SUCCESS) {
			return (FAILURE);
		}
		if (test_portsound_sync() != SUCCESS) {
			return (FAILURE);
		}
		if (test_beep_clock_position() != SUCCESS) {
			return (FAILURE);
		}
		if (test_sound_stream_lock() != SUCCESS) {
			return (FAILURE);
		}
		if (test_88_gvram_wait() != SUCCESS) {
			return (FAILURE);
		}
		if (test_slice_elapsed() != SUCCESS) {
			return (FAILURE);
		}
		if (test_np2_csm() != SUCCESS) {
			return (FAILURE);
		}
		if (test_va_opn_id_register() != SUCCESS) {
			return (FAILURE);
		}
		if (test_n80_crtc_irq() != SUCCESS) {
			return FAILURE;
		}
		if (test_pcg_phase_codec() != SUCCESS) {
			return FAILURE;
		}
		if (test_pc8001_banks() != SUCCESS) {
			return (FAILURE);
		}
		if (test_pcg88() != SUCCESS) {
			return (FAILURE);
		}
		if (test_n80_text_composition() != SUCCESS) {
			return FAILURE;
		}
		if (test_n80_pcg_composition() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_attribute_modes() != SUCCESS) {
			return (FAILURE);
		}
		if (test_monitor_switch() != SUCCESS) {
			return (FAILURE);
		}
		if (test_cassette_tape() != SUCCESS) {
			return (FAILURE);
		}
		if (test_monitor_output_levels() != SUCCESS) {
			return (FAILURE);
		}
		if (test_app_directory() != SUCCESS) {
			return (FAILURE);
		}
		if (test_cursor_keys_as_mouse() != SUCCESS) {
			return (FAILURE);
		}
		if (test_controller_port_none() != SUCCESS) {
			return (FAILURE);
		}
		if (test_boot_mode_sw7() != SUCCESS) {
			return (FAILURE);
		}
		{
			/* M110: 全体の音量 0-100 % maps onto SDL's mixing volume 0-128. */
			const int saved = soundmng_mastervolume();
			soundmng_setmastervolume(0);
			const int v0 = soundmng_mastervolume();
			soundmng_setmastervolume(50);
			const int v50 = soundmng_mastervolume();
			soundmng_setmastervolume(100);
			const int v100 = soundmng_mastervolume();
			soundmng_setmastervolume(250);
			const int v250 = soundmng_mastervolume();
			soundmng_setmastervolume((UINT)((saved * 100 + 64) / 128));
			if ((v0 != 0) || (v50 != 64) || (v100 != 128) || (v250 != 128)) {
				return (fail("master volume", "percent to mixing volume"));
			}
			fprintf(stderr, "selftest: master volume ok\n");
		}
		if (test_scanline_fill() != SUCCESS) {
			return (FAILURE);
		}
		if (test_machine_status() != SUCCESS) {
			return FAILURE;
		}
		if (test_front_panel() != SUCCESS) {
			return (FAILURE);
		}
		if (test_8801_display() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_sync_reverse() != SUCCESS) {
			return (FAILURE);
		}
		if (test_va_mono_attributes() != SUCCESS) {
			return (FAILURE);
		}
		if (test_tsp_text_hide() != SUCCESS) {
			return (FAILURE);
		}
		if (test_port040_sound() != SUCCESS) {
			return (FAILURE);
		}
		if (test_beep_level() != SUCCESS) {
			return (FAILURE);
		}
		if (test_keyboard_matrix_pacing() != SUCCESS) {
			return (FAILURE);
		}
		if (test_letter_keypad() != SUCCESS) {
			return (FAILURE);
		}
		if (test_va_bms_window() != SUCCESS) {
			return (FAILURE);
		}
		if (test_va_ems_board() != SUCCESS) {
			return (FAILURE);
		}
		if (test_hostfat_transport() != SUCCESS) {
			return (FAILURE);
		}
#if defined(VAEG_UPD780_INTEGRATION_TESTING)
		if (vaeg_upd780_subsystem_integration_test() != SUCCESS) {
			return (fail("uPD780 subsystem integration", "production seam test failed"));
		}
#endif
		fprintf(stderr, "selftest: all tests passed\n");
		return (SUCCESS);
	}
}
