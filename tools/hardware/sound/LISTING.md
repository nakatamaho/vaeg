<!--
Copyright (c) 2026 Nakata Maho

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
OF THE POSSIBILITY OF SUCH DAMAGE.
-->

# M209 sound disk

[LSX-Dodgers 1.67a](https://github.com/tablacus/LSX-Dodgers/releases/tag/1.67a), base image SHA-256 `3b0a1856832c47de3df3857c5d444ae129a6f3602b8a439459a482ba1a650ccd`.
Unallocated space and slack outside added files belong to that pinned release.

| Payload | Bytes | SHA-256 | Source | Licence |
| --- | ---: | --- | --- | --- |
| `AUTOEXEC.COM` | 803 | `df9dbf1c2dc1111ed260b31362f6bee1f3c1f460d3a842182ca25951006d6c6a` | z80-measurement/src/lsx/{autoexec,loader,sound}.asm and src/ident/flags.asm | BSD-2-Clause |
| `BPBINFO.COM` | 995 | `b2d09a70bdf534d7135858200ca9005b75cca45bce0a984726fb1cbb9bd37189` | LSX | MIT |
| `EMM.COM` | 405 | `ef80f772a622022e598e035c6cd5e04e9030a10d0c5fe407e2d6fadf06fa0561` | LSX | MIT |
| `FAKEFREE.COM` | 159 | `ac9b3124cf045553073878d2b092f33ee09a02e7b67434f2810353483dbceb85` | LSX | MIT |
| `FORMAT.COM` | 2187 | `de1927ae1b55813ff30142fbcf725d8ea0d88d6ccb99515752b903d213ad186e` | LSX | MIT |
| `GCV.COM` | 944 | `2948b7d15e187418e600157580b1e1d453f7b69bcd896e15376aca56a611591b` | LSX | MIT |
| `GL3.COM` | 977 | `039afabc8e9c6cc8d0ce79aea339cde4b1d6c9fe16b29bd51eeac3b89abe9a01` | LSX | MIT |
| `HDD.COM` | 1254 | `ebb2949baea45e3b6ee9b5344d41ba854529d5b2161fe4986d945528525ff5cb` | LSX | MIT |
| `JAPAN2HD.COM` | 138 | `c6c66d4fa83edb33b1506d8c97d1ed1efd8b684fd1483e54a24b997cffca3644` | LSX | MIT |
| `KANJI.COM` | 396 | `607a81547ce4b57a60cb0eff6423d820fa9d68134d87a4828c0ffce720f364c9` | LSX | MIT |
| `LA.COM` | 386 | `b95dd9f7656c3e2bf7ea425e2cbf823e143911e9cd829df3c44c2af82c662ee5` | LSX | MIT |
| `LD.BIN` | 9728 | `dfeb519e15548d0cee3a0d4b601052dcfaf17cb11e367e24e84ba3961219cc82` | LSX | MIT |
| `LD.COM` | 349 | `3e41ad56eeeb88c5c56aa25505d6434e2cae0975f71136bd72cd877971b5dfbe` | LSX | MIT |
| `LD88.BIN` | 9984 | `e473bf8a5082ec4f9737b8b1b7ca5e0fbdfa2e1496c9eb3e76dbcbe73a1be612` | LSX | MIT |
| `LD8X.BIN` | 10496 | `0f83789197cafc0f47e3347fdfb729c70d82e2bc76af51dfa5910d07c88df09f` | LSX | MIT |
| `LSXLIC.TXT` | 1077 | `e4d7b5b935fe03c91eb20b08cceabed49ec44c6f40da3049c9ef9a6cf9c0bd3b` | LSX | MIT |
| `M8A40.COM` | 538 | `1c20defa03b3cfba71508039900d993c2c576975984b4fd56072d5b5a8a79c49` | LSX | MIT |
| `M8A80.COM` | 538 | `f20b5058c90d33620a2cd4f197f11b8aa8829641d108540001ffffd6124942f1` | LSX | MIT |
| `MAG.COM` | 3213 | `5f0da3f974240d60521a04a4ba2b04a9d4b8d3ff8e09fdc3954a898b867f6089` | LSX | MIT |
| `MAGA.COM` | 2061 | `88d8bd677b6d5b1f9cb6428d7a7b94ea57f39e0a96e1690daf5349c3c08aceac` | LSX | MIT |
| `MAKEBPB.COM` | 340 | `ddc4d3964569eff6e5133806f46f3ddc0ee85585f078ca7fe98d74f60db118d6` | LSX | MIT |
| `MAKESYS.COM` | 665 | `15931194e3d43bb4b4dfceb799316919a16639c49c75cc1951faa1b6c0e9c1b1` | LSX | MIT |
| `MKDIR.COM` | 394 | `a3c780435f2d0f4c761812307cf0b6145bf500bb65fd69fa3fd6ad3d6955252c` | LSX | MIT |
| `MODE.COM` | 462 | `1b6bdd43b801f3dcb7bcaafe05d5ba455cb95347235809077d88566b0c4f6b44` | LSX | MIT |
| `MZ15W80.COM` | 3784 | `92840cc20b5d89144bda8a3c7ea0f887df052c849da4b2d845ba9efb2adc9ad7` | LSX | MIT |
| `PAUSE.COM` | 110 | `4e24f6e68abdf0cbc1bd7b7e93285eb4d72f72ebce3e6f37b45d60244afdc653` | LSX | MIT |
| `PMEXTLD.COM` | 569 | `c68c5eab3d1d287e1390ff4f04cbd811b9ba3b6d1d7e8f26082901bf16bceb24` | LSX | MIT |
| `PWD.COM` | 384 | `fd7ddf2aeaaec96986ab37a325a50f92ead3fd183b06d5b3b51d8f33d7854657` | LSX | MIT |
| `RAMF.COM` | 704 | `ebdc7a1ff77d7a7620a17f061b4d0364afd689545d4c236d87344d24845699aa` | LSX | MIT |
| `RLC.COM` | 1226 | `db08ae42aa419fdded432c0c1beb023532a6101049acc9850a6212f5c6fb78cb` | LSX | MIT |
| `RMDIR.COM` | 340 | `c96fe74e860ddabc4e7bd8367bca4997ea43260256fce5937a1a8aba8627beb3` | LSX | MIT |
| `SC.COM` | 992 | `d20976732666b336de2cfb3fc09d5561a641f10b5691f1e265818c8e91f2c432` | LSX | MIT |
| `SOSDIR.COM` | 576 | `4ee89c32b0259d3304a90583da510a3e8344ed2325b7290815bc970282b28b38` | LSX | MIT |
| `SOSDISK.COM` | 602 | `d76f12c5822e6145a8c90755a9d133de020260789a5404ad12e50fa1982d465a` | LSX | MIT |
| `SYS.COM` | 1813 | `fc65f5850dd71a477ec5db2da4c85135102b3160b38f3d264e9bc99d3b21399b` | LSX | MIT |
| `TYPE.COM` | 105 | `b5dc401abc0393c95deacdd2ab31921a37d03dcc31d6bcb6a1fc344c9ebb9e25` | LSX | MIT |
| `UNZIPFIX.COM` | 1275 | `6ef63f65aa1237a76234191cab538ffa68191e64024242f1cf69ea5e765cf006` | LSX | MIT |
| `VIEW.COM` | 1000 | `f046ac993bae4f79e4694effb1d9994d5e9b5801c2591b13bf58ca43b02788f2` | LSX | MIT |
| `bootstrap (C0 H0 R1 and R10)` | 768 | `e0dbe6ea9df9677b465a754473a46e8c25d49f7be087bbe70efc5324f9dcf61c` | LSX | MIT |
