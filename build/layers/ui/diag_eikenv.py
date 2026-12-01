"""diag_eikenv -- FP_Symbian ui layer, TEMPORARY diagnostic: trace CEikonEnv's construction to the serial log.

FP_Symbian (2026). EPL-1.0.

usage: python3 diag_eikenv.py <EIKENV.CPP>   (apply.sh runs it on the build volume's copy, never on ~/fpsym-src)

Why (2026-11-25): helloavkon was killed with Exit type 0, reason -1. CEikonEnv::HandleError calls User::Exit(aError)
when an error comes before the environment is fully constructed, so ConstructAppFromCommandLineL left KErrNotFound,
before the application factory ran. That function and CEikonEnv::ConstructL have ~25 steps that open files,
servers and plug-ins. This puts an RDebug::Printf("eikenv: <step>") before each statement of the two bodies, so the
last line in the log names the step that left. Remove it (apply.sh) once Avkon applications start.

2026-11-29: the same trace on the rest of the start-up chain (docs/ui-startup-map.md, section G), so that one run
shows every step and not only the first place it stops: akncapserver's CAknCapAppServerAppUi::ConstructL,
eiksrvui's CEikServAppUi::ConstructL, and the application UI bases CAknAppUiBase/CAknAppUi::BaseConstructL and
CEikAppUi::BaseConstructL. A statement whose line ends in a // comment is traced too (it was skipped).
"""
import re
import sys

p = sys.argv[1]
t = open(p, encoding="latin-1").read()
if "FPSYM_DIAG" in t:
    sys.exit(0)

FUNCS = {
    "EIKENV.CPP": ["EXPORT_C void CEikonEnv::ConstructL(TBool aInitialFocusState, TInt aWindowGroupID)",
                   "EXPORT_C void CEikonEnv::ConstructAppFromCommandLineL(const TApaApplicationFactory& "
                   "aApplicationFactory,const CApaCommandLine& aCommandLine)",
                   "EXPORT_C void CEikonEnv::InitSystemFontsL()"],
    # the next step that left, 2026-11-25: LafEnv ELafEnvPostCoeEnvConstructL = CAknEnv::ConstructL
    "aknenv.cpp": ["EXPORT_C void CAknEnv::ConstructL()",
                   # 2026-11-29: akncapserver's CAknEnv stopped in LoadAknLayoutL (emulator): trace the loader too
                   "TBool CAknEnv::LoadAknLayoutL(TAknLayoutId aId, const TAknLayoutConfigScreenMode& aScreenMode, "
                   "TAknUiZoom aUiZoom)"],
    "AknCapServerEntry.cpp": ["void CAknCapAppServerAppUi::ConstructL()"],
    "EIKSRVUI.CPP": ["void CEikServAppUi::ConstructL()"],
    "AknAppUi.cpp": ["EXPORT_C void CAknAppUiBase::BaseConstructL( TInt aAppUiFlags )",
                     "EXPORT_C void CAknAppUi::BaseConstructL(TInt aAppUiFlags)"],
    "EIKAPPUI.CPP": ["EXPORT_C void CEikAppUi::BaseConstructL(TInt aAppUiFlags)"],
    # 2026-11-29: eiksrvui's CEikServNotifyAlert::ConstructL left KErrNotFound inside ConstructSleepingDialogL even
    # with the FEP repository complete: the whole construction chain of that dialog (EIKSRVUI.RSS
    # r_eikserv_notifier_dialog2: soft keys, a heading pane, a message query with a rich text editor)
    "EIKDIALG.CPP": ["void CEikDialog::CommonConstructSleepingDialogL(TInt aResourceId)",
                     "void CEikDialog::BaseConstructL()",
                     "void CEikDialog::StaticConstructL(TInt aResourceId)",
                     "EXPORT_C void CEikDialog::ConstructFromResourceL(TResourceReader& aReader)",
                     "void CEikDialog::CreateButtonGroupContainerL(TInt aResourceId)"],
    "EIKDPAGE.CPP": ["void CEikDialogPage::ConstructFromResourceL(TResourceReader& aReader, TBool aFormControl )",
                     "CEikCaptionedControl* CEikDialogPage::ConstructLineL(TResourceReader& aReader)"],
    "EIKCAPC.CPP": ["EXPORT_C void CEikCaptionedControl::ConstructFromResourceL(TResourceReader& aReader)"],
    "aknPopupHeadingPane.cpp": ["EXPORT_C void CAknPopupHeadingPane::ConstructFromResourceL(TResourceReader &aReader)"],
    "aknmessagequerycontrol.cpp": ["EXPORT_C void CAknMessageQueryControl::ConstructFromResourceL( TResourceReader& aReader )",
                                   "void CAknMessageQueryControl::CreateEditorL()"],
    "EIKEDWIN.CPP": ["void CEikEdwin::CEikEdwinExtension::ConstructL(CEikEdwin* aEdwin)",
                     "EXPORT_C void CEikEdwin::BaseConstructL()",
                     "EXPORT_C void CEikEdwin::CreateTextAndLayoutL(CParaFormatLayer* aParaFormatLayer,CCharFormatLayer* aCharFormatLayer)",
                     "EXPORT_C void CEikEdwin::ConstructL(TInt aEdwinFlags,TInt aWidthInChars,TInt aTextLimit,TInt aNumberOfLines)"],
    "eikcba.cpp": ["void CEikCba::ConstructL(TInt aResourceId)",
                   "void CEikCba::ConstructFromResourceL(TResourceReader& aReader)",
                   "void CEikCba::BaseConstructL()"],
}[p.replace("\\", "/").rsplit("/", 1)[-1]]
TAG = {"EIKENV.CPP": "eikenv", "aknenv.cpp": "aknenv", "AknCapServerEntry.cpp": "akncapsrv",
       "EIKSRVUI.CPP": "eiksrvui", "AknAppUi.cpp": "aknappui", "EIKAPPUI.CPP": "eikappui",
       "EIKDIALG.CPP": "eikdialg", "EIKDPAGE.CPP": "eikdpage", "EIKCAPC.CPP": "eikcapc",
       "aknPopupHeadingPane.cpp": "aknheading", "aknmessagequerycontrol.cpp": "aknmsgquery", "EIKEDWIN.CPP": "eikedwin",
       "eikcba.cpp": "eikcba"}[
    p.replace("\\", "/").rsplit("/", 1)[-1]]


