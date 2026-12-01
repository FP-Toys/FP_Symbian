// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// remconcoreapi_fpsym.cpp -- a stand-in remconcoreapi.dll: the core remote control API's target, without a server.
//
// Why: see remconinterfacebase_fpsym.cpp (2026-11-30, SymbiMaze). CRemConCoreApiTarget::NewL gives an object that
// the application keeps and deletes; with no server it never calls the application's observer. It is a plain CBase
// object: the real class's members and virtual functions belong to the RemCon client this build does not have, and
// the applications seen only keep the pointer. Exports: the real library's .def
// (remotecontrolfw/client/coreapi/eabi/remconcoreapiU.DEF) through components_ui.py's "def" entry; the rest stay link
// stubs (the observer's default functions included: nothing calls them without a server).
#include <remconcoreapitarget.h>

namespace
{
class CNoTarget : public CBase
	{
	};
}

EXPORT_C CRemConCoreApiTarget* CRemConCoreApiTarget::NewL(CRemConInterfaceSelector& /*aInterfaceSelector*/,
		MRemConCoreApiTargetObserver& /*aObserver*/)
	{
	return reinterpret_cast<CRemConCoreApiTarget*>(new (ELeave) CNoTarget);
	}
