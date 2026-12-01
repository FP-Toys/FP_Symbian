#!/bin/sh
# Board "ums9117": the Nokia 215 4G (2024). Ours (EPL-1.0, derived from Syborg's where noted in each file):
#   - the bootstrap PSL: ums9117.s, ums9117.inc, config.inc;
#   - the kernel variant: specific/ (GIC-400, pike2 tick, screen console);
#   - kernel/: the seam (ekern_seam.cpp), the media glue and link_ekern.sh, which patch.sh installs over Phorepoc's;
#   - estart.txt: the drive map (C: on the kernel's internal RAM drive).
#   prepare.sh <board dir>   (run inside the container, cwd /build)
set -eu
HERE=$(dirname "$0")
D="$1/ums9117"
mkdir -p "$D/bootstrap" "$D/specific" "$D/kernel"
cp "$HERE/config.inc" "$D/config.inc"
cp "$HERE/ums9117.s" "$HERE/ums9117.inc" "$D/bootstrap/"
cp "$HERE/specific/"* "$D/specific/"		# the kernel variant (kernel/link_ekern.sh compiles it)
cp "$HERE/kernel/"* "$D/kernel/"			# the seam, the media glue, and link_ekern.sh (installed by patch.sh)
cp "$HERE/estart.txt" "$D/estart.txt"		# the drive map (patch.sh points build_rom.sh at it)
cat > "$1/board.env" <<EOF
QB=$D
PSL=$D/bootstrap/ums9117.s
EOF
