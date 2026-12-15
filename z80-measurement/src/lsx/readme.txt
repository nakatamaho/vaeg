# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
# INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
# STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
# IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.

Z80DIAG for LSX-Dodgers 1.64 (PC-8801mkIISR and later)
Boot a writable copy from drive 1 in N88-V2, V1H or V1S mode. The
system on this disk is patched for V1S: without high-speed text RAM
the text is monochrome, otherwise colour. AUTOEXEC prints
identification and offers a menu for about 10 s.
A/no key: both programs; 1: ZEXALL; 2: ZEXDOC; other key: A>.
STOP or Ctrl+C during output saves the run as aborted and stops the sequence.
An ordinary key polled after output aborts unless the exact final line
"Tests complete" has returned from the OS; then the run stays complete,
but the next program is skipped. Ctrl+S pauses output; any key resumes it
without aborting. Later output invalidates the completion line.
Manual: ZDIDENT, ZDRUN ZEXALL or ZDRUN ZEXDOC (either operand case).
Keep numbered ZDnn.REC and ZDnn.LOG pairs together as binary files.
On the host: build.py extract returned.d88 --table
ZEXALL and ZEXDOC also run directly without logging.
See LSXLIC.TXT, ZEXGPL.TXT and ZEXSRC.TXT for licence and source.
