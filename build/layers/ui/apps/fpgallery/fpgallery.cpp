// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpgallery.cpp -- "Gallery": the pictures on the memory card and on C:, and the home screen's wallpaper (2026-12-03,
// the user's request; it showed only .mbm files before and was not in the ROM).
//
// The list: every .jpg, .jpeg, .png, .gif, .bmp and .mbm under E:\ and C:\ (not \sys, \resource, \private or
// \fpjava), decoded with the ROM's image decoders (ICL: imageconversion, pngcodec, jpegcodec).
// The look (2026-12-09, the user: our applications should look and behave like S60's): an Avkon application with its
// own resource file (fpgallery.rss): the status pane (the title, and "3/12" in the navigation pane while a picture is
// shown), the soft keys from the CBA, one Avkon Options menu, notes for the messages, and the list an S60 list (two
// lines a row: the name, and the date and size, with a picture icon).
// Keys, the list:    up / down       a picture         select   view it
//                    left soft       Options: Open, Set as wallpaper, Default wallpaper, Refresh, Exit
//                    right soft      Exit
// Keys, a picture:   left / right    the previous / next picture
//                    select / left soft  Options: Next picture, Previous picture, Set as wallpaper, Exit
//                    right soft      Back to the list (a picture still opening is not waited for)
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
#include <aknlists.h>
#include <akntitle.h>
#include <aknnavi.h>
#include <aknnavide.h>
#include <aknnotewrappers.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <eikbtgpc.h>
#include <eikclbd.h>
#include <eiksbfrm.h>
#include <eikscrlb.h>
#include <eikfrlbd.h>
#include <badesca.h>
#include <AknIconArray.h>
#include <gulicon.h>
#include <AknsDrawUtils.h>
#include <AknsBasicBackgroundControlContext.h>
#include <AknsUtils.h>
#include <avkon.hrh>
#include <avkon.rsg>
#include <fpgallery.rsg>
#include "fpgallery.hrh"
#include "fpui.h"

namespace
{
const TUid KUidGallery = { 0xE0FB0069 };
const TInt KMaxImages = 500;
_LIT(KWallpaper, "C:\\Data\\fpwallpaper.mbm");
const TText* const KImageExts[] = { L".jpg", L".jpeg", L".png", L".gif", L".bmp", L".mbm" };
const TText* const KSkipDirs[] = { L"\\sys\\", L"\\resource\\", L"\\private\\", L"\\fpjava\\", L"\\system\\" };

// a picture in the list: its file, and what the list's second line shows
struct TPic
	{
	TFileName iName;
	TTime iTime;		// modified, UTC
	TInt iSize;
	};
}

class CGalleryView;

// opens one picture in the background, in three steps, none of which holds up the window (2026-12-08, the phone: a
// large picture from File manager showed a white screen and never came; the whole file was read in the window's
// thread before anything was drawn, and the card gives about 0.5 MB a second):
//   1. a JPEG's own small picture (EXIF), shown at once while the rest is read;
//   2. the file, up to KMaxInMemory, read into memory in pieces (RFile::Read with a TRequestStatus), the view showing
//      how much; a larger file, or no memory for it, is decoded from the file;
//   3. the decoder (its own thread), straight into a bitmap 1/2, 1/4 or 1/8 of the picture's size, the smallest one
//      that still covers the screen.
class CLoader : public CActive
	{
public:
	CLoader(CGalleryView& aView) : CActive(EPriorityStandard), iView(aView), iChunk(NULL, 0)
		{ CActiveScheduler::Add(this); }
	~CLoader() { Stop(); }
	void StartL(RFs& aFs, const TDesC& aFile, const TSize& aFit);
	void Stop() { Cancel(); Release(); }
	TInt Percent() const { return iState == ERead && iSize > 0 ? (TInt)((TInt64)iRead * 100 / iSize) : -1; }
	CFbsBitmap* TakeBitmap() { CFbsBitmap* b = iBitmap; iBitmap = NULL; return b; }
	CFbsBitmap* TakeMask() { CFbsBitmap* m = iMask; iMask = NULL; return m; }
private:
	enum TState { EIdle, EThumb, ERead, EDecode };
	void RunL();
	TInt RunError(TInt aError);
	void DoCancel();
	void Release();
	TBool StartThumb();
	TBool StartRead();
	void ReadNext();
	void StartDecodeL();
	void ConvertL();
	CGalleryView& iView;
	TState iState;
	RFs* iFs;
	TFileName iFile;
	TSize iFit;
	RFile iRFile;
	TBool iFileOpen;
	CImageDecoder* iDecoder;
	TUint8* iData;			// the file, read into memory (step 2)
	TInt iSize;
	TInt iRead;
	TPtr8 iChunk;			// the piece being read, at iData + iRead
	TPtrC8 iDataPtr;		// over iData, for the decoder
	CFbsBitmap* iBitmap;
	CFbsBitmap* iMask;
	};

