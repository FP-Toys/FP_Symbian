#!/bin/sh
# run.sh -- boot a board's ROM on QEMU Syborg, type `dir` into ESHELL, save the screen and the serial output.
#   sh build/run.sh <board> [ram MB] [c drive image]
#   defaults: ram 128 (as symbian-2010's run-syborg), c drive = build/out/<board>/c_drive.img
# Runs in WSL or on the Mac (colima), needs vsyscall=emulate (README, section 6). Output in build/out/<board>/run-<ram>mb/:
#   fb.png (the screen), serial.log, qemu-monitor.log
# Same as symbian-2010's boot.sh + run-syborg, except that the RAM size is a parameter (run-syborg has -m 128).
set -eu
BOARD=${1:?usage: sh build/run.sh <board> [ram MB] [c drive image]}
MEM=${2:-128}
HERE=$(cd "$(dirname "$0")" && pwd)
FPSYM_VOL=${FPSYM_VOL:-/Volumes/FPSym}
[ "$(uname)" = Darwin ] && DEFROOT=$FPSYM_VOL || DEFROOT=$HOME
S2010=${S2010:-$DEFROOT/symbian-2010}
OUT="$HERE/out/$BOARD"
CDRIVE=${3:-$OUT/c_drive.img}
SECS=${SECS:-90}; DELAY=${DELAY:-55}
QEMU_IMAGE=${QEMU_IMAGE:-ghcr.io/phorepoc/qemu-syborg@sha256:393ae84c9b0302a381acb3f9c03078767d5db4c8147b30dd2af30a2c44f39cb8}
BUILD_IMAGE=${BUILD_IMAGE:-ghcr.io/phorepoc/base@sha256:65ea2d646a312c0e42a95bf5b960ec77d903fc560472c810512f2692d3add4c5}
[ -f "$OUT/minigui.rom" ] || { echo "$OUT/minigui.rom is missing: run build/build.sh $BOARD" >&2; exit 1; }
[ -f "$CDRIVE" ] || { echo "no C: drive image $CDRIVE" >&2; exit 1; }
R="$OUT/run-${MEM}mb"
rm -rf "$R"; mkdir -p "$R"
cp "$OUT/minigui.rom" "$R/minigui.rom"
cp "$CDRIVE" "$R/c_drive.img"
echo "boot $BOARD with ${MEM}MB, C: = $(basename "$CDRIVE") ($(wc -c < "$CDRIVE") bytes), ${SECS}s, dir after ${DELAY}s"
# the QEMU monitor is the container's stdin: sendkey types into the emulated keyboard
# TYPE: the QEMU key names typed into ESHELL after DELAY (default: dir, Enter), e.g. TYPE="h e l l o c o n e ret"
TYPE=${TYPE:-d i r ret}
{ sleep "$DELAY"
  for k in $TYPE; do echo "sendkey $k"; sleep 0.5; done
  sleep $((SECS - DELAY - 3))
} | docker run --rm --platform linux/amd64 -i --user "$(id -u):$(id -g)" -v "$R:/work" -v "$HERE:/fpsym:ro" \
	-e MEM="$MEM" -e SECS="$SECS" "$QEMU_IMAGE" bash /fpsym/run-in-qemu.sh > "$R/qemu-monitor.log" 2>&1 || true
[ -s "$R/fb.ppm" ] || { echo "no framebuffer dump: see $R/qemu-monitor.log" >&2; exit 1; }
docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "$R:/r" -v "$S2010/tools:/tools:ro" "$BUILD_IMAGE" \
	python3 /tools/ppm2png.py /r/fb.ppm /r/fb.png
rm -f "$R/fb.ppm" "$R/minigui.rom" "$R/c_drive.img"
echo "$R/fb.png"
tail -3 "$R/serial.log"
