// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// hwrmvibraclient_fpsym.cpp -- a stand-in hwrmvibraclient.dll: a vibra client that controls no vibration motor.
//
// Why (2026-11-30, docs/work-plan.md task 2): installed S60 applications link the vibra client (SymbiMaze, the first
// .sis package installed here) and create a CHWRMVibra at start. The real client talks to the hardware resource
// manager server, which needs its plug-ins and a vibra adaptation the Nokia 215 does not have under FP_Symbian.
// Creation succeeds (an earlier version left KErrNotSupported, which SymbiMaze traps; but a leave through an old
// GCCE application's frames is not caught yet under FP_Symbian, docs/work-plan.md, so nothing here leaves): the
// vibra is "not allowed" and switched off in the profile, so applications do not start it, and every request does
// nothing. Exports: the real library's .def (vibra/eabi/HWRMVibraClientU.DEF), through components_ui.py's "def"
// entry; the rest of the API is reached through the object's virtual table.
#include <HWRMVibra.h>

namespace
{
class CNoVibra : public CHWRMVibra
	{
public:
	void ReserveVibraL() {}
	void ReserveVibraL(TBool /*aRestoreState*/, TBool /*aForceNoCCoeEnv*/) {}
	void ReleaseVibra() {}
	void StartVibraL(TInt /*aDuration*/) {}
	void StartVibraL(TInt /*aDuration*/, TInt /*aIntensity*/) {}
	void StopVibraL() {}
	TVibraModeState VibraSettings() const { return EVibraModeOFF; }
	TVibraStatus VibraStatus() const { return EVibraStatusNotAllowed; }
	void PulseVibraL() {}
	void PulseVibraL(TInt /*aDuration*/) {}
	void PulseVibraL(TInt /*aDuration*/, TInt /*aIntensity*/) {}
	void SetFeedbackObserver(MHWRMVibraFeedbackObserver* /*aCallback*/) {}
	TVibraFeedbackModeState VibraFeedbackSettings() const { return EVibraFeedbackModeOFF; }
	};
}

EXPORT_C CHWRMVibra* CHWRMVibra::NewL()
	{
	return new (ELeave) CNoVibra;
	}

EXPORT_C CHWRMVibra* CHWRMVibra::NewLC()
	{
	CHWRMVibra* v = new (ELeave) CNoVibra;
	CleanupStack::PushL(v);
	return v;
	}

EXPORT_C CHWRMVibra* CHWRMVibra::NewL(MHWRMVibraObserver* /*aCallback*/)
	{
	return NewL();
	}

EXPORT_C CHWRMVibra* CHWRMVibra::NewLC(MHWRMVibraObserver* /*aCallback*/)
	{
	return NewLC();
	}
