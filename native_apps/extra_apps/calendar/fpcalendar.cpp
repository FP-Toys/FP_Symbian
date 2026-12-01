// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpcalendar.cpp -- month-view calendar with day navigation.
//
// Keys:
//   left / right        prev / next day
//   up / down            prev / next week
//   * / #                prev / next month
//   left soft key        go to today
//   right soft key       exit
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
const TUid KUidCal = { 0xE0FB006F };

TBool IsLeap(TInt y) { return (y%4==0 && y%100!=0) || y%400==0; }
TInt DaysInMonth(TInt m, TInt y)
	{
	static const TInt d[] = {31,28,31,30,31,30,31,31,30,31,30,31};
	if (m == 2 && IsLeap(y)) return 29;
	return d[m-1];
	}
// day of week for 1st of month (0=Sun)
TInt FirstDow(TInt m, TInt y)
	{
	// Tomohiko Sakamoto
	static const TInt t[] = {0,3,2,5,0,3,5,1,4,6,2,4};
	if (m < 3) y--;
	return (y + y/4 - y/100 + y/400 + t[m-1] + 1) % 7;
	}
}

class CCalView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		TTime now; now.HomeTime();
		TDateTime dt = now.DateTime();
		iYear = dt.Year(); iMonth = dt.Month() + 1; iDay = dt.Day() + 1;
		iTodayY = iYear; iTodayM = iMonth; iTodayD = iDay;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice0)
			{ iYear=iTodayY; iMonth=iTodayM; iDay=iTodayD; DrawDeferred(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyRightArrow)
			{ iDay++; if (iDay > DaysInMonth(iMonth, iYear)) { iDay=1; iMonth++; if(iMonth>12){iMonth=1;iYear++;} } }
		else if (aKey.iCode == EKeyLeftArrow)
			{ iDay--; if (iDay<1) { iMonth--; if(iMonth<1){iMonth=12;iYear--;} iDay=DaysInMonth(iMonth,iYear); } }
		else if (aKey.iCode == EKeyDownArrow)
			{
			iDay += 7;
			TInt dim = DaysInMonth(iMonth, iYear);
			if (iDay > dim) { iDay -= dim; iMonth++; if(iMonth>12){iMonth=1;iYear++;} }
			}
		else if (aKey.iCode == EKeyUpArrow)
			{
			iDay -= 7;
			if (iDay < 1) { iMonth--; if(iMonth<1){iMonth=12;iYear--;} iDay += DaysInMonth(iMonth,iYear); }
			}
		else if (aKey.iCode == '*')
			{ iMonth--; if(iMonth<1){iMonth=12;iYear--;} TInt dim=DaysInMonth(iMonth,iYear); if(iDay>dim) iDay=dim; }
		else if (aKey.iCode == '#')
			{ iMonth++; if(iMonth>12){iMonth=1;iYear++;} TInt dim=DaysInMonth(iMonth,iYear); if(iDay>dim) iDay=dim; }
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		// month names
		static const TDesC* const KMonths[] = {
			&_L("January"), &_L("February"), &_L("March"), &_L("April"),
			&_L("May"), &_L("June"), &_L("July"), &_L("August"),
			&_L("September"), &_L("October"), &_L("November"), &_L("December") };

		TBuf<30> title;
		title.Append(*KMonths[iMonth-1]);
		title.AppendFormat(_L(" %d"), iYear);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Calendar"), _L("Today"), _L("Exit"));

		// month/year header
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), title, 0, FpUi::Accent());
		body.iTl.iY += lh + 2;

		// day-of-week headers
		_LIT(KDow, "Su Mo Tu We Th Fr Sa");
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), KDow, 0, FpUi::Dim());
		body.iTl.iY += lh;

		// grid
		const TInt cellW = body.Width() / 7;
		const TInt cellH = lh;
		TInt dow = FirstDow(iMonth, iYear);
		TInt dim = DaysInMonth(iMonth, iYear);

		for (TInt d = 1; d <= dim; d++)
			{
			TInt col = (dow + d - 1) % 7;
			TInt row = (dow + d - 1) / 7;
			TInt x = body.iTl.iX + col * cellW;
			TInt y = body.iTl.iY + row * cellH;
			TRect cell(TPoint(x, y), TSize(cellW, cellH));

			if (y + cellH > body.iBr.iY) break;

			TBool isToday = (d == iTodayD && iMonth == iTodayM && iYear == iTodayY);
			TBool isSel = (d == iDay);

			if (isSel)
				FpUi::Fill(gc, cell, FpUi::Selection());
			else if (isToday)
				FpUi::Fill(gc, cell, TRgb(0x1E, 0x40, 0x60));

			TBuf<4> num;
			num.Num(d);
			TRgb col2 = isSel ? KRgbWhite : (isToday ? FpUi::Accent() : FpUi::Text());
			FpUi::Text(gc, *font, cell, num, 0, col2);
			}
		}

	TInt iYear, iMonth, iDay;
	TInt iTodayY, iTodayM, iTodayD;
	};

class CCalAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new(ELeave) CCalView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CCalAppUi() { if(iView){RemoveFromStack(iView);delete iView;} }
	CCalView* iView;
	};
class CCalDoc : public CAknDocument { public: CCalDoc(CAknApplication& a):CAknDocument(a){} CEikAppUi* CreateAppUiL(){return new(ELeave) CCalAppUi;} };
class CCalApp : public CAknApplication { TUid AppDllUid() const{return KUidCal;} CApaDocument* CreateDocumentL(){return new(ELeave) CCalDoc(*this);} };
EXPORT_C CApaApplication* NewApplication() { return new CCalApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
