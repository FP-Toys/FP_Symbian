#!/usr/bin/env bash
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# apply.sh -- the "ui" layer: the UI packages (Avkon and what is under it) on top of symbian-2010's minigui.
# Run by build-in-container.sh in /build, after the board. /uisrc = ~/fpsym-src (read-only), the packages of
# build/sources-ui.lock (docs/avkon-plan.md), and /rcl3, the Symbian^3 ones of build/sources-rcl3.lock.
#   1. sync each package into /build/src, once per pinned commit (as symbian-2010 does with its sources.lock)
#   2. tools/epoc32_export.py: the UI packages join the default export set (their bld.inf PRJ_EXPORTS)
#   3. emitter/components.py: the components of components_ui.py are added to the registry
set -eu
HERE=$(dirname "$0")
LOCK=/fpsym/sources-ui.lock

PKGS=""
# sync <lock> <root>: each package of the lock from <root> (read-only) into /build/src
sync() {
	while IFS="$(printf '\t')" read -r pkg commit; do
		case "$pkg" in ''|'#'*) continue;; esac
		PKGS="$PKGS $pkg"
		[ -d "$2/$pkg" ] || { echo "ui layer: $2/$pkg is missing" >&2; exit 1; }
		# safe.directory: the source belongs to the host user, not to the container's
		have=$(git -c safe.directory='*' -C "$2/$pkg" rev-parse HEAD 2>/dev/null || echo "?")
		[ "$have" = "$commit" ] || { echo "ui layer: $2/$pkg is at $have, $(basename "$1") says $commit" >&2; exit 1; }
		if [ "$(cat "/build/.stamp/$pkg" 2>/dev/null)" != "$commit" ]; then
			echo "syncing src/$pkg into the build volume ..."
			rm -rf "/build/src/$pkg"
			mkdir -p "/build/src/$pkg"
			tar -C "$2/$pkg" --exclude=.git -cf - . | tar -C "/build/src/$pkg" -xf -
			echo "$commit" > "/build/.stamp/$pkg"
		fi
	done < "$1"
}
sync "$LOCK" /uisrc
# the Symbian^3 (RCL_3) packages: the menu and what it needs (docs/ui-roadmap.md, step 3.0), from /rcl3 =
# /Volumes/FPSym/rcl3 (build.sh mounts it). Their package names are not in sources-ui.lock, so nothing is shadowed
sync /fpsym/sources-rcl3.lock /rcl3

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

# NeoSymbian's runtime for RVCT-built binaries (old .sis apps), in the build tools: unwind tables in every image
# (SYMCC_UNWIND), .ARM.exidx kept and appended with a TExceptionDescriptor, `export_archives` for drtaeabi/dfpaeabi.
# NeoSymbian/build commit f464fbd (emitter/ and toolchain/ only), on the fresh copy every build brings from /work
rm -f toolchain/dll_rt/unwind_markers.cpp   # a file the patch adds: /work's copy does not remove it between builds
patch -p1 -s -N < "$HERE/patches_neosymbian/build-emitter-toolchain.patch" || { echo "ui layer: the build-tools patch does not apply" >&2; exit 1; }
echo "ui layer: emitter/toolchain: NeoSymbian's old-binary runtime support (f464fbd)"
# emitter/e32image.py: the exception descriptor into the header's V section (2026-11-30). The patch above sets
# hdr.exception_des on the base header object, which is never written; the V section (SSecurityInfo,
# iExceptionDescriptor @0x90) was packed without it, so every image of ours had iExceptionDescriptor 0, rombuild.py
# gave every ROM image 0, and drtaeabi's unwinder found no .ARM.exidx for any of our frames: the C++ leave of an old
# GCCE/RVCT application's TRAP (euser's NeoCppTrapThrow) ended in std::terminate at its first frame (__cxa_throw).
python3 - emitter/e32image.py <<'PYXD'
import sys
p = sys.argv[1]
t = open(p).read()
old = "vendor_id=vendor_id, cap1=cap1, cap2=cap2).pack()"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no VSection(...) as expected")
t = t.replace(old, "vendor_id=vendor_id, cap1=cap1, cap2=cap2,\n                     exception_des=hdr.exception_des).pack()")
open(p, "w").write(t)
print(f"ui layer: {p}: iExceptionDescriptor written to the V section")
PYXD
# emitter/e32image.py: an EXE's import format is ELF (2026-12-01). The import blocks list a code offset for every
# call site (ordinal | addend << 16), the ELF form, but the header said PE: the file server's loader (sf_lepoc.cpp
# GetCurrentImportList) then reads a PE import address table at iCodeLoadAddress + iTextSize, where there is none,
# and fixes up nothing. ROM images never read it (rombuild.py resolves the sites itself), so only an EXE loaded from
# C: or E: (every .sis we built) failed: it closed as soon as it started. An image with exports keeps PE: with ELF
# the loader leaves the export table to the code relocations, which do not cover it here.
python3 - emitter/e32image.py <<'PYELF'
import sys
p = sys.argv[1]
t = open(p).read()
old = "hdr.flags = FLAG_ABI_EABI | FLAG_EPT_EKA2 | FLAG_HDRFMT_V | (0 if exe else FLAG_DLL)"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no hdr.flags line as expected")
t = t.replace(old, old + "\n    if exe and not exports:\n        hdr.flags |= FLAG_IMPFMT_ELF")
open(p, "w").write(t)
print(f"ui layer: {p}: EXE import format ELF")
PYELF
# emitter/build_mmp.py: an EXE imports versioned DLL names, euser{000a0000}.dll (2026-12-01). With a bare name the
# requested version is 0, every DLL is "major bigger", and the loader takes the EAction_CheckImports path
# (sf_ldr.cpp DetailedCompareVersions): CheckRequiredImports then compares the highest ELF import word, ordinal |
# addend << 16, with the export count, so a DATA import with an addend (avkon's, 0x80e30) fails it: KErrNotSupported.
# An exact version skips the check, as with SDK-built images. The version is the exporter's own header's; rombuild.py
# drops the braces, so the ROM is unchanged.
python3 - emitter/build_mmp.py <<'PYVER'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    n_imp = sum(len(e) for _, e in import_list)\n"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no n_imp line as expected")
new = ("    if m.is_exe and \"{\" not in \"\".join(d for d, _ in import_list):   # FP_Symbian ui layer: versioned names\n"
       "        def _ver(d):\n"
       "            import struct\n"
       "            try:\n"
       "                with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), d), \"rb\") as fh:\n"
       "                    h = fh.read(0x1c)\n"
       "                if h[16:20] == b\"EPOC\":\n"
       "                    return struct.unpack_from(\"<I\", h, 0x18)[0]\n"
       "            except OSError:\n"
       "                pass\n"
       "            return 0x000A0000\n"
       "        import_list = [(\"%s{%08x}%s\" % (os.path.splitext(d)[0], _ver(d), os.path.splitext(d)[1]), e)\n"
       "                       for d, e in import_list]\n")
