// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppdf.cpp -- FP_Symbian's PDF reader: viewer for unencrypted PDF 1.x files.
//
// Features:
//   - Parses xref table and page tree for correct page ordering
//   - FlateDecode (RFC 1951 inflate) for compressed streams — built-in, no zlib needed
//   - Text extraction: Tj, TJ, ', " operators; literal and hex strings
//   - Word-wrap and scrolling display with page indicator
//   - File picker: scans E: and C: for .pdf files (recursive, 3 levels)
//   - Go-to-page by number
//   - Opens files from apparc (file browser) or built-in picker
//
// Since 2026-12-09 the engine is fppdfdoc.h: the file read a piece at a time (no size limit), cross-reference streams,
// object streams, the page tree, and the page's images (JPEG through ICL, Flate samples decoded here), shown in the
// text's flow at the screen's width. The text is laid out in display order, a Hebrew paragraph on the right.
//
// The look (2026-12-08, the user: Documents should look like S60): an Avkon application with its own resource file
// (fppdf.rss): the status pane's title (the file and the page), Options/Back, the Options menu, Avkon's list query for
// the file and number query for the page, notes for the errors; the page's text on the skin's background.
//
// Keys:
//   up / down / 2 / 8      scroll up / down
//   left / right / 4 / 6   previous / next page
//   select / left soft key  Options (Open, Next page, Previous page, Go to page, Exit)
//   right soft key          back (exit)
#include <apgwgnam.h>
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <akntitle.h>
#include <aknnotewrappers.h>
#include <aknquerydialog.h>
#include <aknlistquerydialog.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <badesca.h>
#include <barsread.h>
#include <AknsDrawUtils.h>
#include <AknsBasicBackgroundControlContext.h>
#include <AknsUtils.h>
#include <AknUtils.h>
#include <avkon.hrh>
#include <fppdf.rsg>
#include "fppdf.hrh"
#include <imageconversion.h>
#include <AknBidiTextUtils.h>
#include "fpui.h"
#include "fppdfdoc.h"

namespace
{
const TUid KUidFpPdf = { 0xE0FB0062 };
const TInt KMaxTextBuf = 48 * 1024;
const TInt KMaxFiles = 100;
const TInt KMargin = 6;
// a JPEG's data is read into memory for ICL; one larger than this is not shown (the heap's limit is 16 MB, fppdf.mmp)
const TInt KMaxJpeg = 6 * 1024 * 1024;
const TInt KMaxImageHeight = 2000;	// pixels on the screen
// ICL in its own thread (the window is drawn meanwhile), no dithering (the screen is EColor64K like the bitmap)
const CImageDecoder::TOptions KDecodeOptions =
	(CImageDecoder::TOptions)(CImageDecoder::EOptionAlwaysThread | CImageDecoder::EOptionNoDither);

using namespace FpPdf;

// a line of the page as laid out: text (in display order) or an image
struct TPdfLine
	{
	TInt iImage;		// -1: text
	TInt iY;
	TInt iH;
	TInt iAlign;		// -1 left, 1 right
	TPtrC iText;
	};

// does the paragraph read right to left: its first letter Hebrew (or Arabic); none: the device's language
TBool ParaRtl(const TDesC& aPara)
	{
	for (TInt i = 0; i < aPara.Length(); ++i)
		{
		const TUint c = aPara[i];
		if (c >= 0x0590 && c <= 0x08FF)
			return ETrue;
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c <= 0x24F) || (c >= 0x370 && c <= 0x52F))
			return EFalse;
		}
	return FpUi::Hebrew();
	}
} // namespace

class CPdfView;

