/*
 * FP_Symbian (2026). GPL-2.0-only. com.nokia.mid.sound.Sound (the Nokia UI API; see
 * com/nokia/mid/ui/FullCanvas.java): a tone, a ringing tone (Nokia's OTT format) or a WAV clip. Silent in
 * FP_Symbian (no sound driver yet), as javax.microedition.media's players are: the states change as Nokia's
 * documentation says, and a sound that plays stays SOUND_PLAYING until stop(), so a game that waits for
 * SOUND_STOPPED to play the next one does not spin. The listener is called in the caller's thread, as on the phones.
 */
package com.nokia.mid.sound;

public class Sound {

    public static final int FORMAT_TONE = 1;
    public static final int FORMAT_WAV = 5;
    public static final int SOUND_PLAYING = 0;
    public static final int SOUND_STOPPED = 1;
    public static final int SOUND_UNINITIALIZED = 3;

    private int state = SOUND_UNINITIALIZED;
    private int gain = 255;
    private SoundListener listener;

    public Sound(byte[] data, int type) {
        init(data, type);
    }

    public Sound(int freq, long duration) {
        init(freq, duration);
    }

    public static int getConcurrentSoundCount(int type) {
        return 1;
    }

    public static int[] getSupportedFormats() {
        return new int[] { FORMAT_TONE, FORMAT_WAV };
    }

    public void init(byte[] data, int type) {
        if (data == null) {
            throw new NullPointerException();
        }
        if (type != FORMAT_TONE && type != FORMAT_WAV) {
            throw new IllegalArgumentException("type " + type);
        }
        set(SOUND_STOPPED);
    }

    public void init(int freq, long duration) {
        if (freq < 0 || duration <= 0) {
            throw new IllegalArgumentException("tone " + freq + ", " + duration);
        }
        set(SOUND_STOPPED);
    }

    public void play(int loop) {
        if (loop < 0 || loop > 255) {
            throw new IllegalArgumentException("loop " + loop);
        }
        if (state == SOUND_UNINITIALIZED) {
            return;
        }
        set(SOUND_PLAYING);
    }

    public void resume() {
        if (state == SOUND_STOPPED) {
            set(SOUND_PLAYING);
        }
    }

    public void stop() {
        if (state == SOUND_PLAYING) {
            set(SOUND_STOPPED);
        }
    }

    public void release() {
        set(SOUND_UNINITIALIZED);
    }

    public int getState() {
        return state;
    }

    public int getGain() {
        return gain;
    }

    public void setGain(int gain) {
        this.gain = gain < 0 ? 0 : (gain > 255 ? 255 : gain);
    }

    public void setSoundListener(SoundListener listener) {
        this.listener = listener;
    }

    private void set(int newState) {
        if (newState == state) {
            return;
        }
        state = newState;
        SoundListener l = listener;
        if (l != null) {
            l.soundStateChanged(this, newState);
        }
    }
}
