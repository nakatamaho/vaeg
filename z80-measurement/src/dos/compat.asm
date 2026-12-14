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

; Z80 opcodes assembled as data. This image lives in an allocated DOS block,
; never in the PSP. The builder binds the included bytes to the monitor.
%include "layout.asm"
org 0
    db 0xc3
    dw warm_boot
    times 5-($-$$) db 0
    db 0xc3
    dw Z_STACK
    times Z_LOAD-($-$$) db 0
    times Z_PROBE-($-$$) db 0
    db 0x31
    dw Z_STACK              ; LD SP,Z_STACK
    incbin "flags.bin"
    times Z_RETEM-($-$$) db 0
    db 0xed,0xfd            ; RETEM (IDENT and non-local exit)
    times Z_START-($-$$) db 0
    db 0x31
    dw Z_STACK
    db 0xc3
    dw Z_LOAD
warm_boot:
    db 0x0e,0               ; LD C,0
    times Z_BDOS-($-$$) db 0
bdos:
    db 0xf5                ; PUSH AF, just as on the monitor
    incbin "dispatch.bin"
%rep 4                     ; fixed-size glue slots for the four JR targets
    db 0xc3
    dw console
%endrep
console:
    db 0xed,0xed,DOS_VECTOR ; CALLN (native handler reads CL and DX)
    db 0xf1,0xc9            ; POP AF / RET

