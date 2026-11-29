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

If the machine hangs, power it off; nothing is written outside the EMS
pages 40/41 (restored) and the board's registers.
