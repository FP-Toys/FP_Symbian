#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""cldc-patch -- our changes to phoneME's CLDC VM source in the jrt tree (the tree build-fpjava.sh builds), each an
exact replacement that must match once, or already be in place (the tree is kept between builds).

1. Interpreter_c.cpp, quick_native_method_entry: invoke_native_entry(..., 0, NULL, ...) passes NULL for a va_list
   argument. Since stdarg_e.h's va_list is the ARM EABI's own (a struct, patches_fpsym/oss.FCL.sf.os.ossrv.patch,
   2026-12-02: libc's vfscanf needs it), NULL does not convert: fpjava stopped compiling. With 0 arguments the list is
   never read, so an empty one is passed.

    python3 cldc-patch.py <jrt tree>      (build-fpjava.sh, before the build)
"""
import os
import sys

EDITS = [
    ("pm/cldc/src/vm/cpu/c/Interpreter_c.cpp",
     "    invoke_native_entry(native_ptr, return_type, 0, NULL, r1, r2);\n",
     "    va_list no_args = {};  // FP_Symbian: the EABI va_list is a struct, NULL does not convert (cldc-patch.py)\n"
     "    invoke_native_entry(native_ptr, return_type, 0, no_args, r1, r2);\n"),
]


def main():
    root = sys.argv[1]
    for rel, old, new in EDITS:
        path = os.path.join(root, rel)
        with open(path, newline="") as fh:
            text = fh.read()
        if new in text:
            print(f"cldc-patch: {rel}: already in place")
            continue
        if text.count(old) != 1:
            sys.exit(f"cldc-patch: {rel}: the line to replace is not there exactly once")
        with open(path, "w", newline="") as fh:
            fh.write(text.replace(old, new))
        print(f"cldc-patch: {rel}: changed")


if __name__ == "__main__":
    main()
