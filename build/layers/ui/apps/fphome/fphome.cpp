// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fphome.cpp -- FP_Symbian's home screen: the first application the starter runs (bootui.txt).
//
// A keypad phone's home screen (2026-11-30, docs/work-plan.md task 3), on the Symbian window server, without the S60
// status pane or soft-key bar (our own drawing, apps/common/fpui.h):
//   the idle screen   the time in large digits and the date. The soft keys, by the user's rule (no "Names": this
//                     phone has no contacts):
//                       left soft key    the file manager (S60's File manager)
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
//   End on this screen  (not in the menu or an application; 2026-12-06, the user's rule, in place of * held) the
//                     screen off: black, and the backlight off on the phone (KFpDisplayHalBacklight, lcd.cpp); and
//                     locked when the Settings lock (Lock code, or Automatic keypad lock not Off): the code lock, or
//                     the S60 keypad lock, unlocked as on S60 (left soft key, then *). Any key turns the screen on
//   automatic lock    after the Settings' "Automatic keypad lock" time without a key press (fpsettings.ini, read
//                     again when it changes; 2026-12-06), the keypad lock, or the code lock when "Lock code" is on
//   code lock         "Lock code" on: End, the automatic lock and the start show "Phone locked" here, in front;
//                     only the code (digits, Delete on the right soft key, OK on the left or the select key) leaves it
//   End (power)       anywhere: the application in front to the background and back here (captured; from
//                     2026-12-08, the user's decision; KEndCloses brings back closing it). Closing: asked first (TApaTask::EndTask); killed if it is still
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
#include <hal.h>
#include <e32svr.h>
#include <u32hal.h>
#include <fbs.h>
#include <akncapserverclient.h>
#include <e32property.h>
#include <aknkeylock.h>
#include "fpsettings.h"
#include "fpui.h"

const TUid KUidFpHome = { 0xE0FB0015 };
const TUid KUidFiles = { 0x101F84EB };		// S60's File manager (2026-12-07: it replaced Files, apps/fpexplorer)
const TUid KUidCalculator = { 0x10005902 };	// the right soft key on the home screen: S60's Calculator (calcsoft, 2026-12-06)
const TInt KWakeCheckUs = 250000;			// the screen off: how often a key press is looked for
const TInt KFpDisplayHalBacklight = 0x46500002;	// the phone's display driver (lcd.cpp): a1 0 off, 1 on
const TInt KAutoLockCheckUs = 5000000;		// how often the automatic lock looks at the time without a key press
// the Symbian^3 menu (app.homescreen's matrix menu, docs/ui-roadmap.md step 3): the select key opens it
const TUid KUidMatrixMenu = { 0x101F4CD2 };
// End closes the application in front (ETrue) or sends it to the background (EFalse, from 2026-12-08)
const TBool KEndCloses = EFalse;
// the event End sends the application it puts in the background (EEventUser and up; the same number in the
// Calendar's editor, n8.app.organizer.patch)
const TInt KFpEndKeyEvent = 0x46500100;
_LIT(KMatrixMenuExe, "matrixmenu.exe");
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
	const TText* iHebrew;	// with the device language Hebrew
	};
static const TAppName KNames[] =
	{
	{ 0xE0FB0032, (const TText*)L"Clock", (const TText*)L"שעון" },
	{ 0xE0FB0035, (const TText*)L"Notepad", (const TText*)L"הערות" },
	{ 0xE0FB0037, (const TText*)L"Snake", (const TText*)L"נחש" },
	{ 0xE0FB0062, (const TText*)L"PDF", (const TText*)L"PDF" },
	{ 0xE0FB0071, (const TText*)L"SysInfo", (const TText*)L"מידע מערכת" },
	{ 0xE0FB0080, (const TText*)L"Documents", (const TText*)L"מסמכים" },
	};

