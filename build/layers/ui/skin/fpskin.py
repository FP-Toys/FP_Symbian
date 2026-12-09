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

    python3 fpskin.py          (a build step, from the volume's root: in place of skin_gen.py's own)
    python3 fpskin.py --dark   the dark skin (emitter/skin_dark, package 0xE0FB008F): Settings > Display > Dark mode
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


# colours of the descriptor's colour tables, (table, entry): 0xRRGGBB. The passive tab's text was near white, for the
# dark passive tab graphics of Nokia's skin, which this skin does not have: white on our light navi pane, nearly
# invisible (2026-12-04, fpavtest's tabs)
COLOR_EDITS = {
    ("QsnTextColors", 4): 0x8796AE,
}


def edit_colors(text):
    for (table, entry), rgb in COLOR_EDITS.items():
        start = text.find(f"COLORTABLE IID={table}")
        end = text.find("END", start)
        if start < 0 or end < 0:
            sys.exit(f"fpskin: the descriptor has no COLORTABLE IID={table}")
        part = text[start:end]
        new, n = re.subn(rf"(// text #{entry}\t[^\r\n]*\r?\n\s*RGB=)0x[0-9a-fA-F]{{6}}", rf"\g<1>0x{rgb:06x}", part)
        if n != 1:
            sys.exit(f"fpskin: no single entry {entry} in COLORTABLE IID={table}")
        text = text[:start] + new + text[end:]
    return text


# the dark skin: its own package id and name (the skin server finds it in private\10207114\import\<id>), and the
# colour tables' dark colours made light (texts, icons, lines: the release's light-look colours are for a light
# background); white and light ones stay as they are
DARK_UID = 0xE0FB008F  # apps/fpgsplugin/fpgsplugin.hrh, KFpDarkSkinUid
DARK_TABLES = ("QsnTextColors", "QsnIconColors", "QsnLineColors")


def lighten(c):
    import colorsys
    r, g, b = (v / 255 for v in rgb(c))
    hh, ll, ss = colorsys.rgb_to_hls(r, g, b)
    if ll >= 0.55:
        return c
    r, g, b = colorsys.hls_to_rgb(hh, 0.93 - ll * 0.45, ss * 0.8)
    return (round(r * 255) << 16) | (round(g * 255) << 8) | round(b * 255)


def edit_dark(text):
    for old, new in ((f"UID 0x101f84b9", f"UID 0x{DARK_UID:08x}"), ('NAME 1 "Series 60 Theme"', 'NAME 1 "FP Dark"')):
        if text.count(old) != 1:
            sys.exit(f"fpskin: the descriptor has no single '{old}'")
        text = text.replace(old, new)
    for table in DARK_TABLES:
        start = text.find(f"COLORTABLE IID={table}")
        end = text.find("\nEND", start)
        if start < 0 or end < 0:
            sys.exit(f"fpskin: the descriptor has no COLORTABLE IID={table}")
        part = re.sub(r"RGB=0x([0-9a-fA-F]{6})", lambda m: f"RGB=0x{lighten(int(m.group(1), 16)):06x}",
                      text[start:end])
        text = text[:start] + part + text[end:]
    return text


def drop_mirrored_section(text):
    """The descriptor's mirrored-layout section (RESTRICTION LAY_AH, for Arabic and Hebrew) emptied (2026-12-07): it
    gives hundreds of items of its own (the folders' qgn_prop_folder_small and _sub_small among them), all SVG files
    that are not in this build. With Hebrew as the device language the skin server took those, and the icons were
    empty: File manager's folders with something in them had no picture (the phone and the emulator). Without them
    Hebrew falls back to the same pictures as English. The section ends where the language-specific one begins"""
    start = text.find("RESTRICTION LAY_AH")
    end = text.find("// Language specific stuff", start)
    if start < 0 or end < 0:
        sys.exit("fpskin: the descriptor has no mirrored-layout section as expected")
    end = text.rfind("\r\n//", start, end) if text.rfind("\r\n//", start, end) > start else end
    return text[:start] + "RESTRICTION LAY_AH\r\n\r\n" + text[end:]


def edit_descriptor(text, dark=False):
    text = edit_colors(text)
    text = drop_mirrored_section(text)
    if dark:
        text = edit_dark(text)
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


