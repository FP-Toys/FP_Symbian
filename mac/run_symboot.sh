#!/bin/bash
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

echo "ממתין לטלפון... הוצא והחזר סוללה, החזק * וחבר את הכבל"
"$SPDTOOL" run --fdl1 probes/run/t117_fdl1.bin --exec-dist 0x314d \
  --app probes/symboot/symboot.bin --workdir "$WORKDIR" --wait 300 \
  -- --bright 50 --rotate 0 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 symboot \
  2>&1 | tee probes/symboot/log.txt
