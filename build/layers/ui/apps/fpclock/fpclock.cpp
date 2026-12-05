// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpclock.cpp -- FP_Symbian's clock: the time in large digits, the seconds and the date; a stopwatch and a timer.
//
// Where the time comes from (2026-11-30): the phone has no network time and keeps nothing between runs, so the
// computer that loads Symbian gives it: mac/run_symboot.sh (and build/run.sh on the emulator) write the computer's
// time into the ROM image before it is sent (build/tools/settime.py), and fptime sets it at start (bootui.txt).
// When no time was given the clock says so.
//
// Four pages, left and right arrows go from one to the next (2026-11-30, docs/work-plan.md task 11; World since
// 2026-12-01, from the world clock application, apps/fpwclock, which is not in the ROM):
//   Clock       the time and the date; right soft key: close
//   Stopwatch   left soft key: start / stop; selection key: a lap (while it runs; the last 5 are shown);
//               right soft key: reset (when stopped), else close
//   Timer       the digits set minutes and seconds (they come in from the right: 1 3 0 = 1:30); left soft key:
//               start / pause; right soft key: clear (when not running), else close. At zero the screen flashes
//               "Time's up" and the clock comes to the front, until a key is pressed (no sound: no driver yet)
//   World       20 cities: universal time plus each one's standard offset (no summer time); up and down move the
//               selection; +1 / -1 when the city's date is not the phone's; right soft key: close
// The stopwatch and the timer go on while another application is in front.
#include <e32base.h>
#include <e32keys.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <w32std.h>
#include "fpui.h"

const TUid KUidFpClock = { 0xE0FB0032 };

enum TPage { EPageClock, EPageStopwatch, EPageTimer, EPageWorld, EPageCount };

struct TCity
	{
	const TText* iName;
	TInt iOffsetMin;		// from universal time, standard time
	};
const TCity KCities[] =
	{
	{ (const TText*)L"London", 0 }, { (const TText*)L"Paris", 60 }, { (const TText*)L"Jerusalem", 120 },
	{ (const TText*)L"Cairo", 120 }, { (const TText*)L"Istanbul", 180 }, { (const TText*)L"Moscow", 180 },
	{ (const TText*)L"Dubai", 240 }, { (const TText*)L"Mumbai", 330 }, { (const TText*)L"Bangkok", 420 },
	{ (const TText*)L"Singapore", 480 }, { (const TText*)L"Beijing", 480 }, { (const TText*)L"Tokyo", 540 },
	{ (const TText*)L"Sydney", 600 }, { (const TText*)L"Auckland", 720 }, { (const TText*)L"Honolulu", -600 },
	{ (const TText*)L"Los Angeles", -480 }, { (const TText*)L"Denver", -420 }, { (const TText*)L"Chicago", -360 },
	{ (const TText*)L"New York", -300 }, { (const TText*)L"Sao Paulo", -180 },
	};
const TInt KCityCount = sizeof(KCities) / sizeof(KCities[0]);
const TInt KMaxLaps = 5;

