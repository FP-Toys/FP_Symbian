#!/bin/sh
# make-all-sis.sh -- extract compiled files from Docker and build SIS for all extra_apps.
# Usage: sh native_apps/make-all-sis.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
MKSIS="$ROOT/build/tools/mksis.py"
DOCKER_HOST="${DOCKER_HOST:-unix://$HOME/.colima/default/docker.sock}"
export DOCKER_HOST

BOARD=${BOARD:-syborg64}
[ -f "$MKSIS" ] || { echo "mksis.py not found at $MKSIS" >&2; exit 1; }

TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

# the build volume of the last ui build; its emitter/ holds every image built with the ui layer's tools
echo "=== Extracting compiled files from volume fpsymbian-$BOARD-ui ==="
docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" -v "fpsymbian-$BOARD-ui:/build:ro" -v "$TMPDIR:/t" \
	65ea2d646a31 sh -c 'mkdir -p /t/emitter/rsc && cp /build/emitter/*.exe /t/emitter/ && cp -r /build/emitter/rsc/private /t/emitter/rsc/'

ok=0
fail=0
skip=0
mkdir -p "$HERE/sis"

# a .pkg is read, not sourced: UID is a read-only shell variable (the user's id), so `. pkg` left it at 501
field() { sed -n "s/^$1=//p" "$2" | tr -d '\r'; }

for pkg in "$HERE"/extra_apps/*/*.pkg; do
    P_UID=$(field UID "$pkg"); P_NAME=$(field NAME "$pkg"); P_EXE=$(field EXE "$pkg"); P_REG=$(field REG "$pkg")
    reg_name="${P_REG:-${P_EXE%.exe}_reg.rsc}"
    exe_file="$TMPDIR/emitter/$P_EXE"
    reg_file="$TMPDIR/emitter/rsc/private/10003a3f/apps/$reg_name"
    out="$HERE/sis/${P_EXE%.exe}.sis"

    if [ ! -f "$exe_file" ]; then
        echo "SKIP $P_NAME: $P_EXE not built"
        skip=$((skip + 1))
        continue
    fi
    set -- --uid "$P_UID" --name "$P_NAME" --vendor FP_Symbian --version 1.0.0 \
        --file "$exe_file=!:\\sys\\bin\\$P_EXE"
    if [ -f "$reg_file" ]; then
        set -- "$@" --file "$reg_file=!:\\private\\10003a3f\\import\\apps\\$reg_name"
    else
        echo "  WARN: $reg_name not found, building SIS without it"
    fi
    if python3 "$MKSIS" "$@" --out "$out"; then
        ok=$((ok + 1))
    else
        echo "FAIL $P_NAME"
        fail=$((fail + 1))
    fi
done

echo ""
echo "=== Done: $ok OK, $fail FAIL, $skip SKIP ==="
[ "$fail" = 0 ]
