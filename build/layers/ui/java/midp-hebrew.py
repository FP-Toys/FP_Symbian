#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script); the files it changes are phoneME's (GPL-2.0), and the change is GPL-2.0.
# midp-hebrew.py <jrt dir> -- Hebrew in MIDlets (2026-12-03: a Hebrew MIDlet's menus showed "?").
# phoneME's putpixel graphics draws text with its own bitmap font (gx_putpixel/native/gxj_font_bitmap.c: a 9x14 cell,
# the ranges 0x00-0x7F, 0x80-0xFF, the euro sign and "..."), which has no Hebrew, and draws a string's characters in
# the order they are stored. Here:
# 1. a range 0x05D0-0x05EA (the 27 Hebrew letters, final forms included) is added to the font, drawn for this cell
#    (the letters 8 pixels high on the Latin baseline; the final forms and qof below it, lamed above);
# 2. gx_draw_chars (gxj_text.c) puts a string with Hebrew in display order first: right-to-left runs reversed (and
#    their brackets mirrored), digits and Latin left as they are, the paragraph's direction from its first strong
#    character.
# It changes the files in place and checks its anchors; run again, it does nothing.
import sys

root = sys.argv[1].rstrip("/") + "/pm/midp/src/lowlevelui/graphics/gx_putpixel/native/"
sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from hebrew_glyphs import G, W, H, FIRST, LAST      # the letters, drawn for this font's 9x14 cell



MARK = "FP_Symbian: Hebrew"

# 1. the font
p = root + "gxj_font_bitmap.c"
t = open(p, encoding="latin-1").read()
if MARK not in t:
    bits = []
    for c in range(FIRST, LAST + 1):
        rows = G[c]
        for y in range(H):
            r = rows.get(y, "." * W)
            assert len(r) == W, (hex(c), y, r)
            bits += [1 if ch == "#" else 0 for ch in r]
    data = []
    for i in range(0, len(bits), 8):
        b = bits[i:i + 8] + [0] * (8 - len(bits[i:i + 8]))
        data.append(sum(v << (7 - k) for k, v in enumerate(b)))
    head = [W, H, 11, 3, 0, FIRST >> 8, FIRST & 0xFF, LAST & 0xFF]
    allb = head + data
    body = ",\n".join(",".join("0x%02x" % v for v in allb[i:i + 16]) for i in range(0, len(allb), 16))
    table = ("/* %s (java/midp-hebrew.py): the Hebrew letters 0x05D0-0x05EA, in this font's 9x14 cell */\n"
             "unsigned char TheFontBitmap05d0[%d] = {\n%s\n};\n\n") % (MARK, len(allb), body)
    old = ("pfontbitmap FontBitmaps[] =\n"
           "{ (pfontbitmap)4, TheFontBitmap0000, TheFontBitmap0080, TheFontBitmap20ac, TheFontBitmap2026 };")
    assert t.count(old) == 1, "midp-hebrew: FontBitmaps anchor"
    t = t.replace(old, table + "pfontbitmap FontBitmaps[] =\n"
                  "{ (pfontbitmap)5, TheFontBitmap0000, TheFontBitmap0080, TheFontBitmap20ac, TheFontBitmap2026,"
                  " TheFontBitmap05d0 };")
    open(p, "w", encoding="latin-1").write(t)
    print("midp-hebrew: the font")

