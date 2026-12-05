#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script); the files it changes are phoneME's skin (GPL-2.0).
# skin-patch.py <jrt dir> -- MIDlets in the system's colours (2026-12-03: the user, "it should not be blue and
# yellow"). phoneME's LCDUI (chameleon) takes its colours from j3/data/cfg/skin.bin and its backgrounds from the PNGs
# next to it: a striped blue tile behind every screen, a blue title bar and soft-key bar, a yellow highlight, yellow
# menus and alerts. Here, from the originals (kept once as <name>.orig):
# 1. skin.bin: each of the skin's colours (32-bit little-endian integers among its properties) becomes one of the
#    system's (apps/common/fpui.h); the values are the skin's own, distinctive, and replaced only where they stand
#    as whole properties (4-byte aligned after the 17-byte header);
# 2. screen.image_bg.png (the tile): the system's background colour;
# 3. menu.image_bg*.png and alert.image_bg*.png: repainted in the system's panel colours, shape and alpha kept.
import os, struct, sys, zlib

cfg = sys.argv[1].rstrip("/") + "/j3/data/cfg/"

# the skin's colour -> the system's (fpui.h: Background, Panel, Text, Selection, SelectionEdge, Accent, PanelEdge)
COLOURS = {
    0xFFCC33: 0xF3DCE5,   # highlight, focus borders, alert background -> Selection
    0x1F3FB1: 0x455A78,   # title bar -> TitleText (dark slate, the white title text stays readable)
    0x264DB6: 0x3A4864,   # soft-key bar -> a darker slate
    0xFF9933: 0x9C3958,   # soft keys with a menu up -> Accent
    0xF06409: 0x9C3958,   # soft keys in an alert -> Accent
    0xFFEAA1: 0xFBFCFE,   # menu background -> Panel
    0x96DBDB: 0xE4EAF2,   # ticker -> Stripe
    0xA3E2F8: 0xE4EAF2,   # input mode, predictive text -> Stripe
    0x336699: 0x8396B0,   # their borders -> PanelEdge
    0xCCFFFF: 0xFBFCFE,   # choice (pop-up) background -> Panel
    0x003366: 0x4B5879,   # choice borders, scroll, thumb -> Text
    0xC9E8FF: 0xFBFCFE,   # date field -> Panel
    0x0D3964: 0x4B5879,
    0xCEDFEF: 0xC0839B,   # scroll bar -> SelectionEdge
    0x7199E1: 0xC0839B,   # string item buttons -> SelectionEdge
    0x003399: 0x9C3958,   # links -> Accent
    0xFFEDA0: 0xFBFCFE,   # date editor -> Panel
    0xF4DDD7: 0xFBFCFE,
    0xFF7012: 0x9C3958,
    0x8DB0D9: 0xB7C4D4,   # shadows
}
BACKGROUND = (0xEE, 0xF2, 0xF7)
PANEL_LIGHT = (0xFB, 0xFC, 0xFE)
PANEL_DARK = (0x83, 0x96, 0xB0)


def original(name):
    path = cfg + name
    orig = path + ".orig"
    if not os.path.exists(orig):
        os.rename(path, orig)
    return path, open(orig, "rb").read()


# 1. skin.bin
path, data = original("skin.bin")
d = bytearray(data)
changed = 0
for off in range(17, len(d) - 3, 4):
    v = struct.unpack_from("<i", d, off)[0]
    if v in COLOURS:
        struct.pack_into("<i", d, off, COLOURS[v])
        changed += 1
# and the two soft buttons change sides: phoneME gives its left button the negative command (Exit, Back) and the
# right one the others; S60 has them the other way round. SOFTBTN_BUTTON_ALIGN_X {LEFT, RIGHT} and _ANCHOR_X {5, -5}
# (each a length, 2, then the values) become {RIGHT, LEFT} and {-5, 5}; phehost-patch.py swaps the keys to match
old = b"".join(struct.pack("<i", v) for v in (2, 4, 8, 2, 85, 85, 2, 5, -5))
new = b"".join(struct.pack("<i", v) for v in (2, 8, 4, 2, 85, 85, 2, -5, 5))
at = bytes(d).find(old)
assert at >= 0 and bytes(d).count(old) == 1, "skin-patch: the soft buttons' anchor"
d[at:at + len(old)] = new
open(path, "wb").write(bytes(d))
print("skin-patch: skin.bin, %d colours, the soft buttons swapped" % changed)


