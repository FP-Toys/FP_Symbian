// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpgallery.cpp -- "Gallery": the pictures on the memory card and on C:, viewed full screen, and the home screen's
// wallpaper (2026-12-03, the user's request; it showed only .mbm files before and was not in the ROM).
//
// The list: every .jpg, .jpeg, .png, .gif, .bmp and .mbm under E:\ and C:\ (not \sys, \resource, \private or
// \fpjava), decoded with the ROM's image decoders (ICL: imageconversion, pngcodec, jpegcodec).
// Keys, the list:    up / down       a picture         select   view it
//                    left soft       Options: Rescan, Default wallpaper
//                    right soft      exit
// Keys, a picture:   left / right    the previous / next picture
//                    left soft       Options: Set as wallpaper, Back
//                    right soft      back to the list
// "Set as wallpaper" writes the picture, scaled to cover the screen, to C:\Data\fpwallpaper.mbm; the home screen
// (apps/fphome) draws that file in place of its gradient when it is there. "Default wallpaper" deletes it.
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <s32file.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include <imageconversion.h>
#include "fpui.h"

namespace
{
const TUid KUidGallery = { 0xE0FB0069 };
const TInt KMaxImages = 500;
_LIT(KWallpaper, "C:\\Data\\fpwallpaper.mbm");
const TText* const KImageExts[] = { L".jpg", L".jpeg", L".png", L".gif", L".bmp", L".mbm" };
const TText* const KSkipDirs[] = { L"\\sys\\", L"\\resource\\", L"\\private\\", L"\\fpjava\\", L"\\system\\" };

enum TMenuFor { EMenuNone, EMenuList, EMenuPicture };
}

class CGalleryView;

// decodes one picture in the background (CImageDecoder is asynchronous)
class CLoader : public CActive
	{
public:
	CLoader(CGalleryView& aView) : CActive(EPriorityStandard), iView(aView) { CActiveScheduler::Add(this); }
	~CLoader() { Cancel(); Release(); }
	void StartL(RFs& aFs, const TDesC& aFile, const TSize& aFit);
	CFbsBitmap* TakeBitmap() { CFbsBitmap* b = iBitmap; iBitmap = NULL; return b; }
	CFbsBitmap* TakeMask() { CFbsBitmap* m = iMask; iMask = NULL; return m; }
private:
	void RunL();
	void DoCancel() { if (iDecoder) iDecoder->Cancel(); }
	void Release() { delete iDecoder; iDecoder = NULL; delete iBitmap; iBitmap = NULL; delete iMask; iMask = NULL; }
	CGalleryView& iView;
	CImageDecoder* iDecoder;
	CFbsBitmap* iBitmap;
	CFbsBitmap* iMask;
	};

