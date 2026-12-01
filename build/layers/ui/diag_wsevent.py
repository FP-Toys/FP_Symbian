"""diag_wsevent -- FP_Symbian ui layer, TEMPORARY diagnostic: every key and focus event, in the process that gets it.

FP_Symbian (2026). EPL-1.0.

usage: python3 diag_wsevent.py <COEMAIN.CPP>   (apply.sh runs it on the build volume's copy, never on ~/fpsym-src)

Why (2026-11-30): in DEdit nothing typed shows, on the phone and in the emulator (letters, digits, Enter, arrows,
Backspace); fphome no longer gets the keys either (a second Enter did not start an app again). CCoeEnv::RunL is
where every window server event enters an application, before Avkon (CAknAppUi::HandleWsEventL) or a FEP sees it.
This prints one line per key and focus event: the secure ID of the process that got it (DEdit a0004641, fphome
e0fb0015, akncapserver 10207218, eiksrvs 10003a4a), the event type (W32STD.H TEventCode: 1 key, 2 key up, 3 key
down, 10 focus lost, 11 focus gained, 14 window groups changed, 21 focus group changed), and for keys the code, the
scan code and the modifiers.
So one run shows where the keys go after DEdit starts. Remove it (apply.sh) once the keys are understood.
"""
import sys

p = sys.argv[1]
t = open(p, encoding="latin-1").read()
if "FPSYM_DIAG" in t:
    sys.exit(0)

anchor = "\tconst TUint handle=event.Handle();\n"
if t.count(anchor) != 1:
    sys.exit(f"diag_wsevent: {p}: CCoeEnv::RunL is not the expected one")
trace = (anchor +
         "\t{\t// FPSYM_DIAG (diag_wsevent.py): every key and focus event, in the process that gets it\n"
         "\tconst TInt fpsymType = event.Type();\n"
         "\tif (fpsymType == EEventKey || fpsymType == EEventKeyUp || fpsymType == EEventKeyDown)\n"
         "\t\tRDebug::Printf(\"wsevent: sid %08x type %d code 0x%x scan 0x%x mod 0x%x handle 0x%x\", "
         "RProcess().SecureId().iId, fpsymType, event.Key()->iCode, event.Key()->iScanCode, "
         "event.Key()->iModifiers, handle);\n"
         "\telse if (fpsymType == EEventFocusLost || fpsymType == EEventFocusGained || "
         "fpsymType == EEventFocusGroupChanged || fpsymType == EEventWindowGroupsChanged)\n"
         "\t\tRDebug::Printf(\"wsevent: sid %08x type %d handle 0x%x\", RProcess().SecureId().iId, fpsymType, handle);\n"
         "\t}\n")
t = t.replace(anchor, trace)
inc = "#include <f32file.h>\n"
if t.count(inc) != 1:
    sys.exit(f"diag_wsevent: {p}: no #include <f32file.h>")
t = t.replace(inc, inc + "#include <e32debug.h>\t// FPSYM_DIAG (diag_wsevent.py)\n")
open(p, "w", encoding="latin-1").write(t)
print(f"diag_wsevent: {p}: key and focus events traced in CCoeEnv::RunL")
