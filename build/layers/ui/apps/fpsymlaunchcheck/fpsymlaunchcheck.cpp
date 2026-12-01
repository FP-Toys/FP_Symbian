// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsymlaunchcheck.cpp -- a rule-based launch plug-in (ECOM interface 0x1020d466, CAppLaunchChecker) that has no
// opinion: OkayToLaunchL always returns EAppLaunchIndifferent, so launching behaves as with no plug-in at all.
//
// Why it exists: apsexe.exe (CApaAppArcServer::ConstructL -> CApaScanningRuleBasedPlugIns::NewL ->
// ScanForRuleBasedPlugInsL) calls REComSession::ListImplementationsL(0x1020d466) without a TRAP. With no plug-in of
// that interface registered, ECOM leaves KEComErrNoInterfaceIdentified (-17004), the app list server's construction
// fails and the thread dies (E32USER-CBase 46), so akncapserver.exe is never started (phone, 2026-11-28). The S60
// devices had their own rule-based plug-ins, which were not published.
#include <ApLaunchChecker.h>
#include <ecom/implementationproxy.h>

class CFpsymLaunchChecker : public CAppLaunchChecker
	{
public:
	static CFpsymLaunchChecker* NewL() { return new(ELeave) CFpsymLaunchChecker; }
	TAppLaunchCode OkayToLaunchL(const TUid /*aAppToLaunch*/, TApaTaskList& /*aTaskList*/)
		{
		return EAppLaunchIndifferent;
		}
	};

const TImplementationProxy ImplementationTable[] =
	{
	IMPLEMENTATION_PROXY_ENTRY(0xE0FB0011, CFpsymLaunchChecker::NewL)
	};

EXPORT_C const TImplementationProxy* ImplementationGroupProxy(TInt& aTableCount)
	{
	aTableCount = sizeof(ImplementationTable) / sizeof(TImplementationProxy);
	return ImplementationTable;
	}
