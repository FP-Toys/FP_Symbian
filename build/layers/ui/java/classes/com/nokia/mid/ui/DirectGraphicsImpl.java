/*
 * FP_Symbian (2026). GPL-2.0-only. DirectGraphics over a MIDP 2.0 Graphics (the Nokia UI API; see FullCanvas.java).
 *
 * The manipulations: Nokia's rotations are counter-clockwise and MIDP's (Sprite.TRANS_*) clockwise. A manipulation
 * is taken as the rotation first and then the flips (the order the Series 40 phones draw, as the J2ME emulators that
 * run these games take it); the result is matched to one of MIDP's eight transforms as a 2x2 matrix.
 * The pixel formats are converted to and from 0xAARRGGBB. getPixels reads an image's Graphics (a GameCanvas, or a
 * mutable Image's) through GraphicsAccess.getGraphicsImage (FP_Symbian's addition to phoneME, java/fpsym-classes.sh);
 * the screen's own Graphics cannot be read back, and gives zeros.
 */
package com.nokia.mid.ui;

import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.game.Sprite;

import com.sun.midp.lcdui.GameMap;
import com.sun.midp.lcdui.GraphicsAccess;

final class DirectGraphicsImpl implements DirectGraphics {

    private static final int FLIPS = FLIP_HORIZONTAL | FLIP_VERTICAL;
    // MIDP's transforms as matrices {a, b, c, d}: (x, y) -> (a x + b y, c x + d y), y down
    private static final int[][] MIDP = {
        { Sprite.TRANS_NONE, 1, 0, 0, 1 },
        { Sprite.TRANS_ROT90, 0, -1, 1, 0 },
        { Sprite.TRANS_ROT180, -1, 0, 0, -1 },
        { Sprite.TRANS_ROT270, 0, 1, -1, 0 },
        { Sprite.TRANS_MIRROR, -1, 0, 0, 1 },
        { Sprite.TRANS_MIRROR_ROT90, 0, -1, -1, 0 },
        { Sprite.TRANS_MIRROR_ROT180, 1, 0, 0, -1 },
        { Sprite.TRANS_MIRROR_ROT270, 0, 1, 1, 0 },
    };

    private final Graphics g;
    private int alpha = 0xFF;

    DirectGraphicsImpl(Graphics g) {
        this.g = g;
    }

    public void setARGBColor(int argbColor) {
        alpha = argbColor >>> 24;
        g.setColor(argbColor & 0xFFFFFF);
    }

    public int getAlphaComponent() {
        return alpha;
    }

    public int getNativePixelFormat() {
        return TYPE_INT_8888_ARGB;
    }

    public void drawImage(Image img, int x, int y, int anchor, int manipulation) {
        if (img == null) {
            throw new NullPointerException();
        }
        int t = transform(manipulation);
        if (anchor == 0) {
            anchor = Graphics.TOP | Graphics.LEFT;
        }
        if (t == Sprite.TRANS_NONE) {
            g.drawImage(img, x, y, anchor);
        } else {
            g.drawRegion(img, 0, 0, img.getWidth(), img.getHeight(), t, x, y, anchor);
        }
    }

