// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpfiles.cpp -- FP_Symbian's file browser: the memory card's folders and files.
//
// The memory card is E: (the SD card driver, build/boards/ums9117). The internal memory is not shown (the user's rule,
// 2026-11-30). Without a card (the emulator has none) the browser shows C:, so that it can be tried.
//   Up / Down             move (the list scrolls)
//   Select / left soft    open: a folder is entered; a .sis package, or a Java .jar / .jad (2026-11-30), goes to the
//                         installer (fpinstall); another
//                         text file (.txt, .log, .ini ...) by the editor, fpedit (2026-11-30); another file by
//                         the application that registered its type (apparc), if any
//   right soft            back: the folder above; at the top, the browser closes
// Folders come first, then files, each by name; a file shows its size.
// A package: fpinstall runs with its name; the browser waits for it ("Installing...", keys ignored) and then shows the
// line it wrote to c:\fpinstall.txt ("Installed <name>: <n> files on E:", or why not).
#include <e32base.h>
#include <e32keys.h>
#include <e32debug.h>
#include <f32file.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <apgcli.h>
#include <apacmdln.h>
#include "fpui.h"

const TUid KUidFpFiles = { 0xE0FB0030 };
_LIT(KInstaller, "fpinstall.exe");
_LIT(KEditor, "fpedit.exe");
_LIT(KInstallResult, "c:\\fpinstall.txt");

class CFilesView;

// the installer's process: its end is waited for, then the view shows its result
class CInstallWatcher : public CActive
	{
public:
	CInstallWatcher(CFilesView& aView) : CActive(EPriorityStandard), iView(aView) { CActiveScheduler::Add(this); }
	~CInstallWatcher()
		{
		Cancel();
		iProcess.Close();
		}
	TInt Start(const TDesC& aPackage)
		{
		iProcess.Close();
		const TInt r = iProcess.Create(KInstaller, aPackage);
		if (r != KErrNone)
			return r;
		iProcess.Logon(iStatus);
		SetActive();
		iProcess.Resume();
		return KErrNone;
		}
private:
	void RunL();
	void DoCancel() { iProcess.LogonCancel(iStatus); }
	CFilesView& iView;
	RProcess iProcess;
	};

class CItem : public CBase
	{
public:
	~CItem() { delete iName; }
	HBufC* iName;
	TBool iDir;
	TInt iSize;
	};

