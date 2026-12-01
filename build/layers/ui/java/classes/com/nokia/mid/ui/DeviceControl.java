/*
 * FP_Symbian (2026). GPL-2.0-only. com.nokia.mid.ui.DeviceControl (the Nokia UI API; see FullCanvas.java): the
 * lights and the vibration motor. FP_Symbian drives neither from Java yet: the calls check their arguments and
 * return.
 */
package com.nokia.mid.ui;

public class DeviceControl {

    private DeviceControl() {
    }

    public static void setLights(int num, int level) {
        if (level < 0 || level > 100) {
            throw new IllegalArgumentException("level " + level);
        }
    }

    public static void flashLights(long duration) {
        if (duration < 0) {
            throw new IllegalArgumentException("duration " + duration);
        }
    }

    public static void startVibra(int freq, long duration) {
        if (freq < 0 || freq > 100 || duration < 0) {
            throw new IllegalArgumentException("vibra " + freq + ", " + duration);
        }
    }

    public static void stopVibra() {
    }
}
