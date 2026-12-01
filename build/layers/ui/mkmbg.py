"""mkmbg -- FP_Symbian ui layer: the icon-id headers (.mbg) that the S60 build made with mifconv.

FP_Symbian (2026). EPL-1.0.

usage: python3 mkmbg.py <out include dir> <icon list> <header name> [<icon list> <header name> ...]

The S60 build ran mifconv on each icon list (bld.inf: START EXTENSION s60/mifconv, OPTION SOURCEFILE / HEADERFILE).
It wrote two things: the icon file (.mif/.mbm) and a header of ids, e.g. avkon.mbg:
    enum TMbmAvkon { EMbmAvkonQgn_indi_battery_strength = 16384, EMbmAvkonQgn_indi_battery_strength_mask = 16385, ...
The sources only need the header to compile. mifconv itself is not in the open release, and neither are most of the
icons (2026-11-25: 164 of Avkon's 692 exist, from the skin themes), so the ids are made here, by one rule:

    the n-th icon of the list (0-based) is KMifIdFirst + 2n (mifconvdefs.h: KMifIdFirst = 16384), its mask + 1.

A mask id is written when the entry asks for a mask depth ("/c8,8": colour 8, mask 8) or is an .svg. Whether an
id matches the one in Nokia's own avkon.mbg does not matter: every source of this build compiles against this
header, and the icon files this build makes will use the same rule.

An icon list line: "/<depth>[,<mask depth>] <file>"  (empty lines are skipped)
"""
import os
import sys

KMifIdFirst = 16384


def entries(path):
    for line in open(path, encoding="latin-1"):
        line = line.strip()
        if not line or line.startswith(("#", "//")):
            continue
        parts = line.split()
        opt, name = (parts[0], parts[-1]) if parts[0].startswith("/") and len(parts) > 1 else ("", parts[-1])
        stem, ext = os.path.splitext(os.path.basename(name.replace("\\", "/")))
        has_mask = "," in opt or ext.lower() == ".svg"
        yield stem, has_mask


def header(list_path, mbg):
    base = os.path.splitext(mbg)[0]
    prefix = "EMbm" + base[:1].upper() + base[1:].lower()
    guard = "__" + base.upper() + "_MBG__"
    out = [f"// {mbg}: made by FP_Symbian's mkmbg.py from {os.path.basename(list_path)} (ids: KMifIdFirst + 2n)",
           f"#ifndef {guard}", f"#define {guard}", "",
           f"enum TMbm{base[:1].upper() + base[1:].lower()}", "\t{"]
    n = 0
    for stem, has_mask in entries(list_path):
        name = stem[:1].upper() + stem[1:]
        out.append(f"\t{prefix}{name} = {KMifIdFirst + 2 * n},")
        if has_mask:
            out.append(f"\t{prefix}{name}_mask = {KMifIdFirst + 2 * n + 1},")
        n += 1
    out += [f"\t{prefix}LastElement", "\t};", "", "#endif", ""]
    return "\n".join(out), n


def main(argv):
    outdir, pairs = argv[0], argv[1:]
    if len(pairs) % 2:
        sys.exit("usage: mkmbg.py <out include dir> (<icon list> <header name>)...")
    for i in range(0, len(pairs), 2):
        text, n = header(pairs[i], pairs[i + 1])
        with open(os.path.join(outdir, pairs[i + 1]), "w") as fh:
            fh.write(text)
        print(f"mkmbg: {pairs[i + 1]}: {n} icons from {pairs[i]}")


if __name__ == "__main__":
    main(sys.argv[1:])
