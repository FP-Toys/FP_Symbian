// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsymstarter.cpp -- FP_Symbian's start-up program, the beginning of a minimal "starter" (docs/ui-roadmap.md,
// phase 6): the window server runs it (wsini_s60.ini "startup fpsymstarter") in place of ESHELL. In order it
//   1. defines the Uikon properties that the S60 starter publishes,
//   2. starts the domain manager and adds the system-state domain hierarchy,
//   3. starts the Avkon UI server (akncapserver) and waits until it is ready,
//   4. allows global notes, as the Avkon start-up extension plug-in does ("enable global notes"),
//   5. starts ESHELL and stays until it exits.
// Every step logs its result (RDebug) and a failed step does not stop the next ones: ESHELL must always come up.
// docs/ui-startup-map.md, section D, lists why each step is needed.
#include <e32base.h>
#include <e32property.h>
#include <e32debug.h>
#include <domainmanager.h>
#include <apgcli.h>
#include <apacmdln.h>

// --- 1. properties ---
// (The software installer's key, KUidSoftwareInstallKey, is no longer defined here: NeoSymbian's fix in
// apinstallationmonitor.cpp makes the app list server consume its cancelled subscription when the key is missing.)
// UikonInternalPSKeys.h: KPSUidUikon, KUikGlobalNotesAllowed (0 until start-up is far enough, then 1; global notes
// and the key sound animation wait for it) and KUikLayoutState (the hardware layout state, wsini_s60.ini's
// S60_HWSTATE_SCREENMODE0; akncapserver's key filter writes it). The S60 starter defines both.
const TUid KFpsymPSUidUikon = { 0x101F8773 };
const TUint KFpsymUikGlobalNotesAllowed = 0x00000006;
const TUint KFpsymUikLayoutState = 0x00000008;

static void DefineIntProperty(TUid aCategory, TUint aKey, TInt aValue)
	{
	_LIT_SECURITY_POLICY_PASS(KReadPolicy);
	_LIT_SECURITY_POLICY_C1(KWritePolicy, ECapabilityWriteDeviceData);
	TInt err = RProperty::Define(aCategory, aKey, RProperty::EInt, KReadPolicy, KWritePolicy);
	if (err == KErrNone || err == KErrAlreadyExists)
		{
		err = RProperty::Set(aCategory, aKey, aValue);
		}
	RDebug::Printf("fpsymstarter: property 0x%08x/0x%x = %d -> %d", aCategory.iUid, aKey, aValue, err);
	}

// --- 2. domain manager ---
// The view server (inside the Uikon server, system critical) asks for the system state through the startup domain
// hierarchy (CVwsStartupAware); without the domain manager the whole system restarts. domainsrv.exe builds the
// power hierarchy (domainPolicy.dll) when it starts and publishes (KUidDmPropertyCategory, KDmPropertyKeyInit) = 1;
// the system-state hierarchy 2 (domainPolicy2.dll) is added on request. RDmDomainManager::WaitForInitialization
// waits for the property with no time limit; this waits at most KFpsymDomainWait, so a domain manager that fails
// cannot stop ESHELL from starting.
const TInt KFpsymDomainWait = 10000000;	// 10 s

static void StartDomainManager()
	{
	RProcess dm;
	TInt err = dm.Create(_L("z:\\sys\\bin\\domainsrv.exe"), KNullDesC);
	RDebug::Printf("fpsymstarter: create domainsrv.exe -> %d", err);
	if (err != KErrNone)
		{
		return;
		}
	dm.Resume();
	dm.Close();

	TInt init = 0;
	for (TInt waited = 0; waited < KFpsymDomainWait; waited += 100000)
		{
		if (RProperty::Get(KUidDmPropertyCategory, KDmPropertyKeyInit, init) == KErrNone && init)
			{
			break;
			}
		User::After(100000);
		}
	RDebug::Printf("fpsymstarter: domain manager initialised: %d", init);
	if (init)
		{
		err = RDmDomainManager::AddDomainHierarchy(KDmHierarchyIdStartup);
		RDebug::Printf("fpsymstarter: add domain hierarchy %d -> %d", KDmHierarchyIdStartup, err);
		}
	}

// --- 3. Avkon UI server ---
// akncapserver.exe is an application server: started through the application architecture (as
// RAknUiServer::StartAknCapserverL does, AknCapServerClient.cpp) with the notifier plug-in interface as its server
// differentiator, it rendezvouses when its server is running. Clients that find no server start one themselves and
// give it half a second, and two processes starting the icon server at once can make one wait for ever, so the
// starter starts it first and waits for the rendezvous, at most KFpsymUiServerWait.
_LIT(KFpsymNameApaImage, "z:\\sys\\bin\\apsexe.exe");
_LIT(KFpsymAknCapServerExecutable, "z:\\sys\\bin\\akncapserver.exe");
const TUint KFpsymUikonUidPluginInterfaceNotifiers = 0x101fdfae;	// pluginuid.hrh
const TInt KFpsymUiServerWait = 60000000;	// 60 s