class CFilesView : public CCoeControl
	{
public:
	~CFilesView()
		{
		delete iInstaller;
		iItems.ResetAndDestroy();
		}

	// the installer ended: its line, from c:\fpinstall.txt (UTF-16)
	void InstallDone(TInt aReason)
		{
		iInstalling = EFalse;
		iMessage.Zero();
		RFile f;
		if (f.Open(iCoeEnv->FsSession(), KInstallResult, EFileRead) == KErrNone)
			{
			TBuf8<2 * 120> raw;
			if (f.Read(raw) == KErrNone)
				{
				const TInt n = Min(raw.Length() / 2, iMessage.MaxLength());
				iMessage.SetLength(n);
				Mem::Copy(const_cast<TUint16*>(iMessage.Ptr()), raw.Ptr(), n * 2);
				}
			f.Close();
			}
		if (!iMessage.Length())
			iMessage.Format(_L("Installer ended (%d)"), aReason);
		RDebug::Print(_L("fpfiles: %S"), &iMessage);
		DrawDeferred();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		ChooseRootL();
		ReadL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iInstalling)
			return EKeyWasConsumed;		// until the installer ends (End still closes the browser: fphome)
		const TInt n = iItems.Count();
		if (aKey.iCode == EKeyUpArrow)
			{
			if (n)
				iSel = (iSel + n - 1) % n;
			}
		else if (aKey.iCode == EKeyDownArrow)
			{
			if (n)
				iSel = (iSel + 1) % n;
			}
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			OpenL();
		else if (aKey.iCode == EKeyDevice1)
			BackL();
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ChooseRootL()
		{
		TDriveInfo info;
		RFs& fs = iCoeEnv->FsSession();
		if (fs.Drive(info, EDriveE) == KErrNone && info.iType != EMediaNotPresent && info.iType != EMediaUnknown)
			{
			iRoot = _L("E:\\");
			iRootName = _L("Memory card");
			}
		else
			{
			iRoot = _L("C:\\");			// no card: C:, so the browser can be tried (the emulator)
			iRootName = _L("C: (no memory card)");
			}
		iPath = iRoot;
		}

	void ReadL()
		{
		iItems.ResetAndDestroy();
		iSel = 0;
		iTop = 0;
		iMessage.Zero();
		TFileName match(iPath);
		match.Append('*');
		CDir* list = NULL;
		const TInt r = iCoeEnv->FsSession().GetDir(match, KEntryAttNormal | KEntryAttDir | KEntryAttHidden,
				ESortByName | EDirsFirst | EAscending, list);
		if (r != KErrNone)
			{
			iMessage.Format(_L("Cannot read (%d)"), r);
			return;
			}
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count(); ++i)
			{
			const TEntry& e = (*list)[i];
			CItem* item = new (ELeave) CItem;
			CleanupStack::PushL(item);
			item->iName = e.iName.AllocL();
			item->iDir = e.IsDir();
			item->iSize = e.iSize;
			iItems.AppendL(item);
			CleanupStack::Pop(item);
			}
		CleanupStack::PopAndDestroy(list);
		if (!iItems.Count())
			iMessage = _L("(empty)");
		}

	void OpenL()
		{
		if (iSel >= iItems.Count())
			return;
		const CItem& item = *iItems[iSel];
		TFileName full(iPath);
		full.Append(*item.iName);
		if (item.iDir)
			{
			if (full.Length() + 1 > full.MaxLength())
				return;
			iPath = full;
			iPath.Append('\\');
			ReadL();
			return;
			}
		TParsePtrC parse(full);
		if (parse.Ext().CompareF(_L(".sis")) == 0 || parse.Ext().CompareF(_L(".sisx")) == 0 ||
				parse.Ext().CompareF(_L(".jar")) == 0 || parse.Ext().CompareF(_L(".jad")) == 0)
			{
			if (!iInstaller)
				iInstaller = new (ELeave) CInstallWatcher(*this);
			iCoeEnv->FsSession().Delete(KInstallResult);
			const TInt r = iInstaller->Start(full);
			RDebug::Print(_L("fpfiles: install %S -> %d"), &full, r);
			if (r == KErrNone)
				{
				iInstalling = ETrue;
				iMessage = _L("Installing...");
				}
			else
				iMessage.Format(_L("No installer (%d)"), r);
			return;
			}
		RApaLsSession ls;
		if (ls.Connect() == KErrNone)
			{
			TThreadId thread;
			TInt r;
			if (IsText(parse.Ext()))
				{
				// a text file: our editor (fpedit), whatever the recognizers say (2026-11-30)
				CApaCommandLine* cmd = CApaCommandLine::NewLC();
				cmd->SetExecutableNameL(KEditor);
				cmd->SetDocumentNameL(full);
				cmd->SetCommandL(EApaCommandOpen);
				r = ls.StartApp(*cmd);
				CleanupStack::PopAndDestroy(cmd);
				}
			else
				r = ls.StartDocument(full, thread);
			RDebug::Print(_L("fpfiles: open %S -> %d"), &full, r);
			if (r != KErrNone)
				iMessage.Format(_L("Cannot open (%d)"), r);
			ls.Close();
			}
		}

	// the text files the editor opens (fpedit.cpp's picker shows these too, and .jad, which goes to the installer)
	static TBool IsText(const TDesC& aExt)
		{
		static const TText* const KExts[] =
			{
			(const TText*)L".txt", (const TText*)L".log", (const TText*)L".ini", (const TText*)L".csv",
			(const TText*)L".md", (const TText*)L".xml", (const TText*)L".htm", (const TText*)L".html",
			(const TText*)L".cfg"
			};
		for (TInt i = 0; i < TInt(sizeof(KExts) / sizeof(KExts[0])); ++i)
			if (aExt.CompareF(TPtrC(KExts[i])) == 0)
				return ETrue;
		return EFalse;
		}

	void BackL()
		{
		if (iPath.CompareF(iRoot) == 0)
			{
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
			return;
			}
		// "E:\\a\\b\\" -> "E:\\a\\"
		iPath.SetLength(iPath.Length() - 1);
		const TInt slash = iPath.LocateReverse('\\');
		iPath.SetLength(slash + 1);
		ReadL();
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TBuf<80> title;
		if (iPath.CompareF(iRoot) == 0)
			title = iRootName;
		else
			title = iPath.Right(Min(iPath.Length(), 38));
		const TBool top = iPath.CompareF(iRoot) == 0;
		const TPtrC left(iItems.Count() ? _L("Open") : _L(""));
		const TPtrC right(top ? _L("Exit") : _L("Back"));
		TRect body = FpUi::Frame(gc, Rect(), font, title, iInstalling ? _L("") : left, iInstalling ? _L("") : right);
		const TInt line = FpUi::LineHeight(font);
		if (iMessage.Length())
			{
			// the message on the first line, above the list; cut to the width
			TPtrC m(iMessage);
			while (m.Length() > 1 && font.TextWidthInPixels(m) > body.Width() - 8)
				m.Set(m.Left(m.Length() - 1));
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), line)), m, 0, FpUi::Accent());
			body.iTl.iY += line;
			}
		const TInt rows = body.Height() / line;
		// keep the selection on the screen
		CFilesView* self = const_cast<CFilesView*>(this);
		if (iSel < iTop)
			self->iTop = iSel;
		else if (iSel >= iTop + rows)
			self->iTop = iSel - rows + 1;
		for (TInt i = iTop; i < iItems.Count() && i < iTop + rows; ++i)
			{
			const CItem& item = *iItems[i];
			const TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * line), TSize(body.Width(), line));
			if (i == iSel)
				FpUi::Fill(gc, row, FpUi::Selection());
			// the icon: a folder tab, or a page
			const TInt ix = row.iTl.iX + 6, iy = row.iTl.iY + line / 2 - 5;
			if (item.iDir)
				{
				FpUi::Fill(gc, TRect(ix, iy, ix + 6, iy + 2), TRgb(0xF2, 0xC1, 0x4E));
				FpUi::Fill(gc, TRect(ix, iy + 2, ix + 14, iy + 11), TRgb(0xF2, 0xC1, 0x4E));
				}
			else
				FpUi::Fill(gc, TRect(ix + 2, iy, ix + 12, iy + 12), TRgb(0xC8, 0xD0, 0xDC));
			TRect text(row);
			text.iTl.iX += 22;
			TBuf<20> size;
			if (!item.iDir)
				{
				if (item.iSize < 1024)
					size.Format(_L("%d B"), item.iSize);
				else if (item.iSize < 1024 * 1024)
					size.Format(_L("%d K"), (item.iSize + 1023) / 1024);
				else
					size.Format(_L("%d M"), (item.iSize + 1024 * 1024 - 1) / (1024 * 1024));
				FpUi::Text(gc, font, text, size, 1, FpUi::Dim());
				text.iBr.iX -= font.TextWidthInPixels(size) + 8;
				}
			TPtrC name(*item.iName);
			while (name.Length() > 1 && font.TextWidthInPixels(name) > text.Width() - 12)
				name.Set(name.Left(name.Length() - 1));
			FpUi::Text(gc, font, text, name, -1, i == iSel ? KRgbWhite : FpUi::Text());
			}
		}

	TFileName iRoot;
	TBuf<32> iRootName;
	TFileName iPath;
	RPointerArray<CItem> iItems;
	TInt iSel;
	TInt iTop;
	TBuf<120> iMessage;
	CInstallWatcher* iInstaller;
	TBool iInstalling;
	};

void CInstallWatcher::RunL()
	{
	iProcess.Close();
	iView.InstallDone(iStatus.Int());
	}

class CFilesAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CFilesView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CFilesAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/)
		{
		Exit();		// the only commands an application without menus gets are the exit ones
		}
private:
	CFilesView* iView;
	};

class CFilesDocument : public CAknDocument
	{
public:
	CFilesDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CFilesAppUi; }
	};

class CFilesApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpFiles; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CFilesDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CFilesApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
