/*
 * FP_Symbian (2026). GPL-2.0-only. com.nokia.mid.ui.DirectUtils (the Nokia UI API; see FullCanvas.java).
 * createImage(w, h, argb): MIDP 2.0's mutable images are opaque, so a transparent colour gives an image of its RGB.
 */
package com.nokia.mid.ui;

import javax.microedition.lcdui.Font;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

public class DirectUtils {

    private DirectUtils() {
    }

    public static DirectGraphics getDirectGraphics(Graphics g) {
        if (g == null) {
            throw new NullPointerException();
        }
        return new DirectGraphicsImpl(g);
    }

    public static Image createImage(byte[] imageData, int imageOffset, int imageLength) {
        return Image.createImage(imageData, imageOffset, imageLength);
    }

    public static Image createImage(int width, int height, int argbColor) {
        Image img = Image.createImage(width, height);
        Graphics g = img.getGraphics();
        g.setColor(argbColor & 0xFFFFFF);
        g.fillRect(0, 0, width, height);
        return img;
    }

    /** the MIDP font nearest to this pixel height */
    public static Font getFont(int face, int style, int height) {
        int[] sizes = { Font.SIZE_SMALL, Font.SIZE_MEDIUM, Font.SIZE_LARGE };
        Font best = null;
        int bestDiff = Integer.MAX_VALUE;
        for (int i = 0; i < sizes.length; i++) {
            Font f = Font.getFont(face, style, sizes[i]);
            int diff = Math.abs(f.getHeight() - height);
            if (diff < bestDiff) {
                best = f;
                bestDiff = diff;
            }
        }
        return best;
    }
}