class CHomeView : public CCoeControl, public MApaAppListServObserver
	{
public:
	~CHomeView()
		{
		delete iNotifier;
		delete iRetry;
		delete iCloseTimer;
		delete iPrestart;
		delete iTick;
		delete iWakeTimer;
		delete iAutoLock;
		delete iWallpaper;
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
		// the starter's work, which this build has none of (2026-12-02):
		// 1. Active Applications: Avkon adds it to every Options menu, and AknCapServer shows the task list only
		//    after EnableTaskList (akncustcmds' CAknEnableAppsKeyAndGlobalNotes, a starter command). Until now the
		//    item did nothing (the phone)
		RAknUiServer akn;
		if (akn.Connect() == KErrNone)
			{
			RDebug::Printf("fphome: task list enabled -> %d", akn.EnableTaskList(ETrue));
			akn.Close();
			}
		// 1b. "global notes allowed", the starter's EnableGlobalNotes (avkonstartupextensionplugin.cpp): the boot is
		//     over. AknCapServer and the icon server's precaching wait for it. The icon server defines it
		//     (KPSUidUikon 0x101F8773, KUikGlobalNotesAllowed 6, UikonInternalPSKeys.h)
		RDebug::Printf("fphome: global notes allowed -> %d", RProperty::Set(TUid::Uid(0x101F8773), 6, 1));
		// the home screen's UID where the menu looks for it (KPSUidAiInformation 0x101FD657, KActiveIdleUid 1:
		// activeidle2domainpskeys.h): the menu's Options > Exit and its soft key Exit bring "the idle application" to
		// the front with it, and without it they did nothing (2026-12-03)
		{
		const TUid KAiInformation = { 0x101FD657 };
		RProperty::Define(KAiInformation, 1, RProperty::EInt);
		RDebug::Printf("fphome: the idle application's UID published -> %d",
			RProperty::Set(KAiInformation, 1, TInt(0xE0FB0015)));
		}
		// 1c. a new ROM: the menu's data from it, before the menu server starts (ResetMenuDataIfNewRom)
		TRAP_IGNORE(ResetMenuDataIfNewRomL());
		// 1d. the installed MIDlets as applications in apparc (apps/fpmidlet): those on a card put in meanwhile, and
		//     those of the ROM. Not waited for: the menu follows apparc's changes
		RProcess midlets;
		if (midlets.Create(_L("fpmidlet.exe"), _L("-sync")) == KErrNone)
			{
			midlets.Resume();
			midlets.Close();
			}
		// 2. the Symbian^3 menu starts in the background as soon as apparc's list is ready, as the starter does on
		//    the phones: its first opening took tens of seconds (the menu server builds its list then)
		iPrestart = CPeriodic::NewL(CActive::EPriorityLow);
		iPrestart->Start(3000000, 2000000, TCallBack(Prestart, this));
		// 3. our settings (fpsettings.ini): the automatic lock, always running (another application may be in
		//    front); and the code lock at the start, when there is a lock code
		ReloadSettings();
		iAutoLock = CPeriodic::NewL(CActive::EPriorityLow);
		iAutoLock->Start(KAutoLockCheckUs, KAutoLockCheckUs, TCallBack(AutoLockTick, this));
		if (iSettings.iLockCode && iSettings.iCodeHash)
			EnterCodeLock();
		}

	// the settings file again when it changed since it was last read (the Settings application writes it)
	void ReloadSettings()
		{
		TEntry e;
		const TBool there = iCoeEnv->FsSession().Entry(KFpSettingsFile, e) == KErrNone;
		if (there && e.iModified == iSettingsTime && iSettingsRead)
			return;
		iSettings.Load(iCoeEnv->FsSession());
		iSettingsTime = there ? e.iModified : TTime(0);
		iSettingsRead = ETrue;
		// the dark look (Settings > Display): this process keeps running, so FpUi's colours follow the file here
		if (!FpUi::Dark() != !iSettings.iDark)
			{
			FpUi::SetDark(iSettings.iDark);
			DrawDeferred();
			}
		// the background behind a menu or a query is faded: the window server's default maps it into 128..255, which
		// in the dark look made the dark background light grey (2026-12-06, the phone: Screen grabber's menu). Dark:
		// into 0..140, darker as S60's; light: the default (WriteDeviceData, this program's capability)
		iCoeEnv->WsSession().SetDefaultFadingParameters(iSettings.iDark ? 0 : 128, iSettings.iDark ? 140 : 255);
		// the phone's backlight (Settings > Display > Brightness): at the start, and after a change
		if (iSettings.iBrightness > 0)
			UserSvr::HalFunction(EHalGroupDisplay, KFpDisplayHalBrightness, (TAny*)iSettings.iBrightness, NULL);
		}

	// the automatic lock: the time without a key press (User::InactivityTime, which the window server resets on
	// every key) against the setting; once, until a key is pressed again
	static TInt AutoLockTick(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		self->ReloadSettings();
		const TInt limit = self->iSettings.iAutoLock;
		const TInt idle = User::InactivityTime().Int();
		if (limit <= 0 || idle < limit)
			{
			self->iAutoLocked = EFalse;
			return 1;
			}
		if (!self->iAutoLocked && !self->iCodeLock)
			{
			RDebug::Printf("fphome: %d s without a key: automatic lock", idle);
			self->iAutoLocked = ETrue;
			self->Lock();
			}
		return 1;
		}

	// the lock: the code lock when there is a lock code, the S60 keypad lock otherwise
	void Lock()
		{
		if (iSettings.iLockCode && iSettings.iCodeHash)
			{
			EnterCodeLock();
			return;
			}
		RAknKeyLock lock;
		if (lock.Connect() == KErrNone)
			{
			if (!lock.IsKeyLockEnabled())
				lock.EnableKeyLock();
			lock.Close();
			}
		}

	// the code lock: this screen in front, "Phone locked", until the code is typed
	void EnterCodeLock()
		{
		RDebug::Printf("fphome: code lock");
		iCodeLock = ETrue;
		iCodeWrong = EFalse;
		iCode.Zero();
		iMenu = EFalse;
		iCoeEnv->RootWin().SetOrdinalPosition(0);
		DrawDeferred();
		}

	// a key on the code lock: digits, Delete (right soft key), OK (left soft key, select); every other key nothing
	void CodeLockKey(TUint aCode)
		{
		if (aCode >= '0' && aCode <= '9')
			{
			if (iCode.Length() < iCode.MaxLength())
				iCode.Append(TChar(aCode));
			iCodeWrong = EFalse;
			}
		else if (aCode == EKeyDevice1 || aCode == EKeyBackspace)
			{
			if (iCode.Length())
				iCode.SetLength(iCode.Length() - 1);
			}
		else if ((aCode == EKeyDevice0 || FpUi::IsSelect(aCode)) && iCode.Length())
			{
			ReloadSettings();
			if (TFpSettings::Hash(iCode) == iSettings.iCodeHash)
				{
				RDebug::Printf("fphome: code lock: unlocked");
				iCodeLock = EFalse;
				}
			else
				{
				RDebug::Printf("fphome: code lock: wrong code");
				iCodeWrong = ETrue;
				}
			iCode.Zero();
			}
		DrawDeferred();
		}

	// The Menu Content Service loads its data from C: once it has saved a copy there, and from the ROM only when C:
	// has none: a ROM with new menu entries changed nothing on a phone whose C: (the card's C.IMG) kept an older copy
	// (2026-12-03: the Java entry showed as "fpjavaapps", with no icon). So when the ROM's version file
	// (Z:\resource\versions\sw.txt, new every build) differs from the one kept beside this program's data, the copy on
	// C: goes, and the menu starts from the ROM's. The user's own folders go with it; installed applications come back
	// into Applications (the menu's application scanner)
	void ResetMenuDataIfNewRomL()
		{
		_LIT(KRomVersion, "Z:\\resource\\versions\\sw.txt");
		_LIT(KKeptVersion, "C:\\private\\E0FB0015\\romver.txt");
		_LIT(KMenuData, "C:\\private\\200113dd\\content\\matrixmenudata.xml");
		_LIT(KMenuDataTemp, "C:\\private\\200113dd\\content\\matrixmenudata.$$$");
		RFs& fs = iCoeEnv->FsSession();
		TBuf8<128> rom, kept;
		RFile f;
		if (f.Open(fs, KRomVersion, EFileRead | EFileShareReadersOnly) != KErrNone)
			return;
		f.Read(rom);
		f.Close();
		if (f.Open(fs, KKeptVersion, EFileRead | EFileShareReadersOnly) == KErrNone)
			{
			f.Read(kept);
			f.Close();
			}
		if (kept == rom)
			return;
		const TInt d1 = fs.Delete(KMenuData);
		const TInt d2 = fs.Delete(KMenuDataTemp);
		RDebug::Printf("fphome: a new ROM: the menu's data on C: removed (%d %d)", d1, d2);
		fs.MkDirAll(KKeptVersion);
		if (f.Replace(fs, KKeptVersion, EFileWrite) == KErrNone)
			{
			f.Write(rom);
			f.Close();
			}
		}

	static TInt Prestart(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		TInt err = KErrNone;
		TRAP(err, err = self->PrestartMenuL());
		if (err != KErrNotReady)
			self->iPrestart->Cancel();	// started, already running, or failed: once is enough
		return 0;
		}

	// the menu in the background: KErrNotReady while apparc's list is being made (try again)
	TInt PrestartMenuL()
		{
		TApaTaskList tasks(iCoeEnv->WsSession());
		if (tasks.FindApp(KUidMatrixMenu).Exists())
			return KErrNone;
		RApaLsSession ls;
		User::LeaveIfError(ls.Connect());
		CleanupClosePushL(ls);
		ls.GetAllApps();
		TApaAppInfo info;
		if (ls.GetNextApp(info) == RApaLsSession::EAppListInvalid)
			{
			CleanupStack::PopAndDestroy(&ls);
			return KErrNotReady;
			}
		CApaCommandLine* cmd = CApaCommandLine::NewLC();
		cmd->SetExecutableNameL(KMatrixMenuExe);
		cmd->SetCommandL(EApaCommandBackground);
		const TInt err = ls.StartApp(*cmd);
		RDebug::Printf("fphome: the matrix menu started in the background -> %d", err);
		CleanupStack::PopAndDestroy(2, &ls);
		return err;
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
					a->iCaption = TPtrC(FpUi::Hebrew() ? KNames[i].iHebrew : KNames[i].iName);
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
		// the code lock takes every key (End and Call too: captured here)
		if (iCodeLock)
			{
			if (aType == EEventKey)
				CodeLockKey(aKey.iCode);
			return EKeyWasConsumed;
			}
		// the screen off: any key turns it on and goes no further (the keypad lock's own note shows as ever)
		if (iScreenOff)
			{
			if (aType == EEventKey)
				ScreenOn();
			return EKeyWasConsumed;
			}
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
		// End on this screen (in front, not our grid menu): the screen off, and locked when the Settings lock
		if (code == EKeyNo && !iMenu && iCoeEnv->WsSession().GetFocusWindowGroup() == iCoeEnv->RootWin().Identifier())
			{
			ScreenOff();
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
			StartUidL(KUidCalculator);
		else if (FpUi::IsSelect(aCode))
			{
			// the Symbian^3 menu; our own grid (iMenu) only when it cannot start
			if (StartMatrixMenuL() != KErrNone)
				{
				iMenu = ETrue;
				iMode = EGrid;
				DrawDeferred();
				}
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
		iNote.Format(FPTXT("Removing %S...", "מסיר את %S..."), &app->iCaption);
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
				iNote.Format(FPTXT("Removed %S", "%S הוסר"), &app->iCaption);
			else
				iNote.Format(FPTXT("Not removed (error %d)", "לא הוסר (שגיאה %d)"), r);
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
				iNote = FPTXT("Done", "בוצע");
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
				iNote.Format(FPTXT("Not removed (error %d)", "לא הוסר (שגיאה %d)"), r);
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
		// End in the menu goes back to the home screen and leaves the menu open, as on S60
		TApaTask menu = TApaTaskList(ws).FindApp(KUidMatrixMenu);
		if (menu.Exists() && menu.WgId() == front)
			{
			iCoeEnv->RootWin().SetOrdinalPosition(0);
			DrawDeferred();
			return;
			}
		// only an application is closed: a server's window group in front (the Options menu, Active applications,
		// a note: AknCapServer, the Uikon server) is not. Killing window group 2 (a server's) brought the kernel
		// down (K::Fault 4, the phone, 2026-12-03). End then only brings the home screen to the front
		if (!Closable(ws, front))
			{
			RDebug::Printf("fphome: End: window group %d is not an application, not closed", front);
			iCoeEnv->RootWin().SetOrdinalPosition(0);
			DrawDeferred();
			return;
			}
		// End sends the application to the background (the user's decision, 2026-12-08): it stays open and
		// shows in Active applications; Exit in its own Options closes it. KEndCloses brings back the old rule
		if (!KEndCloses)
			{
			RDebug::Printf("fphome: End: window group %d to the background", front);
			// first the application hears of it (2026-12-09): an open Calendar editor saves its entry and closes, as
			// on S60's red key (n8.app.organizer.patch, calenunifiededitor.cpp); others ignore an event they do not know
			TWsEvent endEvent;
			endEvent.SetType(KFpEndKeyEvent);
			endEvent.SetTimeNow();
			ws.SendEventToWindowGroup(front, endEvent);
			iCoeEnv->RootWin().SetOrdinalPosition(0);
			DrawDeferred();
			return;
			}
		RDebug::Printf("fphome: End: closing window group %d", task.WgId());
		task.EndTask();
		iClosing = task.WgId();
		// and the home screen to the front, as End does on S60 (not the menu, which stays open behind)
		iCoeEnv->RootWin().SetOrdinalPosition(0);
		DrawDeferred();
		if (!iCloseTimer)
			iCloseTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iCloseTimer->Cancel();
		iCloseTimer->Start(KCloseWaitUs, KCloseWaitUs, TCallBack(KillIfStill, this));
		}

	// the screen off (End on this screen): black, the backlight off (the phone), and locked when the Settings lock:
	// a lock code, or an automatic keypad lock time
	void ScreenOff()
		{
		ReloadSettings();
		const TBool lock = (iSettings.iLockCode && iSettings.iCodeHash) || iSettings.iAutoLock > 0;
		RDebug::Printf("fphome: End: screen off%s", lock ? ", locked" : "");
		if (lock)
			Lock();
		iScreenOff = ETrue;
		iOffAt.UniversalTime();
		DrawNow();
		UserSvr::HalFunction(EHalGroupDisplay, KFpDisplayHalBacklight, (TAny*)0, NULL);
		// a key the keypad lock takes never comes here: the inactivity time, which every key resets, says it
		if (!iWakeTimer)
			iWakeTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iWakeTimer->Cancel();
		iWakeTimer->Start(KWakeCheckUs, KWakeCheckUs, TCallBack(WakeCheck, this));
		}

	void ScreenOn()
		{
		if (!iScreenOff)
			return;
		RDebug::Printf("fphome: screen on");
		iScreenOff = EFalse;
		if (iWakeTimer)
			iWakeTimer->Cancel();
		UserSvr::HalFunction(EHalGroupDisplay, KFpDisplayHalBacklight, (TAny*)1, NULL);
		DrawDeferred();
		}

	// a key since the screen went off (End's own key-up aside): the inactivity time shorter than the time off
	static TInt WakeCheck(TAny* aSelf)
		{
		CHomeView* self = static_cast<CHomeView*>(aSelf);
		TTime now;
		now.UniversalTime();
		TTimeIntervalSeconds off;
		now.SecondsFrom(self->iOffAt, off);
		if (off.Int() >= 2 && User::InactivityTime().Int() < off.Int() - 1)
			self->ScreenOn();
		return 1;
		}

	// an application End may close: one apparc lists and does not hide (not this screen, not the menu, not a
	// server), or the Java runtime (a MIDlet's window group has no apparc name)
	static TBool Closable(RWsSession& aWs, TInt aWgId)
		{
		TThreadId tid;
		if (aWs.GetWindowGroupClientThreadId(aWgId, tid) != KErrNone)
			return EFalse;
		RThread thread;
		if (thread.Open(tid) != KErrNone)
			return EFalse;
		RProcess process;
		TInt err = thread.Process(process);
		thread.Close();
		if (err != KErrNone)
			return EFalse;
		TFileName file(process.FileName());
		const TUid uid = TUid::Uid(process.SecureId().iId);
		process.Close();
		if (TParsePtrC(file).Name().CompareF(_L("fpjava")) == 0)
			return ETrue;
		if (uid == KUidMatrixMenu)
			return EFalse;
		RApaLsSession ls;
		if (ls.Connect() != KErrNone)
			return EFalse;
		TApaAppCapabilityBuf cap;
		err = ls.GetAppCapability(cap, uid);
		ls.Close();
		return err == KErrNone && !cap().iAppIsHidden;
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
				if ((*ids)[i] == self->iClosing && Closable(ws, self->iClosing))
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

	// the matrix menu: to the front when it runs (it stays open behind the home screen, as on S60), else started
	TInt StartMatrixMenuL()
		{
		TApaTaskList tasks(iCoeEnv->WsSession());
		TApaTask running = tasks.FindApp(KUidMatrixMenu);
		if (running.Exists())
			{
			running.BringToForeground();
			return KErrNone;
			}
		RApaLsSession ls;
		User::LeaveIfError(ls.Connect());
		CleanupClosePushL(ls);
		// apparc's list must be complete first: CEikonEnv asks apparc for the menu's details (its resource file), and
		// apparc holds that request until its scan has ended. With a memory card that took minutes on the phone
		// (2026-12-02: it scans E: too), and the menu ended with KErrNotFound meanwhile. GetNextApp does not wait:
		// EAppListInvalid while the list is being made. Until then, our own grid
		ls.GetAllApps();
		TApaAppInfo info;
		const TInt listed = ls.GetNextApp(info);
		if (listed == RApaLsSession::EAppListInvalid)
			{
			RDebug::Printf("fphome: the app list is not ready yet: our grid");
			CleanupStack::PopAndDestroy(&ls);
			return KErrNotReady;
			}
		CApaCommandLine* cmd = CApaCommandLine::NewLC();
		cmd->SetExecutableNameL(KMatrixMenuExe);
		cmd->SetCommandL(EApaCommandRun);
		const TInt err = ls.StartApp(*cmd);
		RDebug::Printf("fphome: start the matrix menu -> %d", err);
		CleanupStack::PopAndDestroy(2, &ls);
		return err;
		}

	// the file manager: S60's File manager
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
		if (iScreenOff)
			{
			CWindowGc& gc = SystemGc();
			FpUi::Fill(gc, Rect(), KRgbBlack);
			return;
			}
		if (iMenu)
			DrawMenu();
		else
			DrawIdle();
		}

	// a seven-segment digit with rounded segments, for the home screen's clock (FpUi::SegmentDigit draws square ones)
	static void RoundDigit(CWindowGc& aGc, const TRect& aBox, TInt aT, TInt aDigit, TRgb aColour)
		{
		// segments a..g as bits: a top, b top right, c bottom right, d bottom, e bottom left, f top left, g middle
		static const TUint8 KSeg[11] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40 };
		if (aDigit < 0 || aDigit > 10)
			return;
		const TUint8 m = KSeg[aDigit];
		const TInt x0 = aBox.iTl.iX, y0 = aBox.iTl.iY, w = aBox.Width(), h = aBox.Height(), mid = y0 + h / 2;
		const TSize corner(aT, aT);
		TRect seg[7] =
			{
			TRect(x0 + aT, y0, x0 + w - aT, y0 + aT),					// a
			TRect(x0 + w - aT, y0 + aT / 2, x0 + w, mid),				// b
			TRect(x0 + w - aT, mid, x0 + w, y0 + h - aT / 2),			// c
			TRect(x0 + aT, y0 + h - aT, x0 + w - aT, y0 + h),			// d
			TRect(x0, mid, x0 + aT, y0 + h - aT / 2),					// e
			TRect(x0, y0 + aT / 2, x0 + aT, mid),						// f
			TRect(x0 + aT, mid - aT / 2, x0 + w - aT, mid + aT / 2 + aT % 2)	// g
			};
		aGc.SetPenStyle(CGraphicsContext::ENullPen);
		aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		for (TInt i = 0; i < 7; ++i)
			{
			if (!(m & (1 << i)))
				continue;
			aGc.SetBrushColor(aColour);
			aGc.DrawRoundRect(seg[i], corner);
			}
		aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		}

	// the battery as HAL reports it (HALData::EPowerBatteryStatus); -1 when it says nothing: this board has no
	// battery driver yet, and the indicator shows "unknown" rather than a level it does not know
	static TInt BatteryBars()
		{
		TInt status = 0;
		if (HAL::Get(HALData::EPowerBatteryStatus, status) != KErrNone)
			return -1;
		switch (status)
			{
		case HALData::EPowerBatteryStatus_Good:		return 4;
		case HALData::EPowerBatteryStatus_Low:		return 2;
		case HALData::EPowerBatteryStatus_Replace:	return 1;
		case HALData::EPowerBatteryStatus_Zero:		return 0;
		default:							return -1;
			}
		}

	// the home screen, an S60 standby screen (2026-12-02): a wallpaper gradient, the status band with the signal
	// (no network yet: dim bars and a red cross) and the battery, a large clock and the date, the soft keys
	// the Gallery's wallpaper: loaded when the file is new or changed, dropped when it is gone
	void RefreshWallpaper()
		{
		_LIT(KWallpaper, "C:\\Data\\fpwallpaper.mbm");
		TEntry e;
		if (iCoeEnv->FsSession().Entry(KWallpaper, e) != KErrNone)
			{
			delete iWallpaper;
			iWallpaper = NULL;
			return;
			}
		if (iWallpaper && e.iModified == iWallpaperTime)
			return;
		delete iWallpaper;
		iWallpaper = new CFbsBitmap;
		if (iWallpaper && iWallpaper->Load(KWallpaper) == KErrNone)
			iWallpaperTime = e.iModified;
		else
			{
			delete iWallpaper;
			iWallpaper = NULL;
			}
		}

	void DrawIdle() const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TRect all = Rect();
		const TInt band = FpUi::LineHeight(font);
		// the wallpaper: a deep blue gradient, lighter towards the clock
		const TInt h = all.Height();
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		for (TInt y = 0; y < h; ++y)
			{
			// 0..h: #2A6BB8 at 35 % (behind the clock), #0E2545 at the top and the bottom
			const TInt d = Abs(y - h * 35 / 100) * 100 / (h * 65 / 100);
			gc.SetPenColor(FpUi::Mix(TRgb(0x2A, 0x6B, 0xB8), TRgb(0x0E, 0x25, 0x45), Min(d, 100), 100));
			gc.DrawLine(TPoint(all.iTl.iX, all.iTl.iY + y), TPoint(all.iBr.iX, all.iTl.iY + y));
			}
		// the wallpaper the Gallery set (apps/fpgallery), over the gradient: read again when the file changes
		const_cast<CHomeView*>(this)->RefreshWallpaper();
		if (iWallpaper)
			gc.DrawBitmap(all, iWallpaper);
		const TRgb light(0xF2, 0xF6, 0xFB), soft(0xB9, 0xCB, 0xE2);
		// the status band: the signal and the battery (no title: the user, 2026-12-03)
		const TRect status(all.iTl, TSize(all.Width(), band));
		// signal: an antenna, five rising bars (dim) and, with no network, a red cross
		const TInt sb = status.iBr.iY - 4;
		gc.SetPenColor(light);
		gc.DrawLine(TPoint(6, sb), TPoint(6, sb - 11));
		gc.DrawLine(TPoint(3, sb - 11), TPoint(6, sb - 7));
		gc.DrawLine(TPoint(9, sb - 11), TPoint(6, sb - 7));
		for (TInt i = 0; i < 5; ++i)
			{
			const TInt bh = 3 + 2 * i;
			FpUi::Fill(gc, TRect(TPoint(11 + 4 * i, sb - bh), TSize(3, bh)), TRgb(0x5A, 0x6E, 0x88));
			}
		gc.SetPenColor(TRgb(0xE5, 0x39, 0x35));
		gc.SetPenSize(TSize(2, 2));
		gc.DrawLine(TPoint(14, sb - 10), TPoint(26, sb + 1));
		gc.DrawLine(TPoint(26, sb - 10), TPoint(14, sb + 1));
		gc.SetPenSize(TSize(1, 1));
		// battery: its outline, and the level HAL gives, or a "?" when it gives none
		const TRect battery(TPoint(status.iBr.iX - 28, status.iTl.iY + (band - 11) / 2), TSize(21, 11));
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.SetPenColor(light);
		gc.DrawRoundRect(battery, TSize(2, 2));
		FpUi::Fill(gc, TRect(TPoint(battery.iBr.iX, battery.iTl.iY + 3), TSize(2, 5)), light);
		const TInt bars = BatteryBars();
		if (bars < 0)
			FpUi::Text(gc, font, battery, _L("?"), 0, soft);
		else
			for (TInt i = 0; i < bars; ++i)
				FpUi::Fill(gc, TRect(TPoint(battery.iTl.iX + 2 + 4 * i, battery.iTl.iY + 2), TSize(3, 7)),
					bars <= 1 ? TRgb(0xE5, 0x39, 0x35) : TRgb(0x4C, 0xD9, 0x64));
		// the clock: HH:MM in rounded segments, a soft shadow below
		TTime now;
		now.HomeTime();
		const TDateTime dt = now.DateTime();
		// the time and date as they are, whatever the year: "Time not set" for a year before 2020 stayed after the time
		// was set in Settings with the date query's year left as it was (the phone, 2026-12-06)
		const TBool set = ETrue;
		const TInt dw = 40, dh = 74, t = 8, gap = 9, colon = 14;
		// the width as drawn: four digits, a gap after each of the first two, the colon and a gap after it, and the gap
		// before the last digit (3 gaps counted before: the clock sat a few pixels right of centre, 2026-12-03)
		const TInt total = 4 * dw + 4 * gap + colon;
		const TInt x0 = all.iTl.iX + (all.Width() - total) / 2;
		const TInt y = all.iTl.iY + h * 35 / 100 - dh / 2;
		const TInt digits[4] = { dt.Hour() / 10, dt.Hour() % 10, dt.Minute() / 10, dt.Minute() % 10 };
		for (TInt pass = 0; pass < 2; ++pass)
			{
			const TInt off = pass ? 0 : 2;
			const TRgb colour = pass ? light : TRgb(0x08, 0x18, 0x30);
			TInt x = x0 + off;
			for (TInt i = 0; i < 4; ++i)
				{
				if (i == 2)
					{
					gc.SetPenStyle(CGraphicsContext::ENullPen);
					gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
					gc.SetBrushColor(colour);
					gc.DrawEllipse(TRect(TPoint(x + 3, y + off + dh / 3 - 4), TSize(8, 8)));
					gc.DrawEllipse(TRect(TPoint(x + 3, y + off + 2 * dh / 3 - 4), TSize(8, 8)));
					gc.SetBrushStyle(CGraphicsContext::ENullBrush);
					gc.SetPenStyle(CGraphicsContext::ESolidPen);
					x += colon + gap;
					}
				RoundDigit(gc, TRect(x, y + off, x + dw, y + off + dh), t, set ? digits[i] : 10, colour);
				x += dw + gap;
				}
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
		static const TText* const KDaysHe[7] =
			{ (const TText*)L"יום שני", (const TText*)L"יום שלישי", (const TText*)L"יום רביעי", (const TText*)L"יום חמישי",
			  (const TText*)L"יום שישי", (const TText*)L"שבת", (const TText*)L"יום ראשון" };
		static const TText* const KMonthsHe[12] =
			{ (const TText*)L"בינואר", (const TText*)L"בפברואר", (const TText*)L"במרץ", (const TText*)L"באפריל",
			  (const TText*)L"במאי", (const TText*)L"ביוני", (const TText*)L"ביולי", (const TText*)L"באוגוסט",
			  (const TText*)L"בספטמבר", (const TText*)L"באוקטובר", (const TText*)L"בנובמבר", (const TText*)L"בדצמבר" };
		const TBool he = FpUi::Hebrew();	// "יום שני", "8 בדצמבר 2026"
		const TRect dayBand(TPoint(all.iTl.iX, y + dh + 14), TSize(all.Width(), band));
		const TRect dateBand(TPoint(all.iTl.iX, dayBand.iBr.iY), TSize(all.Width(), band));
		if (set)
			{
			TBuf<32> date;
			const TPtrC month(he ? KMonthsHe[dt.Month()] : KMonths[dt.Month()]);
			date.Format(_L("%d %S %d"), dt.Day() + 1, &month, dt.Year());
			FpUi::Text(gc, font, dayBand, TPtrC(he ? KDaysHe[now.DayNoInWeek()] : KDays[now.DayNoInWeek()]), 0, light);
			FpUi::Text(gc, font, dateBand, date, 0, soft);
			}
		else
			FpUi::Text(gc, font, dayBand, FPTXT("Time not set", "השעה לא נקבעה"), 0, soft);
		// the code lock: a panel over the clock, "Phone locked", the code as stars
		if (iCodeLock)
			{
			const TRect panel(all.iTl.iX + 12, all.iTl.iY + band + 30, all.iBr.iX - 12, all.iTl.iY + band + 30 + 4 * band);
			FpUi::PopupPanel(gc, panel);
			TRect line(panel.iTl.iX, panel.iTl.iY + 8, panel.iBr.iX, panel.iTl.iY + 8 + band);
			FpUi::Text(gc, font, line, FPTXT("Phone locked", "הטלפון נעול"), 0, FpUi::Strong());
			line.Move(0, band);
			FpUi::Text(gc, font, line, iCodeWrong ? FPTXT("Wrong code", "קוד שגוי") : FPTXT("Enter lock code:", "הזן קוד נעילה:"), 0,
				iCodeWrong ? FpUi::Accent() : FpUi::Text());
			line.Move(0, band);
			TBuf<8> stars;
			stars.Fill('*', iCode.Length());
			FpUi::Text(gc, font, line, stars, 0, FpUi::Strong());
			}
		// the soft keys on a dark translucent band
		const TRect soft_(TPoint(all.iTl.iX, all.iBr.iY - band), all.iBr);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		for (TInt yy = soft_.iTl.iY; yy < soft_.iBr.iY; ++yy)
			{
			gc.SetPenColor(FpUi::Mix(TRgb(0x12, 0x2D, 0x52), TRgb(0x06, 0x12, 0x24), yy - soft_.iTl.iY, band));
			gc.DrawLine(TPoint(soft_.iTl.iX, yy), TPoint(soft_.iBr.iX, yy));
			}
		gc.SetPenColor(TRgb(0x3A, 0x5F, 0x90));
		gc.DrawLine(soft_.iTl, TPoint(soft_.iBr.iX, soft_.iTl.iY));
		// the three labels in a font they fit in side by side: with the system font DejaVu Sans Condensed (the
		// Hebrew letters, 2026-12-03) "Menu" was drawn over "Calculator"
		CWsScreenDevice& dev = *iCoeEnv->ScreenDevice();
		TFontSpec spec = font.FontSpecInTwips();
		CFont* small = NULL;
		const CFont* keys = &font;
		for (TInt tries = 0; tries < 8; ++tries)
			{
			// "Menu" is centred, the other two at the edges (FpUi::Text): the room on the narrower side of it
			const TInt half = (soft_.Width() - keys->TextWidthInPixels(FPTXT("Menu", "תפריט"))) / 2;
			const TInt side = Max(keys->TextWidthInPixels(FPTXT("Files", "קבצים")), keys->TextWidthInPixels(FPTXT("Calculator", "מחשבון")));
			if (half - 6 - side >= 8)
				break;
			spec.iHeight = spec.iHeight * 9 / 10;
			CFont* next = NULL;
			if (dev.GetNearestFontInTwips(next, spec) != KErrNone || !next)
				break;
			if (small)
				dev.ReleaseFont(small);
			small = next;
			keys = small;
			}
		if (iCodeLock)
			{
			FpUi::Text(gc, *keys, soft_, FPTXT("OK", "אישור"), -1, light);
			FpUi::Text(gc, *keys, soft_, FPTXT("Delete", "מחק"), 1, light);
			}
		else
			{
			FpUi::Text(gc, *keys, soft_, FPTXT("Files", "קבצים"), -1, light);
			FpUi::Text(gc, *keys, soft_, FPTXT("Menu", "תפריט"), 0, light);
			FpUi::Text(gc, *keys, soft_, FPTXT("Calculator", "מחשבון"), 1, light);
			}
		if (small)
			dev.ReleaseFont(small);
		}

	void DrawMenu() const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TPtrC left(FPTXT("Options", "אפשרויות")), right(FPTXT("Back", "חזור"));
		if (iMode == EOptions)
			left.Set(FPTXT("Select", "בחר"));
		else if (iMode == EConfirm)
			{
			left.Set(FPTXT("Remove", "הסר"));
			right.Set(FPTXT("Cancel", "ביטול"));
			}
		const TRect body = FpUi::Frame(gc, Rect(), font, FPTXT("Menu", "תפריט"), left, right);
		const TInt n = iApps.Count();
		if (!n)
			{
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), FpUi::LineHeight(font))),
					FPTXT("No applications", "אין יישומים"), 0, FpUi::Dim());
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
				FpUi::Highlight(gc, cell);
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
			FpUi::Text(gc, font, nameBand, name, 0, i == iSel ? FpUi::SelectedText() : FpUi::Text());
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
					FpUi::Highlight(gc, row);
				FpUi::Text(gc, font, row, o == 0 ? FPTXT("Open", "פתח") : FPTXT("Remove", "הסר"), FpUi::Leading(), FpUi::Text());
				}
			}
		else if (iMode == EConfirm && iSel < n)
			{
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - 2 * line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			TBuf<80> q;
			q.Format(FPTXT("Remove %S?", "להסיר את %S?"), &iApps[iSel]->iCaption);
			FpUi::Text(gc, font, TRect(box.iTl, TSize(box.Width(), line)), q, FpUi::Leading(), FpUi::Text());
			FpUi::Text(gc, font, TRect(TPoint(box.iTl.iX, box.iTl.iY + line), TSize(box.Width(), line)),
				iApps[iSel]->iJava ? FPTXT("Its MIDlet suite is deleted", "חבילת ה-MIDlet שלו תימחק") : FPTXT("Its package's files are deleted", "קובצי החבילה שלו יימחקו"), FpUi::Leading(),
				FpUi::Dim());
			}
		else if (iNote.Length())
			{
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			FpUi::Text(gc, font, box, iNote, FpUi::Leading(), FpUi::Accent());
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
	CPeriodic* iPrestart;	// starts the menu in the background (PrestartMenuL)
	CPeriodic* iRetry;
	CPeriodic* iCloseTimer;
	CPeriodic* iTick;
	CPeriodic* iWakeTimer;		// the screen off: looks for a key (WakeCheck)
	TBool iScreenOff;			// End on this screen: black, the backlight off
	TTime iOffAt;
	CPeriodic* iAutoLock;		// the automatic lock's check (AutoLockTick)
	TFpSettings iSettings;		// fpsettings.ini, as last read
	TTime iSettingsTime;		// its time then
	TBool iSettingsRead;
	TBool iAutoLocked;			// the automatic lock done, until a key is pressed
	TBool iCodeLock;			// "Phone locked": the code is asked
	TBool iCodeWrong;			// the last code typed was wrong
	TBuf<8> iCode;				// the code being typed
	TInt iClosing;				// the window group asked to close by End, 0 none
	CFbsBitmap* iWallpaper;		// the Gallery's wallpaper (C:\Data\fpwallpaper.mbm), NULL: the gradient
	TTime iWallpaperTime;		// that file's time when it was loaded
	};

class CHomeAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		// our own full-screen view: no resource file of our own, no S60 status pane or soft keys
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		// the home screen is not an application to switch to: not in Active applications, where it showed as an
		// empty square (2026-12-03)
		HideApplicationFromFSW(ETrue);
		StartMemoryAndWait();
		iView = new(ELeave) CHomeView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		// End reaches this window group from any application (CHomeView::CloseFrontAppL)
		iEndCapture = iCoeEnv->RootWin().CaptureKey(EKeyNo, 0, 0);
		// Call too: from another application it brings this screen to the front (2026-11-30)
		iCallCapture = iCoeEnv->RootWin().CaptureKey(EKeyYes, 0, 0);
		// and their key down/up events: without these the application in front still got End's down event, and a
		// list with a find pane (File manager's folders) opened its search field before going to the background
		iEndUpDown = iCoeEnv->RootWin().CaptureKeyUpAndDowns(EStdKeyNo, 0, 0);
		iCallUpDown = iCoeEnv->RootWin().CaptureKeyUpAndDowns(EStdKeyYes, 0, 0);
		RDebug::Printf("fphome: up (End captured: %d, Call: %d)", iEndCapture, iCallCapture);
		}

	// "Memory": C: from the memory card (E:\FPSYM\C.IMG, apps/fpmem). Waited for, up to 10 s, before the view is
	// made: the view resets the menu's data on C: when the ROM is new, and that has to happen on the C: that stays.
	// It ran first before, on the RAM drive, and fpmem then put the card's C: with the old menu back (2026-12-03:
	// the Gallery missing from the menu with a card, as "fpjavaapps" stayed in it before)
	void StartMemoryAndWait()
		{
		RProcess mem;
		const TInt r = mem.Create(_L("fpmem.exe"), KNullDesC);
		RDebug::Printf("fphome: fpmem -> %d", r);
		if (r != KErrNone)
			return;
		TRequestStatus done;
		mem.Logon(done);
		mem.Resume();
		RTimer timer;
		TRequestStatus timeout;
		const TBool timed = timer.CreateLocal() == KErrNone;
		if (timed)
			timer.After(timeout, 10000000);
		User::WaitForRequest(done, timed ? timeout : done);
		if (done == KRequestPending)
			{
			mem.LogonCancel(done);
			User::WaitForRequest(done);
			RDebug::Printf("fphome: fpmem still running after 10 s, going on");
			}
		else
			RDebug::Printf("fphome: fpmem ended %d", done.Int());
		if (timed)
			{
			timer.Cancel();
			User::WaitForRequest(timeout);
			timer.Close();
			}
		mem.Close();
		}
	~CHomeAppUi()
		{
		if (iEndCapture > 0)
			iCoeEnv->RootWin().CancelCaptureKey(iEndCapture);
		if (iCallCapture > 0)
			iCoeEnv->RootWin().CancelCaptureKey(iCallCapture);
		if (iEndUpDown > 0)
			iCoeEnv->RootWin().CancelCaptureKeyUpAndDowns(iEndUpDown);
		if (iCallUpDown > 0)
			iCoeEnv->RootWin().CancelCaptureKeyUpAndDowns(iCallUpDown);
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
	TInt32 iEndUpDown;
	TInt32 iCallUpDown;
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
