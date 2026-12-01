// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmuid.cpp -- displays HAL EMachineUid on screen, as a hex value.
#include <e32base.h>
#include <e32keys.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <hal.h>
#include "fpui.h"

const TUid KUidFpMuid = { 0xE0FB007B };

class CMuidView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iValue = 0;
		iError = HAL::Get(HALData::EMachineUid, iValue);
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice1 || aKey.iCode == EKeyDevice0)
			{
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

private:
	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TRect body = FpUi::Frame(gc, Rect(), font, _L("Machine UID"), _L(""), _L("Exit"));

		const TInt line = FpUi::LineHeight(font);
		TInt y = body.iTl.iY + 20;

		if (iError != KErrNone)
			{
			TBuf<48> err;
			err.Format(_L("HAL error: %d"), iError);
			FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)),
					err, 0, FpUi::Accent());
			return;
			}

		TBuf<32> hex;
		hex.Format(_L("0x%08X"), iValue);
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)),
				_L("EMachineUid"), 0, FpUi::Dim());
		y += line + 4;
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)),
				hex, 0, FpUi::Accent());

		y += line + 16;
		TBuf<32> dec;
		dec.Format(_L("%d"), iValue);
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)),
				_L("Decimal"), 0, FpUi::Dim());
		y += line + 4;
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)),
				dec, 0, FpUi::Text());
		}

	TInt iValue;
	TInt iError;
	};

class CMuidAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CMuidView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CMuidAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
private:
	CMuidView* iView;
	};

class CMuidDocument : public CAknDocument
	{
public:
	CMuidDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CMuidAppUi; }
	};

class CMuidApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpMuid; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CMuidDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CMuidApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
