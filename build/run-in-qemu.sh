#!/bin/bash
# run-in-qemu.sh -- runs inside ghcr.io/phorepoc/qemu-syborg, started by build/run.sh. /work holds minigui.rom and
# c_drive.img and receives fb.ppm and serial.log.
# The image's own /usr/local/bin/run-syborg, with the RAM size from $MEM instead of the fixed -m 128.
set -eu
Q=/opt/qemu-syborg
MEM=${MEM:-128}
SECS=${SECS:-90}
export SYBORG_FB_DUMP=/dev/shm/fb.ppm
# QEMU rewrites the framebuffer dump every frame; writing it straight to the bind mount stalls the guest, so it is
# written to RAM and copied out once a second (as in run-syborg)
mkdir -p /tmp/syborg/nvmemory && cd /tmp/syborg
cp /work/c_drive.img nvmemory/syborg_system.img
( while sleep 1; do cp "$SYBORG_FB_DUMP" /work/fb.ppm.tmp 2>/dev/null && mv -f /work/fb.ppm.tmp /work/fb.ppm; done ) &
copier=$!
rc=0
timeout "$SECS" "$Q/qemu-system-arm" -L "$Q" -M "$Q/syborg.dtb" -m "$MEM" \
	-kernel /work/minigui.rom -serial file:/work/serial.log -monitor stdio || rc=$?
kill "$copier" 2>/dev/null || true
cp "$SYBORG_FB_DUMP" /work/fb.ppm 2>/dev/null || true
exit "$rc"
