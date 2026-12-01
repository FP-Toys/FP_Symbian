/*
 * FP_Symbian (2026). GPL-2.0-only. A JSR-135 control interface that phoneME's MIDP media subset has not: games name
 * it in a cast or a getControl call. FP_Symbian's players (com.sun.mmedia.SilentPlayer) give only VolumeControl and
 * ToneControl, so the methods here are never called on a real object; the interface has to exist for the class to load.
 */
package javax.microedition.media.control;

import javax.microedition.media.Control;

public interface FramePositioningControl extends Control {
    int seek(int frameNumber);

    int skip(int framesToSkip);

    long mapFrameToTime(int frameNumber);

    int mapTimeToFrame(long mediaTime);
}