class CGalleryView : public CCoeControl
	{
public:
	~CGalleryView()
		{
		delete iScanner;
		delete iLoader;
		delete iBitmap;
		delete iMask;
		iFiles.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		iLoader = new (ELeave) CLoader(*this);
		ActivateL();
		// the list is searched for after the window is drawn (2026-12-03: the whole card was searched first, and the
		// Gallery opened on a white screen for a few seconds)
		iScanning = ETrue;
		iScanner = CIdle::NewL(CActive::EPriorityIdle);
		iScanner->Start(TCallBack(ScanLater, this));
		}

	// a picture named on the command line (Files opens a picture with the Gallery): shown at once, and in the list
	void OpenFileL(const TDesC& aFile)
		{
		if (iScanning)
			iPendingFile = aFile;		// placed in the list once it is made (ScanLater)
		TInt at = KErrNotFound;
		for (TInt i = 0; i < iFiles.Count() && at < 0; ++i)
			if (iFiles[i].CompareF(aFile) == 0)
				at = i;
		if (at < 0)
			{
			TFileName f(aFile);
			iFiles.Insert(f, 0);
			at = 0;
			}
		iSel = at;
		iMenu = EMenuNone;
		iViewing = ETrue;
		LoadL();
		DrawDeferred();
		}

	// the loader's result
	void Loaded(TInt aErr)
		{
		delete iBitmap;
		iBitmap = NULL;
		delete iMask;
		iMask = NULL;
		iLoading = EFalse;
		if (aErr == KErrNone)
			{
			iBitmap = iLoader->TakeBitmap();
			iMask = iLoader->TakeMask();
			iMessage.Zero();
			}
		else
			iMessage.Format(_L("Cannot open this picture (%d)"), aErr);
		if (iWallpaperPending)
			{
			iWallpaperPending = EFalse;
			SetWallpaper();
			}
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iMenu != EMenuNone)
			return MenuKeyL(aKey.iCode);
		if (iViewing)
			{
			if (aKey.iCode == EKeyDevice1)
				CloseView();
			else if (aKey.iCode == EKeyDevice0)
				OpenMenu(EMenuPicture);
			else if (aKey.iCode == EKeyRightArrow && iSel + 1 < iFiles.Count())
				{
				++iSel;
				LoadL();
				}
			else if (aKey.iCode == EKeyLeftArrow && iSel > 0)
				{
				--iSel;
				LoadL();
				}
			else
				return EKeyWasConsumed;
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyDevice1)
			{
			// Exit (RunAppShutter did nothing here: the user, 2026-12-03)
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->Exit();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyUpArrow && iFiles.Count())
			iSel = (iSel + iFiles.Count() - 1) % iFiles.Count();
		else if (aKey.iCode == EKeyDownArrow && iFiles.Count())
			iSel = (iSel + 1) % iFiles.Count();
		else if (FpUi::IsSelect(aKey.iCode) && iFiles.Count())
			{
			iViewing = ETrue;
			LoadL();
			}
		else if (aKey.iCode == EKeyDevice0)
			OpenMenu(EMenuList);
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	// ---- the Options menu ----
	TInt MenuCount() const { return 2; }
	TPtrC MenuItem(TInt aIndex) const
		{
		if (iMenu == EMenuList)
			return aIndex == 0 ? TPtrC(_L("Rescan")) : TPtrC(_L("Default wallpaper"));
		return aIndex == 0 ? TPtrC(_L("Set as wallpaper")) : TPtrC(_L("Back"));
		}
	void OpenMenu(TMenuFor aFor)
		{
		iMenu = aFor;
		iMenuSel = 0;
		DrawDeferred();
		}
	TKeyResponse MenuKeyL(TUint aCode)
		{
		if (aCode == EKeyUpArrow)
			iMenuSel = (iMenuSel + MenuCount() - 1) % MenuCount();
		else if (aCode == EKeyDownArrow)
			iMenuSel = (iMenuSel + 1) % MenuCount();
		else if (aCode == EKeyDevice1)
			iMenu = EMenuNone;
		else if (aCode == EKeyDevice0 || FpUi::IsSelect(aCode))
			{
			const TMenuFor menu = iMenu;
			iMenu = EMenuNone;
			if (menu == EMenuList && iMenuSel == 0)
				ScanFiles();
			else if (menu == EMenuList)
				{
				const TInt r = iCoeEnv->FsSession().Delete(KWallpaper);
				iMessage = r == KErrNone || r == KErrNotFound ? _L("The default wallpaper is back") : _L("Not changed");
				iMessageInList = ETrue;
				}
			else if (iMenuSel == 0)
				{
				if (iLoading)
					iWallpaperPending = ETrue;
				else
					SetWallpaper();
				}
			else
				CloseView();
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

	static TInt ScanLater(TAny* aSelf)
		{
		CGalleryView* self = static_cast<CGalleryView*>(aSelf);
		self->ScanFiles();
		self->iScanning = EFalse;
		// the cache an earlier version kept (2026-12-03, removed: the user did not want the space used)
		CFileMan* fm = NULL;
		TRAP_IGNORE(fm = CFileMan::NewL(self->iCoeEnv->FsSession()));
		if (fm)
			{
			fm->RmDir(_L("C:\\private\\E0FB0069\\cache\\"));
			delete fm;
			}
		// a picture Files named while the list was being made: its place in the list now
		if (self->iPendingFile.Length())
			{
			TInt at = KErrNotFound;
			for (TInt i = 0; i < self->iFiles.Count() && at < 0; ++i)
				if (self->iFiles[i].CompareF(self->iPendingFile) == 0)
					at = i;
			if (at < 0)
				{
				self->iFiles.Insert(self->iPendingFile, 0);
				at = 0;
				}
			self->iSel = at;		// the picture on the screen stays: it is not decoded again
			self->iPendingFile.Zero();
			}
		self->DrawDeferred();
		return EFalse;
		}

	// ---- the pictures ----
	void ScanFiles()
		{
		iFiles.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDir(fs, _L("E:\\"), 6);
		ScanDir(fs, _L("C:\\"), 6);
		iSel = 0;
		iTop = 0;
		iMessage.Zero();
		}

	void ScanDir(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFiles.Count() >= KMaxImages)
			return;
		for (TUint i = 0; i < sizeof(KSkipDirs) / sizeof(KSkipDirs[0]); ++i)
			if (aDir.FindF(TPtrC(KSkipDirs[i])) == 2)
				return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName | EDirsFirst, list) != KErrNone)
			return;
		for (TInt i = 0; i < list->Count() && iFiles.Count() < KMaxImages; ++i)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			if (full.Length() + e.iName.Length() + 1 > full.MaxLength())
				continue;
			full.Append(e.iName);
			if (e.IsDir())
				{
				full.Append('\\');
				ScanDir(aFs, full, aDepth - 1);
				}
			else
				{
				const TPtrC ext(TParsePtrC(full).Ext());
				for (TUint k = 0; k < sizeof(KImageExts) / sizeof(KImageExts[0]); ++k)
					if (ext.CompareF(TPtrC(KImageExts[k])) == 0 && full.CompareF(KWallpaper) != 0)
						{
						iFiles.Append(full);
						break;
						}
				}
			}
		delete list;
		}

	void LoadL()
		{
		if (iSel >= iFiles.Count())
			return;
		iMessage.Zero();
		iLoading = ETrue;
		TRAPD(err, iLoader->StartL(iCoeEnv->FsSession(), iFiles[iSel], Rect().Size()));
		if (err != KErrNone)
			Loaded(err);
		}

	void CloseView()
		{
		iViewing = EFalse;
		iWallpaperPending = EFalse;
		delete iBitmap;
		iBitmap = NULL;
		delete iMask;
		iMask = NULL;
		iMessage.Zero();
		}

	// the shown picture, scaled to cover the screen (cut at the sides or at the top and bottom), as the wallpaper
	void SetWallpaper()
		{
		TRAPD(err, SetWallpaperL());
		iMessage = err == KErrNone ? _L("Set as the wallpaper") : _L("The wallpaper was not set");
		RDebug::Printf("fpgallery: wallpaper -> %d", err);
		}

	void SetWallpaperL()
		{
		if (!iBitmap)
			User::Leave(KErrNotReady);
		const TSize screen = iCoeEnv->ScreenDevice()->SizeInPixels();
		CFbsBitmap* out = new (ELeave) CFbsBitmap;
		CleanupStack::PushL(out);
		User::LeaveIfError(out->Create(screen, EColor64K));
		CFbsBitmapDevice* dev = CFbsBitmapDevice::NewL(out);
		CleanupStack::PushL(dev);
		CFbsBitGc* gc = NULL;
		User::LeaveIfError(dev->CreateContext(gc));
		CleanupStack::PushL(gc);
		gc->SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc->SetBrushColor(KRgbBlack);
		gc->Clear();
		const TSize img = iBitmap->SizeInPixels();
		if (img.iWidth > 0 && img.iHeight > 0)
			{
			// cover: the larger of the two scales
			TInt w = screen.iWidth, h = img.iHeight * screen.iWidth / img.iWidth;
			if (h < screen.iHeight)
				{
				h = screen.iHeight;
				w = img.iWidth * screen.iHeight / img.iHeight;
				}
			const TPoint at((screen.iWidth - w) / 2, (screen.iHeight - h) / 2);
			gc->DrawBitmap(TRect(at, TSize(w, h)), iBitmap);
			}
		CleanupStack::PopAndDestroy(2, dev);	// gc, dev
		iCoeEnv->FsSession().MkDirAll(KWallpaper);
		User::LeaveIfError(out->Save(KWallpaper));
		CleanupStack::PopAndDestroy(out);
		}

	// ---- drawing ----
	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		if (iViewing)
			DrawPicture(gc, *font, lh);
		else
			DrawList(gc, *font, lh);
		if (iMenu != EMenuNone)
			DrawMenu(gc, *font, lh);
		}

	void DrawPicture(CWindowGc& gc, const CFont& font, TInt lh) const
		{
		FpUi::Fill(gc, Rect(), KRgbBlack);
		if (iBitmap)
			{
			// fit: the whole picture, centred (a small one is not enlarged)
			const TSize img = iBitmap->SizeInPixels();
			const TSize scr = Rect().Size();
			TInt w = img.iWidth, h = img.iHeight;
			if (w > scr.iWidth || h > scr.iHeight)
				{
				if (w * scr.iHeight > h * scr.iWidth)
					{
					h = h * scr.iWidth / w;
					w = scr.iWidth;
					}
				else
					{
					w = w * scr.iHeight / h;
					h = scr.iHeight;
					}
				}
			const TRect dest(TPoint((scr.iWidth - w) / 2, (scr.iHeight - h) / 2), TSize(w, h));
			gc.DrawBitmap(dest, iBitmap);
			}
		if (iLoading)
			FpUi::Text(gc, font, Rect(), _L("Opening..."), 0, TRgb(0xF2, 0xF6, 0xFB));
		// the band at the bottom: the picture's number and name, or a message
		const TRect band(TPoint(0, Rect().iBr.iY - lh), Rect().iBr);
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetBrushColor(TRgb(0x10, 0x18, 0x28));
		gc.SetPenStyle(CGraphicsContext::ENullPen);
		gc.DrawRect(band);
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		if (iMessage.Length())
			FpUi::Text(gc, font, band, iMessage, 0, TRgb(0xF2, 0xC1, 0x4E));
		else if (iSel < iFiles.Count())
			{
			TBuf<80> label;
			label.Format(_L("%d/%d  "), iSel + 1, iFiles.Count());
			label.Append(TParsePtrC(iFiles[iSel]).Name().Left(60));
			FpUi::Text(gc, font, band, label, 0, TRgb(0xF2, 0xF6, 0xFB));
			}
		const TRect soft(TPoint(0, band.iTl.iY - lh), TSize(Rect().Width(), lh));
		if (iMenu == EMenuNone)
			{
			FpUi::Text(gc, font, soft, _L("Options"), -1, TRgb(0xB9, 0xCB, 0xE2));
			FpUi::Text(gc, font, soft, _L("Back"), 1, TRgb(0xB9, 0xCB, 0xE2));
			}
		}

	void DrawList(CWindowGc& gc, const CFont& font, TInt lh) const
		{
		TBuf<30> title;
		title.Format(_L("Gallery (%d)"), iFiles.Count());
		const TRect body = FpUi::Frame(gc, Rect(), font, title, _L("Options"), _L("Exit"));
		if (iMessageInList && iMessage.Length())
			{
			const_cast<CGalleryView*>(this)->iMessageInList = EFalse;
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			const_cast<CGalleryView*>(this)->iMessage.Zero();
			}
		if (iFiles.Count() == 0)
			{
			FpUi::Text(gc, font, body, iScanning ? _L("Searching for pictures...") : _L("No pictures found"), 0,
				FpUi::Dim());
			return;
			}
		const TInt rows = body.Height() / lh;
		CGalleryView* self = const_cast<CGalleryView*>(this);
		if (iSel < iTop)
			self->iTop = iSel;
		else if (iSel >= iTop + rows)
			self->iTop = iSel - rows + 1;
		for (TInt i = iTop; i < iFiles.Count() && i < iTop + rows; ++i)
			{
			const TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel)
				FpUi::Highlight(gc, row);
			const TParsePtrC p(iFiles[i]);
			TBuf<8> drive(p.Drive());
			drive.Append(' ');
			FpUi::Text(gc, font, row, drive, -1, FpUi::Dim());
			TRect name(row);
			name.iTl.iX += font.TextWidthInPixels(drive) + 4;
			FpUi::TextFit(gc, font, name, p.NameAndExt(), -1, i == iSel ? FpUi::SelectedText() : FpUi::Text());
			}
		}

	void DrawMenu(CWindowGc& gc, const CFont& font, TInt lh) const
		{
		const TInt n = MenuCount();
		const TRect panel(TPoint(8, Rect().iBr.iY - lh * (n + 1) - 12), TSize(Rect().Width() - 16, lh * n + 8));
		FpUi::PopupPanel(gc, panel);
		for (TInt i = 0; i < n; ++i)
			{
			const TRect row(TPoint(panel.iTl.iX + 4, panel.iTl.iY + 4 + i * lh), TSize(panel.Width() - 8, lh));
			if (i == iMenuSel)
				FpUi::Highlight(gc, row);
			FpUi::Text(gc, font, row, MenuItem(i), -1, i == iMenuSel ? FpUi::SelectedText() : FpUi::Text());
			}
		const TRect soft(TPoint(0, Rect().iBr.iY - lh), Rect().iBr);
		FpUi::Fill(gc, soft, FpUi::SoftBand());
		FpUi::Text(gc, font, soft, _L("Select"), -1, FpUi::Text());
		FpUi::Text(gc, font, soft, _L("Cancel"), 1, FpUi::Text());
		}

	RArray<TFileName> iFiles;
	TInt iSel;
	TInt iTop;
	TBool iViewing;
	TBool iLoading;
	TBool iScanning;			// the list is being made (CIdle, after the first draw)
	CIdle* iScanner;
	TFileName iPendingFile;		// a picture named before the list was made
	TBool iWallpaperPending;
	TBool iMessageInList;
	TMenuFor iMenu;
	TInt iMenuSel;
	CLoader* iLoader;
	CFbsBitmap* iBitmap;
	CFbsBitmap* iMask;
	TBuf<60> iMessage;
	};

