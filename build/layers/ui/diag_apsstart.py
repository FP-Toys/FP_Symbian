"""diag_apsstart -- FP_Symbian ui layer, TEMPORARY diagnostic: name the active object behind apsexe's stray signal.

FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.

usage: python3 diag_apsstart.py <APSSTART.CPP>   (apply.sh runs it on the build volume's copy, never on ~/fpsym-src)

Why (2026-11-29): apsexe.exe (the app list server) panics E32USER-CBase 46 (EReqStrayEvent) right after akncapserver's
CEikonEnv talks to it: a request completed and no active object in its scheduler was active with a completed status.
On ARM the scheduler loop is machine coded (uc_utl.cia), but it calls WaitForAnyRequest() through the vtable, and
apsexe installs its own scheduler class (CSvActiveScheduler). This overrides WaitForAnyRequest(): after the wait, if no
active object is ready, it prints every active object (address, vtable, IsActive, iStatus) before the panic. The vtable
address names the class through rom.map and the DLL's ELF. iActiveQ is private in CActiveScheduler, so e32base.h is
included first with `private` defined as `public` (access does not change the layout). Remove it once apsexe runs.
"""
import sys

p = sys.argv[1]
t = open(p, encoding="latin-1").read()
if "FPSYM_DIAG" in t:
    sys.exit(0)

head = """// FPSYM_DIAG (build/layers/ui/diag_apsstart.py): TEMPORARY, see there
#define private public
#include <e32base.h>
#undef private
#include <e32debug.h>
"""

old_decl = "\tvirtual void Error(TInt anError) const;\n\t};"
if t.count(old_decl) != 1:
    sys.exit(f"diag_apsstart: {p}: CSvActiveScheduler's declaration is not in the expected form")
t = t.replace(old_decl, "\tvirtual void Error(TInt anError) const;\n\tvirtual void WaitForAnyRequest();\n\t};")

anchor = "static void CleanupRFbsSession(TAny*)"
if t.count(anchor) != 1:
    sys.exit(f"diag_apsstart: {p}: no CleanupRFbsSession to put the override in front of")
t = t.replace(anchor, """
void CSvActiveScheduler::WaitForAnyRequest()
	{
	User::WaitForAnyRequest();
	TDblQueIter<CActive> it(iActiveQ);
	CActive* a;
	while ((a = it++) != NULL)
		{
		if (a->IsActive() && a->iStatus != KRequestPending)
			return;
		}
	RDebug::Printf("apsdiag: stray signal; active objects:");
	it.SetToFirst();
	while ((a = it++) != NULL)
		{
		RDebug::Printf("apsdiag:   ao %08x vtable %08x active %d status %d", (TUint)a, *(TUint*)a, a->IsActive(),
			a->iStatus.Int());
		}
	}

""" + anchor)

open(p, "w", encoding="latin-1").write(head + t)
print(f"diag_apsstart: {p}: CSvActiveScheduler::WaitForAnyRequest lists the active objects on a stray signal")
