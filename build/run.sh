#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# run.sh -- boot a board's ROM on QEMU Syborg, type `dir` into ESHELL, save the screen and the serial output.
#   sh build/run.sh <board> [ram MB] [c drive image]
#   defaults: ram 128 (as symbian-2010's run-syborg), c drive = build/out/<board>/c_drive.img
# Runs in WSL or on the Mac (colima), needs vsyscall=emulate (README, section 6). Output in build/out/<board>/run-<ram>mb/:
#   fb.png (the screen), serial.log, qemu-monitor.log
# Same as symbian-2010's boot.sh + run-syborg, except that the RAM size is a parameter (run-syborg has -m 128).
set -eu
BOARD=${1:?usage: sh build/run.sh <board> [ram MB] [c drive image]}
HERE=$(cd "$(dirname "$0")" && pwd)
# SCENARIO=<name>: build/scenarios/<name>.type holds the keys (the TYPE tokens below, over any number of lines, '#'
# starts a comment) and defaults as NAME=value lines (SECS, DELAY, MEM, CDRIVE, relative to the repo root). Variables
# set in the environment and the command line's arguments win over the file's (2026-12-01)
SC_MEM=128; SC_CDRIVE=""
if [ -n "${SCENARIO:-}" ]; then
	SCF="$HERE/scenarios/$SCENARIO.type"
	[ -f "$SCF" ] || { echo "no scenario $SCF" >&2; exit 1; }
	SC_TYPE=""
	while IFS= read -r line || [ -n "$line" ]; do
		line=${line%%#*}
		case "$line" in
		SECS=*) SECS=${SECS:-${line#SECS=}} ;;
		DELAY=*) DELAY=${DELAY:-${line#DELAY=}} ;;
		MEM=*) SC_MEM=${line#MEM=} ;;
		CDRIVE=*) SC_CDRIVE="$HERE/../${line#CDRIVE=}" ;;
		*) SC_TYPE="$SC_TYPE $line" ;;
		esac
	done < "$SCF"
	TYPE=${TYPE:-$(echo $SC_TYPE)}
	echo "scenario $SCENARIO"
fi
MEM=${2:-$SC_MEM}
FPSYM_VOL=${FPSYM_VOL:-/Volumes/FPSym}
[ "$(uname)" = Darwin ] && DEFROOT=$FPSYM_VOL || DEFROOT=$HOME
S2010=${S2010:-$DEFROOT/symbian-2010}
OUT="$HERE/out/$BOARD"
CDRIVE=${3:-${SC_CDRIVE:-$OUT/c_drive.img}}
SECS=${SECS:-90}; DELAY=${DELAY:-55}
QEMU_IMAGE=${QEMU_IMAGE:-ghcr.io/phorepoc/qemu-syborg@sha256:393ae84c9b0302a381acb3f9c03078767d5db4c8147b30dd2af30a2c44f39cb8}
BUILD_IMAGE=${BUILD_IMAGE:-ghcr.io/phorepoc/base@sha256:65ea2d646a312c0e42a95bf5b960ec77d903fc560472c810512f2692d3add4c5}
[ -f "$OUT/minigui.rom" ] || { echo "$OUT/minigui.rom is missing: run build/build.sh $BOARD" >&2; exit 1; }
[ -f "$CDRIVE" ] || { echo "no C: drive image $CDRIVE" >&2; exit 1; }
FINAL="$OUT/run-${MEM}mb"
# every run in a directory of its own, renamed to run-<MB>mb at the end: on the Mac, colima's virtiofs mount kept stale
# entries of a run directory that was emptied or re-created from the Mac side (the container saw no c_drive.img, then
# QEMU could not create serial.log, 2026-11-28/29). A name never used before has nothing stale.
R="$OUT/.run-${MEM}mb-$$-$(date +%s)"
mkdir -p "$R"
cp "$OUT/minigui.rom" "$R/minigui.rom"
# the computer's time into the copy, for fptime to set at start (tools/settime.py; no placeholder: left alone)
python3 "$HERE/tools/settime.py" "$R/minigui.rom"
cp "$CDRIVE" "$R/c_drive.img"
echo "boot $BOARD with ${MEM}MB, C: = $(basename "$CDRIVE") ($(wc -c < "$CDRIVE") bytes), ${SECS}s, dir after ${DELAY}s"
# the QEMU monitor is the container's stdin: sendkey types into the emulated keyboard
# TYPE: the QEMU key names typed into ESHELL after DELAY (default: dir, Enter), e.g. TYPE="h e l l o c o n e ret"
TYPE=${TYPE:-d i r ret}
# FIX32: on the Mac, QEMU 0.9.1 (TCG) needs its code buffer below 2GB (mmap MAP_32BIT), and Rosetta ignores
# MAP_32BIT: QEMU dies with SIGSEGV right after the monitor prompt. tools/fix32/fix32.c is an LD_PRELOAD shim that
# honours it; it is built once with the build image into out/tools/fix32.so. FIX32=0 turns it off.
FIX32=${FIX32:-}
[ -n "$FIX32" ] || { [ "$(uname)" = Darwin ] && FIX32=1 || FIX32=0; }
if [ "$FIX32" = 1 ] && [ ! -f "$HERE/out/tools/fix32.so" ]; then
	mkdir -p "$HERE/out/tools"
	docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "$HERE:/fpsym" "$BUILD_IMAGE" \
		gcc -O2 -fPIC -shared -nostdlib -fno-stack-protector -Wl,--hash-style=both \
		-o /fpsym/out/tools/fix32.so /fpsym/tools/fix32/fix32.c
fi
# CATCH=1: tools/symcatch -- gdb on QEMU's stub, from a second container on the QEMU container's network, stops at
# every User::Panic and Kern::Fault and dumps registers and stack (catch.log); afterwards symbolize.py names every
# address of that dump and of the kernel's own panic lines (catch-report.txt). The symbols are the ELFs in the
# build volume (fpsymbian-<board>), so run it right after the build of this ROM.
CATCH=${CATCH:-0}
QNAME="fpsym-qemu-$$"
GDBSTUB=""; [ "$CATCH" = 1 ] && GDBSTUB=1
# CATCH_GDB=<a gdb script under build/>: that script in place of the generated one (a diagnostic of its own)
# the components step's log: 13-components.log, or 15- with the ui layer (its steps come first)
COMPLOG=$(cd "$OUT/log" 2>/dev/null && ls [0-9]*-components.log 2>/dev/null | sort -n | tail -1)
GDBGEN="python3 /fpsym/tools/symcatch/gen_gdb.py /r/minigui.rom.map /build 1234 /fpsym/out/$BOARD/log/$COMPLOG"
[ -n "${CATCH_GDB:-}" ] && GDBGEN="cat /fpsym/${CATCH_GDB}"
if [ "$CATCH" = 1 ]; then
	( for i in $(seq 1 60); do docker inspect "$QNAME" >/dev/null 2>&1 && break; sleep 1; done; sleep 2
	  docker run --rm --platform linux/amd64 --network "container:$QNAME" --user "$(id -u):$(id -g)" \
		-v "fpsymbian-$BOARD:/build:ro" -v "$HERE:/fpsym:ro" -v "$R:/r" "$BUILD_IMAGE" bash -c \
		"${GDBGEN} > /tmp/catch.gdb &&
		 timeout $SECS /opt/arm-gnu/bin/arm-none-eabi-gdb -q -batch -x /tmp/catch.gdb > /r/catch.log 2>&1" || true
	) &
	catcher=$!
	cp "$OUT/minigui.rom.map" "$R/minigui.rom.map"
fi
# TYPE may also hold wait:<seconds> (a pause, e.g. for an app to start), shot:<name> (the current screen to
# shot-<name>.ppm in the run directory, from the frame run-in-qemu.sh copies out every second) and mon:<command> (a
# QEMU monitor command, '_' for a space and '~' for an underscore, e.g. mon:info_registers, or a key held 1.5 s:
# mon:sendkey_kp~multiply_1500; its output goes to qemu-monitor.log)
T0=$(date +%s)
{ sleep "$DELAY"
  for k in $TYPE; do
	case "$k" in
	wait:*) sleep "${k#wait:}" ;;
	shot:*) sleep 1.5; cp "$R/fb.ppm" "$R/shot-${k#shot:}.ppm" 2>/dev/null || true ;;
	mon:*) echo "${k#mon:}" | tr '_~' ' _'; sleep 0.5 ;;
	*) echo "sendkey $k"; sleep 0.5 ;;
	esac
  done
  # until QEMU's end (SECS from the start), not SECS-DELAY more: the keys took time of their own, and a long TYPE kept
  # the run waiting minutes after QEMU had stopped (2026-11-30)
  REST=$((SECS - 3 - ($(date +%s) - T0)))
  [ "$REST" -gt 0 ] && sleep "$REST"
} | docker run --rm --platform linux/amd64 -i --name "$QNAME" --user "$(id -u):$(id -g)" -v "$R:/work" -v "$HERE:/fpsym:ro" \
	-e MEM="$MEM" -e SECS="$SECS" -e FIX32="$FIX32" -e GDBSTUB="$GDBSTUB" "$QEMU_IMAGE" bash /fpsym/run-in-qemu.sh > "$R/qemu-monitor.log" 2>&1 || true
