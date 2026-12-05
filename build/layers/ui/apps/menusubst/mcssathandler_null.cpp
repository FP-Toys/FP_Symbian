// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// mcssathandler_null.cpp -- in place of menucontentsrv/extsrc/mcssathandler.cpp (components_ui.py, "mcssathandler").
// The release's CMcsSatHandler::ConstructL connects to the SAT (SIM Application Toolkit) server, and the Menu Content
// Service builds one at start, unguarded: with no SAT server (no SIM in this phone's build) the menu's engine would
// not start. This one answers as for a SIM without a toolkit application: no name, no icon, not shown. The idea is
// Phorepoc's (Phorepoc/core os/toolchain/shims/mcssathandler_null, EPL-2.0 OR GPL-2.0-or-later); this file is ours.
// The RSatSession/RSatIcon members stay unconnected (2026-12-02, docs/ui-roadmap.md step 3.0).
#include <e32base.h>
#include "mcssathandler.h"

EXPORT_C CMcsSatHandler* CMcsSatHandler::NewL()
	{
	return new (ELeave) CMcsSatHandler();
	}

CMcsSatHandler::CMcsSatHandler()
	{
	}

CMcsSatHandler::~CMcsSatHandler()
	{
	}

EXPORT_C CAknIcon* CMcsSatHandler::LoadIconL()
	{
	return NULL;
	}

EXPORT_C TInt CMcsSatHandler::GetName(TDes& aName)
	{
	aName.Zero();
	return KErrNotFound;
	}

EXPORT_C TBool CMcsSatHandler::CheckVisibility()
	{
	return EFalse;
	}
