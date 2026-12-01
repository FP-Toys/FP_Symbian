// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// goommonitor_fpsym.cpp -- a stand-in goommonitor.dll (the graphics out-of-memory monitor of ALF/uiaccelerator).
//
// Why: the product variant defines SYMBIAN_BUILD_GCE, so akncapserver.exe (StartOOM, AknCapServerEntry.cpp) calls
// CreateGOOMWatcherThreadL(). The real one is in uiaccelerator's hitchcock (ALF), which the ui layer does not build;
// without a provider the call would be a link stub, and a stub panics (EUSRNIMP) past the TRAP.
//
// It returns without a thread (there is no graphics memory to watch without ALF), as success. Not a leave: StartOOM
// is a CIdle callback that deletes its own CIdle and then returns that TRAP's error, and a non-zero return asks the
// deleted CIdle to run again (CIdle::RunL -> Start -> SetActive on an object no longer in the scheduler:
// E32USER-CBase 49, EActiveNotAdded, in the system-critical akncapserver; emulator, 2026-11-29, caught by
// build/tools/symcatch). On a phone the real monitor starts and the return is 0.
#include <e32base.h>
#include <goommonitor.h>

EXPORT_C void CreateGOOMWatcherThreadL()
	{
	}
