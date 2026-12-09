// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpclock.cpp -- FP_Symbian's clock: the time in large digits, the seconds and the date; a stopwatch, a timer and
// a world clock.
//
// Where the time comes from (2026-11-30): the phone has no network time and keeps nothing between runs, so the
// computer that loads Symbian gives it: mac/run_symboot.sh (and build/run.sh on the emulator) write the computer's
// time into the ROM image before it is sent (build/tools/settime.py), and fptime sets it at start (bootui.txt).
// When no time was given the clock says so.
//
// An S60 application since 2026-12-09 (the user: our applications should look like S60's, not like Android): the
// title "Clock" in the status pane, the four pages as tabs in the navigation pane (left and right go from one to the
// next, as in S60's Clock), Options/Exit on the soft keys, and one Options menu for what the current tab can do. The
// texts are in fpclock.rss (the Hebrew from i18n/hebrew.xlsx, fpclock.r57). The digits stay drawn here, on the
// skin's background.
//   Clock       the time and the date
//   Stopwatch   select: start / stop; Options: Start, Stop, Lap (while it runs; the last laps are shown), Reset
//   Timer       Options: Set timer (a duration query), Start, Pause, Reset; select: start / pause, or Set timer when
//               there is none. At zero the screen flashes "Time's up" and the clock comes to the front, until a key
//               is pressed (no sound: no driver yet)
//   World       an S60 list of the chosen cities with their time: universal time plus each one's standard offset (no
//               summer time); +1 / -1 when the city's date is not the phone's. Options: Add city (a list query of
//               the 20 cities), Remove city. The choice is kept in <drive>:\private\E0FB0032\cities.txt, on the
//               memory card when there is one
// The stopwatch and the timer go on while another application is in front.
#include <e32base.h>
#include <e32keys.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <w32std.h>
#include <f32file.h>
#include <aknlists.h>
#include <akntitle.h>
#include <aknnavi.h>
#include <aknnavide.h>
#include <akntabgrp.h>
#include <aknquerydialog.h>
#include <aknlistquerydialog.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <badesca.h>
#include <avkon.hrh>
#include <eikon.hrh>
#include <AknsDrawUtils.h>
#include <AknsBasicBackgroundControlContext.h>
#include <AknsUtils.h>
#include <AknUtils.h>
#include <fpclock.rsg>
#include "fpclock.hrh"
#include "fpui.h"

const TUid KUidFpClock = { 0xE0FB0032 };

enum TPage { EPageClock, EPageStopwatch, EPageTimer, EPageWorld, EPageCount };

// from universal time, standard time; the names are r_fpclock_cities, in this order
const TInt KCityOffsets[] =
	{
	0, 60, 120, 120, 180, 180, 240, 330, 420, 480, 480, 540, 600, 720, -600, -480, -420, -360, -300, -180
	};
const TInt KCityCount = sizeof(KCityOffsets) / sizeof(KCityOffsets[0]);
// the world clock's first list: Jerusalem, London, New York, Tokyo
const TInt KDefaultCities[] = { 2, 0, 18, 11 };
const TInt KMaxLaps = 5;
_LIT(KCitiesFile, "?:\\private\\E0FB0032\\cities.txt");