# the two looks: the light default skin, and the dark one (--dark, Settings > Display > Dark mode, 2026-12-06)
LIGHT = dict(
    bg=(0xF6F8FB, 0xD5DFEB), bg_band=0xFFFFFF,
    list=(0xFFFFFF, 0xF3DCE5, 0xC0839B), grid=(0xFFFFFF, 0xF1D6E1, 0xB9758F),
    popup=(0xFDFEFF, 0xE8EEF5, 0x8396B0), input=(0xFFFFFF, 0xFFFFFF, 0xA3B1C4),
    navi=(0xF4F7FB, 0xDCE5F0), status=(0xFFFFFF, 0xE6ECF3), control=(0xE9EEF5, 0xD3DCE8),
    status_flat=(0xFFFFFF, 0xE3EAF2, 0xB7C4D4), set_opt=(0x8C9BB2, 0x6E7F98, 0x5E6B80),
    trough=(0xF7F9FC, 0xDCE4EE, 0x8396B0),
    calc_paper=(0xE6EBF2, 0xD3DCE7, 0x8396B0), calc_display=(0xFFFFFF, 0xE8EEF5, 0x8396B0),
)
DARK = dict(
    bg=(0x222A39, 0x131820), bg_band=None,
    list=(0x6E3550, 0x4A2236, 0xB9758F), grid=(0x70374F, 0x4A2236, 0xC0839B),
    popup=(0x2E3748, 0x232B3A, 0x62728A), input=(0x1A202B, 0x1A202B, 0x56647A),
    navi=(0x2A3344, 0x1E2532), status=(0x2C3546, 0x1F2633), control=(0x283041, 0x161B25),
    status_flat=(0x2C3546, 0x1F2633, 0x3C475A), set_opt=(0x4A5870, 0x3A4659, 0x5E6B80),
    trough=(0x2A3242, 0x1E2532, 0x62728A),
    calc_paper=(0x2C3546, 0x232B3A, 0x62728A), calc_display=(0x1A202B, 0x141922, 0x62728A),
)


def background(p):
    """The screen: a soft vertical gradient (the light look: with a lighter band near the top)."""
    w, h = 30, 80
    px = []
    for y in range(h):
        t = y / (h - 1)
        c = mix(p["bg"][0], p["bg"][1], t)
        if p["bg_band"] is not None and t < 0.18:
            c = mix(p["bg_band"], c, t / 0.18)
        for _ in range(w):
            px.append(argb(c))
    return w, h, px