// the page's images, one at a time, after the page is shown: a JPEG through ICL (asynchronous), samples here
class CImageLoader : public CActive
	{
public:
	CImageLoader(CPdfView& aView) : CActive(EPriorityLow), iView(aView) { CActiveScheduler::Add(this); }
	~CImageLoader() { Cancel(); Release(); }
	void Start(CPdfDoc* aDoc, RPointerArray<CPdfImage>* aImages)
		{
		Cancel();
		Release();
		iDoc = aDoc;
		iImages = aImages;
		Next();
		}
	void Stop() { Cancel(); Release(); iDoc = NULL; iImages = NULL; }
private:
	void Release()
		{
		delete iDecoder;
		iDecoder = NULL;
		User::Free(iData);
		iData = NULL;
		iCurrent = NULL;
		}
	// a step later (RunL): the view is drawn in between
	void Next()
		{
		iStep = EPick;
		TRequestStatus* s = &iStatus;
		iStatus = KRequestPending;
		SetActive();
		User::RequestComplete(s, KErrNone);
		}
	void DoCancel()
		{
		if (iDecoder)
			iDecoder->Cancel();
		}
	void RunL();
	TInt RunError(TInt /*aError*/)
		{
		if (iCurrent)
			{
			iCurrent->iState = CPdfImage::EFailed;
			delete iCurrent->iBitmap;
			iCurrent->iBitmap = NULL;
			}
		Release();
		Next();
		return KErrNone;
		}
	void StartJpegL(CPdfImage& aImage);
	enum TStep { EPick, EJpeg };
	CPdfView& iView;
	CPdfDoc* iDoc;
	RPointerArray<CPdfImage>* iImages;
	CPdfImage* iCurrent;
	CImageDecoder* iDecoder;
	TUint8* iData;
	TPtrC8 iDataPtr;
	TStep iStep;
	};

