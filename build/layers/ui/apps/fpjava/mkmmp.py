"""mkmmp -- FP_Symbian's Java runtime mmp (fpjava.mmp) from Phorepoc's generated one (phemidp.mmp, recipes/gen_mmp_midp.py
of Phorepoc/phejrt, after the host build: /build/jrt/j3).

FP_Symbian (2026). EPL-1.0.
    python3 mkmmp.py <phemidp.mmp> <fpjava dir> <out mmp>
Changes: Open C (libcrt0, libc, libm, libpthread, libdl) out; our POSIX layer (fpposix.c, fpsymb.cpp) and E32Main
(fpmain.cpp) in, with the shim headers (sys/statvfs.h); the target fpjava.exe; libraries euser efsrv hal ws32 fbscli.
newlib's libc.a and libm.a are the component's "archives" (components_ui.py).
"""
import os
import sys

src, fj, out = sys.argv[1:4]
lines = open(src).read().splitlines()
res = []
for l in lines:
    s = l.strip()
    if s.startswith("STATICLIBRARY"):
        continue
    if s.startswith("LIBRARY"):
        res.append("LIBRARY         euser.lib efsrv.lib hal.lib ws32.lib fbscli.lib gdi.lib")   # gdi: phehost's loading screen (CFont)
        continue
    if s.startswith("TARGET ") or s.startswith("TARGET\t"):
        res.append("TARGET          fpjava.exe")
        continue
    if s.startswith("EPOCHEAPSIZE"):
        # Phorepoc's 0x6000000 (96 MB) is more than the phone's whole RAM: RProcess::Create gave KErrTooBig (-40)
        res.append("EPOCHEAPSIZE    0x100000 0x1000000")
        continue
    if s.startswith("UID"):
        res.append("UID             0x100039CE 0xE0FB0040")
        continue
    res.append(l)
rel = os.path.relpath(fj, os.path.dirname(out))
res += ["", "// FP_Symbian: the POSIX layer and E32Main in place of Open C (apps/fpjava)",
        "SOURCEPATH      " + rel, "SOURCE          fpposix.c fpsymb.cpp fpmain.cpp",
        "USERINCLUDE     " + rel + "/shim", ""]
open(out, "w").write("\n".join(res) + "\n")
print(f"mkmmp: {out}")
