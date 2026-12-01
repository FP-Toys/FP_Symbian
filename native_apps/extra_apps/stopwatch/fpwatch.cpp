// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpwatch.cpp -- Stopwatch + countdown timer with big digit display and lap times.
//
// Keys:
//   select            start / stop
//   #                 reset
//   *                 lap (stopwatch mode, up to 20)
//   left soft         switch mode (stopwatch / timer)
//   right soft        exit
//   0-9               set timer value (in timer mode, when stopped)
//   up / down         scroll laps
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
const TUid KUidWatch = { 0xE0FB006D };
const TInt KMaxLaps = 20;
const TInt KTickUs = 100000; // 100ms

enum TMode { EStopwatch, ETimer };
}

class CWatchView : public CCoeControl
	{
public:
	~CWatchView() { delete iTicker; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTicker = CPeriodic::NewL(CActive::EPriorityStandard);
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{ iTicker->Cancel(); static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyDevice0)
			{
			if (!iRunning) { iMode = (iMode == EStopwatch) ? ETimer : EStopwatch; Reset(); }
			DrawDeferred(); return EKeyWasConsumed;
			}

		if (FpUi::IsSelect(aKey.iCode))
			{
			if (iRunning)
				{ iRunning = EFalse; iTicker->Cancel(); }
			else
				{
				if (iMode == ETimer && iElapsedTenths == 0 && iTimerSetTenths > 0)
					iElapsedTenths = iTimerSetTenths;
				else if (iMode == ETimer && iElapsedTenths == 0)
					{ DrawDeferred(); return EKeyWasConsumed; }
				iRunning = ETrue;
				iTicker->Start(KTickUs, KTickUs, TCallBack(Tick, this));
				}
			DrawDeferred(); return EKeyWasConsumed;
			}

		if (aKey.iCode == '#')
			{ Reset(); DrawDeferred(); return EKeyWasConsumed; }

		if (aKey.iCode == '*' && iMode == EStopwatch && iRunning && iLapCount < KMaxLaps)
			{
			iLaps[iLapCount++] = iElapsedTenths;
			DrawDeferred(); return EKeyWasConsumed;
			}

		// timer digit input
		if (iMode == ETimer && !iRunning && aKey.iCode >= '0' && aKey.iCode <= '9')
			{
			// enter as HHMMSS: shift digits left
			iTimerDigits[0] = iTimerDigits[1];
			iTimerDigits[1] = iTimerDigits[2];
			iTimerDigits[2] = iTimerDigits[3];
			iTimerDigits[3] = iTimerDigits[4];
			iTimerDigits[4] = iTimerDigits[5];
			iTimerDigits[5] = (TInt)(aKey.iCode - '0');
			TInt h = iTimerDigits[0]*10 + iTimerDigits[1];
			TInt m = iTimerDigits[2]*10 + iTimerDigits[3];
			TInt s = iTimerDigits[4]*10 + iTimerDigits[5];
			iTimerSetTenths = (h * 3600 + m * 60 + s) * 10;
			iElapsedTenths = 0;
			DrawDeferred(); return EKeyWasConsumed;
			}

		if (aKey.iCode == EKeyUpArrow)
			{ if (iLapScroll > 0) iLapScroll--; DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDownArrow)
			{ if (iLapScroll < iLapCount - 1) iLapScroll++; DrawDeferred(); return EKeyWasConsumed; }

		return EKeyWasNotConsumed;
		}

private:
	void Reset()
		{
		if (iRunning) { iRunning = EFalse; iTicker->Cancel(); }
		iElapsedTenths = 0;
		iLapCount = 0;
		iLapScroll = 0;
		Mem::FillZ(iTimerDigits, sizeof(iTimerDigits));
		iTimerSetTenths = 0;
		}

	static TInt Tick(TAny* aPtr)
		{
		CWatchView* self = static_cast<CWatchView*>(aPtr);
		if (self->iMode == EStopwatch)
			self->iElapsedTenths++;
		else
			{
			if (self->iElapsedTenths > 0)
				self->iElapsedTenths--;
			else
				{ self->iRunning = EFalse; self->iTicker->Cancel(); }
			}
		self->DrawDeferred();
		return KErrNone;
		}

	void FormatTime(TDes& aBuf, TInt aTenths) const
		{
		TInt total = aTenths / 10;
		TInt h = total / 3600;
		TInt m = (total % 3600) / 60;
		TInt s = total % 60;
		TInt t = aTenths % 10;
		aBuf.Format(_L("%02d:%02d:%02d.%d"), h, m, s, t);
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TPtrC modeStr = iMode == EStopwatch ? _L("Stopwatch") : _L("Timer");
		TRect body = FpUi::Frame(gc, Rect(), *font, modeStr,
				iMode == EStopwatch ? _L("Timer") : _L("Stopwatch"), _L("Exit"));

		// big time display
		TInt displayTenths;
		if (iMode == ETimer && !iRunning && iElapsedTenths == 0)
			displayTenths = iTimerSetTenths;
		else
			displayTenths = iElapsedTenths;

		TBuf<20> timeBuf;
		FormatTime(timeBuf, displayTenths);

		// draw time large
		TInt bigH = lh * 2;
		TRect timeRect(body.iTl, TSize(body.Width(), bigH));
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Accent());
		gc.DrawText(timeBuf, timeRect, bigH / 2 + font->AscentInPixels() / 2, CGraphicsContext::ECenter);
		gc.DiscardFont();
		body.iTl.iY += bigH + 4;

		// status
		TBuf<30> status;
		if (iRunning) status = _L("Running");
		else if (iMode == ETimer && iElapsedTenths == 0 && iTimerSetTenths == 0) status = _L("Enter time (digits)");
		else status = _L("Stopped");
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), status, 0, FpUi::Dim());
		body.iTl.iY += lh + 2;

		// controls hint
		if (iMode == EStopwatch)
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("OK=Start/Stop *=Lap #=Reset"), 0, FpUi::Dim());
		else
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("OK=Start/Stop #=Reset"), 0, FpUi::Dim());
		body.iTl.iY += lh + 4;

		// laps
		if (iLapCount > 0)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Laps:"), -1, FpUi::Dim());
			body.iTl.iY += lh;
			const TInt rows = body.Height() / lh;
			for (TInt i = iLapScroll; i < iLapCount && i < iLapScroll + rows; i++)
				{
				TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iLapScroll) * lh), TSize(body.Width(), lh));
				TBuf<40> lap;
				lap.Format(_L("#%d  "), i + 1);
				TBuf<20> lt;
				FormatTime(lt, iLaps[i]);
				lap.Append(lt);
				FpUi::Text(gc, *font, row, lap, -1, FpUi::Text());
				}
			}
		}

	TMode iMode;
	TBool iRunning;
	TInt iElapsedTenths;
	TInt iTimerSetTenths;
	TInt iTimerDigits[6];
	TInt iLaps[KMaxLaps];
	TInt iLapCount;
	TInt iLapScroll;
	CPeriodic* iTicker;
	};

class CWatchAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CWatchView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CWatchAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CWatchView* iView;
	};
class CWatchDoc : public CAknDocument { public: CWatchDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CWatchAppUi; } };
class CWatchApp : public CAknApplication { TUid AppDllUid() const { return KUidWatch; } CApaDocument* CreateDocumentL() { return new (ELeave) CWatchDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CWatchApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