class CPdfView : public CCoeControl
	{
public:
	~CPdfView()
		{
		delete iLoader;
		iImages.ResetAndDestroy();
		delete iDoc;
		iLines.Close();
		iVisual.ResetAndDestroy();
		delete iText;
		delete iBg;
		delete iStrings;
		iFileList.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPPDF_STRINGS);
		iBg = CAknsBasicBackgroundControlContext::NewL(KAknsIIDQsnBgAreaMain, aRect, EFalse);
		iText = HBufC::NewL(KMaxTextBuf);
		iLoader = new (ELeave) CImageLoader(*this);
		SetRect(aRect);
		ActivateL();
		UpdateTitleL();
		}

	void OpenFileL(const TDesC& aPath)
		{
		iFilePath = aPath;
		iPage = 0;
		iScroll = 0;
		LoadFileL();
		if (iDoc)
			ShowPageContentL();
		else
			ClearPage();
		UpdateTitleL();
		DrawDeferred();
		if (iMessage.Length())
			{
			CAknInformationNote* note = new (ELeave) CAknInformationNote;
			note->ExecuteLD(iMessage);
			}
		}

	// the Options menu and the soft keys (CPdfAppUi::HandleCommandL)
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EFpPdfCmdOpen: PickFileL(); break;
		case EFpPdfCmdNext: ShowPageL(iPage + 1); break;
		case EFpPdfCmdPrevious: ShowPageL(iPage - 1); break;
		case EFpPdfCmdGoTo:
			{
			TInt page = iPage + 1;
			CAknNumberQueryDialog* dlg = CAknNumberQueryDialog::NewL(page);
			dlg->PrepareLC(R_FPPDF_PAGE_QUERY);
			dlg->SetMinimumAndMaximum(1, Max(1, PageCount()));
			if (dlg->RunLD())
				ShowPageL(page - 1);
			}
			break;
		default: break;
			}
		}

	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId != R_FPPDF_MENU) return;
		aPane->SetItemDimmed(EFpPdfCmdNext, iPage >= PageCount() - 1);
		aPane->SetItemDimmed(EFpPdfCmdPrevious, iPage <= 0 || !PageCount());
		aPane->SetItemDimmed(EFpPdfCmdGoTo, PageCount() < 2);
		}

	TTypeUid::Ptr MopSupplyObject(TTypeUid aId)
		{
		if (aId.iUid == MAknsControlContext::ETypeId && iBg)
			return MAknsControlContext::SupplyMopObject(aId, iBg);
		return CCoeControl::MopSupplyObject(aId);
		}

	void SizeChanged()
		{
		if (iBg) iBg->SetRect(Rect());
		if (iText && iText->Length())
			TRAP_IGNORE(LayoutL());
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		const TInt step = 3 * LineHeight();
		if (aKey.iCode == EKeyUpArrow || aKey.iCode == '2')
			iScroll = Max(0, iScroll - step);
		else if (aKey.iCode == EKeyDownArrow || aKey.iCode == '8')
			iScroll = Min(iScroll + step, MaxScroll());
		else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
			{
			ShowPageL(iPage + 1);
			return EKeyWasConsumed;
			}
		else if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
			{
			ShowPageL(iPage - 1);
			return EKeyWasConsumed;
			}
		else if (FpUi::IsSelect(aKey.iCode))
			{
			iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
			return EKeyWasConsumed;
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	// an image of the page decoded (CImageLoader)
	void ImageReady()	{ DrawDeferred(); }

	// the size an image is shown at: the body's width at most, never enlarged
	TSize ShownSize(const CPdfImage& aImage) const
		{
		const TInt maxW = Max(16, Rect().Width() - 2 * KMargin);
		TInt w = Min(aImage.iWidth, maxW);
		TInt h = (TInt)(((TInt64)aImage.iHeight * w) / aImage.iWidth);
		if (h > KMaxImageHeight)
			{
			w = Max(1, (TInt)(((TInt64)w * KMaxImageHeight) / h));
			h = KMaxImageHeight;
			}
		return TSize(Max(1, w), Max(1, h));
		}

private:
	TInt PageCount() const	{ return iDoc ? iDoc->PageCount() : 0; }

	const CFont* Font() const
		{
		const CFont* font = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
		return font ? font : iEikonEnv->NormalFont();
		}
	TInt LineHeight() const	{ return Font()->HeightInPixels() + 4; }
	TInt MaxScroll() const	{ return Max(0, iContentH - (Rect().Height() - 4)); }

	// ---- the file ----
	void LoadFileL()
		{
		iLoader->Stop();
		iImages.ResetAndDestroy();
		delete iDoc;
		iDoc = NULL;
		iMessage.Zero();
		// read a piece at a time (fppdfdoc.h): no limit on the file's size. Until 2026-12-09 the whole file was read
		// into one buffer, so files over 1 MB were refused ("File too big") to keep the 4 MB heap
		CPdfDoc* doc = NULL;
		TRAPD(err, doc = CPdfDoc::NewL(iCoeEnv->FsSession(), iFilePath));
		if (err != KErrNone)
			{
			RDebug::Printf("fppdf: cannot open (%d)", err);
			iMessage.Copy(Str(err == KErrNoMemory ? EFpPdfStrNoMemory : EFpPdfStrCannotOpen).Left(iMessage.MaxLength()));
			return;
			}
		switch (doc->Error())
			{
		case CPdfDoc::ENotPdf: iMessage.Copy(Str(EFpPdfStrNotPdf).Left(iMessage.MaxLength())); break;
		case CPdfDoc::EEncrypted: iMessage.Copy(Str(EFpPdfStrEncrypted).Left(iMessage.MaxLength())); break;
		case CPdfDoc::ENoPages: iMessage.Copy(Str(EFpPdfStrNoPages).Left(iMessage.MaxLength())); break;
		default:
			iDoc = doc;
			RDebug::Printf("fppdf: %d pages, %d bytes", doc->PageCount(), doc->File().Size());
			return;
			}
		delete doc;
		}

	void ClearPage()
		{
		iLoader->Stop();
		iImages.ResetAndDestroy();
		iText->Des().Zero();
		iLines.Reset();
		iVisual.ResetAndDestroy();
		iContentH = 0;
		}

	// the page's text and images: laid out, then the images decoded one after another
	void ShowPageContentL()
		{
		ClearPage();
		TPtr text = iText->Des();
		TRAPD(err, iDoc->PageL(iPage, text, iImages));
		if (err != KErrNone)
			RDebug::Printf("fppdf: page %d: %d", iPage + 1, err);
		TInt shown = 0;
		for (TInt i = 0; i < iImages.Count(); ++i)
			if (iImages[i]->iKind != CPdfImage::EUnsupported)
				++shown;
		RDebug::Printf("fppdf: page %d: %d characters, %d images (%d shown)", iPage + 1, text.Length(),
			iImages.Count(), shown);
		// no text and no image: the message, as the page's only paragraph
		TBool any = iImages.Count() > 0;
		for (TInt i = 0; i < text.Length() && !any; ++i)
			any = text[i] > ' ';
		if (!any)
			text.Copy(Str(EFpPdfStrNoText));
		LayoutL();
		iLoader->Start(iDoc, &iImages);
		}

	// the text wrapped to the screen's width, in display order (Hebrew right to left, on the right), and the images
	void LayoutL()
		{
		iLines.Reset();
		iVisual.ResetAndDestroy();
		const CFont* font = Font();
		const TInt lh = LineHeight();
		const TInt maxW = Max(16, Rect().Width() - 2 * KMargin);
		CArrayFixFlat<TPtrC>* wrapped = new (ELeave) CArrayFixFlat<TPtrC>(16);
		CleanupStack::PushL(wrapped);
		const TPtrC text(*iText);
		TInt y = 0;
		TInt pos = 0;
		while (pos <= text.Length())
			{
			TInt nl = text.Mid(pos).Locate('\n');
			const TPtrC para(nl == KErrNotFound ? text.Mid(pos) : text.Mid(pos, nl));
			pos += (nl == KErrNotFound ? para.Length() : nl) + 1;
			if (para.Length() >= 2 && para[0] == 0xFFFC)
				{
				const TInt idx = para[1] - 0xE000;
				if (idx >= 0 && idx < iImages.Count())
					{
					const TSize s = ShownSize(*iImages[idx]);
					TPdfLine line = { idx, y + 2, s.iHeight, 0, TPtrC() };
					iLines.AppendL(line);
					y += s.iHeight + 6;
					}
				continue;
				}
			if (!para.Length())
				{
				if (nl != KErrNotFound && y > 0)
					y += lh / 2;
				continue;
				}
			// a direction mark first (fppdftext.h, a line whose first letter is not of its direction): the
			// paragraph's direction, not shown
			TBool rtl;
			TPtrC body(para);
			if (para[0] == 0x200F || para[0] == 0x200E)
				{
				rtl = para[0] == 0x200F;
				body.Set(para.Mid(1));
				if (!body.Length())
					continue;
				}
			else
				rtl = ParaRtl(para);
			wrapped->Reset();
			HBufC* visual = AknBidiTextUtils::ConvertToVisualAndWrapToArrayL(body, maxW, *font, *wrapped,
				rtl ? AknBidiTextUtils::ERightToLeft : AknBidiTextUtils::ELeftToRight);
			CleanupStack::PushL(visual);
			iVisual.AppendL(visual);
			CleanupStack::Pop(visual);
			for (TInt i = 0; i < wrapped->Count(); ++i)
				{
				TPdfLine line = { -1, y, lh, rtl ? 1 : -1, (*wrapped)[i] };
				iLines.AppendL(line);
				y += lh;
				}
			}
		CleanupStack::PopAndDestroy(wrapped);
		iContentH = y;
		iScroll = Min(iScroll, MaxScroll());
		}

	// ---- file picker ----
	void ScanFilesL()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDirL(fs, _L("E:\\"), 4);
		ScanDirL(fs, _L("C:\\"), 4);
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
			if (full.Length() + e.iName.Length() + 1 > full.MaxLength())
				continue;
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDirL(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".pdf")) == 0)
					iFileList.AppendL(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	// the file: Avkon's list query of the .pdf files on E: and C: (3 folders deep)
	void PickFileL()
		{
		ScanFilesL();
		if (!iFileList.Count())
			{
			CAknInformationNote* note = new (ELeave) CAknInformationNote;
			note->ExecuteLD(Str(EFpPdfStrNoFiles));
			return;
			}
		// the dialog first (PrepareLC: on the cleanup stack, RunLD takes it off), then its list, which it owns
		TInt index = 0;
		CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&index);
		dlg->PrepareLC(R_FPPDF_PICK_QUERY);
		CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(8);
		dlg->SetItemTextArray(items);
		dlg->SetOwnershipType(ELbmOwnsItemArray);
		for (TInt i = 0; i < iFileList.Count(); i++)
			{
			TParsePtrC p(iFileList[i]);
			TBuf<64> name;
			name.Append(p.Drive());
			name.Append(' ');
			name.Append(p.Name().Left(56));
			items->AppendL(name);
			}
		const TInt ok = dlg->RunLD();
		if (ok && index >= 0 && index < iFileList.Count())
			OpenFileL(iFileList[index]);
		}

	void ShowPageL(TInt aPage)
		{
		if (aPage < 0 || aPage >= PageCount() || aPage == iPage) return;
		iPage = aPage;
		iScroll = 0;
		ShowPageContentL();
		UpdateTitleL();
		DrawDeferred();
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// the status pane's title: the file's name and the page, or the application's name
	void UpdateTitleL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		TBuf<80> t;
		if (iFilePath.Length())
			{
			t.Append(TParsePtrC(iFilePath).Name().Left(60));
			if (PageCount() > 0)
				t.AppendFormat(_L(" %d/%d"), iPage + 1, PageCount());
			}
		else
			t.Copy(Str(EFpPdfStrTitle).Left(t.MaxLength()));
		title->SetTextL(t);
		}

	// ---- drawing: the skin's background and text colour (as an S60 viewer) ----
	void Draw(const TRect& aRect) const
		{
		CWindowGc& gc = SystemGc();
		MAknsSkinInstance* skin = AknsUtils::SkinInstance();
		if (!AknsDrawUtils::Background(skin, iBg, this, gc, aRect))
			{
			gc.SetBrushColor(KRgbWhite);
			gc.Clear(aRect);
			}
		TRgb ink = KRgbBlack;
		AknsUtils::GetCachedColor(skin, ink, KAknsIIDQsnTextColors, EAknsCIQsnTextColorsCG6);
		// the layout's secondary font, as S60's viewers have for their text
		const CFont* font = Font();
		TRect body(Rect());
		body.Shrink(0, 2);

		if (!iLines.Count())
			{
			// FpUi::Text: in display order (Hebrew), centred
			const TInt lh = LineHeight();
			FpUi::Text(gc, *font, TRect(TPoint(body.iTl.iX, body.iTl.iY + (body.Height() - lh) / 2), TSize(body.Width(), lh)),
				Str(EFpPdfStrNoFile), 0, ink);
			return;
			}
		gc.UseFont(font);
		gc.SetPenColor(ink);
		for (TInt i = 0; i < iLines.Count(); ++i)
			{
			const TPdfLine& line = iLines[i];
			const TInt y = body.iTl.iY + line.iY - iScroll;
			if (y + line.iH <= body.iTl.iY)
				continue;
			if (y >= body.iBr.iY)
				break;
			if (line.iImage < 0)
				{
				const TInt w = font->TextWidthInPixels(line.iText);
				const TInt x = line.iAlign > 0 ? body.iBr.iX - KMargin - w : body.iTl.iX + KMargin;
				gc.DrawText(line.iText, TPoint(x, y + font->AscentInPixels()));
				continue;
				}
			const CPdfImage& img = *iImages[line.iImage];
			const TSize s = ShownSize(img);
			const TRect r(TPoint(body.iTl.iX + (body.Width() - s.iWidth) / 2, y), s);
			if (img.iBitmap && img.iState == CPdfImage::EShown)
				gc.DrawBitmap(r, img.iBitmap);
			else
				{
				// a frame with "Image" (being decoded) or "Image cannot be shown"
				gc.SetBrushStyle(CGraphicsContext::ENullBrush);
				gc.SetPenColor(FpUi::Mix(ink, KRgbWhite, 2, 3));
				gc.DrawRect(r);
				const TInt lh = LineHeight();
				const TInt ty = Max(r.iTl.iY, Min(r.iBr.iY - lh, body.iTl.iY + (body.Height() - lh) / 2));
				const TPtrC say(Str(img.iState == CPdfImage::EFailed || img.iKind == CPdfImage::EUnsupported
					? EFpPdfStrImageFailed : EFpPdfStrImage));
				gc.DiscardFont();
				FpUi::Text(gc, *font, TRect(TPoint(r.iTl.iX, ty), TSize(r.Width(), lh)), say, 0, ink);
				gc.UseFont(font);
				gc.SetPenColor(ink);
				}
			}
		gc.DiscardFont();
		}

	// state
	TFileName iFilePath;
	CPdfDoc* iDoc;
	HBufC* iText;			// the page's text (paragraphs by '\n', U+FFFC and an index for each image)
	RPointerArray<CPdfImage> iImages;
	RArray<TPdfLine> iLines;
	RPointerArray<HBufC> iVisual;	// the paragraphs in display order (iLines point into them)
	TInt iContentH;
	CImageLoader* iLoader;
	TInt iPage;
	TInt iScroll;			// pixels
	TBuf<80> iMessage;
	RArray<TFileName> iFileList;
	CAknsBasicBackgroundControlContext* iBg;
	CDesCArray* iStrings;	// r_fppdf_strings (TFpPdfString)
	};

