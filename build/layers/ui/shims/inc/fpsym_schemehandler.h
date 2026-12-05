// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsym_schemehandler.h -- CSchemeHandler (the browser's URL scheme handler, mw.web's schemehandler.h) for the Menu
// Content Service's URL items (menuurlhandler.cpp), inline. There is no browser in this build, so opening a URL item
// leaves KErrNotSupported. components_ui.py "mcsmenuhandler" -includes this: the build finds another header by the
// name schemehandler.h, without the class (2026-12-02, docs/ui-roadmap.md step 3.0)
#ifndef FPSYM_SCHEMEHANDLER_H
#define FPSYM_SCHEMEHANDLER_H

#include <e32base.h>

class CSchemeHandler : public CBase
	{
public:
	static CSchemeHandler* NewL(const TDesC& /*aUrl*/) { return new (ELeave) CSchemeHandler; }
	void HandleUrlStandaloneL() { User::Leave(KErrNotSupported); }
	void HandleUrlEmbeddedL() { User::Leave(KErrNotSupported); }
	};

#endif
