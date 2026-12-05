#!/usr/bin/env bash
# FP_Symbian (2026). EPL-1.0. X-plore (apps/xplore/xplore.mmp) on a board's build volume, after a full build, like
# java/build-fpjava.sh; java/rom-fpjava.sh then makes the ROM with it. From the repository's top:
#   git clone https://github.com/mice777/X-plore-Symbian.git /Volumes/FPSym/xplore/src     (Apache-2.0; once;
#     built and tested at commit e0e82cf367fe8b33e75c1a897afbd8037d18a6d0, 2026-11-30)
#   docker run --rm -i --platform linux/amd64 -v "$PWD/build:/fpsym:ro" -v /Volumes/FPSym/fpsym-src:/uisrc:ro \
#     -v /Volumes/FPSym/symbian-2010:/work:ro -v fpsymbian-<board>-ui:/build -v /Volumes/FPSym/xplore/src:/xplore:ro \
#     65ea2d646a31 bash -s < build/layers/ui/apps/xplore/build-xplore.sh
# xplore-prep.py copies the source into the volume with its #include lines fixed and xplore-fpsym.patch applied.
set -u
# Not in the ROM: the user's decision for v0.2 (2026-12-01), and again on 2026-12-02 ("take it out and do not put it
# back"). This script registers X-plore in the volume's components_ui.py, and the next ROM would carry it
if [ "${XPLORE_OK:-0}" != 1 ]; then
	echo "build-xplore: X-plore is out of the ROM (the user's decision); XPLORE_OK=1 only if the user asks for it" >&2
	exit 1
fi
cd /build
. /build/board/board.env
export QB PSL
mkdir -p src/fpsym.apps && cp -r /fpsym/layers/ui/apps/xplore src/fpsym.apps/
python3 /fpsym/layers/ui/apps/xplore/xplore-prep.py /xplore src/fpsym.apps/xplore/src /build/.epoc32/include || exit 1
grep -q 'COMPONENTS\["xplore"\]' emitter/components_ui.py || cat >> emitter/components_ui.py <<'PYC'

# X-plore (build-xplore.sh): its source at /xplore, prepared into src/fpsym.apps/xplore/src
COMPONENTS["xplore"] = dict(mmp="fpsym.apps/xplore/xplore.mmp", rom="Xplore.exe",
    flags=["-D__SOFTFP=", "-fpermissive", "-w", "-fno-strict-aliasing", "-fno-delete-null-pointer-checks"])
PYC
MMP_JOBS=${MMP_JOBS:-4} timeout 2400 python3 -u emitter/build_mmp.py xplore > out/log/e-xplore.log 2>&1; echo "build_mmp xplore exit $?"
grep -E "COMPILE FAIL|link stubs|stub:|wrote" out/log/e-xplore.log | cut -c1-200 | head -20
# its resource pack (icons, English), for the ROM step: z:\private\a000b86e\Explorer\Data.dta
mkdir -p /build/.xplore && cp /xplore/LcgApps/Explorer/Data.dta /build/.xplore/Data.dta
echo "build-xplore: ok"
