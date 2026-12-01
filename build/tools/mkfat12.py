#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""mkfat12 -- build a small FAT12 "superfloppy" image (no MBR), pre-populated with files.

The C: drive of the minigui ROM only carries the bitmap font (Resource/Fonts/ceurope.gdr, 31 KB). symbian-2010's
tools/mkfat.py writes FAT16 with 2 KB clusters, so its smallest image is about 8 MB, too much for the 215's 64 MB of
RAM. FAT12 allows an image of 1 MB.

FAT12 is fine for the file server as long as the media driver does NOT report EMediaRam: fat_table.cpp
(CFatTable::NewL) only refuses FAT12 for EMediaRam (CRamFatTable); every other media type gets CAtaFatTable, which
supports FAT12. syborg_mednvmemory.cpp reports EMediaHardDisk, and the 215's C: driver is based on it.

The image is deterministic: fixed volume serial and fixed timestamps, so the same input always gives the same bytes.

    python3 build/tools/mkfat12.py out.img 'Resource/Fonts/ceurope.gdr=path/to/CEUROPE.GDR' [...] [--size 0x100000]

8.3 names only (upper-cased); directories are created as needed; every directory except the root gets one cluster.
"""
import struct
import sys

SECTOR = 512
VOLUME_SERIAL = 0x46505331          # "FPS1"
# 2026-11-24 12:00:00, FAT encoding
FAT_DATE = ((2026 - 1980) << 9) | (11 << 5) | 24
FAT_TIME = (12 << 11) | (0 << 5) | 0


def name83(name):
    base, _, ext = name.upper().partition(".")
    if not (0 < len(base) <= 8 and len(ext) <= 3):
        raise SystemExit(f"mkfat12: '{name}' is not an 8.3 name")
    return base.ljust(8).encode("ascii") + ext.ljust(3).encode("ascii")


class Fat12:
    def __init__(self, size):
        if size % SECTOR:
            raise SystemExit("mkfat12: size must be a multiple of 512")
        self.total = size // SECTOR
        if self.total > 0xFFFF:
            raise SystemExit("mkfat12: image too large for FAT12 here (max 32 MB)")
        self.spc = 1
        while True:
            self.reserved, self.nfats, self.root_ents = 1, 2, 224
            self.root_secs = self.root_ents * 32 // SECTOR
            guess = (self.total - self.reserved - self.root_secs) // self.spc
            self.fatsz = ((guess + 2) * 3 // 2 + SECTOR - 1) // SECTOR
            self.first_data = self.reserved + self.nfats * self.fatsz + self.root_secs
            self.clusters = (self.total - self.first_data) // self.spc
            if self.clusters < 4085:
                break
            self.spc *= 2
        if self.clusters < 16:
            raise SystemExit("mkfat12: image too small")
        self.csize = self.spc * SECTOR
        self.img = bytearray(size)
        self.fat = [0] * (self.clusters + 2)
        self.fat[0], self.fat[1] = 0xFF8, 0xFFF
        self.next_free = 2
        self.root = []                  # 32-byte entries of the root directory
        self.dirs = {"": None}          # path -> (cluster, entries list)

    def alloc(self, n):
        first = self.next_free
        if first + n > self.clusters + 2:
            raise SystemExit("mkfat12: image full")
        for i in range(n):
            self.fat[first + i] = first + i + 1 if i < n - 1 else 0xFFF
        self.next_free += n
        return first

    def cluster_off(self, c):
        return (self.first_data + (c - 2) * self.spc) * SECTOR

    @staticmethod
    def entry(name11, attr, cluster, size):
        return struct.pack("<11sB10sHHHI", name11, attr, b"\0" * 10, FAT_TIME, FAT_DATE, cluster, size)

    def entries_of(self, path):
        return self.root if path == "" else self.dirs[path][1]

    def mkdir(self, path):
        if path in self.dirs:
            return
        parent, _, leaf = path.rpartition("/")
        self.mkdir(parent)
        c = self.alloc(1)
        parent_cluster = 0 if parent == "" else self.dirs[parent][0]
        ents = [self.entry(b".          ", 0x10, c, 0), self.entry(b"..         ", 0x10, parent_cluster, 0)]
        self.dirs[path] = (c, ents)
        self.entries_of(parent).append(self.entry(name83(leaf), 0x10, c, 0))

    def add_file(self, path, data):
        parent, _, leaf = path.rpartition("/")
        self.mkdir(parent)
        n = max(1, (len(data) + self.csize - 1) // self.csize)
        c = self.alloc(n) if data else 0
        if data:
            off = self.cluster_off(c)
            self.img[off:off + len(data)] = data
        self.entries_of(parent).append(self.entry(name83(leaf), 0x20, c, len(data)))

    def write(self, out):
        b = self.img
        # boot sector / BPB
        struct.pack_into("<3s8sHBHBHHBHHHII", b, 0, b"\xEB\x3C\x90", b"FPSYMBN ", SECTOR, self.spc,
                         self.reserved, self.nfats, self.root_ents, self.total, 0xF8, self.fatsz, 32, 2, 0, 0)
        struct.pack_into("<BBBI11s8s", b, 36, 0x80, 0, 0x29, VOLUME_SERIAL, b"NO NAME    ", b"FAT12   ")
        b[510:512] = b"\x55\xAA"
        # FAT12 tables
        fat = bytearray(self.fatsz * SECTOR)
        for n, v in enumerate(self.fat):
            o = n * 3 // 2
            if n % 2 == 0:
                fat[o] = v & 0xFF
                fat[o + 1] = (fat[o + 1] & 0xF0) | ((v >> 8) & 0x0F)
            else:
                fat[o] = (fat[o] & 0x0F) | ((v << 4) & 0xF0)
                fat[o + 1] = (v >> 4) & 0xFF
        for i in range(self.nfats):
            o = (self.reserved + i * self.fatsz) * SECTOR
            b[o:o + len(fat)] = fat
        # root directory
        if len(self.root) > self.root_ents:
            raise SystemExit("mkfat12: root directory full")
        o = (self.reserved + self.nfats * self.fatsz) * SECTOR
        b[o:o + 32 * len(self.root)] = b"".join(self.root)
        # other directories: one cluster each
        for path, v in self.dirs.items():
            if v is None:               # the root ("") lives in the root directory region
                continue
            c, ents = v
            if len(ents) * 32 > self.csize:
                raise SystemExit(f"mkfat12: directory {path} needs more than one cluster")
            o = self.cluster_off(c)
            b[o:o + 32 * len(ents)] = b"".join(ents)
        with open(out, "wb") as f:
            f.write(b)


def main():
    a = sys.argv[1:]
    size = 0x100000
    if "--size" in a:
        i = a.index("--size")
        size = int(a[i + 1], 0)
        del a[i:i + 2]
    if not a:
        raise SystemExit(__doc__)
    out, specs = a[0], a[1:]
    fs = Fat12(size)
    for s in specs:
        dst, _, src = s.partition("=")
        fs.add_file(dst.replace("\\", "/").strip("/"), open(src, "rb").read())
    fs.write(out)
    used = fs.next_free - 2
    print(f"wrote {out}: {size >> 10} KB FAT12, {fs.clusters} clusters of {fs.csize} B ({used} used), "
          f"{len(specs)} files")


if __name__ == "__main__":
    main()
