#!/bin/bash
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# run_symboot.sh : FP_Symbian on the Nokia 215 4G (TA-1618), from a Mac.
# The Mac equivalent of probes/run/run_symboot.bat: loads t117_fdl1.bin and probes/symboot/symboot.bin with
# spdtool (SPD-download/fp_loader_mac), then serves probes/run/workdir (ums9117.rom, keymap.bin, pinmap.bin)
# and writes the phone's log to probes/symboot/log.txt.
#
# Usage: mac/run_symboot.sh [rom]      rom: an image to copy to probes/run/workdir/ums9117.rom first
#                                       (e.g. roms/ums9117-v0.5-keys.rom). Without it, the existing one is used.
# The ROM must come from the same commit as probes/symboot/symboot.bin (see roms/README.md).
# Afterwards take out the USB cable and the battery before the next run.
set -euo pipefail
cd "$(dirname "$0")/.."

SPDTOOL="${SPDTOOL:-$HOME/Desktop/SPD-download/.build/release/spdtool}"
if [ ! -x "$SPDTOOL" ]; then
  echo "חסר spdtool: בונים אותו עם"
  echo "  cd ~/Desktop/SPD-download && swift build -c release --product spdtool"
  exit 1
fi

WORKDIR=probes/run/workdir
if [ $# -ge 1 ]; then
  cp "$1" "$WORKDIR/ums9117.rom"
  echo "ROM: $1"
fi
if [ ! -f "$WORKDIR/ums9117.rom" ]; then
  echo "חסר $WORKDIR/ums9117.rom: מריצים עם ROM, למשל  mac/run_symboot.sh roms/ums9117-v0.5-keys.rom"
  exit 1
fi
# the computer's time into the image, for fptime to set at start (build/tools/settime.py; an image without the
# placeholder, as v0.0.2 and before, is left alone)
python3 build/tools/settime.py "$WORKDIR/ums9117.rom"
# ... and again every 2 seconds while the phone is awaited: the loader reads the image only once the phone is connected
# (2026-11-30: the time was set before the wait, and the clock lagged by the wait, the transfer and the boot). Each
# refresh writes a new file and renames it (settime.py), so a read in progress keeps the whole earlier image
( while sleep 2; do python3 build/tools/settime.py "$WORKDIR/ums9117.rom" > /dev/null 2>&1 || break; done ) &
TIMELOOP=$!
trap 'kill $TIMELOOP 2>/dev/null' EXIT

echo "ממתין לטלפון... הוצא והחזר סוללה, החזק * וחבר את הכבל"
# every line with the Mac's time (ms): how long a step on the phone takes (2026-12-03: a jar's loading)
"$SPDTOOL" run --fdl1 probes/run/t117_fdl1.bin --exec-dist 0x314d \
  --app probes/symboot/symboot.bin --workdir "$WORKDIR" --wait 300 \
  -- --bright 50 --rotate 0 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 symboot \
  2>&1 | perl -MTime::HiRes=time -MPOSIX=strftime -ne '$|=1; my $t=time; printf "%s.%03d %s", strftime("%H:%M:%S",localtime $t), ($t-int $t)*1000, $_' \
  | tee probes/symboot/log.txt
