/*
 * Copyright (c) 2027 Nakata Maho
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
 * OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#ifndef VAEG_N88BOOT_H
#define VAEG_N88BOOT_H
#ifdef __cplusplus
extern "C" {
#endif

/*
 * M216: start of a PC-8801 compatible ROM set without the VA firmware. The
 * machine is put directly into the state a PC-8801 program expects (the VA
 * hardware in its 8801 configuration, the Z80 at 0000h), and the 8801
 * display ports the VA leaves to its firmware's I/O trap are answered here.
 * Only 88Behavior (extra/PC88Behavior) and pbios (extra/pbios) use it.
 */
enum {
	N88BOOT_NONE = 0,
	N88BOOT_BEHAVIOR = 1,
	N88BOOT_PBIOS = 2
};
void n88boot_select(UINT8 kind); /* at reset, when the ROMs are applied */
extern UINT8 n88boot_on;         /* N88BOOT_*; recorded in state files */
BOOL n88boot_selected(void);
void n88boot_start(void);                    /* the last step of the reset */
void n88boot_video_out(UINT port, REG8 dat); /* OUT 52h-5Bh */

#ifdef __cplusplus
}
#endif
#endif