def body_span(text, sig):
    # the body's { is the first thing after the signature that is not white space or a comment (a doc comment can sit
    # between them, and the next function's body must not be taken for this one's)
    j = text.index(sig) + len(sig)
    while True:
        if text[j].isspace():
            j += 1
        elif text.startswith("/*", j):
            j = text.index("*/", j) + 2
        elif text.startswith("//", j):
            j = text.index("\n", j)
        elif text[j] == "{":
            break
        else:
            sys.exit(f"diag_eikenv: no body after {sig[:60]}")
    depth, k = 0, j
    while True:
        c = text[k]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return j, k
        k += 1


n = 0
for sig in FUNCS:
    sig = sig if sig in t else sig.replace("EXPORT_C ", "")
    if t.count(sig) != 1:
        sys.exit(f"diag_eikenv: {sig[:60]}... not found once in {p}")
    a, b = body_span(t, sig)
    body = t[a:b]
    out = []
    prev = "{"	# the last code line before this one, without comments: the body's own {
    for line in body.split("\n"):
        # the statement without a trailing // comment (a // inside a string literal is rare enough here)
        s = re.sub(r"\s*//.*$", "", line).strip()
        # a plain statement at the body's first level: one tab of indent, ends with ;, not a declaration-only line
        # and the start of a statement: the code line before it ended one (a continuation line can also end in ;)
        starts = prev.endswith((";", "{", "}")) or prev.startswith("#")
        if starts and re.match(r"^(\t| {4})[A-Za-z_]", line) and s.endswith(";") and \
                not s.startswith(("return", "else", "case")):
            label = re.sub(r'["\\%]', "", s)[:70]
            out.append(f'\tRDebug::Printf("{TAG}: {label}"); /* FPSYM_DIAG */')
            n += 1
        out.append(line)
        code = re.sub(r"/\*.*?\*/", "", s).strip()
        if code:
            prev = code
    t = t[:a] + "\n".join(out) + t[b:]

