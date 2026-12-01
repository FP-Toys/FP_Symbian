// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpnonet.cpp -- FP_Symbian's socket server stand-in (fpnonet.exe, "!SocketServer"): a phone with no network to
// connect to. Programs open sessions to it as to Symbian's socket server; every request they send it fails with
// KErrNotSupported, and a connection they start fails (esock_fpsym.cpp: KErrCouldNotConnect).
//
// Why (2026-11-30, docs/work-plan.md task 14): on a phone, the socket server is always there, and "no network" is a
// connection that cannot be started. Programs are written for that: Quickoffice's registration connects to the
// socket server outside its error handling (a failure there aborts the registration and nothing is said: the
// registration screen stays, and Cancel quits), and starts the connection inside it (a failure there says
// "Unable to connect to server ... Application can still be used." and goes on). esock.dll (esock_fpsym.cpp) starts
// this server the first time a program connects. It stays running, idle, after that.
#include <e32base.h>

_LIT(KServerName, "!SocketServer");

class CNoNetSession : public CSession2
	{
	void ServiceL(const RMessage2& aMessage)
		{
		aMessage.Complete(KErrNotSupported);
		}
	};

class CNoNetServer : public CServer2
	{
public:
	CNoNetServer() : CServer2(EPriorityStandard, EGlobalSharableSessions) {}
private:
	CSession2* NewSessionL(const TVersion& /*aVersion*/, const RMessage2& /*aMessage*/) const
		{
		return new (ELeave) CNoNetSession;
		}
	};

static void RunServerL()
	{
	CActiveScheduler* scheduler = new (ELeave) CActiveScheduler;
	CleanupStack::PushL(scheduler);
	CActiveScheduler::Install(scheduler);
	CNoNetServer* server = new (ELeave) CNoNetServer;
	CleanupStack::PushL(server);
	User::LeaveIfError(server->Start(KServerName));
	User::LeaveIfError(User::RenameThread(_L("FpNoNet")));
	RProcess::Rendezvous(KErrNone);
	CActiveScheduler::Start();
	CleanupStack::PopAndDestroy(2, scheduler);
	}

GLDEF_C TInt E32Main()
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();
	TInt r = KErrNoMemory;
	if (cleanup)
		{
		TRAP(r, RunServerL());
		delete cleanup;
		}
	if (r != KErrNone)
		RProcess::Rendezvous(r);		// another one started first: KErrAlreadyExists, which the client takes as up
	return r;
	}
