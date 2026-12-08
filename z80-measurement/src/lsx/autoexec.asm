; Copyright (c) 2026 Nakata Maho
;
; Redistribution and use in source and binary forms, with or without
; modification, are permitted provided that the following conditions
; are met:
; 1. Redistributions of source code must retain the above copyright
;    notice, this list of conditions and the following disclaimer.
; 2. Redistributions in binary form must reproduce the above copyright
;    notice, this list of conditions and the following disclaimer in the
;    documentation and/or other materials provided with the distribution.
;
; THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
; IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
; WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
; DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
; INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
; (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
; SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
; HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
; STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
; IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
; POSSIBILITY OF SUCH DAMAGE.

    org 100h
    ; LSX-Dodgers 1.64 sets colour CRTC attributes but writes 03h to
    ; port 30h (monochrome). Select colour, 80 columns, so decoders
    ; that follow bit 1 display the colour attributes as text.
    ld a,01h
    out (30h),a
    ld (0eebeh),a        ; WK30 in the pinned 1.64 system only
    ; Startup runs AUTOEXEC before the CCP's warm-entry routine enables
    ; the VRTC IRQ for keyboard scanning. Enable it as the CCP would.
    ld a,(0eeb8h)        ; WKE6 in the pinned 1.64 system only
    or 2
    out (0e6h),a
    ld (0eeb8h),a
    ld a,1              ; automatic entry to shared loader
    include "loader.asm"
