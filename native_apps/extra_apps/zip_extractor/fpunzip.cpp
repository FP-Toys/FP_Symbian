// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpunzip.cpp -- FP_Symbian's ZIP extractor: browse and extract ZIP archives.
//
// Uses Symbian's built-in zlib (ezlib.lib) to inflate deflated entries, and handles stored (method 0)
// entries directly. Reads the ZIP central directory to list files.
//
// Keys:
//   select              open: pick a .zip file, or extract selected entry
//   up / down           navigate the file list inside the ZIP
//   left soft key       Extract All (to a folder next to the .zip named after it)
//   right soft key      back / exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <ezlib.h>
#include "fpui.h"

namespace
{
const TUid KUidFpUnzip = { 0xE0FB0064 };
const TInt KMaxEntries = 500;
const TInt KBufSize = 8192;
_LIT(KTitle, "ZIP Extractor");

struct TZipEntry
	{
	TFileName iName;
	TUint32 iCompSize;
	TUint32 iUncompSize;
	TUint32 iLocalOffset;
	TUint16 iMethod;
	TBool iDir;
	};
}

class CUnzipView : public CCoeControl
	{
public:
	~CUnzipView()
		{
		iEntries.Close();
		iFileList.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		}

	void OpenFileL(const TDesC& aPath)
		{
		iZipPath = aPath;
		iEntries.Reset();
		iMessage.Zero();
		ReadCentralDirectory();
		iSel = 0;
		iTop = 0;
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iPicking)
			return HandlePickerKeyL(aKey);

		if (aKey.iCode == EKeyUpArrow)
			{ if (iEntries.Count()) iSel = (iSel + iEntries.Count() - 1) % iEntries.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iEntries.Count()) iSel = (iSel + 1) % iEntries.Count(); }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			if (iZipPath.Length() == 0)
				{ ScanZipsL(); iPicking = ETrue; iPickSel = 0; }
			else if (iSel < iEntries.Count() && !iEntries[iSel].iDir)
				ExtractOne(iSel);
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			if (iZipPath.Length())
				ExtractAll();
			else
				{ ScanZipsL(); iPicking = ETrue; iPickSel = 0; }
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			if (iZipPath.Length())
				{ iZipPath.Zero(); iEntries.Reset(); iMessage.Zero(); }
			else
				static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ReadCentralDirectory()
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		if (f.Open(fs, iZipPath, EFileRead | EFileShareReadersOnly) != KErrNone)
			{ iMessage = _L("Cannot open"); return; }

		TInt fileSize;
		f.Size(fileSize);

		// find End of Central Directory (EOCD): signature 0x06054b50 in last 65557 bytes
		TInt searchStart = Max(0, fileSize - 65557);
		TInt searchLen = fileSize - searchStart;
		HBufC8* tail = HBufC8::New(searchLen);
		if (!tail) { f.Close(); iMessage = _L("Out of memory"); return; }
		TPtr8 tp = tail->Des();
		f.Read(searchStart, tp);

		TInt eocdOff = -1;
		for (TInt i = tp.Length() - 22; i >= 0; i--)
			{
			if (tp[i] == 0x50 && tp[i+1] == 0x4B && tp[i+2] == 0x05 && tp[i+3] == 0x06)
				{ eocdOff = searchStart + i; break; }
			}
		delete tail;

		if (eocdOff < 0)
			{ f.Close(); iMessage = _L("Not a valid ZIP"); return; }

		// read EOCD
		TBuf8<22> eocd;
		f.Read(eocdOff, eocd);
		TUint16 numEntries = (TUint16)(eocd[10] | (eocd[11] << 8));
		TUint32 cdOffset = eocd[16] | (eocd[17] << 8) | (eocd[18] << 16) | (eocd[19] << 24);

		// read central directory entries
		TInt pos = cdOffset;
		for (TInt e = 0; e < numEntries && e < KMaxEntries; e++)
			{
			TBuf8<46> hdr;
			f.Read(pos, hdr);
			if (hdr.Length() < 46) break;
			if (hdr[0] != 0x50 || hdr[1] != 0x4B || hdr[2] != 0x01 || hdr[3] != 0x02) break;

			TUint16 method = (TUint16)(hdr[10] | (hdr[11] << 8));
			TUint32 compSize = hdr[20] | (hdr[21] << 8) | (hdr[22] << 16) | (hdr[23] << 24);
			TUint32 uncompSize = hdr[24] | (hdr[25] << 8) | (hdr[26] << 16) | (hdr[27] << 24);
			TUint16 nameLen = (TUint16)(hdr[28] | (hdr[29] << 8));
			TUint16 extraLen = (TUint16)(hdr[30] | (hdr[31] << 8));
			TUint16 commentLen = (TUint16)(hdr[32] | (hdr[33] << 8));
			TUint32 localOff = hdr[42] | (hdr[43] << 8) | (hdr[44] << 16) | (hdr[45] << 24);

			TBuf8<256> name8;
			name8.SetLength(Min(nameLen, 256));
			f.Read(pos + 46, name8);

			TZipEntry entry;
			entry.iName.Copy(name8.Left(Min(name8.Length(), entry.iName.MaxLength())));
			// convert / to backslash
			for (TInt i = 0; i < entry.iName.Length(); i++)
				if (entry.iName[i] == '/') entry.iName[i] = '\\';
			entry.iCompSize = compSize;
			entry.iUncompSize = uncompSize;
			entry.iLocalOffset = localOff;
			entry.iMethod = method;
			entry.iDir = entry.iName.Length() > 0 && entry.iName[entry.iName.Length() - 1] == '\\';
			iEntries.Append(entry);

			pos += 46 + nameLen + extraLen + commentLen;
			}
		f.Close();
		if (iEntries.Count() == 0)
			iMessage = _L("Empty or unreadable ZIP");
		}

	TFileName OutputDir()
		{
		TParsePtrC p(iZipPath);
		TFileName dir(p.DriveAndPath());
		dir.Append(p.Name());
		dir.Append('\\');
		return dir;
		}

	void ExtractOne(TInt aIndex)
		{
		if (aIndex >= iEntries.Count()) return;
		const TZipEntry& entry = iEntries[aIndex];
		if (entry.iDir) return;

		TFileName outDir = OutputDir();
		TFileName outPath(outDir);
		outPath.Append(entry.iName);

		RFs& fs = iCoeEnv->FsSession();
		// ensure directory
		TInt lastSlash = outPath.LocateReverse('\\');
		if (lastSlash > 0)
			fs.MkDirAll(outPath.Left(lastSlash + 1));

		TInt r = ExtractEntry(fs, entry, outPath);
		if (r == KErrNone)
			{
			iMessage = _L("Extracted: ");
			TParsePtrC pp(outPath);
			iMessage.Append(pp.NameAndExt().Left(40));
			}
		else
			iMessage.Format(_L("Error (%d)"), r);
		}

	void ExtractAll()
		{
		TFileName outDir = OutputDir();
		RFs& fs = iCoeEnv->FsSession();
		fs.MkDirAll(outDir);
		TInt ok = 0, fail = 0;
		for (TInt i = 0; i < iEntries.Count(); i++)
			{
			const TZipEntry& entry = iEntries[i];
			if (entry.iDir)
				{
				TFileName dir(outDir);
				dir.Append(entry.iName);
				fs.MkDirAll(dir);
				continue;
				}
			TFileName outPath(outDir);
			outPath.Append(entry.iName);
			TInt lastSlash = outPath.LocateReverse('\\');
			if (lastSlash > 0)
				fs.MkDirAll(outPath.Left(lastSlash + 1));
			if (ExtractEntry(fs, entry, outPath) == KErrNone) ok++;
			else fail++;
			}
		iMessage.Format(_L("Extracted %d files (%d failed)"), ok, fail);
		}

	TInt ExtractEntry(RFs& aFs, const TZipEntry& aEntry, const TDesC& aOutPath)
		{
		RFile zf;
		TInt r = zf.Open(aFs, iZipPath, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone) return r;

		// read local file header to find data start
		TBuf8<30> local;
		zf.Read(aEntry.iLocalOffset, local);
		if (local.Length() < 30 || local[0] != 0x50 || local[1] != 0x4B || local[2] != 0x03 || local[3] != 0x04)
			{ zf.Close(); return KErrCorrupt; }
		TUint16 lNameLen = (TUint16)(local[26] | (local[27] << 8));
		TUint16 lExtraLen = (TUint16)(local[28] | (local[29] << 8));
		TInt dataStart = aEntry.iLocalOffset + 30 + lNameLen + lExtraLen;

		RFile out;
		r = out.Replace(aFs, aOutPath, EFileWrite);
		if (r != KErrNone) { zf.Close(); return r; }

		if (aEntry.iMethod == 0)
			{
			// stored: copy directly
			HBufC8* buf = HBufC8::New(KBufSize);
			if (!buf) { out.Close(); zf.Close(); return KErrNoMemory; }
			TInt remaining = aEntry.iUncompSize;
			TInt pos = dataStart;
			while (remaining > 0)
				{
				TPtr8 p = buf->Des();
				p.SetLength(0);
				TInt toRead = Min(remaining, KBufSize);
				zf.Read(pos, p, toRead);
				out.Write(p);
				pos += p.Length();
				remaining -= p.Length();
				if (p.Length() == 0) break;
				}
			delete buf;
			}
		else if (aEntry.iMethod == 8)
			{
			// deflated: use zlib
			HBufC8* inBuf = HBufC8::New(aEntry.iCompSize);
			if (!inBuf) { out.Close(); zf.Close(); return KErrNoMemory; }
			TPtr8 ip = inBuf->Des();
			zf.Read(dataStart, ip);

			HBufC8* outBuf = HBufC8::New(aEntry.iUncompSize);
			if (!outBuf) { delete inBuf; out.Close(); zf.Close(); return KErrNoMemory; }
			TPtr8 op = outBuf->Des();
			op.SetLength(aEntry.iUncompSize);

			z_stream zs;
			Mem::FillZ(&zs, sizeof(zs));
			zs.next_in = (Bytef*)ip.Ptr();
			zs.avail_in = ip.Length();
			zs.next_out = (Bytef*)op.Ptr();
			zs.avail_out = op.Length();

			if (inflateInit2(&zs, -MAX_WBITS) == Z_OK)
				{
				inflate(&zs, Z_FINISH);
				inflateEnd(&zs);
				op.SetLength(zs.total_out);
				out.Write(op);
				}
			delete outBuf;
			delete inBuf;
			}
		else
			r = KErrNotSupported;

		out.Close();
		zf.Close();
		return r;
		}

	// file picker
	void ScanZipsL()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDirForZipL(fs, _L("E:\\"), 3);
		ScanDirForZipL(fs, _L("C:\\"), 2);
		}

	void ScanDirForZipL(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFileList.Count() >= 50) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < 50; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDirForZipL(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".zip")) == 0)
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

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<60> title;
		if (iZipPath.Length())
			{
			TParsePtrC p(iZipPath);
			title.Append(p.Name().Left(30));
			title.AppendFormat(_L(" (%d)"), iEntries.Count());
			}
		else
			title = KTitle;

		TRect body = FpUi::Frame(gc, Rect(), *font, title,
				iZipPath.Length() ? _L("Extract") : _L("Open"), _L("Back"));

		if (iPicking)
			{
			DrawPicker(gc, *font, body, lh);
			return;
			}

		if (iMessage.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		if (iZipPath.Length() == 0)
			{
			FpUi::Text(gc, *font, body, _L("Press OK to open a ZIP"), 0, FpUi::Dim());
			return;
			}

		// entry list
		const TInt rows = body.Height() / lh;
		CUnzipView* self = const_cast<CUnzipView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iEntries.Count() && i < iTop + rows; i++)
			{
			const TZipEntry& e = iEntries[i];
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Fill(gc, row, FpUi::Selection());

			const TInt ix = row.iTl.iX + 6, iy = row.iTl.iY + lh / 2 - 5;
			if (e.iDir)
				{
				FpUi::Fill(gc, TRect(ix, iy, ix + 6, iy + 2), TRgb(0xF2, 0xC1, 0x4E));
				FpUi::Fill(gc, TRect(ix, iy + 2, ix + 14, iy + 11), TRgb(0xF2, 0xC1, 0x4E));
				}
			else
				FpUi::Fill(gc, TRect(ix + 2, iy, ix + 12, iy + 12), TRgb(0xC8, 0xD0, 0xDC));

			TRect text(row);
			text.iTl.iX += 22;
			if (!e.iDir)
				{
				TBuf<16> sz;
				if (e.iUncompSize >= 1024 * 1024)
					sz.Format(_L("%d MB"), e.iUncompSize / (1024 * 1024));
				else if (e.iUncompSize >= 1024)
					sz.Format(_L("%d KB"), e.iUncompSize / 1024);
				else
					sz.Format(_L("%d B"), e.iUncompSize);
				FpUi::Text(gc, *font, text, sz, 1, FpUi::Dim());
				text.iBr.iX -= font->TextWidthInPixels(sz) + 8;
				}
			TPtrC name(e.iName);
			while (name.Length() > 1 && font->TextWidthInPixels(name) > text.Width() - 12)
				name.Set(name.Left(name.Length() - 1));
			FpUi::Text(gc, *font, text, name, -1, i == iSel ? KRgbWhite : FpUi::Text());
			}
		}

	void DrawPicker(CWindowGc& gc, const CFont& font, const TRect& body, TInt lh) const
		{
		FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Select ZIP:"), -1, FpUi::Dim());
		TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
		if (iFileList.Count() == 0)
			{ FpUi::Text(gc, font, list, _L("No ZIP files found"), 0, FpUi::Dim()); return; }
		const TInt rows = list.Height() / lh;
		for (TInt i = 0; i < iFileList.Count() && i < rows; i++)
			{
			TRect row(TPoint(list.iTl.iX, list.iTl.iY + i * lh), TSize(list.Width(), lh));
			if (i == iPickSel) FpUi::Fill(gc, row, FpUi::Selection());
			TParsePtrC p(iFileList[i]);
			TBuf<50> name;
			name.Append(p.Drive());
			name.Append(p.NameAndExt().Left(42));
			FpUi::Text(gc, font, row, name, -1, i == iPickSel ? KRgbWhite : FpUi::Text());
			}
		}

	TFileName iZipPath;
	RArray<TZipEntry> iEntries;
	TInt iSel;
	TInt iTop;
	TBuf<80> iMessage;

	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;
	};

class CUnzipAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CUnzipView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		if (iOpenDoc.Length()) iView->OpenFileL(iOpenDoc);
		}
	~CUnzipAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{ if (aDocumentName.Length()) iOpenDoc = aDocumentName; return EFalse; }
	CUnzipView* iView;
	TFileName iOpenDoc;
	};

class CUnzipDoc : public CAknDocument
	{
public:
	CUnzipDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CUnzipAppUi; }
	};

class CUnzipApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpUnzip; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CUnzipDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CUnzipApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
