// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. TCommDbConnPref's
// functions but Compare are the 2010 commdb shim's (commsconfig/commsdatabaseshim/commdbshim/SCDB/CommDbConnPref.cpp,
// Symbian Foundation, EPL-1.0), as they are; so is TConnPref's part here (esock's ConnPref.cpp).
// commdb_fpsym.cpp -- a stand-in commdb.dll for old .sis apps: a phone without a communications database.
//
// Why (2026-11-30, docs/work-plan.md task 14): this build has no CommsDat. Quickoffice's registration makes a
// connection preference (TCommDbConnPref) before it connects; with a stub DLL it was killed there. Here the
// preference works as it does in commdb, and opening the database leaves with KErrNotSupported (no access points),
// so a program that lists them finds none. esock_fpsym.cpp is the socket server's half.
// The rest of the 2010 library's exports (COMMDBU.DEF beside this file: the table views and more) are left to the
// emitter's unimplemented-export stubs: they panic if called, and a program has no view to call them on.
#define FPSYM_TCONNPREF_LOCAL		// TConnPref's functions are commdb's own copy, not imported from esock
#include <e32base.h>
#include <e32debug.h>
#include "fpsym_net.h"

// TConnPref (esock's; here so that commdb.dll needs nothing of esock.dll)
TConnPref::TConnPref()
	: TBuf8<KMaxConnPrefSize>()
	{
	SetLength(KMaxConnPrefSize);
	SetExtensionId(TConnPref::EConnPrefUnknown);
	}

TConnPref::TConnPref(TInt aExtensionId)
	: TBuf8<KMaxConnPrefSize>()
	{
	SetLength(KMaxConnPrefSize);
	SetExtensionId(aExtensionId);
	}

void TConnPref::SetExtensionId(TInt aExtensionId)
	{
	BasePtr()->iExtensionId = aExtensionId;
	}

TInt TConnPref::ExtensionId() const
	{
	return BasePtr()->iExtensionId;
	}

void TConnPref::SetUserLen(TInt aLen)
	{
	SetLength(aLen + Align4(sizeof(SConnPref)));
	}

TInt TConnPref::GetUserLen()
	{
	return Length() - Align4(sizeof(SConnPref));
	}

// TCommDbConnPref: as commdb's
EXPORT_C TCommDbConnPref::TCommDbConnPref()
	: TConnPref(TConnPref::EConnPrefCommDb)
	{
	SetIapId(0);
	SetNetId(0);
	SetDialogPreference(ECommDbDialogPrefUnknown);
	SetDirection(ECommDbConnectionDirectionUnknown);
	SetBearerSet(0);
	}

EXPORT_C TVersion TCommDbConnPref::Version()
	{
	return TVersion(8, 0, 1);
	}

EXPORT_C void TCommDbConnPref::SetIapId(TUint32 aIapId)
	{
	PrefPtr()->iIapId = aIapId;
	}

EXPORT_C TUint32 TCommDbConnPref::IapId() const
	{
	return PrefPtr()->iIapId;
	}

EXPORT_C void TCommDbConnPref::SetNetId(TUint32 aNetId)
	{
	PrefPtr()->iNetId = aNetId;
	}

EXPORT_C TUint32 TCommDbConnPref::NetId() const
	{
	return PrefPtr()->iNetId;
	}

EXPORT_C void TCommDbConnPref::SetDialogPreference(TCommDbDialogPref aDialogPref)
	{
	PrefPtr()->iDialogPref = aDialogPref;
	}

EXPORT_C TCommDbDialogPref TCommDbConnPref::DialogPreference() const
	{
	return PrefPtr()->iDialogPref;
	}

EXPORT_C void TCommDbConnPref::SetDirection(TCommDbConnectionDirection aDirection)
	{
	PrefPtr()->iDirection = aDirection;
	}

EXPORT_C TCommDbConnectionDirection TCommDbConnPref::Direction() const
	{
	return PrefPtr()->iDirection;
	}

EXPORT_C void TCommDbConnPref::SetBearerSet(TUint32 aBearerSet)
	{
	PrefPtr()->iBearerSet = aBearerSet;
	}

EXPORT_C TUint32 TCommDbConnPref::BearerSet() const
	{
	return PrefPtr()->iBearerSet;
	}

// 0 when the two are the same, else which is first, field by field (ours)
EXPORT_C TInt TCommDbConnPref::Compare(const TCommDbConnPref& aPref) const
	{
	const SCommDbConnPref* a = PrefPtr();
	const SCommDbConnPref* b = aPref.PrefPtr();
	if (a->iIapId != b->iIapId)
		return a->iIapId < b->iIapId ? -1 : 1;
	if (a->iNetId != b->iNetId)
		return a->iNetId < b->iNetId ? -1 : 1;
	if (a->iDialogPref != b->iDialogPref)
		return a->iDialogPref < b->iDialogPref ? -1 : 1;
	if (a->iDirection != b->iDirection)
		return a->iDirection < b->iDirection ? -1 : 1;
	if (a->iBearerSet != b->iBearerSet)
		return a->iBearerSet < b->iBearerSet ? -1 : 1;
	return 0;
	}

// the database: there is none
static void NoDatabaseL()
	{
	RDebug::Printf("commdb (FP_Symbian): no communications database, no access points");
	User::Leave(KErrNotSupported);
	}

EXPORT_C CCommsDatabase* CCommsDatabase::NewL()
	{
	NoDatabaseL();
	return NULL;
	}

EXPORT_C CCommsDatabase* CCommsDatabase::NewL(TBool /*aUseDefaultDb*/)
	{
	NoDatabaseL();
	return NULL;
	}

EXPORT_C CCommsDatabase* CCommsDatabase::NewL(TCommDbOpeningMethod& /*aOpeningMethod*/)
	{
	NoDatabaseL();
	return NULL;
	}

EXPORT_C CCommsDatabase* CCommsDatabase::NewL(TCommDbDatabaseType /*aDbType*/)
	{
	NoDatabaseL();
	return NULL;
	}

EXPORT_C CCommsDatabase* CCommsDatabase::NewL(TCommDbDatabaseType /*aDbType*/, TCommDbOpeningMethod& /*aOpeningMethod*/)
	{
	NoDatabaseL();
	return NULL;
	}
