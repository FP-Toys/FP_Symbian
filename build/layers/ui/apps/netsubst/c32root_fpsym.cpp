// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// c32root_fpsym.cpp -- a stand-in c32root.dll (the Comms Root Server's client): the comms framework cannot be
// started, because this build has none.
//
// Why (2026-11-30, docs/work-plan.md task 14): ETel's client (etel.dll, LIBRARY c32root.lib) starts the comms
// framework with StartC32() when it cannot find the telephony server; c32root.dll was not built, so the call was the
// emitter's link stub and a program that connected to ETel (Quickoffice's "Updates and upgrades") was killed
// (EUSRNIMP). Here the framework is not there (KErrNotFound), so RTelServer::Connect fails as on a phone without
// telephony, and the program goes on. The rest of the 2010 library's exports (C32ROOTU.DEF beside this file: the root
// server's session) are left to the emitter's unimplemented-export stubs: they panic if called.
#include <e32base.h>
#include <e32debug.h>

IMPORT_C TInt StartC32();
IMPORT_C TInt StartC32Full();
IMPORT_C TInt StartC32WithCMISuppressions(const TDesC& aCMIFilesToSuppress);

EXPORT_C TInt StartC32()
	{
	RDebug::Printf("c32root (FP_Symbian): no comms framework (C32) to start");
	return KErrNotFound;
	}

EXPORT_C TInt StartC32Full()
	{
	return StartC32();
	}

EXPORT_C TInt StartC32WithCMISuppressions(const TDesC& /*aCMIFilesToSuppress*/)
	{
	return StartC32();
	}
