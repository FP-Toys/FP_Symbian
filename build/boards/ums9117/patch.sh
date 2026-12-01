#!/bin/sh
# patch.sh -- the ums9117 board's changes to the copies of Phorepoc's scripts in the build volume.
# Run by build-in-container.sh after the copy, in /build. ~/symbian-2010 itself is never changed.
#   1. kernel/link_ekern.sh <- boards/ums9117/kernel/link_ekern.sh (the ums9117 variant, no Syborg drivers)
#   2. kernel/build_rom.sh: the variant's export names, Syborg:: -> Ums9117:: (7 symbols; "Ums9117" has 7 letters,
#      so the mangled length prefix changes from 6 to 7). Stops unless exactly 7 are found.
#   3. kernel/build_nkern.sh: ncsched.cia with LDREX/STREX (below).
#   4. kernel/build_rom.sh: the board's estart.txt (C: on the internal RAM drive), not Syborg's.
#   5. kernel/build_rom.sh: Z:\resource\fpsym\cimage64.head, the card's C: image's head (kernel/mkcdrive.py).
set -eu
HERE=$(dirname "$0")
cp "$HERE/kernel/link_ekern.sh" kernel/link_ekern.sh
echo "patched kernel/link_ekern.sh <- boards/ums9117/kernel/link_ekern.sh"
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
n = t.count("_ZN6Syborg")
if n != 7:
    sys.exit(f"patch.sh: expected 7 Syborg export names in {p}, found {n}")
open(p, "w").write(t.replace("_ZN6Syborg", "_ZN7Ums9117"))
print(f"patched {p}: _ZN6Syborg -> _ZN7Ums9117 ({n})")
PY
# 3. kernel/build_nkern.sh: nkern/arm/ncsched.cia is compiled with __CPU_ARM_HAS_LDREX_STREX(_V6K). Phorepoc builds
#    nkern at ARMv5 (symcc's default), so TDfc::RawAdd and TDfc::DoEnque use SWP/SWPB. The Cortex-A7 has no
#    SWP/SWPB (SCTLR.SW is RAZ/WI: always undefined); the Cortex-A8 of QEMU's Syborg has them. These are the only
#    uses of the two defines in ncsched.cia, and the file does not include entry.h, so the exception frame does not
#    change. The macros come out as .word encodings (assembler ISA < 6). The IRQ entry (nk_entry.cia, ARMv7) already
#    resets the exclusive monitor.
python3 - kernel/build_nkern.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old_if = '  if SYMCC_ARM=1 bash'
old_ex = '"${EXTRA[@]}" \\\n        -o "$OUT/$(basename "$tu").o"'
if t.count(old_if) != 1 or t.count(old_ex) != 1:
    sys.exit(f"patch.sh: {p} is not the expected build_nkern.sh")
t = t.replace(old_if, '  case "$tu" in nkern/arm/ncsched.cia) TUX="-D__CPU_ARM_HAS_LDREX_STREX -D__CPU_ARM_HAS_LDREX_STREX_V6K";; *) TUX="";; esac\n' + old_if)
t = t.replace(old_ex, '"${EXTRA[@]}" $TUX \\\n        -o "$OUT/$(basename "$tu").o"')
open(p, "w").write(t)
print(f"patched {p}: ncsched.cia with LDREX/STREX (no SWP on the Cortex-A7)")
PY
# 4. kernel/build_rom.sh: Sys\Data\estart.txt is the board's (prepare.sh copies it to /build/board/ums9117). Syborg's
#    maps C: to its NVMEM device (a QEMU device we do not have) and D: to the RAM drive; ours maps C: to the RAM drive.
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "src/oss.FCL.sf.adapt.Qemu/baseport/syborg/estart.txt"
if t.count(old) != 1:
    sys.exit(f"patch.sh: expected 1 {old} in {p}, found {t.count(old)}")
open(p, "w").write(t.replace(old, "/build/board/ums9117/estart.txt"))
print(f"patched {p}: estart.txt <- /build/board/ums9117/estart.txt")
PY
# 5. kernel/build_rom.sh: the head of the card's C: image (64 MB FAT16 with the bitmap font; link_ekern.sh makes it
#    with kernel/mkcdrive.py), for the "Memory" application to write at the start of \FPSYM\C.IMG on the card, which
#    sdcard.cpp then makes C: (2026-11-30)
python3 - kernel/build_rom.sh <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "    --xinfo 'databss="
if t.count(old) != 1:
    sys.exit(f"patch.sh: expected 1 {old!r} in {p}, found {t.count(old)}")
line = "    --data 'resource\\fpsym\\cimage64.head=.variant-build/cimage64.head' \\\n"
open(p, "w").write(t.replace(old, line + old))
print(f"patched {p}: + resource\\fpsym\\cimage64.head")
PY