# 2. display order
p = root + "gxj_text.c"
t = open(p, encoding="latin-1").read()
if MARK not in t:
    old = """void
gx_draw_chars(jint pixel, const jshort *clip,"""
    assert t.count(old) == 1, "midp-hebrew: gx_draw_chars anchor"
    helper = """/* %s (java/midp-hebrew.py): a string with right-to-left characters in display order. Two levels (the
 * Hebrew runs and everything else), neutrals between two runs of one direction take it, other neutrals the
 * paragraph's, whose direction is its first strong character's. */
#define FPS_MAX_BIDI 512
static jchar fpsVisual[FPS_MAX_BIDI];
static signed char fpsLevel[FPS_MAX_BIDI];
static int fpsRtl(jchar c) { return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF); }
static int fpsLtr(jchar c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
        || (c >= 0xC0 && c < 0x0590 && c != 0xD7 && c != 0xF7);
}
static jchar fpsMirror(jchar c) {
    switch (c) {
    case '(': return ')'; case ')': return '(';
    case '[': return ']'; case ']': return '[';
    case '{': return '}'; case '}': return '{';
    case '<': return '>'; case '>': return '<';
    }
    return c;
}
static void fpsReverse(jchar *s, signed char *l, int a, int b) {
    for (; a < b; a++, b--) {
        jchar c = s[a]; signed char v = l[a];
        s[a] = s[b]; l[a] = l[b]; s[b] = c; l[b] = v;
    }
}
/* NULL when the string needs no reordering (no right-to-left character, or too long) */
static const jchar *fpsBidi(const jchar *in, int n) {
    int i, j, para = 0, any = 0;
    if (n <= 0 || n > FPS_MAX_BIDI) return NULL;
    for (i = 0; i < n; i++) {
        if (fpsRtl(in[i])) { any = 1; break; }
    }
    if (!any) return NULL;
    for (i = 0; i < n; i++) {
        if (fpsRtl(in[i])) { para = 1; break; }
        if (fpsLtr(in[i])) { para = 0; break; }
    }
    for (i = 0; i < n; i++)
        fpsLevel[i] = fpsRtl(in[i]) ? 1 : fpsLtr(in[i]) ? 0 : -1;
    for (i = 0; i < n; i = j) {
        int before, after, lv;
        if (fpsLevel[i] >= 0) { j = i + 1; continue; }
        for (j = i; j < n && fpsLevel[j] < 0; j++) {}
        before = i > 0 ? fpsLevel[i - 1] : para;
        after = j < n ? fpsLevel[j] : para;
        lv = before == after ? before : para;
        for (; i < j; i++) fpsLevel[i] = (signed char)lv;
    }
    for (i = 0; i < n; i++)
        fpsVisual[i] = fpsLevel[i] == 1 ? fpsMirror(in[i]) : in[i];
    if (para) {
        /* the whole line reversed, then the left-to-right runs back in their own order */
        fpsReverse(fpsVisual, fpsLevel, 0, n - 1);
        for (i = 0; i < n; i = j) {
            for (j = i; j < n && fpsLevel[j] == fpsLevel[i]; j++) {}
            if (fpsLevel[i] == 0) fpsReverse(fpsVisual, fpsLevel, i, j - 1);
        }
    } else {
        for (i = 0; i < n; i = j) {
            for (j = i; j < n && fpsLevel[j] == fpsLevel[i]; j++) {}
            if (fpsLevel[i] == 1) fpsReverse(fpsVisual, fpsLevel, i, j - 1);
        }
    }
    return fpsVisual;
}

""" % MARK
    t = t.replace(old, helper + old)
    old_call = """    drawString(pixel, clip, dst, dotted, face, style, size,
        x, y, anchor, direction, charArray, n);
}"""
    assert t.count(old_call) == 1, "midp-hebrew: drawString call anchor"
    t = t.replace(old_call, """    {
        /* FP_Symbian: Hebrew in display order (midp-hebrew.py) */
        const jchar *visual = fpsBidi(charArray, n);
        if (visual != NULL)
            charArray = visual;
        /* always left to right now: with he-IL phoneME reversed every string, Latin and digits included */
        direction = LEFT_TO_RIGHT;
    }
    drawString(pixel, clip, dst, dotted, face, style, size,
        x, y, anchor, direction, charArray, n);
}""")
    open(p, "w", encoding="latin-1").write(t)
    print("midp-hebrew: display order")
# 3. microedition.locale: a static property, compiled into properties_static_data.c ("en-US"). It points now to
# fpb_locale_buf, which fpjava fills before the VM starts (apps/fpjava/fpmain.cpp: he-IL for a Hebrew suite): with
# he-IL phoneME's LCDUI lays out right to left (SkinLoader.checkLocale)
p = sys.argv[1].rstrip("/") + "/out/javacall3/generated/properties_static_data.c"
t = open(p, encoding="latin-1").read()
if MARK not in t:
    i = t.find("char* midp_systemValue[] = {")
    assert i > 0, "midp-hebrew: midp_systemValue anchor"
    j = t.find('    "en-US",', i)
    assert j > 0 and t.count('    "en-US",') == 1, "midp-hebrew: en-US anchor"
    t = t[:j] + '    fpb_locale_buf,   /* %s (midp-hebrew.py): fpjava\'s choice */' % MARK + t[j + len('    "en-US",'):]
    t = t.replace("char* midp_systemValue[] = {",
                  "extern char fpb_locale_buf[];   /* %s: apps/fpjava/fpmain.cpp */\nchar* midp_systemValue[] = {" % MARK, 1)
    open(p, "w", encoding="latin-1").write(t)
    print("midp-hebrew: the locale")
print("midp-hebrew: ok")
