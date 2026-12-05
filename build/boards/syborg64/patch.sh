#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# patch.sh -- the syborg64 board's change to the build volume's copy of Syborg's framebuffer driver: a 240x320 screen,
# like the Nokia 215's, instead of QEMU Syborg's default (768x640).
#
# Why (2026-11-29): Avkon picks a layout pack by the screen's pixel size (CAknEnv::LoadAknLayoutL compares
# pack->size() with the screen mode). The ui layer builds the QVGA (240x320) layout instance only, so on the 768x640
# emulator screen no pack matched (bestPacks->Count() == 0 in the trace) and nothing could be laid out.
# DLcdPowerHandler::AllocateFrameBuffer reads FB_WIDTH/FB_HEIGHT "from the board model"; QEMU's Syborg framebuffer
# takes writes to those registers, so the driver sets them first. Run by build-in-container.sh after the copy, in
# /build; restored from /work (the read-only symbian-2010) every time, so the change is applied once to a clean copy.
set -eu
F=src/oss.FCL.sf.adapt.Qemu/baseport/syborg/svpframebuffer/svpframebuffer.cpp
cp "/work/$F" "$F"
python3 - "$F" <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
old = "\tTInt width = ReadReg(iPortAddr, FB_WIDTH);\n"
if t.count(old) != 1:
    sys.exit(f"syborg64 patch.sh: {p}: the FB_WIDTH read is not in the expected form")
new = ("\t// FP_Symbian syborg64: a 240x320 screen like the Nokia 215's (boards/syborg64/patch.sh says why)\n"
       "\tWriteReg(iPortAddr, FB_WIDTH, 240);\n"
       "\tWriteReg(iPortAddr, FB_HEIGHT, 320);\n" + old)
open(p, "w").write(t.replace(old, new))
print(f"patched {p}: FB_WIDTH/FB_HEIGHT set to 240x320 before they are read")
PY

# The keyboard: QEMU's Home and End keys (sendkey kp_7, kp_1: the keypad's 7 and 1 send the plain scan codes 0x47 and
# 0x4f; "home"/"end" send extended codes the driver does not read) as the phone's call and end keys, EStdKeyYes and
# EStdKeyNo (2026-11-30: fphome closes the application in front on End). Syborg's table already has the S60 soft keys:
# F5 = EStdKeyDevice0 (left), F6 = EStdKeyDevice3 (selection), F7 = EStdKeyDevice1 (right). The keypad's * (sendkey
# kp_multiply, 0x37) was PrintScreen: the phone's *, EStdKeyNkpAsterisk (2026-12-04, the keypad lock: * held on the home
# screen, and the left soft key then * to unlock).
K=src/oss.FCL.sf.adapt.Qemu/baseport/syborg/keyboard/syborg_keyboard.h
cp "/work/$K" "$K"
python3 - "$K" <<'PY'
import sys
p = sys.argv[1]
t = open(p).read()
for old, new in (("/*47*/ EStdKeyHome,", "/*47*/ EStdKeyYes,\t// FP_Symbian syborg64: call"),
                 ("/*4f*/ EStdKeyEnd,", "/*4f*/ EStdKeyNo,\t// FP_Symbian syborg64: end"),
                 ("/*37*/ EStdKeyPrintScreen,", "/*37*/ EStdKeyNkpAsterisk,\t// FP_Symbian syborg64: the phone's *")):
    if t.count(old) != 1:
        sys.exit(f"syborg64 patch.sh: {p}: no {old!r}")
    t = t.replace(old, new)
open(p, "w").write(t)
print(f"patched {p}: Home -> EStdKeyYes, End -> EStdKeyNo, keypad * -> EStdKeyNkpAsterisk")
PY
