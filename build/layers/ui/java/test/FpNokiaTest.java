/*
 * FP_Symbian (2026). GPL-2.0-only. A test MIDlet for the classes MIDlet games need (java/classes): the Nokia UI API
 * (FullCanvas, DirectGraphics, Sound, DeviceControl), a silent MMAPI player, getAppProperty from the suite's
 * attributes and a record store. It draws what it found, and prints it ("[FPT]" lines, to the debug port):
 *   an arrow image four times (none, ROTATE_90, FLIP_HORIZONTAL, FLIP_VERTICAL: right, up, left, right-and-down),
 *   a 4444 gradient (drawPixels short[]), a filled star (fillPolygon), and the results' lines.
 * Keys: each press and release is shown; the right soft key ends it.
 */
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Font;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;
import javax.microedition.media.Manager;
import javax.microedition.media.Player;
import javax.microedition.media.PlayerListener;
import javax.microedition.media.control.VolumeControl;
import javax.microedition.midlet.MIDlet;
import javax.microedition.rms.RecordStore;

import com.nokia.mid.sound.Sound;
import com.nokia.mid.ui.DeviceControl;
import com.nokia.mid.ui.DirectGraphics;
import com.nokia.mid.ui.DirectUtils;
import com.nokia.mid.ui.FullCanvas;

public class FpNokiaTest extends MIDlet {

    private final String[] lines = new String[8];
    private String keys = "keys: -";
    private Image arrow;

    static void log(String s) {
        System.out.println("[FPT] " + s);
    }

    protected void startApp() {
        // an arrow pointing right, 24x16, on transparency
        int[] px = new int[24 * 16];
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 24; x++) {
                boolean shaft = x < 14 && y >= 6 && y < 10;
                boolean head = x >= 14 && Math.abs(y - 8) <= (23 - x);
                px[y * 24 + x] = (shaft || head) ? 0xFFFFD000 : 0x00000000;
            }
        }
        arrow = Image.createRGBImage(px, 24, 16, true);
        lines[0] = "Test-Key=" + getAppProperty("Test-Key") + " v" + getAppProperty("MIDlet-Version");
        lines[1] = player();
        lines[2] = sound();
        lines[3] = rms();
        try {
            DeviceControl.setLights(0, 100);
            DeviceControl.startVibra(50, 100);
            lines[4] = "DeviceControl ok";
        } catch (Throwable t) {
            lines[4] = "DeviceControl " + t;
        }
        for (int i = 0; i < 5; i++) {
            log(lines[i]);
        }
        Display.getDisplay(this).setCurrent(new Screen());
    }

    private String player() {
        try {
            Player p = Manager.createPlayer(new java.io.ByteArrayInputStream(new byte[] { 0x4D, 0x54, 0x68, 0x64 }),
                                             "audio/midi");
            final StringBuffer events = new StringBuffer();
            p.addPlayerListener(new PlayerListener() {
                public void playerUpdate(Player pl, String event, Object data) {
                    events.append(event.charAt(0));
                    log("player event " + event);
                }
            });
            p.realize();
            p.prefetch();
            VolumeControl vc = (VolumeControl) p.getControl("VolumeControl");
            vc.setLevel(60);
            p.setLoopCount(-1);
            p.start();
            int state = p.getState();
            Player tone = Manager.createPlayer(Manager.TONE_DEVICE_LOCATOR);
            tone.realize();
            return "Player " + state + " vol " + vc.getLevel() + " tone " + tone.getState();
        } catch (Throwable t) {
            return "Player " + t;
        }
    }

    private String sound() {
        try {
            Sound s = new Sound(440, 200L);
            s.play(1);
            int playing = s.getState();
            s.stop();
            return "Sound " + playing + "->" + s.getState() + " formats " + Sound.getSupportedFormats().length;
        } catch (Throwable t) {
            return "Sound " + t;
        }
    }

    private String rms() {
        try {
            RecordStore rs = RecordStore.openRecordStore("fpt", true);
            byte[] b = ("run " + (rs.getNumRecords() + 1)).getBytes();
            rs.addRecord(b, 0, b.length);
            String s = "RMS records " + rs.getNumRecords();
            rs.closeRecordStore();
            return s;
        } catch (Throwable t) {
            return "RMS " + t;
        }
    }

    protected void pauseApp() {
    }

    protected void destroyApp(boolean unconditional) {
        log("destroyApp");
    }

    private final class Screen extends FullCanvas {
        protected void paint(Graphics g) {
            int w = getWidth(), h = getHeight();
            g.setColor(0x102040);
            g.fillRect(0, 0, w, h);
            DirectGraphics dg = DirectUtils.getDirectGraphics(g);
            int[] m = { 0, DirectGraphics.ROTATE_90, DirectGraphics.FLIP_HORIZONTAL, DirectGraphics.FLIP_VERTICAL };
            for (int i = 0; i < 4; i++) {
                dg.drawImage(arrow, 10 + i * 34, 8, Graphics.TOP | Graphics.LEFT, m[i]);
            }
            // a 4444 gradient: red to blue, 96x12
            short[] grad = new short[96 * 12];
            for (int y = 0; y < 12; y++) {
                for (int x = 0; x < 96; x++) {
                    int r = 15 - x * 15 / 95, b = x * 15 / 95;
                    grad[y * 96 + x] = (short) (0xF000 | (r << 8) | b);
                }
            }
            dg.drawPixels(grad, false, 0, 96, 10, 40, 96, 12, 0, DirectGraphics.TYPE_USHORT_4444_ARGB);
            // a star
            int[] xs = new int[10], ys = new int[10];
            for (int i = 0; i < 10; i++) {
                int rad = (i % 2 == 0) ? 20 : 8;
                // angles by a table: cos/sin of i*36 degrees, times 1000
                int[] c = { 0, 588, 951, 951, 588, 0, -588, -951, -951, -588 };
                int[] s = { -1000, -809, -309, 309, 809, 1000, 809, 309, -309, -809 };
                xs[i] = 190 + rad * c[i] / 1000;
                ys[i] = 30 + rad * s[i] / 1000;
            }
            dg.fillPolygon(xs, 0, ys, 0, 10, 0xFF40FF40);
            g.setColor(0xFFFFFF);
            Font f = Font.getFont(Font.FACE_SYSTEM, Font.STYLE_PLAIN, Font.SIZE_SMALL);
            g.setFont(f);
            int y = 60;
            for (int i = 0; i < lines.length; i++) {
                if (lines[i] != null) {
                    g.drawString(lines[i], 4, y, Graphics.TOP | Graphics.LEFT);
                    y += f.getHeight() + 2;
                }
            }
            g.setColor(0xFFD000);
            g.drawString(keys, 4, y + 4, Graphics.TOP | Graphics.LEFT);
            g.drawString("pixel format " + dg.getNativePixelFormat(), 4, h - 2 * f.getHeight() - 4,
                         Graphics.TOP | Graphics.LEFT);
            g.drawString("right soft key: exit", 4, h - f.getHeight() - 2, Graphics.TOP | Graphics.LEFT);
        }

        protected void keyPressed(int k) {
            keys = "pressed " + k + " (" + getGameAction(k) + ")";
            log(keys);
            repaint();
            if (k == FullCanvas.KEY_SOFTKEY2) {
                notifyDestroyed();
            }
        }

        protected void keyReleased(int k) {
            keys = keys + ", released " + k;
            log("released " + k);
            repaint();
        }

        protected void keyRepeated(int k) {
            log("repeated " + k);
        }
    }
}
