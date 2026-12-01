// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fphabit.cpp -- Daily habit tracker with 7-day streak dots.
//
// Keys:
//   up / down       navigate habits
//   select          toggle today's check
//   left soft       add new habit (text input)
//   right soft      exit
//   #               delete selected habit (with confirmation)
#include <e32base.h>
#include <e32std.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidHabit = { 0xE0FB0076 };
const TInt KMaxHabits = 20;
const TInt KMaxNameLen = 30;
_LIT(KDataDir, "?:\\private\\E0FB0076\\");

struct THabit
	{
	TBuf<KMaxNameLen> iName;
	TBuf<80> iDates; // comma-separated YYYYMMDD
	};

TBuf<9> TodayStr()
	{
	TTime now; now.HomeTime();
	TDateTime dt = now.DateTime();
	TBuf<9> s;
	s.Format(_L("%04d%02d%02d"), dt.Year(), dt.Month()+1, dt.Day()+1);
	return s;
	}

TBuf<9> DayOffset(TInt days)
	{
	TTime now; now.HomeTime();
	now -= TTimeIntervalDays(days);
	TDateTime dt = now.DateTime();
	TBuf<9> s;
	s.Format(_L("%04d%02d%02d"), dt.Year(), dt.Month()+1, dt.Day()+1);
	return s;
	}
}

