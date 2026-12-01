#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""settime -- write this computer's time into a ROM image, for fptime to set at start.

The ui layer's ROM holds Z:\\sys\\data\\fpsym_time.txt, "FPSYMTIME 0000000000 +00000" (build/layers/ui/shims): UTC
seconds since 1970 and the local offset in seconds. ROM data files are stored as they are, so the digits are replaced in
place in the image, just before it is sent (mac/run_symboot.sh, build/run.sh). fptime (build/layers/ui/apps/fptime)
reads it at start. An image without the placeholder is left alone.
    python3 build/tools/settime.py <rom>
"""
import array
import os
import re
import struct
import sys
import time

MARK = b"FPSYMTIME "
ROM_CHECKSUM = 168          # TRomHeader::iCheckSum (rombuild.py H_iCheckSum)


def main():
    path = sys.argv[1]
    data = bytearray(open(path, "rb").read())
    # the data file's field, not fptime.exe's own "FPSYMTIME " literal (the first match in the image: writing there
    # broke fptime's file name, KErrBadName, 2026-11-30): the marker, 10 digits, a space, a sign and 5 digits
    m = re.search(re.escape(MARK) + rb"\d{10} [+-]\d{5}", bytes(data))
    if not m:
        print(f"settime: {path}: no time placeholder, left alone")
        return
    i = m.start()
    now = int(time.time())
    offset = time.localtime().tm_gmtoff
    field = f"{now:010d} {offset:+06d}".encode()
    at = i + len(MARK)
    data[at:at + len(field)] = field
    # the ROM's 32-bit word sum must stay 0: symboot refuses an image otherwise ("word sum ... want 0", the phone,
    # 2026-11-30). rombuild.py makes it so with TRomHeader::iCheckSum (@168); the new digits changed the sum, so
    # iCheckSum is worked out again the same way
    if len(data) % 4 == 0 and len(data) > ROM_CHECKSUM + 4:
        struct.pack_into("<I", data, ROM_CHECKSUM, 0)
        words = array.array("I", bytes(data))
        if sys.byteorder != "little":
            words.byteswap()
        struct.pack_into("<I", data, ROM_CHECKSUM, (-sum(words)) & 0xFFFFFFFF)
    # a new file, then a rename: run_symboot.sh refreshes the time while the phone's loader may be reading the image
    tmp = path + ".settime"
    open(tmp, "wb").write(bytes(data))
    os.replace(tmp, path)
    print(f"settime: {path}: {time.strftime('%Y-%m-%d %H:%M:%S')} (UTC{offset // 3600:+d})")


if __name__ == "__main__":
    main()
