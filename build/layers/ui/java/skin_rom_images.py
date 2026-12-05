# FP_Symbian (2026). EPL-1.0 (this script); the file it changes is phoneME's (GPL-2.0).
# skin_rom_images.py -- skin-patch.py's step 4: the images compiled into the runtime
# (out/javacall3/generated/lfj_image_rom.c: the title bar, the soft-key bar and other skin pieces). phoneME's raw
# format: 0x89 'S' 'U' 'N', width, height, alpha flag (little-endian 32-bit), RGB565 pixels, then one alpha byte a
# pixel. Blue pixels become the system's slate and yellow or orange ones the selection's colours, by their
# lightness; grey, black and white stay, and so does the alpha.
import os, re

SLATE = ((0x3A, 0x48, 0x64), (0xE4, 0xEA, 0xF2))
SELECTION = ((0xC0, 0x83, 0x9B), (0xF3, 0xDC, 0xE5))


def recolour(r, g, b):
    if b > r + 40 and b > g + 20:
        lo, hi = SLATE
    elif r > 180 and g > 100 and b < 130 and r > b + 80:
        lo, hi = SELECTION
    else:
        return r, g, b
    lum = (r * 3 + g * 6 + b) / 2550.0
    t = min(1.0, max(0.0, (lum - 0.15) / 0.75))
    return tuple(int(lo[k] + (hi[k] - lo[k]) * t) for k in range(3))


def image(data):
    """one raw image's bytes, recoloured"""
    if len(data) < 16 or bytes(data[:4]) != b"\x89SUN":
        return data
    w = int.from_bytes(bytes(data[4:8]), "little")
    h = int.from_bytes(bytes(data[8:12]), "little")
    out = list(data)
    for i in range(w * h):
        at = 16 + 2 * i
        if at + 1 >= len(out):
            break
        v = out[at] | (out[at + 1] << 8)
        r = ((v >> 11) & 31) * 255 // 31
        g = ((v >> 5) & 63) * 255 // 63
        b = (v & 31) * 255 // 31
        r, g, b = recolour(r, g, b)
        v = ((r * 31 // 255) << 11) | ((g * 63 // 255) << 5) | (b * 31 // 255)
        out[at], out[at + 1] = v & 0xFF, v >> 8
    return out


def patch(jrt):
    path = jrt.rstrip("/") + "/out/javacall3/generated/lfj_image_rom.c"
    orig = path + ".orig"
    if not os.path.exists(orig):
        os.rename(path, orig)
    text = open(orig, encoding="latin-1").read()
    count = [0]

    def one(m):
        nums = [int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", m.group(2))]
        new = image(nums)
        if new != nums:
            count[0] += 1
        rows = ",\n".join("        " + ", ".join("0x%02x" % v for v in new[i:i + 11]) for i in range(0, len(new), 11))
        return m.group(1) + "{\n" + rows + "\n    }"

    text = re.sub(r"(/\* romized_image\d+ \*/\s*)\{([^}]*)\}", one, text)
    open(path, "w", encoding="latin-1").write(text)
    print("skin-patch: %d compiled images recoloured" % count[0])