# notes' and queries' pictures (QgnNoteInfo, QgnNoteQuery, ...): without them Avkon took NeoSymbian's placeholders from
# avkon2.mif, plain coloured discs (2026-12-06, the phone). Drawn with the menu icons' shapes (menu/fpmenuicons.py)
def _menu_shapes():
    here = os.path.dirname(os.path.abspath(__file__))
    spec = importlib.util.spec_from_file_location("fpmenuicons", os.path.join(here, "..", "menu", "fpmenuicons.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def shape_picture(size, layers, ss=3):
    """layers: [(inside(x, y) in 0..1, top colour, bottom colour)], later ones over earlier ones; ARGB pixels."""
    px = []
    for y in range(size):
        for x in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    u, v = (x + (sx + .5) / ss) / size, (y + (sy + .5) / ss) / size
                    hit = None
                    for f, top, bottom in layers:
                        if f(u, v):
                            hit = mix(top, bottom, v)
                    if hit is not None:
                        acc[0] += 1
                        acc[1] += (hit >> 16) & 255
                        acc[2] += (hit >> 8) & 255
                        acc[3] += hit & 255
            n = acc[0]
            a = n * 255 // (ss * ss)
            px.append(argb(((acc[1] // n) << 16) | ((acc[2] // n) << 8) | (acc[3] // n), a) if n else 0)
    return size, size, px


def note_pictures():
    m = _menu_shapes()
    circle, seg, union, minus, rrect = m.circle, m.seg, m.union, m.minus, m.rrect
    disc = circle(.5, .5, .44)
    W = 0xFFFFFF

    def badge(top, bottom, glyph):
        return shape_picture(48, [(disc, top, bottom), (glyph, W, 0xE8EEF5)])
    i_glyph = union(circle(.5, .3, .06), rrect(.45, .42, .55, .74, .03))
    q_glyph = union(m.ring(.5, .38, .14, .07) if hasattr(m, "ring") else circle(.5, .38, .14),
                    seg(.5, .52, .5, .6, .07), circle(.5, .73, .05))
    q_glyph = minus(q_glyph, rrect(.30, .40, .49, .56, .0))  # open the ring on its lower left: a question mark
    x_glyph = union(seg(.34, .34, .66, .66, .09), seg(.66, .34, .34, .66, .09))
    ok_glyph = union(seg(.30, .52, .44, .66, .09), seg(.44, .66, .72, .36, .09))
    ex_glyph = union(rrect(.45, .24, .55, .60, .03), circle(.5, .73, .06))
    tri = lambda x, y: y > .12 and y < .88 and abs(x - .5) < (y - .12) * .58 + .02
    out = {
        "qgn_note_info": badge(0x5B9BEA, 0x2F67C2, i_glyph),
        "qgn_note_query": badge(0x8E7CF0, 0x5B46C8, q_glyph),
        "qgn_note_error": badge(0xF0604D, 0xC22F2F, x_glyph),
        "qgn_note_ok": badge(0x6BD36B, 0x2E9C45, ok_glyph),
        "qgn_note_warning": shape_picture(48, [(tri, 0xF7C948, 0xE08E1A),
                                                (union(rrect(.46, .38, .54, .66, .02), circle(.5, .76, .05)),
                                                 0x3A2A08, 0x3A2A08)]),
        "qgn_note_erased": badge(0x9AA5B8, 0x5E6B80, union(rrect(.34, .38, .66, .74, .04),
                                                             rrect(.28, .30, .72, .35, .02),
                                                             rrect(.44, .24, .56, .31, .02))),
        "qgn_note_keyguard": badge(0x9AA5B8, 0x5E6B80, union(rrect(.32, .46, .68, .74, .05),
                                                               minus(circle(.5, .44, .14), circle(.5, .44, .08)))),
        "qgn_note_progress": badge(0x5B9BEA, 0x2F67C2, union(seg(.36, .30, .64, .30, .06), seg(.36, .70, .64, .70, .06),
                                                               seg(.38, .32, .62, .68, .06), seg(.62, .32, .38, .68, .06))),
    }
    return out


def art(p):
    a = {"qgn_graf_bg_gene": background(p)}
    # list and grid highlight: rounded, a maroon-pink border (the highlight texts are 0x9c3958)
    a.update(Frame(*p["list"], radius=5, edge=7).pieces("qsn_fr_list"))
    a.update(Frame(*p["grid"], radius=6, edge=8).pieces("qsn_fr_grid"))
    # popups (the Options menu, notes, queries) and their submenus: a framed panel
    a.update(Frame(*p["popup"], radius=7, edge=9).pieces("qsn_fr_popup"))
    a.update(Frame(*p["popup"], radius=7, edge=9).pieces("qsn_fr_popup_sub", "qsn_fr_popup_center_submenu"))
    # text input fields
    a.update(Frame(*p["input"], radius=3, edge=5).pieces("qsn_fr_input"))
    # the navi pane's band (under the title) and its soft mask
    a["qgn_graf_navi_wipe_blue"] = gradient(8, 24, *p["navi"])
    a["qgn_graf_navi_wipe_blue_mask_soft"] = gradient(8, 24, 0xFFFFFF, 0xFFFFFF)
    # the status area and the control pane (softkeys): the descriptor gives them no graphics (REFIID=None);
    # DESCRIPTOR_EDITS below gives them these
    # (no edge line: the skin server stretches these unevenly, and the 1-pixel line came out as a 14-pixel band
    # over the softkeys, 2026-12-02)
    a["qgn_graf_bg_fp_status"] = gradient(8, 24, *p["status"])
    a["qgn_graf_bg_fp_control"] = gradient(8, 24, *p["control"])
    # the flat status frame (title and status areas)
    a.update(Frame(*p["status_flat"], radius=1, edge=4).pieces("qsn_fr_status_flat"))
    # a setting's value box (Settings: Date and time, 2026-12-06): its text is white (QsnTextColors 12), so a dark box,
    # grey-blue, and the highlight's maroon on the focused row; without these the boxes were black
    a.update(Frame(*p["set_opt"], radius=3, edge=5).pieces("qsn_fr_set_opt"))
    a.update(Frame(0xC0607F, 0x9C3958, 0x86304B, radius=3, edge=5).pieces("qsn_fr_set_opt_foc"))
    # the progress bar (DESCRIPTOR_ADDS): a trough with a rounded border, filled in the highlight's maroon-pink
    top, bottom, border = p["trough"]
    a.update(bar_frame(border=border, top=top, bottom=bottom))
    a["qgn_graf_bar_progress"] = gradient(4, 12, 0xE7A3BD, 0xB24D72)
    # Calculator (S60's, 2026-12-06): its paper roll beside the operator buttons, and its display under them, framed
    # as the S60 3rd edition calculator had them
    a.update(Frame(*p["calc_paper"], radius=4, edge=6).pieces("qsn_fr_calc_paper"))
    top, bottom, border = p["calc_display"]
    a.update(bar_frame(h=24, w=8, border=border, top=top, bottom=bottom, alpha=255, prefix="qsn_fr_calc_display"))
    # a focused button (CAknButton: Calculator's operator buttons with the keys): a maroon-pink frame around it, its
    # inside open (the button's own picture is drawn inside)
    hl = Frame(0xC0607F, 0x9C3958, 0x9C3958, radius=4, edge=6).pieces("qsn_fr_button_highlight")
    hl["qsn_fr_button_highlight_center"] = (1, 1, [0])
    a.update(hl)
    a.update(note_pictures())
    return a


# CEikProgressInfo draws the fill first and the frame over it (EIKPROGI.CPP), so the frame's inside lets the fill
# through: a light tint over it (2026-12-04, the emulator: an opaque inside hid the fill)
TROUGH_ALPHA = 60


def bar_frame(h=12, w=6, border=0x8396B0, top=0xF7F9FC, bottom=0xDCE4EE, alpha=None, prefix="qgn_graf_bar_frame"):
    """The progress bar's trough: its left end, middle and right end (each stretched to the bar's height); or another
    three-piece bar (prefix, alpha: Calculator's display)."""
    alpha = TROUGH_ALPHA if alpha is None else alpha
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
                px.append(argb(border) if edge else argb(mix(top, bottom, y / (h - 1)), alpha))
        return w, h, px
    centre = [argb(border) if y in (0, h - 1) else argb(mix(top, bottom, y / (h - 1)), alpha)
              for y in range(h) for _ in range(4)]
    return {prefix + "_side_l": end(True), prefix + "_side_r": end(False), prefix + "_center": (4, h, centre)}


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
    dark = "--dark" in sys.argv[1:]
    stage = STAGE + ("-dark" if dark else "")
    drawings = art(DARK if dark else LIGHT)
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    for name in drawings:
        with open(os.path.join(stage, name + ".svg"), "w") as fh:
            fh.write("<svg/>\n")  # only its name counts: the compiler keeps the item, the MIF holds our drawing
    spec = importlib.util.spec_from_file_location("skin_gen", os.path.join(NEO, "skin_gen.py"))
    sg = importlib.util.module_from_spec(spec)
    sys.path.insert(0, NEO)
    spec.loader.exec_module(sg)
    sg.ART = stage
    if dark:  # its own work and output directories: the light skin's stay as they are
        sg.WORK += "-dark"
        sg.OUT += "_dark"
    with open(sg.SRC, "rb") as fh:
        text = fh.read().decode("utf-16")
    edited = os.path.join(stage, "..", ".fpskin-descriptor" + ("-dark" if dark else "") + ".txt")
    with open(edited, "wb") as fh:
        fh.write(b"\xff\xfe" + edit_descriptor(text, dark).encode("utf-16-le"))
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
    print(f"fpskin{' (dark)' if dark else ''}: {len(order)} files in the skin's MIF list, {len(drawings) - len(missing)} drawn by us"
          + (f"; not in the list: {' '.join(missing)}" if missing else ""))


if __name__ == "__main__":
    main()