if [ "$CATCH" = 1 ]; then
	wait "$catcher" 2>/dev/null || true
	docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "fpsymbian-$BOARD:/build:ro" -v "$HERE:/fpsym:ro" \
		-v "$R:/r" "$BUILD_IMAGE" python3 /fpsym/tools/symcatch/symbolize.py /r/minigui.rom.map \
		/fpsym/out/$BOARD/log/$COMPLOG /build /r/serial.log /r/catch.log > "$R/catch-report.txt" 2>&1 || true
fi
finish() { rm -rf "$FINAL"; mv "$R" "$FINAL"; }
[ -s "$R/fb.ppm" ] || { finish; echo "no framebuffer dump: see $FINAL/qemu-monitor.log" >&2; exit 1; }
docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "$R:/r" -v "$S2010/tools:/tools:ro" "$BUILD_IMAGE" \
	sh -c 'python3 /tools/ppm2png.py /r/fb.ppm /r/fb.png; for s in /r/shot-*.ppm; do [ -f "$s" ] && python3 /tools/ppm2png.py "$s" "${s%.ppm}.png"; done; true'
# KEEPC=1: the C: image stays in the run directory (c_drive.img), to read what the run wrote (2026-11-30)
rm -f "$R/fb.ppm" "$R"/shot-*.ppm "$R/minigui.rom"
[ "${KEEPC:-0}" = 1 ] || rm -f "$R/c_drive.img"
finish
echo "$FINAL/fb.png"
tail -3 "$FINAL/serial.log"
