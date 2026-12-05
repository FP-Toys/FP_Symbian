#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""fpskin -- the default skin (series60skin) with FP_Symbian's own artwork for the items the S60 look rests on.

NeoSymbian's skin_gen.py (build/third_party/neosymbian, Apache-2.0) compiles the release's skin descriptor with Nokia's
own compiler, and every item whose artwork file is missing is dropped: the platform icon delivery was never opened, so
until now the skin had colours and nothing else (flat panes, Avkon's magenta "missing" fills, popups without frames).
This runs skin_gen with a staging directory of our own: an empty <name>.svg for every item drawn here, so the compiler
keeps those items and numbers their files in its MIF list. Then the skin's MIF is written again with our drawings,
in the icon server's NBMP format (NeoSymbian's CAknBmpFormatHandler in AknIcon: ARGB pixels, scaled to the size asked
for), at the ids the compiler gave: the n-th file of the list is MIF id 16384 + 2n, and its mask 16384 + 2n + 1 (the
same entry: the alpha is the mask).

The look follows the release's own colour table (light: grey-blue texts 0x4b5879, maroon highlight texts 0x9c3958),
and the proportions of the S60 3rd edition FP2 phone we compare with (docs/s60-ui/screens.md): a soft gradient
background, a rounded full-width highlight, popups in a framed panel over the screen. 2026-12-02, ui-roadmap.md step 1.3

    python3 fpskin.py      (a build step, from the volume's root: in place of skin_gen.py's own)
