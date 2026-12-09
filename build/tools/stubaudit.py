# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# stubaudit.py -- every call in the ROM's code images that would panic EUSRNIMP, with the function's name and its
# callers. Two kinds: a LINKSTUB is a function the image itself had no provider for at link time (its LIBRARY is not
# built: build_mmp.py made a local stub); an UNIMPL is an import whose ordinal the providing DLL has in its .def but
# does not implement (the export table points at the DLL's __unimpl_export, as our stand-ins' unused ordinals do).
# A PROVIDER NOT IN ROM line is an imported DLL the ROM does not have (the loader refuses the image).
# Run inside the build container, on the volume of the ROM (2026-12-08, after Calendar's CanSendBioMessage):
#   python3 /fpsym/tools/stubaudit.py /out/minigui.rom.map > report.txt
# Callers are found by direct branches (bl/b) in the image's linked ELF (.mmp-build/<component>/<component>.elf);
# "(no direct call)" is a vtable, data or indirect use. Whether a caller is reachable is for a human to read.
import collections, glob, importlib.util, os, re, struct, subprocess, sys
sys.path.insert(0, "/build/emitter")
from elf import extract
spec = importlib.util.spec_from_file_location("neo_sis", "/fpsym/third_party/neosymbian/tools/sis.py")
sis = importlib.util.module_from_spec(spec); spec.loader.exec_module(sis)
OBJDUMP = "/opt/arm-gnu/bin/arm-none-eabi-objdump"
CXXFILT = "/opt/arm-gnu/bin/arm-none-eabi-c++filt"
romnames = [l.split()[0].lower() for l in open(sys.argv[1] if len(sys.argv) > 1 else "/out/minigui.rom.map") if l.strip()]
# image paths
imgpath = {}
for n in romnames:
    for d in ("emitter", "emitter/out", "core", "out", "kernel"):
        p = os.path.join("/build", d, n)
        if os.path.exists(p):
            imgpath[n] = p; break
for l in open("/build/kernel/build_rom.sh"):
    m = re.search(r"--(?:xip|primary|secondary|data|file)\s+'(?:[Ss]ys\\[Bb]in\\)?([^=']+)=([^']+)'", l)
    if m and m.group(1).lower() in romnames and m.group(1).lower() not in imgpath:
        q = m.group(2) if m.group(2).startswith("/") else os.path.join("/build", m.group(2))
        if os.path.exists(q): imgpath[m.group(1).lower()] = q
missing_img = [n for n in romnames if n not in imgpath]
# elf per image: .mmp-build/<key>/<key>.elf whose TARGET maps to the image name (read link.rsp? use name match + E32 code size)
elfs = {}
for e in glob.glob("/build/.mmp-build/*/*.elf"):
    if e.endswith(".pass1.elf"): continue
    elfs.setdefault(os.path.basename(e)[:-4].lower(), []).append(e)
def hdr(img, o): return struct.unpack_from("<I", img, o)[0]
_img = {}
def image(n):
    if n not in _img:
        _img[n] = sis.e32_image(open(imgpath[n], "rb").read()) if n in imgpath else None
    return _img[n]
_ext = {}
def elf_for(n):
    """the linked ELF whose code is this image's code"""
    if n in _ext: return _ext[n]
    _ext[n] = None
    img = image(n)
    if img is None: return None
    stem = os.path.splitext(n)[0]
    cands = elfs.get(stem, []) + [e for k, v in elfs.items() if k != stem for e in v]
    for e in cands:
        try:
            ext = extract(open(e, "rb").read())
        except Exception:
            continue
        same_size = len(ext.code) == hdr(img, 0x30)
        # the image's own component by name: its size is enough; another one must also start with the same code
        if same_size and (os.path.basename(e)[:-4].lower() == stem
                          or img[hdr(img, 0x64):hdr(img, 0x64) + 256] == ext.code[:256]):
            _ext[n] = (e, ext); break
    return _ext[n]
