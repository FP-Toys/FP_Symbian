/*
 * FP_Symbian (2026). GPL-2.0-only. A JSR-135 control interface that phoneME's MIDP media subset has not: games name
 * it in a cast or a getControl call. FP_Symbian's players (com.sun.mmedia.SilentPlayer) give only VolumeControl and
 * ToneControl, so the methods here are never called on a real object; the interface has to exist for the class to load.
 */
package javax.microedition.media.control;

import javax.microedition.media.Control;

public interface MetaDataControl extends Control {
    String AUTHOR_KEY = "author";
    String COPYRIGHT_KEY = "copyright";
    String DATE_KEY = "date";
    String TITLE_KEY = "title";

    String[] getKeys();

    String getKeyValue(String key);
}