class CClockView : public CCoeControl
	{
public:
	~CClockView()
		{
		delete iTick;
		delete iList;
		delete iTabsDecorator;
		delete iBg;
		delete iStrings;
		delete iDays;
		delete iMonths;
		delete iCityNames;
		iLaps.Close();
		iCities.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPCLOCK_STRINGS);
		iDays = iCoeEnv->ReadDesCArrayResourceL(R_FPCLOCK_DAYS);
		iMonths = iCoeEnv->ReadDesCArrayResourceL(R_FPCLOCK_MONTHS);
		iCityNames = iCoeEnv->ReadDesCArrayResourceL(R_FPCLOCK_CITIES);
		iBg = CAknsBasicBackgroundControlContext::NewL(KAknsIIDQsnBgAreaMain, aRect, EFalse);
		iTmDuration = 5 * 60;

		iList = new (ELeave) CAknDoubleStyleListBox;
		iList->SetContainerWindowL(*this);
		iList->ConstructL(this, EAknListBoxSelectionList);
		iList->CreateScrollBarFrameL(ETrue);
		iList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		iList->View()->SetListEmptyTextL(Str(EFpClockStrNoCities));
		LoadCities();
		FillWorldL();

		SetRect(aRect);
		ActivateL();
		SetTitleAndTabsL();
		ShowPage();
		iTick = CPeriodic::NewL(CActive::EPriorityStandard);
		Retime();
		}

	// the timer flashing: any key (the soft keys come by CClockAppUi::ProcessCommandL) only stops it
	TBool DismissAlarm()
		{
		if (!iAlarm)
			return EFalse;
		iAlarm = EFalse;
		Retime();
		DrawDeferred();
		return ETrue;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return iPage == EPageWorld ? iList->OfferKeyEventL(aKey, aType) : EKeyWasNotConsumed;
		const TUint code = aKey.iCode;
		if (DismissAlarm())
			return EKeyWasConsumed;
		if (code == EKeyLeftArrow || code == EKeyRightArrow)
			{
			// the next tab is the one the arrow points to: to the left of this one when the layout is right to left
			// (the tab group's own key handling went nowhere with the Hebrew layout, 2026-12-09); round from the last
			// to the first, as the clock did before
			const TBool forward = (code == EKeyRightArrow) != AknLayoutUtils::LayoutMirrored();
			iPage = (iPage + (forward ? 1 : EPageCount - 1)) % EPageCount;
			ShowPage();
			return EKeyWasConsumed;
			}
		if (FpUi::IsSelect(code))
			{
			switch (iPage)
				{
			case EPageStopwatch:
				CommandL(iSwRunning ? EFpClockCmdSwStop : EFpClockCmdSwStart);
				break;
			case EPageTimer:
				CommandL(iTmRunning ? EFpClockCmdTmPause : EFpClockCmdTmStart);
				break;
			default:
				// the selection key opens Options, as in S60's Clock
				iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
				break;
				}
			return EKeyWasConsumed;
			}
		if (iPage == EPageWorld)
			return iList->OfferKeyEventL(aKey, aType);
		return EKeyWasNotConsumed;
		}

	// the Options menu and the selection key (CClockAppUi::HandleCommandL)
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EFpClockCmdSwStart:
			iSwStart.UniversalTime();
			iSwRunning = ETrue;
			break;
		case EFpClockCmdSwStop:
			iSwBefore += Since(iSwStart);
			iSwRunning = EFalse;
			break;
		case EFpClockCmdSwLap:
			if (iSwRunning)
				{
				iLaps.Insert(Stopwatch(), 0);
				++iLapCount;
				if (iLaps.Count() > KMaxLaps)
					iLaps.Remove(KMaxLaps);
				}
			break;
		case EFpClockCmdSwReset:
			iSwBefore = 0;
			iLapCount = 0;
			iLaps.Reset();
			break;
		case EFpClockCmdTmSet:
			{
			TTimeIntervalSeconds secs(iTmDuration);
			CAknDurationQueryDialog* dlg = CAknDurationQueryDialog::NewL(secs);
			if (dlg->ExecuteLD(R_FPCLOCK_TIMER_QUERY) && secs.Int() > 0)
				{
				iTmDuration = secs.Int();
				iTmLeft = 0;
				iTmRunning = EFalse;
				iTmSet = ETrue;
				}
			}
			break;
		case EFpClockCmdTmStart:
			if (!iTmSet)
				{
				CommandL(EFpClockCmdTmSet);
				if (!iTmSet)
					break;
				}
			if (!iTmLeft)
				iTmLeft = TInt64(iTmDuration) * 1000000;
			iTmStart.UniversalTime();
			iTmRunning = ETrue;
			break;
		case EFpClockCmdTmPause:
			iTmLeft = TimerLeft();
			if (!iTmLeft)
				iTmLeft = 1;
			iTmRunning = EFalse;
			break;
		case EFpClockCmdTmReset:
			iTmLeft = 0;
			iTmRunning = EFalse;
			break;
		case EFpClockCmdAddCity:
			AddCityL();
			break;
		case EFpClockCmdRemoveCity:
			{
			const TInt i = iList->CurrentItemIndex();
			if (i >= 0 && i < iCities.Count())
				{
				iCities.Remove(i);
				SaveCities();
				FillWorldL();
				}
			}
			break;
		default:
			return;
			}
		Retime();
		DrawDeferred();
		}

	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId != R_FPCLOCK_MENU)
			return;
		const TBool sw = iPage == EPageStopwatch, tm = iPage == EPageTimer, world = iPage == EPageWorld;
		aPane->SetItemDimmed(EFpClockCmdSwStart, !sw || iSwRunning);
		aPane->SetItemDimmed(EFpClockCmdSwStop, !sw || !iSwRunning);
		aPane->SetItemDimmed(EFpClockCmdSwLap, !sw || !iSwRunning);
		aPane->SetItemDimmed(EFpClockCmdSwReset, !sw || iSwRunning || (!iSwBefore && !iLaps.Count()));
		aPane->SetItemDimmed(EFpClockCmdTmStart, !tm || iTmRunning || !iTmSet);
		aPane->SetItemDimmed(EFpClockCmdTmPause, !tm || !iTmRunning);
		aPane->SetItemDimmed(EFpClockCmdTmSet, !tm || iTmRunning);
		aPane->SetItemDimmed(EFpClockCmdTmReset, !tm || iTmRunning || !iTmLeft);
		aPane->SetItemDimmed(EFpClockCmdAddCity, !world || iCities.Count() >= KCityCount);
		aPane->SetItemDimmed(EFpClockCmdRemoveCity, !world || !iCities.Count());
		}

	TTypeUid::Ptr MopSupplyObject(TTypeUid aId)
		{
		if (aId.iUid == MAknsControlContext::ETypeId && iBg)
			return MAknsControlContext::SupplyMopObject(aId, iBg);
		return CCoeControl::MopSupplyObject(aId);
		}

