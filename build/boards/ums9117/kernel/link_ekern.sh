#!/usr/bin/env bash
# link_ekern.sh -- link the from-source EKA2 kernel for the ums9117 board (Nokia 215 4G).
#
# FP_Symbian (2026): the ums9117 version of Phorepoc symbian-2010 kernel/link_ekern.sh (EPL-1.0), at commit
# aed9b5cc761c7ea4dfad24b09b20e57289c91328. Copied over kernel/link_ekern.sh in the build volume by
# boards/ums9117/patch.sh. The compiler flags (EXTRA), the batch compile and the final link (wraps, defsyms, libgcc)
# are Phorepoc's, unchanged. What differs:
#   - the variant: $QB/specific (assp.cpp, interrupts.cpp, console.cpp, usblog.cpp, lcd.cpp, keypad.cpp,
#     interrupts.cia), not
#     Syborg's;
#   - local media: Phorepoc's locmedia + dmasupport, with drivers/medint/iram.cpp (the RAM drive) instead of
#     Syborg's mednvmemory, and $QB/kernel/ekern_media_glue.cpp;
#   - no other Syborg drivers (svpframebuffer + display LDD: lcd.cpp instead; mednvmemory, keyboard, pointer) and no glue for
#     them: they program Syborg devices. The 215's drivers come in next-steps.md step 4;
#   - the seam: $QB/kernel/ekern_seam.cpp (screen console instead of the UART); one more --wrap,
#     _asm_exec_MessageComplete (the seam logs IPC completions with an error).
# Prereqs: kernel/build_nkern.sh and kernel/build_ekern.sh (objects in .nkern-build/ and .ekern-build/).
set -eu
cd "$(dirname "$0")/.."
: "${QB:?QB (the board directory) is not set}"

B="src/oss.FCL.sf.os.kernelhwsrv/kernel/eka"
VSPEC="$QB/specific"; VTUS="assp.cpp interrupts.cpp console.cpp usblog.cpp lcd.cpp keypad.cpp interrupts.cia"
HAL="$(cd src/oss.FCL.sf.os.kernelhwsrv/halservices/hal/inc && pwd)"
MM="$B/memmodel"
LD="$(command -v arm-none-eabi-ld)"; GCC="$(command -v arm-none-eabi-gcc)"
LIBGCC="$(dirname "$("$GCC" -mcpu=cortex-a8 -print-libgcc-file-name 2>/dev/null)")"
KO=.ekern-build; NO=.nkern-build

EXTRA=(-march=armv7-a -mno-unaligned-access -U__MARM_ARMV5__ -D__MARM_ARMV7__ -D__CPU_CORTEX_A8N__ -D__DEMAND_PAGING__
  -D__MEMMODEL_MULTIPLE__ -DMM_MULTIPLE -D__IN_KERNEL__ -D__EXPORT_MEMCPY__
  -I"$B/include/memmodel/epoc" -I"$B/include/memmodel/epoc/multiple" -I"$B/include/memmodel/epoc/multiple/arm"
  -I"$B/include/memmodel/epoc/mmubase" -I"$MM/epoc/multiple" -I"$MM/epoc/mmubase" -I"$B/klib" -I"$B/common"
  -I"$HAL" -I"$VSPEC")

echo "[1/3] compile the ums9117 variant (GIC-400, pike2 tick, screen console)"
[ "${FULL:-0}" = 1 ] && rm -rf .variant-build
mkdir -p .variant-build
CCJOBS=.variant-build/.cc_jobs; : > "$CCJOBS"
ccq() { printf '%s\0' "$@" >> "$CCJOBS"; printf '\0' >> "$CCJOBS"; }
VAROBJS=()
for tu in $VTUS; do
  ccq -k "$VSPEC/$tu" -O2 -fno-function-sections -fno-data-sections \
    "${EXTRA[@]}" -o ".variant-build/$tu.o"
  VAROBJS+=(".variant-build/$tu.o")
done

# objcopy --redefine-sym needs the object to EXIST: ccq only queues the compile, so the renames are queued too and
# run right after cc_batch (Phorepoc's pattern).
OBJCOPY="$(command -v arm-none-eabi-objcopy)"
OCQ=(); ocq() { OCQ+=("$*"); }
echo "[1b/3] compile the local-media stack (locmedia/ELOCD + medint, the internal RAM drive)"
# Phorepoc's locmedia + dmasupport lines, unchanged; drivers/medint/iram.cpp instead of Syborg's mednvmemory. The
# glue (QB/kernel/ekern_media_glue.cpp) calls the renamed entries; the local drive list is QB/specific/variantmediadef.h.
ccq -k "$B/drivers/locmedia/locmedia.cpp" -O2 \
  -fno-function-sections -fno-data-sections "${EXTRA[@]}" \
  -I"$B/drivers/locmedia" -I"$B/drivers/locmedia/traces" -I"$B/include/drivers" -I"$B/include" \
  -o .variant-build/locmedia.o
ocq \
  --redefine-sym _Z13InitExtensionv=_Z22InitExtension_locmediav \
  --redefine-sym _Z17KernelModuleEntryi=KernelModuleEntry_locmedia \
  --redefine-sym _Z19CreateLogicalDevicev=_Z28CreateLogicalDevice_locmediav \
  .variant-build/locmedia.o
ccq -k "$B/drivers/locmedia/dmasupport.cpp" -O2 \
  -fno-function-sections -fno-data-sections "${EXTRA[@]}" \
  -I"$B/drivers/locmedia" -I"$B/drivers/locmedia/traces" -I"$B/include/drivers" -I"$B/include" \
  -o .variant-build/dmasupport.o
