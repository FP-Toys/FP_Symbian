/*
 * FP_Symbian (2026). GPL-2.0-only. A test MIDlet for keys held down (java/phehost-patch.py): a GameCanvas with a
 * square that moves while an arrow is held (getKeyStates, polled 25 times a second), as a game's loop does. It shows
 * the key state bits and the square's place, and prints them ("[FPG]" lines) when they change. Right soft key: exit.
 */
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.game.GameCanvas;
import javax.microedition.midlet.MIDlet;

public class FpGameTest extends MIDlet {

    private Board board;

    protected void startApp() {
        if (board == null) {
            board = new Board();
            Display.getDisplay(this).setCurrent(board);
            new Thread(board).start();
        }
    }

    protected void pauseApp() {
    }

    protected void destroyApp(boolean unconditional) {
        if (board != null) {
            board.running = false;
        }
    }

    private final class Board extends GameCanvas implements Runnable {
        volatile boolean running = true;
        private int x = 100, y = 140, lastKeys = -1, frames;

        Board() {
            super(true);
            setFullScreenMode(true);
        }

        public void run() {
            Graphics g = getGraphics();
            while (running) {
                int k = getKeyStates();
                if ((k & LEFT_PRESSED) != 0) x -= 3;
                if ((k & RIGHT_PRESSED) != 0) x += 3;
                if ((k & UP_PRESSED) != 0) y -= 3;
                if ((k & DOWN_PRESSED) != 0) y += 3;
                x = Math.max(0, Math.min(getWidth() - 20, x));
                y = Math.max(20, Math.min(getHeight() - 20, y));
                if (k != lastKeys) {
                    System.out.println("[FPG] keys " + k + " at " + x + "," + y + " frame " + frames);
                    lastKeys = k;
                }
                g.setColor(0x203010);
                g.fillRect(0, 0, getWidth(), getHeight());
                g.setColor(0x80FF40);
                g.fillRect(x, y, 20, 20);
                g.setColor(0xFFFFFF);
                g.drawString("keys " + k + "  at " + x + "," + y, 4, 2, Graphics.TOP | Graphics.LEFT);
                flushGraphics();
                frames++;
                try {
                    Thread.sleep(40);
                } catch (InterruptedException e) {
                    // go on
                }
            }
        }

        protected void keyPressed(int k) {
            System.out.println("[FPG] pressed " + k);
            if (k == -7) {
                running = false;
                notifyDestroyed();
            }
        }

        protected void keyReleased(int k) {
            System.out.println("[FPG] released " + k);
        }
    }
}
