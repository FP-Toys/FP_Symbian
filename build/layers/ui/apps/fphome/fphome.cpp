// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fphome.cpp -- FP_Symbian's home screen: the first application the starter runs (bootui.txt).
//
// A keypad phone's home screen (2026-11-30, docs/work-plan.md task 3), on the Symbian window server, without the S60
// status pane or soft-key bar (our own drawing, apps/common/fpui.h):
//   the idle screen   the time in large digits and the date. The soft keys, by the user's rule (no "Names": this
//                     phone has no contacts):
//                       left soft key    the file manager, "Files" (apps/fpexplorer)
//                       right soft key   eshell, Symbian's command shell
//                       selection key    the menu
//   the menu          every application the app list server knows (installed .sis applications too), and every
//                     installed Java MIDlet (2026-11-30: the midlets.txt of each <drive>:\fpjava\<suite>\ on C:, E:
//                     and Z:, which fpinstall writes; started as fpjava.exe with the suite's own Java home), in a grid
//                     of 3 columns, each a tile with its initials and its name:
//                       arrows           move (left and right go on to the next row)
//                       selection, Call  open
//                       left soft key    Options: Open, and Remove for what was installed (docs/work-plan.md
//                                        task 16, 2026-11-30): asked first; the application is closed if it is
//                                        open; a MIDlet's suite folder is deleted, a package's files by fpinstall
//                                        ("-remove <its .exe>", from the list it kept when it installed it)
//                       1..9             open the tile at that place on the screen
//                       right soft key   back to the idle screen
//   Call (green)      in another application: come back here and leave it open (Tasks switches back to it)
//   End (power)       anywhere: close the application in front and come back here (captured; the user's rule "End
//                     closes the application"). Asked to close first (TApaTask::EndTask); killed if it is still
//                     there after KCloseWaitUs (eshell's console does not answer the request). On the menu: back to
//                     the idle screen
// The list is read again whenever the app list server reports a change (CApaAppListNotifier: its first scan of the
// registration files ends after this screen is up, and an installed package adds to it) and whenever the screen
// comes back to the foreground. If the server says the list is not ready, it is tried again a second later.
// The time is drawn again every second while the screen is in front.
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <apgcli.h>
#include <apacmdln.h>
#include <apgnotif.h>
#include <apgtask.h>
#include <w32std.h>
#include <f32file.h>
#include "fpui.h"

const TUid KUidFpHome = { 0xE0FB0015 };
const TUid KUidFiles = { 0xE0FB0060 };
const TInt KCloseWaitUs = 3000000;
const TInt KColumns = 3;
_LIT(KShellExe, "eshell.exe");
_LIT(KJavaExe, "fpjava.exe");
_LIT(KJavaFolder, "?:\\fpjava\\");
const TInt KMaxMidletList = 16 * 1024;
_LIT(KInstallerExe, "fpinstall.exe");
_LIT(KInstallerResult, "c:\\fpinstall.txt");

// a process's end, waited for in a nested active scheduler, so that the screen keeps drawing
class CProcessWait : public CActive
	{
public:
	CProcessWait(RProcess& aProcess) : CActive(EPriorityStandard), iProcess(aProcess) { CActiveScheduler::Add(this); }
	~CProcessWait() { Cancel(); }
	void Wait() { iProcess.Logon(iStatus); SetActive(); iProcess.Resume(); iWait.Start(); }
private:
	void RunL() { iWait.AsyncStop(); }
	void DoCancel() { iProcess.LogonCancel(iStatus); }
	RProcess& iProcess;
	CActiveSchedulerWait iWait;
	};

// on the heap, one each (RPointerArray): a TApp is over 1 KB, and an RArray entry may be 640 bytes at most
// (euser's KSimpleArrayMaxEntrySize, common/array.cpp: a larger one panics USER 129 when the array is constructed)
struct TApp
	{
	TUid iUid;
	TFileName iExe;				// a MIDlet: its suite's folder ("e:\fpjava\1a2b3c4d\")
	TApaAppCaption iCaption;
	TBool iJava;				// a MIDlet (fpjava)
	TBuf<128> iClass;			// a MIDlet's class
	TApp() : iUid(KNullUid), iJava(EFalse) {}
	static TInt ByCaption(const TApp& aA, const TApp& aB) { return aA.iCaption.CompareC(aB.iCaption); }
	};

