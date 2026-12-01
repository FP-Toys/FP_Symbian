/*
 * FP_Symbian (2026). GPL-2.0-only (it is built into phoneME's MIDP, GPL-2.0).
 *
 * SilentPlayer.java -- the Player FP_Symbian's Manager gives for every locator, stream and data source. Why
 * (2026-11-30, MIDlet games): the phone has no sound driver yet, and a game expects its music and sound effects to
 * load. This player keeps the states of JSR-135 (UNREALIZED -> REALIZED -> PREFETCHED -> STARTED, CLOSED), the media
 * time, the loop count and the listeners, and plays nothing. It does not end by itself: a game that restarts its
 * music on END_OF_MEDIA would otherwise spin. Its controls are a VolumeControl and a ToneControl (both kept, not
 * heard). The listeners are called from one event thread, never from the caller's (JSR-135: a listener that calls the
 * player again must not recurse into it).
 */
package com.sun.mmedia;

import java.util.Vector;

import javax.microedition.media.Control;
import javax.microedition.media.MediaException;
import javax.microedition.media.Player;
import javax.microedition.media.PlayerListener;
import javax.microedition.media.TimeBase;
import javax.microedition.media.control.ToneControl;
import javax.microedition.media.control.VolumeControl;

public final class SilentPlayer implements Player {

    private final String type;
    private final Vector listeners = new Vector();
    private int state = UNREALIZED;
    private int loops = 1;
    private long time;              // microseconds, while not started
    private long startedAt;         // milliseconds, while started
    private TimeBase timeBase;
    private Volume volume;
    private Tone tone;

    public SilentPlayer(String contentType) {
        this.type = contentType;
    }

    public synchronized void realize() throws MediaException {
        checkOpen();
        if (state == UNREALIZED) {
            state = REALIZED;
        }
    }

    public synchronized void prefetch() throws MediaException {
        checkOpen();
        realize();
        if (state == REALIZED) {
            state = PREFETCHED;
        }
    }

    public synchronized void start() throws MediaException {
        checkOpen();
        prefetch();
        if (state == STARTED) {
            return;
        }
        state = STARTED;
        startedAt = System.currentTimeMillis();
        post(PlayerListener.STARTED, new Long(time));
    }

    public synchronized void stop() throws MediaException {
        checkOpen();
        if (state != STARTED) {
            return;
        }
        time = now();
        state = PREFETCHED;
        post(PlayerListener.STOPPED, new Long(time));
    }

    public synchronized void deallocate() {
        checkOpen();
        if (state == STARTED) {
            time = now();
            state = PREFETCHED;
            post(PlayerListener.STOPPED, new Long(time));
        }
        if (state == PREFETCHED) {
            state = REALIZED;
        }
    }

    public synchronized void close() {
        if (state == CLOSED) {
            return;
        }
        state = CLOSED;
        post(PlayerListener.CLOSED, null);
    }

    public synchronized int getState() {
        return state;
    }

    public synchronized void setLoopCount(int count) {
        checkOpen();
        if (state == STARTED) {
            throw new IllegalStateException("started");
        }
        if (count == 0) {
            throw new IllegalArgumentException("loop count 0");
        }
        loops = count;
    }

    public synchronized long getDuration() {
        checkOpen();
        return TIME_UNKNOWN;
    }

    public synchronized long setMediaTime(long now) throws MediaException {
        checkOpen();
        if (state == UNREALIZED) {
            throw new IllegalStateException("unrealized");
        }
        time = now < 0 ? 0 : now;
        startedAt = System.currentTimeMillis();
        return time;
    }

    public synchronized long getMediaTime() {
        checkOpen();
        return now();
    }

    public synchronized String getContentType() {
        checkOpen();
        if (state == UNREALIZED) {
            throw new IllegalStateException("unrealized");
        }
        return type != null ? type : "audio/x-wav";
    }

    public synchronized void addPlayerListener(PlayerListener listener) {
        checkOpen();
        if (listener != null && !listeners.contains(listener)) {
            listeners.addElement(listener);
        }
    }

