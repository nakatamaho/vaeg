EMJPROBE (vaeg M176) - EMJ-series EMS board in a PC-88VA bus slot

Boot this disk (MS-DOS 4.0, no EMS driver). Each run appends its lines
to A:EMJPROBE.TXT; please send that file and a photo of the screen.

Run in this order (n = the board slot; with SW1=0 it is 0):

1. EMJPROBE
   Reads only. Lists ports 152h/153h and 6nEE/6nEF/7nEE/7nEF for
   n = 0..F. A slot whose 6nEF is not FF is a board.
2. EMJPROBE ID 0
   Writes a few board registers (no memory) and reads them back.
3. EMJPROBE WIN 0
   Puts EMS window 0 at C0000h, maps pages 40 and 41 there, writes
   'EMJa'/'EMJb', reads them back, unmaps, and writes the original
   bytes back. Other window/page: EMJPROBE WIN 0 C4 50 (hex).
4. EMJPROBE BANK
   Reads only, with interrupts off: 9000:0000 before, with bank 8
   selected through ports 10ECh/00ECh, and after bank 0. Other bank:
   EMJPROBE BANK 9.

Version 2 adds (run after the four above):

5. EMJPROBE REG 0
   Writes board registers only (window 0 at C0000h, 153h untouched)
   and shows what 6nEE and 7nEE read back.
6. EMJPROBE TBANK
   Writes, with interrupts off: puts 'EMJk' at 9000:0000 in bank 8,
   looks at bank 0 and bank 8, then writes the original bytes of both
   back. Other bank: EMJPROBE TBANK 9.

Version 3 adds:

7. EMJPROBE XMAP
   Writes, with interrupts off: markers at 8000:0000 and 8400:0000 in
   bank 8, then looks through EMS pages 0..3FF (window 0 at C0000h) for
   them, and writes the bank bytes back. Other bank: EMJPROBE XMAP 9.
8. EMJPROBE PAGES
   Writes, with interrupts off: a tag in the first word of every EMS
   page 3FF..0, reads them back and lists the pages that kept their own
   tag; every word is written back.

Version 4 adds:

9. EMJPROBE EWIN 0
   Like WIN 0, but window 0 at E0000h and E0000h-EFFFFh opened to the
   bus slot with port 152h (ROM0 bank F) instead of 153h; 152h is put
   back. PASS means the VA routes E0000h to the slot. Other page:
   EMJPROBE EWIN 0 50 (hex).

If the machine hangs, power it off; nothing is written outside the EMS
pages 40/41 (restored), 4 bytes at 9000:0000 (TBANK, restored), 8 bytes
in the selected bank (XMAP, restored), the first word of each EMS page
(PAGES, restored) and the board's registers.
