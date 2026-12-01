// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fptasks.cpp -- FP_Symbian's task manager ("Tasks"): the applications that are open, front first.
//
// Why (2026-11-30, docs/work-plan.md task 12, the user's request): a keypad phone has no task switcher of its own
// here (S60's is in the parts we do not build). The list is the window server's window groups, front first, one a
// process, and only applications: window groups with an application's UID in their apparc name (our own named as
// in the menu, others by their caption), and a Java MIDlet's (fpjava's phehost window, which has no name). The home
// screen, this application, hidden and system window groups, and every server's, are left out.
//   up / down          move
//   selection key      switch to it
//   left soft key      close it: asked first (TApaTask::EndTask), killed if it is still there after 3 s
//   right soft key     back
// The free RAM is shown under the list. The list is read again whenever this screen comes to the front.
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <apgtask.h>
#include <apgwgnam.h>
#include <w32std.h>
#include <hal.h>
#include "fpui.h"

namespace
{
const TUid KUidFpTasks = { 0xE0FB0036 };
const TUid KUidFpHome = { 0xE0FB0015 };
const TInt KCloseWaitUs = 3000000;
// servers that register as applications, and their processes: never listed (closing one kills the UI)
const TUint KServerUids[] = { 0x10207218 /* AknCapServer */, 0x100058F3 /* EikSrv */, 0x10281EF2 /* AknNfySrv */ };
const TText* const KServerProcesses[] =
	{ (const TText*)L"akncapserver", (const TText*)L"eiksrvs", (const TText*)L"aknnfysrv", (const TText*)L"wserv" };
// our own applications' names (their registration files give no caption), as fphome shows them
struct TAppName
	{
	TUint iUid;
	const TText* iName;
	};
const TAppName KNames[] =
	{
	{ 0xE0FB0030, (const TText*)L"Files" }, { 0xE0FB0031, (const TText*)L"Calculator" },
	{ 0xE0FB0032, (const TText*)L"Clock" }, { 0xE0FB0035, (const TText*)L"Editor" },
	{ 0xE0FB0037, (const TText*)L"Snake" }, { 0xE0FB0039, (const TText*)L"Memory" }
	};

struct TTask
	{
	TInt iWgId;
	TThreadId iThread;
	TBuf<64> iName;
	};
}

