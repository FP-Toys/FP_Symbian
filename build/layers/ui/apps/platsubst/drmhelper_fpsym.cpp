// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// drmhelper_fpsym.cpp -- DRMHelper.dll built from the DRM package's own no-DRM stand-ins, src/DRMHelperStub.cpp
// (included below) and src/RDRMHelperStub.cpp (drmhelper.mmp), both Nokia, EPL-1.0, unchanged.
//
// Why: the skin server (aknskinsrv) creates a CDRMHelper at start-up and calls it for every skin and wallpaper;
// unregistered, those calls are link stubs (EUSRNIMP). The real helper needs the whole DRM framework (rights
// server, CAF, the parsers). The package ships DRMHelperStub.cpp for products without DRM (drmhelper.pro builds it
// when __DRM is off); its functions report "no rights needed" and succeed, which is what the skin server expects
// for unprotected skins. We do not set __DRM, but the .pro also adds the full helper's other sources, so we build
// the stub through this file instead.
//
// One thing is out of step in the release: the stub's HandleServerAppExit uses a member iSchemeHandler that the
// public DRMHelper.h of the same release no longer declares (the URL scheme handler was dropped from the class).
// The stub never sets it, so here it names a value that is always a null pointer: reading it gives NULL, deleting it
// deletes nothing and assigning to it does nothing (no data, so the DLL keeps no writable static data).
// schemehandler.h (next to this file) is the empty header the stub includes for that class.
#include <e32base.h>

struct TFpsymNoSchemeHandler
	{
	operator CBase*() const { return NULL; }
	void operator=(CBase* /*aIgnored*/) const {}
	};
#define iSchemeHandler TFpsymNoSchemeHandler()

#include "../../oss.FCL.sf.mw.drm/omadrm/drmhelper/src/DRMHelperStub.cpp"
