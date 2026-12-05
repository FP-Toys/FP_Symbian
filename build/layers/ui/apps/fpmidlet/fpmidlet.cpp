// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmidlet.cpp -- every installed MIDlet as an application of its own, in the menu's Applications folder
// (2026-12-03, the user: no separate Java application; a game is an application like any other).
//
// apparc's non-native applications, the way S60 registers its Java applications (apparc's classic path: this build
// has no USIF, shims/no_usif.h). Each MIDlet is registered with the MIDlet type, its name, the Java icon and, as its
// opaque data, its suite folder and class. apparc starts this program (the type's native executable) with the
// MIDlet's command line, and this starts fpjava as fphome did:
//   fpjava.exe -home <suite>/home -1 <class> <suite>/app.jad -classpathext <suite>/app.jar
//
//   fpmidlet.exe -sync     the registrations to match the installed suites (<drive>:\fpjava\<suite>\midlets.txt on
//                          C:, E: and Z:, which fpinstall writes): new MIDlets in, gone ones out. fphome runs it at
//                          boot, fpinstall after installing or removing a suite
//   fpmidlet.exe           (from apparc) start the MIDlet whose command line this is
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <apgcli.h>
#include <apacmdln.h>
#include <apgicnflpartner.h>
#include <fbs.h>
#include <imageconversion.h>

namespace
{
const TUid KUidMidletType = { 0xE0FB0083 };		// the MIDlet application type (ours)
_LIT(KNativeExe, "fpmidlet.exe");
_LIT(KJavaExe, "fpjava.exe");
_LIT(KJavaFolder, "?:\\fpjava\\");
_LIT(KJavaIcon, "Z:\\resource\\apps\\fp_java.mif");
_LIT(KIconCopy, "C:\\private\\E0FB0082\\i%08x.mif");
_LIT(KIconMbm, "C:\\private\\E0FB0082\\i%08x.mbm");
_LIT(KIconCopies, "C:\\private\\E0FB0082\\i*.*");
const TInt KMaxMidletList = 4096;
const TInt KMaxMidlets = 64;

// one MIDlet of an installed suite
// (an RArray entry: at most 640 bytes, USER 129 beyond; about 470 here)
struct TMidlet
	{
	TUid iUid;
	TBuf<48> iName;
	TBuf<100> iClass;
	TBuf<64> iSuite;		// <drive>:\fpjava\<suite>\ (about 20 characters)
	TInt iIndex;			// its line in the suite's list, from 1
	};

// a MIDlet's application UID: 0xE1 and 24 bits of an FNV-1a hash of its suite folder and class (stable across
// reinstalls of the same suite)
TUid MidletUid(const TDesC& aSuite, const TDesC& aClass)
	{
	TUint32 h = 2166136261u;
	for (TInt i = 0; i < aSuite.Length(); ++i)
		h = (h ^ TUint32(TChar(aSuite[i]).GetLowerCase())) * 16777619u;
	for (TInt i = 0; i < aClass.Length(); ++i)
		h = (h ^ TUint32(aClass[i])) * 16777619u;
	return TUid::Uid(TInt(0xE1000000u | (h & 0x00FFFFFFu)));
	}

// the "logical executable" apparc keeps for the MIDlet: a name inside its suite's folder, so that the menu's
// Uninstall (fpinstall -remove <it>) finds the suite
void LogicalName(const TMidlet& aMidlet, TDes& aName)
	{
	aName.Copy(aMidlet.iSuite);
	// with an extension: apparc drops a non-native registration whose app_file has no path or no extension
	// (CApaAppInfoReader::ReadMandatoryInfoL, KErrCorrupt), and the MIDlet never reached the menu (2026-12-03)
	aName.AppendFormat(_L("midlet%d.jad"), aMidlet.iIndex);
	}

// <drive>:\fpjava\<suite>\midlets.txt (UTF-16: the suite's name, then "name<TAB>class<TAB>icon" lines)
void AddSuitesL(RFs& aFs, TText aDrive, RArray<TMidlet>& aMidlets)
	{
	TFileName folder(KJavaFolder);
	folder[0] = aDrive;
	CDir* dirs = NULL;
	if (aFs.GetDir(folder, KEntryAttDir | KEntryAttMatchExclusive, ESortNone, dirs) != KErrNone)
		return;
	CleanupStack::PushL(dirs);
	for (TInt i = 0; i < dirs->Count() && aMidlets.Count() < KMaxMidlets; ++i)
		{
		TFileName suite(folder);
		suite.Append((*dirs)[i].iName);
		suite.Append('\\');
		TFileName list(suite);
		list.Append(_L("midlets.txt"));
		RFile f;
		if (f.Open(aFs, list, EFileRead | EFileShareReadersOnly) != KErrNone)
			continue;
		CleanupClosePushL(f);
		TInt size = 0;
		f.Size(size);
		HBufC8* b = HBufC8::NewLC(Min(size, KMaxMidletList) & ~1);
		TPtr8 bp = b->Des();
		User::LeaveIfError(f.Read(bp));
		TPtrC text(reinterpret_cast<const TUint16*>(bp.Ptr()), bp.Length() / 2);
		if (text.Length() && text[0] == 0xFEFF)
			text.Set(text.Mid(1));
		TInt index = 0;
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
			if (suite.Length() > TMidlet().iSuite.MaxLength())
				continue;
			TMidlet m;
			m.iName = line.Left(Min(tab, m.iName.MaxLength()));
			m.iClass = cls.Left(Min(cls.Length(), m.iClass.MaxLength()));
			m.iSuite = suite;
			m.iIndex = ++index;
			m.iUid = MidletUid(suite, m.iClass);
			aMidlets.AppendL(m);
			}
		CleanupStack::PopAndDestroy(2, &f);
		}
	CleanupStack::PopAndDestroy(dirs);
	}