static TInt StartAppListServer()
	{
	// as AknStartupApaServerProcess (AknCapServerClient.cpp) and the application architecture's own client do
	_LIT(KApaCommandLine, "-IDLE_TIMEOUT_PERIODIC_DELAY_5000");
	const TUidType uidType(KNullUid, KNullUid, TUid::Uid(0x10003A3F));
	RProcess server;
	TInt err = server.Create(KFpsymNameApaImage, KApaCommandLine, uidType);
	if (err != KErrNone)
		{
		return err;
		}
	TRequestStatus stat;
	server.Rendezvous(stat);
	if (stat != KRequestPending)
		{
		server.Kill(0);
		}
	else
		{
		server.Resume();
		}
	User::WaitForRequest(stat);
	err = (server.ExitType() == EExitPanic) ? KErrGeneral : stat.Int();
	server.Close();
	return err;
	}

static void StartUiServerL()
	{
	RApaLsSession apa;
	User::LeaveIfError(apa.Connect());
	CleanupClosePushL(apa);

	CApaCommandLine* cmdLine = CApaCommandLine::NewLC();
	cmdLine->SetExecutableNameL(KFpsymAknCapServerExecutable);
	cmdLine->SetServerRequiredL(KFpsymUikonUidPluginInterfaceNotifiers);
	cmdLine->SetCommandL(EApaCommandBackground);
	TThreadId thread;
	TRequestStatus rendezvous;
	User::LeaveIfError(apa.StartApp(*cmdLine, thread, &rendezvous));

	RTimer timer;
	User::LeaveIfError(timer.CreateLocal());
	CleanupClosePushL(timer);
	TRequestStatus timeout;
	timer.After(timeout, KFpsymUiServerWait);
	User::WaitForRequest(rendezvous, timeout);
	if (rendezvous == KRequestPending)
		{
		RDebug::Printf("fpsymstarter: akncapserver.exe did not rendezvous in %d s", KFpsymUiServerWait / 1000000);
		}
	else
		{
		timer.Cancel();
		User::WaitForRequest(timeout);
		RDebug::Printf("fpsymstarter: akncapserver.exe ready -> %d", rendezvous.Int());
		}
	CleanupStack::PopAndDestroy(3, &apa);	// timer, cmdLine, apa
	}

static void StartUiServer()
	{
	TInt err = StartAppListServer();
	RDebug::Printf("fpsymstarter: start apsexe.exe -> %d", err);
	TRAP(err, StartUiServerL());
	RDebug::Printf("fpsymstarter: start akncapserver.exe -> %d", err);
	}

// --- 5. ESHELL ---
// The window server restarts its start-up program whenever it exits (it is the "shell"), so this process stays
// until ESHELL exits, as ESHELL itself did when the window server started it directly.
static TInt RunShell()
	{
	RProcess shell;
	TInt err = shell.Create(_L("z:\\sys\\bin\\eshell.exe"), KNullDesC);
	RDebug::Printf("fpsymstarter: create eshell.exe -> %d", err);
	if (err == KErrNone)
		{
		TRequestStatus status;
		shell.Logon(status);
		shell.Resume();
		User::WaitForRequest(status);
		RDebug::Printf("fpsymstarter: eshell.exe exited, %d", status.Int());
		shell.Close();
		}
	else
		{
		User::After(10000000);	// do not let the window server restart us in a tight loop
		}
	return err;
	}

TInt E32Main()
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();

	// The window server restarts this program when it exits; the start-up steps run once per boot. The global notes
	// key doubles as the marker: it exists only after a first run.
	TInt notesAllowed;
	TBool firstRun = (RProperty::Get(KFpsymPSUidUikon, KFpsymUikGlobalNotesAllowed, notesAllowed) == KErrNotFound);
	if (firstRun)
		{
		DefineIntProperty(KFpsymPSUidUikon, KFpsymUikGlobalNotesAllowed, 0);
		DefineIntProperty(KFpsymPSUidUikon, KFpsymUikLayoutState, 0);
		StartDomainManager();
		StartUiServer();
		TInt err = RProperty::Set(KFpsymPSUidUikon, KFpsymUikGlobalNotesAllowed, 1);
		RDebug::Printf("fpsymstarter: global notes allowed -> %d", err);
		}

	TInt err = RunShell();
	delete cleanup;
	return err;
	}
