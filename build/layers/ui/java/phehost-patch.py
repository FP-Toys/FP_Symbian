#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script); the file it changes is Phorepoc's (GPL-2.0), and the change is GPL-2.0.
# phehost-patch.py <phehost dir> -- FP_Symbian's three changes to phehost, for MIDlet games (2026-11-30).
# 1. Keys held down: phehost (javacall/phehost/common/phe_symbian.cpp) sends
# a key's press and its release together, on the window server's EEventKey. A game that moves while a key is held
# (keyPressed sets a flag, keyReleased clears it; or GameCanvas.getKeyStates) then moves one step a press. Here the
# press comes from EEventKeyDown and the release from EEventKeyUp, by scan code (docs/ui-keys-map.md: the phone's and
# the emulator's scan codes), and the window server's auto-repeat (EEventKey with iRepeats) becomes keyRepeated.
# A key that has no scan code of its own here ('*' typed with Shift in the emulator) keeps the old way, on EEventKey.
# 2. End closes a MIDlet cleanly: fphome asks the application in front to close (TApaTask::EndTask: a window server
# EEventUser event, EApaSystemEventShutdown) and kills it 3 s later if it is still there. phehost did not answer, so
# a game was killed in the middle of whatever it was writing (its record stores). Now the request becomes
# javanotify_shutdown(): MIDP destroys the MIDlet (destroyApp) and the VM ends.
# Run on a fresh copy of phehost (build-fpjava.sh copies it from the phejrt checkout first); it checks its anchors.
import sys

p = sys.argv[1].rstrip("/") + "/common/phe_symbian.cpp"
t = open(p).read()
if "FP_Symbian: keys held down" in t:
    print("phehost-patch: already applied")
    sys.exit(0)

old_map = "TInt gEvLog = 0;\n"
new_map = r'''// FP_Symbian: keys held down (java/phehost-patch.py). Scan codes -> javacall keys (0 = not a MIDP key)
TInt MapScan(TInt aScan) {
    switch (aScan) {
    case EStdKeyUpArrow: return JAVACALL_KEY_UP;
    case EStdKeyDownArrow: return JAVACALL_KEY_DOWN;
    case EStdKeyLeftArrow: return JAVACALL_KEY_LEFT;
    case EStdKeyRightArrow: return JAVACALL_KEY_RIGHT;
    case EStdKeyDevice3: case EStdKeyEnter: return JAVACALL_KEY_SELECT;
    case EStdKeyDevice0: return JAVACALL_KEY_SOFT1;
    case EStdKeyDevice1: return JAVACALL_KEY_SOFT2;
    case EStdKeyBackspace: return JAVACALL_KEY_CLEAR;
    case EStdKeyYes: return JAVACALL_KEY_SEND;
    case EStdKeyNkpAsterisk: return '*';
    case EStdKeyHash: return '#';
    case EStdKeyNkp0: return '0';
    default: break;
    }
    if (aScan >= '0' && aScan <= '9')
        return aScan;
    if (aScan >= EStdKeyNkp1 && aScan <= EStdKeyNkp9)
        return '1' + (aScan - EStdKeyNkp1);
    return 0;
}

TInt gEvLog = 0;
'''
assert t.count(old_map) == 1, "phehost-patch: gEvLog anchor"
t = t.replace(old_map, new_map)

old_key = '''    } else if (ev.Type() == EEventKey) {
        const TInt k = MapKey(ev.Key()->iCode);
        if (gEvLog++ < 40) RDebug::Printf("[phehost] key code %d -> javacall %d", (TInt)ev.Key()->iCode, k);
        if (k) {
            javanotify_key_event((javacall_key)k, JAVACALL_KEYPRESSED);
            javanotify_key_event((javacall_key)k, JAVACALL_KEYRELEASED);
        }
    }
'''
new_key = '''    } else if (ev.Type() == EEventKeyDown || ev.Type() == EEventKeyUp) {
        const TInt k = MapScan(ev.Key()->iScanCode);
        if (gEvLog++ < 60) RDebug::Printf("[phehost] scan %d %s -> javacall %d", (TInt)ev.Key()->iScanCode,
            ev.Type() == EEventKeyDown ? "down" : "up", k);
        if (k)
            javanotify_key_event((javacall_key)k, ev.Type() == EEventKeyDown ? JAVACALL_KEYPRESSED : JAVACALL_KEYRELEASED);
    } else if (ev.Type() == EEventKey) {
        if (MapScan(ev.Key()->iScanCode)) {
            // its press and release come with EEventKeyDown and EEventKeyUp; this is the auto-repeat, or nothing
            if (ev.Key()->iRepeats > 0)
                javanotify_key_event((javacall_key)MapScan(ev.Key()->iScanCode), JAVACALL_KEYREPEATED);
        } else {
            const TInt k = MapKey(ev.Key()->iCode);
            if (gEvLog++ < 60) RDebug::Printf("[phehost] key code %d -> javacall %d", (TInt)ev.Key()->iCode, k);
            if (k) {
                javanotify_key_event((javacall_key)k, JAVACALL_KEYPRESSED);
                javanotify_key_event((javacall_key)k, JAVACALL_KEYRELEASED);
            }
        }
    }
'''
assert t.count(old_key) == 1, "phehost-patch: EEventKey anchor"
t = t.replace(old_key, new_key)
old_inc = '#include "javacall_penevent.h"\n'
assert t.count(old_inc) == 1, "phehost-patch: include anchor"
t = t.replace(old_inc, old_inc + '#include "javacall_lifecycle.h"\n')
old_end = """    } else if (ev.Type() == EEventKey) {
        if (MapScan("""
new_end = """    } else if (ev.Type() == EEventUser && *reinterpret_cast<TInt*>(ev.EventData()) == 1) {
        // FP_Symbian: EApaSystemEventShutdown (apgtask.h), from TApaTask::EndTask (fphome's End): a clean end
        RDebug::Printf("[phehost] asked to close: javanotify_shutdown");
        javanotify_shutdown();
    } else if (ev.Type() == EEventKey) {
        if (MapScan("""
assert t.count(old_end) == 1, "phehost-patch: shutdown anchor"
t = t.replace(old_end, new_end)
# 3. the window group at the normal priority, and left where the user puts it: phehost put it at ordinal priority
# 1000 and brought it to the front again every second (for Phorepoc's boot, where the UI starts after it), so
# neither the home screen (Call) nor an application started from it could come in front of a running MIDlet
old_prio = "w.iGroup.SetOrdinalPosition(0, 1000);\n"
assert t.count(old_prio) == 1, "phehost-patch: priority anchor"
t = t.replace(old_prio, "w.iGroup.SetOrdinalPosition(0);   // FP_Symbian: priority 0 (phehost-patch.py), not 1000\n")
old_front = "if ((++w.iTicks % 40) == 0) w.iGroup.SetOrdinalPosition(0, 1000);   // stay in front of the UI that starts later"
assert t.count(old_front) == 1, "phehost-patch: front anchor"
t = t.replace(old_front, "++w.iTicks;   // FP_Symbian: not brought to the front again (phehost-patch.py)")
open(p, "w").write(t)
print("phehost-patch: applied")
