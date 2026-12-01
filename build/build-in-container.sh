#!/usr/bin/env bash
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# build-in-container.sh -- runs inside ghcr.io/phorepoc/base, started by build/build.sh.
#   /work   ~/symbian-2010, read-only
#   /fpsym  FP_Symbian/build, read-only
#   /out    FP_Symbian/build/out/<board>
#   /build  the board's own volume (fpsymbian-<board>)
# Same steps as symbian-2010's scripts/build-in-container.sh, plus the board: prepare.sh, and the two-line change to
# the copy of build_bootstrap.sh (checked: the build stops if a line is not found exactly once).
set -eu
: "${BOARD:?}"
[ -z "${FULL:-}" ] || find /build -mindepth 1 -maxdepth 1 -exec rm -rf {} +
mkdir -p /build/src /build/.stamp

# the sources: once per pinned commit, as in symbian-2010
grep -v '^#' /work/sources.lock | while IFS="$(printf '\t')" read -r pkg commit; do
	[ -n "$pkg" ] || continue
	if [ "$(cat "/build/.stamp/$pkg" 2>/dev/null)" != "$commit" ]; then
		echo "syncing src/$pkg into the build volume ..."
		rm -rf "/build/src/$pkg"
		tar -C /work --exclude=.git -cf - "src/$pkg" | tar -C /build -xf -
		echo "$commit" > "/build/.stamp/$pkg"
	fi
done
# Phorepoc's scripts: always (small), so every build starts from the unchanged originals
tar -C /work -cf - emitter kernel toolchain tools scripts | tar -C /build -xf -
cd /build

# the board's files go to /build/board/<board>; prepare.sh writes /build/board/board.env (QB, PSL)
rm -rf /build/board && mkdir -p /build/board
bash "/fpsym/boards/$BOARD/prepare.sh" /build/board
. /build/board/board.env
export QB PSL
echo "board $BOARD: QB=$QB PSL=$PSL"
[ -f "$PSL" ] || { echo "PSL $PSL is missing" >&2; exit 1; }
[ -f "$QB/config.inc" ] || { echo "$QB/config.inc is missing" >&2; exit 1; }

# replace an exact line in the copy of a Phorepoc script; stop unless it occurs exactly once
replace_line() {
	python3 - "$@" <<'PY'
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
n = text.count(old)
if n != 1:
    sys.exit(f"replace_line: {path}: expected 1 occurrence of {old!r}, found {n}")
open(path, "w").write(text.replace(old, new))
print(f"patched {path}: {old} -> {new}")
PY
}
replace_line tools/armasm2gas/build_bootstrap.sh \
	'QB=src/oss.FCL.sf.adapt.Qemu/baseport/syborg' \
	'QB=${QB:-src/oss.FCL.sf.adapt.Qemu/baseport/syborg}'
replace_line tools/armasm2gas/build_bootstrap.sh \
	'[psl]="$QB/bootstrap/syborg.s"' \
	'[psl]="${PSL:-$QB/bootstrap/syborg.s}"'

# the board's own changes to the copies of Phorepoc's scripts, if it has any (e.g. its own kernel/link_ekern.sh)
if [ -f "/fpsym/boards/$BOARD/patch.sh" ]; then
	sh "/fpsym/boards/$BOARD/patch.sh"
fi

# layers on top of the board (LAYERS=ui ...): each adds sources and components to the copies, never to /work
for layer in ${LAYERS:-}; do
	echo "layer $layer"
	bash "/fpsym/layers/$layer/apply.sh"
done

rc=0
bash scripts/build-steps.sh || rc=$?
rm -rf /out/log
cp -a /build/out/. /out/
cp /build/board/board.env /out/board.env
chown -R "${HOST_UID:-0}:${HOST_GID:-0}" /out 2>/dev/null || true
exit $rc
