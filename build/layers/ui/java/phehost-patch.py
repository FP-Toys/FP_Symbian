#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script); the file it changes is Phorepoc's (GPL-2.0), and the change is GPL-2.0.
# phehost-patch.py <phehost dir> -- FP_Symbian's seven changes to phehost, for MIDlet games (2026-11-30).
# 1. Keys held down: phehost (javacall/phehost/common/phe_symbian.cpp) sends
# a key's press and its release together, on the window server's EEventKey. A game that moves while a key is held
# (keyPressed sets a flag, keyReleased clears it; or GameCanvas.getKeyStates) then moves one step a press. Here the
# press comes from EEventKeyDown and the release from EEventKeyUp, by scan code (docs/ui-keys-map.md: the phone's and
# the emulator's scan codes), and the window server's auto-repeat (EEventKey with iRepeats) becomes keyRepeated.
# A key that has no scan code of its own here ('*' typed with Shift in the emulator) keeps the old way, on EEventKey.
#    The two soft keys are swapped (2026-12-03): phoneME puts the negative command (Exit, Back) on its left button and
#    the others on the right; skin-patch.py draws the left button on the right, and here the keys follow, so the
#    user finds Exit on the right and Select on the left, as on S60.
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
    case EStdKeyDevice0: return JAVACALL_KEY_SOFT2;   /* FP_Symbian: the left key is MIDP's right button (skin-patch.py swaps the buttons: Exit and Back on the right, as on S60) */
    case EStdKeyDevice1: return JAVACALL_KEY_SOFT1;   /* FP_Symbian: the right key is MIDP's left button, the negative command's */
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
# 4. timing (2026-12-03: a jar took about 20 s to open on the phone): the first frame drawn, and every 5 s how many
# frames were drawn, with the ms since fpjava started (run_symboot.sh puts the Mac's time on every log line as well)
old_draw = """void Draw(TWs& w) {
    const TRect all(TPoint(0, 0), TSize(gW, gH));
    CopyFrame(w);"""
new_draw = """static TUint32 gFrames = 0, gFirstTick = 0, gLastTick = 0, gLastFrames = 0;
void Draw(TWs& w) {
    const TRect all(TPoint(0, 0), TSize(gW, gH));
    // FP_Symbian: timing (phehost-patch.py)
    const TUint32 now = User::NTickCount();
    if (gFrames++ == 0) {
        gFirstTick = gLastTick = now;
        RDebug::Printf("[phehost] first frame (tick %u ms)", now);
    } else if (now - gLastTick >= 5000) {
        RDebug::Printf("[phehost] %u frames in %u ms (%u s since the first)", gFrames - gLastFrames, now - gLastTick,
                       (now - gFirstTick) / 1000);
        gLastTick = now;
        gLastFrames = gFrames;
    }
    CopyFrame(w);"""
assert t.count(old_draw) == 1, "phehost-patch: draw anchor"
t = t.replace(old_draw, new_draw)
# 5. no endless redrawing (2026-12-03: about 300 frames a second in the emulator, the whole screen each time, while
# a MIDlet loaded): Draw invalidates the window, the window server answers with a redraw event, and that event set
# gFlush, so the next timer tick drew again, for ever. A redraw event that Draw's own Invalidate caused is not a
# reason to draw again; one from the window server (another window gone from over this one) still is
old_inv = "    w.iWin.Invalidate(all);\n"
assert t.count(old_inv) == 1, "phehost-patch: invalidate anchor"
t = t.replace(old_inv, "    gSelfRedraw = 1;   // FP_Symbian: the redraw event this causes is ours (phehost-patch.py)\n" + old_inv)
old_red = """            w.iWs.RedrawReady(&w.iRdSt);
            gFlush = 1;"""
assert t.count(old_red) == 1, "phehost-patch: redraw anchor"
t = t.replace(old_red, """            w.iWs.RedrawReady(&w.iRdSt);
            if (gSelfRedraw)
                gSelfRedraw = 0;   // FP_Symbian: caused by Draw's own Invalidate (phehost-patch.py)
            else
                gFlush = 1;""")