void CLoader::StartL(RFs& aFs, const TDesC& aFile, const TSize& aFit)
	{
	Cancel();
	Release();
	iDecoder = CImageDecoder::FileNewL(aFs, aFile, CImageDecoder::EOptionAlwaysThread);
	const TFrameInfo& info = iDecoder->FrameInfo(0);
	TSize size = info.iOverallSizeInPixels;
	// a large picture (a camera's) is decoded at 1/2, 1/4 or 1/8 of its size, the least that still covers the
	// screen: memory and time
	TInt reduce = 0;
	while (reduce < 3 && size.iWidth / 2 >= aFit.iWidth && size.iHeight / 2 >= aFit.iHeight)
		{
		size.iWidth = (size.iWidth + 1) / 2;
		size.iHeight = (size.iHeight + 1) / 2;
		++reduce;
		}
	iBitmap = new (ELeave) CFbsBitmap;
	User::LeaveIfError(iBitmap->Create(size, EColor64K));
	if (info.iFlags & TFrameInfo::ETransparencyPossible)
		{
		iMask = new (ELeave) CFbsBitmap;
		User::LeaveIfError(iMask->Create(size, (info.iFlags & TFrameInfo::EAlphaChannel) ? EGray256 : EGray2));
		iDecoder->Convert(&iStatus, *iBitmap, *iMask);
		}
	else
		iDecoder->Convert(&iStatus, *iBitmap);
	SetActive();
	}

