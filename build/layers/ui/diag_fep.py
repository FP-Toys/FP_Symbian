"""diag_fep -- FP_Symbian ui layer, TEMPORARY diagnostic: why CONE does not load the FEP (fpfep).

FP_Symbian (2026). EPL-1.0.

usage: python3 diag_fep.py <COEFEP.CPP> <COEMAIN.CPP>   (apply.sh runs it on the build volume's copies)

Why (2026-11-30, build18): typing in DEdit gives the digits themselves ("2233") and the right soft key exits:
fpfep, the default FEP of the central repository 0x10272618 (key 0x1001 "::E0FB0021"), is not in the application.
CCoeFepLoader (COEFEP.CPP) loads it from an active object after CCoeEnv::ConstructL; a leave there goes to its
RunError, which deletes the loader and says nothing. This prints the FEP names the repository gives and the error.
"""
import sys

fep, main = sys.argv[1], sys.argv[2]
t = open(fep, encoding="latin-1").read()
if "FPSYM_DIAG" not in t:
    old = "TInt CCoeFepLoader::RunError(TInt aError)\n\t{\n"
    if t.count(old) != 1:
        sys.exit(f"diag_fep: {fep}: CCoeFepLoader::RunError is not the expected one")
    t = t.replace(old, old + "\tRDebug::Printf(\"cone: FEP loader: error %d\", aError);\t// FPSYM_DIAG (diag_fep.py)\n")
    t = "#include <e32debug.h>\t// FPSYM_DIAG (diag_fep.py)\n" + t
    open(fep, "w", encoding="latin-1").write(t)
t = open(main, encoding="latin-1").read()
if "FPSYM_DIAG_FEP" not in t:
    old = "\tTInt error=repository.Get(ERepositoryKey_DynamicFepId, fepId);\n"
    if t.count(old) != 1:
        sys.exit(f"diag_fep: {main}: EnsureCorrectFepIsLoadedL is not the expected one")
    t = t.replace(old, old + "\tRDebug::Print(_L(\"cone: FEP dynamic %d '%S'\"), error, &fepId);\t// FPSYM_DIAG_FEP (diag_fep.py)\n")
    old2 = "\t\tUser::LeaveIfError(repository.Get(ERepositoryKey_DefaultFepId, fepId));\n"
    if t.count(old2) != 1:
        sys.exit(f"diag_fep: {main}: no default FEP read")
    t = t.replace(old2, "\t\t{ const TInt e = repository.Get(ERepositoryKey_DefaultFepId, fepId);\t// FPSYM_DIAG_FEP\n"
                  "\t\tRDebug::Print(_L(\"cone: FEP default %d '%S'\"), e, &fepId);\n\t\tUser::LeaveIfError(e); }\n")
    open(main, "w", encoding="latin-1").write(t)
print("diag_fep: the FEP loading traced")