class CGalleryView : public CCoeControl
	{
public:
	~CGalleryView()
		{
		delete iScanner;
		delete iStarter;
		delete iLoader;
		delete iBitmap;
		delete iShown;
		delete iList;
		delete iBg;
		delete iStrings;
		RemoveNavi();
		iFiles.Close();
		iFound.Close();
		iDirs.Close();
		iDepths.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPGALLERY_STRINGS);
		iBg = CAknsBasicBackgroundControlContext::NewL(KAknsIIDQsnBgAreaMain, aRect, EFalse);
		ConstructListL();
		SetRect(aRect);
		iLoader = new (ELeave) CLoader(*this);
		ActivateL();
		SetViewing(EFalse);
		// the list is searched for after the window is drawn (2026-12-03: the whole card was searched first, and the
		// Gallery opened on a white screen for a few seconds)
		// one folder at a time (2026-12-07, the phone: a picture opened from File manager took seconds to show, the
		// whole card was searched in one call before its decoded picture could be drawn, and no key was handled)
		iScanner = CIdle::NewL(CActive::EPriorityIdle);
		StartScan();
		}

	// a picture named on the command line (Files opens a picture with the Gallery): shown at once, and in the list
	void OpenFileL(const TDesC& aFile)
		{
		if (iScanning)
			iPendingFile = aFile;		// placed in the list once it is made (ScanLater)
		iSel = InsertFile(iFiles, aFile);
		RebuildListL();
		SetViewing(ETrue);
		// "Opening..." on the screen first, the decoder after it (this is called before the application's first draw)
		iLoading = ETrue;
		DrawNow();
		if (!iStarter)
			iStarter = CIdle::NewL(CActive::EPriorityIdle);
		iStarter->Cancel();
		iStarter->Start(TCallBack(StartLater, this));
		}

	// the loader's news: a JPEG's small picture, shown while the picture itself is read (the bitmaps are ours)
	void Preview(CFbsBitmap* aBitmap, CFbsBitmap* aMask)
		{
		MakeShown(aBitmap, aMask, ETrue);
		delete aBitmap;
		delete aMask;
		DrawDeferred();
		}
	// how much of the file is read
	void Progress()
		{
		DrawDeferred();
		}

	// the loader's result
	void Loaded(TInt aErr)
		{
		delete iBitmap;
		iBitmap = NULL;
		iLoading = EFalse;
		if (aErr == KErrNone)
			{
			// the decoded bitmap (about the screen's size, for the wallpaper) and the one drawn, made once
			iBitmap = iLoader->TakeBitmap();
			CFbsBitmap* mask = iLoader->TakeMask();
			MakeShown(iBitmap, mask, EFalse);
			delete mask;
			}
		else
			{
			TBuf<80> m;
			if (aErr == KErrNoMemory)
				m.Copy(Str(EFpGalStrNoMemory).Left(m.MaxLength()));
			else
				Format(m, EFpGalStrCannotOpen, aErr);
			Note(m, EFalse);
			}
		ResumeScan();
		if (iWallpaperPending)
			{
			iWallpaperPending = EFalse;
			SetWallpaper();
			}
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (!iViewing)
			{
			if (aType == EEventKey && FpUi::IsSelect(aKey.iCode))
				{
				OpenCurrentL();
				return EKeyWasConsumed;
				}
			return iList->OfferKeyEventL(aKey, aType);
			}
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyRightArrow)
			StepL(1);
		else if (aKey.iCode == EKeyLeftArrow)
			StepL(-1);
		else if (FpUi::IsSelect(aKey.iCode))
			iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
		else
			return EKeyWasNotConsumed;
		return EKeyWasConsumed;
		}

	// ---- commands: the Options menu and the soft keys (CGalleryAppUi::HandleCommandL) ----
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EAknSoftkeyBack:
			CloseView();
			break;
		case EFpGalCmdOpen:
			OpenCurrentL();
			break;
		case EFpGalCmdNext:
			StepL(1);
			break;
		case EFpGalCmdPrevious:
			StepL(-1);
			break;
		case EFpGalCmdWallpaper:
			if (!iViewing)
				{
				// from the list: the picture is opened, and set when it is there
				iWallpaperPending = ETrue;
				OpenCurrentL();
				}
			else if (iLoading)
				iWallpaperPending = ETrue;
			else
				SetWallpaper();
			break;
		case EFpGalCmdDefaultWallpaper:
			{
			const TInt r = iCoeEnv->FsSession().Delete(KWallpaper);
			Note(Str(r == KErrNone || r == KErrNotFound ? EFpGalStrDefaultBack : EFpGalStrNotChanged),
				r == KErrNone || r == KErrNotFound);
			}
			break;
		case EFpGalCmdRefresh:
			if (!iScanning)		// the first search is still going: its list comes anyway
				StartScan();
			break;
		default:
			break;
			}
		}

	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId != R_FPGALLERY_MENU)
			return;
		const TBool any = iFiles.Count() > 0;
		aPane->SetItemDimmed(EFpGalCmdOpen, iViewing || !any);
		aPane->SetItemDimmed(EFpGalCmdNext, !iViewing || iSel + 1 >= iFiles.Count());
		aPane->SetItemDimmed(EFpGalCmdPrevious, !iViewing || iSel <= 0);
		aPane->SetItemDimmed(EFpGalCmdWallpaper, !any || (iViewing && !iLoading && !iBitmap));
		aPane->SetItemDimmed(EFpGalCmdDefaultWallpaper, iViewing);
		aPane->SetItemDimmed(EFpGalCmdRefresh, iViewing);
		}

	TTypeUid::Ptr MopSupplyObject(TTypeUid aId)
		{
		if (aId.iUid == MAknsControlContext::ETypeId && iBg)
			return MAknsControlContext::SupplyMopObject(aId, iBg);
		return CCoeControl::MopSupplyObject(aId);
		}

