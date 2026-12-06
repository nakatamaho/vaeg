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

; Intelligent FDD transport, main-side 8255 mode 91h.
; Send A, preserving BC/DE/HL. Wait takes mask B, expected value C.
command:
    push af
    ld a,0fh
    out (0ffh),a             ; ATN high
    push bc
    ld bc,0202h
    call wait
    pop bc
    ld a,0eh
    out (0ffh),a             ; ATN low
    pop af                   ; fall through to send
send:
    push bc
    push af
    ld bc,0202h
    call wait
    pop af
    out (0fdh),a
    ld a,9
    out (0ffh),a             ; DAV high
    ld bc,0404h
    call wait
    ld a,8
    out (0ffh),a             ; DAV low; wait for DAC low
    ld c,0
    call wait
    pop bc
    ret

recv:
    push bc
    ld a,0bh
    out (0ffh),a             ; RFD high
    ld bc,0101h
    call wait
    ld a,0ah
    out (0ffh),a             ; RFD low
    in a,(0fch)
    push af
    ld a,0dh
    out (0ffh),a             ; DAC high; wait for DAV low
    ld c,0
    call wait
    ld a,0ch
    out (0ffh),a             ; DAC low
    pop af
    pop bc
    ret

wait:
    push hl
    push de
    ld h,16                  ; batches of 65536 polls
    ld de,0
poll:
    in a,(0feh)
    and b
    cp c
    jr z,ready
    dec de
    ld a,d
    or e
    jr nz,poll
    dec h
    jr nz,poll
    jp io_error              ; non-local abort: caller resets SP
ready:
    pop de
    pop hl
    ret

status:
    ld a,6
    call command
    call recv
    bit 0,a
    jp nz,status_error
    ret