t = t.replace(old, new + old)
open(p, "w").write(t)
print(f"ui layer: {p}: EXE imports versioned DLL names")
PYVER
# emitter/build_mmp.py: an image with no resources any more loses its ROM manifest (2026-12-01). The volume keeps
# emitter/ between builds, and a <rom>.romfiles an earlier build wrote stayed: fpmem, without its registration file
# since v0.2, was still in the menu
python3 - emitter/build_mmp.py <<'PYRF'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    blocks = [b for b in m.resource_blocks if not _is_registration(m, b)]\n    if not blocks:\n        return 0\n"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no build_resources as expected")
t = t.replace(old, "    blocks = [b for b in m.resource_blocks if not _is_registration(m, b)]\n    if not blocks:\n"
                   "        if os.path.exists(os.path.join(HERE, rom + \".romfiles\")):    # FP_Symbian ui layer\n"
                   "            os.remove(os.path.join(HERE, rom + \".romfiles\"))\n        return 0\n")
open(p, "w").write(t)
print(f"ui layer: {p}: a stale ROM manifest removed")
PYRF
# tools/rombuild.py: a versioned import name loses only its version (euser{000a0000}.dll -> euser.dll); the split at
# '{' took the extension with it, and no file in the ROM is called "euser"
python3 - tools/rombuild.py <<'PYRV'
import sys
p = sys.argv[1]
t = open(p).read()
old = '            key = dll.split("{")[0].lower()\n'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no import-name key as expected")
t = t.replace(old, '            key = (dll.split("{")[0] + dll.split("}")[-1] if "{" in dll else dll).lower()\n')
open(p, "w").write(t)
print(f"ui layer: {p}: versioned import names")
PYRV
# tools/rombuild.py: the ROM's exception search table (TRomHeader::iRomExceptionSearchTable @188; e32def_private.h
# TRomExceptionSearchTable: a count, then the code address of every image with an exception descriptor, sorted, and
# a fencepost), 2026-11-30. drtaeabi's unwinder asks the kernel for a frame's descriptor (UserSvr::ExceptionDescriptor,
# by code segment); where the kernel has no code segment for a ROM image (euser, which every process has from the
# start) it now looks here, as Symbian's own unwinder does (symaehabi/symbian_support.cpp SearchEST)
python3 - tools/rombuild.py <<'PYEST'
import sys
p = sys.argv[1]
t = open(p).read()
old_add = "        self.rom += hdr\n        self.rom += payload\n"
old_fin = "        # A whole number of pages, as a real rombuild image: the bootstrap's ROM bank size (-> the super page's\n"
for o in (old_add, old_fin):
    if t.count(o) != 1:
        sys.exit(f"ui layer: {p}: not the expected rombuild.py ({o.strip()[:40]})")
t = t.replace(old_add, old_add +
    "        if exc_desc:                       # FP_Symbian ui layer: for the ROM exception search table\n"
    "            self.__dict__.setdefault('exc_code_addrs', []).append(code_addr)\n")
t = t.replace(old_fin,
    "        # FP_Symbian ui layer: the ROM exception search table (TRomHeader @188): count, sorted code addresses, fencepost\n"
    "        exc = sorted(getattr(self, 'exc_code_addrs', []))\n"
    "        if exc:\n"
    "            align4(self.rom)\n"
    "            est = self.lin(len(self.rom))\n"
    "            self.rom += struct.pack('<I', len(exc)) + struct.pack(f'<{len(exc)}I', *exc) + struct.pack('<I', 0xFFFFFFFF)\n"
    "            struct.pack_into('<I', self.rom, 188, est)\n" + old_fin)
open(p, "w").write(t)
print(f"ui layer: {p}: + the ROM exception search table")
PYEST
# emitter/build_mmp.py: a component's static archives ("archives" in its registry entry, e.g. newlib's libc.a and
# libm.a for the Java runtime: its string, formatting and maths functions, apps/fpjava), linked before libgcc
# (2026-11-30, J2ME)
python3 - emitter/build_mmp.py <<'PYARC'
import sys
p = sys.argv[1]
t = open(p).read()
old = "        archives = [*([_libsupcxx()] if rtti and not comp.get(\"cxx_runtime\") else []), BE._libgcc()]\n"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no archives line as expected")
t = t.replace(old, "        archives = [*([_libsupcxx()] if rtti and not comp.get(\"cxx_runtime\") else []),\n"
                   "                    *comp.get(\"archives\", []), BE._libgcc()]\n")