private:
	// ---- CCoeControl ----
	TInt CountComponentControls() const { return iList ? 1 : 0; }
	CCoeControl* ComponentControl(TInt) const { return iList; }

	void SizeChanged()
		{
		if (iBg)
			iBg->SetRect(Rect());
		if (iList)
			iList->SetRect(Rect());
		}

	// ---- the list: an S60 list, two lines a row (the name; the date and the size), a picture icon ----
	void ConstructListL()
		{
		iList = new (ELeave) CAknDoubleGraphicStyleListBox;
		iList->SetContainerWindowL(*this);
		iList->ConstructL(this, EAknListBoxSelectionList);
		iList->CreateScrollBarFrameL(ETrue);
		iList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		CAknIconArray* icons = new (ELeave) CAknIconArray(1);
		CleanupStack::PushL(icons);
		TRAPD(err, icons->AppendL(PictureIconL()));
		if (err != KErrNone)
			RDebug::Printf("fpgallery: the list's icon not made (%d)", err);
		iListIcon = icons->Count() > 0;
		iList->ItemDrawer()->ColumnData()->SetIconArray(icons);
		CleanupStack::Pop(icons);
		}

	// the rows' icon, drawn here (Avkon's own picture icons are SVG, which this build does not draw): a landscape, a
	// hill and a sun under a sky, in a frame; opaque, on the list's white
	static CGulIcon* PictureIconL()
		{
		const TSize size(22, 22);
		CFbsBitmap* bitmap = new (ELeave) CFbsBitmap;
		CleanupStack::PushL(bitmap);
		User::LeaveIfError(bitmap->Create(size, EColor64K));
		CFbsBitmapDevice* dev = CFbsBitmapDevice::NewL(bitmap);
		CleanupStack::PushL(dev);
		CFbsBitGc* gc = NULL;
		User::LeaveIfError(dev->CreateContext(gc));
		CleanupStack::PushL(gc);
		gc->SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc->SetBrushColor(KRgbWhite);
		gc->Clear();
		const TRect frame(TPoint(1, 3), TSize(20, 16));
		gc->SetPenStyle(CGraphicsContext::ENullPen);
		gc->SetBrushColor(TRgb(0x8C, 0xC4, 0xF0));
		gc->DrawRect(frame);
		gc->SetClippingRect(frame);
		gc->SetBrushColor(TRgb(0xF5, 0xC5, 0x30));
		gc->DrawEllipse(TRect(TPoint(13, 5), TSize(5, 5)));
		gc->SetBrushColor(TRgb(0x3C, 0x9A, 0x40));
		gc->DrawEllipse(TRect(TPoint(-4, 11), TSize(20, 14)));
		gc->SetBrushColor(TRgb(0x2E, 0x7D, 0x32));
		gc->DrawEllipse(TRect(TPoint(8, 13), TSize(18, 12)));
		gc->CancelClippingRect();
		gc->SetBrushStyle(CGraphicsContext::ENullBrush);
		gc->SetPenStyle(CGraphicsContext::ESolidPen);
		gc->SetPenColor(TRgb(0x4A, 0x5A, 0x70));
		gc->DrawRect(frame);
		CleanupStack::PopAndDestroy(2, dev);	// gc, dev
		CGulIcon* icon = CGulIcon::NewL(bitmap);
		CleanupStack::Pop(bitmap);		// the icon's
		return icon;
		}

	// the list's rows from iFiles
	void RebuildListL()
		{
		CDesCArray* items = static_cast<CDesCArray*>(iList->Model()->ItemTextArray());
		items->Reset();
		const TTimeIntervalSeconds offset = User::UTCOffset();
		for (TInt i = 0; i < iFiles.Count(); ++i)
			{
			const TPic& pic = iFiles[i];
			TBuf<KMaxFileName + 64> row;
			if (iListIcon)
				row.Append('0');
			row.Append('\t');
			row.Append(TParsePtrC(pic.iName).NameAndExt().Left(KMaxFileName));
			row.Append('\t');
			// the second line: the date (the locale's order) and the size
			if (pic.iTime.Int64() != 0)
				{
				TTime local(pic.iTime);
				local += offset;
				TBuf<24> date;
				TRAP_IGNORE(local.FormatL(date, _L("%/0%1%/1%2%/2%3%/3")));
				row.Append(date);
				row.Append(_L("  "));
				}
			TBuf<24> size;
			Format(size, EFpGalStrKb, Max(1, (pic.iSize + 1023) / 1024));
			row.Append(size);
			items->AppendL(row);
			}
		iList->HandleItemRemovalL();
		iList->HandleItemAdditionL();
		if (iFiles.Count())
			iList->SetCurrentItemIndex(Min(Max(iSel, 0), iFiles.Count() - 1));
		iList->View()->SetListEmptyTextL(Str(iScanning ? EFpGalStrSearching : EFpGalStrNoPictures));
		iList->DrawDeferred();
		}

	// aFile's place in aList, added at the top when it is not there
	TInt InsertFile(RArray<TPic>& aList, const TDesC& aFile)
		{
		for (TInt i = 0; i < aList.Count(); ++i)
			if (aList[i].iName.CompareF(aFile) == 0)
				return i;
		TPic pic;
		pic.iName = aFile.Left(pic.iName.MaxLength());
		TEntry e;
		if (iCoeEnv->FsSession().Entry(aFile, e) == KErrNone)
			{
			pic.iTime = e.iModified;
			pic.iSize = e.iSize;
			}
		else
			{
			pic.iTime = TTime(TInt64(0));
			pic.iSize = 0;
			}
		aList.Insert(pic, 0);
		return 0;
		}

	// ---- the screens: the list, or a picture ----
	void SetViewing(TBool aViewing)
		{
		iViewing = aViewing;
		iList->MakeVisible(!aViewing);
		iList->SetFocus(!aViewing);
		// the list's scroll bar is a window of its own: hidden with it
		TRAP_IGNORE(iList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff,
				aViewing ? CEikScrollBarFrame::EOff : CEikScrollBarFrame::EAuto));
		if (CEikScrollBar* bar = iList->ScrollBarFrame()->VerticalScrollBar())
			bar->MakeVisible(!aViewing);
		TRAP_IGNORE(UpdateTitleL(); UpdateCbaL());
		UpdateNavi();
		DrawDeferred();
		}

	// the title: the Gallery, or the picture's name
	void UpdateTitleL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp)
			return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		if (iViewing && iSel < iFiles.Count())
			title->SetTextL(TParsePtrC(iFiles[iSel].iName).Name());
		else
			title->SetTextL(Str(EFpGalStrTitle));
		}

	// the navigation pane: "3/12" while a picture is shown, as S60's image viewer has
	void UpdateNavi()
		{
		RemoveNavi();
		if (!iViewing || iSel >= iFiles.Count())
			return;
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp)
			return;
		TRAPD(err,
			CAknNavigationControlContainer* navi = static_cast<CAknNavigationControlContainer*>(
					sp->ControlL(TUid::Uid(EEikStatusPaneUidNavi)));
			TBuf<24> t;
			t.Format(_L("%d/%d"), iSel + 1, iFiles.Count());
			iNaviLabel = navi->CreateNavigationLabelL(t);
			navi->PushL(*iNaviLabel);
			iNavi = navi);
		if (err != KErrNone)
			{
			delete iNaviLabel;
			iNaviLabel = NULL;
			iNavi = NULL;
			}
		}

	void RemoveNavi()
		{
		if (iNavi && iNaviLabel)
			iNavi->Pop(iNaviLabel);
		delete iNaviLabel;
		iNaviLabel = NULL;
		iNavi = NULL;
		}

	// Options/Exit on the list, Options/Back with a picture
	void UpdateCbaL()
		{
		CEikButtonGroupContainer* cba = static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->Cba();
		if (!cba)
			return;
		const TInt id = iViewing ? R_AVKON_SOFTKEYS_OPTIONS_BACK : R_AVKON_SOFTKEYS_OPTIONS_EXIT;
		if (id == iCbaId)
			return;
		iCbaId = id;
		cba->SetCommandSetL(id);
		cba->DrawDeferred();
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// a string of r_fpgallery_strings with its %N filled in
	void Format(TDes& aOut, TInt aString, TInt aNumber) const
		{
		aOut.Copy(Str(aString).Left(aOut.MaxLength()));
		const TInt at = aOut.Find(_L("%N"));
		if (at >= 0)
			{
			TBuf<12> n;
			n.AppendNum(aNumber);
			aOut.Delete(at, 2);
			if (aOut.Length() + n.Length() <= aOut.MaxLength())
				aOut.Insert(at, n);
			}
		}

	// Avkon's notes, which go by themselves: a confirmation (done) or information
	void Note(const TDesC& aText, TBool aDone)
		{
		TRAP_IGNORE(
			if (aDone)
				(new (ELeave) CAknConfirmationNote)->ExecuteLD(aText);
			else
				(new (ELeave) CAknInformationNote)->ExecuteLD(aText));
		}

	// ---- the pictures ----
	void OpenCurrentL()
		{
		const TInt at = iList->CurrentItemIndex();
		if (at < 0 || at >= iFiles.Count())
			{
			iWallpaperPending = EFalse;
			return;
			}
		iSel = at;
		SetViewing(ETrue);
		LoadL();
		}

	void StepL(TInt aBy)
		{
		const TInt to = iSel + aBy;
		if (!iViewing || to < 0 || to >= iFiles.Count())
			return;
		iSel = to;
		iWallpaperPending = EFalse;
		TRAP_IGNORE(UpdateTitleL());
		UpdateNavi();
		LoadL();
		DrawDeferred();
		}

	// the search, from the start: C:\ and E:\, one folder at a time (ScanLater)
	void StartScan()
		{
		iScanner->Cancel();
		iScanning = ETrue;
		iScanPaused = EFalse;
		iFound.Reset();
		iDirs.Reset();
		iDepths.Reset();
		iDirs.Append(TFileName(_L("C:\\")));
		iDepths.Append(6);
		iDirs.Append(TFileName(_L("E:\\")));
		iDepths.Append(6);
		if (!iViewing)
			{
			iFiles.Reset();
			TRAP_IGNORE(RebuildListL());
			}
		iScanner->Start(TCallBack(ScanLater, this));
		}

	static TInt ScanLater(TAny* aSelf)
		{
		CGalleryView* self = static_cast<CGalleryView*>(aSelf);
		if (self->iLoading)
			{
			// the picture on its way first: the search goes on when it is shown (ResumeScan)
			self->iScanPaused = ETrue;
			return EFalse;
			}
		const TInt last = self->iDirs.Count() - 1;
		if (last >= 0)
			{
			const TFileName dir(self->iDirs[last]);
			const TInt depth = self->iDepths[last];
			self->iDirs.Remove(last);
			self->iDepths.Remove(last);
			self->ScanDir(self->iCoeEnv->FsSession(), dir, depth);
			return ETrue;
			}
		// the list is made: in place of the one shown meanwhile
		self->iFiles.Reset();
		for (TInt i = 0; i < self->iFound.Count(); ++i)
			self->iFiles.Append(self->iFound[i]);
		self->iFound.Reset();
		self->iScanning = EFalse;
		// the cache an earlier version kept (2026-12-03, removed: the user did not want the space used)
		CFileMan* fm = NULL;
		TRAP_IGNORE(fm = CFileMan::NewL(self->iCoeEnv->FsSession()));
		if (fm)
			{
			fm->RmDir(_L("C:\\private\\E0FB0069\\cache\\"));
			delete fm;
			}
		// the picture shown (from Files, or opened meanwhile) keeps its place: it is not decoded again
		if (self->iPendingFile.Length() || self->iViewing)
			{
			TFileName shown(self->iPendingFile);
			if (!shown.Length() && self->iSel < self->iFiles.Count())
				shown = self->iFiles[self->iSel].iName;
			if (shown.Length())
				self->iSel = self->InsertFile(self->iFiles, shown);
			self->iPendingFile.Zero();
			}
		else
			self->iSel = 0;
		TRAP_IGNORE(self->RebuildListL());
		if (self->iViewing)
			self->UpdateNavi();
		return EFalse;
		}

	// the pictures in a folder into iFound; its folders onto iDirs, for ScanLater
	void ScanDir(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFound.Count() >= KMaxImages)
			return;
		for (TUint i = 0; i < sizeof(KSkipDirs) / sizeof(KSkipDirs[0]); ++i)
			if (aDir.FindF(TPtrC(KSkipDirs[i])) == 2)
				return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName | EDirsFirst, list) != KErrNone)
			return;
		TInt dirsAt = iDirs.Count();	// this folder's folders, in their order, before the others still to do
		for (TInt i = 0; i < list->Count() && iFound.Count() < KMaxImages; ++i)
			{
			const TEntry& e = (*list)[i];
			TPic pic;
			pic.iName = aDir;
			if (pic.iName.Length() + e.iName.Length() + 1 > pic.iName.MaxLength())
				continue;
			pic.iName.Append(e.iName);
			if (e.IsDir())
				{
				pic.iName.Append('\\');
				if (iDirs.Insert(pic.iName, dirsAt) == KErrNone && iDepths.Insert(aDepth - 1, dirsAt) != KErrNone)
					iDirs.Remove(dirsAt);
				}
			else
				{
				const TPtrC ext(TParsePtrC(pic.iName).Ext());
				for (TUint k = 0; k < sizeof(KImageExts) / sizeof(KImageExts[0]); ++k)
					if (ext.CompareF(TPtrC(KImageExts[k])) == 0 && pic.iName.CompareF(KWallpaper) != 0)
						{
						pic.iTime = e.iModified;
						pic.iSize = e.iSize;
						iFound.Append(pic);
						break;
						}
				}
			}
		delete list;
		}

	static TInt StartLater(TAny* aSelf)
		{
		CGalleryView* self = static_cast<CGalleryView*>(aSelf);
		TRAPD(err, self->LoadL());
		if (err != KErrNone)
			self->Loaded(err);
		return EFalse;
		}

	void ResumeScan()
		{
		if (iScanPaused && iScanner && !iScanner->IsActive())
			{
			iScanPaused = EFalse;
			iScanner->Start(TCallBack(ScanLater, this));
			}
		}

	// the picture to draw: aBitmap fitted to the view, on black (its mask applied), centred by Draw. A small picture
	// is not enlarged, unless aEnlarge (a JPEG's small preview)
	void MakeShown(const CFbsBitmap* aBitmap, const CFbsBitmap* aMask, TBool aEnlarge)
		{
		delete iShown;
		iShown = NULL;
		if (!aBitmap)
			return;
		TRAPD(err, MakeShownL(*aBitmap, aMask, aEnlarge));
		if (err != KErrNone)
			{
			delete iShown;
			iShown = NULL;
			}
		}

	void MakeShownL(const CFbsBitmap& aBitmap, const CFbsBitmap* aMask, TBool aEnlarge)
		{
		const TSize img = aBitmap.SizeInPixels();
		const TSize scr = Rect().Size();
		if (img.iWidth <= 0 || img.iHeight <= 0)
			return;
		TInt w = img.iWidth, h = img.iHeight;
		if (aEnlarge || w > scr.iWidth || h > scr.iHeight)
			{
			if (w * scr.iHeight > h * scr.iWidth)
				{
				h = Max(1, h * scr.iWidth / w);
				w = scr.iWidth;
				}
			else
				{
				w = Max(1, w * scr.iHeight / h);
				h = scr.iHeight;
				}
			}
		CFbsBitmap* shown = new (ELeave) CFbsBitmap;
		CleanupStack::PushL(shown);
		User::LeaveIfError(shown->Create(TSize(w, h), EColor64K));
		CFbsBitmapDevice* dev = CFbsBitmapDevice::NewL(shown);
		CleanupStack::PushL(dev);
		CFbsBitGc* gc = NULL;
		User::LeaveIfError(dev->CreateContext(gc));
		gc->SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc->SetBrushColor(KRgbBlack);
		gc->Clear();
		const TRect to(TSize(w, h));
		if (aMask)
			gc->DrawBitmapMasked(to, &aBitmap, TRect(img), aMask, EFalse);
		else if (img == to.Size())
			gc->BitBlt(TPoint(0, 0), &aBitmap);
		else
			gc->DrawBitmap(to, &aBitmap);
		delete gc;
		CleanupStack::PopAndDestroy(dev);
		CleanupStack::Pop(shown);
		iShown = shown;
		}

	void LoadL()
		{
		if (iSel >= iFiles.Count())
			return;
		if (iStarter)
			iStarter->Cancel();
		iLoader->Stop();
		delete iShown;		// not the last picture while this one opens
		iShown = NULL;
		delete iBitmap;
		iBitmap = NULL;
		iLoading = ETrue;
		// decoded to cover the whole screen (the wallpaper's size), not only the view
		TRAPD(err, iLoader->StartL(iCoeEnv->FsSession(), iFiles[iSel].iName, iCoeEnv->ScreenDevice()->SizeInPixels()));
		if (err != KErrNone)
			Loaded(err);
		}

	void CloseView()
		{
		iWallpaperPending = EFalse;
		if (iStarter)
			iStarter->Cancel();
		iLoader->Stop();		// Back while a picture opens: it is not waited for
		iLoading = EFalse;
		delete iBitmap;
		iBitmap = NULL;
		delete iShown;
		iShown = NULL;
		if (iSel < iFiles.Count())
			iList->SetCurrentItemIndex(iSel);
		SetViewing(EFalse);
		ResumeScan();
		}

	// the shown picture, scaled to cover the screen (cut at the sides or at the top and bottom), as the wallpaper
	void SetWallpaper()
		{
		TRAPD(err, SetWallpaperL());
		RDebug::Printf("fpgallery: wallpaper -> %d", err);
		Note(Str(err == KErrNone ? EFpGalStrWallpaperSet : EFpGalStrWallpaperNotSet), err == KErrNone);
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

	// ---- drawing: a picture on black (the list draws itself) ----
	void Draw(const TRect& aRect) const
		{
		CWindowGc& gc = SystemGc();
		if (!iViewing)
			{
			if (!AknsDrawUtils::Background(AknsUtils::SkinInstance(), iBg, this, gc, aRect))
				FpUi::Fill(gc, aRect, KRgbWhite);
			return;
			}
		FpUi::Fill(gc, Rect(), KRgbBlack);
		if (iShown)
			{
			// made once (MakeShown): the whole picture, fitted and centred
			const TSize img = iShown->SizeInPixels();
			const TSize scr = Rect().Size();
			gc.BitBlt(Rect().iTl + TPoint((scr.iWidth - img.iWidth) / 2, (scr.iHeight - img.iHeight) / 2), iShown);
			}
		if (!iLoading)
			return;
		// "Opening..." and how much is read: in the middle, or on a band at the bottom over the small preview
		TBuf<40> opening(Str(EFpGalStrOpening).Left(32));
		const TInt percent = iLoader->Percent();
		if (percent >= 0)
			opening.AppendFormat(_L(" %d%%"), percent);
		const CFont& font = *iEikonEnv->NormalFont();
		if (!iShown)
			FpUi::Text(gc, font, Rect(), opening, 0, TRgb(0xF2, 0xF6, 0xFB));
		else
			{
			const TInt lh = FpUi::LineHeight(font);
			const TRect band(TPoint(Rect().iTl.iX, Rect().iBr.iY - lh), Rect().iBr);
			FpUi::Fill(gc, band, TRgb(0x10, 0x18, 0x28));
			FpUi::Text(gc, font, band, opening, 0, TRgb(0xF2, 0xF6, 0xFB));
			}
		}

	RArray<TPic> iFiles;
	RArray<TPic> iFound;		// the list being made (ScanLater), and the folders still to search, with their depth
	RArray<TFileName> iDirs;
	RArray<TInt> iDepths;
	CAknDoubleGraphicStyleListBox* iList;
	TBool iListIcon;			// the rows' icon made
	CAknsBasicBackgroundControlContext* iBg;
	CDesCArray* iStrings;		// r_fpgallery_strings (TFpGalleryString)
	CAknNavigationControlContainer* iNavi;
	CAknNavigationDecorator* iNaviLabel;	// "3/12", while a picture is shown
	TInt iCbaId;				// the soft keys shown (UpdateCbaL)
	TInt iSel;					// the picture shown
	TBool iViewing;
	TBool iLoading;
	TBool iScanning;			// the list is being made (CIdle, after the first draw)
	CIdle* iScanner;
	TBool iScanPaused;			// stopped while a picture opens (ScanLater, ResumeScan)
	CIdle* iStarter;			// a picture from the command line, opened after the first draw (OpenFileL)
	TFileName iPendingFile;		// a picture named before the list was made
	TBool iWallpaperPending;
	CLoader* iLoader;
	CFbsBitmap* iBitmap;		// the picture as decoded, about the screen's size: for the wallpaper
	CFbsBitmap* iShown;			// the picture as drawn (MakeShown)
	};