void CImageLoader::RunL()
	{
	if (iStep == EJpeg)
		{
		const TInt err = iStatus.Int();
		if (iCurrent)
			{
			if (err == KErrNone)
				iCurrent->iState = CPdfImage::EShown;
			else
				{
				RDebug::Printf("fppdf: JPEG image %d: %d", iCurrent->iObj, err);
				iCurrent->iState = CPdfImage::EFailed;
				delete iCurrent->iBitmap;
				iCurrent->iBitmap = NULL;
				}
			}
		Release();
		iView.ImageReady();
		Next();
		return;
		}
	if (!iImages || !iDoc)
		return;
	CPdfImage* img = NULL;
	for (TInt i = 0; i < iImages->Count() && !img; ++i)
		{
		CPdfImage* c = (*iImages)[i];
		if (c->iState != CPdfImage::EPending)
			continue;
		if (c->iKind == CPdfImage::EUnsupported)
			{
			c->iState = CPdfImage::EFailed;
			continue;
			}
		img = c;
		}
	if (!img)
		{
		iView.ImageReady();
		return;
		}
	iCurrent = img;
	if (img->iKind == CPdfImage::EJpeg)
		{
		StartJpegL(*img);
		return;
		}
	// samples: decoded here, a row at a time, straight at the size shown
	const TSize s = iView.ShownSize(*img);
	img->iBitmap = new (ELeave) CFbsBitmap;
	User::LeaveIfError(img->iBitmap->Create(s, EColor64K));
	const TInt err = iDoc->DecodeSamples(*img);
	if (err == KErrNone)
		img->iState = CPdfImage::EShown;
	else
		{
		RDebug::Printf("fppdf: image %d: %d", img->iObj, err);
		img->iState = CPdfImage::EFailed;
		delete img->iBitmap;
		img->iBitmap = NULL;
		}
	iCurrent = NULL;
	iView.ImageReady();
	Next();
	}

