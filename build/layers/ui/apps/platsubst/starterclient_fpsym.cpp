// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// starterclient_fpsym.cpp -- a stand-in starterclient.dll: the S60 starter's client, with no starter to talk to.
//
// Why (2026-12-06, docs/s60-ui/stage4-scan.md): the Settings application's language plug-in (GSLangPlugin) links the
// starter's client, to restart the phone after the display language changes. The real client (devicesrv, clayer) sits
// on the system state manager's adaptation and UI provider, which this build does not have; FP_Symbian starts through
// bootui, not the S60 starter. Here the starter is "not there": Connect says KErrNotSupported, so the plug-in does
// not ask for a restart, and every other request does nothing or says KErrNotSupported. Exports: the real library's
// .def (clayer/eabi/starterclientu.def), through components_ui.py's "def" entry.
#include <starterclient.h>

EXPORT_C TInt RStarterSession::Connect()
	{
	return KErrNotSupported;
	}

EXPORT_C TInt RStarterSession::SetState(const TGlobalState /*aState*/)
	{
	return KErrNotSupported;
	}

EXPORT_C void RStarterSession::Reset(const TResetReason /*aReason*/)
	{
	}

EXPORT_C void RStarterSession::Shutdown()
	{
	}

EXPORT_C TInt RStarterSession::ResetNetwork()
	{
	return KErrNotSupported;
	}

EXPORT_C TBool RStarterSession::IsRTCTimeValid()
	{
	return ETrue;
	}

EXPORT_C TInt RStarterSession::ActivateRfForEmergencyCall()
	{
	return KErrNotSupported;
	}

EXPORT_C TInt RStarterSession::DeactivateRfAfterEmergencyCall()
	{
	return KErrNotSupported;
	}

EXPORT_C TInt RStarterSession::EndSplashScreen()
	{
	return KErrNotSupported;
	}