namespace
{
// the file is read into memory up to this size (the heap's limit is 8 MB, fpgallery.mmp); a larger one is decoded
// from the file, a piece at a time
const TInt KMaxInMemory = 4 * 1024 * 1024;
const TInt KReadPiece = 256 * 1024;		// about half a second from the card: the view shows how much is read
// its own thread (the window is drawn meanwhile), and no dithering (the error diffuser is slow, and the screen is
// EColor64K like the bitmap)
const CImageDecoder::TOptions KDecodeOptions =
	(CImageDecoder::TOptions)(CImageDecoder::EOptionAlwaysThread | CImageDecoder::EOptionNoDither);
}

void CLoader::Release()
	{
	delete iDecoder;
	iDecoder = NULL;
	delete iBitmap;
	iBitmap = NULL;
	delete iMask;
	iMask = NULL;
	if (iFileOpen)
		{
		iRFile.Close();
		iFileOpen = EFalse;
		}
	User::Free(iData);
	iData = NULL;
	iDataPtr.Set(KNullDesC8);
	iState = EIdle;
	}

void CLoader::DoCancel()
	{
	if (iState == ERead)
		iRFile.ReadCancel(iStatus);
	else if (iDecoder)
		iDecoder->Cancel();
	}

void CLoader::StartL(RFs& aFs, const TDesC& aFile, const TSize& aFit)
	{
	Stop();
	iFs = &aFs;
	iFile = aFile;
	iFit = aFit;
	const TPtrC ext(TParsePtrC(aFile).Ext());
	if ((ext.CompareF(_L(".jpg")) == 0 || ext.CompareF(_L(".jpeg")) == 0) && StartThumb())
		return;
	if (!StartRead())
		StartDecodeL();
	}