# PNGs: read (colour types 2, 3, 6; 8 bits), write RGBA
def read_png(blob):
    i, idat, pal, trns = 8, b"", None, None
    w = h = ct = 0
    while i < len(blob):
        n = struct.unpack(">I", blob[i:i + 4])[0]
        t = blob[i + 4:i + 8]
        c = blob[i + 8:i + 8 + n]
        if t == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", c[:10])
            assert bd == 8, "skin-patch: an 8-bit PNG"
        elif t == b"PLTE":
            pal = c
        elif t == b"tRNS":
            trns = c
        elif t == b"IDAT":
            idat += c
        i += 12 + n
    bpp = {2: 3, 3: 1, 6: 4}[ct]
    raw = zlib.decompress(idat)
    stride = w * bpp
    prev = bytearray(stride)
    o = 0
    px = []
    for y in range(h):
        f = raw[o]
        o += 1
        cur = bytearray(raw[o:o + stride])
        o += stride
        for x in range(stride):
            a = cur[x - bpp] if x >= bpp else 0
            b = prev[x]
            cc = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                cur[x] = (cur[x] + a) & 255
            elif f == 2:
                cur[x] = (cur[x] + b) & 255
            elif f == 3:
                cur[x] = (cur[x] + (a + b) // 2) & 255
            elif f == 4:
                pp = a + b - cc
                pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - cc)
                cur[x] = (cur[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else cc)) & 255
        row = []
        for x in range(w):
            if ct == 2:
                row.append((cur[3 * x], cur[3 * x + 1], cur[3 * x + 2], 255))
            elif ct == 6:
                row.append(tuple(cur[4 * x:4 * x + 4]))
            else:
                k = cur[x]
                alpha = trns[k] if trns and k < len(trns) else 255
                row.append((pal[3 * k], pal[3 * k + 1], pal[3 * k + 2], alpha))
        px.append(row)
        prev = cur
    return w, h, px


def write_png(path, w, h, px):
    raw = b"".join(b"\x00" + bytes(v for p in row for v in p) for row in px)
    chunk = lambda t, c: struct.pack(">I", len(c)) + t + c + struct.pack(">I", zlib.crc32(t + c) & 0xFFFFFFFF)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# 2. the screen's tile: the system's background
path, blob = original("screen.image_bg.png")
w, h, px = read_png(blob)
write_png(path, w, h, [[BACKGROUND + (255,)] * w for _ in range(h)])


# 3. the menus' and alerts' pieces: each pixel's lightness between the panel's dark edge and its light colour
def repaint(name):
    path, blob = original(name)
    w, h, px = read_png(blob)
    out = []
    for row in px:
        r2 = []
        for r, g, b, a in row:
            lum = (r * 3 + g * 6 + b) / 2550.0
            t = min(1.0, max(0.0, (lum - 0.25) / 0.6))
            r2.append(tuple(int(PANEL_DARK[k] + (PANEL_LIGHT[k] - PANEL_DARK[k]) * t) for k in range(3)) + (a,))
        out.append(r2)
    write_png(path, w, h, out)


pieces = sorted(n for n in os.listdir(cfg)
                if (n.startswith("menu.image_bg") or n.startswith("alert.image_bg")) and n.endswith(".png"))
for n in pieces:
    repaint(n)
print("skin-patch: the background tile and %d menu and alert pieces" % len(pieces))

# 4. the images compiled into the runtime (skin_rom_images.py)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import skin_rom_images
skin_rom_images.patch(sys.argv[1])
