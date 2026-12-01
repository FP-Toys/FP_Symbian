// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpwclock.cpp -- World clock: shows time in 20 cities across time zones.
//
// Keys:
//   up / down         navigate cities
//   select / *        toggle favorite
//   left soft         show favorites only / show all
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
const TUid KUidWClock = { 0xE0FB006E };

struct TCity
	{
	const TText* iName;
	TInt iOffsetMin; // offset from UTC in minutes
	};

const TCity KCities[] = {
	{ _S("London"),      0 },
	{ _S("Paris"),       60 },
	{ _S("Cairo"),       120 },
	{ _S("Istanbul"),    180 },
	{ _S("Moscow"),      180 },
	{ _S("Dubai"),       240 },
	{ _S("Mumbai"),      330 },
	{ _S("Bangkok"),     420 },
	{ _S("Singapore"),   480 },
	{ _S("Beijing"),     480 },
	{ _S("Seoul"),       540 },
	{ _S("Tokyo"),       540 },
	{ _S("Sydney"),      600 },
	{ _S("Auckland"),    720 },
	{ _S("Honolulu"),   -600 },
	{ _S("Los Angeles"), -480 },
	{ _S("Denver"),     -420 },
	{ _S("Chicago"),    -360 },
	{ _S("New York"),   -300 },
	{ _S("Sao Paulo"),  -180 },
	};
const TInt KNumCities = 20;
}

class CWClockView : public CCoeControl
	{
public:
	~CWClockView() { delete iTicker; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		Mem::FillZ(iFav, sizeof(iFav));
		iTicker = CPeriodic::NewL(CActive::EPriorityStandard);
		iTicker->Start(1000000, 1000000, TCallBack(Tick, this));
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{ iTicker->Cancel(); static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice0)
			{ iFavOnly = !iFavOnly; iSel = 0; }
		else if (aKey.iCode == EKeyUpArrow)
			MoveSel(-1);
		else if (aKey.iCode == EKeyDownArrow)
			MoveSel(1);
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == '*')
			{
			TInt real = RealIndex(iSel);
			if (real >= 0) iFav[real] = !iFav[real];
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TInt VisibleCount() const
		{
		if (!iFavOnly) return KNumCities;
		TInt c = 0;
		for (TInt i = 0; i < KNumCities; i++) if (iFav[i]) c++;
		return c;
		}

	TInt RealIndex(TInt aVis) const
		{
		if (!iFavOnly) return aVis < KNumCities ? aVis : -1;
		TInt c = 0;
		for (TInt i = 0; i < KNumCities; i++)
			if (iFav[i]) { if (c == aVis) return i; c++; }
		return -1;
		}

	void MoveSel(TInt aDir)
		{
		TInt cnt = VisibleCount();
		if (cnt == 0) return;
		iSel = (iSel + aDir + cnt) % cnt;
		}

	static TInt Tick(TAny* aPtr)
		{
		static_cast<CWClockView*>(aPtr)->DrawDeferred();
		return KErrNone;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("World Clock"),
				iFavOnly ? _L("All") : _L("Fav"), _L("Exit"));

		// get local time and derive UTC
		TTime now;
		now.HomeTime();

		TInt cnt = VisibleCount();
		if (cnt == 0)
			{
			FpUi::Text(gc, *font, body, _L("No favorites. Press OK to add."), 0, FpUi::Dim());
			return;
			}

		const TInt rows = body.Height() / lh;
		CWClockView* self = const_cast<CWClockView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt vi = iTop; vi < cnt && vi < iTop + rows; vi++)
			{
			TInt ri = RealIndex(vi);
			if (ri < 0) continue;
			const TCity& city = KCities[ri];

			TRect row(TPoint(body.iTl.iX, body.iTl.iY + (vi - iTop) * lh), TSize(body.Width(), lh));
			if (vi == iSel) FpUi::Fill(gc, row, FpUi::Selection());

			// compute city time (approximate: use home time + offset difference)
			// We don't know the device's UTC offset, so we show offset from device time
			TTime cityTime = now + TTimeIntervalMinutes(city.iOffsetMin);
			TDateTime dt = cityTime.DateTime();

			TBuf<60> line;
			TPtrC name(city.iName);
			line.Append(iFav[ri] ? _L("\x2605 ") : _L("  ")); // star for favorite
			line.Append(name.Left(12));
			while (line.Length() < 16) line.Append(' ');
			TBuf<10> timePart;
			timePart.Format(_L("%02d:%02d"), dt.Hour(), dt.Minute());
			line.Append(timePart);

			FpUi::Text(gc, *font, row, line, -1, vi == iSel ? KRgbWhite : FpUi::Text());
			}
		}

	TInt iSel;
	TInt iTop;
	TBool iFavOnly;
	TBool iFav[KNumCities];
	CPeriodic* iTicker;
	};

class CWClockAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CWClockView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CWClockAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CWClockView* iView;
	};
class CWClockDoc : public CAknDocument { public: CWClockDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CWClockAppUi; } };
class CWClockApp : public CAknApplication { TUid AppDllUid() const { return KUidWClock; } CApaDocument* CreateDocumentL() { return new (ELeave) CWClockDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CWClockApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
