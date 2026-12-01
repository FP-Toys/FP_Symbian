#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# emitter_typeinfo.py <emitter/build_mmp.py> -- a DLL's exported typeinfo is real even when the DLL is built without
# RTTI: every _ZTI<X> its .def exports and its objects do not define becomes a root class (__class_type_info, named
# X), as the emitter already does for the typeinfo a DLL refers to and cannot import.
# Why (2026-11-30, Quickoffice, docs/work-plan.md task 14): cone, eikcore, eikdlg, eikctl (and euser) are built
# without RTTI, so their .def's typeinfo slots (_ZTI11CCoeControl ...) were the unimplemented-export stub: code.
# A program built by Symbian's tools (RVCT) has real typeinfo whose bases point at those slots; a dynamic_cast that
# walked to one read the stub's instructions as a type name and crashed (KERN-EXEC 3 in avkon's dynamic_cast of the
# title pane control, Quickoffice's file manager). A root class ends the walk there: the cast fails with NULL.
# __class_type_info's vtable comes from drtaeabi (a DATA import), as for a `cxx_runtime` component.
import sys

p = sys.argv[1]
t = open(p).read()
if "FP_Symbian: exported typeinfo" in t:
    if "roots = list(roots) + _ex_ti" not in t:       # a volume patched by the first version of this script
        a = "            exportable = sorted(set(exportable) | set(_ex_ti))\n"
        assert t.count(a) == 1, "emitter_typeinfo: exportable anchor"
        t = t.replace(a, a + "            roots = list(roots) + _ex_ti      # kept by the link (-u), or --gc-sections drops them\n")
        open(p, "w").write(t)
        print("emitter_typeinfo: roots added")
    else:
        print("emitter_typeinfo: already applied")
    sys.exit(0)
old = """    stub_names = [n for n in missing if n not in imports and not n.startswith(("_ZTI", "_ZTS"))]
"""
new = """    stub_names = [n for n in missing if n not in imports and not n.startswith(("_ZTI", "_ZTS"))]
    # FP_Symbian: exported typeinfo the objects do not define (a DLL built without RTTI) is synthesized too, as a root
    # class, in place of the unimplemented-export stub (layers/ui/emitter_typeinfo.py says why)
    if defmap:
        _defined = set(BE._nm("--defined-only", elf1))
        _ex_ti = sorted(n for n in set(defmap.by_ordinal.values())
                        if n.startswith("_ZTI") and n not in _defined and n not in ti_names)
        if _ex_ti:
            ti_names += _ex_ti
            exportable = sorted(set(exportable) | set(_ex_ti))
            roots = list(roots) + _ex_ti      # kept by the link (-u), or --gc-sections drops them
            print(f"  {len(_ex_ti)} exported typeinfo synthesized as root classes")
"""
assert t.count(old) == 1, "emitter_typeinfo: stub_names anchor"
t = t.replace(old, new)
old = """    cti = "_ZTVN10__cxxabiv117__class_type_infoE"
    if ti_names and comp.get("cxx_runtime") and cti in resolve:
        data_imps[cti] = resolve[cti]
"""
new = """    cti = "_ZTVN10__cxxabiv117__class_type_infoE"
    if ti_names and comp.get("cxx_runtime") and cti in resolve:
        data_imps[cti] = resolve[cti]
    # FP_Symbian: a component without RTTI (no libsupc++ of its own) imports that vtable from drtaeabi as well
    if ti_names and cti not in data_imps and not comp.get("rtti") and key != "drtaeabi":
        _r, _o = provider_maps(["drtaeabi.lib"])
        if cti in _r:
            data_imps[cti] = _r[cti]
            for _d in _o:
                if _d not in dll_order:
                    dll_order.append(_d)
"""
assert t.count(old) == 1, "emitter_typeinfo: cti anchor"
t = t.replace(old, new)
open(p, "w").write(t)
print("emitter_typeinfo: applied")
