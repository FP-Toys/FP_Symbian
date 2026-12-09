#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""s60apps -- the icon files and icon-id headers of the S60 applications this build takes from the release
(components_ui.py, 2026-12-06): Calculator (calcsoft, RCL_3 app.utils), Notepad (npdlib, N8 app.organizer),
File Browser, Screen grabber and Perfmon (N8 app.rndtools), and File manager (RCL_3 app.files, 2026-12-07).

Nokia made both with mifconv from artwork that is not in the open release. The headers (.mbg) only need the ids, by
mkmbg.py's rule (the n-th icon of a list is 16384 + 2n, its mask + 1); the icon files (.mif) follow the same rule, with
our own drawings: the application's icon in the menu (menu/fpmenuicons.py tiles), and for the pictures inside an
application (Calculator's display and paper frames, Notepad's page edges, File Browser's toolbar) a flat light panel
or nothing (transparent), so that what the application draws over them shows.

    python3 s60apps.py mbg <include dir>     (a build step, before the components: the headers)
    python3 s60apps.py mif <out dir>         (apply.sh: the .mif files, which apply.sh puts in the ROM)
Run from the volume's root (/build).
"""
import importlib.util
import os
import re
import shutil
import subprocess
import sys

CALC = "src/oss.FCL.sf.app.utils/extras/calcsoft/group/"
NOTEPAD = "src/n8.app.organizer/organizer/notepad/notepad1/group/"
FB = "src/n8.app.rndtools/rndtools/filebrowser/group/"
CDLG = "src/oss.FCL.sf.mw.classicui/commonuis/CommonDialogs/group/"
FM = "src/oss.FCL.sf.app.files/filemanager/group/"
CAL_UI = "src/n8.app.organizer/organizer/calendarui/"
MKMBG = "toolchain/shims_ui/mkmbg.py"
MMC_LIST = "src/oss.FCL.sf.mw.classicui/uifw/AvKon/group/Iconlist3.txt"


def mk_list(mk):
    """The icons of an S60 icon makefile (icons_*.mk): its mifconv lines "/c8,8 <file> \\", as an mkmbg icon list."""
    out = []
    for line in open(mk, encoding="latin-1"):
        m = re.match(r"\s*(/c\d+(?:,\d+)?)\s+(\S+)", line)
        if m:
            out.append(f"{m.group(1)} {m.group(2)}")
    if not out:
        sys.exit(f"s60apps: no icons in {mk}")
    return out


def bldinf_list(bldinf, target):
    """The icons of one mifconv extension of a bld.inf (OPTION TARGETFILE <target>)."""
    text = open(bldinf, encoding="latin-1").read().replace("\\\n", " ")
    for block in re.findall(r"START EXTENSION s60/mifconv(.*?)END", text, re.S):
        if re.search(rf"OPTION\s+TARGETFILE\s+{re.escape(target)}\b", block, re.I):
            m = re.search(r"OPTION\s+SOURCES\s+(.*)", block)
            return [f"/{o.lstrip('-')} {n}" for o, n in re.findall(r"(-c\d+(?:,\d+)?)\s+(\S+)", m.group(1))]
    sys.exit(f"s60apps: no mifconv extension for {target} in {bldinf}")


# header name -> its icon list
def iconlist(path):
    """an icon list in mifconv's own words ("-c8,1 name", "-1 name"), as mkmbg's ("/c8,1 name")"""
    out = []
    for line in open(path, encoding="latin-1"):
        m = re.match(r"\s*-(c?\d+(?:,\d+)?)\s+(\S+)", line)
        if m:
            out.append(f"/{m.group(1)} {m.group(2)}")
    return out


def lists():
    return {
        "calcsoft.mbg": bldinf_list(CALC + "bld.inf", "calcsoft.mif"),
        "npdlib.mbg": mk_list(NOTEPAD + "icons_notepad.mk"),
        "filebrowser_extraicons.mbg": mk_list(FB + "filebrowser_extraicons.mk"),
        "commondialogs.mbg": [l.strip() for l in open(CDLG + "iconlist.txt", encoding="latin-1") if l.strip()],
        # (its bld.inf's first list: the RD_MULTIPLE_DRIVE one, which this build defines)
        "filemanager.mbg": bldinf_list(FM + "bld.inf", "filemanager.mif"),
        "calendar.mbg": iconlist(CAL_UI + "application/group/iconlist.txt"),
        "multicaluidialog.mbg": iconlist(CAL_UI + "multicaluidialog/group/iconlist.txt"),
    }


def mbg(incdir):
    work = ".s60apps"
    os.makedirs(work, exist_ok=True)
    args = []
    for header, icons in lists().items():
        path = os.path.join(work, header + ".txt")
        with open(path, "w") as fh:
            fh.write("\n".join(icons) + "\n")
        args += [path, header]
    subprocess.run(["python3", MKMBG, incdir] + args, check=True)
    # their registrations include the resource headers by mixed-case names (<Calcsoft.rsg>, <Notepad.rsg>), which the
    # resources step writes in lower case, after tools/casefix.py has run: links by those names, ready for them
    for name in ("Calcsoft.rsg", "Notepad.rsg", "NpdLib.rsg", "FindItemmenu.rsg", "AknFep.rsg", "Calendar.rsg", "AlmAlert.rsg",
                 "CalenDefaultEditorsData.rsg"):
        link = os.path.join(incdir, name)
        if not os.path.lexists(link):
            os.symlink(name.lower(), link)
    # File manager's resources include N8 files from shims/inc that the resource compiler does not look for there:
    # Avkon's browser provider strings (aiwbrowserprovider.loc) and SendUI's resource header by its lower-case name
    shims = "toolchain/shims_ui/inc"
    for src, name in (("aiwbrowserprovider.loc", "aiwbrowserprovider.loc"), ("Sendnorm.rsg", "sendnorm.rsg")):
        dst = os.path.join(incdir, name)
        if not os.path.exists(dst):
            shutil.copy(os.path.join(shims, src), dst)


# Calculator's operator buttons (its function map: the arrows pick one, without a touch screen) and the operator
# signs it shows beside the numbers. Each a list of strokes in a 0..1 square: ("l", x0, y0, x1, y1) a line, ("d", x, y)
# a dot, ("t", x0, y0, x1, y1, x2, y2) a filled triangle
_GLYPHS = {
    "plus": [("l", .5, .28, .5, .72), ("l", .28, .5, .72, .5)],
    "minus": [("l", .28, .5, .72, .5)],
    "multiply": [("l", .32, .32, .68, .68), ("l", .68, .32, .32, .68)],
    "divide": [("l", .28, .5, .72, .5), ("d", .5, .32), ("d", .5, .68)],
    "equals": [("l", .28, .42, .72, .42), ("l", .28, .58, .72, .58)],
    "sign": [("l", .5, .24, .5, .52), ("l", .36, .38, .64, .38), ("l", .36, .7, .64, .7)],
    "squareroot": [("l", .24, .55, .34, .5), ("l", .34, .5, .44, .72), ("l", .44, .72, .56, .28),
                   ("l", .56, .28, .76, .28)],
    "percent": [("l", .66, .28, .34, .72), ("d", .36, .34), ("d", .64, .66)],
    "up": [("t", .5, .3, .3, .64, .7, .64)],
    "down": [("t", .5, .7, .3, .36, .7, .36)],
}
_SIGN_ALIAS = {"add": "plus", "subtract": "minus", "multiply": "multiply", "divide": "divide", "equals": "equals",
               "percent": "percent", "squareroot": "squareroot", "sign": "sign"}


def _seg_dist(x, y, x0, y0, x1, y1):
    dx, dy = x1 - x0, y1 - y0
    t = 0 if dx == dy == 0 else max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
    return ((x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2) ** 0.5


def _in_tri(x, y, ax, ay, bx, by, cx, cy):
    def s(px, py, qx, qy, rx, ry):
        return (px - rx) * (qy - ry) - (qx - rx) * (py - ry)
    d1, d2, d3 = s(x, y, ax, ay, bx, by), s(x, y, bx, by, cx, cy), s(x, y, cx, cy, ax, ay)
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))


def _glyph_hit(strokes, x, y, w=0.055):
    for s in strokes:
        if s[0] == "l" and _seg_dist(x, y, *s[1:]) <= w:
            return True
        if s[0] == "d" and (x - s[1]) ** 2 + (y - s[2]) ** 2 <= (w * 1.4) ** 2:
            return True
        if s[0] == "t" and _in_tri(x, y, *s[1:]):
            return True
    return False


def calc_picture(size, glyph, state):
    """A button (state: normal, pressed, inactive) with its sign, or the sign alone (state None), ARGB pixels."""
    colours = {"normal": (0xFFFFFF, 0xE3EAF2, 0x8396B0, 0x4B5879), "pressed": (0xC0607F, 0x9C3958, 0x86304B, 0xFFFFFF),
               "inactive": (0xF4F7FB, 0xE8EEF5, 0xB7C4D4, 0xB7C4D4), None: (0, 0, 0, 0x4B5879)}[state]
    top, bottom, border, ink = colours
    strokes = _GLYPHS[glyph]
    ss = 3
    px = []
    for y in range(size):
        for x in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    u, v = (x + (sx + .5) / ss) / size, (y + (sy + .5) / ss) / size
                    if _glyph_hit(strokes, u, v):
                        c, a = ink, 255
                    elif state is None:
                        c, a = 0, 0
                    else:
                        r = .16
                        cxm, cym = min(max(u, .04 + r), .96 - r), min(max(v, .04 + r), .96 - r)
                        d = ((u - cxm) ** 2 + (v - cym) ** 2) ** .5
                        if d > r or not (.04 <= u <= .96 and .04 <= v <= .96):
                            c, a = 0, 0
                        elif d > r - .035:
                            c, a = border, 255
                        else:
                            k = v
                            c = (round(((top >> 16) & 255) * (1 - k) + ((bottom >> 16) & 255) * k) << 16 |
                                 round(((top >> 8) & 255) * (1 - k) + ((bottom >> 8) & 255) * k) << 8 |
                                 round((top & 255) * (1 - k) + (bottom & 255) * k))
                            a = 255
                    acc[0] += a
                    acc[1] += ((c >> 16) & 255) * a
                    acc[2] += ((c >> 8) & 255) * a
                    acc[3] += (c & 255) * a
            a = acc[0] // (ss * ss)
            if acc[0]:
                r, g, b = (acc[1] // acc[0]), (acc[2] // acc[0]), (acc[3] // acc[0])
            else:
                r = g = b = 0
            px.append((a << 24) | (r << 16) | (g << 8) | b)
    return px


# Calculator's paper roll and display: frame pieces (a border on the piece's outer edges), as the S60 3rd edition
# calculator had them (the N95, 240x320: a grey paper beside the buttons, a framed display under them)
_EDGES = {
    "qsn_fr_calc_paper_corner_tl": "lt", "qsn_fr_calc_paper_corner_tr": "rt", "qsn_fr_calc_paper_corner_bl": "lb",
    "qsn_fr_calc_paper_corner_br": "rb", "qsn_fr_calc_paper_side_t": "t", "qsn_fr_calc_paper_side_b": "b",
    "qsn_fr_calc_paper_side_l": "l", "qsn_fr_calc_paper_side_r": "r", "qsn_fr_calc_paper_center": "",
    "qgn_graf_calc_paper": "lrtb",
    "qsn_fr_calc_display_side_l": "ltb", "qsn_fr_calc_display_center": "tb", "qsn_fr_calc_display_side_r": "rtb",
    "qgn_graf_calc_display": "lrtb",
}
PAPER, DISPLAY, EDGE = 0xDCE3EC, 0xF7F9FC, 0x8396B0


def calc_frame(size, stem):
    edges = _EDGES[stem]
    fill = PAPER if "paper" in stem else DISPLAY
    w = max(2, size // 8)
    px = []
    for y in range(size):
        for x in range(size):
            on = (("l" in edges and x < w) or ("r" in edges and x >= size - w) or
                  ("t" in edges and y < w) or ("b" in edges and y >= size - w))
            px.append(0xFF000000 | (EDGE if on else fill))
    return px


def calc_icon(size, stem):
    """Calculator's own pictures by name: qgn_indi_calc_button_<op>[_pressed|_inactive], qgn_indi_calc_<op>,
    and the paper and display frames."""
    if stem in _EDGES:
        return calc_frame(size, stem)
    if stem == "qgn_graf_calc_results_line":
        return [0xFF000000 | EDGE] * (size * size)
    m = re.match(r"qgn_indi_calc_button_([a-z]+?)(_pressed|_inactive)?$", stem)
    if m and m.group(1) in _GLYPHS:
        return calc_picture(size, m.group(1), (m.group(2) or "_normal")[1:])
    m = re.match(r"qgn_indi_calc_([a-z]+)$", stem)
    if m and m.group(1) in _SIGN_ALIAS:
        return calc_picture(size, _SIGN_ALIAS[m.group(1)], None)
    return None


def mif(outdir):
    spec = importlib.util.spec_from_file_location("fpmenuicons", "/fpsym/layers/ui/menu/fpmenuicons.py")
    fpm = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fpm)
    tiles = {name: fpm.draw(top, bottom, picto) for name, top, bottom, picto in fpm.ICONS}
    n = fpm.SIZE * fpm.SIZE
    clear = [0] * n
    paper = [0xFFFFFFFF] * n

    def fm_icon(stem):  # File manager's memories and folders: our tiles (the phone, a card, a folder)
        if "folder" in stem:
            return tiles["files"]
        if "phone" in stem:
            return tiles["sysinfo"]
        if "backup" in stem:
            return tiles["applications"]
        if "remote" in stem:
            return clear
        return tiles["documents"]  # memory card, mass storage, USB

    def file_icon(stem):  # the file type pictures of CommonDialogs and File manager's lists (2026-12-07)
        for key, tile in (("folder", "files"), ("image", "gallery"), ("video", "gallery"), ("game", "snake"),
                          ("gms", "snake"), ("midlet", "java"), ("am_sis", "applications"), ("file_apps", "applications"),
                          ("sound", "clock"), ("voicerec", "clock"), ("playlist", "clock"), ("compo", "clock"),
                          ("fmgr_ms", "documents"), ("fmgr_mmc", "documents")):
            if key in stem:
                return tiles[tile]
        if stem.startswith(("qgn_prop_fmgr_file_", "qgn_prop_file_")):
            return tiles["notepad"]  # any other file: a page
        return None

    def inside(name):  # a picture inside the application: frames and paper a light panel, the rest nothing
        stem = os.path.splitext(os.path.basename(name.replace("\\", "/")))[0].lower()
        if "notepad" in stem:
            return paper
        if stem.startswith(("qgn_prop_fmgr_file_", "qgn_prop_file_", "qgn_prop_am_")) or \
                stem in ("qgn_prop_fmgr_ms", "qgn_prop_fmgr_ms_small", "qgn_prop_fmgr_mmc_sub",
                         "qgn_prop_fmgr_mmc_no_sub", "qgn_prop_folder_empty"):
            return file_icon(stem) or clear
        if stem.startswith(("qgn_prop_", "qgn_indi_mmc", "qgn_indi_usb", "qgn_menu_fmgr")) and "fmgr" in stem or \
                stem.startswith(("qgn_prop_mmc", "qgn_prop_phone", "qgn_prop_memc", "qgn_prop_usb", "qgn_prop_folder")):
            return fm_icon(stem)
        return calc_icon(fpm.SIZE, stem) or clear

    os.makedirs(outdir, exist_ok=True)
    out = {}
    for header, icons in lists().items():
        name = header[:-4] + ".mif"
        fpm.write_mif(os.path.join(outdir, name), [inside(i.split()[-1]) for i in icons])
        out[name] = len(icons)
    # Avkon's memory card pictures (aknmemorycardui.mif): the release makes it with mifconv and this build did not
    # have it; File Browser's drive list waited on it for ever (2026-12-07). The memories as in File manager (fm_icon:
    # the phone, the card; CommonDialogs' "Copy to" had no picture for C:, the phone, 2026-12-07), the rest empty
    names = [os.path.splitext(l.split()[-1])[0].lower() for l in open(MMC_LIST, encoding="latin-1") if l.strip()]
    fpm.write_mif(os.path.join(outdir, "aknmemorycardui.mif"),
                  [fm_icon(nm) if nm.startswith("qgn_prop_") else tiles["documents"] if "mmc" in nm else clear
                   for nm in names])
    out["aknmemorycardui.mif"] = len(names)
    # the applications' own icons, in the menu and Active applications
    for name, tile in (("calcsoft_aif.mif", "calculator"), ("notepad_aif.mif", "notepad"),
                       ("screengrabber_aif.mif", "screenshot"),
                       ("perfmon_aif.mif", "perfmon"), ("filemanager_aif.mif", "files"),
                       ("calendar_aif.mif", "calendar")):
        fpm.write_mif(os.path.join(outdir, name), [tiles[tile]])
        out[name] = 1
    print("s60apps: " + ", ".join(f"{k} ({v})" for k, v in out.items()))


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("mbg", "mif"):
        sys.exit(__doc__)
    (mbg if sys.argv[1] == "mbg" else mif)(sys.argv[2])