TBool BaflExists(RFs& aFs, const TDesC& aFile)
	{
	TEntry e;
	return aFs.Entry(aFile, e) == KErrNone;
	}

// waits in the active scheduler for one request (the image decoder's)
class CWaitOne : public CActive
	{
public:
	CWaitOne() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); }
	~CWaitOne() { Cancel(); }
	TRequestStatus& Status() { return iStatus; }
	TInt Wait() { SetActive(); iWait.Start(); return iStatus.Int(); }
private:
	void RunL() { iWait.AsyncStop(); }
	void DoCancel() {}
	CActiveSchedulerWait iWait;
	};

// a PNG -> an MBM with the picture and its mask (the PNG's transparency; all shown when it has none)
void PngToMbmL(RFs& aFs, const TDesC& aPng, const TDesC& aMbm)
	{
	CActiveScheduler* scheduler = NULL;
	if (!CActiveScheduler::Current())
		{
		scheduler = new (ELeave) CActiveScheduler;
		CActiveScheduler::Install(scheduler);
		}
	CleanupStack::PushL(scheduler);
	User::LeaveIfError(RFbsSession::Connect());
	CImageDecoder* dec = CImageDecoder::FileNewL(aFs, aPng);
	CleanupStack::PushL(dec);
	const TFrameInfo& info = dec->FrameInfo(0);
	const TSize size = info.iOverallSizeInPixels;
	const TBool transparent = (info.iFlags & TFrameInfo::ETransparencyPossible) != 0;
	CFbsBitmap* bmp = new (ELeave) CFbsBitmap;
	CleanupStack::PushL(bmp);
	User::LeaveIfError(bmp->Create(size, EColor16M));
	CFbsBitmap* mask = new (ELeave) CFbsBitmap;
	CleanupStack::PushL(mask);
	User::LeaveIfError(mask->Create(size, transparent && (info.iFlags & TFrameInfo::EAlphaChannel) ? EGray256 : EGray2));
	CWaitOne* wait = new (ELeave) CWaitOne;
	CleanupStack::PushL(wait);
	if (transparent)
		dec->Convert(&wait->Status(), *bmp, *mask);
	else
		dec->Convert(&wait->Status(), *bmp);
	User::LeaveIfError(wait->Wait());
	if (!transparent)
		{
		mask->LockHeap();
		Mem::Fill(mask->DataAddress(), CFbsBitmap::ScanLineLength(size.iWidth, EGray2) * size.iHeight, 0xFF);
		mask->UnlockHeap();
		}
	TFileName b(aMbm), m(aMbm);
	b.Append(_L(".b"));
	m.Append(_L(".m"));
	User::LeaveIfError(bmp->Save(b));
	User::LeaveIfError(mask->Save(m));
	const TDesC* sources[2] = { &b, &m };
	TInt32 ids[2] = { 0, 0 };
	TRAPD(err, CFbsBitmap::StoreL(aMbm, 2, sources, ids));
	aFs.Delete(b);
	aFs.Delete(m);
	User::LeaveIfError(err);
	CleanupStack::PopAndDestroy(4, dec);	// wait, mask, bmp, dec
	RFbsSession::Disconnect();
	if (scheduler)
		CActiveScheduler::Install(NULL);
	CleanupStack::PopAndDestroy(scheduler);
	}