    public synchronized void removePlayerListener(PlayerListener listener) {
        checkOpen();
        listeners.removeElement(listener);
    }

    public synchronized void setTimeBase(TimeBase master) throws MediaException {
        checkOpen();
        if (state == UNREALIZED) {
            throw new IllegalStateException("unrealized");
        }
        if (state == STARTED) {
            throw new IllegalStateException("started");
        }
        timeBase = master;
    }

    public synchronized TimeBase getTimeBase() {
        checkOpen();
        if (state == UNREALIZED) {
            throw new IllegalStateException("unrealized");
        }
        return timeBase != null ? timeBase : javax.microedition.media.Manager.getSystemTimeBase();
    }

    public synchronized Control[] getControls() {
        checkRealized();
        return new Control[] { volume(), tone() };
    }

    public synchronized Control getControl(String controlType) {
        checkRealized();
        if (controlType == null) {
            throw new IllegalArgumentException();
        }
        String name = controlType;
        if (name.startsWith("javax.microedition.media.control.")) {
            name = name.substring("javax.microedition.media.control.".length());
        }
        if (name.equals("VolumeControl")) {
            return volume();
        }
        if (name.equals("ToneControl")) {
            return tone();
        }
        return null;
    }

    // ---- the rest ----

    private long now() {
        if (state == STARTED) {
            return time + (System.currentTimeMillis() - startedAt) * 1000L;
        }
        return time;
    }

    private void checkOpen() {
        if (state == CLOSED) {
            throw new IllegalStateException("closed");
        }
    }

    private void checkRealized() {
        checkOpen();
        if (state == UNREALIZED) {
            throw new IllegalStateException("unrealized");
        }
    }

    private Volume volume() {
        if (volume == null) {
            volume = new Volume();
        }
        return volume;
    }

    private Tone tone() {
        if (tone == null) {
            tone = new Tone();
        }
        return tone;
    }

    private void post(String event, Object data) {
        if (listeners.isEmpty()) {
            return;
        }
        PlayerListener[] to = new PlayerListener[listeners.size()];
        listeners.copyInto(to);
        Events.post(this, to, event, data);
    }

    private final class Volume implements VolumeControl {
        private int level = 100;
        private boolean muted;

        public void setMute(boolean mute) {
            synchronized (SilentPlayer.this) {
                if (mute != muted) {
                    muted = mute;
                    post(PlayerListener.VOLUME_CHANGED, this);
                }
            }
        }

        public boolean isMuted() {
            return muted;
        }

        public int setLevel(int l) {
            synchronized (SilentPlayer.this) {
                int n = l < 0 ? 0 : (l > 100 ? 100 : l);
                if (n != level) {
                    level = n;
                    post(PlayerListener.VOLUME_CHANGED, this);
                }
                return level;
            }
        }

        public int getLevel() {
            return level;
        }
    }

    private static final class Tone implements ToneControl {
        public void setSequence(byte[] sequence) {
            if (sequence == null) {
                throw new IllegalArgumentException("null sequence");
            }
        }
    }

    /** the listeners' thread: one for all players, started with the first event */
    private static final class Events implements Runnable {
        private static final Vector queue = new Vector();
        private static Thread thread;

        static void post(Player p, PlayerListener[] to, String event, Object data) {
            synchronized (queue) {
                queue.addElement(new Object[] { p, to, event, data });
                if (thread == null) {
                    thread = new Thread(new Events());
                    thread.start();
                }
                queue.notify();
            }
        }

        public void run() {
            for (;;) {
                Object[] e;
                synchronized (queue) {
                    while (queue.isEmpty()) {
                        try {
                            queue.wait();
                        } catch (InterruptedException ie) {
                            // go on
                        }
                    }
                    e = (Object[]) queue.elementAt(0);
                    queue.removeElementAt(0);
                }
                PlayerListener[] to = (PlayerListener[]) e[1];
                for (int i = 0; i < to.length; i++) {
                    try {
                        to[i].playerUpdate((Player) e[0], (String) e[2], e[3]);
                    } catch (Throwable t) {
                        // a listener's own error does not stop the others
                    }
                }
            }
        }
    }
}
