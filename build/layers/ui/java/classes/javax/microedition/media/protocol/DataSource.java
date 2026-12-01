/*
 * FP_Symbian (2026). GPL-2.0-only. javax.microedition.media.protocol (JSR-135): DataSource, which a game may subclass
 * to feed a Player its own data (Manager.createPlayer(DataSource)). FP_Symbian's players are silent (see Manager).
 */
package javax.microedition.media.protocol;

import java.io.IOException;

import javax.microedition.media.Control;
import javax.microedition.media.Controllable;

public abstract class DataSource implements Controllable {

    private final String locator;

    public DataSource(String locator) {
        this.locator = locator;
    }

    public String getLocator() {
        return locator;
    }

    public abstract String getContentType();

    public abstract void connect() throws IOException;

    public abstract void disconnect();

    public abstract void start() throws IOException;

    public abstract void stop() throws IOException;

    public abstract SourceStream[] getStreams();

    public abstract Control[] getControls();

    public abstract Control getControl(String controlType);
}
