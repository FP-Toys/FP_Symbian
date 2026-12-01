// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// hwrmlightclient_fpsym.cpp -- a stand-in hwrmlightclient.dll: a light client that controls no light.
//
// Why: Avkon and aknskins create a CHWRMLight (the status pane clock, the screen saver's light handling) and do not
// trap the creation; unregistered, CHWRMLight::NewL is a link stub (EUSRNIMP). The real client talks to the
// hardware resource manager server, which needs its plug-ins and a light adaptation that the 215 does not have yet.
// Creation succeeds; reserving and switching do nothing, the status of every target is "unknown" and no target is
// supported. Only the constructors are exported (eabi/HWRMLightClientU.DEF); the callers reach the rest through
// the virtual table.
#include <HWRMLight.h>

CHWRMLight::CHWRMLight()
	{
	}

void CHWRMLight::ConstructL(MHWRMLightObserver* /*aCallback*/)
	{
	}

EXPORT_C CHWRMLight* CHWRMLight::NewL()
	{
	return NewL(NULL);
	}

EXPORT_C CHWRMLight* CHWRMLight::NewLC()
	{
	return NewLC(NULL);
	}

EXPORT_C CHWRMLight* CHWRMLight::NewL(MHWRMLightObserver* aCallback)
	{
	CHWRMLight* self = NewLC(aCallback);
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CHWRMLight* CHWRMLight::NewLC(MHWRMLightObserver* aCallback)
	{
	CHWRMLight* self = new(ELeave) CHWRMLight;
	CleanupStack::PushL(self);
	self->ConstructL(aCallback);
	return self;
	}

EXPORT_C CHWRMLight::~CHWRMLight()
	{
	}

void CHWRMLight::ReserveLightL(TInt /*aTarget*/)
	{
	}

void CHWRMLight::ReserveLightL(TInt /*aTarget*/, TBool /*aRestoreState*/, TBool /*aForceNoCCoeEnv*/)
	{
	}

void CHWRMLight::ReleaseLight(TInt /*aTarget*/)
	{
	}

void CHWRMLight::LightOnL(TInt /*aTarget*/)
	{
	}

void CHWRMLight::LightOnL(TInt /*aTarget*/, TInt /*aDuration*/)
	{
	}

void CHWRMLight::LightOnL(TInt /*aTarget*/, TInt /*aDuration*/, TInt /*aIntensity*/, TBool /*aFadeIn*/)
	{
	}

void CHWRMLight::LightBlinkL(TInt /*aTarget*/)
	{
	}

void CHWRMLight::LightBlinkL(TInt /*aTarget*/, TInt /*aDuration*/)
	{
	}

void CHWRMLight::LightBlinkL(TInt /*aTarget*/, TInt /*aDuration*/, TInt /*aOnDuration*/, TInt /*aOffDuration*/,
		TInt /*aIntensity*/)
	{
	}

void CHWRMLight::LightOffL(TInt /*aTarget*/)
	{
	}

void CHWRMLight::LightOffL(TInt /*aTarget*/, TInt /*aDuration*/)
	{
	}

void CHWRMLight::LightOffL(TInt /*aTarget*/, TInt /*aDuration*/, TBool /*aFadeOut*/)
	{
	}

CHWRMLight::TLightStatus CHWRMLight::LightStatus(TInt /*aTarget*/) const
	{
	return ELightStatusUnknown;
	}

TInt CHWRMLight::SupportedTargets() const
	{
	return 0;
	}