# ums9117: QB/specific/memdisk.cpp, a copy of drivers/medint/iram.cpp that says "hard disk" (so the FAT file system
# does not take its RAM-drive path) and has a fixed size; still on the kernel's RAM drive memory
ccq -k "$VSPEC/memdisk.cpp" -O2 \
  -fno-function-sections -fno-data-sections "${EXTRA[@]}" \
  -I"$B/drivers/locmedia" -I"$B/include/drivers" -I"$B/include" \
  -o .variant-build/medint.o
ocq \
  --redefine-sym _Z13InitExtensionv=_Z20InitExtension_medintv \
  --redefine-sym _Z17KernelModuleEntryi=KernelModuleEntry_medint \
  --redefine-sym _Z20CreatePhysicalDevicev=_Z27CreatePhysicalDevice_medintv \
  .variant-build/medint.o
# QB/specific/sdcard.cpp: the memory card (FPDoom's SDIO, local drive 1 = E:); its entries are plain functions
ccq -k "$VSPEC/sdcard.cpp" -O2 \
  -fno-function-sections -fno-data-sections "${EXTRA[@]}" \
  -I"$B/drivers/locmedia" -I"$B/include/drivers" -I"$B/include" \
  -o .variant-build/sdcard.o
ccq -k "$QB/kernel/ekern_media_glue.cpp" -O2 \
  -fno-function-sections -fno-data-sections "${EXTRA[@]}" \
  -I"$B/include/drivers" -I"$B/include" \
  -o .variant-build/ekern_media_glue.o
VAROBJS+=(.variant-build/locmedia.o .variant-build/dmasupport.o .variant-build/medint.o
  .variant-build/sdcard.o .variant-build/ekern_media_glue.o)

echo "[1c/3] drive C:'s first contents (the bitmap font), copied into the RAM drive by the media glue"
# Phorepoc puts the font on C: (fntstore's XIP-ROM font path has an alignment bug): build/build-steps.sh's c-drive
# step, the same file. Here it is a 4 MB FAT16 image whose non-zero head is linked into ekern (QB/kernel/mkcdrive.py).
python3 "$QB/kernel/mkcdrive.py" tools .variant-build/cdrive.bin .variant-build/cdrive.S \
  "Resource/Fonts/ceurope.gdr=src/oss.FCL.sf.os.graphics/graphicstest/uibench/data/CEUROPE.GDR" \
  "Resource/fpfonts/clearlyu.gdr=src/oss.FCL.sf.os.textandloc/textrendering/textformatting/testfont/clearlyu.gdr"
"$GCC" -c -o .variant-build/cdrive.o .variant-build/cdrive.S
VAROBJS+=(.variant-build/cdrive.o)
# and the card's C: image, 64 MB with 4-sector clusters (FAT16), the same font: the ROM's
# \resource\fpsym\cimage64.head (patch.sh), which the "Memory" application writes to \FPSYM\C.IMG (2026-11-30)
python3 "$QB/kernel/mkcdrive.py" --image 64 4 tools .variant-build/cimage64.head \
  "Resource/Fonts/ceurope.gdr=src/oss.FCL.sf.os.graphics/graphicstest/uibench/data/CEUROPE.GDR" \
  "Resource/fpfonts/clearlyu.gdr=src/oss.FCL.sf.os.textandloc/textrendering/textformatting/testfont/clearlyu.gdr"

echo "[2/3] compile the toolchain seam (ums9117 copy: screen console, no Syborg drivers)"
ccq -k "$QB/kernel/ekern_seam.cpp" -O2 -fno-function-sections -fno-data-sections \
  "${EXTRA[@]}" -o $KO/zz_seam.o

python3 toolchain/cc_batch.py "$CCJOBS" -j "${CC_JOBS:-$(nproc)}" || exit 1
for c in "${OCQ[@]:-}"; do [ -n "$c" ] && eval "\"$OBJCOPY\" $c"; done
echo "[3/3] link -> $KO/ekern.elf"
"$LD" -T kernel/ekern.lds --defsym "__code_base__=${CODE_BASE:-0x80000000}" \
  --wrap _ZN1K17StartKernelServerEv --wrap _ZN1P15StartExtensionsEv --wrap _ZNK6TDesC83MidEii   --wrap _ZN8DProcess6CreateEiR18TProcessCreateInfoP5HBuf8 --wrap _ZN7DThread3DieE9TExitTypeiRK6TDesC8   --wrap _ZN1K5FaultENS_6TFaultE --wrap _ZN4Kern5FaultEPKci --wrap _asm_exec_MessageComplete   --defsym "__kern_data_base__=${KERN_DATA_BASE:-0xC8000000}" \
  --defsym 'Des8PanicBadDesType__Fv=_Z19Des8PanicBadDesTypev' \
  --defsym 'Des8PanicPosOutOfRange__Fv=_Z22Des8PanicPosOutOfRangev' \
  --defsym 'Check__14DBTraceFilter2Ul=_ZN14DBTraceFilter25CheckEm' \
  --defsym '_ZN1K9MsgInfoE=_ZN1K7MsgInfoE' \
  -o $KO/ekern.elf \
  $KO/*.o $NO/*.o \
  "${VAROBJS[@]}" \
  -L"$LIBGCC" -lgcc --allow-multiple-definition

echo "PASS: ekern.elf linked ($(arm-none-eabi-size $KO/ekern.elf 2>/dev/null | tail -1))"
