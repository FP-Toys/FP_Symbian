// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fptodo.cpp -- Simple task / to-do list with persistence.
//
// Keys:
//   up / down       navigate tasks
//   select          toggle done
//   #               delete task (with confirm)
//   left soft       add new task
//   right soft      exit
//   *               edit selected task
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <s32file.h>
#include "fpui.h"

namespace
{
const TUid KUidTodo = { 0xE0FB0068 };
const TInt KMaxTasks = 50;
const TInt KMaxText = 60;
_LIT(KDataFile, "?:\\private\\E0FB0068\\tasks.dat");

struct TTask
	{
	TBuf<KMaxText> iText;
	TBool iDone;
	};
}

class CTodoView : public CCoeControl
	{
public:
	~CTodoView() { Save(); }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iCount = 0;
		iSel = 0;
		iTop = 0;
		iEditing = EFalse;
		iConfirmDel = EFalse;
		Load();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iConfirmDel)
			{
			if (aKey.iCode == EKeyDevice0 || FpUi::IsSelect(aKey.iCode))
				{
				// delete confirmed
				for (TInt i = iSel; i < iCount - 1; i++)
					iTasks[i] = iTasks[i + 1];
				iCount--;
				if (iSel >= iCount && iSel > 0) iSel--;
				Save();
				}
			iConfirmDel = EFalse;
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (iEditing)
			return HandleEditKey(aKey);

		if (aKey.iCode == EKeyDevice1)
			{
			Save();
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyUpArrow)
			{ if (iCount) iSel = (iSel + iCount - 1) % iCount; }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iCount) iSel = (iSel + 1) % iCount; }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			if (iCount)
				{
				iTasks[iSel].iDone = !iTasks[iSel].iDone;
				Save();
				}
			}
		else if (aKey.iCode == '#')
			{
			if (iCount) iConfirmDel = ETrue;
			}
		else if (aKey.iCode == '*')
			{
			if (iCount)
				{
				iEditing = ETrue;
				iEditBuf = iTasks[iSel].iText;
				iEditIsNew = EFalse;
				}
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			if (iCount < KMaxTasks)
				{
				iEditing = ETrue;
				iEditBuf.Zero();
				iEditIsNew = ETrue;
				}
			}
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TKeyResponse HandleEditKey(const TKeyEvent& aKey)
		{
		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			if (iEditBuf.Length())
				{
				if (iEditIsNew)
					{
					iTasks[iCount].iText = iEditBuf;
					iTasks[iCount].iDone = EFalse;
					iSel = iCount;
					iCount++;
					}
				else
					iTasks[iSel].iText = iEditBuf;
				Save();
				}
			iEditing = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iEditing = EFalse;
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{ if (iEditBuf.Length()) iEditBuf.SetLength(iEditBuf.Length() - 1); }
		else if (aKey.iCode >= 0x20 && aKey.iCode < 0x7F && iEditBuf.Length() < KMaxText)
			iEditBuf.Append((TChar)aKey.iCode);
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void Load()
		{
		iCount = 0;
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(KDataFile);
		path[0] = 'E';
		RFile f;
		if (f.Open(fs, path, EFileRead) != KErrNone)
			{ path[0] = 'C'; if (f.Open(fs, path, EFileRead) != KErrNone) return; }
		TBuf8<256> line;
		TInt size; f.Size(size);
		HBufC8* buf = HBufC8::New(size);
		if (!buf) { f.Close(); return; }
		TPtr8 p = buf->Des();
		f.Read(p);
		f.Close();
		// parse: each line is "0 text" or "1 text" (done flag + space + text)
		TInt pos = 0;
		while (pos < buf->Length() && iCount < KMaxTasks)
			{
			TInt nl = buf->Mid(pos).Locate('\n');
			if (nl == KErrNotFound) nl = buf->Length() - pos;
			TPtrC8 ln = buf->Mid(pos, nl);
			if (ln.Length() >= 2)
				{
				iTasks[iCount].iDone = (ln[0] == '1');
				iTasks[iCount].iText.Zero();
				for (TInt i = 2; i < ln.Length() && iTasks[iCount].iText.Length() < KMaxText; i++)
					iTasks[iCount].iText.Append((TChar)ln[i]);
				iCount++;
				}
			pos += nl + 1;
			}
		delete buf;
		}

	void Save()
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(KDataFile);
		path[0] = 'E';
		TDriveInfo info;
		if (fs.Drive(info, EDriveE) != KErrNone || info.iType == EMediaNotPresent) path[0] = 'C';
		fs.MkDirAll(path.Left(path.LocateReverse('\\') + 1));
		RFile f;
		if (f.Replace(fs, path, EFileWrite) != KErrNone) return;
		for (TInt i = 0; i < iCount; i++)
			{
			TBuf8<80> line;
			line.Append(iTasks[i].iDone ? '1' : '0');
			line.Append(' ');
			for (TInt j = 0; j < iTasks[i].iText.Length(); j++)
				line.Append((TUint8)iTasks[i].iText[j]);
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

		TBuf<30> title;
		title.Format(_L("Tasks (%d)"), iCount);
		TRect body = FpUi::Frame(gc, Rect(), *font, title,
				iEditing ? _L("OK") : _L("Add"),
				iEditing ? _L("Cancel") : _L("Exit"));

		if (iEditing)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					iEditIsNew ? _L("New task:") : _L("Edit task:"), -1, FpUi::Dim());
			TRect field(TPoint(body.iTl.iX + 4, body.iTl.iY + lh + 2), TSize(body.Width() - 8, lh));
			FpUi::Fill(gc, field, TRgb(0x0C, 0x12, 0x20));
			FpUi::Text(gc, *font, field, iEditBuf, -1, FpUi::Text());
			return;
			}

		if (iConfirmDel)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh * 2)),
					_L("Delete? OK/Left=Yes"), 0, TRgb(0xE0, 0x40, 0x40));
			return;
			}

		if (iCount == 0)
			{
			FpUi::Text(gc, *font, body, _L("No tasks. Press Add."), 0, FpUi::Dim());
			return;
			}

		const TInt rows = body.Height() / lh;
		CTodoView* self = const_cast<CTodoView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iCount && i < iTop + rows; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Fill(gc, row, FpUi::Selection());

			TBuf<KMaxText + 4> display;
			display.Append(iTasks[i].iDone ? _L("[x] ") : _L("[ ] "));
			display.Append(iTasks[i].iText.Left(KMaxText - 4));

			TRgb col = i == iSel ? KRgbWhite : (iTasks[i].iDone ? FpUi::Dim() : FpUi::Text());
			FpUi::Text(gc, *font, row, display, -1, col);

			// strikethrough for done
			if (iTasks[i].iDone)
				{
				TInt textY = row.iTl.iY + (row.Height() + font->AscentInPixels() - font->DescentInPixels()) / 2;
				gc.SetPenColor(FpUi::Dim());
				gc.DrawLine(TPoint(row.iTl.iX + 6, textY - font->AscentInPixels() / 2),
							TPoint(row.iTl.iX + 6 + font->TextWidthInPixels(display), textY - font->AscentInPixels() / 2));
				}
			}
		}

	TTask iTasks[KMaxTasks];
	TInt iCount;
	TInt iSel;
	TInt iTop;
	TBool iEditing;
	TBool iEditIsNew;
	TBuf<KMaxText> iEditBuf;
	TBool iConfirmDel;
	};

class CTodoAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CTodoView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CTodoAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CTodoView* iView;
	};
class CTodoDoc : public CAknDocument { public: CTodoDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CTodoAppUi; } };
class CTodoApp : public CAknApplication { TUid AppDllUid() const { return KUidTodo; } CApaDocument* CreateDocumentL() { return new (ELeave) CTodoDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CTodoApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
