# NeoSymbian's fixes, one patch per package

Generated from 13 NeoSymbian commits (build/third_party/neosymbian/README.md lists them, their licences, and the
three differences from the originals), as diffs from FP_Symbian's clean release files to the final ones.
neopatch.py applies them on clean copies in every build. The changed Nokia files are EPL-2.0 (NeoSymbian's marking);
new files are Apache-2.0.

`build-emitter-toolchain.patch` is not a package's: it changes the copies of symbian-2010's build tools on the build
volume (emitter/, toolchain/, kernel/rom_args.py), applied by apply.sh with `patch -p1` in the volume's root. From
NeoSymbian/build commits f464fbd, a4a54ed, 0c18b9d, bfc3f64, 60b392c (its archives line fitted by hand) and 14d272e
(EPL-1.0): `stub` components, `c_sources`, `cxx_runtime`, `export_archives`, unwind tables, and rom_args.py's
`targettype = "dll" if "stub" in comp` (a4a54ed; added 2026-11-29, when the rom step first ran with stub components).
Ours in the same file (FP_Symbian, EPL-1.0): symcc defines `__MARM_INTERWORK__` on the user side, as Symbian's own
ARMV5 and GCCE builds do (e32toolp's COMPILER_INTERWORK_DEFINES): without it cpudefs.h's `__JUMP`/`__POPRET` return
with `mov pc, lr` and a Thumb caller (an RVCT-built .sis app) comes back in ARM state (DEdit, 2026-11-29).
Ours in `oss.FCL.sf.os.kernelhwsrv.patch` (FP_Symbian, 2026-11-30): drtaeabi.cpp's memcpy/memmove/memset/strlen are
plain loops. NeoSymbian's went through Mem::Fill/Copy/Move, which are inline and call memset/memmove/wordmove back: memset
called itself (an infinite loop, DEdit hung in it) and memmove was wordmove (word-aligned blocks only). The file says so.