void CLoader::RunL()
	{
	const TInt err = iStatus.Int();
	delete iDecoder;
	iDecoder = NULL;
	if (err != KErrNone)
		{
		delete iBitmap;
		iBitmap = NULL;
		delete iMask;
		iMask = NULL;
		}
	iView.Loaded(err);
	}

class CGalleryAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CGalleryView;
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	// Files names the picture to show (the command line's document); Uikon's own version would put a default name
	// in its place. EFalse: no document for Uikon to open
	// as Notepad: ETrue for a file that is there, and Uikon passes it to the document's OpenFileL (below), which
	// shows it. EFalse made Uikon open a document of its own, which ended the Gallery at once (the phone)
	TBool ProcessCommandParametersL(TApaCommand /*aCommand*/, TFileName& aDocumentName, const TDesC8& /*aTail*/)
		{
		TEntry e;
		return aDocumentName.Length() && iCoeEnv->FsSession().Entry(aDocumentName, e) == KErrNone;
		}
	void OpenFileL(const TDesC& aFile)
		{
		if (iView)
			iView->OpenFileL(aFile);
		}
	void HandleCommandL(TInt /*aCommand*/)
		{
		Exit();		// the exit commands (End, a system shutdown)
		}
	~CGalleryAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
private:
	CGalleryView* iView;
	};

class CGalleryDoc : public CAknDocument
	{
public:
	CGalleryDoc(CAknApplication& a) : CAknDocument(a) {}
	CEikAppUi* CreateAppUiL() { iUi = new (ELeave) CGalleryAppUi; return iUi; }
	// the picture Files named: shown, no store
	CFileStore* OpenFileL(TBool /*aDoOpen*/, const TDesC& aFilename, RFs& /*aFs*/)
		{
		if (iUi)
			iUi->OpenFileL(aFilename);
		return NULL;
		}
	void OpenFileL(CFileStore*& aFileStore, RFile& aFile)
		{
		aFileStore = NULL;
		TFileName name;
		aFile.FullName(name);
		if (iUi)
			iUi->OpenFileL(name);
		}
private:
	CGalleryAppUi* iUi;
	};

class CGalleryApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidGallery; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CGalleryDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CGalleryApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
