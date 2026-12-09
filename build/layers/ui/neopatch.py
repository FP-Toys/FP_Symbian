"""neopatch -- FP_Symbian ui layer: put a clean copy of a source file on the build volume, with NeoSymbian's fix for it.

FP_Symbian (2026). EPL-1.0. The patches it applies are NeoSymbian's (see patches_neosymbian/README.md: their
origin commits and licence).

usage (apply.sh, in the build volume's root):
    python3 neopatch.py --all                      every file the patches touch: a clean copy, then its fix
    python3 neopatch.py <package> <file>...        these files only: a clean copy, then the fix if the patches have one

Why a clean copy each time: the build volume keeps src/ between builds (the package sync restores a package only
when its pinned commit changes), so a file is patched again from the read-only release every build. The release is
/uisrc/<package> for the UI packages (build/sources-ui.lock) and /work/src/<package> for symbian-2010's own.
The other ui-layer steps that edit a copy (patch_noicons.py, diag_eikenv.py) take their clean copy from here too, so
NeoSymbian's fix stays under them.
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PATCHES = os.path.join(HERE, "patches_neosymbian")
# FP_Symbian's own fixes to release files, in the same form (one <package>.patch each), applied after NeoSymbian's
PATCH_DIRS = [PATCHES, os.path.join(HERE, "patches_fpsym")]


def release(pkg: str) -> str:
    # /rcl3: the Symbian^3 packages of sources-rcl3.lock (2026-12-02)
    for base in ("/uisrc", "/work/src", "/rcl3"):
        if os.path.isdir(os.path.join(base, pkg)):
            return os.path.join(base, pkg)
    sys.exit(f"neopatch: {pkg} is in none of /uisrc, /work/src, /rcl3")


def sections(pkg: str) -> dict:
    """{file: [its unified-diff sections]} from <dir>/<pkg>.patch of every PATCH_DIRS entry, in that order."""
    out = {}
    for d in PATCH_DIRS:
        p = os.path.join(d, pkg + ".patch")
        if not os.path.exists(p):
            continue
        # newline="": a section for a file with CRLF line ends keeps them, or patch finds no match (2026-12-02)
        text = open(p, encoding="latin-1", newline="").read()
        for part in re.split(r"(?m)^(?=--- a/)", text)[1:]:
            out.setdefault(re.search(r"(?m)^\+\+\+ b/(\S+)", part).group(1), []).append(part)
    return out


def put(pkg: str, rel: str, fixes: dict) -> None:
    src = os.path.join(release(pkg), rel)
    dst = os.path.join("src", pkg, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.exists(src):
        shutil.copy(src, dst)
    elif os.path.exists(dst):
        os.remove(dst)  # a file the patch creates: from nothing
    for fix in fixes.get(rel, []):
        r = subprocess.run(["patch", "-p1", "-s", "-N", "--no-backup-if-mismatch", "-d", os.path.join("src", pkg)],
                           input=fix.encode("latin-1"), capture_output=True)
        if r.returncode:
            sys.exit(f"neopatch: {pkg}/{rel}: the patch does not apply:\n" + (r.stdout + r.stderr).decode()[-600:])
        print(f"neopatch: {pkg}/{rel}: fixed")


def main() -> None:
    args = sys.argv[1:]
    if args == ["--all"]:
        pkgs = sorted({f[:-len(".patch")] for d in PATCH_DIRS if os.path.isdir(d) for f in os.listdir(d)
                       if f.startswith(("oss.", "n8.")) and f.endswith(".patch")})   # build-emitter-toolchain.patch: apply.sh
        # (n8.*: the N8 release's packages in /rcl3, sources-rcl3.lock, 2026-12-07)
        for pkg in pkgs:
            fixes = sections(pkg)
            for rel in fixes:
                put(pkg, rel, fixes)
        return
    if len(args) < 2:
        sys.exit(__doc__)
    pkg, files = args[0], args[1:]
    fixes = sections(pkg)
    for rel in files:
        put(pkg, rel, fixes)


if __name__ == "__main__":
    main()