"""

import importlib.util
import os
import re
import shutil
import struct
import sys

NEO = "/fpsym/third_party/neosymbian/tools"
STAGE = os.path.join(os.getcwd(), ".fpskin-art")
MIF_FIRST = 16384


# --- colours (0xRRGGBB)
def rgb(c):
    return (c >> 16) & 255, (c >> 8) & 255, c & 255


def mix(a, b, t):
    ra, ga, ba = rgb(a)
    rb, gb, bb = rgb(b)
    t = min(max(t, 0.0), 1.0)
    return (round(ra + (rb - ra) * t) << 16) | (round(ga + (gb - ga) * t) << 8) | round(ba + (bb - ba) * t)


def argb(c, alpha=255):
    return (alpha << 24) | (c & 0xFFFFFF)


# --- a frame's nine pieces: corners with a rounded outer edge and a 1-pixel border, sides, and the centre
class Frame:
    def __init__(self, top, bottom, border, radius=6, edge=8, glow=None):
        self.top, self.bottom, self.border, self.radius, self.edge, self.glow = top, bottom, border, radius, edge, glow

    def fill(self, y):  # the inside's colour at height y (0..1 of the whole frame, the corners being its ends)
        return mix(self.top, self.bottom, y)

    def corner(self, which):
        n, r = self.edge, self.radius
        px = []
        for y in range(n):
            for x in range(n):
                # distance from the frame's outer corner, in a corner whose outer corner is (0, 0)
                cx = x if "l" in which else n - 1 - x
                cy = y if "t" in which else n - 1 - y
                # the rounded outer edge: distance from the arc's centre (r, r)
                dx, dy = max(r - cx - 0.5, 0), max(r - cy - 0.5, 0)
                d = (dx * dx + dy * dy) ** 0.5
                if d > r:
                    px.append(0)
                    continue
                cover = min(1.0, r + 0.5 - d) if d > r - 1 else 1.0
                on_border = d > r - 1.5 or (cx < 1 and cy >= r) or (cy < 1 and cx >= r)
                ty = (y / (n * 4)) if "t" in which else 1 - (n - 1 - y) / (n * 4)
                c = self.border if on_border else self.fill(ty)
                px.append(argb(c, round(255 * cover)))
        return n, n, px

    def side(self, which):
        n = self.edge
        px = []
        for y in range(n):
            for x in range(n):
                if which == "t":
                    c = self.border if y == 0 else self.fill(y / (n * 4))
                elif which == "b":
                    c = self.border if y == n - 1 else self.fill(1 - (n - 1 - y) / (n * 4))
                elif which == "l":
                    c = self.border if x == 0 else self.fill(y / n)
                else:
                    c = self.border if x == n - 1 else self.fill(y / n)
                px.append(argb(c))
        return n, n, px

    def center(self):
        w, h = 4, 32
        return w, h, [argb(self.fill(0.1 + 0.8 * y / (h - 1))) for y in range(h) for _ in range(w)]

    def pieces(self, prefix, center_name=None):
        out = {}
        for c in ("tl", "tr", "bl", "br"):
            out[f"{prefix}_corner_{c}"] = self.corner(c)
        for s in ("t", "b", "l", "r"):
            out[f"{prefix}_side_{s}"] = self.side(s)
        out[center_name or f"{prefix}_center"] = self.center()
        return out


def gradient(w, h, top, bottom, alpha=255):
    return w, h, [argb(mix(top, bottom, y / (h - 1)), alpha) for y in range(h) for _ in range(w)]


# the descriptor's areas that get graphics of ours: "SCALABLEITEM IID=<item> REFIID=<None or another>" becomes one that applies
# the named artwork, as QsnBgScreen does with qgn_graf_bg_gene
DESCRIPTOR_EDITS = {
    "QsnBgAreaStatus": "qgn_graf_bg_fp_status",
    "QsnBgAreaControl": "qgn_graf_bg_fp_control",
    # a popup's control pane (the Options menu's softkeys): only a REFIID to QsnBgAreaControl in the descriptor, and
    # drawn black that way (2026-12-02): its own item
    "QsnBgAreaControlPopup": "qgn_graf_bg_fp_control",
}


# items the descriptor does not have at all, added after an item of the same kind: the progress bar's frame and fill
# (CEikProgressInfo, EIKPROGI.CPP): without them it took Avkon's own icons, which are empty, and a global progress note
# had its text and no bar (2026-12-04)
DESCRIPTOR_ADDS = {
    "BITMAP IID=QgnGrafFpsBarProgress c16 qgn_graf_fps_bar_progress.svg SOFTMASK STRETCH": [
        "BITMAP IID=QgnGrafBarFrameSideL c16 qgn_graf_bar_frame_side_l.svg SOFTMASK STRETCH",
        "BITMAP IID=QgnGrafBarFrameCenter c16 qgn_graf_bar_frame_center.svg SOFTMASK STRETCH",
        "BITMAP IID=QgnGrafBarFrameSideR c16 qgn_graf_bar_frame_side_r.svg SOFTMASK STRETCH",
        "BITMAP IID=QgnGrafBarProgress c16 qgn_graf_bar_progress.svg SOFTMASK STRETCH",
    ],
}


def edit_descriptor(text):
    for after, lines in DESCRIPTOR_ADDS.items():
        if text.count(after) != 1:
            sys.exit(f"fpskin: the descriptor has no single '{after}'")
        text = text.replace(after, after + "".join("\r\n" + line for line in lines))
    for item, bmp in DESCRIPTOR_EDITS.items():
        m = re.findall(rf"SCALABLEITEM IID={item} REFIID=\S+", text)
        if len(m) != 1:
            sys.exit(f"fpskin: the descriptor has no single 'SCALABLEITEM IID={item} REFIID=...'")
        old = m[0]
        text = text.replace(old, f"SCALABLEITEM IID={item} INPUT=none OUTPUT=0/RGB\r\n"
                                 "  EFFECT UID=0x101F8748 INPUTA=none INPUTB=none OUTPUT=0/RGB\r\n"
                                 f"    BMP f c16 {bmp}.svg\r\n    INT ms 1\r\n  END\r\nEND")
    return text


def background():
    """The screen: a soft vertical gradient with a lighter band near the top."""
    w, h = 30, 80
    px = []
    for y in range(h):
        t = y / (h - 1)
        c = mix(0xF6F8FB, 0xD5DFEB, t)
        if t < 0.18:
            c = mix(0xFFFFFF, c, t / 0.18)
        for _ in range(w):
            px.append(argb(c))
    return w, h, px


def art():
    a = {"qgn_graf_bg_gene": background()}
    # list and grid highlight: light, rounded, a maroon-pink border (the highlight texts are 0x9c3958)
    a.update(Frame(0xFFFFFF, 0xF3DCE5, 0xC0839B, radius=5, edge=7).pieces("qsn_fr_list"))
    a.update(Frame(0xFFFFFF, 0xF1D6E1, 0xB9758F, radius=6, edge=8).pieces("qsn_fr_grid"))
    # popups (the Options menu, notes, queries) and their submenus: a framed panel
    a.update(Frame(0xFDFEFF, 0xE8EEF5, 0x8396B0, radius=7, edge=9).pieces("qsn_fr_popup"))
    a.update(Frame(0xFDFEFF, 0xE8EEF5, 0x8396B0, radius=7, edge=9).pieces("qsn_fr_popup_sub",
                                                                          "qsn_fr_popup_center_submenu"))
    # text input fields
    a.update(Frame(0xFFFFFF, 0xFFFFFF, 0xA3B1C4, radius=3, edge=5).pieces("qsn_fr_input"))
    # the navi pane's band (under the title) and its soft mask
    a["qgn_graf_navi_wipe_blue"] = gradient(8, 24, 0xF4F7FB, 0xDCE5F0)
    a["qgn_graf_navi_wipe_blue_mask_soft"] = gradient(8, 24, 0xFFFFFF, 0xFFFFFF)
    # the status area and the control pane (softkeys): the descriptor gives them no graphics (REFIID=None);
    # DESCRIPTOR_EDITS below gives them these
    # (no edge line: the skin server stretches these unevenly, and the 1-pixel line came out as a 14-pixel band
    # over the softkeys, 2026-12-02)
    a["qgn_graf_bg_fp_status"] = gradient(8, 24, 0xFFFFFF, 0xE6ECF3)
    a["qgn_graf_bg_fp_control"] = gradient(8, 24, 0xE9EEF5, 0xD3DCE8)
    # the flat status frame (title and status areas)
    a.update(Frame(0xFFFFFF, 0xE3EAF2, 0xB7C4D4, radius=1, edge=4).pieces("qsn_fr_status_flat"))
    # the progress bar (DESCRIPTOR_ADDS): a light trough with a rounded border, filled in the highlight's maroon-pink
    a.update(bar_frame())
    a["qgn_graf_bar_progress"] = gradient(4, 12, 0xE7A3BD, 0xB24D72)
    return a


# CEikProgressInfo draws the fill first and the frame over it (EIKPROGI.CPP), so the frame's inside lets the fill
# through: a light tint over it (2026-12-04, the emulator: an opaque inside hid the fill)
TROUGH_ALPHA = 60


def bar_frame(h=12, w=6, border=0x8396B0, top=0xF7F9FC, bottom=0xDCE4EE):
    """The progress bar's trough: its left end, middle and right end (each stretched to the bar's height)."""
    def end(left):
        px = []
        for y in range(h):
            for x in range(w):
                cx = x if left else w - 1 - x                      # distance from the outer end
                dy = min(y, h - 1 - y)                             # distance from the top or bottom edge
                r = 4                                              # the rounded ends
                inside = cx >= r or dy >= r or (r - cx - 0.5) ** 2 + (r - dy - 0.5) ** 2 <= r * r
                if not inside:
                    px.append(0)
                    continue
                edge = cx == 0 or dy == 0 or (cx < r and dy < r and (r - cx - 0.5) ** 2 + (r - dy - 0.5) ** 2 > (r - 1.2) ** 2)
                px.append(argb(border) if edge else argb(mix(top, bottom, y / (h - 1)), TROUGH_ALPHA))
        return w, h, px
    centre = [argb(border) if y in (0, h - 1) else argb(mix(top, bottom, y / (h - 1)), TROUGH_ALPHA)
              for y in range(h) for _ in range(4)]
    return {"qgn_graf_bar_frame_side_l": end(True), "qgn_graf_bar_frame_side_r": end(False),
            "qgn_graf_bar_frame_center": (4, h, centre)}


def nbmp(w, h, px):
    data = b"NBMP" + struct.pack("<HH", w, h) + struct.pack(f"<{len(px)}I", *px)
    # TMifIconHeader: uid, version 1, data offset 32, data length, type EIconFormatBMP 0, depth EColor16MU 11,
    # animated 0, mask depth EGray256 4
    return struct.pack("<8i", 0x34232343, 1, 32, len(data), 0, 11, 0, 4) + data


def write_mif(path, order, drawings, count):
    blobs = [nbmp(1, 1, [0])]  # 0: the transparent placeholder (every file we did not draw)
    where = [0] * count
    for i, name in enumerate(order):
        if name in drawings:
            where[2 * i] = where[2 * i + 1] = len(blobs)
            blobs.append(nbmp(*drawings[name]))
    index_at = 16
    pos = index_at + 8 * count
    offsets = []
    for b in blobs:
        offsets.append((pos, len(b)))
        pos += len(b)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4i", 0x34232342, 2, index_at, count))
        fh.write(b"".join(struct.pack("<II", *offsets[w]) for w in where))
        fh.write(b"".join(blobs))


def main():
    drawings = art()
    shutil.rmtree(STAGE, ignore_errors=True)
    os.makedirs(STAGE)
    for name in drawings:
        with open(os.path.join(STAGE, name + ".svg"), "w") as fh:
            fh.write("<svg/>\n")  # only its name counts: the compiler keeps the item, the MIF holds our drawing
    spec = importlib.util.spec_from_file_location("skin_gen", os.path.join(NEO, "skin_gen.py"))
    sg = importlib.util.module_from_spec(spec)
    sys.path.insert(0, NEO)
    spec.loader.exec_module(sg)
    sg.ART = STAGE
    with open(sg.SRC, "rb") as fh:
        text = fh.read().decode("utf-16")
    edited = os.path.join(STAGE, "..", ".fpskin-descriptor.txt")
    with open(edited, "wb") as fh:
        fh.write(b"\xff\xfe" + edit_descriptor(text).encode("utf-16-le"))
    sg.SRC = edited
    sg.main()
    order = []
    with open(os.path.join(sg.WORK, "list", "series60skin_MIFList.txt"), encoding="latin-1") as fh:
        for line in fh:
            p = line.split()
            if len(p) == 2 and p[0].startswith("-c"):
                order.append(os.path.splitext(os.path.basename(p[1]))[0].lower())
    missing = sorted(set(drawings) - set(order))
    count = max(sg.SKIN_MIF_IDS, 2 * len(order))
    write_mif(os.path.join(sg.OUT, "series60skin.mif"), order, drawings, count)
    print(f"fpskin: {len(order)} files in the skin's MIF list, {len(drawings) - len(missing)} drawn by us"
          + (f"; not in the list: {' '.join(missing)}" if missing else ""))


if __name__ == "__main__":
    main()
