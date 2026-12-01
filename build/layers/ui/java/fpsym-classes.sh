#!/usr/bin/env bash
# FP_Symbian (2026). EPL-1.0 (this script); what it adds to phoneME is GPL-2.0 (java/classes, and the small changes
# below). The Java classes MIDlet games need beyond MIDP 2.1 (docs/j2me.md, "משחקי MIDlet"), put into the phoneME
# tree before its MIDP build (j3-gen.sh G3), so they are romized into fpjava.exe with the rest of MIDP:
#   * javax.microedition.media: our Manager (in place of the media subset's, whose createPlayer always throws) and
#     com.sun.mmedia.SilentPlayer; JSR-135's TimeBase, javax.microedition.media.protocol and the control interfaces;
#     Player gains JSR-135's setTimeBase/getTimeBase
#   * com.nokia.mid.ui (FullCanvas, DirectUtils, DirectGraphics, DeviceControl) and com.nokia.mid.sound
#   * GraphicsAccess.getGraphicsImage (Graphics' target image, for DirectGraphics.getPixels): an accessor in
#     Graphics, the interface method, and GraphicsAccessImpl's
# Usage, in the host container: fpsym-classes.sh <phoneME tree> <java/classes>. Each file it changes is kept first as
# <file>.fpsym-orig and changed from that copy, so a second run gives the same tree.
set -eu
PM=$1; CL=$2
M=$PM/midp/src
DST=$M/media/fpsym/classes
rm -rf "$M/media/fpsym"; mkdir -p "$DST"
cp -r "$CL"/. "$DST"/
orig() { [ -f "$1.fpsym-orig" ] || cp "$1" "$1.fpsym-orig"; cp "$1.fpsym-orig" "$1"; }

LIB=$M/media/lib.gmk
GR_N=$M/lowlevelui/graphics_api/gxapi_native/classes/javax/microedition/lcdui/Graphics.java
GR_G=$M/lowlevelui/graphics_api/gxapi_gci/classes/javax/microedition/lcdui/Graphics.java
GA=$M/highlevelui/lcdui/reference/classes/com/sun/midp/lcdui/GraphicsAccess.jpp
GAI=$M/highlevelui/lcdui/reference/classes/javax/microedition/lcdui/GraphicsAccessImpl.jpp
PL=$M/media/reference/classes/javax/microedition/media/Player.java
for f in "$LIB" "$GR_N" "$GR_G" "$GA" "$GAI" "$PL"; do orig "$f"; done

python3 - "$LIB" "$DST" "$GR_N" "$GR_G" "$GA" "$GAI" "$PL" <<'PY'
import os, sys
lib, dst, gr_n, gr_g, ga, gai, pl = sys.argv[1:]

def edit(path, old, new, count=1):
    t = open(path).read()
    assert t.count(old) == count, (path, old, t.count(old))
    open(path, "w").write(t.replace(old, new))

# the media subsystem's list: our Manager in place of its own, then our other files
files = sorted(os.path.relpath(os.path.join(r, f), dst) for r, _, fs in os.walk(dst) for f in fs if f.endswith(".java"))
ref = "$(SUBSYSTEM_DIR)/media/reference/classes/javax/microedition/media/Manager.java"
edit(lib, ref, "$(SUBSYSTEM_DIR)/media/fpsym/classes/javax/microedition/media/Manager.java")
add = "\n# FP_Symbian (java/fpsym-classes.sh): MIDlet games' classes beyond MIDP 2.1\nSUBSYSTEM_MEDIA_JAVA_FILES += \\\n"
add += " \\\n".join("     $(SUBSYSTEM_DIR)/media/fpsym/classes/" + f for f in files if not f.endswith("media/Manager.java"))
open(lib, "a").write(add + "\n")
print("fpsym-classes: %d files, %d in the media list" % (len(files), len(files) - 1))

# Graphics: its target image (null for the screen)
acc = ("    private Image img;\n\n"
       "    /** FP_Symbian: the Image this Graphics draws on, null for the screen (GraphicsAccess.getGraphicsImage) */\n"
       "    Image fpsymImage() {\n        return img;\n    }\n")
for g in (gr_n, gr_g):
    edit(g, "    private Image img;\n", acc)
# GraphicsAccess: the method, before the interface's end
t = open(ga).read().rstrip()
assert t.endswith("}"), ga
t = t[:-1] + ("\n    /** FP_Symbian: the Image a Graphics draws on, or null (the screen's) */\n"
              "    public Image getGraphicsImage(Graphics g);\n}\n")
open(ga, "w").write(t)
edit(gai, "    public void setGraphicsCreator(Graphics g, Object creator) {\n",
     "    /** FP_Symbian: the Image a Graphics draws on, or null (the screen's) */\n"
     "    public Image getGraphicsImage(Graphics g) {\n        return g.fpsymImage();\n    }\n\n"
     "    public void setGraphicsCreator(Graphics g, Object creator) {\n")
# Player: JSR-135's time base
t = open(pl).read().rstrip()
assert t.endswith("}"), pl
t = t[:-1] + ("\n    // FP_Symbian: JSR-135's time base (com.sun.mmedia.SilentPlayer)\n"
              "    void setTimeBase(TimeBase master) throws MediaException;\n\n"
              "    TimeBase getTimeBase();\n}\n")
open(pl, "w").write(t)
print("fpsym-classes: Graphics, GraphicsAccess(Impl), Player changed")
PY