    public void drawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int argbColor) {
        if ((argbColor >>> 24) == 0) {
            return;
        }
        int old = g.getColor();
        g.setColor(argbColor & 0xFFFFFF);
        g.drawLine(x1, y1, x2, y2);
        g.drawLine(x2, y2, x3, y3);
        g.drawLine(x3, y3, x1, y1);
        g.setColor(old);
    }

    public void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3, int argbColor) {
        if ((argbColor >>> 24) == 0) {
            return;
        }
        int old = g.getColor();
        g.setColor(argbColor & 0xFFFFFF);
        g.fillTriangle(x1, y1, x2, y2, x3, y3);
        g.setColor(old);
    }

    public void drawPolygon(int[] xPoints, int xOffset, int[] yPoints, int yOffset, int nPoints, int argbColor) {
        checkPolygon(xPoints, xOffset, yPoints, yOffset, nPoints);
        if (nPoints == 0 || (argbColor >>> 24) == 0) {
            return;
        }
        int old = g.getColor();
        g.setColor(argbColor & 0xFFFFFF);
        for (int i = 0; i < nPoints; i++) {
            int j = (i + 1) % nPoints;
            g.drawLine(xPoints[xOffset + i], yPoints[yOffset + i], xPoints[xOffset + j], yPoints[yOffset + j]);
        }
        g.setColor(old);
    }

    public void fillPolygon(int[] xPoints, int xOffset, int[] yPoints, int yOffset, int nPoints, int argbColor) {
        checkPolygon(xPoints, xOffset, yPoints, yOffset, nPoints);
        if (nPoints < 3 || (argbColor >>> 24) == 0) {
            return;
        }
        int old = g.getColor();
        g.setColor(argbColor & 0xFFFFFF);
        int minY = Integer.MAX_VALUE, maxY = Integer.MIN_VALUE;
        for (int i = 0; i < nPoints; i++) {
            int y = yPoints[yOffset + i];
            if (y < minY) {
                minY = y;
            }
            if (y > maxY) {
                maxY = y;
            }
        }
        int[] xs = new int[nPoints];
        for (int y = minY; y <= maxY; y++) {
            // the edges that cross this row (even-odd rule), left to right
            int k = 0;
            for (int i = 0, j = nPoints - 1; i < nPoints; j = i++) {
                int yi = yPoints[yOffset + i], yj = yPoints[yOffset + j];
                if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                    int xi = xPoints[xOffset + i], xj = xPoints[xOffset + j];
                    int x = xi + (y - yi) * (xj - xi) / (yj - yi);
                    int m = k++;
                    while (m > 0 && xs[m - 1] > x) {
                        xs[m] = xs[m - 1];
                        m--;
                    }
                    xs[m] = x;
                }
            }
            for (int m = 0; m + 1 < k; m += 2) {
                g.drawLine(xs[m], y, xs[m + 1], y);
            }
        }
        g.setColor(old);
    }

    public void drawPixels(int[] pixels, boolean transparency, int offset, int scanlength, int x, int y,
                           int width, int height, int manipulation, int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (format != TYPE_INT_888_RGB && format != TYPE_INT_8888_ARGB) {
            throw new IllegalArgumentException("format " + format);
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        boolean withAlpha = transparency && format == TYPE_INT_8888_ARGB;
        int t = transform(manipulation);
        if (t == Sprite.TRANS_NONE) {
            g.drawRGB(pixels, offset, scanlength, x, y, width, height, withAlpha);
            return;
        }
        int[] argb = new int[width * height];
        for (int row = 0; row < height; row++) {
            System.arraycopy(pixels, offset + row * scanlength, argb, row * width, width);
        }
        draw(argb, width, height, withAlpha, t, x, y);
    }

    public void drawPixels(short[] pixels, boolean transparency, int offset, int scanlength, int x, int y,
                           int width, int height, int manipulation, int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        int t = transform(manipulation);
        int[] argb = new int[width * height];
        for (int row = 0; row < height; row++) {
            int from = offset + row * scanlength, to = row * width;
            for (int col = 0; col < width; col++) {
                argb[to + col] = fromShort(pixels[from + col], format);
            }
        }
        boolean withAlpha = transparency && (format == TYPE_USHORT_4444_ARGB || format == TYPE_USHORT_1555_ARGB);
        draw(argb, width, height, withAlpha, t, x, y);
    }

    public void drawPixels(byte[] pixels, byte[] transparencyMask, int offset, int scanlength, int x, int y,
                           int width, int height, int manipulation, int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        int t = transform(manipulation);
        int[] argb = new int[width * height];
        for (int row = 0; row < height; row++) {
            for (int col = 0; col < width; col++) {
                argb[row * width + col] = fromByte(pixels, transparencyMask, offset, scanlength, col, row, format);
            }
        }
        draw(argb, width, height, transparencyMask != null, t, x, y);
    }

    public void getPixels(int[] pixels, int offset, int scanlength, int x, int y, int width, int height,
                          int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (format != TYPE_INT_888_RGB && format != TYPE_INT_8888_ARGB) {
            throw new IllegalArgumentException("format " + format);
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        Image img = target();
        if (img == null) {
            for (int row = 0; row < height; row++) {
                for (int col = 0; col < width; col++) {
                    pixels[offset + row * scanlength + col] = 0;
                }
            }
            return;
        }
        img.getRGB(pixels, offset, scanlength, x + g.getTranslateX(), y + g.getTranslateY(), width, height);
        if (format == TYPE_INT_888_RGB) {
            for (int row = 0; row < height; row++) {
                for (int col = 0; col < width; col++) {
                    pixels[offset + row * scanlength + col] &= 0xFFFFFF;
                }
            }
        }
    }

    public void getPixels(short[] pixels, int offset, int scanlength, int x, int y, int width, int height,
                          int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        int[] argb = new int[width * height];
        getPixels(argb, 0, width, x, y, width, height, TYPE_INT_8888_ARGB);
        for (int row = 0; row < height; row++) {
            for (int col = 0; col < width; col++) {
                pixels[offset + row * scanlength + col] = toShort(argb[row * width + col], format);
            }
        }
    }

    public void getPixels(byte[] pixels, byte[] transparencyMask, int offset, int scanlength, int x, int y,
                          int width, int height, int format) {
        if (pixels == null) {
            throw new NullPointerException();
        }
        if (format != TYPE_BYTE_1_GRAY && format != TYPE_BYTE_1_GRAY_VERTICAL) {
            throw new IllegalArgumentException("format " + format);
        }
        if (width <= 0 || height <= 0) {
            return;
        }
        int[] argb = new int[width * height];
        getPixels(argb, 0, width, x, y, width, height, TYPE_INT_8888_ARGB);
        for (int row = 0; row < height; row++) {
            for (int col = 0; col < width; col++) {
                int c = argb[row * width + col];
                int lum = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 150 + (c & 0xFF) * 29) >> 8;
                setBit(pixels, offset, scanlength, col, row, format, lum < 128);
                if (transparencyMask != null) {
                    setBit(transparencyMask, offset, scanlength, col, row, format, (c >>> 24) >= 128);
                }
            }
        }
    }

    // ---- the rest ----

    private void draw(int[] argb, int width, int height, boolean withAlpha, int t, int x, int y) {
        if (t == Sprite.TRANS_NONE) {
            g.drawRGB(argb, 0, width, x, y, width, height, withAlpha);
        } else {
            Image im = Image.createRGBImage(argb, width, height, withAlpha);
            g.drawRegion(im, 0, 0, width, height, t, x, y, Graphics.TOP | Graphics.LEFT);
        }
    }

    private Image target() {
        GraphicsAccess ga = GameMap.getGraphicsAccess();
        return ga == null ? null : ga.getGraphicsImage(g);
    }

    /** a Nokia manipulation -> one of MIDP's transforms */
    static int transform(int manipulation) {
        int rotation = manipulation & ~FLIPS;
        int turns;
        switch (rotation) {
        case 0: turns = 0; break;
        case ROTATE_90: turns = 1; break;
        case ROTATE_180: turns = 2; break;
        case ROTATE_270: turns = 3; break;
        default: throw new IllegalArgumentException("manipulation " + manipulation);
        }
        if (manipulation == 0) {
            return Sprite.TRANS_NONE;
        }
        // the rotation: counter-clockwise 90 degrees (y down) is (x, y) -> (y, -x)
        int a = 1, b = 0, c = 0, d = 1;
        for (int i = 0; i < turns; i++) {
            int na = c, nb = d, nc = -a, nd = -b;
            a = na; b = nb; c = nc; d = nd;
        }
        // then the flips
        if ((manipulation & FLIP_HORIZONTAL) != 0) {
            a = -a; b = -b;
        }
        if ((manipulation & FLIP_VERTICAL) != 0) {
            c = -c; d = -d;
        }
        for (int i = 0; i < MIDP.length; i++) {
            int[] m = MIDP[i];
            if (m[1] == a && m[2] == b && m[3] == c && m[4] == d) {
                return m[0];
            }
        }
        return Sprite.TRANS_NONE;
    }

    private static void checkPolygon(int[] xPoints, int xOffset, int[] yPoints, int yOffset, int nPoints) {
        if (xPoints == null || yPoints == null) {
            throw new NullPointerException();
        }
        if (nPoints < 0 || xOffset < 0 || yOffset < 0 || xOffset + nPoints > xPoints.length
                || yOffset + nPoints > yPoints.length) {
            throw new ArrayIndexOutOfBoundsException();
        }
    }

    private static int five(int v) {
        return (v << 3) | (v >> 2);
    }

    private static int fromShort(short s, int format) {
        int p = s & 0xFFFF;
        switch (format) {
        case TYPE_USHORT_4444_ARGB:
            return (((p >> 12) & 0xF) * 0x11 << 24) | (((p >> 8) & 0xF) * 0x11 << 16)
                | (((p >> 4) & 0xF) * 0x11 << 8) | ((p & 0xF) * 0x11);
        case TYPE_USHORT_444_RGB:
            return 0xFF000000 | (((p >> 8) & 0xF) * 0x11 << 16) | (((p >> 4) & 0xF) * 0x11 << 8) | ((p & 0xF) * 0x11);
        case TYPE_USHORT_555_RGB:
            return 0xFF000000 | (five((p >> 10) & 0x1F) << 16) | (five((p >> 5) & 0x1F) << 8) | five(p & 0x1F);
        case TYPE_USHORT_1555_ARGB:
            return ((p & 0x8000) != 0 ? 0xFF000000 : 0) | (five((p >> 10) & 0x1F) << 16)
                | (five((p >> 5) & 0x1F) << 8) | five(p & 0x1F);
        case TYPE_USHORT_565_RGB:
            return 0xFF000000 | (five((p >> 11) & 0x1F) << 16) | ((((p >> 5) & 0x3F) << 2 | ((p >> 9) & 3)) << 8)
                | five(p & 0x1F);
        default:
            throw new IllegalArgumentException("format " + format);
        }
    }

    private static short toShort(int c, int format) {
        int a = c >>> 24, r = (c >> 16) & 0xFF, gr = (c >> 8) & 0xFF, b = c & 0xFF;
        switch (format) {
        case TYPE_USHORT_4444_ARGB:
            return (short) (((a >> 4) << 12) | ((r >> 4) << 8) | ((gr >> 4) << 4) | (b >> 4));
        case TYPE_USHORT_444_RGB:
            return (short) (((r >> 4) << 8) | ((gr >> 4) << 4) | (b >> 4));
        case TYPE_USHORT_555_RGB:
            return (short) (((r >> 3) << 10) | ((gr >> 3) << 5) | (b >> 3));
        case TYPE_USHORT_1555_ARGB:
            return (short) ((a >= 128 ? 0x8000 : 0) | ((r >> 3) << 10) | ((gr >> 3) << 5) | (b >> 3));
        case TYPE_USHORT_565_RGB:
            return (short) (((r >> 3) << 11) | ((gr >> 2) << 5) | (b >> 3));
        default:
            throw new IllegalArgumentException("format " + format);
        }
    }

    /** one pixel of a byte format -> 0xAARRGGBB */
    private static int fromByte(byte[] pixels, byte[] mask, int offset, int scanlength, int col, int row,
                                int format) {
        int rgb;
        boolean opaque = true;
        switch (format) {
        case TYPE_BYTE_1_GRAY:
        case TYPE_BYTE_1_GRAY_VERTICAL:
            rgb = getBit(pixels, offset, scanlength, col, row, format) ? 0x000000 : 0xFFFFFF;
            if (mask != null) {
                opaque = getBit(mask, offset, scanlength, col, row, format);
            }
            break;
        case TYPE_BYTE_2_GRAY:
        case TYPE_BYTE_4_GRAY: {
            int bits = format, perByte = 8 / bits, i = offset + row * scanlength + col;
            int v = (pixels[i / perByte] >> ((perByte - 1 - i % perByte) * bits)) & ((1 << bits) - 1);
            int gray = v * 255 / ((1 << bits) - 1);
            rgb = (gray << 16) | (gray << 8) | gray;
            break;
        }
        case TYPE_BYTE_8_GRAY: {
            int gray = pixels[offset + row * scanlength + col] & 0xFF;
            rgb = (gray << 16) | (gray << 8) | gray;
            break;
        }
        case TYPE_BYTE_332_RGB: {
            int p = pixels[offset + row * scanlength + col] & 0xFF;
            rgb = (((p >> 5) & 7) * 255 / 7 << 16) | (((p >> 2) & 7) * 255 / 7 << 8) | ((p & 3) * 255 / 3);
            break;
        }
        default:
            throw new IllegalArgumentException("format " + format);
        }
        return (opaque ? 0xFF000000 : 0) | rgb;
    }

    /** a bit of a 1-bit format: horizontal (the first pixel in the high bit), or vertical (8 rows a byte, top low) */
    private static boolean getBit(byte[] a, int offset, int scanlength, int col, int row, int format) {
        if (format == TYPE_BYTE_1_GRAY_VERTICAL) {
            return ((a[offset + (row >> 3) * scanlength + col] >> (row & 7)) & 1) != 0;
        }
        int i = offset + row * scanlength + col;
        return ((a[i >> 3] >> (7 - (i & 7))) & 1) != 0;
    }

    private static void setBit(byte[] a, int offset, int scanlength, int col, int row, int format, boolean on) {
        int at, bit;
        if (format == TYPE_BYTE_1_GRAY_VERTICAL) {
            at = offset + (row >> 3) * scanlength + col;
            bit = 1 << (row & 7);
        } else {
            int i = offset + row * scanlength + col;
            at = i >> 3;
            bit = 1 << (7 - (i & 7));
        }
        a[at] = (byte) (on ? (a[at] | bit) : (a[at] & ~bit));
    }
}
