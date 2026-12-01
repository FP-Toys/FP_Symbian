#!/usr/bin/env bash
# apply.sh -- the "ui" layer: the UI packages (Avkon and what is under it) on top of symbian-2010's minigui.
# Run by build-in-container.sh in /build, after the board. /uisrc = ~/fpsym-src (read-only), the packages of
# build/sources-ui.lock (docs/avkon-plan.md).
#   1. sync each package into /build/src, once per pinned commit (as symbian-2010 does with its sources.lock)
#   2. tools/epoc32_export.py: the UI packages join the default export set (their bld.inf PRJ_EXPORTS)
#   3. emitter/components.py: the components of components_ui.py are added to the registry
set -eu
HERE=$(dirname "$0")
LOCK=/fpsym/sources-ui.lock

PKGS=""
while IFS="$(printf '\t')" read -r pkg commit; do
	case "$pkg" in ''|'#'*) continue;; esac
	PKGS="$PKGS $pkg"
	[ -d "/uisrc/$pkg" ] || { echo "ui layer: /uisrc/$pkg is missing" >&2; exit 1; }
	# safe.directory: /uisrc belongs to the WSL user, not to the container's
	have=$(git -c safe.directory='*' -C "/uisrc/$pkg" rev-parse HEAD 2>/dev/null || echo "?")
	[ "$have" = "$commit" ] || { echo "ui layer: /uisrc/$pkg is at $have, sources-ui.lock says $commit" >&2; exit 1; }
	if [ "$(cat "/build/.stamp/$pkg" 2>/dev/null)" != "$commit" ]; then
		echo "syncing src/$pkg into the build volume ..."
		rm -rf "/build/src/$pkg"
		mkdir -p "/build/src/$pkg"
		tar -C "/uisrc/$pkg" --exclude=.git -cf - . | tar -C "/build/src/$pkg" -xf -
		echo "$commit" > "/build/.stamp/$pkg"
	fi
done < "$LOCK"

python3 - tools/epoc32_export.py $PKGS <<'PY'
import sys
p, pkgs = sys.argv[1], sys.argv[2:]
t = open(p).read()
old = '    "oss.FCL.sf.os.mm", "oss.FCL.sf.os.mmimaging", "oss.FCL.sf.os.mmaudio",\n]'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected epoc32_export.py")
new = old[:-1] + "    # FP_Symbian ui layer (build/layers/ui)\n" + "".join(f'    "{k}",\n' for k in pkgs) + "]"
open(p, "w").write(t.replace(old, new))
print(f"ui layer: {p}: + {' '.join(pkgs)}")
PY

# tools/rsc.py: the resource preprocessor did not search .casefix (tools/casefix.py's links for the Windows spellings),
# which the C++ compiles do. S60 resources include headers in another case (EIKPRIV.RSS: <AknFontCategory.hrh>,
# exported as mw/aknfontcategory.hrh). As the LAST -I, not -idirafter: -idirafter makes them system headers, cpp then
# writes line markers with flags "3 4", and rcomp stops on those ("Unknown character '/'").
python3 - tools/rsc.py <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = '*inc_args, "-include", MMP.variant_for(rss)'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected rsc.py")
new = ('*inc_args, "-I", os.path.join(os.path.dirname(MMP.EPOC32), ".casefix"), '
       '"-include", MMP.variant_for(rss)')
open(p, "w").write(t.replace(old, new))
print(f"ui layer: {p}: + -I .casefix (last)")
PY

mkdir -p toolchain/shims_ui
cp -r "$HERE"/shims/. toolchain/shims_ui/

# emitter/mmp.py: the UI packages' sources (and their .rss, tools/rsc.py asks the same function) are preprocessed
# under the S60 product variant, shims/fpsym_variant.hrh, the way the SF platform build did (bldvariant.hrh).
# The OS packages keep Symbian_OS.hrh.
python3 - emitter/mmp.py $PKGS oss.FCL.sf.mw.uiresources fpsym.apps <<'PY'
import sys
p, pkgs = sys.argv[1], sys.argv[2:]
t = open(p).read()
old = '    """The product-variant .hrh (feature flags) every mmp and every source is preprocessed under."""\n    return VARIANT_HRH\n'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected mmp.py")
new = ('    """The product-variant .hrh (feature flags) every mmp and every source is preprocessed under."""\n'
       '    # FP_Symbian ui layer: the UI packages get the S60 product variant (build/layers/ui/shims/fpsym_variant.hrh)\n'
       f'    if any(os.sep + k + os.sep in os.path.abspath(path) for k in {pkgs!r}):\n'
       '        return os.path.join(REPO, "toolchain", "shims_ui", "fpsym_variant.hrh")\n'
       '    return VARIANT_HRH\n')
open(p, "w").write(t.replace(old, new))
print(f"ui layer: {p}: variant_for -> fpsym_variant.hrh for {' '.join(pkgs)}")
PY
# our own test programs (apps/<name>/<name>.mmp), as a source package next to the others
rm -rf src/fpsym.apps && mkdir -p src/fpsym.apps
cp -r "$HERE"/apps/. src/fpsym.apps/

