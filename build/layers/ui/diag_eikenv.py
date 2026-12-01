"""diag_eikenv -- FP_Symbian ui layer, TEMPORARY diagnostic: trace CEikonEnv's construction to the serial log.

FP_Symbian (2026). EPL-1.0.

usage: python3 diag_eikenv.py <EIKENV.CPP>   (apply.sh runs it on the build volume's copy, never on ~/fpsym-src)

Why (2026-11-25): helloavkon was killed with Exit type 0, reason -1. CEikonEnv::HandleError calls User::Exit(aError)
when an error comes before the environment is fully constructed, so ConstructAppFromCommandLineL left KErrNotFound,
before the application factory ran. That function and CEikonEnv::ConstructL have ~25 steps that open files,
servers and plug-ins. This puts an RDebug::Printf("eikenv: <step>") before each statement of the two bodies, so the
last line in the log names the step that left. Remove it (apply.sh) once Avkon applications start.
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
    "aknenv.cpp": ["EXPORT_C void CAknEnv::ConstructL()"],
}[p.replace("\\", "/").rsplit("/", 1)[-1]]


def body_span(text, sig):
    i = text.index(sig)
    j = text.index("\n\t{", i) if "\n\t{" in text[i:i + 2000] else text.index("{", i)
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
    for line in body.split("\n"):
        s = line.strip()
        # a plain statement at the body's first level: one tab of indent, ends with ;, not a declaration-only line
        if re.match(r"^(\t| {4})[A-Za-z_]", line) and s.endswith(";") and not s.startswith(("return", "else", "case")):
            label = re.sub(r'["\\%]', "", s)[:70]
            tag = "eikenv" if p.endswith("EIKENV.CPP") else "aknenv"
            out.append(f'\tRDebug::Printf("{tag}: {label}"); /* FPSYM_DIAG */')
            n += 1
        out.append(line)
    t = t[:a] + "\n".join(out) + t[b:]

t = "#include <e32debug.h> /* FPSYM_DIAG */\n" + t
open(p, "w", encoding="latin-1").write(t)
print(f"diag_eikenv: {p}: {n} trace lines")