# unimplemented ordinals of a provider
_unimpl = {}
def unimpl(n):
    if n in _unimpl: return _unimpl[n]
    img = image(n)
    if img is None: _unimpl[n] = None; return None
    off, cnt, cbase = hdr(img, 0x58), hdr(img, 0x5C), hdr(img, 0x4C)
    ex = [hdr(img, off + 4 * i) for i in range(cnt)]
    how = "elf"
    r = elf_for(n)
    stubaddr = None
    if r and "__unimpl_export" in r[1].symbols:
        stubaddr = cbase + r[1].symbols["__unimpl_export"] - r[1].code_base
        # sanity: the E32 export values are codeBase+off
    if stubaddr is None:
        how = "heuristic"
        c = collections.Counter(ex)
        if c:
            top, k = c.most_common(1)[0]
            stubaddr = top if k > 2 else None
    s = {i + 1 for i, a in enumerate(ex) if a == stubaddr}
    _unimpl[n] = (s, cnt, how)
    return _unimpl[n]
def import_entries(img):
    code, imp, nblk = hdr(img, 0x64), hdr(img, 0x6C), hdr(img, 0x54)
    out, p = [], imp + 4
    for _ in range(nblk):
        name_off, count = struct.unpack_from("<II", img, p)
        name = img[imp + name_off: img.index(b"\0", imp + name_off)].decode()
        ent = []
        for k in range(count):
            o = struct.unpack_from("<I", img, p + 8 + 4 * k)[0]
            ent.append((o, struct.unpack_from("<I", img, code + o)[0] & 0xFFFF))
        out.append((sis.base_name(name), ent))
        p += 8 + 4 * count
    return out
def demangle(names):
    if not names: return {}
    out = subprocess.run([CXXFILT], input="\n".join(names), capture_output=True, text=True).stdout.splitlines()
    return dict(zip(names, out))
print("images in ROM map:", len(romnames), " no image found:", missing_img)
for n in romnames:
    img = image(n)
    if img is None: continue
    try:
        blocks = import_entries(img)
    except Exception as e:
        print(f"## {n}: cannot read imports ({e})"); continue
    r = elf_for(n)
    bad = []    # (provider, ordinal, veneer name or None)
    for prov, ent in blocks:
        if prov not in imgpath:
            bad.append((prov, None, "PROVIDER NOT IN ROM")); continue
        u = unimpl(prov)
        if not u: continue
        s, cnt, how = u
        for o, ordn in ent:
            if ordn in s or ordn > cnt:
                name = None
                if r:
                    e, ext = r
                    for sym, a in ext.symbols.items():
                        if a - ext.code_base + 4 == o: name = sym; break
                bad.append((prov, ordn, name or "?"))
    # link stubs: functions in this ELF that are `b __unimpl_export`
    linkstubs = []
    if r:
        txt = open(os.path.join(os.path.dirname(r[0]), "unimpl_stubs.s")).read() if os.path.exists(os.path.join(os.path.dirname(r[0]), "unimpl_stubs.s")) else ""
        linkstubs = re.findall(r"^(\S+):\n\tb __unimpl_export", txt, re.M)
    if not bad and not linkstubs: continue
    targets = {b[2] for b in bad if b[2] and b[2] not in ("?", "PROVIDER NOT IN ROM")} | set(linkstubs)
    callers = collections.defaultdict(set)
    if r and targets:
        dis = subprocess.run([OBJDUMP, "-d", r[0]], capture_output=True, text=True).stdout
        cur = None
        for l in dis.splitlines():
            m = re.match(r"^[0-9a-f]+ <(.*)>:$", l)
            if m: cur = m.group(1); continue
            m = re.search(r"\tb(?:l|x|lx)?(?:eq|ne|cs|cc|mi|pl|hi|ls|ge|lt|gt|le)?\s+[0-9a-f]+ <([^>+]*)(\+0x[0-9a-f]+)?>", l)
            if m and m.group(1) in targets and cur != m.group(1):
                callers[m.group(1)].add(cur)
    allnames = list(targets | {c for v in callers.values() for c in v})
    dm = demangle(allnames)
    print(f"## {n}" + ("" if r else "  (no ELF found: names unknown)"))
    for prov, ordn, name in bad:
        cs = sorted(dm.get(c, c) for c in callers.get(name, ()))
        print(f"   UNIMPL {prov}@{ordn}: {dm.get(name, name)}  <- {'; '.join(cs) if cs else '(no direct call: vtable/data/indirect)'}")
    for name in linkstubs:
        cs = sorted(dm.get(c, c) for c in callers.get(name, ()))
        print(f"   LINKSTUB {dm.get(name, name)}  <- {'; '.join(cs) if cs else '(no direct call)'}")
