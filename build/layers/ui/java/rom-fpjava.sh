#!/usr/bin/env bash
# FP_Symbian (2026). EPL-1.0. TEST: the rom step with the Java runtime (fpjava.exe) and its data (z:\phejava);
# the same docker run as build-fpjava.sh, plus -v "$PWD/build/out/<board>-ui:/out"
# TEST ROM with the Java runtime: z:\phejava\hello.jar and z:\phejava\cfg\*. Since 2026-11-30 (MIDlet games) fpjava
# is not started at boot: fphome's menu starts each installed MIDlet (a line "!fpjava" an older run left is removed)
set -u
cd /build
. /build/board/board.env
export QB PSL
python3 - kernel/build_rom.sh <<'PY'
import sys, os
p = sys.argv[1]; t = open(p).read()
if "phejava" not in t:
    old = "    --data 'Private\\10202be9\\10272618.txt=toolchain/shims_ui/10272618.txt' \\\n"
    assert t.count(old) == 1
    add = "    --data 'phejava\\hello.jar=/build/jrt/j3/data/hello.jar' \\\n"
    for f in sorted(n for n in os.listdir("/build/jrt/j3/data/cfg") if not n.endswith(".orig")):   # skin-patch.py keeps the originals
        add += f"    --data 'phejava\\cfg\\{f}=/build/jrt/j3/data/cfg/{f}' \\\n"
    t = t.replace(old, old + add)
    open(p, "w").write(t)
# the menu's names (2026-12-08): menu/matrixmenudata.xml, which build_rom.sh reads from /fpsym as it is now, names our
# applications by entities whose text is in menu/matrixmenudata_01.dtd and _57.dtd. apply.sh adds them, but only a full
# build runs it: a volume made before them showed the menu's tiles as "&fp_menu_...;". Here for every ROM
import re
dtd_lines = "".join(f"    --data 'private\\200113dd\\content\\{l}\\matrixmenudata.dtd=/fpsym/layers/ui/menu/matrixmenudata_{l}.dtd' \\\n"
                    for l in ("01", "57"))
if dtd_lines not in t:
    t = re.sub(r"    --data 'private\\200113dd\\content\\\d+\\matrixmenudata\.dtd=[^']*' \\\n", "", t)
    xml = "    --data 'private\\200113dd\\content\\matrixmenudata.xml="
    assert t.count(xml) == 1
    t = t.replace(xml, dtd_lines + xml)
    open(p, "w").write(t)
print("build_rom.sh menu DTD lines:", t.count("matrixmenudata_"))
# X-plore is not in the ROM since 2026-12-01 (the user's list for v0.2): its resource pack is not added either
print("build_rom.sh phejava lines:", t.count("phejava"))
PY
B=toolchain/shims_ui/bootui.txt
sed -i '/^!fpjava$/d' $B
grep -n "fphome\|fpjava" $B
# the Hebrew resources (.r57 beside each .rsc) from the translation table, i18n/hebrew.xlsx (i18n/fpi18n.py)
python3 /fpsym/layers/ui/i18n/fpi18n.py build /fpsym/layers/ui/i18n/hebrew.xlsx
bash kernel/build_rom.sh > out/log/e-rom.log 2>&1 || { tail -20 out/log/e-rom.log; exit 1; }
tail -1 out/log/e-rom.log
grep -ic "fpjava\|phejava" .ekern-build/rombuild.args
rm -rf /out/log
cp -a /build/out/. /out/
cp /build/board/board.env /out/board.env
chown -R "${HOST_UID:-0}:${HOST_GID:-0}" /out 2>/dev/null || true
echo "romjava: ok"
