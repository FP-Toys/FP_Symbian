#!/bin/bash
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# run-in-qemu.sh -- runs inside ghcr.io/phorepoc/qemu-syborg, started by build/run.sh. /work holds minigui.rom and
# c_drive.img and receives fb.ppm and serial.log.
# The image's own /usr/local/bin/run-syborg, with the RAM size from $MEM instead of the fixed -m 128.
# GDBSTUB=1 (run.sh CATCH=1): QEMU's gdb stub on tcp port 1234 (-s), for tools/symcatch.
set -eu
Q=/opt/qemu-syborg
MEM=${MEM:-128}
SECS=${SECS:-90}
export SYBORG_FB_DUMP=/dev/shm/fb.ppm
# QEMU rewrites the framebuffer dump every frame; writing it straight to the bind mount stalls the guest, so it is
# written to RAM and copied out once a second (as in run-syborg)
mkdir -p /tmp/syborg/nvmemory && cd /tmp/syborg
# on the Mac the virtiofs mount can still show the run directory as it was a moment ago: list it until the files
# written just before the container started are there (at most 20 s)
for i in $(seq 1 20); do [ -f /work/c_drive.img ] && [ -f /work/minigui.rom ] && break; ls /work >/dev/null; sleep 1; done
cp /work/c_drive.img nvmemory/syborg_system.img
( while sleep 1; do cp "$SYBORG_FB_DUMP" /work/fb.ppm.tmp 2>/dev/null && mv -f /work/fb.ppm.tmp /work/fb.ppm; done ) &
copier=$!
rc=0
# FIX32=1 (build/run.sh, on the Mac): QEMU's code buffer below 2GB, see build/tools/fix32/fix32.c
PRE=""; [ "${FIX32:-0}" = 1 ] && PRE=/fpsym/out/tools/fix32.so
LD_PRELOAD=$PRE timeout "$SECS" "$Q/qemu-system-arm" -L "$Q" -M "$Q/syborg.dtb" -m "$MEM" \
	-kernel /work/minigui.rom -serial file:/work/serial.log -monitor stdio ${GDBSTUB:+-s} || rc=$?
kill "$copier" 2>/dev/null || true
cp "$SYBORG_FB_DUMP" /work/fb.ppm 2>/dev/null || true
cp nvmemory/syborg_system.img /work/c_drive.img 2>/dev/null || true
exit "$rc"
