// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpgallery.cpp -- Image gallery: browse and view .mbm images on the device.
//
// Keys:
//   up / down       navigate file list
//   select          view image full-screen
//   left / right    prev / next image in full-screen view
//   left soft       back (from view) / rescan (from list)
//   right soft      exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <fbs.h>
#include "fpui.h"

namespace
{
const TUid KUidGallery = { 0xE0FB0069 };
const TInt KMaxImages = 100;
}

class CGalleryView : public CCoeControl
	{
public:
	~CGalleryView()
		{
		delete iBitmap;
		iFiles.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iSel = 0;
		iTop = 0;
		iViewing = EFalse;
		ScanFiles();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{
			if (iViewing) { iViewing = EFalse; delete iBitmap; iBitmap = NULL; }
			else static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (iViewing)
			{
			if (aKey.iCode == EKeyDevice0 || FpUi::IsSelect(aKey.iCode))
				{ iViewing = EFalse; delete iBitmap; iBitmap = NULL; }
			else if (aKey.iCode == EKeyRightArrow)
				{ if (iSel + 1 < iFiles.Count()) { iSel++; LoadImage(); } }
			else if (aKey.iCode == EKeyLeftArrow)
				{ if (iSel > 0) { iSel--; LoadImage(); } }
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (aKey.iCode == EKeyUpArrow)
			{ if (iFiles.Count()) iSel = (iSel + iFiles.Count() - 1) % iFiles.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iFiles.Count()) iSel = (iSel + 1) % iFiles.Count(); }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			if (iFiles.Count())
				{
				LoadImage();
				iViewing = ETrue;
				}
			}
		else if (aKey.iCode == EKeyDevice0)
			ScanFiles();
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ScanFiles()
		{
		iFiles.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDir(fs, _L("E:\\"), 3);
		ScanDir(fs, _L("C:\\"), 2);
		iSel = 0;
		iTop = 0;
		}

	void ScanDir(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFiles.Count() >= KMaxImages) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFiles.Count() < KMaxImages; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDir(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				TPtrC ext = p.Ext();
				if (ext.CompareF(_L(".mbm")) == 0 || ext.CompareF(_L(".bmp")) == 0)
					iFiles.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	void LoadImage()
		{
		delete iBitmap;
		iBitmap = NULL;
		if (iSel >= iFiles.Count()) return;

		iBitmap = new CFbsBitmap;
		if (!iBitmap) return;

		TInt err = iBitmap->Load(iFiles[iSel]);
		if (err != KErrNone)
			{
			delete iBitmap;
			iBitmap = NULL;
			iMessage = _L("Cannot load");
			}
		else
			iMessage.Zero();
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		if (iViewing)
			{
			FpUi::Fill(gc, Rect(), FpUi::Background());
			if (iBitmap)
				{
				TSize imgSize = iBitmap->SizeInPixels();
				TSize scrSize = Rect().Size();
				// scale to fit
				TReal scaleW = (TReal)scrSize.iWidth / (TReal)imgSize.iWidth;
				TReal scaleH = (TReal)scrSize.iHeight / (TReal)imgSize.iHeight;
				TReal scale = scaleW < scaleH ? scaleW : scaleH;
				if (scale > 1.0) scale = 1.0;
				TInt dw = (TInt)(imgSize.iWidth * scale);
				TInt dh = (TInt)(imgSize.iHeight * scale);
				TInt dx = (scrSize.iWidth - dw) / 2;
				TInt dy = (scrSize.iHeight - dh) / 2;
				gc.DrawBitmap(TRect(dx, dy, dx + dw, dy + dh), iBitmap);
				}
			else if (iMessage.Length())
				FpUi::Text(gc, *font, Rect(), iMessage, 0, TRgb(0xE0, 0x40, 0x40));
			// file info at bottom
			if (iSel < iFiles.Count())
				{
				TRect info(TPoint(0, Rect().iBr.iY - lh), Rect().iBr);
				FpUi::Fill(gc, info, TRgb(0, 0, 0, 160));
				TParsePtrC p(iFiles[iSel]);
				TBuf<60> label;
				label.Format(_L("%d/%d "), iSel + 1, iFiles.Count());
				label.Append(p.NameAndExt().Left(40));
				FpUi::Text(gc, *font, info, label, 0, FpUi::Text());
				}
			return;
			}

		TBuf<30> title;
		title.Format(_L("Gallery (%d)"), iFiles.Count());
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("Scan"), _L("Exit"));

		if (iFiles.Count() == 0)
			{
			FpUi::Text(gc, *font, body, _L("No images found"), 0, FpUi::Dim());
			return;
			}

		const TInt rows = body.Height() / lh;
		CGalleryView* self = const_cast<CGalleryView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iFiles.Count() && i < iTop + rows; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Fill(gc, row, FpUi::Selection());
			TParsePtrC p(iFiles[i]);
			FpUi::Text(gc, *font, row, p.NameAndExt(), -1, i == iSel ? KRgbWhite : FpUi::Text());
			}
		}

	RArray<TFileName> iFiles;
	TInt iSel;
	TInt iTop;
	TBool iViewing;
	CFbsBitmap* iBitmap;
	TBuf<40> iMessage;
	};

class CGalleryAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CGalleryView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CGalleryAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CGalleryView* iView;
	};
class CGalleryDoc : public CAknDocument { public: CGalleryDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CGalleryAppUi; } };
class CGalleryApp : public CAknApplication { TUid AppDllUid() const { return KUidGallery; } CApaDocument* CreateDocumentL() { return new (ELeave) CGalleryDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CGalleryApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
