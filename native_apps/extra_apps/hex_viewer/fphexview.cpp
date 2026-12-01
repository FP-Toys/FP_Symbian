// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fphexview.cpp -- hex dump viewer for any file.
//
// Keys:
//   up / down            scroll one line
//   left / right         page up / page down
//   left soft key        open file picker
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
const TUid KUidHex = { 0xE0FB0070 };
const TInt KBytesPerLine = 8;
const TInt KChunkSize = 512;
const TInt KMaxFiles = 50;
}

class CHexView : public CCoeControl
	{
public:
	~CHexView() { delete iData; iFileList.Close(); }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iPicking) return PickerKey(aKey);

		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice0)
			{ ScanFiles(); iPicking = ETrue; iPickSel = 0; DrawDeferred(); return EKeyWasConsumed; }

		if (!iData) return EKeyWasNotConsumed;

		TInt totalLines = (iFileSize + KBytesPerLine - 1) / KBytesPerLine;
		if (aKey.iCode == EKeyDownArrow)
			{ if (iTopLine < totalLines - 1) iTopLine++; }
		else if (aKey.iCode == EKeyUpArrow)
			{ if (iTopLine > 0) iTopLine--; }
		else if (aKey.iCode == EKeyRightArrow)
			{ iTopLine += iVisRows; if (iTopLine >= totalLines) iTopLine = totalLines - 1; }
		else if (aKey.iCode == EKeyLeftArrow)
			{ iTopLine -= iVisRows; if (iTopLine < 0) iTopLine = 0; }
		else return EKeyWasNotConsumed;

		LoadChunk();
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ScanFiles()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDir(fs, _L("E:\\"), 2);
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
			else iFileList.Append(full);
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
		f.Size(iFileSize);
		f.Close();
		iFilePath = aPath;
		TParsePtrC p(aPath);
		iFileName.Copy(p.NameAndExt().Left(40));
		iTopLine = 0;
		delete iData; iData = NULL;
		TInt sz = iFileSize; if (sz > 64*1024) sz = 64*1024;
		iData = HBufC8::New(sz);
		if (!iData) { iMsg = _L("Out of memory"); return; }
		iChunkBase = -1;
		LoadChunk();
		iMsg.Zero();
		}

	void LoadChunk()
		{
		if (!iData) return;
		TInt offset = iTopLine * KBytesPerLine;
		TInt needed = offset / KChunkSize;
		TInt chunkStart = needed * KChunkSize;
		if (chunkStart == iChunkBase) return;
		iChunkBase = chunkStart;

		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		if (f.Open(fs, iFilePath, EFileRead | EFileShareReadersOnly) != KErrNone) return;
		TInt toRead = iData->Des().MaxLength();
		if (chunkStart + toRead > iFileSize) toRead = iFileSize - chunkStart;
		if (toRead < 0) toRead = 0;
		TInt pos = chunkStart;
		f.Seek(ESeekStart, pos);
		TPtr8 ptr = iData->Des();
		ptr.SetLength(0);
		f.Read(ptr, toRead);
		f.Close();
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Hex Viewer"), _L("Open"), _L("Exit"));

		if (iPicking)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Select file:"), -1, FpUi::Dim());
			TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
			if (!iFileList.Count()) { FpUi::Text(gc, *font, list, _L("No files found"), 0, FpUi::Dim()); return; }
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

		if (iMsg.Length())
			{ FpUi::Text(gc, *font, body, iMsg, 0, FpUi::Accent()); return; }
		if (!iData)
			{ FpUi::Text(gc, *font, body, _L("Press Open to view a file"), 0, FpUi::Dim()); return; }

		// header: filename + size
		TBuf<60> hdr;
		hdr.Append(iFileName);
		hdr.AppendFormat(_L("  (%d B)"), iFileSize);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), hdr, -1, FpUi::Accent());
		body.iTl.iY += lh;

		CHexView* self = const_cast<CHexView*>(this);
		self->iVisRows = body.Height() / lh;
		TInt totalLines = (iFileSize + KBytesPerLine - 1) / KBytesPerLine;

		gc.UseFont(font);
		for (TInt row = 0; row < iVisRows && (iTopLine + row) < totalLines; row++)
			{
			TInt lineOff = (iTopLine + row) * KBytesPerLine;
			TInt dataOff = lineOff - iChunkBase;
			TInt y = body.iTl.iY + row * lh + font->AscentInPixels();
			TInt x = body.iTl.iX + 2;

			// offset
			TBuf<6> offBuf;
			offBuf.Format(_L("%04X "), lineOff);
			gc.SetPenColor(FpUi::Dim());
			gc.DrawText(offBuf, TPoint(x, y));
			x += font->TextWidthInPixels(offBuf);

			// hex bytes
			TBuf<30> hexBuf;
			TBuf<10> ascBuf;
			for (TInt b = 0; b < KBytesPerLine; b++)
				{
				if (lineOff + b < iFileSize && dataOff + b >= 0 && dataOff + b < iData->Length())
					{
					TUint8 ch = (*iData)[dataOff + b];
					hexBuf.AppendFormat(_L("%02X "), ch);
					ascBuf.Append(ch >= 0x20 && ch < 0x7F ? (TChar)ch : (TChar)'.');
					}
				else
					{ hexBuf.Append(_L("   ")); ascBuf.Append(' '); }
				}
			gc.SetPenColor(FpUi::Text());
			gc.DrawText(hexBuf, TPoint(x, y));
			x += font->TextWidthInPixels(hexBuf);
			gc.SetPenColor(FpUi::Accent());
			gc.DrawText(ascBuf, TPoint(x, y));
			}
		gc.DiscardFont();
		}

	HBufC8* iData;
	TFileName iFilePath;
	TBuf<40> iFileName;
	TInt iFileSize;
	TInt iTopLine;
	TInt iVisRows;
	TInt iChunkBase;
	TBuf<40> iMsg;

	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;
	};

class CHexAppUi : public CAknAppUi
	{ void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CHexView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	  ~CHexAppUi(){if(iView){RemoveFromStack(iView);delete iView;}} CHexView* iView; };
class CHexDoc : public CAknDocument { public: CHexDoc(CAknApplication& a):CAknDocument(a){} CEikAppUi* CreateAppUiL(){return new(ELeave)CHexAppUi;} };
class CHexApp : public CAknApplication { TUid AppDllUid() const{return KUidHex;} CApaDocument* CreateDocumentL(){return new(ELeave)CHexDoc(*this);} };
EXPORT_C CApaApplication* NewApplication() { return new CHexApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
