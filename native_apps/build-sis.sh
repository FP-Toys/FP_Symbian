#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# build-sis.sh -- build SIS packages for native_apps, using mksis.py and the build output.
#
# After a full ROM build (sh build/build.sh syborg64), the emitter output is in the Docker volume.
# This script takes already-compiled .exe and .rsc files from out/ and packages each app.
#
#   sh native_apps/build-sis.sh <build-out-dir>
#       build-out-dir: the path where compiled .exe and .rsc live (e.g. build/out/syborg64-ui)
#
# Each app's directory must have a <name>.pkg that lists:
#   UID=0xE0FB0060
#   NAME=Explorer
#   EXE=fpexplorer.exe
#   REG=fpexplorer_reg.rsc
set -eu
OUTDIR=${1:?usage: sh build-sis.sh <build-out-dir>}
HERE=$(cd "$(dirname "$0")" && pwd)
MKSIS="$HERE/../build/tools/mksis.py"
[ -f "$MKSIS" ] || { echo "mksis.py not found at $MKSIS" >&2; exit 1; }

find "$HERE" -name "*.pkg" -print | while read pkg; do
    dir=$(dirname "$pkg")
    # read, not sourced: UID is a read-only shell variable (the user's id)
    UID_=$(sed -n 's/^UID=//p' "$pkg"); NAME=$(sed -n 's/^NAME=//p' "$pkg")
    EXE=$(sed -n 's/^EXE=//p' "$pkg"); REG=$(sed -n 's/^REG=//p' "$pkg")
    exe="$OUTDIR/$EXE"
    reg="$OUTDIR/${REG:-${EXE%.exe}_reg.rsc}"
    out="$dir/${EXE%.exe}.sis"
    if [ ! -f "$exe" ]; then
        echo "SKIP $NAME: $exe not found"
        continue
    fi
    args="--uid $UID_ --name '$NAME' --vendor FP_Symbian --version 1.0.0"
    args="$args --file '$exe=!:\\sys\\bin\\$EXE'"
    if [ -f "$reg" ]; then
        args="$args --file '$reg=!:\\private\\10003a3f\\import\\apps\\${REG:-${EXE%.exe}_reg.rsc}'"
    fi
    eval python3 "$MKSIS" $args --out "$out"
    echo "OK $NAME -> $out"
done
