// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpebook.cpp -- plain text ebook reader with word-wrap and bookmarks.
//
// Keys:
//   up / down            scroll one line
//   * / #                page up / page down
//   select               set bookmark
//   0                    jump to bookmark
//   left soft key        open file / toggle font size
//   right soft key       exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidEbook = { 0xE0FB0072 };
const TInt KMaxFileSize = 1024 * 1024;
const TInt KMaxFiles = 50;
const TInt KMaxWrapped = 4000;
}

class CEbookView : public CCoeControl
	{
public:
	~CEbookView()
		{
		delete iText;
		iWrapped.Close();
		iFileList.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iPicking) return PickerKey(aKey);

		if (aKey.iCode == EKeyDevice1)
			{
			if (iText) { delete iText; iText = NULL; iWrapped.Reset(); }
			else static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			DrawDeferred(); return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyDevice0)
			{
			if (iText) { iFontSize = (iFontSize + 1) % 3; WrapText(); }
			else { ScanFiles(); iPicking = ETrue; iPickSel = 0; }
			DrawDeferred(); return EKeyWasConsumed;
			}

		if (!iText) return EKeyWasNotConsumed;

		TInt visRows = VisibleRows();
		if (aKey.iCode == EKeyDownArrow)
			{ if (iTopLine < iWrapped.Count() - 1) iTopLine++; }
		else if (aKey.iCode == EKeyUpArrow)
			{ if (iTopLine > 0) iTopLine--; }
		else if (aKey.iCode == '#')
			{ iTopLine += visRows; if (iTopLine >= iWrapped.Count()) iTopLine = iWrapped.Count() - 1; }
		else if (aKey.iCode == '*')
			{ iTopLine -= visRows; if (iTopLine < 0) iTopLine = 0; }
		else if (FpUi::IsSelect(aKey.iCode))
			{ SaveBookmark(); iMsg = _L("Bookmark saved"); }
		else if (aKey.iCode == '0')
			{ LoadBookmark(); }
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TInt VisibleRows() const
		{
		const CFont* font = iEikonEnv->NormalFont();
		TInt lh = FpUi::LineHeight(*font);
		TRect body = Rect();
		body.iTl.iY += lh * 2 + 4; // header area
		return body.Height() / lh;
		}

	void ScanFiles()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDir(fs, _L("E:\\"), 3);
		ScanDir(fs, _L("C:\\"), 2);
		}

	void ScanDir(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFileList.Count() >= KMaxFiles) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < KMaxFiles; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir); full.Append(e.iName);
			if (e.IsDir()) { full.Append('\\'); ScanDir(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".txt")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	TKeyResponse PickerKey(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyUpArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + iFileList.Count() - 1) % iFileList.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + 1) % iFileList.Count(); }
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iPicking = EFalse;
			if (iPickSel < iFileList.Count()) OpenFile(iFileList[iPickSel]);
			}
		else if (aKey.iCode == EKeyDevice1) iPicking = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void OpenFile(const TDesC& aPath)
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		if (f.Open(fs, aPath, EFileRead | EFileShareReadersOnly) != KErrNone) { iMsg = _L("Cannot open"); return; }
		TInt sz; f.Size(sz);
		if (sz > KMaxFileSize) sz = KMaxFileSize;
		delete iText; iText = NULL;
		iText = HBufC::New(sz + 1);
		if (!iText) { f.Close(); iMsg = _L("Out of memory"); return; }
		HBufC8* raw = HBufC8::New(sz);
		if (!raw) { delete iText; iText = NULL; f.Close(); iMsg = _L("Out of memory"); return; }
		TPtr8 rp = raw->Des();
		f.Read(rp); f.Close();
		TPtr tp = iText->Des();
		for (TInt i = 0; i < raw->Length(); i++)
			tp.Append((TChar)(*raw)[i]);
		delete raw;
		iFilePath = aPath;
		TParsePtrC p(aPath); iFileName.Copy(p.NameAndExt().Left(40));
		iTopLine = 0;
		WrapText();
		iMsg.Zero();
		}

	void WrapText()
		{
		iWrapped.Reset();
		if (!iText) return;
		const CFont* font = iEikonEnv->NormalFont();
		TInt maxW = Rect().Width() - 12;

		TInt pos = 0;
		TInt len = iText->Length();
		while (pos < len && iWrapped.Count() < KMaxWrapped)
			{
			// find end of line or wrap point
			TInt nl = iText->Des().Mid(pos).Locate('\n');
			TInt lineEnd = (nl != KErrNotFound) ? pos + nl : len;

			TPtrC seg = iText->Des().Mid(pos, lineEnd - pos);
			if (font->TextWidthInPixels(seg) <= maxW || seg.Length() <= 1)
				{
				iWrapped.Append(pos);
				pos = lineEnd + (nl != KErrNotFound ? 1 : 0);
				continue;
				}

			// word-wrap
			TInt fitLen = 0;
			TInt lastSpace = -1;
			for (TInt i = 0; i < seg.Length(); i++)
				{
				if (font->TextWidthInPixels(seg.Left(i + 1)) > maxW) break;
				fitLen = i + 1;
				if (seg[i] == ' ') lastSpace = i;
				}
			TInt breakAt = (lastSpace > 0) ? lastSpace + 1 : (fitLen > 0 ? fitLen : 1);
			iWrapped.Append(pos);
			pos += breakAt;
			}
		}

	void SaveBookmark()
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName path;
		BookmarkPath(path);
		fs.MkDirAll(path.Left(path.LocateReverse('\\') + 1));
		RFile f;
		if (f.Replace(fs, path, EFileWrite) == KErrNone)
			{ TBuf8<20> b; b.Num(iTopLine); f.Write(b); f.Close(); }
		}

	void LoadBookmark()
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName path;
		BookmarkPath(path);
		RFile f;
		if (f.Open(fs, path, EFileRead) != KErrNone) { iMsg = _L("No bookmark"); return; }
		TBuf8<20> b; f.Read(b); f.Close();
		TLex8 lex(b); TInt line = 0; lex.Val(line);
		if (line >= 0 && line < iWrapped.Count()) iTopLine = line;
		iMsg = _L("Jumped to bookmark");
		DrawDeferred();
		}

	void BookmarkPath(TFileName& aPath) const
		{
		// hash filename to create a unique bookmark file
		TUint32 hash = 0;
		for (TInt i = 0; i < iFilePath.Length(); i++)
			hash = hash * 31 + iFilePath[i];
		aPath.Format(_L("E:\\private\\E0FB0072\\bk%08X.dat"), hash);
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Ebook"),
				iText ? _L("Font") : _L("Open"), _L("Exit"));

		if (iPicking)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Select .txt:"), -1, FpUi::Dim());
			TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
			if (!iFileList.Count()) { FpUi::Text(gc, *font, list, _L("No .txt files"), 0, FpUi::Dim()); return; }
			TInt rows = list.Height() / lh;
			for (TInt i = 0; i < iFileList.Count() && i < rows; i++)
				{
				TRect row(TPoint(list.iTl.iX, list.iTl.iY + i * lh), TSize(list.Width(), lh));
				if (i == iPickSel) FpUi::Fill(gc, row, FpUi::Selection());
				TParsePtrC p(iFileList[i]);
				FpUi::Text(gc, *font, row, p.NameAndExt(), -1, i==iPickSel ? KRgbWhite : FpUi::Text());
				}
			return;
			}

		if (!iText)
			{ FpUi::Text(gc, *font, body, _L("Press Open to read a book"), 0, FpUi::Dim()); return; }

		// header
		TBuf<60> hdr;
		hdr.Append(iFileName);
		if (iWrapped.Count())
			{
			TInt pct = (iTopLine * 100) / iWrapped.Count();
			hdr.AppendFormat(_L("  %d%%"), pct);
			}
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), hdr, -1, FpUi::Accent());
		body.iTl.iY += lh;

		if (iMsg.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMsg, 0, FpUi::Dim());
			body.iTl.iY += lh;
			}

		// text
		TInt rows = body.Height() / lh;
		gc.UseFont(font);
		for (TInt i = 0; i < rows && (iTopLine + i) < iWrapped.Count(); i++)
			{
			TInt start = iWrapped[iTopLine + i];
			TInt end;
			if ((iTopLine + i + 1) < iWrapped.Count())
				end = iWrapped[iTopLine + i + 1];
			else
				end = iText->Length();
			// strip trailing newline
			if (end > start && (*iText)[end - 1] == '\n') end--;
			if (end > start && (*iText)[end - 1] == '\r') end--;
			TPtrC line = iText->Des().Mid(start, end - start);
			TInt y = body.iTl.iY + i * lh + font->AscentInPixels();
			gc.SetPenColor(FpUi::Text());
			gc.DrawText(line, TPoint(body.iTl.iX + 4, y));
			}
		gc.DiscardFont();
		}

	HBufC* iText;
	TFileName iFilePath;
	TBuf<40> iFileName;
	RArray<TInt> iWrapped; // start position of each wrapped line
	TInt iTopLine;
	TInt iFontSize; // 0=small, 1=medium, 2=large (future)
	TBuf<40> iMsg;

	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;
	};

class CEbookAppUi : public CAknAppUi
	{ void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CEbookView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	  ~CEbookAppUi(){if(iView){RemoveFromStack(iView);delete iView;}} CEbookView* iView; };
class CEbookDoc : public CAknDocument { public: CEbookDoc(CAknApplication& a):CAknDocument(a){} CEikAppUi* CreateAppUiL(){return new(ELeave)CEbookAppUi;} };
class CEbookApp : public CAknApplication { TUid AppDllUid() const{return KUidEbook;} CApaDocument* CreateDocumentL(){return new(ELeave)CEbookDoc(*this);} };
EXPORT_C CApaApplication* NewApplication() { return new CEbookApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