# aknenv.cpp, 2026-11-29: LoadAknLayoutL found no matching layout pack (bestPacks->Count() == 0 on a 240x320
# screen): print how many instances the CDL engine found, what is asked for, and each pack's id/size/zoom/style
if p.endswith("aknenv.cpp"):
    old = "    TInt count = refs->CountRefs();\n"
    if t.count(old) == 1:
        t = t.replace(old, old + '\tRDebug::Printf("aknenv: layout: %d instances; want id %d size %dx%d zoom %d style %d", '
                      'count, aId, aScreenMode.PixelsTwipsAndRotation().iPixelSize.iWidth, '
                      'aScreenMode.PixelsTwipsAndRotation().iPixelSize.iHeight, aUiZoom, '
                      'aScreenMode.ScreenStyleHash()); /* FPSYM_DIAG */\n')
    old = "        LayoutPack::CInstance* pack = LayoutPack::CInstance::NewLC(ref);\n"
    if t.count(old) == 1:
        t = t.replace(old, old + '\t\tRDebug::Printf("aknenv: layout:   pack id %d size %dx%d zoom %d style %d", pack->id(), '
                      'pack->size().iWidth, pack->size().iHeight, pack->zoom(), pack->styleHash()); /* FPSYM_DIAG */\n')
# aknenv.cpp, 2026-11-29: the pack matched (240x320, zoom 0) and then akncapserver hung inside "if (count)", the
# same 157 log lines after 5 and after 10 minutes: trace every step of that block
if p.endswith("aknenv.cpp"):
    for stmt in ["TSecureId thisProcessId = process.SecureId();",
                 "TCdlRef cdlFontRef = CDL_Font::CustomisationInstance().Ref();",
                 "CCdlRefs* allRefs = CCdlRefs::NewLC();",
                 "CCdlRefs* packRefs = CdlExplorerUtils::CreateRefsLC(*pack, pack->contents());",
                 "allRefs->AppendL(*packRefs);",
                 "CdlEngine::SetLocalStateL(*allRefs);",
                 "iEikonEnv->ScreenDevice()->SetScreenSizeAndRotation(aScreenMode.PixelsTwipsAndRotation());",
                 "SetConeFontSizeArrayL();",
                 "iEikonEnv->UpdateSystemFontsL();",
                 "CleanupStack::PopAndDestroy();\t// CleanupLayoutPacks"]:
        i = t.find(stmt, t.find("TBool CAknEnv::LoadAknLayoutL(TAknLayoutId aId"))
        if i < 0:
            sys.exit(f"diag_eikenv: {stmt[:50]} not found in LoadAknLayoutL")
        label = re.sub(r'["\\%]', "", stmt)[:60]
        t = t[:i] + f'RDebug::Printf("aknenv: load: {label}"); /* FPSYM_DIAG */ ' + t[i:]
# EIKSRVUI.CPP, 2026-11-29: eiksrvs left in CEikServNotifyAlert::ConstructL (the last trace line): print the leave
# code, then leave with it as before
if p.endswith("EIKSRVUI.CPP"):
    old = "    alert->ConstructL();\n"
    if t.count(old) != 1:
        sys.exit("diag_eikenv: alert->ConstructL() not found once in EIKSRVUI.CPP")
    t = t.replace(old, '    TRAPD(fpsymAlertErr, alert->ConstructL()); /* FPSYM_DIAG */\n'
                  '    RDebug::Printf("eiksrvui: alert->ConstructL -> %d", fpsymAlertErr); /* FPSYM_DIAG */\n'
                  '    User::LeaveIfError(fpsymAlertErr); /* FPSYM_DIAG */\n')
t = "#include <e32debug.h> /* FPSYM_DIAG */\n" + t
open(p, "w", encoding="latin-1").write(t)
print(f"diag_eikenv: {p}: {n} trace lines")
