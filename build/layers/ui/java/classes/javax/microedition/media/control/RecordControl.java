/*
 * FP_Symbian (2026). GPL-2.0-only. A JSR-135 control interface that phoneME's MIDP media subset has not: games name
 * it in a cast or a getControl call. FP_Symbian's players (com.sun.mmedia.SilentPlayer) give only VolumeControl and
 * ToneControl, so the methods here are never called on a real object; the interface has to exist for the class to load.
 */
package javax.microedition.media.control;

import java.io.IOException;
import java.io.OutputStream;

import javax.microedition.media.Control;
import javax.microedition.media.MediaException;

public interface RecordControl extends Control {
    void setRecordStream(OutputStream stream);

    void setRecordLocation(String locator) throws IOException, MediaException;

    String getContentType();

    void startRecord();

    void stopRecord();

    void commit() throws IOException;

    int setRecordSizeLimit(int size) throws MediaException;

    void reset() throws IOException;
}
