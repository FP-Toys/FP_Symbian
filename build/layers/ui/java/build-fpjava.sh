#!/usr/bin/env bash
# FP_Symbian (2026). EPL-1.0. The Java runtime for ARM (docs/j2me.md), on a board's build volume after a full build:
#   docker run --rm -i --platform linux/amd64 -v "$PWD/build:/fpsym:ro" -v /Volumes/FPSym/fpsym-src:/uisrc:ro \
#     -v /Volumes/FPSym/symbian-2010:/work:ro -v fpsymbian-<board>-ui:/build -v /Volumes/FPSym/jrt:/build/jrt -w /build \
#     65ea2d646a31 bash -s < build/layers/ui/java/build-fpjava.sh
# the Java runtime (apps/fpjava) on the emulator volume: Phorepoc's generated mmp made ours, compiled for ARM
set -u
cd /build
. /build/board/board.env
export QB PSL
rm -rf src/fpsym.apps && mkdir -p src/fpsym.apps && cp -r /fpsym/layers/ui/apps/. src/fpsym.apps/
sed -n "/<<'PYARC'/,/^PYARC\$/p" /fpsym/layers/ui/apply.sh | sed '1d;$d' > /tmp/arc.py
grep -q 'comp.get("archives"' emitter/build_mmp.py || python3 /tmp/arc.py emitter/build_mmp.py
# phehost as Phorepoc has it, then our changes (keys held down, End closes cleanly: phehost-patch.py)
rm -rf /build/jrt/phejrt/javacall/phehost && cp -r /build/jrt/src-phejrt/javacall/phehost /build/jrt/phejrt/javacall/
python3 /fpsym/layers/ui/java/phehost-patch.py /build/jrt/phejrt/javacall/phehost || exit 1
# and in phoneME's CLDC VM: NULL passed for a va_list (cldc-patch.py, 2026-12-02)
python3 /fpsym/layers/ui/java/cldc-patch.py /build/jrt || exit 1
# and Hebrew in MIDlets: the letters in phoneME's bitmap font, strings in display order (midp-hebrew.py, 2026-12-03)
python3 /fpsym/layers/ui/java/midp-hebrew.py /build/jrt || exit 1
# and the system's colours in place of the skin's blue and yellow (skin-patch.py, 2026-12-03)
python3 /fpsym/layers/ui/java/skin-patch.py /build/jrt || exit 1
python3 src/fpsym.apps/fpjava/mkmmp.py /build/jrt/j3/group/phemidp.mmp /build/src/fpsym.apps/fpjava /build/jrt/j3/group/fpjava.mmp
cp /fpsym/layers/ui/components_ui.py emitter/components_ui.py
cat >> emitter/components_ui.py <<'PYC'

# TEST (mbjava.sh): the Java runtime, from the host build in /build/jrt
COMPONENTS["fpjava"] = dict(mmp="/build/jrt/j3/group/fpjava.mmp", rom="fpjava.exe", c_sources=True, allow_wsd=True,
    archives=["/opt/arm-gnu/arm-none-eabi/lib/thumb/nofp/libc.a", "/opt/arm-gnu/arm-none-eabi/lib/thumb/nofp/libm.a"],
    flags=["-include", "/build/jrt/j3/include/phemidp_x32.h", "-DMSW_FIRST_FOR_DOUBLE=0", "-D__SOFTFP=", "-fpermissive",
           "-fno-strict-aliasing", "-fno-delete-null-pointer-checks", "-fno-lifetime-dse", "-fno-gnu-keywords",
           "-fno-operator-names", "-w"])
PYC
rm -f emitter/fpjava.exe
MMP_JOBS=${MMP_JOBS:-3} timeout 3000 python3 -u emitter/build_mmp.py fpjava > out/log/e-fpjava.log 2>&1; echo "build_mmp exit $?"
grep -cE "COMPILE FAIL" out/log/e-fpjava.log
grep -E "^===|COMPILE FAIL|TUs failed|link stubs|exports|wrote|Error|error:" out/log/e-fpjava.log | cut -c1-220 | head -60
grep -E "stub:" out/log/e-fpjava.log | head -80
