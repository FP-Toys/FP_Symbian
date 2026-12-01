// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// oommonitor_fpsym.cpp -- a stand-in oommonitor.dll (appsupport's out-of-memory monitor), the client side only.
//
// Why: every Avkon application that exits through CAknAppShutter::ExitL (aknshut.cpp) calls
// ROomMonitorSession::Connect, which without a provider was a link stub: EUSRNIMP at every Exit (PDF, Explorer,
// Battery; emulator, 2026-12-01). The monitor's server is never started here: NeoSymbian's classicui patch takes
// CreateOOMWatcherThreadL out of akncapserver's StartOOM. So Connect says so (KErrNotSupported, which ExitL checks)
// and nothing talks to a server; a caller that does not check gets "memory is there" answers.
#include <e32base.h>
#include <oommonitorsession.h>

class CMemoryMonitor;

EXPORT_C void SetMemoryMonitorTls(CMemoryMonitor* /*aMonitor*/)
	{
	}

EXPORT_C void CreateOOMWatcherThreadL()
	{
	}

EXPORT_C TInt ROomMonitorSession::Connect()
	{
	return KErrNotSupported;
	}

EXPORT_C TInt ROomMonitorSession::RequestFreeMemory(TInt /*aBytesRequested*/)
	{
	return KErrNone;
	}

EXPORT_C void ROomMonitorSession::RequestFreeMemory(TInt /*aBytesRequested*/, TRequestStatus& aStatus)
	{
	TRequestStatus* s = &aStatus;
	User::RequestComplete(s, KErrNone);
	}

EXPORT_C TInt ROomMonitorSession::RequestOptionalRam(TInt aBytesRequested, TInt /*aMinimumBytesNeeded*/,
		TInt /*aPluginId*/, TInt& aBytesAvailable)
	{
	aBytesAvailable = aBytesRequested;
	return KErrNone;
	}

EXPORT_C void ROomMonitorSession::RequestOptionalRam(TInt /*aBytesRequested*/, TInt /*aMinimumBytesNeeded*/,
		TInt /*aPluginId*/, TRequestStatus& aStatus)
	{
	TRequestStatus* s = &aStatus;
	User::RequestComplete(s, KErrNone);
	}

EXPORT_C void ROomMonitorSession::CancelRequestFreeMemory()
	{
	}

EXPORT_C void ROomMonitorSession::ThisAppIsNotExiting(TInt /*aWgId*/)
	{
	}

EXPORT_C void ROomMonitorSession::SetOomPriority(TOomPriority /*aPriority*/)
	{
	}