# scripts/build-steps.sh: components marked rsc_only (resource-only mmps, TARGETTYPE none) go to the resources step
# only; the components step would fail on them (no image to link)
python3 - scripts/build-steps.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old_k = "print(' '.join(components.COMPONENTS))\")"
old_c = "step components python3 emitter/build_mmp.py $KEYS"
if t.count(old_k) != 1 or t.count(old_c) != 1:
    sys.exit(f"ui layer: {p} is not the expected build-steps.sh")
t = t.replace(old_k, old_k + "\nBUILD_KEYS=$(python3 -c \"import sys; sys.path.insert(0, 'emitter'); import components; "
              "print(' '.join(k for k, c in components.COMPONENTS.items() if not c.get('rsc_only')))\")")
t = t.replace(old_c, "step components python3 emitter/build_mmp.py $BUILD_KEYS")
open(p, "w").write(t)
print(f"ui layer: {p}: rsc_only components -> resources step only")
PY

# tools/casefix.py: S60 headers of kinds the OS packages do not have, included in another case
# (AknUtils.h: <AknLayout.lag>, exported as aknlayout.lag; the .mbg icon ids; the .cdl interface files)
python3 - tools/casefix.py <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = '".rls", ".loc"}'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected casefix.py")
t = t.replace(old, '".rls", ".loc", ".lag", ".mbg", ".cdl"}')
# a link made by an earlier build is kept even when a package added since has the better header (2026-11-25:
# .casefix/PhCltTypes.h stayed on a devicesrv test stub after mw.phonesrv's phclttypes.h was exported): remake it
old = "        if os.path.lexists(link):\n            continue\n"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected casefix.py (lexists)")
t = t.replace(old, "        if os.path.lexists(link):\n"
                   "            if os.path.islink(link) and os.readlink(link) == hit:\n"
                   "                continue\n"
                   "            os.remove(link)\n")
open(p, "w").write(t)
print(f"ui layer: {p}: + .lag .mbg .cdl, stale links remade")
PY

# scripts/build-steps.sh: the icon-id headers (.mbg) mifconv made, after the export step (mkmbg.py says how)
cp "$HERE/mkmbg.py" toolchain/shims_ui/mkmbg.py
python3 - scripts/build-steps.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "step epoc32-export python3 tools/epoc32_export.py\n"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build-steps.sh (epoc32-export)")
A = "src/oss.FCL.sf.mw.classicui/uifw/AvKon/group"
new = old + ("step ui-mbg python3 toolchain/shims_ui/mkmbg.py .epoc32/include"
             f" {A}/Iconlist.txt avkon.mbg {A}/Iconlist2.txt callstatus.mbg"
             f" {A}/Iconlist3.txt aknmemorycardui.mbg {A}/smileyiconlist2.txt smiley.mbg\n")
open(p, "w").write(t.replace(old, new))
print(f"ui layer: {p}: + step ui-mbg")
PY
# kernel/build_rom.sh: the central repository's initialisation files, in the server's private directory on Z:
# (CONE's FEP framework repository: fepbase's 10272618.txt, UTF-16, read by centralrepositorysrv.exe)
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    --xinfo 'databss="
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build_rom.sh")
add = ("    --data 'Private\\10202be9\\10272618.txt="
       "src/oss.FCL.sf.mw.inputmethods/fep/frontendprocessor/group/10272618.txt' \\\n"
       "    --data 'Private\\10205054\\features.dat=toolchain/shims_ui/features.dat' \\\n")
open(p, "w").write(t.replace(old, add + old))
print(f"ui layer: {p}: + Private\\10202be9\\10272618.txt, Private\\10205054\\features.dat")
PY
# the feature manager's ROM feature file (mkfeatures.py says why and what is in it)
python3 "$HERE/mkfeatures.py" toolchain/shims_ui/features.dat
# TEMPORARY diagnostic (diag_eikenv.py says why): trace CEikonEnv's construction. On the volume's copy only; the
# package sync above restores the file when the pinned commit changes, so it is patched again from a clean copy
EIKENV=src/oss.FCL.sf.mw.classicui/commonuisupport/uikon/coresrc/EIKENV.CPP
cp "/uisrc/oss.FCL.sf.mw.classicui/commonuisupport/uikon/coresrc/EIKENV.CPP" "$EIKENV"
python3 "$HERE/diag_eikenv.py" "$EIKENV"
AKNENV=src/oss.FCL.sf.mw.classicui/uifw/AvKon/src/aknenv.cpp
cp "/uisrc/oss.FCL.sf.mw.classicui/uifw/AvKon/src/aknenv.cpp" "$AKNENV"
python3 "$HERE/diag_eikenv.py" "$AKNENV"

cp "$HERE/components_ui.py" emitter/components_ui.py
python3 - emitter/components.py <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
anchor = "\n\ndef rom_name("
if t.count(anchor) != 1:
    sys.exit(f"ui layer: {p} is not the expected components.py")
add = ("\n\n# FP_Symbian ui layer (build/layers/ui/components_ui.py)\n"
       "import components_ui as _UI\nCOMPONENTS.update(_UI.COMPONENTS)\n")
open(p, "w").write(t.replace(anchor, add + anchor))
print(f"ui layer: {p}: + components_ui")
PY
python3 -c "import sys; sys.path.insert(0, 'emitter'); import components_ui as U; print('ui layer components:', ' '.join(U.COMPONENTS))"
