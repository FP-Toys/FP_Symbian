#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. The object it changes is
# GCC's libgcc (GPL-3.0 with the GCC Runtime Library Exception), changed as that licence allows.
#
# libgcc_symbian.py <libgcc.a> <out.a> -- libgcc's ARM unwinder (unwind-arm.o) with Symbian's reading of a catch
# clause's type: drtaeabi links it before libgcc (components_neo.py, 'archives').
# Why (2026-11-30, Quickoffice, docs/work-plan.md task 14): in the ARM exception tables, the type a catch clause names
# is an R_ARM_TARGET2 word. Symbian's tools (RVCT, and GCCE) make it an absolute address, which the loader relocates;
# GCC's libgcc reads it so only "#elif defined(__symbian__)" (unwind-arm.h, _Unwind_decode_typeinfo_ptr), and our
# arm-none-eabi libgcc was not built for __symbian__, so it adds the word's own address (pc-relative). Every catch with
# a type in a program built by Symbian's tools (a TRAP is one: a catch of XLeaveException) then handed
# __cxa_type_match a wrong pointer, and the program died (KERN-EXEC 3 in drtaeabi, Quickoffice's file manager).
# Here _Unwind_decode_typeinfo_ptr.constprop.0 (20 bytes: mov r3,r0; ldr r0,[r0]; cmp r0,#0; addne r0,r0,r3; bx lr)
# loses its addne. Only __gnu_unwind_pr_common uses it (the EHABI personality routines __aeabi_unwind_cpp_pr0..2, which
# read the catch descriptors of Symbian-built code); code GCC builds here uses __gxx_personality_v0 (libsupc++, its
# own copy), so our programs are not affected.
import os
import subprocess
import sys
import tempfile

LIBGCC, OUT = sys.argv[1:3]
AR = os.environ.get("AR", "/opt/arm-gnu/bin/arm-none-eabi-ar")
OLD = bytes.fromhex("0030a0e1000090e5000050e3030080101eff2fe1")
NEW = bytes.fromhex("0030a0e1000090e5000050e30000a0e11eff2fe1")    # addne r0,r0,r3 -> nop (mov r0,r0)

work = tempfile.mkdtemp()
subprocess.run([AR, "x", LIBGCC, "unwind-arm.o"], cwd=work, check=True)
obj = os.path.join(work, "unwind-arm.o")
b = open(obj, "rb").read()
if b.count(OLD) != 1:
    sys.exit("libgcc_symbian: _Unwind_decode_typeinfo_ptr not found once (%d) in %s" % (b.count(OLD), LIBGCC))
open(obj, "wb").write(b.replace(OLD, NEW))
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
if os.path.exists(OUT):
    os.remove(OUT)
subprocess.run([AR, "rcs", OUT, obj], check=True)
print("libgcc_symbian: %s (unwind-arm.o: a catch clause's type read as an absolute address)" % OUT)
