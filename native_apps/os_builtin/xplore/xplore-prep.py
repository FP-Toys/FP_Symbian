#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. The files it copies are
# X-plore's (Lonely Cat Games, Apache-2.0); the changes it makes to them are Apache-2.0 too.
#
# xplore-prep.py <X-plore checkout> <out dir> <epoc32 include dir> -- X-plore's source, ready for our (Linux) build.
# Why (2026-11-30, docs/work-plan.md task 10): X-plore was written and built on Windows. Its #include lines use '\'
# ("UI\Question.h") and any case ("HAL.h", "CoeCntrl.h"), which a Linux compiler does not find. Here a copy of its
# Include, LibSrc and LcgApps trees is made, and in it every #include gets '/' and the case of the file that is
# there: looked up beside the including file, in X-plore's own include folders (xplore.mmp's USERINCLUDE), then in
# the epoc32 include tree, one path part at a time, without regard to case. An include that is found nowhere is left
# with '/' (the compiler says which). Then xplore-fpsym.patch: FP_Symbian's changes (the messaging, contacts, calendar,
# profiles and feature discovery compiled out: this build has none of them; wchar as wchar_t under GCC; three API
# changes since the 3rd edition SDK). The X-plore checkout itself is not changed.
import os
import re
import shutil
import subprocess
import sys

SRC, OUT, EPOC_INC = sys.argv[1:4]
TREES = ("Include", "LibSrc", "LcgApps")
TEXT = (".cpp", ".c", ".h", ".hpp", ".inl", ".rss", ".rh", ".hrh", ".rls", ".loc")
USER_INC = ("Include", "LibSrc/Symbian", "LibSrc/Common", "LcgApps/src", "LcgApps/src/Explorer")
# the system include folders, as our build's platform_paths.hrh gives them, and the libc ones
SYS_INC = ("", "platform", "mw", "app", "platform/mw", "platform/app", "stdapis", "stdapis/sys", "libc")

_listing = {}


def listing(d):
    """a folder's names, lower case -> as they are"""
    if d not in _listing:
        try:
            _listing[d] = {n.lower(): n for n in os.listdir(d)}
        except OSError:
            _listing[d] = {}
    return _listing[d]


def find(base, rel):
    """rel under base, each part matched without regard to case -> the path as it is under base, or None"""
    cur, parts = base, []
    for part in rel.split("/"):
        if part in ("", "."):
            continue
        if part == "..":
            cur = os.path.dirname(cur)
            parts.append("..")
            continue
        name = listing(cur).get(part.lower())
        if name is None:
            return None
        cur = os.path.join(cur, name)
        parts.append(name)
    return "/".join(parts) if os.path.isfile(cur) else None


INCLUDE = re.compile(r'^(\s*#\s*include\s*)([<"])([^>"]+)([>"])', re.M)


def fix(path):
    text = open(path, encoding="latin-1").read()
    here = os.path.dirname(path)
    changed = [0, 0]

    def one(m):
        rel = m.group(3).replace("\\", "/")
        bases = [here] if m.group(2) == '"' else []
        bases += [os.path.join(OUT, u) for u in USER_INC] + [os.path.join(EPOC_INC, s) for s in SYS_INC]
        for b in bases:
            got = find(b, rel)
            if got is not None:
                rel = got
                break
        else:
            changed[1] += 1
        if rel != m.group(3):
            changed[0] += 1
        return m.group(1) + m.group(2) + rel + m.group(4)

    out = INCLUDE.sub(one, text)
    if out != text:
        open(path, "w", encoding="latin-1").write(out)
    return changed


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    for t in TREES:
        shutil.copytree(os.path.join(SRC, t), os.path.join(OUT, t),
                        ignore=lambda d, names: [n for n in names if os.path.isfile(os.path.join(d, n))
                                                 and not n.lower().endswith(TEXT) and not n.lower().endswith(".dta")])
    fixed = missing = files = 0
    for root, _, names in os.walk(OUT):
        for n in names:
            if n.lower().endswith(TEXT):
                f, m = fix(os.path.join(root, n))
                fixed += f
                missing += m
                files += 1
    print("xplore-prep: %d files, %d includes fixed, %d not found anywhere" % (files, fixed, missing))
    # FP_Symbian's changes to X-plore (xplore-fpsym.patch: what each is, in its own comments), on the fixed copy
    patch = os.path.join(os.path.dirname(os.path.abspath(__file__)), "xplore-fpsym.patch")
    if os.path.isfile(patch):
        r = subprocess.run(["patch", "-p1", "-s", "-d", OUT, "-i", patch])
        if r.returncode:
            sys.exit("xplore-prep: xplore-fpsym.patch did not apply")
        print("xplore-prep: xplore-fpsym.patch applied")


if __name__ == "__main__":
    main()
