"""symcatch/gen_gdb.py -- the gdb script that catches every panic and kernel fault of an emulator run.

FP_Symbian (2026). EPL-1.0. The idea (cold-path breakpoints on User::Panic and the kernel's death path, a register and
stack dump at the moment a thread dies, symbolised afterwards) is qembian's `sydb catch` (tools/sydb/catcher.py,
MIT, github.com/emgfc/qembian); this is our own, much smaller, implementation for the Symbian Foundation QEMU 0.9.1.

usage (run.sh CATCH=1 runs it in the build image, beside the QEMU container):
    python3 gen_gdb.py <minigui.rom.map> <build volume root> [port] [13-components.log] > catch.gdb

Breakpoints (QEMU's own breakpoints, so the XIP ROM is not written):
  User::Panic(const TDesC16&, TInt)  euser.dll: every user panic, before the panic exec call -- USER,
                                     E32USER-CBase, CONE ... The panicking thread is stopped with its registers:
                                     r0 = the category descriptor, r1 = reason.
  __unimpl_export, in every image    a call to a library that was not built (a link stub, EUSRNIMP): each image
                                     links its own copy, and the stubs branch to it, so lr is the call site (the run
                                     of 2026-11-29 showed these do not pass through User::Panic).
  K::Fault(K::TFault)                ekern: a kernel fault (a system-critical thread died, among others).
A command that fails inside a breakpoint's commands ends the whole gdb script and leaves the target stopped (2026-11-29:
the first panic froze the emulator), so every command here only reads memory that is certainly there.
At each: the registers, the category's words, 256 stack words; then the run goes on (a fault stops it). symbolize.py
turns the addresses into component!function.
"""
import os
import re
import subprocess
import sys

NM = "/opt/arm-gnu/bin/arm-none-eabi-gcc-nm"


def rom_map(path):
    """[(name, base, size, link base)] from minigui.rom.map lines 'euser.dll 0x80089C00 0x61348 0x8000'."""
    out = []
    for line in open(path):
        p = line.split()
        if len(p) >= 4:
            out.append((p[0], int(p[1], 16), int(p[2], 16), int(p[3], 16)))
    return out


def symbol(elf, name):
    r = subprocess.run([NM, "-C", "--defined-only", elf], capture_output=True, text=True)
    for line in r.stdout.splitlines():
        p = line.split(None, 2)
        if len(p) == 3 and p[2] == name:
            return int(p[0], 16)
    sys.exit(f"gen_gdb: {name} not in {elf}")


STUB_BP = """break *0x{addr:08x}
commands
  silent
  echo \\n=== symcatch: EUSRNIMP (a link stub) in {img}: lr = the call ===\\n
  info registers
  echo --- stack\\n
  x/256wx $sp
  echo === end ===\\n
  continue
end
"""


def main():
    mapf, vol = sys.argv[1], sys.argv[2]
    port = sys.argv[3] if len(sys.argv) > 3 else "1234"
    rom = {n.lower(): (b, s, l) for n, b, s, l in rom_map(mapf)}
    euser = os.path.join(vol, ".emitter-build", "euser", "euser0.elf")
    ekern = os.path.join(vol, ".ekern-build", "ekern.elf")
    b, _, link = rom["euser.dll"]
    panic = b + symbol(euser, "User::Panic(TDesC16 const&, int)") - link
    fault = symbol(ekern, "K::Fault(K::TFault)")  # ekern is linked at its ROM address
    # every image's own __unimpl_export: its ELF from the components log of the build (complog beside the map)
    stubs = []
    complog = sys.argv[4] if len(sys.argv) > 4 else None
    elfs = {}
    # only the images that have link stubs (the log's "N link stubs", N > 0): QEMU 0.9.1 holds 32 breakpoints
    # (MAX_BREAKPOINTS), and every image links its own __unimpl_export
    if complog and os.path.exists(complog):
        img = None
        for line in open(complog, errors="replace"):
            m = re.match(r"=== (\S+): \S+ \(\S+\) -> (\S+)", line)
            if m:
                key, img = m.group(1), m.group(2).lower()
                continue
            m = re.search(r"\s(\d+) link stubs", line)
            if m and img and int(m.group(1)) > 0:
                elfs[img] = os.path.join(vol, ".mmp-build", key, key + ".elf")
        elfs.pop("euser.dll", None) if "euser.dll" not in elfs else None
    for img, elf in sorted(elfs.items()):
        if img in rom and os.path.exists(elf):
            r = subprocess.run([NM, "--defined-only", elf], capture_output=True, text=True)
            for line in r.stdout.splitlines():
                p = line.split()
                if len(p) == 3 and p[2] == "__unimpl_export":
                    b0, _, l0 = rom[img]
                    stubs.append((img, b0 + int(p[0], 16) - l0))
    print(f"""set pagination off
set confirm off
set height 0
set width 0
set architecture armv5te
target remote localhost:{port}
echo symcatch: connected\\n
break *0x{panic:08x}
commands
  silent
  echo \\n=== symcatch: User::Panic ===\\n
  info registers
  echo --- category descriptor (r0: a TBufC, the UTF-16 text inline after the length word)\\n
  x/2wx $r0
  x/24hx $r0+4
  echo --- stack\\n
  x/256wx $sp
  echo === end ===\\n
  continue
end
{"".join(STUB_BP.format(img=i, addr=a) for i, a in stubs)}break *0x{fault:08x}
commands
  silent
  echo \\n=== symcatch: K::Fault (r0 = the K::TFault reason) ===\\n
  info registers
  echo --- stack\\n
  x/256wx $sp
  echo === end ===\\n
  continue
end
continue
""")


if __name__ == "__main__":
    main()
