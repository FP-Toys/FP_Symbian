"""symcatch/symbolize.py -- turn the addresses of an emulator run into component!function+offset.

FP_Symbian (2026). EPL-1.0. Our own; qembian's sydb (MIT) symbolises its catches the same way ("symbolised call-stack
scan", tools/sydb/catcher.py).

usage (run.sh CATCH=1 runs it in the build image after the run):
    python3 symbolize.py <minigui.rom.map> <13-components.log> <build volume root> <serial.log> [catch.log] > report

What it reads:
  serial.log  the kernel's own lines: "Exc ... R14=... R15=..." register dumps of a thread that took an exception
              (KERN-EXEC 3 and friends), and "panic in '...' category='EUSRNIMP' reason=0x...", whose reason is the
              address of the link stub that was called
  catch.log   gen_gdb.py's dumps at User::Panic and Kern::Fault: registers and 256 stack words
Every word that falls in a ROM image's code is named: the image from minigui.rom.map, its ELF from the components
log ("=== key: target (type) -> rom"), the function from the ELF's symbols. A stack scan names return addresses and
also stale words and data pointers into code: read it as candidates, from the top.
"""
import bisect
import os
import re
import subprocess
import sys

NM = "/opt/arm-gnu/bin/arm-none-eabi-gcc-nm"


class Rom:
    def __init__(self, mapf, complog, vol):
        self.images = []  # (base, end, name, link)
        for line in open(mapf):
            p = line.split()
            if len(p) >= 4:
                b, s = int(p[1], 16), int(p[2], 16)
                self.images.append((b, b + s, p[0], int(p[3], 16)))
        self.images.sort()
        self.starts = [i[0] for i in self.images]
        self.elf = {"euser.dll": os.path.join(vol, ".emitter-build", "euser", "euser0.elf")}
        for line in open(complog, errors="replace"):
            m = re.match(r"=== (\S+): \S+ \(\S+\) -> (\S+)", line)
            if m:
                self.elf[m.group(2).lower()] = os.path.join(vol, ".mmp-build", m.group(1), m.group(1) + ".elf")
        self.ekern = os.path.join(vol, ".ekern-build", "ekern.elf")
        self.syms = {}

    def symbols(self, elf):
        if elf not in self.syms:
            out = []
            if os.path.exists(elf):
                r = subprocess.run([NM, "-C", "-n", "--defined-only", elf], capture_output=True, text=True)
                for line in r.stdout.splitlines():
                    p = line.split(None, 2)
                    if len(p) == 3 and p[1] in "tTwW" and re.match(r"[0-9a-f]{8}$", p[0]):
                        out.append((int(p[0], 16), p[2]))
            self.syms[elf] = ([a for a, _ in out], [n for _, n in out])
        return self.syms[elf]

    def name(self, addr):
        a = addr & ~1  # Thumb bit
        i = bisect.bisect_right(self.starts, a) - 1
        if i >= 0 and a < self.images[i][1]:
            base, _, img, link = self.images[i]
            elf, at = self.elf.get(img.lower()), a - base + link
        elif 0x80000000 <= a < 0x80089C00:
            img, elf, at = "ekern", self.ekern, a  # the kernel, linked at its ROM address
        else:
            return None
        if not elf:
            return f"{img}+0x{a - self.images[i][0]:x}"
        addrs, names = self.symbols(elf)
        j = bisect.bisect_right(addrs, at) - 1
        if j < 0:
            return f"{img}+0x{at:x}"
        return f"{img}!{names[j]}+0x{at - addrs[j]:x}"


def report_serial(rom, path):
    print(f"## {path}")
    for line in open(path, errors="replace"):
        line = line.rstrip()
        if "panic in" in line or "K::Fault" in line or line.startswith(("Exc ", " R", "R1")):
            print(line)
            for m in re.finditer(r"(R1[45]|LR|PC|reason)=0x?([0-9a-fA-F]{8})", line):
                n = rom.name(int(m.group(2), 16))
                if n:
                    print(f"    {m.group(1)} = {n}")


def report_catch(rom, path):
    print(f"## {path}")
    for line in open(path, errors="replace"):
        line = line.rstrip()
        if line.startswith(("===", "---", "symcatch")):
            print(line)
            continue
        m = re.match(r"(pc|lr|r\d+|sp)\s+0x([0-9a-f]+)", line)
        if m:
            n = rom.name(int(m.group(2), 16))
            print(f"{line}" + (f"    {n}" if n else ""))
            continue
        m = re.match(r"(0x[0-9a-f]+):\s+(.*)", line)
        if m and "0x" in m.group(2) and "<" not in m.group(2):
            for w in re.findall(r"0x([0-9a-f]{8})", m.group(2)):
                n = rom.name(int(w, 16))
                if n:
                    print(f"  stack {w}  {n}")
        elif line.strip():
            print(line)


def main():
    mapf, complog, vol, serial = sys.argv[1:5]
    rom = Rom(mapf, complog, vol)
    report_serial(rom, serial)
    if len(sys.argv) > 5 and os.path.exists(sys.argv[5]):
        report_catch(rom, sys.argv[5])


if __name__ == "__main__":
    main()