// step 1: a camera's JPEG carries a small copy of itself (EXIF, about 160x120) in its first few KB
TBool CLoader::StartThumb()
	{
	iState = EThumb;
	TRAPD(err,
		iDecoder = CImageDecoder::FileNewL(*iFs, iFile, KDecodeOptions);
		iDecoder->SetImageTypeL(CImageDecoder::EImageTypeThumbnail);
		ConvertL());
	if (err == KErrNone)
		return ETrue;
	Release();		// no small picture (KErrNotFound): on to the picture itself
	return EFalse;
	}

// step 2: ETrue when the first piece is on its way; EFalse: decoded from the file
TBool CLoader::StartRead()
	{
	iSize = 0;
	iRead = 0;
	TEntry entry;
	if (iFs->Entry(iFile, entry) != KErrNone || entry.iSize <= 0 || entry.iSize > KMaxInMemory)
		return EFalse;
	// User::Alloc, not HBufC8::New, which crashed (KERN-EXEC 3) when the heap had no room (2026-12-08, the phone)
	iData = static_cast<TUint8*>(User::Alloc(entry.iSize));
	if (iData && iRFile.Open(*iFs, iFile, EFileRead | EFileShareReadersOrWriters) == KErrNone)
		{
		iFileOpen = ETrue;
		iSize = entry.iSize;
		iState = ERead;
		ReadNext();
		return ETrue;
		}
	User::Free(iData);
	iData = NULL;
	return EFalse;
	}