class CHabitView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		ChooseDir();
		LoadAll();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iEditing)
			return HandleEditKey(aKey);
		if (iConfirmDelete)
			{
			if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
				{ DeleteCurrent(); iConfirmDelete = EFalse; }
			else
				iConfirmDelete = EFalse;
			DrawDeferred(); return EKeyWasConsumed;
			}

		if (aKey.iCode == EKeyDevice0)
			{ iEditing = ETrue; iEditBuf.Zero(); DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyUpArrow)
			{ if (iCount && iSel > 0) iSel--; }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iSel < iCount - 1) iSel++; }
		else if (FpUi::IsSelect(aKey.iCode) && iCount)
			ToggleToday();
		else if (aKey.iCode == '#' && iCount)
			iConfirmDelete = ETrue;
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TKeyResponse HandleEditKey(const TKeyEvent& aKey)
		{
		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iEditing = EFalse;
			if (iEditBuf.Length() && iCount < KMaxHabits)
				{
				iHabits[iCount].iName = iEditBuf;
				iHabits[iCount].iDates.Zero();
				iCount++;
				SaveAll();
				}
			}
		else if (aKey.iCode == EKeyDevice1)
			iEditing = EFalse;
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{ if (iEditBuf.Length()) iEditBuf.SetLength(iEditBuf.Length()-1); }
		else if (aKey.iCode >= 0x20 && aKey.iCode < 0x7F && iEditBuf.Length() < KMaxNameLen)
			iEditBuf.Append((TChar)aKey.iCode);
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void ToggleToday()
		{
		TBuf<9> today = TodayStr();
		THabit& h = iHabits[iSel];
		TInt pos = h.iDates.Find(today);
		if (pos >= 0)
			{
			// remove it
			TInt end = pos + today.Length();
			if (end < h.iDates.Length() && h.iDates[end] == ',') end++;
			else if (pos > 0 && h.iDates[pos-1] == ',') pos--;
			h.iDates.Delete(pos, end - pos);
			}
		else
			{
			if (h.iDates.Length() && h.iDates.Length() + 1 + today.Length() <= h.iDates.MaxLength())
				{ h.iDates.Append(','); h.iDates.Append(today); }
			else if (h.iDates.Length() + today.Length() <= h.iDates.MaxLength())
				h.iDates.Append(today);
			}
		SaveAll();
		}

	void DeleteCurrent()
		{
		if (iSel >= iCount) return;
		for (TInt i = iSel; i < iCount - 1; i++)
			iHabits[i] = iHabits[i+1];
		iCount--;
		if (iSel >= iCount && iSel > 0) iSel--;
		SaveAll();
		}

	TBool HasDate(const THabit& h, const TDesC& d) const
		{ return h.iDates.Find(d) >= 0; }

	void ChooseDir()
		{
		RFs& fs = iCoeEnv->FsSession();
		iDir = KDataDir;
		TDriveInfo info;
		if (fs.Drive(info, EDriveE) == KErrNone && info.iType != EMediaNotPresent)
			iDir[0] = 'E';
		else
			iDir[0] = 'C';
		fs.MkDirAll(iDir);
		}

	void LoadAll()
		{
		iCount = 0;
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(iDir);
		path.Append(_L("habits.dat"));
		RFile f;
		if (f.Open(fs, path, EFileRead) != KErrNone) return;
		TBuf8<2048> raw;
		f.Read(raw);
		f.Close();
		// format: name\tDATES\n per habit
		TInt pos = 0;
		while (pos < raw.Length() && iCount < KMaxHabits)
			{
			TInt nl = -1;
			for (TInt i = pos; i < raw.Length(); i++)
				if (raw[i] == '\n') { nl = i; break; }
			if (nl < 0) nl = raw.Length();
			TInt tab = -1;
			for (TInt i = pos; i < nl; i++)
				if (raw[i] == '\t') { tab = i; break; }
			if (tab > pos)
				{
				THabit& h = iHabits[iCount];
				h.iName.Zero(); h.iDates.Zero();
				for (TInt i = pos; i < tab && h.iName.Length() < KMaxNameLen; i++)
					h.iName.Append((TChar)raw[i]);
				for (TInt i = tab+1; i < nl && h.iDates.Length() < h.iDates.MaxLength(); i++)
					h.iDates.Append((TChar)raw[i]);
				iCount++;
				}
			pos = nl + 1;
			}
		}

	void SaveAll()
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(iDir);
		path.Append(_L("habits.dat"));
		RFile f;
		if (f.Replace(fs, path, EFileWrite) != KErrNone) return;
		for (TInt i = 0; i < iCount; i++)
			{
			TBuf8<200> line;
			for (TInt j = 0; j < iHabits[i].iName.Length(); j++)
				line.Append((TUint8)iHabits[i].iName[j]);
			line.Append('\t');
			for (TInt j = 0; j < iHabits[i].iDates.Length(); j++)
				line.Append((TUint8)iHabits[i].iDates[j]);
			line.Append('\n');
			f.Write(line);
			}
		f.Close();
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Habits"),
				iEditing ? _L("OK") : _L("Add"), _L("Exit"));

		if (iEditing)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("New habit:"), -1, FpUi::Dim());
			body.iTl.iY += lh;
			TRect field(body.iTl.iX+4, body.iTl.iY, body.iBr.iX-4, body.iTl.iY+lh);
			FpUi::Fill(gc, field, FpUi::Background());
			FpUi::Text(gc, *font, field, iEditBuf, -1, FpUi::Text());
			return;
			}

		if (iConfirmDelete && iSel < iCount)
			{
			TBuf<60> msg;
			msg.Format(_L("Delete '%S'?  OK=Yes"), &iHabits[iSel].iName);
			FpUi::Text(gc, *font, body, msg, 0, TRgb(0xE0,0x40,0x40));
			return;
			}

		if (iCount == 0)
			{
			FpUi::Text(gc, *font, body, _L("No habits. Press Add."), 0, FpUi::Dim());
			return;
			}

		TBuf<9> today = TodayStr();
		const TInt dotW = 6;
		const TInt streakW = 7 * (dotW + 2) + 4;

		for (TInt i = 0; i < iCount && body.iTl.iY + lh <= body.iBr.iY; i++)
			{
			TRect row(body.iTl.iX, body.iTl.iY, body.iBr.iX, body.iTl.iY + lh);
			if (i == iSel) FpUi::Fill(gc, row, FpUi::Selection());

			// checkbox
			TBool done = HasDate(iHabits[i], today);
			TBuf<4> chk;
			chk = done ? _L("[X]") : _L("[ ]");
			FpUi::Text(gc, *font, TRect(row.iTl, TSize(30, lh)), chk, -1,
					done ? FpUi::Accent() : FpUi::Dim());

			// name
			FpUi::Text(gc, *font, TRect(TPoint(row.iTl.iX+32, row.iTl.iY), TSize(row.Width()-32-streakW, lh)),
					iHabits[i].iName, -1, i==iSel ? KRgbWhite : FpUi::Text());

			// 7-day streak dots
			TInt dx = row.iBr.iX - streakW;
			TInt dy = row.iTl.iY + lh/2 - dotW/2;
			for (TInt d = 6; d >= 0; d--)
				{
				TBuf<9> day = DayOffset(d);
				TBool filled = HasDate(iHabits[i], day);
				TRect dot(dx, dy, dx+dotW, dy+dotW);
				FpUi::Fill(gc, dot, filled ? FpUi::Accent() : TRgb(0x30,0x38,0x48));
				dx += dotW + 2;
				}

			body.iTl.iY += lh;
			}
		}

	THabit iHabits[KMaxHabits];
	TInt iCount;
	TInt iSel;
	TFileName iDir;
	TBool iEditing;
	TBuf<KMaxNameLen> iEditBuf;
	TBool iConfirmDelete;
	};

class CHabitAppUi : public CAknAppUi
	{
	void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CHabitView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	~CHabitAppUi(){if(iView){RemoveFromStack(iView);delete iView;}}
	CHabitView* iView;
	};
class CHabitDoc : public CAknDocument{public:CHabitDoc(CAknApplication& a):CAknDocument(a){}CEikAppUi* CreateAppUiL(){return new(ELeave)CHabitAppUi;}};
class CHabitApp : public CAknApplication{TUid AppDllUid()const{return KUidHabit;}CApaDocument* CreateDocumentL(){return new(ELeave)CHabitDoc(*this);}};
EXPORT_C CApaApplication* NewApplication(){return new CHabitApp;}
GLDEF_C TInt E32Main(){return EikStart::RunApplication(NewApplication);}