private:
	TInt CountComponentControls() const { return iList ? 1 : 0; }
	CCoeControl* ComponentControl(TInt) const { return iList; }

	void SizeChanged()
		{
		if (iBg) iBg->SetRect(Rect());
		if (iList) iList->SetRect(Rect());
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// the title, and the tabs in the navigation pane (as S60's Clock)
	void SetTitleAndTabsL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		title->SetTextL(Str(EFpClockStrTitle));
		CAknNavigationControlContainer* navi =
			static_cast<CAknNavigationControlContainer*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidNavi)));
		iTabsDecorator = navi->CreateTabGroupL();
		iTabs = static_cast<CAknTabGroup*>(iTabsDecorator->DecoratedControl());
		iTabs->SetTabFixedWidthL(KTabWidthWithTwoLongTabs);
		for (TInt i = 0; i < EPageCount; ++i)
			iTabs->AddTabL(i, Str(EFpClockStrTabClock + i));
		iTabs->SetActiveTabByIndex(iPage);
		navi->PushL(*iTabsDecorator);
		}

	void ShowPage()
		{
		if (iTabs && iTabs->ActiveTabIndex() != iPage)
			iTabs->SetActiveTabByIndex(iPage);
		iList->MakeVisible(iPage == EPageWorld);
		if (iPage == EPageWorld)
			TRAP_IGNORE(FillWorldL());
		Retime();
		DrawDeferred();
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
		if (!iTick)
			return;
		iTick->Cancel();
		const TInt us = (iSwRunning || iTmRunning || iAlarm) ? 100000 : 1000000;
		iTick->Start(us, us, TCallBack(Tick, this));
		}

	static TInt Tick(TAny* aSelf)
		{
		CClockView* self = static_cast<CClockView*>(aSelf);
		if (self->iTmRunning && self->TimerLeft() == 0)
			{
			// time's up: the clock to the front, on the timer's tab, flashing until a key
			self->iTmRunning = EFalse;
			self->iTmLeft = 0;
			self->iAlarm = ETrue;
			self->iPage = EPageTimer;
			self->ShowPage();
			self->iCoeEnv->RootWin().SetOrdinalPosition(0);
			self->Retime();
			}
		if (self->iAlarm)
			++self->iFlash;
		if (self->iPage == EPageWorld)
			{
			// the list's times, when the minute changes
			TTime now;
			now.UniversalTime();
			const TInt minute = now.DateTime().Minute();
			if (minute != self->iWorldMinute)
				TRAP_IGNORE(self->FillWorldL());
			return 1;
			}
		self->DrawDeferred();
		return 1;
		}

	// ---- the world clock ----
	TFileName CitiesFile() const
		{
		TFileName name(KCitiesFile);
		TVolumeInfo v;
		name[0] = TText(iCoeEnv->FsSession().Volume(v, EDriveE) == KErrNone ? 'E' : 'C');
		return name;
		}

	void LoadCities()
		{
		iCities.Reset();
		RFile f;
		if (f.Open(iCoeEnv->FsSession(), CitiesFile(), EFileRead) == KErrNone)
			{
			TBuf8<128> b;
			f.Read(b);
			f.Close();
			TLex8 lex(b);
			while (!lex.Eos())
				{
				TInt i = 0;
				if (lex.Val(i) == KErrNone && i >= 0 && i < KCityCount && iCities.Find(i) == KErrNotFound)
					iCities.Append(i);
				else
					lex.Inc();
				lex.SkipSpace();
				if (!lex.Eos() && lex.Peek() == ',')
					lex.Inc();
				}
			return;
			}
		for (TUint i = 0; i < sizeof(KDefaultCities) / sizeof(KDefaultCities[0]); ++i)
			iCities.Append(KDefaultCities[i]);
		}

	void SaveCities()
		{
		RFs& fs = iCoeEnv->FsSession();
		const TFileName name = CitiesFile();
		fs.MkDirAll(name);
		RFile f;
		if (f.Replace(fs, name, EFileWrite) == KErrNone)
			{
			TBuf8<128> b;
			for (TInt i = 0; i < iCities.Count(); ++i)
				{
				if (i)
					b.Append(',');
				b.AppendNum(iCities[i]);
				}
			f.Write(b);
			f.Close();
			}
		}

	TPtrC CityName(TInt aCity) const
		{
		return iCityNames && aCity < iCityNames->Count() ? TPtrC((*iCityNames)[aCity]) : TPtrC(KNullDesC);
		}

	// a row: "\tcity\ttime [+1]\t" (CAknDoubleStyleListBox)
	void FillWorldL()
		{
		TTime utc;
		utc.UniversalTime();
		iWorldMinute = utc.DateTime().Minute();
		TTime home;
		home.HomeTime();
		const TDateTime h = home.DateTime();
		const TTime homeDate(TDateTime(h.Year(), h.Month(), h.Day(), 0, 0, 0, 0));
		CDesCArray* items = static_cast<CDesCArray*>(iList->Model()->ItemTextArray());
		const TInt current = iList->CurrentItemIndex();
		items->Reset();
		for (TInt i = 0; i < iCities.Count(); ++i)
			{
			const TTime there = utc + TTimeIntervalMinutes(KCityOffsets[iCities[i]]);
			const TDateTime dt = there.DateTime();
			const TInt days = TTime(TDateTime(dt.Year(), dt.Month(), dt.Day(), 0, 0, 0, 0)).DaysFrom(homeDate).Int();
			TBuf<96> row;
			row.Append('\t');
			row.Append(CityName(iCities[i]).Left(60));
			row.Append('\t');
			row.AppendFormat(_L("%02d:%02d"), dt.Hour(), dt.Minute());
			if (days)
				{
				row.Append(days > 0 ? _L("  +") : _L("  "));
				row.AppendNum(days);
				}
			row.Append('\t');
			items->AppendL(row);
			}
		iList->HandleItemAdditionL();
		if (items->Count())
			iList->SetCurrentItemIndex(Min(Max(current, 0), items->Count() - 1));
		iList->DrawDeferred();
		}

	void AddCityL()
		{
		RArray<TInt> choices;
		CleanupClosePushL(choices);
		for (TInt i = 0; i < KCityCount; ++i)
			if (iCities.Find(i) == KErrNotFound)
				choices.AppendL(i);
		if (choices.Count())
			{
			// the dialog first (PrepareLC: on the cleanup stack, RunLD takes it off), then its list, which it owns
			TInt index = 0;
			CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&index);
			dlg->PrepareLC(R_FPCLOCK_CITY_QUERY);
			CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(KCityCount);
			dlg->SetItemTextArray(items);
			dlg->SetOwnershipType(ELbmOwnsItemArray);
			for (TInt i = 0; i < choices.Count(); ++i)
				items->AppendL(CityName(choices[i]));
			if (dlg->RunLD() && index >= 0 && index < choices.Count())
				{
				iCities.AppendL(choices[index]);
				SaveCities();
				FillWorldL();
				iList->SetCurrentItemIndex(iCities.Count() - 1);
				iList->DrawDeferred();
				}
			}
		CleanupStack::PopAndDestroy(&choices);
		}

	// ---- drawing: the skin's background, the digits in its text colour ----
	TRgb Ink() const
		{
		TRgb ink = FpUi::Strong();
		AknsUtils::GetCachedColor(AknsUtils::SkinInstance(), ink, KAknsIIDQsnTextColors, EAknsCIQsnTextColorsCG6);
		return ink;
		}

	// mm:ss large, and the tenths small after them, from aY
	void DrawDuration(CWindowGc& aGc, const TRect& aBody, TInt aY, TInt64 aUs, TBool aTenths, TRgb aColour,
			TRgb aDim) const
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
			FpUi::SegmentDigit(aGc, TRect(x, aY + dh - 28, x + 16, aY + dh), 3, TInt(tenths % 10), aDim);
		}

	void Draw(const TRect& aRect) const
		{
		CWindowGc& gc = SystemGc();
		if (!AknsDrawUtils::Background(AknsUtils::SkinInstance(), iBg, this, gc, aRect))
			FpUi::Fill(gc, aRect, FpUi::Background());
		if (iPage == EPageWorld)
			return;		// the list covers it
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		const TRgb ink = Ink();
		const TRgb dim = FpUi::Mix(ink, TRgb(0x80, 0x80, 0x80), 1, 2);
		const TRect body = Rect();
		if (iPage == EPageClock)
			DrawClock(gc, font, body, line, ink, dim);
		else if (iPage == EPageStopwatch)
			{
			DrawDuration(gc, body, body.iTl.iY + 16, Stopwatch(), ETrue, ink, dim);
			const TInt top = body.iTl.iY + 90;
			for (TInt i = 0; i < iLaps.Count() && top + (i + 1) * line <= body.iBr.iY; ++i)
				{
				const TInt64 lapTenths = iLaps[i] / 100000;
				TBuf<48> lap;
				lap.Format(Str(EFpClockStrLap), iLapCount - i, TInt(lapTenths / 600), TInt((lapTenths / 10) % 60),
					TInt(lapTenths % 10));
				FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, top + i * line), TSize(body.Width(), line)), lap, 0,
					ink);
				}
			}
		else
			{
			const TBool showSet = !iTmRunning && !iTmLeft && !iAlarm;
			TInt64 us = showSet ? TInt64(iTmDuration) * 1000000 : TimerLeft();
			if (iTmRunning)
				us += 999999;		// counts down to 0:00 at the end, not a second before it
			const TBool flashOn = iAlarm && (iFlash & 4);
			if (flashOn)
				FpUi::Fill(gc, body, FpUi::Band());
			DrawDuration(gc, body, body.iTl.iY + 30, us, EFalse,
				flashOn ? FpUi::Strong() : (showSet ? FpUi::Accent() : ink), dim);
			const TRect info(TPoint(body.iTl.iX, body.iTl.iY + 110), TSize(body.Width(), line));
			if (iAlarm)
				FpUi::Text(gc, font, info, Str(EFpClockStrTimeUp), 0, flashOn ? FpUi::Strong() : ink);
			else if (showSet && !iTmSet)
				FpUi::Text(gc, font, info, Str(EFpClockStrSetTimer), 0, dim);
			else if (!iTmRunning && iTmLeft)
				FpUi::Text(gc, font, info, Str(EFpClockStrPaused), 0, dim);
			}
		}

	void DrawClock(CWindowGc& gc, const CFont& font, const TRect& body, TInt line, TRgb aInk, TRgb aDim) const
		{
		TTime now;
		now.HomeTime();
		const TDateTime dt = now.DateTime();
		// HH:MM, large
		const TInt dw = 36, dh = 66, t = 7, gap = 8, colon = 14;
		const TInt total = 4 * dw + 2 * gap + colon + gap;
		TInt x = body.iTl.iX + (body.Width() - total) / 2;
		const TInt y = body.iTl.iY + 24;
		const TInt digits[4] = { dt.Hour() / 10, dt.Hour() % 10, dt.Minute() / 10, dt.Minute() % 10 };
		for (TInt i = 0; i < 4; ++i)
			{
			if (i == 2)
				{
				FpUi::Fill(gc, TRect(x + 3, y + dh / 3 - 4, x + 11, y + dh / 3 + 4), FpUi::Accent());
				FpUi::Fill(gc, TRect(x + 3, y + 2 * dh / 3 - 4, x + 11, y + 2 * dh / 3 + 4), FpUi::Accent());
				x += colon + gap;
				}
			FpUi::SegmentDigit(gc, TRect(x, y, x + dw, y + dh), t, digits[i], aInk);
			x += dw + gap;
			}
		// the seconds
		const TInt sw = 12, sh = 22, st = 3;
		const TInt sx = body.iTl.iX + (body.Width() - (2 * sw + 4)) / 2;
		const TInt sy = y + dh + 12;
		FpUi::SegmentDigit(gc, TRect(sx, sy, sx + sw, sy + sh), st, dt.Second() / 10, aDim);
		FpUi::SegmentDigit(gc, TRect(sx + sw + 4, sy, sx + 2 * sw + 4, sy + sh), st, dt.Second() % 10, aDim);
		// the date: the day's and the month's names from the resource (r_fpclock_days, r_fpclock_months)
		TBuf<64> date;
		const TPtrC day(iDays && iDays->Count() == 7 ? TPtrC((*iDays)[now.DayNoInWeek()]) : TPtrC(KNullDesC));
		const TPtrC month(iMonths && iMonths->Count() == 12 ? TPtrC((*iMonths)[dt.Month()]) : TPtrC(KNullDesC));
		date.Format(_L("%S %d %S %d"), &day, dt.Day() + 1, &month, dt.Year());
		const TInt dy = sy + sh + 12;
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, dy), TSize(body.Width(), line)), date, 0, aInk);
		if (dt.Year() < 2020)
			FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, dy + line + 4), TSize(body.Width(), line)),
					Str(EFpClockStrTimeNotSet), 0, aDim);
		}

	CPeriodic* iTick;
	CAknDoubleStyleListBox* iList;			// the world clock's cities
	CAknNavigationDecorator* iTabsDecorator;
	CAknTabGroup* iTabs;
	CAknsBasicBackgroundControlContext* iBg;
	CDesCArray* iStrings;		// r_fpclock_strings (TFpClockString)
	CDesCArray* iDays;
	CDesCArray* iMonths;
	CDesCArray* iCityNames;
	TInt iPage;
	RArray<TInt> iCities;		// the world clock's, indexes in KCityOffsets
	TInt iWorldMinute;
	// the stopwatch: the time before its last start, and that start
	TBool iSwRunning;
	TInt64 iSwBefore;
	TTime iSwStart;
	RArray<TInt64> iLaps;		// the last ones first
	TInt iLapCount;
	// the timer: its length in seconds, the time left when it last started (0: not started), and that start
	TInt iTmDuration;
	TBool iTmSet;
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
		BaseConstructL(EAknEnableSkin);
		iView = new (ELeave) CClockView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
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
	// a soft key while the timer flashes only stops it (Options would open the menu before HandleCommandL)
	void ProcessCommandL(TInt aCommand)
		{
		if (iView && aCommand != EEikCmdExit && iView->DismissAlarm())
			return;
		CAknAppUi::ProcessCommandL(aCommand);
		}
	void HandleCommandL(TInt aCommand)
		{
		if (aCommand == EEikCmdExit || aCommand == EAknCmdExit || aCommand == EAknSoftkeyExit
				|| aCommand == EAknSoftkeyBack)
			Exit();
		else if (iView)
			iView->CommandL(aCommand);
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView) iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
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
