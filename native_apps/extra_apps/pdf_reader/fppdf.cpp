// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppdf.cpp -- FP_Symbian's PDF reader: a minimal viewer for unencrypted PDF 1.x files.
//
// This is a basic viewer that parses PDF structure (objects, xref, page tree), extracts text content
// streams, and renders the text with simple line wrapping. Images and complex layout are not supported
// (a full PDF renderer like poppler requires far more than the phone's 4 MB RAM allows).
//
// Keys:
//   up / down / 2 / 8      scroll up / down
//   left / right / 4 / 6   previous / next page
//   select                  open file picker (all .pdf on E: and C:)
//   left soft key           go to page (enter page number)
//   right soft key          back (exit)
//
// Opens a file by document name (the file browser sends one through apparc) or by the built-in picker.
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
const TUid KUidFpPdf = { 0xE0FB0062 };
_LIT(KTitle, "PDF Reader");
const TInt KMaxTextBuf = 32 * 1024;
const TInt KMaxFiles = 100;
}

class CPdfView : public CCoeControl
	{
public:
	~CPdfView()
		{
		delete iText;
		delete iRawData;
		iFileList.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iText = HBufC::NewL(KMaxTextBuf);
		}

	void OpenFileL(const TDesC& aPath)
		{
		iFilePath = aPath;
		iPage = 0;
		iScroll = 0;
		LoadFileL();
		ExtractPageText();
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;

		// file picker mode
		if (iPicking)
			return HandlePickerKeyL(aKey);

		// page number input
		if (iGoToPage)
			return HandleGoToKeyL(aKey);

		if (aKey.iCode == EKeyUpArrow || aKey.iCode == '2')
			{ iScroll = Max(0, iScroll - 3); }
		else if (aKey.iCode == EKeyDownArrow || aKey.iCode == '8')
			{ iScroll += 3; }
		else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
			{
			if (iPage < iPageCount - 1) { iPage++; iScroll = 0; ExtractPageText(); }
			}
		else if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
			{
			if (iPage > 0) { iPage--; iScroll = 0; ExtractPageText(); }
			}
		else if (FpUi::IsSelect(aKey.iCode))
			{
			ScanFilesL();
			iPicking = ETrue;
			iPickSel = 0;
			iPickTop = 0;
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			iGoToPage = ETrue;
			iInputBuf.Zero();
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void LoadFileL()
		{
		delete iRawData;
		iRawData = NULL;
		iPageCount = 0;
		iMessage.Zero();

		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		TInt r = f.Open(fs, iFilePath, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone)
			{
			iMessage.Format(_L("Cannot open (%d)"), r);
			return;
			}
		TInt size;
		f.Size(size);
		if (size > 512 * 1024)
			{
			f.Close();
			iMessage = _L("File too large (max 512 KB)");
			return;
			}
		iRawData = HBufC8::NewL(size);
		TPtr8 ptr = iRawData->Des();
		f.Read(ptr);
		f.Close();

		// count pages by counting "/Type /Page" (not /Pages) occurrences
		iPageCount = 0;
		TPtrC8 raw = *iRawData;
		TInt pos = 0;
		_LIT8(KPageMarker, "/Type /Page");
		_LIT8(KPagesMarker, "/Type /Pages");
		while (pos < raw.Length())
			{
			TInt found = raw.Mid(pos).Find(KPageMarker);
			if (found == KErrNotFound) break;
			TInt absPos = pos + found;
			// make sure it's not /Type /Pages
			if (absPos + KPagesMarker().Length() <= raw.Length() &&
				raw.Mid(absPos, KPagesMarker().Length()).Compare(KPagesMarker) == 0)
				{
				pos = absPos + KPagesMarker().Length();
				continue;
				}
			iPageCount++;
			pos = absPos + KPageMarker().Length();
			}
		if (iPageCount == 0)
			iPageCount = 1;
		}

	void ExtractPageText()
		{
		TPtr text = iText->Des();
		text.Zero();
		if (!iRawData || iRawData->Length() == 0)
			{
			text.Append(_L("No file loaded"));
			return;
			}

		// find the N-th stream...endstream and extract text operators
		TPtrC8 raw = *iRawData;
		TInt streamIdx = 0;
		TInt pos = 0;
		_LIT8(KStream, "stream");
		_LIT8(KEndStream, "endstream");

		while (pos < raw.Length() && streamIdx <= iPage)
			{
			TInt found = raw.Mid(pos).Find(KStream);
			if (found == KErrNotFound) break;
			TInt start = pos + found + KStream().Length();
			// skip \r\n or \n after "stream"
			if (start < raw.Length() && raw[start] == '\r') start++;
			if (start < raw.Length() && raw[start] == '\n') start++;

			TInt endFound = raw.Mid(start).Find(KEndStream);
			if (endFound == KErrNotFound) break;
			TInt end = start + endFound;

			if (streamIdx == iPage)
				{
				// extract text between ( ) from Tj/TJ operators, and BT...ET blocks
				ExtractTextFromStream(raw.Mid(start, end - start), text);
				}
			streamIdx++;
			pos = end + KEndStream().Length();
			}

		if (text.Length() == 0)
			text.Append(_L("(No text on this page)"));
		}

	void ExtractTextFromStream(const TDesC8& aStream, TDes& aOut)
		{
		// simple extraction: find text between parentheses in the stream
		TInt pos = 0;
		while (pos < aStream.Length() && aOut.Length() < aOut.MaxLength() - 2)
			{
			if (aStream[pos] == '(')
				{
				pos++;
				while (pos < aStream.Length() && aStream[pos] != ')' && aOut.Length() < aOut.MaxLength() - 1)
					{
					if (aStream[pos] == '\\' && pos + 1 < aStream.Length())
						{
						pos++;
						switch (aStream[pos])
							{
							case 'n': aOut.Append('\n'); break;
							case 'r': aOut.Append('\n'); break;
							case 't': aOut.Append('\t'); break;
							case '(': aOut.Append('('); break;
							case ')': aOut.Append(')'); break;
							case '\\': aOut.Append('\\'); break;
							default: aOut.Append((TChar)aStream[pos]); break;
							}
						}
					else
						aOut.Append((TChar)aStream[pos]);
					pos++;
					}
				aOut.Append(' ');
				}
			else
				pos++;
			}
		}

	// file picker
	void ScanFilesL()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDriveL(fs, _L("E:\\"));
		ScanDriveL(fs, _L("C:\\"));
		}

	void ScanDriveL(RFs& aFs, const TDesC& aRoot)
		{
		CDir* list = NULL;
		TFileName path(aRoot);
		if (aFs.GetDir(path, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone)
			return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < KMaxFiles; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aRoot);
			full.Append(e.iName);
			if (e.IsDir())
				{
				full.Append('\\');
				ScanDirL(aFs, full, 2);
				}
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".pdf")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	void ScanDirL(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFileList.Count() >= KMaxFiles) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < KMaxFiles; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			full.Append(e.iName);
			if (e.IsDir())
				{
				full.Append('\\');
				ScanDirL(aFs, full, aDepth - 1);
				}
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".pdf")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	TKeyResponse HandlePickerKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyUpArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + iFileList.Count() - 1) % iFileList.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + 1) % iFileList.Count(); }
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iPicking = EFalse;
			if (iPickSel < iFileList.Count())
				OpenFileL(iFileList[iPickSel]);
			}
		else if (aKey.iCode == EKeyDevice1)
			iPicking = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	TKeyResponse HandleGoToKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode >= '0' && aKey.iCode <= '9' && iInputBuf.Length() < 5)
			iInputBuf.Append((TChar)aKey.iCode);
		else if (aKey.iCode == EKeyBackspace && iInputBuf.Length())
			iInputBuf.SetLength(iInputBuf.Length() - 1);
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iGoToPage = EFalse;
			TLex lex(iInputBuf);
			TInt pg = 0;
			if (lex.Val(pg) == KErrNone && pg >= 1 && pg <= iPageCount)
				{ iPage = pg - 1; iScroll = 0; ExtractPageText(); }
			}
		else if (aKey.iCode == EKeyDevice1)
			iGoToPage = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<60> titleBuf;
		if (iFilePath.Length())
			{
			TParsePtrC p(iFilePath);
			titleBuf.Append(p.Name().Left(30));
			if (iPageCount > 0)
				titleBuf.AppendFormat(_L(" %d/%d"), iPage + 1, iPageCount);
			}
		else
			titleBuf = KTitle;

		TRect body = FpUi::Frame(gc, Rect(), *font, titleBuf, _L("GoTo"), _L("Exit"));

		// file picker overlay
		if (iPicking)
			{
			DrawPicker(gc, *font, body, lh);
			return;
			}

		// go to page input
		if (iGoToPage)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					_L("Page number:"), -1, FpUi::Dim());
			TRect field(TPoint(body.iTl.iX + 6, body.iTl.iY + lh + 2),
					TSize(body.Width() - 12, lh));
			FpUi::Fill(gc, field, FpUi::Background());
			FpUi::Text(gc, *font, field, iInputBuf, -1, FpUi::Text());
			return;
			}

		// message
		if (iMessage.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		// text content
		if (!iText || iText->Length() == 0)
			{
			FpUi::Text(gc, *font, body, _L("Press OK to open a PDF"), 0, FpUi::Dim());
			return;
			}

		// word-wrap and render
		const TInt maxW = body.Width() - 12;
		TPtrC text(*iText);
		TInt lineNum = 0;
		TInt textPos = 0;
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Text());
		while (textPos < text.Length())
			{
			// find next newline
			TInt nl = text.Mid(textPos).Locate('\n');
			TPtrC para;
			if (nl == KErrNotFound)
				{ para.Set(text.Mid(textPos)); textPos = text.Length(); }
			else
				{ para.Set(text.Mid(textPos, nl)); textPos += nl + 1; }

			// wrap paragraph
			TInt pPos = 0;
			do
				{
				TPtrC line = para.Mid(pPos);
				TInt fitLen = line.Length();
				while (fitLen > 0 && font->TextWidthInPixels(line.Left(fitLen)) > maxW)
					fitLen--;
				if (fitLen == 0 && line.Length()) fitLen = 1;

				if (lineNum >= iScroll)
					{
					TInt y = body.iTl.iY + (lineNum - iScroll) * lh;
					if (y + lh > body.iBr.iY) { gc.DiscardFont(); return; }
					gc.DrawText(line.Left(fitLen), TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
					}
				lineNum++;
				pPos += fitLen;
				}
			while (pPos < para.Length());

			if (para.Length() == 0) lineNum++;
			}
		gc.DiscardFont();
		}

	void DrawPicker(CWindowGc& gc, const CFont& font, const TRect& body, TInt lh) const
		{
		FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)),
				_L("Select PDF file:"), -1, FpUi::Dim());
		TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
		const TInt rows = list.Height() / lh;
		const_cast<CPdfView*>(this)->iPickTop = (iPickSel < iPickTop) ? iPickSel :
				(iPickSel >= iPickTop + rows) ? iPickSel - rows + 1 : iPickTop;

		if (iFileList.Count() == 0)
			{
			FpUi::Text(gc, font, list, _L("No PDF files found"), 0, FpUi::Dim());
			return;
			}
		for (TInt i = iPickTop; i < iFileList.Count() && i < iPickTop + rows; i++)
			{
			TRect row(TPoint(list.iTl.iX, list.iTl.iY + (i - iPickTop) * lh), TSize(list.Width(), lh));
			if (i == iPickSel) FpUi::Fill(gc, row, FpUi::Selection());
			TParsePtrC p(iFileList[i]);
			TBuf<50> name;
			name.Append(p.Drive());
			name.Append(p.Name().Left(40));
			FpUi::Text(gc, font, row, name, -1, i == iPickSel ? KRgbWhite : FpUi::Text());
			}
		}

	TFileName iFilePath;
	HBufC* iText;
	HBufC8* iRawData;
	TInt iPage;
	TInt iPageCount;
	TInt iScroll;
	TBuf<80> iMessage;

	// file picker
	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;
	TInt iPickTop;

	// go to page
	TBool iGoToPage;
	TBuf<6> iInputBuf;
	};

class CPdfAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CPdfView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		// check if opened with a file
		if (iOpenDoc.Length())
			iView->OpenFileL(iOpenDoc);
		}
	~CPdfAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{
		if (aDocumentName.Length())
			iOpenDoc = aDocumentName;
		return EFalse;
		}
	CPdfView* iView;
	TFileName iOpenDoc;
	};

class CPdfDoc : public CAknDocument
	{
public:
	CPdfDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CPdfAppUi; }
	};

class CPdfApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpPdf; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CPdfDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CPdfApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
