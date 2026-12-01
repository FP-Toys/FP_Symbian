// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// remconinterfacebase_fpsym.cpp -- a stand-in remconinterfacebase.dll: a remote control interface selector without a
// remote control server.
//
// Why (2026-11-30, docs/work-plan.md task 2): installed S60 applications take the media keys of a headset through
// RemCon (SymbiMaze: CRemConInterfaceSelector::NewL, CRemConCoreApiTarget::NewL, OpenTargetL, in its view's
// construction, untrapped). Until now the library was only link stubs (components_neo.py), so that panicked
// EUSRNIMP. The real one needs remconclient, remcontypes and the RemCon server with its bearers, none of which this
// build has; and its OpenTargetL would leave without the server (a leave through an old GCCE application's frames is
// not caught yet under FP_Symbian). So: a selector that opens nothing and never reports a key, and nothing leaves.
// Exports: the real library's .def (remotecontrolfw/client/intermediate/eabi/remconinterfacebaseU.DEF) through
// components_ui.py's "def" entry; the rest stay link stubs.
#include <remconinterfaceselector.h>

// a plain CBase object for the selector: the real class's members (TRemConAddress, of remcontypes.dll) would need
// libraries this build does not have; the application keeps the pointer, calls OpenTargetL and deletes it
namespace
{
class CNoSelector : public CBase
	{
	};
}

EXPORT_C CRemConInterfaceSelector* CRemConInterfaceSelector::NewL()
	{
	return reinterpret_cast<CRemConInterfaceSelector*>(new (ELeave) CNoSelector);
	}

EXPORT_C void CRemConInterfaceSelector::OpenTargetL()
	{
	}

EXPORT_C void CRemConInterfaceSelector::OpenControllerL()
	{
	}