class CClockView : public CCoeControl
	{
public:
	~CClockView()
		{
		delete iTick;
		iLaps.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTick = CPeriodic::NewL(CActive::EPriorityStandard);
		Retime();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		const TUint code = aKey.iCode;
		if (iAlarm)
			{
			iAlarm = EFalse;		// any key: the alarm is seen
			Retime();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (code == EKeyLeftArrow || code == EKeyRightArrow)
			{
			iPage = (iPage + (code == EKeyLeftArrow ? EPageCount - 1 : 1)) % EPageCount;
			Retime();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		const TBool back = code == EKeyDevice1 || code == EKeyBackspace;
		if (iPage == EPageWorld && (code == EKeyUpArrow || code == EKeyDownArrow))
			{
			iCity = (iCity + (code == EKeyUpArrow ? KCityCount - 1 : 1)) % KCityCount;
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (iPage == EPageStopwatch)
			{
			if (code == EKeyDevice0)
				{
				if (iSwRunning)
					iSwBefore += Since(iSwStart);
				else
					iSwStart.UniversalTime();
				iSwRunning = !iSwRunning;
				}
			else if (FpUi::IsSelect(code) && iSwRunning)
				{
				iLaps.Insert(Stopwatch(), 0);
				if (iLaps.Count() > KMaxLaps)
					iLaps.Remove(KMaxLaps);
				}
			else if (back && !iSwRunning && (iSwBefore > 0 || iLaps.Count()))
				{
				iSwBefore = 0;
				iLaps.Reset();
				}
			else if (back)
				Close();
			Retime();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (iPage == EPageTimer)
			{
			if (code >= '0' && code <= '9' && !iTmRunning && !iTmLeft)
				{
				iTmDigits = (iTmDigits * 10 + TInt(code - '0')) % 10000;		// MMSS, from the right
				}
			else if (code == EKeyDevice0 || FpUi::IsSelect(code))
				{
				if (iTmRunning)
					{
					iTmLeft -= Since(iTmStart);
					iTmRunning = EFalse;
					}
				else
					{
					if (!iTmLeft)
						{
						const TInt m = iTmDigits / 100, sec = iTmDigits % 100;
						iTmLeft = (TInt64(m) * 60 + sec) * 1000000;
						}
					if (iTmLeft > 0)
						{
						iTmStart.UniversalTime();
						iTmRunning = ETrue;
						}
					}
				}
			else if (back && !iTmRunning && (iTmLeft || iTmDigits))
				{
				iTmLeft = 0;
				iTmDigits = 0;
				}
			else if (back)
				Close();
			Retime();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (back)
			{
			Close();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

private:
	void Close()
		{
		static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
		}

	static TInt64 Since(const TTime& aFrom)
		{
		TTime now;
		now.UniversalTime();
		return now.MicroSecondsFrom(aFrom).Int64();
		}

	TInt64 Stopwatch() const
		{
		return iSwBefore + (iSwRunning ? Since(iSwStart) : 0);
		}

	TInt64 TimerLeft() const
		{
		const TInt64 left = iTmLeft - (iTmRunning ? Since(iTmStart) : 0);
		return left > 0 ? left : 0;
		}

	// a tenth of a second while something counts (or the alarm flashes), else a second
	void Retime()
		{
		iTick->Cancel();
		const TInt us = (iSwRunning || iTmRunning || iAlarm) ? 100000 : 1000000;
		iTick->Start(us, us, TCallBack(Tick, this));
		}

	static TInt Tick(TAny* aSelf)
		{
		CClockView* self = static_cast<CClockView*>(aSelf);
		if (self->iTmRunning && self->TimerLeft() == 0)
			{
			// time's up: the clock to the front, on the timer's page, flashing until a key
			self->iTmRunning = EFalse;
			self->iTmLeft = 0;
			self->iAlarm = ETrue;
			self->iPage = EPageTimer;
			self->iCoeEnv->RootWin().SetOrdinalPosition(0);
			self->Retime();
			}
		if (self->iAlarm)
			++self->iFlash;
		self->DrawDeferred();
		return 1;
		}

	// mm:ss large, and the tenths small after them, from aY
	void DrawDuration(CWindowGc& aGc, const TRect& aBody, TInt aY, TInt64 aUs, TBool aTenths, TRgb aColour) const
		{
		const TInt64 tenths = aUs / 100000;
		TInt sec = TInt((tenths / 10) % 3600);
		const TInt m = Min(TInt(tenths / 600), 99);
		sec %= 60;
		const TInt dw = 34, dh = 60, t = 6, gap = 7, colon = 12;
		const TInt tw = aTenths ? 16 + gap : 0;
		TInt x = aBody.iTl.iX + (aBody.Width() - (4 * dw + 3 * gap + colon + tw)) / 2;
		const TInt digits[4] = { m / 10, m % 10, sec / 10, sec % 10 };
		for (TInt i = 0; i < 4; ++i)
			{
			if (i == 2)
				{
				FpUi::Fill(aGc, TRect(x + 2, aY + dh / 3 - 4, x + 10, aY + dh / 3 + 4), FpUi::Accent());
				FpUi::Fill(aGc, TRect(x + 2, aY + 2 * dh / 3 - 4, x + 10, aY + 2 * dh / 3 + 4), FpUi::Accent());
				x += colon + gap;
				}
			FpUi::SegmentDigit(aGc, TRect(x, aY, x + dw, aY + dh), t, digits[i], aColour);
			x += dw + gap;
			}
		if (aTenths)
			FpUi::SegmentDigit(aGc, TRect(x, aY + dh - 28, x + 16, aY + dh), 3, TInt(tenths % 10), FpUi::Dim());
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		static const TText* const KTitles[EPageCount] =
			{ (const TText*)L"< Clock >", (const TText*)L"< Stopwatch >", (const TText*)L"< Timer >", (const TText*)L"< World >" };
		TPtrC left(KNullDesC), right(_L("Exit")), middle(KNullDesC);	// Exit, as every application's main screen (2026-12-03)
		if (iPage == EPageStopwatch)
			{
			left.Set(iSwRunning ? _L("Stop") : _L("Start"));
			if (iSwRunning)
				middle.Set(_L("Lap"));
			if (!iSwRunning && (iSwBefore > 0 || iLaps.Count()))
				right.Set(_L("Reset"));
			}
		else if (iPage == EPageTimer)
			{
			left.Set(iTmRunning ? _L("Pause") : _L("Start"));
			if (!iTmRunning && (iTmLeft || iTmDigits))
				right.Set(_L("Clear"));
			}
		const TRect body = FpUi::Frame(gc, Rect(), font, TPtrC(KTitles[iPage]), left, right, middle);
		if (iPage == EPageClock)
			DrawClock(gc, font, body, line);
		else if (iPage == EPageWorld)
			DrawWorld(gc, font, body, line);
		else if (iPage == EPageStopwatch)
			{
			DrawDuration(gc, body, body.iTl.iY + 30, Stopwatch(), ETrue, FpUi::Strong());
			for (TInt i = 0; i < iLaps.Count(); ++i)
				{
				const TInt64 lapTenths = iLaps[i] / 100000;
				TBuf<32> lap;
				lap.Format(_L("Lap %d   %02d:%02d.%d"), iLapsTotal(i), TInt(lapTenths / 600), TInt((lapTenths / 10) % 60),
					TInt(lapTenths % 10));
				FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, body.iTl.iY + 110 + i * line), TSize(body.Width(), line)),
					lap, 0, FpUi::Text());
				}
			}
		else
			{
			const TBool showDigits = !iTmRunning && !iTmLeft && !iAlarm;
			TInt64 us = showDigits ? (TInt64(iTmDigits / 100) * 60 + iTmDigits % 100) * 1000000 : TimerLeft();
			if (iTmRunning)
				us += 999999;		// counts down to 0:00 at the end, not a second before it
			const TBool flashOn = iAlarm && (iFlash & 4);
			if (flashOn)
				FpUi::Fill(gc, body, FpUi::Band());
			DrawDuration(gc, body, body.iTl.iY + 30, us, EFalse, iAlarm ? FpUi::Strong() : (showDigits ? FpUi::Accent() : FpUi::Strong()));
			const TRect info(TPoint(body.iTl.iX, body.iTl.iY + 110), TSize(body.Width(), line));
			if (iAlarm)
				FpUi::Text(gc, font, info, _L("Time's up! Press a key"), 0, FpUi::Strong());
			else if (showDigits)
				FpUi::Text(gc, font, info, _L("Digits: minutes and seconds"), 0, FpUi::Dim());
			else if (!iTmRunning)
				FpUi::Text(gc, font, info, _L("Paused"), 0, FpUi::Dim());
			}
		}

	// the lap's number, counting from the first (the list shows the last ones first)
	TInt iLapsTotal(TInt aIndex) const
		{
		return iLaps.Count() - aIndex;
		}

	void DrawClock(CWindowGc& gc, const CFont& font, const TRect& body, TInt line) const
		{
		TTime now;
		now.HomeTime();
		const TDateTime dt = now.DateTime();
		// HH:MM, large
		const TInt dw = 36, dh = 66, t = 7, gap = 8, colon = 14;
		const TInt total = 4 * dw + 2 * gap + colon + gap;
		TInt x = body.iTl.iX + (body.Width() - total) / 2;
		const TInt y = body.iTl.iY + 40;
		const TInt digits[4] = { dt.Hour() / 10, dt.Hour() % 10, dt.Minute() / 10, dt.Minute() % 10 };
		for (TInt i = 0; i < 4; ++i)
			{
			if (i == 2)
				{
				FpUi::Fill(gc, TRect(x + 3, y + dh / 3 - 4, x + 11, y + dh / 3 + 4), FpUi::Accent());
				FpUi::Fill(gc, TRect(x + 3, y + 2 * dh / 3 - 4, x + 11, y + 2 * dh / 3 + 4), FpUi::Accent());
				x += colon + gap;
				}
			FpUi::SegmentDigit(gc, TRect(x, y, x + dw, y + dh), t, digits[i], FpUi::Strong());
			x += dw + gap;
			}
		// the seconds
		const TInt sw = 12, sh = 22, st = 3;
		const TInt sx = body.iTl.iX + (body.Width() - (2 * sw + 4)) / 2;
		const TInt sy = y + dh + 16;
		FpUi::SegmentDigit(gc, TRect(sx, sy, sx + sw, sy + sh), st, dt.Second() / 10, FpUi::Dim());
		FpUi::SegmentDigit(gc, TRect(sx + sw + 4, sy, sx + 2 * sw + 4, sy + sh), st, dt.Second() % 10, FpUi::Dim());
		// the date
		static const TText* const KDays[7] =
			{ (const TText*)L"Monday", (const TText*)L"Tuesday", (const TText*)L"Wednesday", (const TText*)L"Thursday",
			  (const TText*)L"Friday", (const TText*)L"Saturday", (const TText*)L"Sunday" };
		static const TText* const KMonths[12] =
			{ (const TText*)L"January", (const TText*)L"February", (const TText*)L"March", (const TText*)L"April",
			  (const TText*)L"May", (const TText*)L"June", (const TText*)L"July", (const TText*)L"August",
			  (const TText*)L"September", (const TText*)L"October", (const TText*)L"November",
			  (const TText*)L"December" };
		TBuf<48> date;
		const TPtrC day(KDays[now.DayNoInWeek()]);
		const TPtrC month(KMonths[dt.Month()]);
		date.Format(_L("%S %d %S %d"), &day, dt.Day() + 1, &month, dt.Year());
		const TInt dy = sy + sh + 20;
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, dy), TSize(body.Width(), line)), date, 0, FpUi::Text());
		if (dt.Year() < 2020)
			FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, dy + line + 6), TSize(body.Width(), line)),
					_L("Time not set: load from the computer"), 0, FpUi::Dim());
		}

	// the cities, a line each, the selection kept in view
	void DrawWorld(CWindowGc& aGc, const CFont& aFont, const TRect& aBody, TInt aLine) const
		{
		TTime utc;
		utc.UniversalTime();
		TTime home;
		home.HomeTime();
		const TDateTime h = home.DateTime();
		const TTime homeDate(TDateTime(h.Year(), h.Month(), h.Day(), 0, 0, 0, 0));
		const TInt rows = Max(1, aBody.Height() / aLine);
		CClockView* self = const_cast<CClockView*>(this);
		if (iCity < iCityTop)
			self->iCityTop = iCity;
		else if (iCity >= iCityTop + rows)
			self->iCityTop = iCity - rows + 1;
		for (TInt i = iCityTop; i < KCityCount && i < iCityTop + rows; ++i)
			{
			const TRect row(TPoint(aBody.iTl.iX, aBody.iTl.iY + (i - iCityTop) * aLine), TSize(aBody.Width(), aLine));
			if (i == iCity)
				FpUi::Highlight(aGc, row);
			const TTime there = utc + TTimeIntervalMinutes(KCities[i].iOffsetMin);
			const TDateTime dt = there.DateTime();
			const TInt days = TTime(TDateTime(dt.Year(), dt.Month(), dt.Day(), 0, 0, 0, 0)).DaysFrom(homeDate).Int();
			TBuf<24> time;
			time.Format(_L("%02d:%02d"), dt.Hour(), dt.Minute());
			if (days)
				{
				time.Append(days > 0 ? _L(" +") : _L(" "));
				time.AppendNum(days);
				}
			const TRgb colour = i == iCity ? FpUi::SelectedText() : FpUi::Text();
			FpUi::Text(aGc, aFont, row, TPtrC(KCities[i].iName), -1, colour);
			FpUi::Text(aGc, aFont, row, time, 1, colour);
			}
		}

	CPeriodic* iTick;
	TInt iPage;
	TInt iCity;
	TInt iCityTop;
	// the stopwatch: the time before its last start, and that start
	TBool iSwRunning;
	TInt64 iSwBefore;
	TTime iSwStart;
	RArray<TInt64> iLaps;
	// the timer: the digits typed (MMSS), the time left when it last started, and that start
	TInt iTmDigits;
	TBool iTmRunning;
	TInt64 iTmLeft;
	TTime iTmStart;
	TBool iAlarm;
	TInt iFlash;
	};

class CClockAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CClockView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CClockAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
private:
	CClockView* iView;
	};

class CClockDocument : public CAknDocument
	{
public:
	CClockDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CClockAppUi; }
	};

class CClockApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpClock; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CClockDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CClockApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
