/*
 * FP_Symbian (2026). GPL-2.0-only (it is built into phoneME's MIDP, GPL-2.0).
 *
 * Manager.java -- javax.microedition.media.Manager for FP_Symbian: it replaces phoneME's MIDP media subset Manager
 * (midp/src/media/reference), whose createPlayer always throws MediaException. Why (2026-11-30, MIDlet games): the
 * phone has no sound driver yet (docs/hardware.md), and games written for MMAPI (JSR-135) create their music and sound
 * effects in their startApp or their loading screen. With a Player that throws, many stop there, or keep a null
 * Player and fail later. Here every Player is a SilentPlayer: it goes through the states as a real one would, and
 * plays nothing. The JSR-135 additions games use (createPlayer(DataSource), getSystemTimeBase, MIDI_DEVICE_LOCATOR)
 * are here too.
 */
package javax.microedition.media;

import java.io.IOException;
import java.io.InputStream;

import javax.microedition.media.protocol.DataSource;

import com.sun.mmedia.SilentPlayer;

public final class Manager {

    /** The locator of the tone player. */
    public final static String TONE_DEVICE_LOCATOR = "device://tone";

    /** The locator of the MIDI player (JSR-135). */
    public final static String MIDI_DEVICE_LOCATOR = "device://midi";

    private static final String[] TYPES = {
        "audio/x-tone-seq", "audio/midi", "audio/sp-midi", "audio/x-wav", "audio/mpeg", "audio/amr", "audio/mp4"
    };
    private static final String[] PROTOCOLS = { "device", "file", "http", "resource" };

    private static TimeBase systemTimeBase;

    private Manager() {
    }

    public static String[] getSupportedContentTypes(String protocol) {
        String[] out = new String[TYPES.length];
        System.arraycopy(TYPES, 0, out, 0, TYPES.length);
        return out;
    }

    public static String[] getSupportedProtocols(String contentType) {
        String[] out = new String[PROTOCOLS.length];
        System.arraycopy(PROTOCOLS, 0, out, 0, PROTOCOLS.length);
        return out;
    }

    public static Player createPlayer(String locator) throws IOException, MediaException {
        if (locator == null) {
            throw new IllegalArgumentException();
        }
        return new SilentPlayer(typeOf(locator));
    }

    public static Player createPlayer(InputStream stream, String type) throws IOException, MediaException {
        if (stream == null) {
            throw new IllegalArgumentException();
        }
        return new SilentPlayer(type);
    }

    public static Player createPlayer(DataSource source) throws IOException, MediaException {
        if (source == null) {
            throw new IllegalArgumentException();
        }
        String type = null;
        try {
            type = source.getContentType();
        } catch (RuntimeException e) {
            // not connected: the type stays unknown
        }
        return new SilentPlayer(type);
    }

    public static void playTone(int note, int duration, int volume) throws MediaException {
        if (note < 0 || note > 127 || duration <= 0) {
            throw new IllegalArgumentException("bad param");
        }
    }

    public static synchronized TimeBase getSystemTimeBase() {
        if (systemTimeBase == null) {
            systemTimeBase = new TimeBase() {
                public long getTime() {
                    return System.currentTimeMillis() * 1000L;
                }
            };
        }
        return systemTimeBase;
    }

    /** "device://tone" and "x.mid" -> a content type; null when it cannot be told */
    private static String typeOf(String locator) {
        String l = locator.toLowerCase();
        if (l.equals(TONE_DEVICE_LOCATOR)) {
            return "audio/x-tone-seq";
        }
        if (l.equals(MIDI_DEVICE_LOCATOR)) {
            return "audio/midi";
        }
        if (l.endsWith(".mid") || l.endsWith(".midi")) {
            return "audio/midi";
        }
        if (l.endsWith(".wav")) {
            return "audio/x-wav";
        }
        if (l.endsWith(".mp3")) {
            return "audio/mpeg";
        }
        if (l.endsWith(".amr")) {
            return "audio/amr";
        }
        return null;
    }
}
