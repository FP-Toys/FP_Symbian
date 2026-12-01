/*
 * FP_Symbian (2026). GPL-2.0-only (it is built into phoneME's MIDP, GPL-2.0).
 *
 * The Nokia UI API (com.nokia.mid.ui and com.nokia.mid.sound, Nokia's extension of MIDP 1.0 that the Series 40 and
 * Series 60 phones carry), written again for FP_Symbian over MIDP 2.0. Why (2026-11-30): most Java games of the
 * Nokia phones' years use it (FullCanvas for the whole screen, DirectGraphics for flipped sprites and pixels); without
 * these classes such a game stops at its first screen with NoClassDefFoundError. Behaviour after Nokia's
 * documentation of the API (version 1.1); the sound and the lights are silent and dark (no driver yet).
 *
 * FullCanvas: a Canvas in full screen mode, with no commands; the soft keys come to keyPressed as KEY_SOFTKEY1..3.
 */
package com.nokia.mid.ui;

import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Command;
import javax.microedition.lcdui.CommandListener;

public abstract class FullCanvas extends Canvas {

    public static final int KEY_SEND = -10;
    public static final int KEY_END = -11;
    public static final int KEY_SOFTKEY1 = -6;
    public static final int KEY_SOFTKEY2 = -7;
    public static final int KEY_SOFTKEY3 = -5;
    public static final int KEY_UP_ARROW = -1;
    public static final int KEY_DOWN_ARROW = -2;
    public static final int KEY_LEFT_ARROW = -3;
    public static final int KEY_RIGHT_ARROW = -4;

    protected FullCanvas() {
        super();
        setFullScreenMode(true);
    }

    public void addCommand(Command cmd) {
        throw new IllegalStateException("FullCanvas has no commands");
    }

    public void setCommandListener(CommandListener l) {
        throw new IllegalStateException("FullCanvas has no commands");
    }
}
