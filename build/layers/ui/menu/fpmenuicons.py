#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""fpmenuicons -- the menu's icons for our applications and folders, drawn here: Z:\\resource\\apps\\fpmenuicons.mif.

Our applications carry no icon in their registration, and the release's icon files (svg in .mif) cannot be drawn in
this build, which has no SVG engine. The Menu Content Service takes an item's icon from its icon_file, icon_id and
mask_id attributes (mcsmenuiconutility.cpp, GetIconL) when the skin has none, so menu/matrixmenudata.xml names this
file, and the icon server draws these entries in NeoSymbian's NBMP format (ARGB pixels, scaled to the size asked for;
the alpha is the mask: icon n is MIF id 16384 + 2n, its mask the next id, the same entry).

Each icon: a rounded tile with a vertical gradient in the application's colour, and a white pictogram, drawn with
4x4 supersampling. ICONS keeps the order, so the ids in matrixmenudata.xml stay (16384 + 2 * index).

    python3 fpmenuicons.py <out.mif> [--png <dir>]   (apply.sh, into toolchain/shims_ui/; --png: previews, for us)
"""

import math
import struct
import sys

SIZE = 48
SS = 4  # supersampling


def mix(a, b, t):
    t = min(max(t, 0.0), 1.0)
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def hexc(c):
    return ((c >> 16) & 255, (c >> 8) & 255, c & 255)


# --- shapes: functions (x, y) -> inside, on a 0..1 square
def rrect(x0, y0, x1, y1, r):
    def f(x, y):
        cx = min(max(x, x0 + r), x1 - r)
        cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r and x0 <= x <= x1 and y0 <= y <= y1
    return f


def circle(cx, cy, r):
    return lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def ring(cx, cy, r, w):
    return lambda x, y: (r - w) ** 2 <= (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def seg(ax, ay, bx, by, w):
    def f(x, y):
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
        px, py = ax + t * dx, ay + t * dy
        return (x - px) ** 2 + (y - py) ** 2 <= (w / 2) ** 2
    return f


def union(*fs):
    return lambda x, y: any(f(x, y) for f in fs)


def minus(a, b):
    return lambda x, y: a(x, y) and not b(x, y)


# --- pictograms (white, over the tile)
def p_folder():
    return union(rrect(0.22, 0.30, 0.50, 0.42, 0.04), rrect(0.22, 0.36, 0.78, 0.72, 0.05))


def p_page(lines=3, band=False):
    page = rrect(0.28, 0.20, 0.72, 0.80, 0.04)
    holes = [rrect(0.35, 0.34 + 0.12 * i, 0.65, 0.39 + 0.12 * i, 0.02) for i in range(lines)]
    shape = minus(page, union(*holes)) if holes else page
    if band:
        shape = minus(shape, rrect(0.28, 0.62, 0.72, 0.74, 0.0))
    return shape


def p_calc():
    keys = [rrect(0.26 + 0.17 * c, 0.42 + 0.13 * r, 0.38 + 0.17 * c, 0.52 + 0.13 * r, 0.02)
            for r in range(3) for c in range(3)]
    return union(rrect(0.26, 0.20, 0.74, 0.34, 0.03), *keys)


def p_clock():
    return union(ring(0.5, 0.5, 0.29, 0.06), seg(0.5, 0.5, 0.5, 0.30, 0.06), seg(0.5, 0.5, 0.64, 0.58, 0.06))


def p_snake():
    pts = [(0.26, 0.66), (0.36, 0.56), (0.46, 0.64), (0.56, 0.54), (0.64, 0.44), (0.56, 0.34)]
    body = union(*[seg(*pts[i], *pts[i + 1], 0.11) for i in range(len(pts) - 1)])
    return minus(union(body, circle(0.60, 0.30, 0.09)), circle(0.62, 0.28, 0.025))


def p_info():
    return union(minus(circle(0.5, 0.5, 0.30), union(circle(0.5, 0.36, 0.045), rrect(0.46, 0.45, 0.54, 0.68, 0.02))))


def p_apps():
    return union(*[rrect(0.26 + 0.27 * c, 0.26 + 0.27 * r, 0.47 + 0.27 * c, 0.47 + 0.27 * r, 0.04)
                   for r in range(2) for c in range(2)])


def p_shell():
    return union(seg(0.28, 0.36, 0.44, 0.50, 0.07), seg(0.44, 0.50, 0.28, 0.64, 0.07), rrect(0.50, 0.62, 0.72, 0.68, 0.02))


def p_java():
    # a cup with its handle and two lines of steam
    cup = rrect(0.28, 0.44, 0.64, 0.76, 0.06)
    handle = minus(ring(0.66, 0.58, 0.09, 0.045), rrect(0.50, 0.40, 0.64, 0.80, 0.0))
    steam = union(seg(0.38, 0.38, 0.42, 0.24, 0.035), seg(0.50, 0.38, 0.54, 0.22, 0.035))
    return union(cup, handle, steam)


def p_docs():
    return union(minus(rrect(0.30, 0.18, 0.74, 0.78, 0.04), rrect(0.36, 0.30, 0.68, 0.70, 0.02)),
                 rrect(0.40, 0.36, 0.64, 0.40, 0.01), rrect(0.40, 0.46, 0.64, 0.50, 0.01),
                 rrect(0.40, 0.56, 0.58, 0.60, 0.01))


def p_picture():
    # a framed picture: a sun and two hills (the gallery, 2026-12-03)
    frame = minus(rrect(0.22, 0.28, 0.78, 0.74, 0.04), rrect(0.27, 0.33, 0.73, 0.69, 0.02))
    sun = circle(0.62, 0.43, 0.055)
    hills = union(seg(0.30, 0.66, 0.44, 0.50, 0.05), seg(0.44, 0.50, 0.56, 0.62, 0.05),
                  seg(0.50, 0.66, 0.60, 0.56, 0.05), seg(0.60, 0.56, 0.70, 0.66, 0.05))
    return union(frame, sun, hills)


def p_capture():
    """A screenshot: the four corners of a frame, and a lens in the middle."""
    w = 0.06
    corners = []
    for x0, x1, y0, y1 in ((0.24, 0.40, 0.24, 0.40), (0.76, 0.60, 0.24, 0.40), (0.24, 0.40, 0.76, 0.60),
                           (0.76, 0.60, 0.76, 0.60)):
        corners += [seg(x0, y0, x1, y0, w), seg(x0, y0, x0, y1, w)]
    return union(*corners, ring(0.5, 0.5, 0.13, 0.05), circle(0.5, 0.5, 0.04))


def p_chart():
    """Performance: three bars and a line over them."""
    bars = [rrect(0.26 + 0.17 * i, 0.70 - h, 0.38 + 0.17 * i, 0.74, 0.02) for i, h in enumerate((0.18, 0.34, 0.24))]
    return union(*bars, seg(0.26, 0.40, 0.44, 0.30, 0.05), seg(0.44, 0.30, 0.74, 0.22, 0.05))


def p_gear():
    # a gear: a ring with eight teeth (Settings, 2026-12-05)
    teeth = [seg(0.5 + 0.17 * math.cos(k * math.pi / 4), 0.5 + 0.17 * math.sin(k * math.pi / 4),
                 0.5 + 0.27 * math.cos(k * math.pi / 4), 0.5 + 0.27 * math.sin(k * math.pi / 4), 0.07)
             for k in range(8)]
    return union(ring(0.5, 0.5, 0.17, 0.08), *teeth)


def p_calendar():
    """A calendar page: a header band with two rings over it and a grid of days (S60's Calendar, 2026-12-08)."""
    page = minus(rrect(0.24, 0.26, 0.76, 0.76, 0.05), rrect(0.29, 0.42, 0.71, 0.71, 0.02))
    days = [rrect(0.32 + 0.10 * c, 0.46 + 0.08 * r, 0.38 + 0.10 * c, 0.51 + 0.08 * r, 0.01)
            for r in range(3) for c in range(4)]
    rings = union(rrect(0.35, 0.20, 0.40, 0.32, 0.02), rrect(0.60, 0.20, 0.65, 0.32, 0.02))
    return union(page, rings, *days)


# name, tile top colour, tile bottom colour, pictogram (the order fixes the MIF ids)
ICONS = [
    ("files", 0xF6B73C, 0xE0861A, p_folder()),
    ("notepad", 0xF7D774, 0xE3A92B, p_page(3)),
    ("documents", 0x4F8DF0, 0x2457C5, p_docs()),
    ("calculator", 0x7C8A9E, 0x4B5879, p_calc()),
    ("clock", 0x46C1E8, 0x1E86C4, p_clock()),
    ("pdf", 0xF0604D, 0xC22F2F, p_page(2, band=True)),
    ("snake", 0x6BD36B, 0x2E9C45, p_snake()),
    ("sysinfo", 0x8E7CF0, 0x5B46C8, p_info()),
    ("applications", 0xE86F9B, 0xB93C6B, p_apps()),
    ("eshell", 0x3E4A5C, 0x1F2733, p_shell()),
    ("java", 0xE8913E, 0xB85A1C, p_java()),      # id 16404 (2026-12-02)
    ("gallery", 0x5FC7B4, 0x2A8F86, p_picture()),  # id 16406 (2026-12-03)
    ("settings", 0x9AA5B8, 0x5E6B80, p_gear()),    # id 16408 (2026-12-05)
    ("screenshot", 0xF08AA8, 0xC2486F, p_capture()),  # id 16410 (2026-12-06): Screen grabber
    ("perfmon", 0x6FD0A0, 0x2E9A6A, p_chart()),      # id 16412 (2026-12-06): Perfmon
    ("calendar", 0xF2726B, 0xC8413E, p_calendar()),  # id 16414 (2026-12-08): S60's Calendar
]


def draw(top, bottom, picto):
    tile = rrect(0.06, 0.06, 0.94, 0.94, 0.20)
    top, bottom = hexc(top), hexc(bottom)
    px = []
    n = SS * SS
    for y in range(SIZE):
        for x in range(SIZE):
            cov_t = cov_p = 0
            for sy in range(SS):
                for sx in range(SS):
                    u, v = (x + (sx + 0.5) / SS) / SIZE, (y + (sy + 0.5) / SS) / SIZE
                    if tile(u, v):
                        cov_t += 1
                        if picto(u, v):
                            cov_p += 1
            if not cov_t:
                px.append(0)
                continue
            t = y / (SIZE - 1)
            base = mix(top, bottom, t)
            if y < SIZE * 0.45:  # a soft gloss on the upper part
                base = mix(base, (255, 255, 255), 0.18 * (1 - y / (SIZE * 0.45)))
            c = mix(base, (255, 255, 255), cov_p / cov_t)
            a = round(255 * cov_t / n)
            px.append((a << 24) | (c[0] << 16) | (c[1] << 8) | c[2])
    return px


def nbmp(w, h, px):
    data = b"NBMP" + struct.pack("<HH", w, h) + struct.pack(f"<{len(px)}I", *px)
    return struct.pack("<8i", 0x34232343, 1, 32, len(data), 0, 11, 0, 4) + data


def write_mif(path, icons):
    blobs = [nbmp(SIZE, SIZE, px) for px in icons]
    count = 2 * len(blobs)
    index_at = 16
    pos = index_at + 8 * count
    offsets = []
    for b in blobs:
        offsets.append((pos, len(b)))
        pos += len(b)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4i", 0x34232342, 2, index_at, count))
        for o in offsets:
            fh.write(struct.pack("<II", *o) * 2)  # the icon and its mask: one entry
        fh.write(b"".join(blobs))


def png(path, w, h, px):
    import zlib
    raw = b"".join(b"\0" + b"".join(struct.pack(">I", ((p & 0xFFFFFF) << 8) | (p >> 24)) for p in px[y * w:(y + 1) * w])
                   for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as fh:
        fh.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                 + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main():
    out = sys.argv[1]
    drawn = [draw(t, b, p) for _, t, b, p in ICONS]
    write_mif(out, drawn)
    # one file an icon besides, fp_<name>.mif, its icon at 16384: an application's own icon for apparc (its
    # <app>_loc.rss), which the task switcher, the status pane and a menu that has not our menu data show (2026-12-03)
    if "--each" in sys.argv:
        d = sys.argv[sys.argv.index("--each") + 1]
        for (name, *_), px in zip(ICONS, drawn):
            write_mif(f"{d}/fp_{name}.mif", [px])
    if "--png" in sys.argv:
        d = sys.argv[sys.argv.index("--png") + 1]
        for (name, *_), px in zip(ICONS, drawn):
            png(f"{d}/{name}.png", SIZE, SIZE, px)
    print(f"fpmenuicons: {out}: {len(ICONS)} icons, " + " ".join(f"{n}={16384 + 2 * i}" for i, (n, *_) in enumerate(ICONS)))


if __name__ == "__main__":
    main()
