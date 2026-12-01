// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpflash.cpp -- Flashlight: fills screen with white (or colored) light.
//
// Keys:
//   select            toggle ON / OFF
//   left soft         cycle color (white → red → green → blue)
//   right soft        exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidFlash = { 0xE0FB006C };

const TRgb KColors[] = { KRgbWhite, TRgb(0xFF,0,0), TRgb(0,0xFF,0), TRgb(0,0,0xFF) };
const TInt KNumColors = 4;
_LIT(KColorNames0, "White");
_LIT(KColorNames1, "Red");
_LIT(KColorNames2, "Green");
_LIT(KColorNames3, "Blue");
}

class CFlashView : public CCoeControl
	{
public:
	~CFlashView() { delete iKeepAlive; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iKeepAlive = CPeriodic::NewL(CActive::EPriorityLow);
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (FpUi::IsSelect(aKey.iCode))
			{
			iOn = !iOn;
			if (iOn)
				iKeepAlive->Start(5000000, 5000000, TCallBack(KeepAlive, this));
			else
				iKeepAlive->Cancel();
			}
		else if (aKey.iCode == EKeyDevice0)
			iColorIdx = (iColorIdx + 1) % KNumColors;
		else if (aKey.iCode == EKeyDevice1)
			{ iKeepAlive->Cancel(); static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	static TInt KeepAlive(TAny*)
		{
		User::ResetInactivityTime();
		return KErrNone;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		TRect r = Rect();

		if (iOn)
			{
			gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
			gc.SetBrushColor(KColors[iColorIdx]);
			gc.SetPenStyle(CGraphicsContext::ENullPen);
			gc.DrawRect(r);

			const CFont* font = iEikonEnv->NormalFont();
			gc.UseFont(font);
			TRgb textCol = (iColorIdx == 0) ? KRgbBlack : KRgbWhite;
			gc.SetPenColor(textCol);
			TInt baseline = r.Height() / 2 + font->AscentInPixels() / 2;
			gc.DrawText(_L("ON"), r, baseline, CGraphicsContext::ECenter);
			gc.DiscardFont();
			}
		else
			{
			const CFont* font = iEikonEnv->NormalFont();
			const TInt lh = FpUi::LineHeight(*font);
			TRect body = FpUi::Frame(gc, r, *font, _L("Flashlight"), _L("Color"), _L("Exit"));

			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					_L("Press OK to turn on"), 0, FpUi::Dim());
			body.iTl.iY += lh + 4;

			TBuf<20> col(_L("Color: "));
			switch (iColorIdx)
				{
				case 0: col.Append(KColorNames0); break;
				case 1: col.Append(KColorNames1); break;
				case 2: col.Append(KColorNames2); break;
				case 3: col.Append(KColorNames3); break;
				}
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), col, 0, FpUi::Text());
			}
		}

	TBool iOn;
	TInt iColorIdx;
	CPeriodic* iKeepAlive;
	};

class CFlashAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CFlashView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CFlashAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CFlashView* iView;
	};
class CFlashDoc : public CAknDocument { public: CFlashDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CFlashAppUi; } };
class CFlashApp : public CAknApplication { TUid AppDllUid() const { return KUidFlash; } CApaDocument* CreateDocumentL() { return new (ELeave) CFlashDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CFlashApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
