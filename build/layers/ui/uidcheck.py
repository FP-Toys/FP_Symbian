"""uidcheck -- FP_Symbian ui layer: every import's UID against the ROM image it names.

FP_Symbian (2026). EPL-1.0. Uses NeoSymbian's sis.py (build/third_party/neosymbian/tools/sis.py, Apache-2.0) to read
the imports, Deflate images included.

An old binary names each DLL it imports with that DLL's UID3, "sendas2{000a0000}[10204285].dll"; the loader refuses a
DLL whose UID3 differs (the import is not resolved: the program does not start). The XIP ROM builder prelinks the
ROM's own images and does not check it; a package's images on Z: as plain files (sis_rom.py) are linked at load time,
so a stand-in DLL (a `stub` component) must carry the UID3 the binaries name. NeoSymbian's romcheck checks the DLL
names and ordinals, this the UIDs.

usage (in the build volume's root, after the rom step):
    python3 uidcheck.py .ekern-build/rombuild.args        -> one line per mismatch; exit status = their number
"""
import importlib.util
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SIS = os.path.join(HERE, "..", "..", "third_party", "neosymbian", "tools", "sis.py")
spec = importlib.util.spec_from_file_location("neo_sis", SIS)
sis = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sis)


def main():
    images = {}
    for line in open(sys.argv[1]).read().split("\n"):
        if "=" in line and line.lower().startswith("sys\\bin\\"):
            name, path = line.split("=", 1)
            images[name.rsplit("\\", 1)[1].lower()] = path
    uid3 = {}
    for name, path in images.items():
        try:
            with open(path, "rb") as fh:
                uid3[name] = struct.unpack_from("<I", fh.read(12), 8)[0]
        except (OSError, struct.error):
            pass
    bad = 0
    for name, path in sorted(images.items()):
        try:
            with open(path, "rb") as fh:
                imps = sis.imports(fh.read())
        except (OSError, ValueError, struct.error):
            continue
        for dll, _ in imps:
            m = re.search(r"\[([0-9a-fA-F]{8})\]", dll)
            d = sis.base_name(dll)
            if m and d in uid3 and uid3[d] != int(m.group(1), 16):
                bad += 1
                print(f"uidcheck: {name} imports {dll}: the ROM's {d} has UID3 {uid3[d]:08x}")
    print(f"uidcheck: {len(images)} images, {bad} problems")
    sys.exit(min(bad, 255))


if __name__ == "__main__":
    main()