void RegisterL(RApaLsSession& aLs, RFs& aFs, const TMidlet& aMidlet)
	{
	TFileName logical;
	LogicalName(aMidlet, logical);
	CApaRegistrationResourceFileWriter* reg =
		CApaRegistrationResourceFileWriter::NewL(aMidlet.iUid, logical, TApaAppCapability::ENonNative);
	CleanupStack::PushL(reg);
	// the opaque data: "<suite folder>\t<class>"
	TBuf8<KMaxFileName + 130> opaque;
	opaque.Copy(aMidlet.iSuite);
	opaque.Append('\t');
	opaque.Append(aMidlet.iClass);
	reg->SetOpaqueDataL(opaque);
	CApaLocalisableResourceFileWriter* loc =
		CApaLocalisableResourceFileWriter::NewL(aMidlet.iName, aMidlet.iName, 1, KNullDesC);
	CleanupStack::PushL(loc);
	// the icon, as a file of its own name: apparc keeps it under the handle's file name, and one name for every
	// MIDlet would have gone with the first of them removed (the copy is deleted after the commit, CleanIcons)
	// The MIDlet's own icon first: the PNG fpinstall took from the jar (<suite>\icon<n>.png), made an MBM (bitmap
	// and mask, which apparc reads as an application's icon); the cup when it has none or it cannot be read
	TFileName own;
	TFileName png(aMidlet.iSuite);
	png.AppendFormat(_L("icon%d.png"), aMidlet.iIndex);
	TInt copied = KErrNotFound;
	if (BaflExists(aFs, png))
		{
		own.Format(KIconMbm, aMidlet.iUid.iUid);
		aFs.MkDirAll(own);
		TRAP(copied, PngToMbmL(aFs, png, own));
		RDebug::Printf("fpmidlet: the MIDlet's own icon -> %d", copied);
		}
	if (copied != KErrNone)
		{
		own.Format(KIconCopy, aMidlet.iUid.iUid);
		CFileMan* fm = CFileMan::NewL(aFs);
		aFs.MkDirAll(own);
		copied = fm->Copy(KJavaIcon, own);
		delete fm;
		}
	RFile icon;
	const TBool haveIcon = copied == KErrNone &&
		icon.Open(aFs, own, EFileRead | EFileShareReadersOnly) == KErrNone;
	if (haveIcon)
		CleanupClosePushL(icon);
	aLs.RegisterNonNativeApplicationL(KUidMidletType, TDriveUnit(EDriveC), *reg, loc, haveIcon ? &icon : NULL);
	if (haveIcon)
		CleanupStack::PopAndDestroy(&icon);
	CleanupStack::PopAndDestroy(2, reg);
	RDebug::Print(_L("fpmidlet: registered %S (%08x)"), &aMidlet.iName, aMidlet.iUid.iUid);
	}

