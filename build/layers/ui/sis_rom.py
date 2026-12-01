"""sis_rom -- FP_Symbian ui layer: unpack old .sis packages into the ROM (Z:), the way NeoSymbian does for its phone.

FP_Symbian (2026). EPL-1.0. Reads the packages with NeoSymbian's sis.py (build/third_party/neosymbian/tools/sis.py,
Apache-2.0, unchanged): its install() skips every conditional file, so a package whose resource file is chosen by
language (DEdit: 16 DEdit.RSC, one per language) would install none; here `pick=` names the ones to take.

usage (apply.sh, in the build volume's root):
    python3 sis_rom.py <packages.txt> <out dir>      -> build_rom.sh --data lines on stdout
Files go to Z: at their target path ("!:\\sys\\bin\\DEdit.exe" -> sys\\bin\\DEdit.exe).

Icons: a package's .mif holds SVG icons (DEdit's app icon). The icon server draws SVG through svgengine, VGRenderer,
SWVG and the software OpenVG (sfopenvg, on Open C), none of which this build has yet: AknIcon would call a link stub
(EUSRNIMP) the first time an app's icon is drawn (the status pane's context pane, in every app with a status pane).
So each SVG entry becomes a bitmap entry in NeoSymbian's NBMP form (patches_neosymbian, CAknBmpFormatHandler, the
form tools/mif.py writes avkon2.mif in): a plain placeholder, same indexes. Drop this when the SVG chain is built.
"""
import hashlib
import importlib.util
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SIS = os.path.join(HERE, "..", "..", "third_party", "neosymbian", "tools", "sis.py")
spec = importlib.util.spec_from_file_location("neo_sis", SIS)
sis = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sis)

# mifconvdefs.h: the file header ("B##4": uid, version, index offset, entry count), an index of (offset, length)
# pairs, each entry a TMifIconHeader ("C##4": uid, version, data offset, data length, type, depth, animated, mask
# depth) and its data
MIF_FILE, MIF_ICON = b"B##4", b"C##4"
EICONFORMAT_BMP, EICONFORMAT_SVG = 0, 1
ECOLOR16MU, EGRAY256 = 11, 4


def placeholder() -> bytes:
    """A 32x32 rounded square (NBMP: "NBMP", width, height, 0xAARRGGBB pixels; the alpha is the mask)."""
    n, r = 32, 6
    px = []
    for y in range(n):
        for x in range(n):
            dx = max(r - x, x - (n - 1 - r), 0)
            dy = max(r - y, y - (n - 1 - r), 0)
            px.append(0xFF3B6EA5 if dx * dx + dy * dy <= r * r else 0)
    data = b"NBMP" + struct.pack("<HH", n, n) + struct.pack(f"<{len(px)}I", *px)
    return struct.pack("<4s7i", MIF_ICON, 1, 32, len(data), EICONFORMAT_BMP, ECOLOR16MU, 0, EGRAY256) + data


def mif_without_svg(b: bytes):
    """-> (the .mif with every SVG entry as the placeholder, how many entries changed)."""
    if b[:4] != MIF_FILE:
        return b, 0
    _, version, index_at, count = struct.unpack_from("<4sIII", b, 0)
    index = [struct.unpack_from("<ii", b, index_at + 8 * i) for i in range(count)]
    blobs, where, changed = {}, [], 0
    for off, length in index:
        if off <= 0 or length <= 0:
            where.append(None)
            continue
        if off not in blobs:
            entry = b[off:off + length]
            if entry[:4] == MIF_ICON and struct.unpack_from("<i", entry, 16)[0] == EICONFORMAT_SVG:
                entry, changed = placeholder(), changed + 1
            blobs[off] = entry
        where.append(off)
    pos, at = 16 + 8 * count, {}
    for off in blobs:
        at[off] = pos
        pos += len(blobs[off])
    out = struct.pack("<4sIII", MIF_FILE, version, 16, count)
    out += b"".join(struct.pack("<ii", at[w], len(blobs[w])) if w is not None else struct.pack("<ii", 0, 0)
                    for w in where)
    return out + b"".join(blobs.values()), changed


def main():
    lst, out = sys.argv[1], sys.argv[2]
    lines = []
    for line in open(lst):
        p = line.split()
        if not p or p[0].startswith("#"):
            continue
        name, sha = p[0], p[1]
        picks = set()
        for opt in p[2:]:
            if opt.startswith("pick="):
                picks |= {int(x) for x in opt[5:].split(",")}
        blob = open(os.path.join(os.path.dirname(lst), name), "rb").read()
        if hashlib.sha256(blob).hexdigest() != sha:
            sys.exit(f"sis_rom: {name}: SHA-256 mismatch")
        files, data = sis.read_sis(blob)
        for f in files:
            t = f["target"]
            # sis.py reads no operation for a conditional file (its install() skips them all): a picked one installs
            picked = f["conditional"] and f["index"] in picks
            if not t or (f["conditional"] and not picked) or (not picked and f["op"] != sis.OP_INSTALL):
                continue
            z = t[3:] if t[1:3] == ":\\" else t.lstrip("\\")
            host = os.path.join(out, os.path.splitext(name)[0], *z.split("\\"))
            os.makedirs(os.path.dirname(host), exist_ok=True)
            content = data[f["index"]]
            note = ""
            if z.lower().endswith(".mif"):
                content, changed = mif_without_svg(content)
                note = f", {changed} SVG icons -> placeholder" if changed else ""
            with open(host, "wb") as fh:
                fh.write(content)
            lines.append(f"    --data '{z}={host}' \\")
            print(f"sis_rom: {name}: Z:\\{z} ({len(content)} B{note})", file=sys.stderr)
    print("\n".join(lines))


if __name__ == "__main__":
    main()
