#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# Board "syborg": the original Syborg board, unchanged. It is the check that build/build.sh itself changes nothing:
# its minigui.rom must equal the one ~/symbian-2010/build.sh makes.
#   prepare.sh <board dir>   (run inside the container, cwd /build)
set -eu
cat > "$1/board.env" <<'EOF'
QB=src/oss.FCL.sf.adapt.Qemu/baseport/syborg
PSL=src/oss.FCL.sf.adapt.Qemu/baseport/syborg/bootstrap/syborg.s
EOF