TInt SyncL()
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	// the icon file goes to apparc's server by handle (RFile::TransferToServer): without a shared session that is
	// KErrBadHandle, and every registration failed (-8, 2026-12-03)
	User::LeaveIfError(fs.ShareProtected());
	RApaLsSession ls;
	User::LeaveIfError(ls.Connect());
	CleanupClosePushL(ls);
	// the type and its program (kept by apparc across boots; again each time, in case it was lost)
	TRAPD(typeErr, ls.RegisterNonNativeApplicationTypeL(KUidMidletType, KNativeExe));
	if (typeErr != KErrNone && typeErr != KErrAlreadyExists)
		RDebug::Printf("fpmidlet: the MIDlet type: %d", typeErr);

	RArray<TMidlet> midlets;
	CleanupClosePushL(midlets);
	const TText drives[] = { 'C', 'E', 'Z' };
	for (TInt d = 0; d < 3; ++d)
		TRAP_IGNORE(AddSuitesL(fs, drives[d], midlets));

	// which of them apparc knows, and which MIDlets it knows that are gone
	RArray<TUid> gone;
	CleanupClosePushL(gone);
	RArray<TInt> fresh;
	CleanupClosePushL(fresh);
	for (TInt i = 0; i < midlets.Count(); ++i)
		{
		TApaAppInfo info;
		if (ls.GetAppInfo(info, midlets[i].iUid) != KErrNone)
			fresh.AppendL(i);
		}
	if (ls.GetAllApps() == KErrNone)
		{
		TApaAppInfo info;
		while (ls.GetNextApp(info) == KErrNone)
			{
			TUid type;
			if (ls.GetAppType(type, info.iUid) != KErrNone || type != KUidMidletType)
				continue;
			TBool found = EFalse;
			for (TInt i = 0; i < midlets.Count() && !found; ++i)
				found = midlets[i].iUid == info.iUid;
			if (!found)
				gone.AppendL(info.iUid);
			}
		}

	if (fresh.Count() || gone.Count())
		{
		ls.PrepareNonNativeApplicationsUpdatesL();
		TRAPD(err,
			for (TInt i = 0; i < gone.Count(); ++i)
				ls.DeregisterNonNativeApplicationL(gone[i]);
			for (TInt i = 0; i < fresh.Count(); ++i)
				RegisterL(ls, fs, midlets[fresh[i]]);
			);
		if (err == KErrNone)
			ls.CommitNonNativeApplicationsUpdatesL();
		// apparc has its own copies of the icons now
		CFileMan* fm = NULL;
		TRAP_IGNORE(fm = CFileMan::NewL(fs));
		if (fm)
			{
			fm->Delete(KIconCopies);
			delete fm;
			}
		else
			{
			ls.RollbackNonNativeApplicationsUpdates();
			RDebug::Printf("fpmidlet: the registrations failed: %d", err);
			}
		}
	RDebug::Printf("fpmidlet: %d MIDlets, %d registered now, %d gone", midlets.Count(), fresh.Count(), gone.Count());
	CleanupStack::PopAndDestroy(5, &fs);
	return KErrNone;
	}

// from apparc: the opaque data is "<suite folder>\t<class>"
TInt StartL()
	{
	CApaCommandLine* cmd = NULL;
	User::LeaveIfError(CApaCommandLine::GetCommandLineFromProcessEnvironment(cmd));
	CleanupStack::PushL(cmd);
	const TPtrC8 opaque(cmd->OpaqueData());
	const TInt tab = opaque.Locate('\t');
	if (tab <= 0)
		{
		RDebug::Printf("fpmidlet: no MIDlet in the command line");
		User::Leave(KErrArgument);
		}
	TFileName suite;
	suite.Copy(opaque.Left(tab));
	TBuf<128> cls;
	cls.Copy(opaque.Mid(tab + 1).Left(cls.MaxLength()));
	CleanupStack::PopAndDestroy(cmd);

	// as fphome's StartJavaL: POSIX names ('/'); the record stores of a suite on Z: go to C:
	RFs fs;
	User::LeaveIfError(fs.Connect());
	TFileName home(suite);
	if (home.Length() && (home[0] == 'Z' || home[0] == 'z'))
		home[0] = 'C';
	home.Append(_L("home\\"));
	fs.MkDirAll(home);
	fs.Close();
	home.SetLength(home.Length() - 1);			// no '\' at the end: dir.c makes it as it is
	HBufC* args = HBufC::NewLC(2 * home.Length() + 3 * suite.Length() + cls.Length() + 64);
	TPtr c = args->Des();
	c.Append(_L("-home "));
	c.Append(home);
	c.Append(_L(" -1 "));
	c.Append(cls);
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
	RDebug::Print(_L("fpmidlet: fpjava %S -> %d"), &c, err);
	if (err == KErrNone)
		{
		p.Resume();
		p.Close();
		}
	CleanupStack::PopAndDestroy(args);
	return err;
	}
}

GLDEF_C TInt E32Main()
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();
	if (!cleanup)
		return KErrNoMemory;
	TBuf<16> arg;
	if (User::CommandLineLength() <= arg.MaxLength())
		User::CommandLine(arg);
	arg.Trim();
	TInt r = KErrNone;
	TInt err = KErrNone;
	if (arg.CompareF(_L("-sync")) == 0)
		{
		TRAP(err, r = SyncL());
		}
	else
		{
		TRAP(err, r = StartL());
		}
	delete cleanup;
	return err != KErrNone ? err : r;
	}