old_flag = "volatile TInt gFlush = 0;\n"
assert t.count(old_flag) == 1, "phehost-patch: flag anchor"
t = t.replace(old_flag, old_flag + "static TInt gSelfRedraw = 0;   // FP_Symbian (phehost-patch.py)\n")
open(p, "w").write(t)

# 6. Hebrew letters in phehost's own fonts (2026-12-03: a Hebrew MIDlet's text was all "?"). MIDP draws text through
# javacall_font_draw (midp/font.c), with three monospaced bitmap fonts (midp/font_data.c: ASCII, Latin-1, Greek and
# Cyrillic, from DejaVu Sans Mono), and anything outside them as "?". The 27 letters (0x05D0-0x05EA) are added as a
# fifth range, from the hand-drawn letters of hebrew_glyphs.py scaled to each cell. midp-hebrew.py puts a string in
# display order before it gets here (gx_draw_chars)
import os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hebrew_glyphs import scaled, FIRST, LAST
hdr = sys.argv[1].rstrip("/") + "/midp/phe_font.h"
h = open(hdr).read()
assert h.count("#define PHE_NRANGES 4") == 1, "phehost-patch: PHE_NRANGES anchor"
open(hdr, "w").write(h.replace("#define PHE_NRANGES 4", "#define PHE_NRANGES 5   /* FP_Symbian: + Hebrew (phehost-patch.py) */"))
fd = sys.argv[1].rstrip("/") + "/midp/font_data.c"
f = open(fd).read()
old_r = "    { 0x0401, 0x045f, 248 },\n};"
assert f.count(old_r) == 1, "phehost-patch: ranges anchor"
count = 343                      # the glyphs before (0x20-0x7E, 0xA0-0xFF, Greek, Cyrillic)
f = f.replace(old_r, "    { 0x0401, 0x045f, 248 },\n    { 0x%04x, 0x%04x, %d },   /* FP_Symbian: Hebrew (phehost-patch.py) */\n};"
              % (FIRST, LAST, count))
new_count = count + LAST - FIRST + 1
for name, (cw, ch, asc) in (("small", (6, 10, 7)), ("medium", (7, 13, 10)), ("large", (10, 18, 15))):
    decl = "const unsigned short phe_glyph_%s[%d][%d] = {" % (name, count, ch)
    assert f.count(decl) == 1, "phehost-patch: %s anchor" % name
    f = f.replace(decl, "const unsigned short phe_glyph_%s[%d][%d] = {" % (name, new_count, ch))
    start = f.find("phe_glyph_%s[" % name)
    end = f.find("};", start)
    rows = "".join("    {%s},  /* U+%04X */\n" % (",".join("0x%03x" % v for v in scaled(c, cw, ch, asc)), c)
                   for c in range(FIRST, LAST + 1))
    f = f[:end] + rows + f[end:]
open(fd, "w").write(f)

# 7. the locale (microedition.locale): fpjava's choice (apps/fpjava/fpmain.cpp: he-IL for a suite with Hebrew in its
# name or its MIDlets' names), not always en-US; with he-IL phoneME's LCDUI lays out right to left (2026-12-03)
inp = sys.argv[1].rstrip("/") + "/midp/input.c"
i_t = open(inp).read()
old_loc = """javacall_result javacall_input_get_locale(/*OUT*/ char locale[6]) {"""
assert i_t.count(old_loc) == 1, "phehost-patch: locale anchor"
i_t = i_t.replace(old_loc, """extern const char* fpb_locale(void);   /* FP_Symbian: fpjava's choice (phehost-patch.py) */
javacall_result javacall_input_get_locale(/*OUT*/ char locale[6]) {
    if (fpb_locale) {
        int k;
        const char* l = fpb_locale();
        for (k = 0; k < 6; k++) locale[k] = l[k];
        return JAVACALL_OK;
    }""")
open(inp, "w").write(i_t)

