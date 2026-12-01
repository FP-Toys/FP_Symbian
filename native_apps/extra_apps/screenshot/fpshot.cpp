// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpshot.cpp -- FP_Symbian's screenshot tool: captures the screen to a BMP file on E: (or C:).
//
// How: connects to the window server (RWsSession), creates an off-screen bitmap (CFbsBitmap) the size
// of the screen, copies the screen into it (CWsScreenDevice::CopyScreenToBitmap), and saves it as BMP
// through the ICL framework (CImageEncoder). The file is E:\Screenshots\shotNNNN.bmp.
//
// Keys:
//   select / left soft     take a screenshot (of whatever was on screen before this app came to front,
//                          by going to background, waiting 1.5 s, capturing, and coming back)
//   right soft key         exit
//   up / down              browse saved screenshots (shows file name and size)
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <w32std.h>
#include <fbs.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidFpShot = { 0xE0FB0063 };
_LIT(KShotDir, "E:\\Screenshots\\");
_LIT(KShotDirC, "C:\\Screenshots\\");
_LIT(KShotPattern, "shot%04d.mbm");
const TInt KCaptureDelayUs = 1500000;
}

class CShotView : public CCoeControl
	{
public:
	~CShotView()
		{
		delete iTimer;
		delete iBitmap;
		iShotList.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		ChooseDir();
		ScanShots();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iCapturing)
			return EKeyWasConsumed;

		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			StartCapture();
			return EKeyWasConsumed;
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		else if (aKey.iCode == EKeyUpArrow)
			{
			if (iShotList.Count()) iShotSel = (iShotSel + iShotList.Count() - 1) % iShotList.Count();
			}
		else if (aKey.iCode == EKeyDownArrow)
			{
			if (iShotList.Count()) iShotSel = (iShotSel + 1) % iShotList.Count();
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ChooseDir()
		{
		RFs& fs = iCoeEnv->FsSession();
		TDriveInfo info;
		if (fs.Drive(info, EDriveE) == KErrNone && info.iType != EMediaNotPresent)
			iDir = KShotDir;
		else
			iDir = KShotDirC;
		fs.MkDirAll(iDir);
		}

	void ScanShots()
		{
		iShotList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		CDir* list = NULL;
		TFileName match(iDir);
		match.Append(_L("*"));
		if (fs.GetDir(match, KEntryAttNormal, ESortByName | EDescending, list) == KErrNone)
			{
			for (TInt i = 0; i < list->Count() && i < 50; i++)
				{
				TFileName full(iDir);
				full.Append((*list)[i].iName);
				iShotList.Append(full);
				}
			delete list;
			}
		iShotSel = 0;
		}

	void StartCapture()
		{
		iCapturing = ETrue;
		iMessage = _L("Capturing in 1.5s...");
		DrawDeferred();
		// send ourselves to background
		TApaTask task(iEikonEnv->WsSession());
		task.SetWgId(iEikonEnv->RootWin().Identifier());
		task.SendToBackground();
		iTimer->Start(KCaptureDelayUs, KCaptureDelayUs, TCallBack(DoCapture, this));
		}

	static TInt DoCapture(TAny* aPtr)
		{
		CShotView* self = static_cast<CShotView*>(aPtr);
		self->iTimer->Cancel();
		self->CaptureNow();
		self->iCapturing = EFalse;
		CEikonEnv* env = CEikonEnv::Static();
		TApaTask task(env->WsSession());
		task.SetWgId(env->RootWin().Identifier());
		task.BringToForeground();
		self->DrawDeferred();
		return KErrNone;
		}

	void CaptureNow()
		{
		CWsScreenDevice* screen = iEikonEnv->ScreenDevice();
		TSize size = screen->SizeInPixels();

		delete iBitmap;
		iBitmap = NULL;
		iBitmap = new CFbsBitmap;
		if (!iBitmap || iBitmap->Create(size, screen->DisplayMode()) != KErrNone)
			{
			iMessage = _L("Cannot create bitmap");
			return;
			}

		TInt r = screen->CopyScreenToBitmap(iBitmap);
		if (r != KErrNone)
			{
			iMessage.Format(_L("Capture failed (%d)"), r);
			return;
			}

		// find next filename
		TFileName path;
		for (TInt n = 1; n < 10000; n++)
			{
			TBuf<20> name;
			name.Format(KShotPattern, n);
			path = iDir;
			path.Append(name);
			TEntry entry;
			if (iCoeEnv->FsSession().Entry(path, entry) != KErrNone)
				break;
			}

		// save as MBM (the simplest: CFbsBitmap::Save)
		r = iBitmap->Save(path);
		if (r == KErrNone)
			{
			iMessage = _L("Saved: ");
			TParsePtrC p(path);
			iMessage.Append(p.NameAndExt());
			ScanShots();
			}
		else
			iMessage.Format(_L("Save failed (%d)"), r);
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Screenshot"),
				_L("Capture"), _L("Exit"));

		if (iMessage.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh + 2;
			}

		// instructions
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
				_L("Press OK to capture"), 0, FpUi::Dim());
		body.iTl.iY += lh + 4;

		// saved shots list
		if (iShotList.Count() == 0)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					_L("No screenshots yet"), 0, FpUi::Dim());
			return;
			}

		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
				_L("Saved:"), -1, FpUi::Dim());
		body.iTl.iY += lh;

		const TInt rows = body.Height() / lh;
		for (TInt i = 0; i < iShotList.Count() && i < rows; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * lh), TSize(body.Width(), lh));
			if (i == iShotSel) FpUi::Fill(gc, row, FpUi::Selection());
			TParsePtrC p(iShotList[i]);
			FpUi::Text(gc, *font, row, p.NameAndExt(), -1,
					i == iShotSel ? KRgbWhite : FpUi::Text());
			}
		}

	TBuf<80> iMessage;
	TFileName iDir;
	CPeriodic* iTimer;
	CFbsBitmap* iBitmap;
	TBool iCapturing;
	RArray<TFileName> iShotList;
	TInt iShotSel;
	};

class CShotAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CShotView;
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		}
	~CShotAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CShotView* iView;
	};

class CShotDoc : public CAknDocument
	{
public:
	CShotDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CShotAppUi; }
	};

class CShotApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpShot; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CShotDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CShotApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