// the JPEG's bytes into memory, and ICL's decoder at the least reduction (1/2, 1/4, 1/8) still as wide as shown
void CImageLoader::StartJpegL(CPdfImage& aImage)
	{
	TInt len = 0;
	if (aImage.iLength > KMaxJpeg || !(iData = iDoc->JpegData(aImage, len)))
		User::Leave(KErrNoMemory);
	iDataPtr.Set(iData, len);
	iDecoder = CImageDecoder::DataNewL(CCoeEnv::Static()->FsSession(), iDataPtr, KDecodeOptions);
	const TFrameInfo& info = iDecoder->FrameInfo(0);
	const TSize full = info.iOverallSizeInPixels;
	if (full.iWidth <= 0 || full.iHeight <= 0)
		User::Leave(KErrCorrupt);
	const TSize fit = iView.ShownSize(aImage);
	TSize size = full;
	for (TInt r = 1; r <= 3; ++r)
		{
		TSize s;
		if (iDecoder->ReducedSize(full, r, s) != KErrNone || s.iWidth < fit.iWidth || s.iHeight < fit.iHeight)
			break;
		size = s;
		}
	aImage.iBitmap = new (ELeave) CFbsBitmap;
	User::LeaveIfError(aImage.iBitmap->Create(size, EColor64K));
	iStep = EJpeg;
	iDecoder->Convert(&iStatus, *aImage.iBitmap);
	SetActive();
	}