# 8. a loading screen, not black (2026-12-03: a jar took about 3 s to its first picture, on a black screen): until
# MIDP flushes its first frame (phe_ws_flush), Draw shows the system's background, the suite's name (fpjava reads it
# from midlets.txt: fpb_title) and "Loading..."
old_fl = """extern "C" void phe_ws_flush(void) {
    gFlush = 1;
}"""
assert t.count(old_fl) == 1, "phehost-patch: flush anchor"
t = t.replace(old_fl, """extern "C" void phe_ws_flush(void) {
    gJavaDrew = 1;   // FP_Symbian: the loading screen goes (phehost-patch.py)
    gFlush = 1;
}""")
old_fl2 = "static TInt gSelfRedraw = 0;   // FP_Symbian (phehost-patch.py)\n"
assert t.count(old_fl2) == 1, "phehost-patch: flag anchor 2"
t = t.replace(old_fl2, old_fl2 + """volatile TInt gJavaDrew = 0;   // FP_Symbian: MIDP has drawn a frame (phehost-patch.py)
extern "C" const unsigned short* fpb_title(void);   // FP_Symbian: the suite's name, from fpjava

""")
old_draw8 = "static TUint32 gFrames = 0, gFirstTick = 0, gLastTick = 0, gLastFrames = 0;\n"
assert t.count(old_draw8) == 1, "phehost-patch: splash anchor"
t = t.replace(old_draw8, """// FP_Symbian: the loading screen (phehost-patch.py): the system's background, the suite's name and "Loading..."
void DrawSplash(TWs& w) {
    const TRect all(TPoint(0, 0), TSize(gW, gH));
    w.iGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    w.iGc->SetBrushColor(TRgb(0xEE, 0xF2, 0xF7));
    w.iGc->SetPenStyle(CGraphicsContext::ENullPen);
    w.iGc->DrawRect(all);
    w.iGc->SetBrushStyle(CGraphicsContext::ENullBrush);
    w.iGc->SetPenStyle(CGraphicsContext::ESolidPen);
    CFont* font = NULL;
    if (w.iScreen->GetNearestFontToDesignHeightInPixels(font, TFontSpec(_L("DejaVu Sans Condensed"), 20)) != KErrNone)
        return;
    w.iGc->UseFont(font);
    TBuf<64> name;
    const unsigned short* title = fpb_title();
    for (TInt i = 0; title && title[i] && i < name.MaxLength(); i++)
        name.Append(TChar(title[i]));
    // Hebrew in display order (a name is one direction): the characters reversed
    TBool rtl = EFalse;
    for (TInt i = 0; i < name.Length() && !rtl; i++)
        rtl = name[i] >= 0x0590 && name[i] <= 0x05FF;
    if (rtl)
        for (TInt a = 0, b = name.Length() - 1; a < b; a++, b--) {
            const TText c = name[a]; name[a] = name[b]; name[b] = c;
        }
    w.iGc->SetPenColor(TRgb(0x45, 0x5A, 0x78));
    const TInt y = gH / 2 - 10;
    w.iGc->DrawText(name, TPoint((gW - font->TextWidthInPixels(name)) / 2, y));
    _LIT(KLoading, "Loading...");
    w.iGc->SetPenColor(TRgb(0x8A, 0x96, 0xA8));
    w.iGc->DrawText(KLoading, TPoint((gW - font->TextWidthInPixels(KLoading)) / 2, y + font->HeightInPixels() + 12));
    w.iGc->DiscardFont();
    w.iScreen->ReleaseFont(font);
}
""" + old_draw8)
old_blt = "    w.iGc->BitBlt(TPoint(0, 0), w.iBmp, all);\n"
assert t.count(old_blt) == 1, "phehost-patch: blit anchor"
t = t.replace(old_blt, "    if (gJavaDrew) w.iGc->BitBlt(TPoint(0, 0), w.iBmp, all); else DrawSplash(w);   // FP_Symbian\n")
open(p, "w").write(t)
print("phehost-patch: applied")