// our own applications' names (their registration files give no caption, so apparc names them after the file)
struct TAppName
	{
	TUint iUid;
	const TText* iName;
	};
static const TAppName KNames[] =
	{
	{ 0xE0FB0031, (const TText*)L"Calculator" },
	{ 0xE0FB0032, (const TText*)L"Clock" },
	{ 0xE0FB0035, (const TText*)L"Notepad" },
	{ 0xE0FB0037, (const TText*)L"Snake" },
	{ 0xE0FB0060, (const TText*)L"Files" },
	{ 0xE0FB0062, (const TText*)L"PDF" },
	{ 0xE0FB0071, (const TText*)L"SysInfo" },
	{ 0xE0FB0080, (const TText*)L"Documents" },
	};

class CHomeView : public CCoeControl, public MApaAppListServObserver
	{
public:
	~CHomeView()
		{
		delete iNotifier;
		delete iRetry;
		delete iCloseTimer;
		delete iTick;
		iApps.ResetAndDestroy();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iRetry = CPeriodic::NewL(CActive::EPriorityStandard);
		iTick = CPeriodic::NewL(CActive::EPriorityStandard);
		iNotifier = CApaAppListNotifier::NewL(this, CActive::EPriorityStandard);	// before the first read: no change missed
		ReloadL();
		Foreground(ETrue);
		}

	// in front: the time is drawn every second (and back on the idle screen); behind: no drawing
	void Foreground(TBool aFront)
		{
		iTick->Cancel();
		if (aFront)
			{
			iMenu = EFalse;
			iMode = EGrid;
			iTick->Start(1000000, 1000000, TCallBack(Tick, this));
			TRAP_IGNORE(ReloadL());
			DrawDeferred();
			}
		}

	void ReloadL()
		{
		iApps.ResetAndDestroy();
		RApaLsSession ls;
		User::LeaveIfError(ls.Connect());
		CleanupClosePushL(ls);
		const TInt ready = ls.GetAllApps();
		if (ready != KErrNone)
			{
			RDebug::Printf("fphome: app list not ready (%d), again in 1 s", ready);
			iRetry->Cancel();
			iRetry->Start(1000000, 1000000, TCallBack(Retry, this));
			}
		TApaAppInfo info;
		while (ls.GetNextApp(info) == KErrNone)
			{
			if (info.iUid == KUidFpHome)
				continue;
			TApaAppCapabilityBuf cap;
			if (ls.GetAppCapability(cap, info.iUid) == KErrNone && cap().iAppIsHidden)
				continue;
			TApp* a = new (ELeave) TApp;
			CleanupStack::PushL(a);
			a->iUid = info.iUid;
			a->iExe = info.iFullName;
			a->iCaption = info.iCaption.Length() ? info.iCaption : info.iShortCaption;
			for (TInt i = 0; i < TInt(sizeof(KNames) / sizeof(KNames[0])); ++i)
				if (KNames[i].iUid == TUint(info.iUid.iUid))
					a->iCaption = TPtrC(KNames[i].iName);
			iApps.AppendL(a);
			CleanupStack::Pop(a);
			}
		CleanupStack::PopAndDestroy(&ls);
		const TText drives[] = { 'C', 'E', 'Z' };
		for (TInt d = 0; d < 3; ++d)
			TRAP_IGNORE(AddMidletsL(drives[d]));
		iApps.Sort(TLinearOrder<TApp>(TApp::ByCaption));	// by name, as a list of names reads
		if (iSel >= iApps.Count())
			iSel = 0;
		RDebug::Printf("fphome: %d applications", iApps.Count());
		DrawDeferred();
		}

	// the MIDlets installed on a drive: <drive>:\fpjava\<suite>\midlets.txt (UTF-16: the suite's name, then
	// "name<TAB>class<TAB>icon" lines; fpinstall's fpjinstall.cpp writes it)
	void AddMidletsL(TText aDrive)
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName folder(KJavaFolder);
		folder[0] = aDrive;
		CDir* dirs = NULL;
		if (fs.GetDir(folder, KEntryAttDir | KEntryAttMatchExclusive, ESortNone, dirs) != KErrNone)
			return;
		CleanupStack::PushL(dirs);
		for (TInt i = 0; i < dirs->Count(); ++i)
			{
			TFileName suite(folder);
			suite.Append((*dirs)[i].iName);
			suite.Append('\\');
			TFileName list(suite);
			list.Append(_L("midlets.txt"));
			RFile f;
			if (f.Open(fs, list, EFileRead | EFileShareReadersOnly) != KErrNone)
				continue;
			CleanupClosePushL(f);
			TInt size = 0;
			f.Size(size);
			HBufC8* b = HBufC8::NewLC(Min(size, KMaxMidletList) & ~1);
			TPtr8 bp = b->Des();
			User::LeaveIfError(f.Read(bp));
			TPtrC text(reinterpret_cast<const TUint16*>(bp.Ptr()), bp.Length() / 2);
			TUint32 id = 0;
			TLex((*dirs)[i].iName).Val(id, EHex);
			for (TBool first = ETrue; text.Length(); first = EFalse)
				{
				TInt end = text.Locate('\n');
				TPtrC line(end >= 0 ? text.Left(end) : text);
				text.Set(end >= 0 ? text.Mid(end + 1) : TPtrC());
				if (line.Length() && line[line.Length() - 1] == '\r')
					line.Set(line.Left(line.Length() - 1));
				const TInt tab = line.Locate('\t');
				if (first || tab <= 0)
					continue;						// the suite's name, or not a MIDlet's line
				TPtrC cls(line.Mid(tab + 1));
				const TInt tab2 = cls.Locate('\t');
				if (tab2 >= 0)
					cls.Set(cls.Left(tab2));
				TApp* a = new (ELeave) TApp;
				CleanupStack::PushL(a);
				a->iUid = TUid::Uid(TInt(id));
				a->iExe = suite;
				a->iCaption = line.Left(Min(tab, a->iCaption.MaxLength()));
				a->iJava = ETrue;
				a->iClass = cls.Left(Min(cls.Length(), a->iClass.MaxLength()));
				iApps.AppendL(a);
				CleanupStack::Pop(a);
				}
			CleanupStack::PopAndDestroy(2, &f);
			}
		CleanupStack::PopAndDestroy(dirs);
		}

	// a MIDlet: fpjava.exe -home <suite>/home -1 <class> <suite>/app.jad -classpathext <suite>/app.jar
	// (POSIX names, '/'; the record stores of a suite on Z: go to C:)
	void StartJavaL(const TApp& aApp)
		{
		TFileName home(aApp.iExe);
		if (home.Length() && (home[0] == 'Z' || home[0] == 'z'))
			home[0] = 'C';
		home.Append(_L("home\\"));
		const TInt r = iCoeEnv->FsSession().MkDirAll(home);
		if (r != KErrNone && r != KErrAlreadyExists)
			RDebug::Print(_L("fphome: Java home %S: %d"), &home, r);
		home.SetLength(home.Length() - 1);			// no '\' at the end: dir.c makes it as it is
		TFileName suite(aApp.iExe);
		HBufC* cmd = HBufC::NewLC(2 * home.Length() + 3 * suite.Length() + aApp.iClass.Length() + 64);
		TPtr c = cmd->Des();
		c.Append(_L("-home "));
		c.Append(home);
		c.Append(_L(" -1 "));
		c.Append(aApp.iClass);
		c.Append(' ');
		c.Append(suite);
		c.Append(_L("app.jad -classpathext "));
		c.Append(suite);
		c.Append(_L("app.jar"));
		for (TInt i = 0; i < c.Length(); ++i)
			if (c[i] == '\\')
				c[i] = '/';
		RProcess p;
		const TInt err = p.Create(KJavaExe, c);
		RDebug::Print(_L("fphome: start %S: fpjava %S -> %d"), &aApp.iCaption, &c, err);
		if (err == KErrNone)
			{
			p.Resume();
			p.Close();
			}
		CleanupStack::PopAndDestroy(cmd);
		}

	void HandleAppListEvent(TInt /*aEvent*/)
		{
		TRAP_IGNORE(ReloadL());
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iBusy)
			return EKeyWasConsumed;		// a removal is running (its wait lets keys through)
		const TUint code = aKey.iCode;
		// Call (captured) while another application is in front: this screen comes to the front, the application
		// stays open behind it (the task manager, Tasks, switches back to it)
		if (code == EKeyYes && iCoeEnv->WsSession().GetFocusWindowGroup() != iCoeEnv->RootWin().Identifier())
			{
			RDebug::Printf("fphome: Call: home to the front");
			iMenu = EFalse;
			iCoeEnv->RootWin().SetOrdinalPosition(0);
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (code == EKeyNo)
			{
			if (iMenu)
				{
				iMenu = EFalse;
				DrawDeferred();
				}
			CloseFrontAppL();
			return EKeyWasConsumed;
			}
		return iMenu ? MenuKeyL(code) : IdleKeyL(code);
		}

