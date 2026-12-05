// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpexplorer.cpp -- FP_Symbian's advanced file explorer: browse all drives, copy, move, delete, rename, properties.
//
// "Files" in the menu (2026-12-01: in place of the first browser, fpfiles, which it replaces). It:
//   - starts at a drive list (every mounted drive: C:, E:, Z:, ...)
//   - copy / move / delete / rename through the Options menu
//   - file and folder properties (size, date, attributes)
//   - create new folder
//   - sort by name or size
// Keys (the Nokia 215's keypad, as the other FP_Symbian applications):
//   up / down           move the selection
//   select              open: a folder enters it; a file opens it by apparc (or the editor for text, the
//                       installer for .sis/.jar, which it waits for and whose result line it shows)
//   left soft key       Options: Open, Copy, Move, Delete, Rename, New folder, Properties, Sort
//   right soft key      Back (folder up, or to the drive list, or exit)
//   * (star)            toggle showing hidden files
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
#include <bautils.h>
#include "fpui.h"

namespace
{
const TUid KUidFpExplorer = { 0xE0FB0060 };
_LIT(KInstaller, "fpinstall.exe");
_LIT(KEditor, "fpedit.exe");
_LIT(KGallery, "fpgallery.exe");
_LIT(KWordEditor, "fpword.exe");
_LIT(KInstallResult, "c:\\fpinstall.txt");
_LIT(KTitle, "Files");
_LIT(KPdfReader, "fppdf.exe");

enum TMenuOp { EOpNone, EOpOpen, EOpCopy, EOpMove, EOpDelete, EOpRename, EOpNewFolder, EOpProperties, EOpSort };
enum TViewMode { EViewDrives, EViewFiles };
enum TSortMode { ESortName, ESortSize };

struct TMenuItem
	{
	TMenuOp iOp;
	const TText* iLabel;
	};

const TMenuItem KFileMenu[] =
	{
	{ EOpOpen,      (const TText*)L"Open" },
	{ EOpCopy,      (const TText*)L"Copy here" },
	{ EOpMove,      (const TText*)L"Move here" },
	{ EOpDelete,    (const TText*)L"Delete" },
	{ EOpRename,    (const TText*)L"Rename" },
	{ EOpNewFolder, (const TText*)L"New folder" },
	{ EOpProperties,(const TText*)L"Properties" },
	{ EOpSort,      (const TText*)L"Sort" },
	};
const TInt KFileMenuCount = sizeof(KFileMenu) / sizeof(KFileMenu[0]);

const TMenuItem KDriveMenu[] =
	{
	{ EOpOpen,      (const TText*)L"Open" },
	{ EOpProperties,(const TText*)L"Properties" },
	};
const TInt KDriveMenuCount = sizeof(KDriveMenu) / sizeof(KDriveMenu[0]);

struct TFileItem
	{
	TFileName iName;
	TBool iDir;
	TInt iSize;
	TTime iModified;
	TUint iAtt;
	};

struct TDriveItem
	{
	TInt iDrive;
	TBuf<40> iLabel;
	TInt64 iTotal;
	TInt64 iFree;
	};
}

class CExplorerView;

// the installer's run: fpinstall with the package's name; when it ends, the view shows the line it wrote
class CInstallWatcher : public CActive
	{
public:
	CInstallWatcher(CExplorerView& aView) : CActive(EPriorityStandard), iView(aView) { CActiveScheduler::Add(this); }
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
	CExplorerView& iView;
	RProcess iProcess;
	};