class CPdfAppUi : public CAknAppUi
	{
	// hidden from the menu (its registration), but not from Active applications while it runs (2026-12-07): the
	// framework marks the window group hidden from the registration (CEikonEnv::UpdateTaskNameL, after ConstructL
	// too), and the list leaves hidden ones out. So again each time it comes to the front
	void ShowInTaskList()
		{
		CApaWindowGroupName* wgName = NULL;
		TRAPD(err, wgName = CApaWindowGroupName::NewL(iCoeEnv->WsSession(), iCoeEnv->RootWin().Identifier()));
		if (err == KErrNone)
			{
			if (wgName->Hidden())
				{
				wgName->SetHidden(EFalse);
				wgName->SetWindowGroupName(iCoeEnv->RootWin());
				}
			delete wgName;
			}
		}
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (aForeground)
			ShowInTaskList();
		}
public:
	void ConstructL()
		{
		BaseConstructL(EAknEnableSkin);
		ShowInTaskList();
		iView = new (ELeave) CPdfView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		if (iOpenDoc.Length())
			iView->OpenFileL(iOpenDoc);
		}
	~CPdfAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	// Back, Options > Exit and the system (EEikCmdExit) close it; the rest is the view's
	void HandleCommandL(TInt aCommand)
		{
		if (aCommand == EEikCmdExit || aCommand == EAknCmdExit || aCommand == EAknSoftkeyBack
				|| aCommand == EAknSoftkeyExit)
			Exit();
		else if (iView)
			iView->CommandL(aCommand);
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView) iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
	// called after ConstructL (CEikonEnv: PrepareToEditL, then this), so the view is there to open the file in
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{
		if (aDocumentName.Length())
			{
			iOpenDoc = aDocumentName;
			if (iView)
				iView->OpenFileL(iOpenDoc);
			}
		return EFalse;
		}
	CPdfView* iView;
	TFileName iOpenDoc;
	};

class CPdfAppDoc : public CAknDocument
	{
public:
	CPdfAppDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CPdfAppUi; }
	};

class CPdfApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpPdf; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CPdfAppDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CPdfApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
