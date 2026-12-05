#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# build.sh -- build a Symbian minigui ROM for one board, with Phorepoc's symbian-2010 build, without changing it.
#   sh build/build.sh <board>          boards: see build/boards/ (syborg, syborg64, ...)
#   FULL=1 sh build/build.sh <board>   start the board's build volume from scratch
# Runs in WSL or on the Mac (colima). Output: build/out/<board>/ (minigui.rom, c_drive.img, log/).
#
# How it stays out of symbian-2010's way:
#   - ~/symbian-2010 is mounted read-only. Nothing in it is written.
#   - every board builds in its own Docker volume (fpsymbian-<board>), not in symbian-2010's own volume.
#   - inside the container, build-in-container.sh copies the sources and Phorepoc's scripts into the volume,
#     lets the board prepare its files (boards/<board>/prepare.sh), and only then changes two lines of the copy of
#     tools/armasm2gas/build_bootstrap.sh, so that it takes the board directory from $QB and the PSL from $PSL.
set -eu
BOARD=${1:?usage: sh build/build.sh <board>}
HERE=$(cd "$(dirname "$0")" && pwd)
# on the Mac the sources live on the case-sensitive disk image /Volumes/FPSym (README, section 6)
FPSYM_VOL=${FPSYM_VOL:-/Volumes/FPSym}
[ "$(uname)" = Darwin ] && DEFROOT=$FPSYM_VOL || DEFROOT=$HOME
S2010=${S2010:-$DEFROOT/symbian-2010}
# the image symbian-2010 was built with on 2026-11-24 (docs/worklog.md, continuation 6)
IMAGE=${BUILD_IMAGE:-ghcr.io/phorepoc/base@sha256:65ea2d646a312c0e42a95bf5b960ec77d903fc560472c810512f2692d3add4c5}
[ -f "$HERE/boards/$BOARD/prepare.sh" ] || { echo "no board $BOARD (build/boards/$BOARD/prepare.sh)" >&2; exit 1; }
[ -d "$S2010/src/oss.FCL.sf.os.kernelhwsrv" ] || { echo "$S2010/src is empty: run ./fetch.sh there" >&2; exit 1; }
# LAYERS: extra layers on top of the board (build/layers/<layer>/apply.sh), e.g. LAYERS=ui (the UI packages from
# ~/fpsym-src, build/sources-ui.lock). A layered build has its own volume and output directory.
LAYERS=${LAYERS:-}
NAME=$BOARD; for l in $LAYERS; do NAME="$NAME-$l"; done
UISRC=${UISRC:-$DEFROOT/fpsym-src}
MOUNTS=""
case " $LAYERS " in *" ui "*)
	[ -d "$UISRC/oss.FCL.sf.mw.classicui" ] || { echo "$UISRC is empty: the UI packages (build/sources-ui.lock)" >&2; exit 1; }
	RCL3=${RCL3:-$DEFROOT/rcl3}
	[ -d "$RCL3/oss.FCL.sf.app.homescreen" ] || { echo "$RCL3 is empty: the Symbian^3 packages (build/sources-rcl3.lock)" >&2; exit 1; }
	MOUNTS="-v $UISRC:/uisrc:ro -v $RCL3:/rcl3:ro";;
esac
OUT="$HERE/out/$NAME"
mkdir -p "$OUT"
echo "board $BOARD, layers '${LAYERS}', symbian-2010 $(git -C "$S2010" rev-parse --short HEAD), volume fpsymbian-$NAME"
exec docker run --rm --platform linux/amd64 -e BOARD="$BOARD" -e LAYERS="$LAYERS" -e FULL="${FULL:-}" -e HOST_UID="$(id -u)" \
	-e HOST_GID="$(id -g)" -v "$S2010:/work:ro" -v "$HERE:/fpsym:ro" -v "$OUT:/out" -v "fpsymbian-$NAME:/build" \
	$MOUNTS -w /build "$IMAGE" bash /fpsym/build-in-container.sh