class CExplorerView : public CCoeControl
	{
public:
	~CExplorerView()
		{
		delete iInstaller;
		iFiles.Close();
		iDrives.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iMode = EViewDrives;
		iShowHidden = EFalse;
		iSort = ESortName;
		ReadDrivesL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iInstalling)
			return EKeyWasConsumed;		// until the installer ends

		// menu open
		if (iMenuOpen)
			return HandleMenuKeyL(aKey);

		// clipboard paste prompt
		if (iPastePrompt)
			return HandlePasteKeyL(aKey);

		// rename input
		if (iRenaming)
			return HandleRenameKeyL(aKey);

		// new folder input
		if (iNewFolder)
			return HandleNewFolderKeyL(aKey);

		// delete confirm
		if (iDeleting)
			return HandleDeleteKeyL(aKey);

		// properties view
		if (iShowProps)
			{
			iShowProps = EFalse;
			DrawDeferred();
			return EKeyWasConsumed;
			}

		const TInt count = iMode == EViewDrives ? iDrives.Count() : iFiles.Count();

		if (aKey.iCode == EKeyUpArrow)
			{
			if (count) iSel = (iSel + count - 1) % count;
			}
		else if (aKey.iCode == EKeyDownArrow)
			{
			if (count) iSel = (iSel + 1) % count;
			}
		else if (FpUi::IsSelect(aKey.iCode))
			{
			OpenSelectedL();
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			// left soft key: open menu
			iMenuOpen = ETrue;
			iMenuSel = 0;
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			BackL();
			}
		else if (aKey.iCode == '*')
			{
			iShowHidden = !iShowHidden;
			if (iMode == EViewFiles)
				ReadFilesL();
			}
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	// ---- drive list ----
	void ReadDrivesL()
		{
		iDrives.Reset();
		RFs& fs = iCoeEnv->FsSession();
		TDriveList list;
		if (fs.DriveList(list) != KErrNone)
			return;
		for (TInt d = 0; d < KMaxDrives; d++)
			{
			if (!list[d])
				continue;
			TDriveInfo info;
			if (fs.Drive(info, d) != KErrNone)
				continue;
			if (info.iType == EMediaNotPresent || info.iType == EMediaUnknown)
				continue;
			TDriveItem item;
			item.iDrive = d;
			TChar ch;
			RFs::DriveToChar(d, ch);
			item.iLabel.Format(_L("%c:"), (TUint)ch);
			TVolumeInfo vol;
			if (fs.Volume(vol, d) == KErrNone)
				{
				item.iTotal = vol.iSize;
				item.iFree = vol.iFree;
				if (vol.iName.Length())
					{
					item.iLabel.Append(_L(" "));
					item.iLabel.Append(vol.iName.Left(30));
					}
				}
			else
				{
				item.iTotal = 0;
				item.iFree = 0;
				}
			iDrives.Append(item);
			}
		iSel = 0;
		iTop = 0;
		}

	// ---- file list ----
	void ReadFilesL()
		{
		iFiles.Reset();
		iSel = 0;
		iTop = 0;
		iMessage.Zero();
		TFileName match(iPath);
		match.Append('*');
		CDir* list = NULL;
		TInt attMask = KEntryAttNormal | KEntryAttDir;
		if (iShowHidden)
			attMask |= KEntryAttHidden | KEntryAttSystem;
		const TInt r = iCoeEnv->FsSession().GetDir(match, attMask,
				iSort == ESortName ? (ESortByName | EDirsFirst | EAscending) :
				(ESortBySize | EDirsFirst | EDescending), list);
		if (r != KErrNone)
			{
			iMessage.Format(_L("Cannot read (%d)"), r);
			return;
			}
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count(); i++)
			{
			const TEntry& e = (*list)[i];
			TFileItem item;
			item.iName = e.iName;
			item.iDir = e.IsDir();
			item.iSize = e.iSize;
			item.iModified = e.iModified;
			item.iAtt = e.iAtt;
			iFiles.Append(item);
			}
		CleanupStack::PopAndDestroy(list);
		if (!iFiles.Count())
			iMessage = _L("(empty)");
		}

	// ---- navigation ----
	void OpenSelectedL()
		{
		if (iMode == EViewDrives)
			{
			if (iSel >= iDrives.Count())
				return;
			TChar ch;
			RFs::DriveToChar(iDrives[iSel].iDrive, ch);
			iPath.Zero();
			iPath.Append(ch);
			iPath.Append(_L(":\\"));
			iMode = EViewFiles;
			ReadFilesL();
			return;
			}
		if (iSel >= iFiles.Count())
			return;
		const TFileItem& item = iFiles[iSel];
		TFileName full(iPath);
		full.Append(item.iName);
		if (item.iDir)
			{
			if (full.Length() + 1 > full.MaxLength())
				return;
			iPath = full;
			iPath.Append('\\');
			ReadFilesL();
			if (iClipboard.Length()) { iPastePrompt = ETrue; DrawDeferred(); }
			return;
			}
		OpenFileL(full);
		}

	void OpenFileL(const TDesC& aFull)
		{
		TParsePtrC parse(aFull);
		if (parse.Ext().CompareF(_L(".sis")) == 0 || parse.Ext().CompareF(_L(".sisx")) == 0 ||
				parse.Ext().CompareF(_L(".jar")) == 0 || parse.Ext().CompareF(_L(".jad")) == 0)
			{
			if (!iInstaller)
				iInstaller = new (ELeave) CInstallWatcher(*this);
			const TInt r = iInstaller->Start(aFull);
			if (r == KErrNone)
				{
				iInstalling = ETrue;
				iMessage = _L("Installing...");
				}
			else
				iMessage.Format(_L("Installer not started (%d)"), r);
			DrawNow();
			return;
			}
		RApaLsSession ls;
		if (ls.Connect() != KErrNone)
			return;
		if (parse.Ext().CompareF(_L(".docx")) == 0 || parse.Ext().CompareF(_L(".doc")) == 0)
			{
			CApaCommandLine* cmd = CApaCommandLine::NewLC();
			cmd->SetExecutableNameL(KWordEditor);
			cmd->SetDocumentNameL(aFull);
			cmd->SetCommandL(EApaCommandOpen);
			ls.StartApp(*cmd);
			CleanupStack::PopAndDestroy(cmd);
			}
		else if (parse.Ext().CompareF(_L(".pdf")) == 0)
			{
			CApaCommandLine* cmd = CApaCommandLine::NewLC();
			cmd->SetExecutableNameL(KPdfReader);
			cmd->SetDocumentNameL(aFull);
			cmd->SetCommandL(EApaCommandOpen);
			ls.StartApp(*cmd);
			CleanupStack::PopAndDestroy(cmd);
			}
		else if (IsImage(parse.Ext()))
			{
			// a picture: the Gallery shows it (2026-12-03: pictures in Files did not open)
			CApaCommandLine* cmd = CApaCommandLine::NewLC();
			cmd->SetExecutableNameL(KGallery);
			cmd->SetDocumentNameL(aFull);
			cmd->SetCommandL(EApaCommandOpen);
			ls.StartApp(*cmd);
			CleanupStack::PopAndDestroy(cmd);
			}
		else if (IsText(parse.Ext()))
			{
			CApaCommandLine* cmd = CApaCommandLine::NewLC();
			cmd->SetExecutableNameL(KEditor);
			cmd->SetDocumentNameL(aFull);
			cmd->SetCommandL(EApaCommandOpen);
			ls.StartApp(*cmd);
			CleanupStack::PopAndDestroy(cmd);
			}
		else
			{
			TThreadId thread;
			ls.StartDocument(aFull, thread);
			}
		ls.Close();
		}

	static TBool IsImage(const TDesC& aExt)
		{
		static const TText* const KExts[] =
			{
			(const TText*)L".jpg", (const TText*)L".jpeg", (const TText*)L".png", (const TText*)L".gif",
			(const TText*)L".bmp", (const TText*)L".mbm"
			};
		for (TInt i = 0; i < TInt(sizeof(KExts) / sizeof(KExts[0])); i++)
			if (aExt.CompareF(TPtrC(KExts[i])) == 0)
				return ETrue;
		return EFalse;
		}

	static TBool IsText(const TDesC& aExt)
		{
		static const TText* const KExts[] =
			{
			(const TText*)L".txt", (const TText*)L".log", (const TText*)L".ini", (const TText*)L".csv",
			(const TText*)L".md", (const TText*)L".xml", (const TText*)L".htm", (const TText*)L".html",
			(const TText*)L".cfg"
			};
		for (TInt i = 0; i < TInt(sizeof(KExts) / sizeof(KExts[0])); i++)
			if (aExt.CompareF(TPtrC(KExts[i])) == 0)
				return ETrue;
		return EFalse;
		}

	void BackL()
		{
		if (iMode == EViewDrives)
			{
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->RunAppShutter();
			return;
			}
		// at root of a drive -> back to drives
		if (iPath.Length() <= 3)
			{
			iMode = EViewDrives;
			ReadDrivesL();
			DrawDeferred();
			return;
			}
		iPath.SetLength(iPath.Length() - 1);
		const TInt slash = iPath.LocateReverse('\\');
		iPath.SetLength(slash + 1);
		ReadFilesL();
		}

	// ---- menu handling ----
	TKeyResponse HandleMenuKeyL(const TKeyEvent& aKey)
		{
		const TMenuItem* menu = iMode == EViewDrives ? KDriveMenu : KFileMenu;
		const TInt count = iMode == EViewDrives ? KDriveMenuCount : KFileMenuCount;
		if (aKey.iCode == EKeyUpArrow)
			iMenuSel = (iMenuSel + count - 1) % count;
		else if (aKey.iCode == EKeyDownArrow)
			iMenuSel = (iMenuSel + 1) % count;
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iMenuOpen = EFalse;
			ExecuteMenuL(menu[iMenuSel].iOp);
			}
		else if (aKey.iCode == EKeyDevice1)
			iMenuOpen = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void ExecuteMenuL(TMenuOp aOp)
		{
		switch (aOp)
			{
			case EOpOpen:
				OpenSelectedL();
				break;
			case EOpCopy:
				if (iMode == EViewFiles && iSel < iFiles.Count())
					{
					iClipboard = iPath;
					iClipboard.Append(iFiles[iSel].iName);
					iClipDir = iFiles[iSel].iDir;
					iClipMove = EFalse;
					iMessage = _L("Copied to clipboard");
					}
				break;
			case EOpMove:
				if (iMode == EViewFiles && iSel < iFiles.Count())
					{
					iClipboard = iPath;
					iClipboard.Append(iFiles[iSel].iName);
					iClipDir = iFiles[iSel].iDir;
					iClipMove = ETrue;
					iMessage = _L("Cut to clipboard");
					}
				break;
			case EOpDelete:
				if (iMode == EViewFiles && iSel < iFiles.Count())
					{
					iDeleting = ETrue;
					}
				break;
			case EOpRename:
				if (iMode == EViewFiles && iSel < iFiles.Count())
					{
					iRenaming = ETrue;
					iInputBuf = iFiles[iSel].iName;
					iInputPos = iInputBuf.Length();
					}
				break;
			case EOpNewFolder:
				if (iMode == EViewFiles)
					{
					iNewFolder = ETrue;
					iInputBuf.Zero();
					iInputPos = 0;
					}
				break;
			case EOpProperties:
				ShowPropertiesL();
				break;
			case EOpSort:
				iSort = (iSort == ESortName) ? ESortSize : ESortName;
				if (iMode == EViewFiles)
					ReadFilesL();
				iMessage = iSort == ESortName ? _L("Sort: Name") : _L("Sort: Size");
				break;
			default:
				break;
			}
		}

	// ---- paste (copy/move destination is current folder) ----
	TKeyResponse HandlePasteKeyL(const TKeyEvent& aKey)
		{
		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			DoPasteL();
			iPastePrompt = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iPastePrompt = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void DoPasteL()
		{
		if (!iClipboard.Length())
			return;
		RFs& fs = iCoeEnv->FsSession();
		CFileMan* fm = CFileMan::NewL(fs);
		CleanupStack::PushL(fm);
		TInt r;
		if (iClipDir)
			{
			TFileName src(iClipboard);
			src.Append(_L("\\*"));
			TFileName dest(iPath);
			TParsePtrC parse(iClipboard);
			dest.Append(parse.NameAndExt());
			dest.Append('\\');
			fs.MkDirAll(dest);
			if (iClipMove)
				{
				r = fm->Move(src, dest, CFileMan::ERecurse);
				if (r == KErrNone)
					{
					TFileName rmDir(iClipboard);
					rmDir.Append('\\');
					fm->RmDir(rmDir);
					}
				}
			else
				r = fm->Copy(src, dest, CFileMan::ERecurse);
			}
		else
			{
			TParsePtrC parse(iClipboard);
			TFileName dest(iPath);
			dest.Append(parse.NameAndExt());
			if (iClipMove)
				r = fm->Move(iClipboard, dest);
			else
				r = fm->Copy(iClipboard, dest);
			}
		CleanupStack::PopAndDestroy(fm);
		if (r == KErrNone)
			{
			iMessage = iClipMove ? _L("Moved") : _L("Copied");
			if (iClipMove)
				iClipboard.Zero();
			}
		else
			iMessage.Format(_L("Error (%d)"), r);
		ReadFilesL();
		}

	// ---- delete confirm ----
	TKeyResponse HandleDeleteKeyL(const TKeyEvent& aKey)
		{
		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			DoDeleteL();
			iDeleting = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iDeleting = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void DoDeleteL()
		{
		if (iSel >= iFiles.Count())
			return;
		const TFileItem& item = iFiles[iSel];
		TFileName full(iPath);
		full.Append(item.iName);
		RFs& fs = iCoeEnv->FsSession();
		TInt r;
		if (item.iDir)
			{
			CFileMan* fm = CFileMan::NewL(fs);
			CleanupStack::PushL(fm);
			TFileName dirPath(full);
			dirPath.Append('\\');
			fm->Delete(dirPath, CFileMan::ERecurse);
			r = fm->RmDir(dirPath);
			CleanupStack::PopAndDestroy(fm);
			}
		else
			r = fs.Delete(full);
		iMessage = r == KErrNone ? _L("Deleted") : _L("Cannot delete");
		ReadFilesL();
		}

	// ---- rename ----
	TKeyResponse HandleRenameKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyDevice0 || FpUi::IsSelect(aKey.iCode))
			{
			DoRenameL();
			iRenaming = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iRenaming = EFalse;
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{
			if (iInputBuf.Length())
				iInputBuf.SetLength(iInputBuf.Length() - 1);
			}
		else if (aKey.iCode >= 0x20 && aKey.iCode < 0x7F && iInputBuf.Length() < iInputBuf.MaxLength())
			{
			iInputBuf.Append((TChar)aKey.iCode);
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void DoRenameL()
		{
		if (iSel >= iFiles.Count() || !iInputBuf.Length())
			return;
		TFileName oldFull(iPath);
		oldFull.Append(iFiles[iSel].iName);
		TFileName newFull(iPath);
		newFull.Append(iInputBuf);
		if (iFiles[iSel].iDir)
			{
			oldFull.Append('\\');
			newFull.Append('\\');
			}
		TInt r = iCoeEnv->FsSession().Rename(oldFull, newFull);
		iMessage = r == KErrNone ? _L("Renamed") : _L("Cannot rename");
		ReadFilesL();
		}

	// ---- new folder ----
	TKeyResponse HandleNewFolderKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyDevice0 || FpUi::IsSelect(aKey.iCode))
			{
			DoNewFolderL();
			iNewFolder = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iNewFolder = EFalse;
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{
			if (iInputBuf.Length())
				iInputBuf.SetLength(iInputBuf.Length() - 1);
			}
		else if (aKey.iCode >= 0x20 && aKey.iCode < 0x7F && iInputBuf.Length() < iInputBuf.MaxLength())
			{
			iInputBuf.Append((TChar)aKey.iCode);
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void DoNewFolderL()
		{
		if (!iInputBuf.Length())
			return;
		TFileName folder(iPath);
		folder.Append(iInputBuf);
		folder.Append('\\');
		TInt r = iCoeEnv->FsSession().MkDirAll(folder);
		iMessage = r == KErrNone ? _L("Created") : _L("Cannot create");
		ReadFilesL();
		}

	// ---- properties ----
	void ShowPropertiesL()
		{
		iPropsText.Zero();
		if (iMode == EViewDrives && iSel < iDrives.Count())
			{
			const TDriveItem& d = iDrives[iSel];
			iPropsText.Append(d.iLabel);
			iPropsText.Append(_L("\n"));
			AppendSize(iPropsText, _L("Total: "), d.iTotal);
			AppendSize(iPropsText, _L("Free: "), d.iFree);
			if (d.iTotal > 0)
				{
				TInt pct = (TInt)(d.iFree * 100 / d.iTotal);
				iPropsText.AppendFormat(_L("Used: %d%%\n"), 100 - pct);
				}
			}
		else if (iMode == EViewFiles && iSel < iFiles.Count())
			{
			const TFileItem& f = iFiles[iSel];
			iPropsText.Append(f.iName);
			iPropsText.Append(_L("\n"));
			if (f.iDir)
				iPropsText.Append(_L("Type: Folder\n"));
			else
				{
				iPropsText.Append(_L("Type: File\n"));
				AppendSize(iPropsText, _L("Size: "), f.iSize);
				}
			TDateTime dt = f.iModified.DateTime();
			iPropsText.AppendFormat(_L("Date: %02d/%02d/%04d\n"), dt.Day() + 1, dt.Month() + 1, dt.Year());
			iPropsText.AppendFormat(_L("Time: %02d:%02d\n"), dt.Hour(), dt.Minute());
			if (f.iAtt & KEntryAttReadOnly) iPropsText.Append(_L("Read-only\n"));
			if (f.iAtt & KEntryAttHidden) iPropsText.Append(_L("Hidden\n"));
			if (f.iAtt & KEntryAttSystem) iPropsText.Append(_L("System\n"));
			}
		iShowProps = ETrue;
		}

	static void AppendSize(TDes& aBuf, const TDesC& aPrefix, TInt64 aBytes)
		{
		aBuf.Append(aPrefix);
		if (aBytes >= 1024LL * 1024 * 1024)
			aBuf.AppendFormat(_L("%d GB\n"), (TInt)(aBytes / (1024 * 1024 * 1024)));
		else if (aBytes >= 1024 * 1024)
			aBuf.AppendFormat(_L("%d MB\n"), (TInt)(aBytes / (1024 * 1024)));
		else if (aBytes >= 1024)
			aBuf.AppendFormat(_L("%d KB\n"), (TInt)(aBytes / 1024));
		else
			aBuf.AppendFormat(_L("%d B\n"), (TInt)aBytes);
		}

	// ---- drawing ----
	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(font);

		// properties overlay
		if (iShowProps)
			{
			DrawProperties(gc, font);
			return;
			}

		// title
		TBuf<60> title;
		if (iMode == EViewDrives)
			title = _L("Drives");
		else
			title = iPath.Right(Min(iPath.Length(), 50));

		const TBool atRoot = iMode == EViewDrives;
		TPtrC lsk = (iMenuOpen || iDeleting || iRenaming || iNewFolder) ? TPtrC(KNullDesC) : _L("Options");
		TPtrC rsk = atRoot ? _L("Exit") : _L("Back");
		TRect body = FpUi::Frame(gc, Rect(), font, title, lsk, rsk);

		// menu overlay
		if (iMenuOpen)
			{
			DrawMenu(gc, font, body);
			return;
			}

		// delete confirm
		if (iDeleting)
			{
			DrawConfirm(gc, font, body, _L("Delete?"), _L("OK"), _L("Cancel"));
			return;
			}

		// rename input
		if (iRenaming)
			{
			DrawInput(gc, font, body, _L("Rename:"), _L("OK"), _L("Cancel"));
			return;
			}

		// new folder input
		if (iNewFolder)
			{
			DrawInput(gc, font, body, _L("New folder:"), _L("OK"), _L("Cancel"));
			return;
			}

		// message line
		if (iMessage.Length())
			{
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		// clipboard indicator
		if (iClipboard.Length())
			{
			TParsePtrC p(iClipboard);
			TBuf<40> clip;
			clip = iClipMove ? _L("[Cut] ") : _L("[Copy] ");
			clip.Append(p.NameAndExt().Left(25));
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)), clip, 1, FpUi::Dim());
			body.iTl.iY += lh;
			}

		// paste prompt
		if (iPastePrompt)
			{
			DrawConfirm(gc, font, body, iClipMove ? _L("Move here?") : _L("Paste here?"), _L("OK"), _L("Cancel"));
			return;
			}

		if (iMode == EViewDrives)
			DrawDriveList(gc, font, body, lh);
		else
			DrawFileList(gc, font, body, lh);
		}

	void DrawDriveList(CWindowGc& gc, const CFont& font, const TRect& body, TInt lh) const
		{
		const TInt rows = body.Height() / lh;
		CExplorerView* self = const_cast<CExplorerView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iDrives.Count() && i < iTop + rows; i++)
			{
			const TDriveItem& d = iDrives[i];
			const TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Highlight(gc, row);

			// drive icon
			const TInt ix = row.iTl.iX + 6, iy = row.iTl.iY + lh / 2 - 5;
			FpUi::Fill(gc, TRect(ix, iy, ix + 12, iy + 11), TRgb(0x5C, 0xB8, 0xFF));

			TRect text(row);
			text.iTl.iX += 22;
			// the free space at the right, and the drive's name cut to the room left of it
			TBuf<20> sz;
			if (d.iTotal > 0)
				{
				FormatSize(sz, d.iFree);
				sz.Append(_L(" free"));
				FpUi::Text(gc, font, text, sz, 1, FpUi::Dim());
				}
			const TInt room = text.Width() - 12 - (sz.Length() ? font.TextWidthInPixels(sz) + 10 : 0);
			FpUi::TextFit(gc, font, text, d.iLabel, -1, i == iSel ? FpUi::SelectedText() : FpUi::Text(), room);
			}
		}

	void DrawFileList(CWindowGc& gc, const CFont& font, const TRect& body, TInt lh) const
		{
		const TInt rows = body.Height() / lh;
		CExplorerView* self = const_cast<CExplorerView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iFiles.Count() && i < iTop + rows; i++)
			{
			const TFileItem& item = iFiles[i];
			const TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Highlight(gc, row);

			// icon
			const TInt ix = row.iTl.iX + 6, iy = row.iTl.iY + lh / 2 - 5;
			if (item.iDir)
				{
				FpUi::Fill(gc, TRect(ix, iy, ix + 6, iy + 2), TRgb(0xF2, 0xC1, 0x4E));
				FpUi::Fill(gc, TRect(ix, iy + 2, ix + 14, iy + 11), TRgb(0xF2, 0xC1, 0x4E));
				}
			else
				FpUi::Fill(gc, TRect(ix + 2, iy, ix + 12, iy + 12), TRgb(0xC8, 0xD0, 0xDC));

			TRect text(row);
			text.iTl.iX += 22;

			if (!item.iDir)
				{
				TBuf<20> sz;
				FormatSize(sz, item.iSize);
				FpUi::Text(gc, font, text, sz, 1, FpUi::Dim());
				text.iBr.iX -= font.TextWidthInPixels(sz) + 8;
				}

			TPtrC name(item.iName);
			while (name.Length() > 1 && font.TextWidthInPixels(name) > text.Width() - 12)
				name.Set(name.Left(name.Length() - 1));
			FpUi::Text(gc, font, text, name, -1, i == iSel ? FpUi::SelectedText() : FpUi::Text());
			}
		}

	void DrawMenu(CWindowGc& gc, const CFont& font, const TRect& body) const
		{
		const TMenuItem* menu = iMode == EViewDrives ? KDriveMenu : KFileMenu;
		const TInt count = iMode == EViewDrives ? KDriveMenuCount : KFileMenuCount;
		const TInt lh = FpUi::LineHeight(font);
		const TInt menuH = count * lh + 4;
		const TRect bg(TPoint(body.iTl.iX + 4, body.iBr.iY - menuH - 2), TSize(body.Width() - 8, menuH));
		FpUi::PopupPanel(gc, bg);
		gc.SetPenColor(FpUi::Accent());
		gc.DrawRect(bg);
		for (TInt i = 0; i < count; i++)
			{
			const TRect row(TPoint(bg.iTl.iX + 2, bg.iTl.iY + 2 + i * lh), TSize(bg.Width() - 4, lh));
			if (i == iMenuSel) FpUi::Highlight(gc, row);
			FpUi::Text(gc, font, row, TPtrC(menu[i].iLabel), -1, i == iMenuSel ? FpUi::SelectedText() : FpUi::Text());
			}
		}

	void DrawConfirm(CWindowGc& gc, const CFont& font, const TRect& body,
			const TDesC& aPrompt, const TDesC& aOk, const TDesC& aCancel) const
		{
		const TInt lh = FpUi::LineHeight(font);
		TRect box(TPoint(body.iTl.iX + 8, body.iTl.iY + body.Height() / 2 - lh),
				TSize(body.Width() - 16, lh * 3));
		FpUi::PopupPanel(gc, box);
		gc.SetPenColor(FpUi::Accent());
		gc.DrawRect(box);
		FpUi::Text(gc, font, TRect(box.iTl, TSize(box.Width(), lh)), aPrompt, 0, FpUi::Text());
		if (iMode == EViewFiles && iSel < iFiles.Count())
			{
			TPtrC name(iFiles[iSel].iName);
			FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX, box.iTl.iY + lh), TSize(box.Width(), lh)),
					name, 0, FpUi::Accent());
			}
		FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX, box.iBr.iY - lh), TSize(box.Width() / 2, lh)),
				aOk, 0, FpUi::Accent());
		FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX + box.Width() / 2, box.iBr.iY - lh), TSize(box.Width() / 2, lh)),
				aCancel, 0, FpUi::Dim());
		}

	void DrawInput(CWindowGc& gc, const CFont& font, const TRect& body,
			const TDesC& aPrompt, const TDesC& aOk, const TDesC& aCancel) const
		{
		const TInt lh = FpUi::LineHeight(font);
		TRect box(TPoint(body.iTl.iX + 4, body.iTl.iY + body.Height() / 2 - lh * 2),
				TSize(body.Width() - 8, lh * 4));
		FpUi::PopupPanel(gc, box);
		gc.SetPenColor(FpUi::Accent());
		gc.DrawRect(box);
		FpUi::Text(gc, font, TRect(box.iTl, TSize(box.Width(), lh)), aPrompt, -1, FpUi::Dim());
		// input field
		TRect field(TPoint(box.iTl.iX + 4, box.iTl.iY + lh + 2), TSize(box.Width() - 8, lh));
		FpUi::Fill(gc, field, FpUi::Background());
		FpUi::Text(gc, font, field, iInputBuf, -1, FpUi::Text());
		// cursor
		TInt cw = font.TextWidthInPixels(iInputBuf) + field.iTl.iX + 6;
		gc.SetPenColor(FpUi::Accent());
		gc.DrawLine(TPoint(cw, field.iTl.iY + 2), TPoint(cw, field.iBr.iY - 2));
		// buttons
		FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX, box.iBr.iY - lh), TSize(box.Width() / 2, lh)),
				aOk, 0, FpUi::Accent());
		FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX + box.Width() / 2, box.iBr.iY - lh), TSize(box.Width() / 2, lh)),
				aCancel, 0, FpUi::Dim());
		}

	void DrawProperties(CWindowGc& gc, const CFont& font) const
		{
		TRect body = FpUi::Frame(gc, Rect(), font, _L("Properties"), KNullDesC, _L("Back"));
		const TInt lh = FpUi::LineHeight(font);
		TInt y = body.iTl.iY + 4;

		// split iPropsText by '\n'
		TInt pos = 0;
		while (pos < iPropsText.Length() && y + lh <= body.iBr.iY)
			{
			TInt nl = iPropsText.Mid(pos).Locate('\n');
			TPtrC line;
			if (nl == KErrNotFound)
				{
				line.Set(iPropsText.Mid(pos));
				pos = iPropsText.Length();
				}
			else
				{
				line.Set(iPropsText.Mid(pos, nl));
				pos += nl + 1;
				}
			gc.UseFont(&font);
			gc.SetPenColor(FpUi::Text());
			gc.DrawText(line, TPoint(body.iTl.iX + 6, y + font.AscentInPixels()));
			gc.DiscardFont();
			y += lh;
			}
		}

	static void FormatSize(TDes& aBuf, TInt64 aBytes)
		{
		if (aBytes >= 1024LL * 1024 * 1024)
			aBuf.Format(_L("%d GB"), (TInt)(aBytes / (1024 * 1024 * 1024)));
		else if (aBytes >= 1024 * 1024)
			aBuf.Format(_L("%d MB"), (TInt)(aBytes / (1024 * 1024)));
		else if (aBytes >= 1024)
			aBuf.Format(_L("%d KB"), (TInt)(aBytes / 1024));
		else
			aBuf.Format(_L("%d B"), (TInt)aBytes);
		}

	// state
	TViewMode iMode;
	TFileName iPath;
	RArray<TFileItem> iFiles;
	RArray<TDriveItem> iDrives;
	TInt iSel;
	TInt iTop;
	TBuf<120> iMessage;
	CInstallWatcher* iInstaller;
	TBool iInstalling;
public:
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
		DrawNow();
		}

	// menu
	TBool iMenuOpen;
	TInt iMenuSel;

	// clipboard
	TFileName iClipboard;
	TBool iClipMove;
	TBool iClipDir;
	TBool iPastePrompt;

	// input modes
	TBool iRenaming;
	TBool iNewFolder;
	TBool iDeleting;
	TBuf<64> iInputBuf;
	TInt iInputPos;

	// properties
	TBool iShowProps;
	TBuf<400> iPropsText;

	// settings
	TBool iShowHidden;
	TSortMode iSort;
	};

void CInstallWatcher::RunL()
	{
	iView.InstallDone(iStatus.Int());
	}

class CExplorerAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CExplorerView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CExplorerAppUi()
		{
		if (iView) { RemoveFromStack(iView); delete iView; }
		}
	// RunAppShutter (Exit) and the system ask for the exit with EEikCmdExit; without this the app stayed open
	void HandleCommandL(TInt aCommand) { if (aCommand == EEikCmdExit) Exit(); }
	CExplorerView* iView;
	};

class CExplorerDoc : public CAknDocument
	{
public:
	CExplorerDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CExplorerAppUi; }
	};

class CExplorerApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpExplorer; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CExplorerDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CExplorerApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