open(p, "w").write(t)
print(f"ui layer: {p}: + components' static archives")
PYARC
# a DLL built without RTTI exports real typeinfo: root classes in place of the unimplemented-export stub
# (emitter_typeinfo.py says why: Quickoffice crashed in a dynamic_cast that walked to CCoeControl's)
python3 "$HERE/emitter_typeinfo.py" emitter/build_mmp.py || { echo "ui layer: emitter_typeinfo failed" >&2; exit 1; }
mkdir -p toolchain/shims_ui
cp -r "$HERE"/shims/. toolchain/shims_ui/
# the N8 headers in shims/inc keep their own names (SendUi.h, CMessageData.h ...) and the sources that include them
# write some in lower case (<sendui.h>): a lower-case link beside each (the volume tells case apart; 2026-12-07)
# Headers only (.h, .hrh, .inl): a .rsg here is a mixed-case name over the resource compiler's lower-case file in
# .epoc32/include, and a link by the lower-case name made it include itself (2026-12-07, FULL=1: the PNG and JPEG
# codecs); such links left by earlier builds go first
for _l in toolchain/shims_ui/inc/*.rsg; do
	[ -L "$_l" ] && rm -f "$_l"
done
for _h in toolchain/shims_ui/inc/*.h toolchain/shims_ui/inc/*.hrh toolchain/shims_ui/inc/*.inl; do
	[ -e "$_h" ] || continue
	_l="toolchain/shims_ui/inc/$(basename "$_h" | tr 'A-Z' 'a-z')"
	[ -e "$_l" ] || ln -s "$(basename "$_h")" "$_l"
done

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
# and the components step through mmp_watchdog.sh (it says why: build_mmp.py can hang under Rosetta)
t = t.replace(old_c, "step components bash toolchain/shims_ui/mmp_watchdog.sh $BUILD_KEYS")
# the resources step compiles every component's .rss in COMPONENTS order; base components that include
# <avkon.rsg> (aknnotifyplugin2, servicehandler) run before the avkon component that generates it.
# Split the step: avkon's resources first (so avkon.rsg exists), then the rest.
old_r = "step resources python3 emitter/build_mmp.py --rsc $KEYS"
if t.count(old_r) != 1:
    sys.exit(f"ui layer: {p} is not the expected build-steps.sh (resources)")
# On a fresh volume avkon.rss itself stops at <eikctl.rsg> (2026-12-07, FULL=1): a first pass over every resource that
# keeps going past failures writes the headers there are, then avkon's, then all again
t = t.replace(old_r, "step resources-first sh -c \"python3 emitter/build_mmp.py --rsc $KEYS || true\"\n"
              "step resources-avkon python3 emitter/build_mmp.py --rsc avkon\n"
              "step resources python3 emitter/build_mmp.py --rsc $KEYS")
open(p, "w").write(t)
print(f"ui layer: {p}: rsc_only components -> resources step only; components step under mmp_watchdog.sh")
print(f"ui layer: {p}: resources step split: avkon first (avkon.rsg), then all")
PY
cp "$HERE/mmp_watchdog.sh" toolchain/shims_ui/mmp_watchdog.sh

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
             f" {A}/Iconlist3.txt aknmemorycardui.mbg {A}/smileyiconlist2.txt smiley.mbg\n"
             # the icon-id headers of S60's Settings (GS) and About, from their bld.infs' mifconv extensions (2026-12-05)
             "step ui-mbg-gs python3 toolchain/shims_ui/mkmbg.py --bldinf .epoc32/include"
             + "".join(f" src/oss.FCL.sf.mw.gsprofilesrv/gssettingsuis/Gs/{d}/bld.inf"
                       for d in ("GSFramework", "GSGenPlugin", "GSPrslnPlugin", "GSAppsPlugin", "GSAdminPlugin",
                                 "GSDeviceManagementPlugin"))
             + " src/oss.FCL.sf.app.utils/extras/about/group/bld.inf"
             + " src/oss.FCL.sf.app.utils/extras/about/aboutgsplugin/group/bld.inf"
             + " src/oss.FCL.sf.mw.inputmethods/textinput/GSLangPlugin/bld.inf\n"
             # the S60 applications' (Calculator, Notepad, File Browser; 2026-12-06): s60apps.py
             "step ui-mbg-apps python3 /fpsym/layers/ui/s60apps.py mbg .epoc32/include\n"
             # NeoSymbian's tools (build/third_party/neosymbian, Apache-2.0), unchanged, run from the volume's root as in
             # their build: Avkon's icon file (every avkon.mbg id, transparent placeholders and a few drawn), and the
             # default skin package compiled with Nokia's own skin descriptor compiler, built for the host from the
             # release (items without artwork dropped). Without a skin the skin server leaves its shared chunk
             # uninitialised; without the icon file every Avkon icon lookup leaves.
             "step ui-icons python3 /fpsym/third_party/neosymbian/tools/mif.py\n"
             # and our notes' and queries' pictures in it, over NeoSymbian's discs (skin/fpavkon.py, 2026-12-06)
             "step ui-icons-fp python3 /fpsym/layers/ui/skin/fpavkon.py\n"
             # the skin: skin_gen.py run by our skin/fpskin.py, which adds our artwork for the S60 look's items. The skin
             # compiler's build includes bldvariant.hrh, which names ProductVariant.hrh: exported in lower case only, and
             # the casefix step that adds the mixed-case name comes later (2026-12-07: a FULL=1 build stopped here)
             "step ui-skin-case sh -c '[ -e .epoc32/include/ProductVariant.hrh ] || "
             "ln -s productvariant.hrh .epoc32/include/ProductVariant.hrh'\n"
             "step ui-skin python3 /fpsym/layers/ui/skin/fpskin.py\n"
             # and the dark skin, a second package (Settings > Display > Dark mode, 2026-12-06)
             "step ui-skin-dark python3 /fpsym/layers/ui/skin/fpskin.py --dark\n")
open(p, "w").write(t.replace(old, new))
print(f"ui layer: {p}: + steps ui-mbg, ui-icons, ui-skin, ui-skin-dark")
PY
# the FEP framework's repository (0x10272618): the release's, with a default FEP and its "on" state. CONE loads the FEP
# named there into every application (CCoeEnv::EnsureCorrectFepIsLoadedL); the release names none, so each app's FEP
# loader left KErrNotFound and no FEP ran. Ours is apps/fpfep (the right soft key deletes in an editor with text):
# "::<implementation UID>" (CONE FepName::UidFromNameL), and 0x1002 ERepositoryKey_DefaultOnState = 1 (fepbase starts
# a FEP off without it). UTF-16, as the release's
python3 - src/oss.FCL.sf.mw.inputmethods/fep/frontendprocessor/group/10272618.txt toolchain/shims_ui/10272618.txt <<'PYFEP'
import sys
src, dst = sys.argv[1:]
t = open(src, "rb").read().decode("utf-16")
if t.count("[Main]") != 1:
    sys.exit(f"ui layer: {src}: no [Main] section")
t = t.replace("[Main]", "[Main]\r\n0x1001 string \"::E0FB0021\" 0\r\n0x1002 int 1 0", 1)
open(dst, "wb").write(t.encode("utf-16"))
print(f"ui layer: {dst}: default FEP ::E0FB0021 (apps/fpfep), on")
PYFEP
# kernel/build_rom.sh: the central repository's initialisation files, in the server's private directory on Z:
# (CONE's FEP framework repository: fepbase's 10272618.txt, UTF-16, read by centralrepositorysrv.exe)
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    --xinfo 'databss="
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build_rom.sh")
add = ("    --data 'Private\\10202be9\\10272618.txt=toolchain/shims_ui/10272618.txt' \\\n"
       # fepbase's other two repositories (2026-11-30): a FEP's CCoeFep::BaseConstructL opens the FEP-specific
       # settings (0x10009793, CFepSettingsTracker) with CRepository::NewL; without it every FEP left KErrNotFound
       # in each application's CCoeFepLoader and none ran. 0x10272619: the FEP framework's own
       "    --data 'Private\\10202be9\\10009793.txt=src/oss.FCL.sf.mw.inputmethods/fep/frontendprocessor/group/10009793.txt' \\\n"
       "    --data 'Private\\10202be9\\10272619.txt=src/oss.FCL.sf.mw.inputmethods/fep/frontendprocessor/group/10272619.txt' \\\n"
       "    --data 'Private\\10205054\\features.dat=toolchain/shims_ui/features.dat' \\\n"
       # the installed languages (SysLangUtil::GetInstalledLanguages, read by akncapserver's PublishInstalledLanguagesL;
       # a missing file is KErrNotFound and akncapserver's construction leaves): English only, for now
       "    --data 'resource\\bootdata\\languages.txt=toolchain/shims_ui/languages.txt' \\\n"
       # Avkon's local variation settings (KCRUidAvkon) and the skin settings (KCRUidPersonalisation): every Avkon
       # app and the skin server open them with CRepository::NewL, unguarded; both are in the release
       "    --data 'Private\\10202be9\\101F876E.txt=src/oss.FCL.sf.mw.classicui/uifw/AvKon/CenRep/101F876E.txt' \\\n"
       "    --data 'Private\\10202be9\\101F876F.txt=src/oss.FCL.sf.mw.uiresources/skins/AknSkins/CenRep/101F876F.txt' \\\n"
       # the repositories generated from the release's .crml definitions (crml2txt.py, from NeoSymbian): the FEP,
       # themes, kinetic scrolling (off), orientation, wallpaper, DRM, profiles, test hooks, disk levels, icon config
       "    --data 'Private\\10202be9\\101F876D.txt=toolchain/shims_ui/cenrep/101F876D.txt' \\\n"
       "    --data 'Private\\10202be9\\102818E8.txt=toolchain/shims_ui/cenrep/102818E8.txt' \\\n"
       "    --data 'Private\\10202be9\\102818EB.txt=toolchain/shims_ui/cenrep/102818EB.txt' \\\n"
       "    --data 'Private\\10202be9\\20021192.txt=toolchain/shims_ui/cenrep/20021192.txt' \\\n"
       "    --data 'Private\\10202be9\\200159ED.txt=toolchain/shims_ui/cenrep/200159ED.txt' \\\n"
       "    --data 'Private\\10202be9\\10282CB2.txt=toolchain/shims_ui/cenrep/10282CB2.txt' \\\n"
       "    --data 'Private\\10202be9\\10205CA7.txt=toolchain/shims_ui/cenrep/10205CA7.txt' \\\n"
       "    --data 'Private\\10202be9\\101F8798.txt=toolchain/shims_ui/cenrep/101F8798.txt' \\\n"
       "    --data 'Private\\10202be9\\2001844B.txt=toolchain/shims_ui/cenrep/2001844B.txt' \\\n"
       "    --data 'Private\\10202be9\\10205056.txt=toolchain/shims_ui/cenrep/10205056.txt' \\\n"
       "    --data 'Private\\10202be9\\1028583D.txt=toolchain/shims_ui/cenrep/1028583D.txt' \\\n"
       # Phorepoc's starter's list (shims/bootui.txt): the UI's servers in order, then the first app
       "    --data 'sys\\data\\bootui.txt=toolchain/shims_ui/bootui.txt' \\\n"
       # the time placeholder build/tools/settime.py fills before a run, fptime reads at start (apps/fptime)
       "    --data 'sys\\data\\fpsym_time.txt=toolchain/shims_ui/fpsym_time.txt' \\\n"
       # Avkon's icon file and the default skin package (the ui-icons and ui-skin steps, NeoSymbian's tools)
       "    --data 'resource\\apps\\avkon2.mif=emitter/avkon2.mif' \\\n"
       "    --data 'private\\10207114\\import\\101f84b9\\series60skin.skn=emitter/skin/series60skin.skn' \\\n"
       "    --data 'private\\10207114\\import\\101f84b9\\series60skin.mif=emitter/skin/series60skin.mif' \\\n"
       "    --data 'private\\10207114\\import\\101f84b9\\series60skin.mbm=emitter/skin/series60skin.mbm' \\\n"
       # the dark skin package (the ui-skin-dark step; apps/fpgsplugin switches to it)
       "    --data 'private\\10207114\\import\\e0fb008f\\series60skin.skn=emitter/skin_dark/series60skin.skn' \\\n"
       "    --data 'private\\10207114\\import\\e0fb008f\\series60skin.mif=emitter/skin_dark/series60skin.mif' \\\n"
       "    --data 'private\\10207114\\import\\e0fb008f\\series60skin.mbm=emitter/skin_dark/series60skin.mbm' \\\n"
       # BAFL's system sounds: the release's .cre (its .txt has CRLF line ends converted inside UTF-16: corrupt)
       "    --data 'Private\\10202be9\\100048aa.cre=src/oss.FCL.sf.os.ossrv/lowlevellibsandfws/apputils/group/100048aa.cre' \\\n")
open(p, "w").write(t.replace(old, add + old))
print(f"ui layer: {p}: + Private\\10202be9\\10272618.txt, Private\\10205054\\features.dat")
PY
# kernel/build_rom.sh: the Symbian^3 menu's data (docs/ui-roadmap.md, step 3.0, 2026-12-02): the matrix menu's suites
# (its private Z:\private\101F4CD2\import\suites, the non-touch folder suite as foldersuite\items.xml, as its bld.inf
# exports it without __PEN_SUPPORT), the Menu Content Service's root folder (Z:\private\200113DD\content) and the two
# repositories the menu opens unguarded: KCRUidMenu (crml2txt.py) and the matrix menu's own 0x20012474 (no .crml in
# the release, only a spreadsheet: an empty repository that anyone may write, shims/20012474.txt)
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    --xinfo 'databss="
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build_rom.sh")
import os, re
# every z:/ file the PRJ_EXPORTS of these bld.infs name, as abld would have put it into the ROM's Z: (the last line wins
# for a target, as with the #ifdef/#else pairs of foldersuite: the non-touch items, the real menu content)
BLDINFS = ["src/oss.FCL.sf.app.homescreen/menufw/menusuites/group/bld.inf",
           "src/oss.FCL.sf.app.homescreen/menufw/menusuites/foldersuite/group/bld.inf",
           "src/oss.FCL.sf.app.homescreen/menufw/menufwui/mmwidgets/group/bld.inf"]
zfiles = {}
for b in BLDINFS:
    inexp = False
    for line in open(b, encoding="latin-1"):
        line = line.split("//")[0].strip()
        if line.upper().startswith("PRJ_"):
            inexp = line.upper() == "PRJ_EXPORTS"
            continue
        parts = line.split()
        if not inexp or len(parts) != 2 or not parts[1].lower().startswith("z:/"):
            continue
        src = os.path.normpath(os.path.join(os.path.dirname(b), parts[0]))
        if not os.path.isfile(src):
            sys.exit(f"ui layer: {b}: {parts[0]} is missing")
        zfiles[parts[1][3:].replace("/", "\\").lower()] = src
# the software version (SysUtil::GetSWVersion: Z:\resource\versions\sw.txt), new in every build. apparc keeps its app
# list on C: (\private\10003a3f\AppsListCache) and restores it at start while this version is the same; without the
# file it always did, so on the phone's persistent C: (on the memory card) a ROM's new applications were unknown until
# the next rescan, and the menu (matrixmenu) ended at once with KErrNotFound (2026-12-02)
import datetime
ver = "0.0.0"
for vf in ("/fpsym/boards/ums9117/VERSION",):
    if os.path.isfile(vf):
        ver = open(vf).read().strip()
stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%d-%m-%y %H:%M")
open("toolchain/shims_ui/sw.txt", "wb").write(("V " + ver + "\n" + stamp + "\nFP_Symbian").encode("utf-16"))
zfiles["resource\\versions\\sw.txt"] = "toolchain/shims_ui/sw.txt"
# the Menu Content Service's root folder: ours (menu/matrixmenudata.xml: our applications), not the release's
# (ClearlyU, the bitmap font with the Hebrew letters, is on C: with CEUROPE.GDR: build-steps.sh's c-drive step below.
# In Z: it brought fntstr down at boot, KERN-EXEC 3 in every UI process: the XIP-ROM font path's alignment bug)
# and the menu's icons for our applications and folders (menu/fpmenuicons.py, drawn at build time)
import subprocess
subprocess.run(["python3", "/fpsym/layers/ui/menu/fpmenuicons.py", "toolchain/shims_ui/fpmenuicons.mif",
                "--each", "toolchain/shims_ui"], check=True)
zfiles["resource\\apps\\fpmenuicons.mif"] = "toolchain/shims_ui/fpmenuicons.mif"
# and each of them alone, for the applications' own registrations (apps/<app>/<app>_loc.rss: name and icon in apparc)
for _icon in ("files", "notepad", "documents", "clock", "pdf", "snake", "sysinfo", "java", "gallery"):
    zfiles["resource\\apps\\fp_" + _icon + ".mif"] = "toolchain/shims_ui/fp_" + _icon + ".mif"
# the menu itself (matrixmenu, "Menu"): its registration names \resource\apps\matrixmenu.mif, which the release
# makes from SVG and this build did not have: Active applications showed it as an empty square (2026-12-03)
zfiles["resource\\apps\\matrixmenu.mif"] = "toolchain/shims_ui/fp_applications.mif"
# S60's Settings (GS) and About: the icon files their sources open (z:gsfwicon.mbm and the like; an id from 16384 on is
# read from the .mif of the same name), which the release makes with mifconv from artwork it does not have. Without
# them every plug-in's icon left, and the default icon too (2026-12-05). Our own drawings, an id count per bld.inf
import importlib.util
_spec = importlib.util.spec_from_file_location("fpmenuicons", "/fpsym/layers/ui/menu/fpmenuicons.py")
_fpm = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_fpm)
_tiles = {name: _fpm.draw(top, bottom, picto) for name, top, bottom, picto in _fpm.ICONS}
for _mif, _icon, _count in (("gsfwicon", "settings", 2), ("gsgenplugin", "settings", 1),
                            ("gsprslnplugin", "settings", 1), ("gsappsplugin", "applications", 2),
                            ("gsadminplugin", "settings", 1), ("gsdevicemanagementplugin", "settings", 1),
                            ("aboutgsplugin", "sysinfo", 1), ("about", "sysinfo", 2), ("gslangplugin", "settings", 1)):
    _fpm.write_mif("toolchain/shims_ui/" + _mif + ".mif", [_tiles[_icon]] * _count)
    zfiles["resource\\apps\\" + _mif + ".mif"] = "toolchain/shims_ui/" + _mif + ".mif"
# About's Settings plug-in opens its texts from \resource\plugins (KDC_ECOM_RESOURCE_DIR); its mmp names no TARGETPATH
# for them, and this build put them in \resource\apps: the plug-in's construction left, and About was not in Device
# management (2026-12-06)
zfiles["resource\\plugins\\aboutgspluginrsc.rsc"] = "emitter/rsc/resource/apps/aboutgspluginrsc.rsc"
# ... and its Hebrew one beside it (fpi18n.py writes it before the ROM is made): BaflUtils::NearestLanguageFile looks
# for the .r57 in the folder of the .rsc it is given, and Settings showed "About" in English (the phone, 2026-12-07)
zfiles["resource\\plugins\\aboutgspluginrsc.r57"] = "emitter/rsc/resource/apps/aboutgspluginrsc.r57"
# the S60 applications from the release (components_ui.py, 2026-12-06): their icon files (s60apps.py), and Notepad's
# secure database policy (DBMS: the notes are in SECURE[101F8878]; without the policy the database is not opened).
# The policy is the release's own compiled file (binary in the N8 release's licenses.tsv, beside its source text)
subprocess.run(["python3", "/fpsym/layers/ui/s60apps.py", "mif", "toolchain/shims_ui/s60apps"], check=True)
for _mif in sorted(os.listdir("toolchain/shims_ui/s60apps")):
    zfiles["resource\\apps\\" + _mif] = "toolchain/shims_ui/s60apps/" + _mif
zfiles["private\\100012a5\\policy\\101f8878.spd"] = "src/n8.app.organizer/organizer/notepad/notepad1/DBMS/101F8878.SPD"
# the empty Writer document and Calc spreadsheet for File manager's Options > New file (mktemplates.py)
subprocess.run(["python3", "/fpsym/layers/ui/mktemplates.py", "toolchain/shims_ui/templates"], check=True)
for _t in ("new.docx", "new.xlsx"):
    zfiles["resource\\fpsym\\" + _t] = "toolchain/shims_ui/templates/" + _t
# ClearlyU (the Hebrew font) as a plain file: fbserv scans only \resource\fonts, so the XIP-ROM font path never sees
# it here. FP Word copies it to C:\resource\fpfonts when a C: made before it lacks it (the phone's card C.IMG)
# The system font: DejaVu Sans Condensed, regular and bold (FreeType, components_ui.py "freetype"), in
# \resource\fonts, so that every application has the Hebrew letters (2026-12-03; until then only Word, with
# ClearlyU, and every other text field showed squares). fbserv picks it for every font Avkon asks for. Plain DejaVu Sans
# (tried the same day) was too wide for the UI's layouts: the menu's names cut, "Menu" over "Calculator" on the idle
# screen. FreeType works since esock's TSockAddr (2026-12-03)
TTF = "src/oss.FCL.sf.os.textandloc/fontservices/referencefonts/truetype/"
zfiles["resource\\fonts\\dejavusanscondensed.ttf"] = TTF + "DejaVuSansCondensed.ttf"
zfiles["resource\\fonts\\dejavusanscondensed-bold.ttf"] = TTF + "DejaVuSansCondensed-Bold.ttf"
# and DejaVu Sans Mono, the font eshell's console asks for by name (a proportional one broke its columns)
zfiles["resource\\fonts\\dejavusansmono.ttf"] = TTF + "DejaVuSansMono.ttf"
zfiles["resource\\fpfonts\\clearlyu.gdr"] = "src/oss.FCL.sf.os.textandloc/textrendering/textformatting/testfont/clearlyu.gdr"
zfiles["private\\200113dd\\content\\matrixmenudata.xml"] = "/fpsym/layers/ui/menu/matrixmenudata.xml"
# and the names in it, in English (01, in place of the release's DTD) and Hebrew (57): the Menu Content Service takes
# <its folder>\\<User::Language()>\\matrixmenudata.dtd (xcfw); without a 57 one the Hebrew menu showed the entities' names
for _lang in ("01", "57"):
    zfiles["private\\200113dd\\content\\" + _lang + "\\matrixmenudata.dtd"] = "/fpsym/layers/ui/menu/matrixmenudata_" + _lang + ".dtd"
add = "".join(f"    --data '{z}={src}' \\\n" for z, src in sorted(zfiles.items()))
add += (
       # the suite's resource names: CHnMdLocalization reads the .rsg beside the .rsc at run time (menusuites.iby has
       # it too); without it every localised text of the suite left KErrGeneral and the menu exited
       "    --data 'resource\\apps\\foldersuite.rsg=.epoc32/include/foldersuite.rsg' \\\n"
       "    --data 'Private\\10202be9\\101F8847.txt=toolchain/shims_ui/cenrep/101F8847.txt' \\\n"
       # the keylock configuration (KCRUidLockConf, crml2txt.py): aknoldstylenotif's keylock notifier opens it unguarded
       "    --data 'Private\\10202be9\\10283322.txt=toolchain/shims_ui/cenrep/10283322.txt' \\\n"
       "    --data 'Private\\10202be9\\20012474.txt=toolchain/shims_ui/20012474.txt' \\\n"
       # the Settings application's (KCRUidMiscSettings) and its language plug-in's repositories (crml2txt.py,
       # 2026-12-06): until now only made, not in the ROM, and the language plug-in's construction left;
       # File manager's (1020506B, 2026-12-07); S60's Calendar's (2026-12-08): its UI (101F874B), the Calendar
       # server (10003A5B) and the missed alarm store (2001111B)
       + "".join(f"    --data 'Private\\10202be9\\{u}.txt=toolchain/shims_ui/cenrep/{u}.txt' \\\n"
                 for u in ("1000A82B", "101F8780", "101F877C", "1020503B", "101F8763", "101F8770", "1020506B",
                           "101F874B", "10003A5B", "2001111B")))
open(p, "w").write(t.replace(old, add + old))
print(f"ui layer: {p}: + the menu's suites, content and repositories")
PY
# kernel/build_rom.sh: an S60 window server configuration instead of minigui's (shims/wsini_s60.ini): the same
# three lines, plus screen mode 1 = 240x320 with the S60 screen style QVGA1. Avkon (AknLayoutConfig.cpp) reads
# S60_SCR_STYLE_NAMEn from z:\system\data\wsini.ini to pick the layout instance; without it no instance matched and
# akncapserver.exe panicked CdlEng 7 (ECdlEngPanic_NoInstanceLoaded) (emulator, 2026-11-28). From S60's
# uiconfig/s60config/src/hw_wsini.ini, without the plug-ins we do not build.
# ABSOLUTEFADING (2026-12-08), as in hw_wsini.ini: Avkon fades and unfades on the assumption that a window is faded or
# not; without it the window server counts the requests (CWsClientWindow::SetFaded), CAknSgcClient passes every
# "fade" on even when the system is faded already, and an "unfade" short of the count left every window faded for
# good: after Perfmon's start (its "CPU Time not supported" note) the whole screen stayed faded, even after its exit
# (the phone: "blurred", washed out in the light look; reproduced on the emulator, 2026-12-08).
python3 - kernel/build_rom.sh <<'PY2'
import sys
p = sys.argv[1]
t = open(p).read()
old = "'/windowing/windowserver/minigui/group/wsini_minigui-stripped.ini'"
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: expected minigui's wsini.ini line once, found {t.count(old)}")
t = t.replace("--data 'System\\Data\\wsini.ini='$G" + old, "--data 'System\\Data\\wsini.ini=toolchain/shims_ui/wsini_s60.ini'")
if "wsini_s60.ini" not in t:
    sys.exit(f"ui layer: {p}: the wsini.ini line is not in the expected form")
open(p, "w").write(t)
print(f"ui layer: {p}: System\\Data\\wsini.ini <- toolchain/shims_ui/wsini_s60.ini")
PY2
# the Nokia 215's keypad driver in its S60 key mode (FPSYM_S60_KEYS, build/boards/ums9117/specific/keypad.cpp says
# what changes): only on that board, whose kernel/link_ekern.sh (the board's own) compiles keypad.cpp
if grep -q "keypad.cpp" kernel/link_ekern.sh; then
	python3 - kernel/link_ekern.sh <<'PYKEYS'
import sys
p = sys.argv[1]
t = open(p).read()
old = "EXTRA=(-march=armv7-a "
if t.count(old) != 1:
    sys.exit(f"ui layer: {p}: no EXTRA=(-march=armv7-a ... line")
open(p, "w").write(t.replace(old, "EXTRA=(-DFPSYM_S60_KEYS -march=armv7-a ", 1))
print(f"ui layer: {p}: + -DFPSYM_S60_KEYS")
PYKEYS
fi
# ELOCAL.FSY from the release's FAT32 file system (sfat32, efat32.mmp's sources) in place of FAT16-only sfat: memory
# cards come formatted FAT32 (2026-11-30, the SD card, docs/work-plan.md task 1a). The same plug-in name, UID and file
# system name ("Fat"), so estart.txt is unchanged; sfat32 also mounts the FAT16 C: drive
python3 - emitter/build_elocal_fsy.py <<'PYFAT32'
import sys
p = sys.argv[1]
t = open(p).read()
old_src = t[t.index("SOURCES = [os.path.join(SFAT, f + \".cpp\") for f in"):t.index("# Same statically-linked C++ runtime")]
new_src = """SOURCES = [os.path.join(SFAT, f + ".cpp") for f in
           ("fat_config", "sl_dir", "sl_disk", "sl_drv", "sl_file", "sl_fmt", "sl_fsy", "sl_main", "sl_mnt",
            "sl_utl", "sl_vfat", "sl_cache", "sl_fatcache", "sl_leafdir_cache", "sl_dir_cache",
            "sl_fatmisc32", "sl_bpb32", "fat_table32", "ram_fat_table32", "sl_scan32", "sl_mnt32",
            "sl_fatcache32")] + [os.path.join(FS, "fs_utils", f + ".cpp") for f in ("filesystem_utils", "bit_vector")]
# FP_Symbian ui layer: sfat32 (efat32.mmp's sources), FAT12/16/32
"""
old_sfat = 'SFAT = os.path.join(FS, "sfat")\n'
old_inc = '    f"-I{os.path.join(FS, \'sfile\')}", f"-I{os.path.join(FS, \'inc\')}",\n'
for o in (old_sfat, old_inc):
    if t.count(o) != 1:
        sys.exit(f"ui layer: {p}: not the expected build_elocal_fsy.py ({o.strip()[:40]})")
t = t.replace(old_src, new_src)
t = t.replace(old_sfat, 'SFAT = os.path.join(FS, "sfat32")\n')
t = t.replace(old_inc, old_inc + '    "-iquote", os.path.join(FS, "fs_utils"), f"-I{os.path.join(FS, \'fs_utils\')}",\n')
open(p, "w").write(t)
print(f"ui layer: {p}: ELOCAL.FSY from sfat32 (FAT32)")
PYFAT32
# NeoSymbian's fixes to the UI packages (patches_neosymbian/README.md: what each is, its origin commit and licence),
# on clean copies of the files; the steps below that edit a copy take it from neopatch.py too
python3 "$HERE/neopatch.py" --all
# libgcc's ARM unwinder with Symbian's reading of a catch clause's type, which drtaeabi links before libgcc
# (libgcc_symbian.py says why: every typed catch in a program Symbian's tools built crashed, a TRAP among them)
python3 "$HERE/libgcc_symbian.py" "$(/opt/arm-gnu/bin/arm-none-eabi-gcc -marm -march=armv5te -print-libgcc-file-name)" \
    /build/.fpsym/libgcc_symbian.a || { echo "ui layer: libgcc_symbian failed" >&2; exit 1; }
# the central repository files the UI start-up opens, from the release's own .crml definitions (crml2txt.py, from
# NeoSymbian, Apache-2.0) in place of hand-written ones
python3 "$HERE/crml2txt.py" . toolchain/shims_ui/cenrep
# old .sis packages into the ROM (Z:), unpacked as the installer would have (sis_rom.py, NeoSymbian's sis.py): none since
# 2026-11-30 (DEdit was the one; our own editor, fpedit, took its place)
SISLINES=$(python3 "$HERE/sis_rom.py" "$HERE/sis/packages.txt" /build/.sis-build) || { echo "ui layer: sis_rom failed" >&2; exit 1; }
# RVCT 2.2's run-time support DLLs, the release's prebuilt ones (kernelhwsrv compsupp/rt_2_2.zip, armv5/urel; Nokia,
# EPL-1.0): an app built with RVCT 2.2 (most S60 3rd Edition .sis, DEdit too) imports drtrvct2_2.dll and
# dfprvct2_2.dll by name. They import euser only (dfprvct2_2: drtrvct2_2) and carry capabilities ALL. On Z: as plain
# files, like the packages' own images: the loader reads a ROM file without KEntryAttXIP as an E32 image (sf_cache.cpp)
RTLINES=$(python3 - /work/src/oss.FCL.sf.os.kernelhwsrv/kernel/eka/compsupp/rt_2_2.zip /build/.sis-build/rt_2_2 <<'PYRT'
import os, sys, zipfile
z, out = sys.argv[1:]
os.makedirs(out, exist_ok=True)
for n in ("drtrvct2_2.dll", "dfprvct2_2.dll"):
    p = os.path.join(out, n)
    with open(p, "wb") as fh:
        fh.write(zipfile.ZipFile(z).read("armv5/urel/" + n))
    print(f"    --data 'sys\\bin\\{n}={p}' \\")
PYRT
) || { echo "ui layer: rt_2_2.zip failed" >&2; exit 1; }
SISLINES="$SISLINES
$RTLINES"
python3 - kernel/build_rom.sh "$SISLINES" <<'PY3'
import sys
p, lines = sys.argv[1], sys.argv[2]
# no empty line: it would end the rombuild command's continuation (2026-11-30: with no .sis package left, SISLINES
# was empty and the line before RTLINES broke the phone's ROM step, "--data: command not found")
lines = "\n".join(l for l in lines.split("\n") if l.strip())
t = open(p).read()
old = "    --xinfo 'databss="
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build_rom.sh (sis)")
open(p, "w").write(t.replace(old, lines + "\n" + old))
print(f"ui layer: {p}: + {lines.count('--data')} files of old .sis packages on Z:")
PY3
# the feature manager's ROM feature file (mkfeatures.py says why and what is in it)
python3 "$HERE/mkfeatures.py" toolchain/shims_ui/features.dat
# clean copies of the files the start-up diagnostics (diag_*.py, removed 2026-12-07: every dialog, soft key, editor,
# key event and apparc request went to the debug port, which slowed menus and dialogs on the phone) patched in earlier
# builds: the volume keeps src/ between builds
CDLENG=src/oss.FCL.sf.mw.uiresources/layouts/cdl/CdlEngine/src/CCdlEngine.cpp
cp "/work/$CDLENG" "$CDLENG"
APSSTART=src/oss.FCL.sf.mw.appsupport/appfw/apparchitecture/apserv/APSSTART.CPP
cp "/uisrc/oss.FCL.sf.mw.appsupport/appfw/apparchitecture/apserv/APSSTART.CPP" "$APSSTART"
for f in commonuisupport/uikon/coresrc/EIKENV.CPP uifw/AvKon/src/aknenv.cpp uifw/EikStd/srvuisrc/EIKSRVUI.CPP \
		uifw/AknGlobalUI/AknCapServer/src/AknCapServerEntry.cpp lafagnosticuifoundation/cone/src/COEMAIN.CPP \
		lafagnosticuifoundation/cone/src/COEFEP.CPP; do
	python3 "$HERE/neopatch.py" oss.FCL.sf.mw.classicui "$f"
done
# Nokia's Screen grabber and Perfmon (N8, 2026-12-06): their registrations without group_name, so the menu puts them in
# Applications (with it: a folder of their own that the menu did not show); Perfmon's CPU sampling thread at the lowest
# priority (patches_fpsym/n8.app.rndtools.patch says why)
for f in rndtools/perfmon/data/perfmon_reg.rss rndtools/screengrabber/data/screengrabber_reg.rss \
		rndtools/perfmon/src/perfmon_model.cpp rndtools/screengrabber/src/SGModel.cpp \
		rndtools/filebrowser/inc/FBFileUtils.h rndtools/filebrowser/src/FBFileUtils.cpp rndtools/filebrowser/src/FBFileOps.cpp \
		rndtools/filebrowser/data/filebrowser_reg.rss rndtools/filebrowser/src/FBFileListView.cpp; do
	python3 "$HERE/neopatch.py" n8.app.rndtools "$f"
done
# clean copies of the files the removed patch_noicons.py edited in earlier builds (the volume keeps src/ between builds)
SKINSRV=src/oss.FCL.sf.mw.uiresources/skins/AknSkins/srvsrc/AknsSrv.cpp
python3 "$HERE/neopatch.py" oss.FCL.sf.mw.uiresources skins/AknSkins/srvsrc/AknsSrv.cpp
for f in uifw/AknGlobalUI/AknCapServer/src/AknEikSgcs.cpp uifw/AknGlobalUI/AknCapServer/src/AknFastswapWindowControl.cpp; do
	python3 "$HERE/neopatch.py" oss.FCL.sf.mw.classicui "$f"
done
for f in uifw/AvKon/src/AknAppUi.cpp commonuisupport/uikon/coresrc/EIKAPPUI.CPP \
		uifw/EikStd/dlgsrc/EIKDIALG.CPP uifw/EikStd/dlgsrc/EIKDPAGE.CPP uifw/EikStd/dlgsrc/EIKCAPC.CPP \
		uifw/AvKon/src/aknPopupHeadingPane.cpp uifw/AvKon/src/aknmessagequerycontrol.cpp \
		uifw/EikStd/coctlsrc/EIKEDWIN.CPP uifw/EikStd/coctlsrc/eikcba.cpp; do
	python3 "$HERE/neopatch.py" oss.FCL.sf.mw.classicui "$f"
done

# toolchain/shims/surfaceupdateclient_null.cpp (Phorepoc's null Surface Update client): SubmitUpdate, which the screen
# driver (scdv) calls when the window server has finished an update, also tells the display driver so. The Nokia 215's
# LCD is on SPI, not scanned out: its driver sent a frame every 50 ms on a timer, and a frame sent in the middle of a
# redraw showed it half done (the phone, 2026-12-02: the Options menu flickered at every arrow key). Now it sends one
# when this comes (build/boards/ums9117/specific/lcd.cpp, KFpDisplayHalFrameReady). Syborg's driver answers
# KErrNotSupported. Kept if it is there already (the volume keeps toolchain/ between builds)
python3 - toolchain/shims/surfaceupdateclient_null.cpp <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
mark = "KFpDisplayHalFrameReady"
if mark not in t:
    inc = "#include <graphics/surfaceupdateclient.h>\n"
    call = "\t// direct scanout: the pixels are already on the panel\n"
    if t.count(inc) != 1 or t.count(call) != 1:
        sys.exit(f"ui layer: {p} is not the expected surfaceupdateclient_null.cpp")
    t = t.replace(inc, inc + "#include <e32svr.h>\n#include <u32hal.h>\n"
                  "// FP_Symbian: the display driver's own HAL function (build/boards/ums9117/specific/lcd.cpp)\n"
                  "const TInt KFpDisplayHalFrameReady = 0x46500001;\n")
    t = t.replace(call, "\t// FP_Symbian (2026-12-02): an LCD that is not scanned out sends a frame now, the update being complete\n"
                  "\tUserSvr::HalFunction(EHalGroupDisplay, KFpDisplayHalFrameReady, NULL, NULL);\n" + call)
    open(p, "w").write(t)
PY

# scripts/build-steps.sh: ClearlyU (clearlyu.gdr, a Unicode bitmap font of the release, 17 pixels: Latin and the
# Hebrew letters CEUROPE.GDR lacks) on C:, not in Z: (fntstore's XIP-ROM path, see the c-drive step), and in
# \resource\fpfonts, which fbserv does not scan: in \resource\fonts it became every application's font. FP Word adds it
python3 - scripts/build-steps.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = '"Resource/Fonts/ceurope.gdr=src/oss.FCL.sf.os.graphics/graphicstest/uibench/data/CEUROPE.GDR"\n'
if t.count(old) != 1:
    sys.exit(f"ui layer: {p} is not the expected build-steps.sh (c-drive)")
open(p, "w").write(t.replace(old, old[:-1] + ' "Resource/fpfonts/clearlyu.gdr=src/oss.FCL.sf.os.textandloc/textrendering/textformatting/testfont/clearlyu.gdr"\n'))
PY

# scripts/build-steps.sh: DejaVuSans.ttf (TrueType, with Hebrew glyphs) on C: alongside CEUROPE.GDR, for the
# FreeType rasterizer (the ECOM plugin registered in components_ui.py)
# DISABLED: TTF on C: causes fbserv.exe EUSRNIMP panic — FreeType ECOM plugin has unimplemented stubs
# that fbserv hits when it discovers a .ttf file at boot.  For now only the bitmap GDR is on C:.
# python3 - scripts/build-steps.sh <<'PYFONT'
# ... (TTF patch disabled)
# PYFONT
cp "$HERE/components_ui.py" emitter/components_ui.py
cp "$HERE/components_neo.py" emitter/components_neo.py
python3 - emitter/components.py <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
anchor = "\n\ndef rom_name("
if t.count(anchor) != 1:
    sys.exit(f"ui layer: {p} is not the expected components.py")
add = ("\n\n# FP_Symbian ui layer (build/layers/ui/components_ui.py)\n"
       "import components_neo as _NEO\nCOMPONENTS.update(_NEO.COMPONENTS)\n"
       "import components_ui as _UI\nCOMPONENTS.update(_UI.COMPONENTS)\n")
open(p, "w").write(t.replace(anchor, add + anchor))
print(f"ui layer: {p}: + components_ui")
PY
python3 -c "import sys; sys.path.insert(0, 'emitter'); import components_ui as U; print('ui layer components:', ' '.join(U.COMPONENTS))"