private:
	TKeyResponse IdleKeyL(TUint aCode)
		{
		if (aCode == EKeyDevice0)
			StartFilesL();
		else if (aCode == EKeyDevice1)
			StartShellL();
		else if (FpUi::IsSelect(aCode))
			{
			iMenu = ETrue;
			iMode = EGrid;
			DrawDeferred();
			}
		else
			return EKeyWasNotConsumed;
		return EKeyWasConsumed;
		}

	TKeyResponse MenuKeyL(TUint aCode)
		{
		iNote.Zero();
		if (iMode == EOptions)
			return OptionsKeyL(aCode);
		if (iMode == EConfirm)
			{
			if (aCode == EKeyDevice0 || FpUi::IsSelect(aCode))
				RemoveSelectedL();
			else if (aCode == EKeyDevice1)
				iMode = EGrid;
			DrawDeferred();
			return EKeyWasConsumed;
			}
		const TInt n = iApps.Count();
		switch (aCode)
			{
		case EKeyLeftArrow:
			if (n)
				iSel = (iSel + n - 1) % n;
			break;
		case EKeyRightArrow:
			if (n)
				iSel = (iSel + 1) % n;
			break;
		case EKeyUpArrow:
			if (iSel >= KColumns)
				iSel -= KColumns;
			break;
		case EKeyDownArrow:
			if (iSel + KColumns < n)
				iSel += KColumns;
			else if (iSel / KColumns < (n - 1) / KColumns)
				iSel = n - 1;			// the last row is short: its last tile
			break;
		case EKeyDevice1:
			iMenu = EFalse;
			break;
		case EKeyDevice0:
			if (n)
				{
				iMode = EOptions;
				iOptSel = 0;
				}
			break;
		default:
			if (FpUi::IsSelect(aCode) || aCode == EKeyYes)
				{
				StartSelectedL();
				break;
				}
			if (aCode >= '1' && aCode <= '9')
				{
				const TInt at = iTopRow * KColumns + TInt(aCode - '1');
				if (at < n)
					{
					iSel = at;
					StartSelectedL();
					}
				break;
				}
			return EKeyWasNotConsumed;
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

	// the options' list: Open, and Remove for what was installed
	TInt OptionCount() const
		{
		return iSel < iApps.Count() && Removable(*iApps[iSel]) ? 2 : 1;
		}

	TKeyResponse OptionsKeyL(TUint aCode)
		{
		const TInt n = OptionCount();
		if (aCode == EKeyUpArrow || aCode == EKeyDownArrow)
			iOptSel = (iOptSel + 1) % n;
		else if (aCode == EKeyDevice0 || FpUi::IsSelect(aCode))
			{
			iMode = EGrid;
			if (iOptSel == 0)
				StartSelectedL();
			else
				iMode = EConfirm;
			}
		else if (aCode == EKeyDevice1)
			iMode = EGrid;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	// installed (a MIDlet's suite, or an application not on the ROM's drive): it can be removed
	static TBool Removable(const TApp& aApp)
		{
		if (!aApp.iExe.Length())
			return EFalse;
		TChar d(aApp.iExe[0]);
		d.UpperCase();
		return d != 'Z';
		}

	void RemoveSelectedL()
		{
		iMode = EGrid;
		if (iSel >= iApps.Count() || !Removable(*iApps[iSel]))
			return;
		TApp* app = new (ELeave) TApp(*iApps[iSel]);		// the list is read again below
		CleanupStack::PushL(app);
		iNote.Format(_L("Removing %S..."), &app->iCaption);
		iBusy = ETrue;
		DrawNow();
		iCoeEnv->WsSession().Flush();
		RDebug::Print(_L("fphome: remove %S (%S)"), &app->iCaption, &app->iExe);
		CloseAppL(*app);
		TInt r;
		if (app->iJava)
			{
			// a MIDlet's suite: its folder (the suite's other MIDlets with it)
			CFileMan* fm = CFileMan::NewL(iCoeEnv->FsSession());
			r = fm->RmDir(app->iExe);
			delete fm;
			if (r == KErrNone)
				iNote.Format(_L("Removed %S"), &app->iCaption);
			else
				iNote.Format(_L("Not removed (error %d)"), r);
			}
		else
			{
			// a package's application: fpinstall removes the package's files (it has the rights, and the list)
			TFileName cmd(_L("-remove \""));
			cmd.Append(app->iExe);
			cmd.Append('"');
			RProcess p;
			r = p.Create(KInstallerExe, cmd);
			if (r == KErrNone)
				{
				CProcessWait* w = new (ELeave) CProcessWait(p);
				w->Wait();
				delete w;
				p.Close();
				iNote = _L("Done");
				RFile f;
				if (f.Open(iCoeEnv->FsSession(), KInstallerResult, EFileRead) == KErrNone)
					{
					TBuf8<160> b;
					f.Read(b);
					f.Close();
					iNote.Copy(TPtrC(reinterpret_cast<const TUint16*>(b.Ptr()), b.Length() / 2).Left(iNote.MaxLength()));
					}
				}
			else
				iNote.Format(_L("Not removed (error %d)"), r);
			}
		RDebug::Print(_L("fphome: %S"), &iNote);
		iBusy = EFalse;
		CleanupStack::PopAndDestroy(app);
		TRAP_IGNORE(ReloadL());
		DrawDeferred();
		}

	// the application closed before its files go: asked, then killed after KCloseWaitUs. MIDlets: every fpjava
	// (which suite one runs cannot be told from here)
	void CloseAppL(const TApp& aApp)
		{
		if (aApp.iJava)
			{
			TFindProcess find(_L("fpjava*"));
			TFullName name;
			while (find.Next(name) == KErrNone)
				{
				RProcess p;
				if (p.Open(find) == KErrNone)
					{
					p.Kill(KErrNone);
					p.Close();
					}
				}
			return;
			}
		TApaTaskList tasks(iCoeEnv->WsSession());
		TApaTask task = tasks.FindApp(aApp.iUid);
		if (!task.Exists())
			return;
		task.EndTask();
		for (TInt i = 0; i < KCloseWaitUs / 100000 && tasks.FindApp(aApp.iUid).Exists(); ++i)
			User::After(100000);
		TApaTask still = tasks.FindApp(aApp.iUid);
		if (still.Exists())
			still.KillTask();
		}

	// End: the application in front (not this one) is asked to close, then killed if it stays
	void CloseFrontAppL()
		{
		RWsSession& ws = iCoeEnv->WsSession();
		// the window group with the focus, not TApaTaskList::FindByPos(0): that one sees only window groups with an
		// apparc name, and a MIDlet's (fpjava's phehost window) has none, so End left it open (2026-11-30)
		const TInt front = ws.GetFocusWindowGroup();
		if (front <= 0 || front == iCoeEnv->RootWin().Identifier())
			return;
		TApaTask task(ws);
		task.SetWgId(front);
		RDebug::Printf("fphome: End: closing window group %d", task.WgId());
		task.EndTask();
		iClosing = task.WgId();
		if (!iCloseTimer)
			iCloseTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iCloseTimer->Cancel();
		iCloseTimer->Start(KCloseWaitUs, KCloseWaitUs, TCallBack(KillIfStill, this));
		}

	static TInt KillIfStill(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		self->iCloseTimer->Cancel();
		RWsSession& ws = self->iCoeEnv->WsSession();
		// the window group list, not TApaTaskList::FindByPos: that one never runs out (a position past the end
		// gives the last task), so looking through it for an application that had closed looped for ever and
		// froze the phone (2026-11-30, the emulator: End on the calculator)
		CArrayFixFlat<TInt>* ids = new CArrayFixFlat<TInt>(8);
		if (ids && ws.WindowGroupList(ids) == KErrNone)
			{
			for (TInt i = 0; i < ids->Count(); ++i)
				{
				if ((*ids)[i] == self->iClosing)
					{
					RDebug::Printf("fphome: End: window group %d did not close, killing it", self->iClosing);
					TApaTask task(ws);
					task.SetWgId(self->iClosing);
					task.KillTask();
					break;
					}
				}
			}
		delete ids;
		self->iClosing = 0;
		return 0;
		}

	static TInt Retry(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		self->iRetry->Cancel();
		TRAP_IGNORE(self->ReloadL());
		return 0;
		}

	static TInt Tick(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		if (!self->iMenu)
			self->DrawDeferred();
		return 1;
		}

	void StartSelectedL()
		{
		if (iSel < iApps.Count())
			StartL(*iApps[iSel]);
		}

	void StartUidL(TUid aUid)
		{
		for (TInt i = 0; i < iApps.Count(); ++i)
			if (iApps[i]->iUid == aUid)
				{
				StartL(*iApps[i]);
				return;
				}
		RDebug::Printf("fphome: application 0x%08x is not in the list", aUid.iUid);
		}

	// the file manager, "Files" (apps/fpexplorer)
	void StartFilesL()
		{
		StartUidL(KUidFiles);
		}

	// eshell: from the app list if it is there (its registration file), else as a plain process
	void StartShellL()
		{
		for (TInt i = 0; i < iApps.Count(); ++i)
			if (TParsePtrC(iApps[i]->iExe).NameAndExt().CompareF(KShellExe) == 0)
				{
				StartL(*iApps[i]);
				return;
				}
		RProcess p;
		const TInt r = p.Create(KShellExe, KNullDesC);
		RDebug::Printf("fphome: eshell as a process -> %d", r);
		if (r == KErrNone)
			{
			p.Resume();
			p.Close();
			}
		}

	void StartL(const TApp& aApp)
		{
		iMenu = EFalse;			// back here, the idle screen
		if (aApp.iJava)
			{
			StartJavaL(aApp);
			return;
			}
		// already open (left behind with Call): to the front, not a second copy
		TApaTaskList tasks(iCoeEnv->WsSession());
		TApaTask running = tasks.FindApp(aApp.iUid);
		if (running.Exists())
			{
			RDebug::Print(_L("fphome: %S is open: to the front"), &aApp.iCaption);
			running.BringToForeground();
			return;
			}
		RApaLsSession ls;
		User::LeaveIfError(ls.Connect());
		CleanupClosePushL(ls);
		CApaCommandLine* cmd = CApaCommandLine::NewLC();
		cmd->SetExecutableNameL(aApp.iExe);
		cmd->SetCommandL(EApaCommandRun);
		TInt err = ls.StartApp(*cmd);
		RDebug::Print(_L("fphome: start %S (0x%08x) -> %d"), &aApp.iCaption, aApp.iUid.iUid, err);
		CleanupStack::PopAndDestroy(2, &ls);
		}

	void Draw(const TRect& /*aRect*/) const
		{
		if (iMenu)
			DrawMenu();
		else
			DrawIdle();
		}

	void DrawIdle() const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TRect body = FpUi::Frame(gc, Rect(), font, _L("FP Symbian"), _L("Files"), _L("Shell"), _L("Menu"));
		TTime now;
		now.HomeTime();
		const TDateTime dt = now.DateTime();
		const TBool set = dt.Year() >= 2020;
		// HH:MM, large
		const TInt dw = 38, dh = 70, t = 7, gap = 8, colon = 14;
		const TInt total = 4 * dw + 3 * gap + colon;
		TInt x = body.iTl.iX + (body.Width() - total) / 2;
		const TInt y = body.iTl.iY + body.Height() / 5;
		const TInt digits[4] = { dt.Hour() / 10, dt.Hour() % 10, dt.Minute() / 10, dt.Minute() % 10 };
		for (TInt i = 0; i < 4; ++i)
			{
			if (i == 2)
				{
				FpUi::Fill(gc, TRect(x + 3, y + dh / 3 - 4, x + 11, y + dh / 3 + 4), FpUi::Accent());
				FpUi::Fill(gc, TRect(x + 3, y + 2 * dh / 3 - 4, x + 11, y + 2 * dh / 3 + 4), FpUi::Accent());
				x += colon + gap;
				}
			FpUi::SegmentDigit(gc, TRect(x, y, x + dw, y + dh), t, set ? digits[i] : 10, KRgbWhite);
			x += dw + gap;
			}
		// the date
		static const TText* const KDays[7] =
			{ (const TText*)L"Monday", (const TText*)L"Tuesday", (const TText*)L"Wednesday", (const TText*)L"Thursday",
			  (const TText*)L"Friday", (const TText*)L"Saturday", (const TText*)L"Sunday" };
		static const TText* const KMonths[12] =
			{ (const TText*)L"January", (const TText*)L"February", (const TText*)L"March", (const TText*)L"April",
			  (const TText*)L"May", (const TText*)L"June", (const TText*)L"July", (const TText*)L"August",
			  (const TText*)L"September", (const TText*)L"October", (const TText*)L"November",
			  (const TText*)L"December" };
		const TInt line = FpUi::LineHeight(font);
		const TRect dateBand(TPoint(body.iTl.iX, y + dh + 18), TSize(body.Width(), line));
		if (set)
			{
			TBuf<48> date;
			const TPtrC day(KDays[now.DayNoInWeek()]);
			const TPtrC month(KMonths[dt.Month()]);
			date.Format(_L("%S %d %S %d"), &day, dt.Day() + 1, &month, dt.Year());
			FpUi::Text(gc, font, dateBand, date, 0, FpUi::Text());
			}
		else
			FpUi::Text(gc, font, dateBand, _L("Time not set"), 0, FpUi::Dim());
		}

	void DrawMenu() const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TPtrC left(_L("Options")), right(_L("Back"));
		if (iMode == EOptions)
			left.Set(_L("Select"));
		else if (iMode == EConfirm)
			{
			left.Set(_L("Remove"));
			right.Set(_L("Cancel"));
			}
		const TRect body = FpUi::Frame(gc, Rect(), font, _L("Menu"), left, right);
		const TInt n = iApps.Count();
		if (!n)
			{
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), FpUi::LineHeight(font))),
					_L("No applications"), 0, FpUi::Dim());
			return;
			}
		const TInt cellW = body.Width() / KColumns;
		const TInt rows = 3;
		const TInt cellH = body.Height() / rows;
		// keep the selection's row on the screen
		CHomeView* self = const_cast<CHomeView*>(this);
		const TInt selRow = iSel / KColumns;
		if (selRow < iTopRow)
			self->iTopRow = selRow;
		else if (selRow >= iTopRow + rows)
			self->iTopRow = selRow - rows + 1;
		const TInt tile = Min(cellW, cellH) - FpUi::LineHeight(font) - 8;
		for (TInt i = iTopRow * KColumns; i < n && i < (iTopRow + rows) * KColumns; ++i)
			{
			const TInt r = i / KColumns - iTopRow, c = i % KColumns;
			const TRect cell(TPoint(body.iTl.iX + c * cellW, body.iTl.iY + r * cellH), TSize(cellW, cellH));
			if (i == iSel)
				FpUi::Fill(gc, cell, FpUi::Selection());
			const TApp& a = *iApps[i];
			// the tile: a colour of its own (from the UID), its initials
			const TUint h = TUint(a.iUid.iUid) * 2654435761u;
			const TRgb colour(0x40 + ((h >> 24) & 0x7F), 0x40 + ((h >> 16) & 0x7F), 0x40 + ((h >> 8) & 0x7F));
			const TRect t(TPoint(cell.iTl.iX + (cellW - tile) / 2, cell.iTl.iY + 6), TSize(tile, tile));
			FpUi::Fill(gc, t, colour);
			TBuf<2> initials;
			if (a.iCaption.Length())
				{
				initials.Append(a.iCaption[0]);
				initials.UpperCase();
				}
			FpUi::Text(gc, font, t, initials, 0, KRgbWhite);
			// the name, cut to the cell
			TPtrC name(a.iCaption);
			while (name.Length() > 1 && font.TextWidthInPixels(name) > cellW - 4)
				name.Set(name.Left(name.Length() - 1));
			const TRect nameBand(TPoint(cell.iTl.iX, t.iBr.iY + 2), TSize(cellW, FpUi::LineHeight(font)));
			FpUi::Text(gc, font, nameBand, name, 0, i == iSel ? KRgbWhite : FpUi::Text());
			}
		// over the grid, at its foot: the options, the question, or the last removal's line
		const TInt line = FpUi::LineHeight(font);
		if (iMode == EOptions)
			{
			const TInt k = OptionCount();
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - k * line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			for (TInt o = 0; o < k; ++o)
				{
				const TRect row(TPoint(box.iTl.iX, box.iTl.iY + o * line), TSize(box.Width(), line));
				if (o == iOptSel)
					FpUi::Fill(gc, row, FpUi::Selection());
				FpUi::Text(gc, font, row, o == 0 ? _L("Open") : _L("Remove"), -1, KRgbWhite);
				}
			}
		else if (iMode == EConfirm && iSel < n)
			{
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - 2 * line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			TBuf<80> q;
			q.Format(_L("Remove %S?"), &iApps[iSel]->iCaption);
			FpUi::Text(gc, font, TRect(box.iTl, TSize(box.Width(), line)), q, -1, KRgbWhite);
			FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX, box.iTl.iY + line), TSize(box.Width(), line)),
				iApps[iSel]->iJava ? _L("Its MIDlet suite is deleted") : _L("Its package's files are deleted"), -1,
				FpUi::Dim());
			}
		else if (iNote.Length())
			{
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			FpUi::Text(gc, font, box, iNote, -1, FpUi::Accent());
			}
		}

	RPointerArray<TApp> iApps;
	TInt iSel;
	TInt iTopRow;
	TBool iMenu;				// the menu is up (else the idle screen)
	enum TMode { EGrid, EOptions, EConfirm };
	TMode iMode;				// on the menu: the grid, its options, or the removal's question
	TInt iOptSel;
	TBuf<96> iNote;				// the last removal's line, shown until the next key
	TBool iBusy;				// a removal is running
	CApaAppListNotifier* iNotifier;
	CPeriodic* iRetry;
	CPeriodic* iCloseTimer;
	CPeriodic* iTick;
	TInt iClosing;				// the window group asked to close by End, 0 none
	};

class CHomeAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		// our own full-screen view: no resource file of our own, no S60 status pane or soft keys
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new(ELeave) CHomeView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		// End reaches this window group from any application (CHomeView::CloseFrontAppL)
		iEndCapture = iCoeEnv->RootWin().CaptureKey(EKeyNo, 0, 0);
		// Call too: from another application it brings this screen to the front (2026-11-30)
		iCallCapture = iCoeEnv->RootWin().CaptureKey(EKeyYes, 0, 0);
		RDebug::Printf("fphome: up (End captured: %d, Call: %d)", iEndCapture, iCallCapture);
		// "Memory" in the background: C: on the memory card, made once (apps/fpmem says when)
		RProcess mem;
		const TInt r = mem.Create(_L("fpmem.exe"), KNullDesC);
		RDebug::Printf("fphome: fpmem -> %d", r);
		if (r == KErrNone)
			{
			mem.SetPriority(EPriorityLow);
			mem.Resume();
			mem.Close();
			}
		}
	~CHomeAppUi()
		{
		if (iEndCapture > 0)
			iCoeEnv->RootWin().CancelCaptureKey(iEndCapture);
		if (iCallCapture > 0)
			iCoeEnv->RootWin().CancelCaptureKey(iCallCapture);
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
private:
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (iView)
			iView->Foreground(aForeground);
		}
	void HandleCommandL(TInt /*aCommand*/)
		{
		// the home screen never exits
		}
	CHomeView* iView;
	TInt32 iEndCapture;
	TInt32 iCallCapture;
	};

class CHomeDocument : public CAknDocument
	{
public:
	CHomeDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new(ELeave) CHomeAppUi; }
	};

class CHomeApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpHome; }
	CApaDocument* CreateDocumentL() { return new(ELeave) CHomeDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CHomeApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
