/*
 * FP_Symbian (2026). GPL-2.0-only. A JSR-135 control interface that phoneME's MIDP media subset has not: games name
 * it in a cast or a getControl call. FP_Symbian's players (com.sun.mmedia.SilentPlayer) give only VolumeControl and
 * ToneControl, so the methods here are never called on a real object; the interface has to exist for the class to load.
 */
package javax.microedition.media.control;

import javax.microedition.media.MediaException;

public interface VideoControl extends GUIControl {
    int USE_DIRECT_VIDEO = 1;

    Object initDisplayMode(int mode, Object arg);

    void setDisplayLocation(int x, int y);

    int getDisplayX();

    int getDisplayY();

    void setVisible(boolean visible);

    void setDisplaySize(int width, int height) throws MediaException;

    void setDisplayFullScreen(boolean fullScreenMode) throws MediaException;

    int getSourceWidth();

    int getSourceHeight();

    int getDisplayWidth();

    int getDisplayHeight();

    byte[] getSnapshot(String imageType) throws MediaException;
}
