#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# compat.sh -- the compatibility set (docs/ui-roadmap.md, section 5) on the emulator, in one run:
#   sh build/tools/compat.sh [board] [list]
#   defaults: board syborg64-ui, list build/scenarios/compat.list
# The list names each package as "<name> <path of the .sis> <exe to start> [seconds the install takes, 25]". The packages are not ours and stay on the
# work disk (/Volumes/FPSym/sis): this script only copies them into a throwaway C: image (out/<board>/compat/c.img).
# The run, from eshell, for each package: fpinstall p<letter>.sis (in C:\private\E0FB0034), start the exe, a screenshot, the left soft key
# (Options) and a screenshot, the right soft key, then End (closes the app), Call (home to the front) and the select
# key twice (the menu, then eshell to the front again). Results: out/<board>/compat/ (shots, serial.log, result.txt)
set -eu
BOARD=${1:-syborg64-ui}
HERE=$(cd "$(dirname "$0")/.." && pwd)
LIST=${2:-$HERE/scenarios/compat.list}
OUT="$HERE/out/$BOARD"
C="$OUT/compat"
rm -rf "$C"; mkdir -p "$C"
# The C: image is made by Phorepoc's FAT writer (tools/mkfat.py) on the build volume, with the fonts the build's own C:
# has and the packages: macOS will not mount a FAT image without loading its msdosfs driver, which needs rights an
# unprivileged run lacks (2026-12-03: "mount_msdos: msdos filesystem is not available" after a restart)
# a new folder name every run: virtiofs keeps stale entries of a folder made again under the same name, and the
# container saw none of the packages (2026-12-03; run.sh makes a new run folder for the same reason)
PKGN=".compat-pkg-$$-$(date +%s)"; PKG="$OUT/$PKGN"; mkdir -p "$PKG"   # beside compat/, not in it (as run.sh)
# eshell's typing goes through fpfep (multi-tap): letters pass, a digit key is a multi-tap letter, and ':' and '\' do
# not come through at all (2026-12-01). So the packages go into fpinstall's own private folder (its session path) under
# letter names, and digits are typed in fpfep's 123 mode: '#' (QEMU's backslash: the UK keymap) three times (abc -> Abc -> ABC -> 123), and once more
# back to abc. Upper case is typed as lower case (eshell finds a program in any case)
keys() { printf '%s' "$1" | tr 'A-Z' 'a-z' | fold -w1 | awk '
	/[0-9]/ { if (!d) { printf "backslash backslash backslash "; d = 1 } printf "%s ", $0; next }
	{ if (d) { printf "backslash "; d = 0 } }
	/[a-z]/ { printf "%s ", $0; next }
	/\./ { printf "dot "; next }
	/_/ { printf "shift-minus "; next }
	/ / { printf "spc "; next }
	END { if (d) printf "backslash " }'; }
# eshell from the menu (since 2026-12-02 the home screen's right soft key starts Calculator): the select key opens the
# menu on Files, eshell is the third item of the third row (kp_2 down, kp_6 right; 2026-12-03). The menu stays
# open behind and keeps its item, so after each package the select key twice (menu, then eshell, already running: to
# the front) gets it back
T="wait:5 f6 wait:20 kp_2 kp_2 kp_6 kp_6 f6 wait:8"
i=0; EXTRA=0
while read -r name sis exe wait; do
	case "$name" in ''|\#*) continue ;; esac
	i=$((i + 1))
	case "$sis" in /*) ;; *) sis="$HERE/../$sis" ;; esac
	n=$(printf "\\$(printf %o $((96 + i)))")
	# the package keeps its kind (.sis, or .jar for a Java suite); an exe of "-": installed only (a MIDlet has no
	# program to start from eshell: it is in the menu's Applications folder, 2026-12-03)
	ext=$(printf '%s' "${sis##*.}" | tr 'A-Z' 'a-z')
	cp "$sis" "$PKG/p$n.$ext"
	T="$T $(keys "fpinstall p$n.$ext") ret wait:${wait:-25} shot:$name-1-installed"
	if [ "$exe" != "-" ]; then
		T="$T $(keys "$exe") ret wait:25 shot:$name-2-open f5 wait:3 shot:$name-3-options f7 wait:2"
		T="$T kp_1 wait:5 shot:$name-4-closed kp_7 wait:2 f6 wait:6 f6 wait:6"
	fi
	EXTRA=$((EXTRA + ${wait:-25} - 25))
	echo "$name: p$n.$ext, $exe"
done < "$LIST"
FILES=""
for f in "$PKG"/*; do FILES="$FILES private/E0FB0034/$(basename "$f")=/p/$(basename "$f")"; done
# the packages' folder mapped by itself (a new name every run): its parent, made again every run, kept stale entries
docker run --rm --platform linux/amd64 -v "fpsymbian-$BOARD:/build:ro" -v "$PKG:/p" -w /build "${BUILD_IMAGE:-65ea2d646a31}" \
	python3 tools/mkfat.py /p/c.img \
	"Resource/Fonts/ceurope.gdr=src/oss.FCL.sf.os.graphics/graphicstest/uibench/data/CEUROPE.GDR" \
	"Resource/fpfonts/clearlyu.gdr=src/oss.FCL.sf.os.textandloc/textrendering/textformatting/testfont/clearlyu.gdr" \
	$FILES > "$C/mkfat.txt" 2>&1 || { cat "$C/mkfat.txt"; exit 1; }
mv "$PKG/c.img" "$C/c.img"; cp "$PKG"/p?.* "$C/" 2>/dev/null; rm -rf "$PKG"
# EXTRA_KEYS: more keys after the packages (e.g. into the menu, to see where they went), and EXTRA_SECS for them
T="$T ${EXTRA_KEYS:-}"
SECS=${SECS:-$((140 + i * 110 + EXTRA + ${EXTRA_SECS:-0}))}
echo "$i packages, ${SECS}s"
rm -rf "$OUT/run-64mb"
SECS=$SECS DELAY=${DELAY:-58} TYPE="$T" sh "$HERE/run.sh" "$BOARD" 64 "$C/c.img" > "$C/run.txt" 2>&1 || true
cp "$OUT/run-64mb"/shot-*.png "$OUT/run-64mb/serial.log" "$OUT/run-64mb/fb.png" "$C/" 2>/dev/null || true
# (not 'Panic': diag_eikenv.py traces CEikCba's source lines, one of them an __ASSERT_DEBUG with EEikPanicCBA)
grep -a -n -E 'fpinstall: (Installed|Not installed)|\[EKERN\] panic|terminate called|Kern::Fault|EUSRNIMP|stub ' "$C/serial.log" \
	> "$C/result.txt" 2>/dev/null || true
cat "$C/result.txt"