void CLoader::ReadNext()
	{
	const TInt n = Min(KReadPiece, iSize - iRead);
	iChunk.Set(iData + iRead, 0, n);
	iRFile.Read(iChunk, n, iStatus);
	SetActive();
	}

// step 3
void CLoader::StartDecodeL()
	{
	iState = EDecode;
	if (iData)
		iDecoder = CImageDecoder::DataNewL(*iFs, iDataPtr, KDecodeOptions);
	else
		iDecoder = CImageDecoder::FileNewL(*iFs, iFile, KDecodeOptions);
	ConvertL();
	}

// the decoder's frame into a bitmap of the least size that still covers iFit: the decoder's own reduction (1/2, 1/4,
// 1/8; a JPEG's is done in its IDCT, the others' as the rows are written), never a full-size bitmap
void CLoader::ConvertL()
	{
	const TFrameInfo& info = iDecoder->FrameInfo(0);
	const TSize full = info.iOverallSizeInPixels;
	if (full.iWidth <= 0 || full.iHeight <= 0)
		User::Leave(KErrCorrupt);
	TSize size = full;
	for (TInt r = 1; r <= 3; ++r)
		{
		TSize s;
		if (iDecoder->ReducedSize(full, r, s) != KErrNone || s.iWidth < iFit.iWidth || s.iHeight < iFit.iHeight)
			break;
		size = s;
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
	switch (iState)
		{
	case EThumb:
		delete iDecoder;
		iDecoder = NULL;
		if (err == KErrNone)
			{
			CFbsBitmap* bitmap = TakeBitmap();
			iView.Preview(bitmap, TakeMask());		// the view's now
			}
		delete iBitmap;
		iBitmap = NULL;
		delete iMask;
		iMask = NULL;
		if (!StartRead())
			StartDecodeL();
		break;
	case ERead:
		if (err == KErrNone && iChunk.Length() > 0)
			{
			iRead += iChunk.Length();
			if (iRead < iSize)
				{
				ReadNext();
				iView.Progress();
				return;
				}
			}
		iRFile.Close();
		iFileOpen = EFalse;
		if (iRead == iSize)
			iDataPtr.Set(iData, iSize);
		else
			{
			User::Free(iData);		// a read failed: from the file
			iData = NULL;
			}
		iView.Progress();
		StartDecodeL();
		break;
	case EDecode:
		delete iDecoder;
		iDecoder = NULL;
		User::Free(iData);
		iData = NULL;
		iDataPtr.Set(KNullDesC8);
		iState = EIdle;
		if (err != KErrNone)
			{
			delete iBitmap;
			iBitmap = NULL;
			delete iMask;
			iMask = NULL;
			}
		iView.Loaded(err);
		break;
	default:
		break;
		}
	}

// a decoder that could not be made or started (StartDecodeL in RunL): the message, not a panic
TInt CLoader::RunError(TInt aError)
	{
	Release();
	iView.Loaded(aError);
	return KErrNone;
	}

class CGalleryAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		// an S60 application (2026-12-09): its resource file (fpgallery.rss), the skin, the status pane and the CBA
		BaseConstructL(EAknEnableSkin);
		iView = new (ELeave) CGalleryView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		}
	// Files names the picture to show (the command line's document); Uikon's own version would put a default name
	// in its place.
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
	// Exit (the list's right soft key, Options > Exit) and the system's (End, a shutdown) close it; the rest is the
	// view's
	void HandleCommandL(TInt aCommand)
		{
		if (aCommand == EEikCmdExit || aCommand == EAknCmdExit || aCommand == EAknSoftkeyExit || !iView)
			Exit();
		else
			iView->CommandL(aCommand);
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView)
			iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
	void HandleResourceChangeL(TInt aType)
		{
		CAknAppUi::HandleResourceChangeL(aType);
		if (iView && aType == KEikDynamicLayoutVariantSwitch)
			iView->SetRect(ClientRect());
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
