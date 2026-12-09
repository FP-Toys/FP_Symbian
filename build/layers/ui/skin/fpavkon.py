#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""fpavkon -- our drawings in Avkon's icon file (emitter/avkon2.mif, NeoSymbian's mif.py writes it): the notes' and
queries' pictures (qgn_note_info, qgn_note_query, ...), which NeoSymbian drew as plain coloured discs.

Some notes take their picture from the skin (fpskin.py draws the same ones there), but a query's animation and other
Avkon resources name avkon2.mif's ids directly: the disc stayed (2026-12-06, the phone: "Stop taking screen shots and
exit?"). This appends our pictures to the file and points the ids (picture and mask, one entry) at them.

    python3 fpavkon.py        (a build step after ui-icons, from the volume's root)
"""
import importlib.util
import os
import re
import struct
import sys

MIF = "emitter/avkon2.mif"
MBG = ".epoc32/include/avkon.mbg"


def nbmp_entry(w, h, px):
    data = b"NBMP" + struct.pack("<HH", w, h) + struct.pack(f"<{len(px)}I", *px)
    # TMifIconHeader: uid, version 1, data offset 32, data length, EIconFormatBMP 0, EColor16MU 11, not animated,
    # mask EGray256 4
    return struct.pack("<8i", 0x34232343, 1, 32, len(data), 0, 11, 0, 4) + data


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    spec = importlib.util.spec_from_file_location("fpskin", os.path.join(here, "fpskin.py"))
    fpskin = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fpskin)
    pictures = fpskin.note_pictures()
    # the folder and note pictures of Avkon's lists (2026-12-07, S60's File manager and CommonDialogs' folder lists:
    # a folder with something in it had no picture): the menu's Files and Notepad tiles (menu/fpmenuicons.py)
    spec = importlib.util.spec_from_file_location("fpmenuicons", os.path.join(here, "..", "menu", "fpmenuicons.py"))
    fpm = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fpm)
    tiles = {name: fpm.draw(top, bottom, picto) for name, top, bottom, picto in fpm.ICONS}
    for name, tile in (("qgn_prop_folder_small", "files"), ("qgn_prop_folder_sub_small", "files"),
                       ("qgn_prop_folder_medium", "files"), ("qgn_prop_folder_large", "files"),
                       ("qgn_prop_folder_sub_large", "files"), ("qgn_prop_nrtyp_note", "notepad"),
                       # the memories in CommonDialogs' memory list ("Copy to", "Move to": the phone had no picture for
                       # C:, 2026-12-07), as File manager's main view draws them (s60apps.py, fm_icon)
                       ("qgn_prop_phone_memc_large", "sysinfo"), ("qgn_prop_mmc_memc_large", "documents")):
        pictures[name] = (fpm.SIZE, fpm.SIZE, tiles[tile])
    # the check boxes of Avkon's lists and setting pages (2026-12-07: Settings' Writing language, ticked; the
    # release's are SVG, which this build does not show): a box, and in it a tick for "on"
    m = fpskin._menu_shapes()
    box = m.rrect(.14, .14, .86, .86, .12)
    inner = m.rrect(.22, .22, .78, .78, .06)
    tick = m.union(m.seg(.31, .52, .45, .67, .09), m.seg(.45, .67, .71, .35, .09))
    off = [(m.minus(box, inner), 0x7C8A9E, 0x5E6B80), (inner, 0xFFFFFF, 0xF2F5F9)]
    on = off + [(tick, 0xB0405F, 0x8E2A47)]
    for name, layers in (("qgn_prop_checkbox_off", off), ("qgn_indi_checkbox_off", off),
                         ("qgn_prop_checkbox_on", on), ("qgn_indi_checkbox_on", on)):
        pictures[name] = fpskin.shape_picture(48, layers)
    ids = {}
    for m in re.finditer(r"EMbmAvkon(\w+?)\s*=\s*(\d+)", open(MBG, encoding="latin-1").read()):
        ids[m.group(1).lower()] = int(m.group(2))
    blob = bytearray(open(MIF, "rb").read())
    uid, version, index_at, count = struct.unpack_from("<4i", blob)
    if uid != 0x34232342:
        sys.exit(f"fpavkon: {MIF} is not a MIF file")
    done = []
    for name, (w, h, px) in pictures.items():
        if name not in ids:
            continue
        at = len(blob)
        entry = nbmp_entry(w, h, px)
        blob += entry
        n = ids[name] - 16384
        if not 0 <= n < count - 1:
            continue
        for i in (n, n + 1):  # the picture and its mask: one entry (the alpha is the mask)
            struct.pack_into("<II", blob, index_at + 8 * i, at, len(entry))
        done.append(name)
    open(MIF, "wb").write(bytes(blob))
    print("fpavkon: " + " ".join(done))


if __name__ == "__main__":
    main()
