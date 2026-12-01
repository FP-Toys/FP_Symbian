"""diag_cdlengine -- FP_Symbian ui layer, TEMPORARY diagnostic: trace the CDL engine's CCdlEngine::SetLocalStateL.

FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.

usage: python3 diag_cdlengine.py <CCdlEngine.cpp>   (apply.sh runs it on the build volume's copy)

Why (2026-11-29): akncapserver's CAknEnv::LoadAknLayoutL matched the QVGA layout pack and then hung, without a panic,
inside CdlEngine::SetLocalStateL (diag_eikenv.py's "aknenv: load:" trace ends there, after 5 and after 10 minutes).
SetLocalStateL loads each customisation (CCdlCustomisationStack::LoadCustomisationL) and then tells the observers
(HandleCustomisationChangeL). This prints each interface, each reference before and after it is loaded, and the
observer call, so the last line names the step that never returns. Remove it once the layout loads.
"""
import sys

p = sys.argv[1]
t = open(p, encoding="latin-1").read()
if "FPSYM_DIAG" in t:
    sys.exit(0)


def put(old, new):
    global t
    if t.count(old) != 1:
        sys.exit(f"diag_cdlengine: {p}: {old.strip()[:60]!r} not found once")
    t = t.replace(old, new)


put("\tiObservers.HandleCustomisationChangeL(*uids);\n",
    '\tRDebug::Printf("cdldiag: local state set (err %d), notifying observers", err); /* FPSYM_DIAG */\n'
    "\tiObservers.HandleCustomisationChangeL(*uids);\n"
    '\tRDebug::Printf("cdldiag: observers done"); /* FPSYM_DIAG */\n')
put("\tTInt uidCount = uids->Count();\n",
    "\tTInt uidCount = uids->Count();\n"
    '\tRDebug::Printf("cdldiag: set local state: %d interfaces", uidCount); /* FPSYM_DIAG */\n')
put("\t\tTUid uid = uids->At(ii);\n",
    "\t\tTUid uid = uids->At(ii);\n"
    '\t\tRDebug::Printf("cdldiag:  interface %08x", uid.iUid); /* FPSYM_DIAG */\n')
put("\t\t\tstack->LoadCustomisationL(*pRef);\n",
    '\t\t\tRDebug::Printf("cdldiag:   load %08x/%d", (*pRef).iUid.iUid, (*pRef).iId); /* FPSYM_DIAG */\n'
    "\t\t\tstack->LoadCustomisationL(*pRef);\n"
    '\t\t\tRDebug::Printf("cdldiag:   loaded"); /* FPSYM_DIAG */\n')

t = "#include <e32debug.h> /* FPSYM_DIAG */\n" + t
open(p, "w", encoding="latin-1").write(t)
print(f"diag_cdlengine: {p}: SetLocalStateL traced")