class CTasksView : public CCoeControl
	{
public:
	~CTasksView()
		{
		delete iCloseTimer;
		iTasks.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iCloseTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		ReloadL();
		}

	void ReloadL()
		{
		iTasks.Reset();
		RWsSession& ws = iCoeEnv->WsSession();
		CArrayFixFlat<TInt>* ids = new (ELeave) CArrayFixFlat<TInt>(8);
		CleanupStack::PushL(ids);
		User::LeaveIfError(ws.WindowGroupList(ids));
		CApaWindowGroupName* wgName = CApaWindowGroupName::NewLC(ws);
		const TInt self = iCoeEnv->RootWin().Identifier();
		for (TInt i = 0; i < ids->Count(); ++i)
			{
			const TInt id = (*ids)[i];
			if (id == self)
				continue;
			TTask t;
			t.iWgId = id;
			t.iName.Zero();
			if (ws.GetWindowGroupClientThreadId(id, t.iThread) != KErrNone)
				continue;
			TBool seen = EFalse;			// one line a thread: the front-most of its window groups
			for (TInt k = 0; k < iTasks.Count() && !seen; ++k)
				seen = iTasks[k].iThread == t.iThread;
			if (seen)
				continue;
			// the process's name: "fpjava[e0fb0040]0001" -> "fpjava"
			TFullName process;
			RThread thread;
			if (thread.Open(t.iThread) == KErrNone)
				{
				RProcess p;
				if (thread.Process(p) == KErrNone)
					{
					process = p.Name();
					p.Close();
					}
				thread.Close();
				}
			// "fpjava.exe[e0fb0040]0001" -> "fpjava"
			const TInt bracket = process.Locate('[');
			if (bracket >= 0)
				process.SetLength(bracket);
			if (process.Right(4).CompareF(_L(".exe")) == 0)
				process.SetLength(process.Length() - 4);
			// only applications: a window group with an application's UID (apparc's name for it), not hidden, not a
			// system one, not the home screen; or a MIDlet's (fpjava: phehost names none). Never a server's: the
			// first version listed two of Uikon's server (eiksrvs) and closing one killed it (2026-11-30)
			TRAPD(r, wgName->ConstructFromWgIdL(id));
			const TUid uid = r == KErrNone ? wgName->AppUid() : KNullUid;
			const TBool java = process.CompareF(_L("fpjava")) == 0;
			TBool server = EFalse;
			for (TInt k = 0; k < TInt(sizeof(KServerUids) / sizeof(KServerUids[0])); ++k)
				server = server || TUint(uid.iUid) == KServerUids[k];
			for (TInt k = 0; k < TInt(sizeof(KServerProcesses) / sizeof(KServerProcesses[0])); ++k)
				server = server || process.CompareF(TPtrC(KServerProcesses[k])) == 0;
			if (server || (!java && (r != KErrNone || uid == KNullUid || wgName->Hidden() || wgName->IsSystem() ||
					uid == KUidFpHome || uid == KUidFpTasks)))
				continue;
			const TPtrC caption = java ? TPtrC() : wgName->Caption();
			for (TInt k = 0; k < TInt(sizeof(KNames) / sizeof(KNames[0])); ++k)
				if (TUint(uid.iUid) == KNames[k].iUid)
					t.iName = TPtrC(KNames[k].iName);
			if (!t.iName.Length())
				{
				if (java)
					t.iName = _L("Java MIDlet");
				else if (caption.Length())
					t.iName = caption.Left(t.iName.MaxLength());
				else
					t.iName = process.Left(t.iName.MaxLength());
				}
			iTasks.AppendL(t);
			}
		CleanupStack::PopAndDestroy(2, ids);
		if (iSel >= iTasks.Count())
			iSel = Max(0, iTasks.Count() - 1);
		RDebug::Printf("fptasks: %d tasks", iTasks.Count());
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		const TUint code = aKey.iCode;
		const TInt n = iTasks.Count();
		if ((code == EKeyUpArrow || code == EKeyDownArrow) && n)
			{
			iSel = (iSel + (code == EKeyUpArrow ? n - 1 : 1)) % n;
			DrawDeferred();
			}
		else if (FpUi::IsSelect(code) && n)
			{
			TApaTask task(iCoeEnv->WsSession());
			task.SetWgId(iTasks[iSel].iWgId);
			RDebug::Print(_L("fptasks: switch to %S"), &iTasks[iSel].iName);
			task.BringToForeground();
			}
		else if (code == EKeyDevice0 && n)
			CloseSelected();
		else if (code == EKeyDevice1 || code == EKeyBackspace)
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
		return EKeyWasConsumed;
		}

private:
	void CloseSelected()
		{
		TApaTask task(iCoeEnv->WsSession());
		task.SetWgId(iTasks[iSel].iWgId);
		RDebug::Print(_L("fptasks: close %S"), &iTasks[iSel].iName);
		task.EndTask();
		iClosing = iTasks[iSel].iWgId;
		iCloseTimer->Cancel();
		iCloseTimer->Start(KCloseWaitUs, KCloseWaitUs, TCallBack(KillIfStill, this));
		}

	// the closed one is killed if its window group is still there; the list is read again either way
	static TInt KillIfStill(TAny* aSelf)
		{
		CTasksView* self = static_cast<CTasksView*>(aSelf);
		self->iCloseTimer->Cancel();
		RWsSession& ws = self->iCoeEnv->WsSession();
		CArrayFixFlat<TInt>* ids = new CArrayFixFlat<TInt>(8);
		if (ids && ws.WindowGroupList(ids) == KErrNone)
			for (TInt i = 0; i < ids->Count(); ++i)
				if ((*ids)[i] == self->iClosing)
					{
					RDebug::Printf("fptasks: window group %d did not close, killing it", self->iClosing);
					TApaTask task(ws);
					task.SetWgId(self->iClosing);
					task.KillTask();
					break;
					}
		delete ids;
		self->iClosing = 0;
		TRAP_IGNORE(self->ReloadL());
		return 0;
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		TBuf<32> title;
		title.Format(_L("Tasks (%d)"), iTasks.Count());
		const TBool any = iTasks.Count() > 0;
		const TRect body = FpUi::Frame(gc, Rect(), font, title, any ? TPtrC(_L("Close")) : TPtrC(), _L("Back"),
			any ? TPtrC(_L("Switch")) : TPtrC());
		if (!any)
			FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), line)), _L("No open applications"), 0, FpUi::Dim());
		for (TInt i = 0; i < iTasks.Count(); ++i)
			{
			const TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * line), TSize(body.Width(), line));
			if (row.iBr.iY > body.iBr.iY - line)
				break;
			if (i == iSel)
				FpUi::Fill(gc, row, FpUi::Selection());
			FpUi::Text(gc, font, row, iTasks[i].iName, -1, i == iSel ? KRgbWhite : FpUi::Text());
			}
		TInt freeRam = 0, ram = 0;
		HAL::Get(HALData::EMemoryRAMFree, freeRam);
		HAL::Get(HALData::EMemoryRAM, ram);
		TBuf<40> mem;
		mem.Format(_L("Free RAM: %d of %d KB"), freeRam / 1024, ram / 1024);
		FpUi::Text(gc, font, TRect(TPoint(body.iTl.iX, body.iBr.iY - line), TSize(body.Width(), line)), mem, 0,
			FpUi::Dim());
		}

	RArray<TTask> iTasks;
	TInt iSel;
	TInt iClosing;
	CPeriodic* iCloseTimer;
	};

class CTasksAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CTasksView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CTasksAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (aForeground && iView)
			TRAP_IGNORE(iView->ReloadL());
		}
private:
	CTasksView* iView;
	};

class CTasksDocument : public CAknDocument
	{
public:
	CTasksDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CTasksAppUi; }
	};

class CTasksApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpTasks; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CTasksDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CTasksApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
