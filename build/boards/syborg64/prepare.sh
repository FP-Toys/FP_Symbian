#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# Board "syborg64": Syborg with 64MB of RAM, like the Nokia 215 4G (next-steps.md, task 1.4).
# The only change: KHwRamSizeMb 512 -> $RAM_MB (default 64) in a copy of Syborg's bootstrap include. Nothing else in
# the build depends on the RAM size (checked 2026-11-24: VideoRamPhys/AllocPhysicalRam in specific/ are under #if 0).
# The super page moves with it: R10 = (KHwRamSizeMb << 20) - 0x2000 (Syborg RAM starts at 0).
# Other sizes: boards/syborg32/prepare.sh runs this with RAM_MB=32.
#   prepare.sh <board dir>   (run inside the container, cwd /build)
set -eu
RAM_MB=${RAM_MB:-64}
SRC=src/oss.FCL.sf.adapt.Qemu/baseport/syborg
D="$1/syborg$RAM_MB"
mkdir -p "$D/bootstrap"
cp "$SRC/config.inc" "$D/config.inc"
cp "$SRC/bootstrap/syborg.s" "$SRC/bootstrap/syborg.inc" "$D/bootstrap/"
python3 - "$D/bootstrap/syborg.inc" "$RAM_MB" <<'PY'
import re, sys
p, mb = sys.argv[1], sys.argv[2]
t = open(p).read()
new, n = re.subn(r'^(KHwRamSizeMb\s+EQU\s+)512\b', r'\g<1>' + mb, t, flags=re.M)
if n != 1:
    sys.exit(f"syborg{mb}: KHwRamSizeMb 512 not found exactly once in {p} ({n})")
open(p, "w").write(new)
print(f"syborg{mb}: KHwRamSizeMb 512 -> {mb}")
PY
grep -n '^KHwRamSizeMb' "$D/bootstrap/syborg.inc"
cat > "$1/board.env" <<EOF
QB=$D
PSL=$D/bootstrap/syborg.s
EOF
