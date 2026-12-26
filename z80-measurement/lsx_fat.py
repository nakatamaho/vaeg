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

"""Sector-preserving FAT12 access for the LSX-Dodgers PC-88 2D format."""

import re
import struct


class FatError(ValueError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = 'Z80DIAG_LSX_' + code


class Disk:
    # The PC-88 release IPL is not a DOS BPB. Its embedded geometry and the
    # upstream 88DPB.ASM define the layout: 512-byte logical sectors except
    # the IPL; C0H0 R10 is a separate bootstrap sector outside FAT.
    FAT = 1
    ROOT = 5
    DATA = 12
    LIMIT = 356  # exclusive cluster number; c maps to logical 8 + 2*c

    def __init__(self, image, *, readback=False, salvage=False, orphan_warnings=None):
        self.image = bytearray(image)
        crc_sectors = {}
        self.sectors = []
        if (len(image) < 688 or image[27] != 0 or
                struct.unpack_from('<I', image, 28)[0] != len(image)):
            raise FatError('GEOMETRY', 'invalid size or D88 type')
        offsets = struct.unpack_from('<164I', image, 32)
        # The built image numbers its 80 tracks 0-79. A disk read back by a
        # drive that steps 80 cylinders may number the same tracks by that
        # drive's cylinders, 2c, leaving every other cylinder empty; the
        # sector headers still name cylinder c. Accept that table only for
        # a returned disk.
        index = list(range(80))
        if readback and not offsets[2] and not any(offsets[160:]):
            index = [4 * (track // 2) + track % 2 for track in range(80)]
        slots = set(index)
        pos = 688
        # 1.64 stored a short R10 immediately after R1. In 1.67a R10
        # follows R9 and is a full 512 bytes. Bind each to its own IPL.
        legacy = image[pos + 17:pos + 25] == b'LD78(IPL'
        if not legacy and image[pos + 17:pos + 25] != b'LD78!IPL':
            raise FatError('GEOMETRY', 'unexpected IPL signature')
        for track in range(80):
            if offsets[index[track]] != pos:
                raise FatError('GEOMETRY', 'unexpected track offset')
            ids = range(1, 10)
            if track == 0:
                ids = (1, 10, *range(2, 10)) if legacy else range(1, 11)
            for sector in ids:
                size = 256 if track == 0 and (sector == 1 or legacy and sector == 10) else 512
                header = struct.pack('<4BH8xH', track // 2, track % 2, sector,
                                     1 if size == 256 else 2, len(ids), size)
                if (readback and not salvage and orphan_warnings is not None and
                        len(self.sectors) >= self.DATA and image[pos+8:pos+9] in (b'\xa0', b'\xb0')):
                    status = image[pos+8]
                    header = header[:8] + bytes([status]) + header[9:]
                    crc_sectors[len(self.sectors)] = f'C{track // 2} H{track % 2} S{sector} CRC {status:02X}'
                if image[pos:pos + 16] != header or pos + 16 + size > len(image):
                    raise FatError('GEOMETRY', 'unexpected sector header')
                if track == 0 and sector == 10:
                    self.second_bootstrap = bytes(image[pos + 16:pos + 16 + size])
                else:
                    self.sectors.append((pos + 16, size))
                pos += 16 + size
        if pos != len(image) or any(offsets[i] for i in range(164) if i not in slots):
            raise FatError('GEOMETRY', 'unexpected tail')
        self.fat = bytearray(self.read(self.FAT, 2))
        self.root = bytearray(self.read(self.ROOT, self.DATA - self.ROOT))
        self.mirror = self.read(self.FAT + 2, 2)
        # LSX writes the primary FAT only. Never treat the stale mirror
        # as a fallback; validate the primary against the live root.
        if (self.fat[:3] != b'\xfd\xff\xff' or self.mirror[:3] != self.fat[:3] or
                (not readback and self.fat != self.mirror)):
            raise FatError('FAT', 'invalid FAT header or inconsistent mirrors')
        if not salvage:
            files = self.files(numbered=readback)  # validates ownership, including cross-links
            if crc_sectors:
                # Only an unpaired WAITPRB log can be discarded. Never relax
                # status checks for metadata, valid pairs, slack or free space.
                for offset in range(0, len(self.root), 32):
                    entry = self.root[offset:offset + 32]
                    if not entry[0]:
                        break
                    if not re.fullmatch(rb'WP[0-9]{2}    LOG', entry[:11]):
                        continue
                    stem = entry[:4].decode('ascii')
                    if stem + '.REC' in files:
                        continue
                    cluster, length = struct.unpack_from('<HI', entry, 26)
                    while length > 0:
                        for i in range(min(2, (length + 511) // 512)):
                            warning = crc_sectors.pop(8 + 2 * cluster + i, None)
                            if warning:
                                orphan_warnings.append((stem + '.LOG', i, warning))
                        cluster = self.fat_get(cluster)
                        length -= 1024
                if crc_sectors:
                    raise FatError('CRC', next(iter(crc_sectors.values())))

    def read(self, sector, count):
        return b''.join(self.image[p:p + n] for p, n in self.sectors[sector:sector + count])

    def write(self, sector, data):
        assert len(data) % 512 == 0 and 0 < sector <= len(self.sectors) - len(data) // 512
        for offset in range(0, len(data), 512):
            p, n = self.sectors[sector + offset // 512]
            assert n == 512
            self.image[p:p + n] = data[offset:offset + n]

    def fat_get(self, cluster):
        word = struct.unpack_from('<H', self.fat, cluster * 3 // 2)[0]
        return (word >> 4 if cluster & 1 else word) & 0xfff

    def fat_set(self, cluster, value):
        pos = cluster * 3 // 2
        word = struct.unpack_from('<H', self.fat, pos)[0]
        word = (word & 15) | (value << 4) if cluster & 1 else (word & 0xf000) | value
        struct.pack_into('<H', self.fat, pos, word)

    def files(self, *, numbered=False, salvage=False):
        files = {}
        used = set()
        entries = []
        for offset in range(0, len(self.root), 32):
            entry = self.root[offset:offset + 32]
            if entry[0] == 0:
                break
            if entry[0] == 0xe5:
                continue
            if entry[11] & 0x18:
                raise FatError('ROOT', 'only regular root files are supported')
            try:
                name = (bytes(entry[:8]).rstrip() + b'.' + bytes(entry[8:11]).rstrip()).decode('ascii')
            except UnicodeDecodeError as error:
                raise FatError('ROOT', 'non-ASCII root filename') from error
            result = (numbered or salvage) and re.fullmatch(r'ZD[0-9]{2}\.(REC|LOG)', name)
            if salvage:
                entries.append((name, result, *struct.unpack_from('<HI', entry, 26)))
                continue
            if name in files:
                if result:
                    raise FatError('DUPLICATE_NUMBER', f'duplicate {name}')
                raise FatError('ROOT', 'duplicate filename')
            cluster, length = struct.unpack_from('<HI', entry, 26)
            files[name] = self.file_data(cluster, length, used)
        return self.salvage_files(entries) if salvage else files

    def salvage_files(self, entries):
        # Collect claims independently, including reachable clusters of a
        # broken chain. Root order must not grant ownership to either file.
        chains = []
        owners = {}
        for index, (_, _, cluster, length) in enumerate(entries):
            chain = {}
            while 2 <= cluster < self.LIMIT and cluster not in chain:
                chain[cluster] = None
                owners.setdefault(cluster, []).append(index)
                cluster = self.fat_get(cluster)
            valid_end = cluster >= 0xff8 if length else cluster == 0
            chains.append((chain, valid_end and len(chain) == (length + 1023) // 1024))
        shared = {index for indices in owners.values() if len(indices) > 1 for index in indices}
        files = {}
        broken_numbers = set()
        for index, (name, result, _, length) in enumerate(entries):
            chain, valid = chains[index]
            if result and (not valid or index in shared):
                broken_numbers.add(name[:4])
            if name in files:
                if not result:
                    raise FatError('ROOT', 'duplicate filename')
                files[name] = FatError('DUPLICATE_NUMBER', f'duplicate {name}')
            elif result and not length:
                files[name] = FatError('ZERO_LENGTH', f'{name} is empty')
            elif result:
                files[name] = b''.join(self.read(8 + 2 * c, 2) for c in chain)[:length]
            else:
                files[name] = None  # Only numbered files are decoded in salvage mode.
        for name, result, _, _ in entries:
            if result and name[:4] in broken_numbers:
                files[name] = FatError('CHAIN', f'{name} has a broken or shared cluster chain')
        return files

    def file_data(self, cluster, length, used):
        data = bytearray()
        chain = set()
        for _ in range((length + 1023) // 1024):
            if not 2 <= cluster < self.LIMIT or cluster in used or cluster in chain:
                raise FatError('CHAIN', 'invalid, cyclic or shared cluster')
            chain.add(cluster)
            data.extend(self.read(8 + 2 * cluster, 2))
            cluster = self.fat_get(cluster)
        if (length and cluster < 0xff8) or (not length and cluster != 0):
            raise FatError('CHAIN', 'cluster chain does not match file size')
        used.update(chain)
        return bytes(data[:length])

    def replace(self, name, data):
        # Rewrite an existing file of the same length in its own clusters;
        # bytes past its end in the last cluster are kept.
        if self.fat != self.mirror:
            raise FatError('FAT', 'cannot edit an image with a stale FAT mirror')
        existing = self.files()
        if name not in existing or len(existing[name]) != len(data):
            raise FatError('NAME', 'replacement needs an existing file of the same length')
        stem, ext = name.encode('ascii').split(b'.')
        for offset in range(0, len(self.root), 32):
            if self.root[offset:offset + 11] == stem.ljust(8) + ext.ljust(3):
                cluster = struct.unpack_from('<H', self.root, offset + 26)[0]
                break
        for i in range(0, len(data), 1024):
            old = self.read(8 + 2 * cluster, 2)
            chunk = data[i:i + 1024]
            self.write(8 + 2 * cluster, chunk + old[len(chunk):])
            cluster = self.fat_get(cluster)
        result = bytes(self.image)
        if Disk(result).files() != {**existing, name: bytes(data)}:
            raise FatError('VERIFY', 'replaced file failed readback')
        return result

    def add(self, files):
        if self.fat != self.mirror:
            raise FatError('FAT', 'cannot edit an image with a stale FAT mirror')
        existing = self.files()
        for name in files:
            if not re.fullmatch(r'[A-Z0-9_]{1,8}\.[A-Z0-9_]{1,3}', name) or name in existing:
                raise FatError('NAME', 'invalid or existing 8.3 name')
        last = max((p for p in range(0, len(self.root), 32) if self.root[p]), default=-32)
        slots = list(range(last + 32, len(self.root), 32))
        if any(self.root[p] == 0 for p in range(0, last, 32)):
            raise FatError('ROOT', 'directory entries after end marker')
        high = max((c for c in range(2, self.LIMIT) if self.fat_get(c)), default=1)
        free = list(range(high + 1, self.LIMIT))
        if len(slots) < len(files) or len(free) < sum((len(d) + 1023) // 1024 for d in files.values()):
            raise FatError('SPACE', 'insufficient FAT12 clusters or directory entries')
        for (name, data), slot in zip(files.items(), slots):
            stem, ext = name.encode('ascii').split(b'.')
            size = (len(data) + 1023) // 1024
            chain, free = free[:size], free[size:]
            for i, (cluster, next_cluster) in enumerate(zip(chain, chain[1:] + [0xfff])):
                self.fat_set(cluster, next_cluster)
                self.write(8 + 2 * cluster, data[i * 1024:(i + 1) * 1024].ljust(1024, b'\0'))
            self.root[slot:slot + 32] = struct.pack('<8s3sB10xHHHI', stem.ljust(8), ext.ljust(3),
                                                   0x20, 0, 0x21, chain[0] if chain else 0, len(data))
        self.write(self.FAT, self.fat)
        self.write(self.FAT + 2, self.fat)
        self.mirror = bytes(self.fat)
        self.write(self.ROOT, self.root)
        result = bytes(self.image)
        if Disk(result).files() != {**existing, **files}:
            raise FatError('VERIFY', 'inserted files failed readback')
        return result
