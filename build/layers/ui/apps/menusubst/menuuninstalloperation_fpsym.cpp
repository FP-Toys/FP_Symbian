// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// menuuninstalloperation_fpsym.cpp -- in place of menucontentsrv/handlersrc/menuuninstalloperation.cpp
// (components_ui.py, "mcsmenuhandler"). The menu's Uninstall (an MCS "remove" action) went to the S60 installer
// (SwiUI::RSWInstLauncher), the SIS registry and the widget and Java registries, none of which this build has: link
// stubs, and nothing was removed (the phone, 2026-12-02: Quickoffice). This build's installer is fpinstall, which
// removes the package that installed a file: "fpinstall.exe -remove <file>" (apps/fpinstall). So the app's .exe is
// taken from apparc, fpinstall runs, and when it ends well the item leaves the menu (as the release does for Java
// and widgets). The class is declared in menuuninstalloperation_fpsym.h, without the release's installer members.
#include <e32base.h>
#include <e32debug.h>
#include <apgcli.h>
#include <mcsmenuutils.h>
#include "mcsdef.h"
#include "mcsmenu.h"
#include "mcsmenuitem.h"
#include "menuuninstalloperation_fpsym.h"	// not the release's: no S60 installer member

_LIT(KInstaller, "fpinstall.exe");
_LIT(KRemoveSwitch, "-remove ");

CMenuUninstallOperation::~CMenuUninstallOperation()
	{
	Cancel();
	delete iRemoveOperation;
	}

CMenuUninstallOperation* CMenuUninstallOperation::NewL(RMenu& aMenu, TInt aPriority,
	TRequestStatus& aObserverStatus, CMenuItem& aItem)
	{
	CMenuUninstallOperation* self = new (ELeave) CMenuUninstallOperation(aMenu, aPriority, aObserverStatus);
	CleanupStack::PushL(self);
	self->ConstructL(aItem);
	CleanupStack::Pop(self);
	return self;
	}

CMenuUninstallOperation::CMenuUninstallOperation(RMenu& aMenu, TInt aPriority, TRequestStatus& aObserverStatus)
	: CMenuOperation(aMenu, aPriority, aObserverStatus), iState(EIdle), iRemoveOperation(NULL)
	{
	CActiveScheduler::Add(this);
	}

void CMenuUninstallOperation::ConstructL(CMenuItem& aItem)
	{
	TBool exists;
	TPtrC uidAttr(aItem.GetAttributeL(KMenuAttrUid, exists));
	if (!exists)
		User::Leave(KErrCorrupt);
	iObserverStatus = KRequestPending;
	if (aItem.Flags() & TMenuItem::ELockDelete)
		{
		SetActive();
		TRequestStatus* status = &iStatus;
		User::RequestComplete(status, KErrAccessDenied);
		return;
		}
	iId = aItem.Id();
	TUint uid = 0;
	MenuUtils::GetTUint(uidAttr, uid);

	// the app's executable, which fpinstall finds in its package lists
	RApaLsSession ls;
	User::LeaveIfError(ls.Connect());
	CleanupClosePushL(ls);
	TApaAppInfo info;
	User::LeaveIfError(ls.GetAppInfo(info, TUid::Uid(uid)));
	CleanupStack::PopAndDestroy(&ls);

	HBufC* args = HBufC::NewLC(KRemoveSwitch().Length() + info.iFullName.Length());
	args->Des().Append(KRemoveSwitch);
	args->Des().Append(info.iFullName);
	RDebug::Print(_L("mcsmenuhandler: uninstall %08x: fpinstall %S"), uid, args);
	RProcess installer;
	User::LeaveIfError(installer.Create(KInstaller, *args));
	CleanupStack::PopAndDestroy(args);
	installer.Logon(iStatus);
	installer.Resume();
	installer.Close();
	iState = EUninstalling;
	SetActive();
	}

void CMenuUninstallOperation::RunL()
	{
	const TInt result = iStatus.Int();
	RDebug::Print(_L("mcsmenuhandler: uninstall step %d ended %d"), iState, result);
	if (result == KErrNone && iState == EUninstalling)
		{
		// fpinstall removed the package: the item leaves the menu now (apparc's rescan would hide it later)
		iState = ERemoving;
		iRemoveOperation = iMenu.RemoveL(iId, iStatus);
		SetActive();
		return;
		}
	// when the menu item is gone already (the application scanner saw the app leave), that is no error. fpinstall's
	// own KErrNotFound (a package it did not install) is one
	const TInt err = (iState == ERemoving && result == KErrNotFound) ? KErrNone : result;
	delete iRemoveOperation;
	iRemoveOperation = NULL;
	iState = EIdle;
	TRequestStatus* status = &iObserverStatus;
	User::RequestComplete(status, err);
	}

void CMenuUninstallOperation::DoCancel()
	{
	// fpinstall is not stopped: a half-removed package is worse than a finished removal
	delete iRemoveOperation;
	iRemoveOperation = NULL;
	iState = EIdle;
	TRequestStatus* status = &iObserverStatus;
	User::RequestComplete(status, KErrCancel);
	}

TInt CMenuUninstallOperation::RunError(TInt aError)
	{
	delete iRemoveOperation;
	iRemoveOperation = NULL;
	iState = EIdle;
	TRequestStatus* status = &iObserverStatus;
	User::RequestComplete(status, aError);
	return KErrNone;
	}
