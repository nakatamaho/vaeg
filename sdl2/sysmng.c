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
#include "sysmng.h"
#include "taskmng.h"
#include "mousemng.h"
#include "frontpanel.h"

UINT sys_updates;

void sysmng_cpureset(void) {
	taskmng_clear_fast_forward();
	mousemng_reset();
	sys_updates &= (SYS_UPDATECFG | SYS_UPDATEOSCFG);
}

/* Port 1CDh mode LEDs (io/sysportva.c): shown on the front panel. */
void sysmng_modeled(BYTE num, BYTE sw) {
	frontpanel_set_modeled(num, sw ? TRUE : FALSE);
}

/* Each FDD sector access lights that drive's access lamp briefly. */
void sysmng_fddaccess(REG8 drv) {
	frontpanel_fdd_access(drv);
}

/* M146: each SASI/SCSI block access (fdd/sxsi.c); the panel shows SASI1. */
void sysmng_hddaccess(REG8 drv) {
	frontpanel_hdd_access(drv);
}

/* M174: each 2TD sector access (io/td2va.c); slot 0 internal, 1 external. */
void sysmng_td2access(REG8 slot) {
	frontpanel_td2_access(slot);
}
