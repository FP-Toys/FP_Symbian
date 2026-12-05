// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// menuuninstalloperation_fpsym.h -- CMenuUninstallOperation as menuuninstalloperation_fpsym.cpp implements it: the
// release's class (handlerinc/menuuninstalloperation.h) without its S60 installer and widget registry members. Those
// were never used here, but building the object built them, and the installer's constructor is a link stub: the menu
// ended in EUSRNIMP on Uninstall (emulator, 2026-12-03). The handler's other files see the release's header; they only
// call NewL and use the object through CMenuOperation.
#ifndef MENUUNINSTALLOPERATION_FPSYM_H
#define MENUUNINSTALLOPERATION_FPSYM_H

#include <e32base.h>
#include "mcsmenuoperation.h"

class RMenu;
class CMenuItem;

NONSHARABLE_CLASS(CMenuUninstallOperation) : public CMenuOperation
	{
public:
	virtual ~CMenuUninstallOperation();
	static CMenuUninstallOperation* NewL(RMenu& aMenu, TInt aPriority, TRequestStatus& aObserverStatus,
		CMenuItem& aItem);
private:
	CMenuUninstallOperation(RMenu& aMenu, TInt aPriority, TRequestStatus& aObserverStatus);
	void ConstructL(CMenuItem& aItem);
	void RunL();
	void DoCancel();
	TInt RunError(TInt aError);
private:
	enum TUninstState
		{
		EIdle,
		EUninstalling,
		ERemoving
		} iState;
	CMenuOperation* iRemoveOperation;
	TInt iId;
	};

#endif
