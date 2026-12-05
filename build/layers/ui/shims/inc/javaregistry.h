// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// javaregistry.h -- a stand-in for app.JRT's Java registry (its Java runtime is not in this build: our MIDlets run on
// fpjava and are not registered there), inline, for the Menu Content Service (mw.homescreensrv/menucontentsrv): the
// registry opens and knows no Java application or package (RegistryEntryL() is NULL, as for any UID the real one does
// not know). javaregistrypackageentry.h, javaregistryapplicationentry.h and javadomainpskeys.h are ours too. 2026-12-02
#ifndef FPSYM_JAVAREGISTRY_H
#define FPSYM_JAVAREGISTRY_H

#include <e32base.h>

namespace Java
	{
	enum TJavaRegistryEntryType { EGeneralPackage = 100, EMidp2MidletSuite, EGeneralApplication = 200, EMidp2Midlet };

	class CJavaRegistryEntry : public CBase
		{
	public:
		TUid Uid() const { return iUid; }
		TJavaRegistryEntryType Type() const { return iType; }
		const TDesC& DrmContentId() const { return KNullDesC; }
	protected:
		TUid iUid;
		TJavaRegistryEntryType iType;
		};

	class CJavaRegistryPackageEntry : public CJavaRegistryEntry
		{
	public:
		void GetEmbeddedEntries(RArray<TUid>& aUids) const { aUids.Reset(); }
		};

	class CJavaRegistryApplicationEntry : public CJavaRegistryEntry
		{
	public:
		CJavaRegistryPackageEntry* PackageEntryL() const { User::Leave(KErrNotFound); return NULL; }
		};

	class CJavaRegistry : public CBase
		{
	public:
		static CJavaRegistry* NewL() { return new (ELeave) CJavaRegistry; }
		static CJavaRegistry* NewLC() { CJavaRegistry* r = NewL(); CleanupStack::PushL(r); return r; }
		CJavaRegistryEntry* RegistryEntryL(const TUid& /*aUid*/) const { return NULL; }
		};
	}

#endif
