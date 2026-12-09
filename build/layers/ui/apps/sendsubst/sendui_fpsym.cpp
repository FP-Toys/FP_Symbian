// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// sendui_fpsym.cpp -- a stand-in sendui.dll: "Send" that sends nothing.
//
// Why: S60 applications import the Send UI (CSendUi, CMessageData) for their "Send" menu, and many create it in
// their app UI's ConstructL. This build has no messaging (no message server, MTMs or SendUi's service plug-ins), and
// a stub DLL panics (EUSRNIMP) on the first call, so such an application would not start. Here creating the objects
// succeeds, the "Send" menu item is there but dimmed (hidden), there are no services, and sending leaves
// KErrNotSupported, which the application shows as an error note.
// The export table is the 2010 library's (SENDUIU.DEF, beside this file: Nokia's
// sf/mw/messagingmw/messagingfw/senduiservices/eabi/SENDUIU.DEF from the N8 source release RM-596 10.011.012,
// EPL-1.0, distribution policy 7).
// 2026-12-08 (the phone: S60's Calendar panicked EUSRNIMP as soon as its Options menu was opened on an entry: its
// CCalenSend::ConstructL calls CSendUi::CanSendBioMessage, which was not here): EVERY export of the .def is
// implemented now, so that no call into the Send UI can be the unimplemented-export stub again. The classes are the
// 2010 headers' (shims/inc: SendUi.h, CMessageData.h, CMessageAddress.h, CSendingServiceInfo.h,
// TSendingCapabilities.h), so their layout is the one the callers were compiled with; the data objects really keep
// what is put into them. CSendingService and CSendUiSingleton (the plug-in API, not in shims/inc) are declared here
// by their 2010 names and signatures.
#include <e32base.h>
#include <badesca.h>
#include <f32file.h>
#include <s32strm.h>
#include <eikmenup.h>		// CEikMenuPane (AddSendMenuItemL)
#include <eikon.hrh>
#include <SendUi.h>
#include <CMessageData.h>
#include <CMessageAddress.h>
#include <CSendingServiceInfo.h>
#include <TSendingCapabilities.h>
#include "../common/fptext.h"	// FPTXT: the texts in Hebrew with the device language Hebrew

class CCoeEnv;
class CMsvSession;
class CClientMtmRegistry;
class CMtmUiRegistry;
class CMtmUiDataRegistry;

// the plug-in side (CSendingService.h, CSendUiSingleton.h of the N8 release): a sending service is an ECom plug-in,
// and the singleton shares the message server session among them. Neither exists in this build
class CSendUiSingleton : public CBase
	{
public:
	IMPORT_C static CSendUiSingleton* NewL();
	IMPORT_C CMsvSession& MsvSessionL();
	IMPORT_C CClientMtmRegistry& ClientMtmRegistryL();
	IMPORT_C CMtmUiRegistry& MtmUiRegistryL();
	IMPORT_C CMtmUiDataRegistry& MtmUiDataRegistryL();
	};

class CSendingService : public CBase
	{
public:
	IMPORT_C static CSendingService* NewL(const TUid& aImplementationUid, CCoeEnv& aCoeEnv,
		CSendUiSingleton& aSingleton);
	IMPORT_C virtual ~CSendingService();
protected:
	IMPORT_C CSendingService(CCoeEnv& aCoeEnv, CSendUiSingleton& aSingleton);
	CCoeEnv& iCoeEnv;
	CSendUiSingleton& iSingleton;
private:
	TUid iDtor_ID_Key;
	};

// the implementation objects the 2010 classes point to (their names are in the .def, as type info)
class CSendUiImpl : public CBase
	{
public:
	~CSendUiImpl() {}
	};

class CMessageAddressImpl : public CBase
	{
public:
	~CMessageAddressImpl()
		{
		delete iAddress;
		delete iAlias;
		}
	HBufC* iAddress;
	HBufC* iAlias;
	};

class CSendingServiceInfoImpl : public CBase
	{
public:
	~CSendingServiceInfoImpl()
		{
		delete iName;
		delete iMenuName;
		delete iAddress;
		}
	HBufC* iName;
	HBufC* iMenuName;
	HBufC* iAddress;
	TUid iServiceId;
	TUid iProviderId;
	TUid iTechnologyType;
	TSendingCapabilities iCapabilities;
	TInt iFeatures;
	};

class CMessageDataImpl : public CBase
	{
public:
	CMessageDataImpl() : iBodyText(NULL) {}
	~CMessageDataImpl()
		{
		delete iSubject;
		delete iAttachments;
		if (iTo) iTo->ResetAndDestroy();
		delete iTo;
		if (iCc) iCc->ResetAndDestroy();
		delete iCc;
		if (iBcc) iBcc->ResetAndDestroy();
		delete iBcc;
		for (TInt i = 0; i < iHandles.Count(); i++)
			iHandles[i].Close();
		iHandles.Close();
		delete iOpaque;
		}
	HBufC* iSubject;
	CDesCArrayFlat* iAttachments;
	CMessageAddressArray* iTo;
	CMessageAddressArray* iCc;
	CMessageAddressArray* iBcc;
	const CRichText* iBodyText;		// not owned, as in the 2010 library
	RArray<RFile> iHandles;
	HBufC8* iOpaque;
	};

// a descriptor into a buffer of its own (NULL: empty)
static void SetBufL(HBufC*& aBuf, const TDesC& aText)
	{
	HBufC* b = aText.AllocL();
	delete aBuf;
	aBuf = b;
	}

static TPtrC Ptr(const HBufC* aBuf)
	{
	return aBuf ? TPtrC(*aBuf) : TPtrC();
	}

static void WriteDesL(RWriteStream& aStream, const TDesC& aText)
	{
	aStream.WriteInt32L(aText.Length());
	aStream.WriteL(aText);
	}

static HBufC* ReadDesLC(RReadStream& aStream)
	{
	const TInt len = aStream.ReadInt32L();
	if (len < 0 || len > 0x10000)
		User::Leave(KErrCorrupt);
	HBufC* b = HBufC::NewLC(len);
	TPtr p = b->Des();
	aStream.ReadL(p, len);
	return b;
	}

// ---- TSendingCapabilities: three words
EXPORT_C TSendingCapabilities::TSendingCapabilities()
	: iBodySize(0), iMessageSize(0), iFlags(0)
	{
	}

// 2026-12-07 (S60's File manager): it builds the capabilities its Send needs when it fills its Options menu
EXPORT_C TSendingCapabilities::TSendingCapabilities(TInt aBodySize, TInt aMessageSize, TInt aFlags)
	: iBodySize(aBodySize), iMessageSize(aMessageSize), iFlags(aFlags)
	{
	}

EXPORT_C TBool TSendingCapabilities::operator==(const TSendingCapabilities& aSendingCapabilities) const
	{
	return iBodySize == aSendingCapabilities.iBodySize && iMessageSize == aSendingCapabilities.iMessageSize
		&& iFlags == aSendingCapabilities.iFlags;
	}

EXPORT_C TBool TSendingCapabilities::operator!=(const TSendingCapabilities& aSendingCapabilities) const
	{
	return !(*this == aSendingCapabilities);
	}

// ---- CMessageAddress
CMessageAddress::CMessageAddress()
	{
	}

void CMessageAddress::ConstructL()
	{
	iMessageAddressImpl = new (ELeave) CMessageAddressImpl;
	}

EXPORT_C CMessageAddress* CMessageAddress::NewL()
	{
	CMessageAddress* self = NewLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CMessageAddress* CMessageAddress::NewLC()
	{
	CMessageAddress* self = new (ELeave) CMessageAddress;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

EXPORT_C CMessageAddress::~CMessageAddress()
	{
	delete iMessageAddressImpl;
	}

EXPORT_C void CMessageAddress::SetAddressL(const TDesC& aAddress)
	{
	SetBufL(iMessageAddressImpl->iAddress, aAddress);
	}

EXPORT_C const TPtrC CMessageAddress::Address() const
	{
	return Ptr(iMessageAddressImpl->iAddress);
	}

EXPORT_C void CMessageAddress::SetAliasL(const TDesC& aAlias)
	{
	SetBufL(iMessageAddressImpl->iAlias, aAlias);
	}

EXPORT_C const TPtrC CMessageAddress::Alias() const
	{
	return Ptr(iMessageAddressImpl->iAlias);
	}

EXPORT_C void CMessageAddress::ExternalizeL(RWriteStream& aStream)
	{
	WriteDesL(aStream, Address());
	WriteDesL(aStream, Alias());
	}

EXPORT_C void CMessageAddress::InternalizeL(RReadStream& aStream)
	{
	HBufC* address = ReadDesLC(aStream);
	HBufC* alias = ReadDesLC(aStream);
	SetAddressL(*address);
	SetAliasL(*alias);
	CleanupStack::PopAndDestroy(2, address);
	}

// ---- CMessageData
EXPORT_C CMessageData::CMessageData()
	: iDataType(KNullUid)
	{
	}

EXPORT_C void CMessageData::ConstructL()
	{
	iMessageDataImpl = new (ELeave) CMessageDataImpl;
	iMessageDataImpl->iAttachments = new (ELeave) CDesCArrayFlat(2);
	iMessageDataImpl->iTo = new (ELeave) CMessageAddressArray(2);
	iMessageDataImpl->iCc = new (ELeave) CMessageAddressArray(2);
	iMessageDataImpl->iBcc = new (ELeave) CMessageAddressArray(2);
	}

EXPORT_C CMessageData* CMessageData::NewL()
	{
	CMessageData* self = NewLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CMessageData* CMessageData::NewLC()
	{
	CMessageData* self = new (ELeave) CMessageData;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

EXPORT_C CMessageData::~CMessageData()
	{
	delete iMessageDataImpl;
	iReserved6.Close();
	}

EXPORT_C void CMessageData::SetSubjectL(const TDesC* aSubject)
	{
	if (aSubject)
		SetBufL(iMessageDataImpl->iSubject, *aSubject);
	else
		{
		delete iMessageDataImpl->iSubject;
		iMessageDataImpl->iSubject = NULL;
		}
	}

EXPORT_C const TPtrC CMessageData::Subject() const
	{
	return Ptr(iMessageDataImpl->iSubject);
	}

EXPORT_C void CMessageData::AppendAttachmentL(const TDesC& aFilePath)
	{
	iMessageDataImpl->iAttachments->AppendL(aFilePath);
	}

EXPORT_C const CDesCArray& CMessageData::AttachmentArray() const
	{
	return *iMessageDataImpl->iAttachments;
	}

EXPORT_C void CMessageData::ClearAttachmentArray()
	{
	iMessageDataImpl->iAttachments->Reset();
	for (TInt i = 0; i < iMessageDataImpl->iHandles.Count(); i++)
		iMessageDataImpl->iHandles[i].Close();
	iMessageDataImpl->iHandles.Reset();
	}

static void AppendAddressL(CMessageAddressArray& aArray, const TDesC& aAddress, const TDesC& aAlias)
	{
	CMessageAddress* a = CMessageAddress::NewLC();
	a->SetAddressL(aAddress);
	a->SetAliasL(aAlias);
	aArray.AppendL(a);
	CleanupStack::Pop(a);
	}

EXPORT_C void CMessageData::AppendToAddressL(const TDesC& aAddress, const TDesC& aAlias)
	{
	AppendAddressL(*iMessageDataImpl->iTo, aAddress, aAlias);
	}

EXPORT_C const CMessageAddressArray& CMessageData::ToAddressArray() const
	{
	return *iMessageDataImpl->iTo;
	}

EXPORT_C void CMessageData::AppendCcAddressL(const TDesC& aCcAddress, const TDesC& aCcAlias)
	{
	AppendAddressL(*iMessageDataImpl->iCc, aCcAddress, aCcAlias);
	}

EXPORT_C const CMessageAddressArray& CMessageData::CcAddressArray() const
	{
	return *iMessageDataImpl->iCc;
	}

EXPORT_C void CMessageData::AppendBccAddressL(const TDesC& aBccAddress, const TDesC& aBccAlias)
	{
	AppendAddressL(*iMessageDataImpl->iBcc, aBccAddress, aBccAlias);
	}

EXPORT_C const CMessageAddressArray& CMessageData::BccAddressArray() const
	{
	return *iMessageDataImpl->iBcc;
	}

// 2026-12-07 (S60's Notepad): the body is the caller's (it keeps it until the message data is gone)
EXPORT_C void CMessageData::SetBodyTextL(const CRichText* aBodyText)
	{
	iMessageDataImpl->iBodyText = aBodyText;
	}

EXPORT_C const CRichText* CMessageData::BodyText() const
	{
	return iMessageDataImpl->iBodyText;
	}

EXPORT_C void CMessageData::AppendAttachmentHandleL(const RFile& aFileHandle)
	{
	RFile copy;
	User::LeaveIfError(copy.Duplicate(aFileHandle));
	TInt r = iMessageDataImpl->iHandles.Append(copy);
	if (r != KErrNone)
		{
		copy.Close();
		User::Leave(r);
		}
	}

EXPORT_C const RArray<RFile>& CMessageData::AttachmentHandleArray() const
	{
	return iMessageDataImpl->iHandles;
	}

EXPORT_C TUid CMessageData::DataType() const
	{
	return iDataType;
	}

EXPORT_C void CMessageData::ClearAddresses()
	{
	iMessageDataImpl->iTo->ResetAndDestroy();
	iMessageDataImpl->iCc->ResetAndDestroy();
	iMessageDataImpl->iBcc->ResetAndDestroy();
	}

static void WriteAddressesL(RWriteStream& aStream, const CMessageAddressArray& aArray)
	{
	aStream.WriteInt32L(aArray.Count());
	for (TInt i = 0; i < aArray.Count(); i++)
		aArray[i]->ExternalizeL(aStream);
	}

static void ReadAddressesL(RReadStream& aStream, CMessageAddressArray& aArray)
	{
	aArray.ResetAndDestroy();
	const TInt count = aStream.ReadInt32L();
	for (TInt i = 0; i < count; i++)
		{
		CMessageAddress* a = CMessageAddress::NewLC();
		a->InternalizeL(aStream);
		aArray.AppendL(a);
		CleanupStack::Pop(a);
		}
	}

// the subject, attachments (paths), addresses, type and opaque data (not the body or the file handles)
EXPORT_C void CMessageData::ExternalizeL(RWriteStream& aStream) const
	{
	aStream.WriteInt32L(iDataType.iUid);
	WriteDesL(aStream, Subject());
	const CDesCArray& att = *iMessageDataImpl->iAttachments;
	aStream.WriteInt32L(att.Count());
	for (TInt i = 0; i < att.Count(); i++)
		WriteDesL(aStream, att[i]);
	WriteAddressesL(aStream, *iMessageDataImpl->iTo);
	WriteAddressesL(aStream, *iMessageDataImpl->iCc);
	WriteAddressesL(aStream, *iMessageDataImpl->iBcc);
	const TPtrC8 opaque = OpaqueData();
	aStream.WriteInt32L(opaque.Length());
	aStream.WriteL(opaque);
	}

EXPORT_C void CMessageData::InternalizeL(RReadStream& aStream)
	{
	iDataType = TUid::Uid(aStream.ReadInt32L());
	HBufC* subject = ReadDesLC(aStream);
	SetSubjectL(subject);
	CleanupStack::PopAndDestroy(subject);
	ClearAttachmentArray();
	const TInt count = aStream.ReadInt32L();
	for (TInt i = 0; i < count; i++)
		{
		HBufC* path = ReadDesLC(aStream);
		AppendAttachmentL(*path);
		CleanupStack::PopAndDestroy(path);
		}
	ReadAddressesL(aStream, *iMessageDataImpl->iTo);
	ReadAddressesL(aStream, *iMessageDataImpl->iCc);
	ReadAddressesL(aStream, *iMessageDataImpl->iBcc);
	const TInt len = aStream.ReadInt32L();
	if (len < 0 || len > 0x100000)
		User::Leave(KErrCorrupt);
	HBufC8* opaque = HBufC8::NewLC(len);
	TPtr8 p = opaque->Des();
	aStream.ReadL(p, len);
	delete iMessageDataImpl->iOpaque;
	iMessageDataImpl->iOpaque = opaque;
	CleanupStack::Pop(opaque);
	}

EXPORT_C void CMessageData::SetOpaqueDataL(const TDesC8* aData, TUid aDataType)
	{
	HBufC8* copy = aData ? aData->AllocL() : NULL;
	delete iMessageDataImpl->iOpaque;
	iMessageDataImpl->iOpaque = copy;
	iDataType = aDataType;
	}

EXPORT_C const TPtrC8 CMessageData::OpaqueData() const
	{
	return iMessageDataImpl->iOpaque ? TPtrC8(*iMessageDataImpl->iOpaque) : TPtrC8();
	}

// ---- CSendingServiceInfo: what a service says about itself (no service makes one here, but callers may)
CSendingServiceInfo::CSendingServiceInfo()
	{
	}

void CSendingServiceInfo::ConstructL()
	{
	iServiceInfoImpl = new (ELeave) CSendingServiceInfoImpl;
	}

EXPORT_C CSendingServiceInfo* CSendingServiceInfo::NewL()
	{
	CSendingServiceInfo* self = NewLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CSendingServiceInfo* CSendingServiceInfo::NewLC()
	{
	CSendingServiceInfo* self = new (ELeave) CSendingServiceInfo;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

EXPORT_C CSendingServiceInfo::~CSendingServiceInfo()
	{
	delete iServiceInfoImpl;
	}

EXPORT_C CSendingServiceInfo* CSendingServiceInfo::CopyLC() const
	{
	CSendingServiceInfo* copy = NewLC();
	copy->SetServiceNameL(ServiceName());
	copy->SetServiceMenuNameL(ServiceMenuName());
	copy->SetServiceAddressL(ServiceAddress());
	copy->SetServiceId(ServiceId());
	copy->SetServiceProviderId(ServiceProviderId());
	copy->SetTechnologyTypeId(TechnologyTypeId());
	copy->SetServiceCapabilities(ServiceCapabilities());
	copy->SetServiceFeatures(ServiceFeatures());
	return copy;
	}

EXPORT_C void CSendingServiceInfo::SetServiceNameL(const TDesC& aServiceName)
	{
	SetBufL(iServiceInfoImpl->iName, aServiceName);
	}

EXPORT_C const TPtrC CSendingServiceInfo::ServiceName() const
	{
	return Ptr(iServiceInfoImpl->iName);
	}

EXPORT_C void CSendingServiceInfo::SetServiceMenuNameL(const TDesC& aServiceMenuName)
	{
	SetBufL(iServiceInfoImpl->iMenuName, aServiceMenuName);
	}

EXPORT_C const TPtrC CSendingServiceInfo::ServiceMenuName() const
	{
	return Ptr(iServiceInfoImpl->iMenuName);
	}

EXPORT_C void CSendingServiceInfo::SetServiceAddressL(const TDesC& aServiceAddress)
	{
	SetBufL(iServiceInfoImpl->iAddress, aServiceAddress);
	}

EXPORT_C const TPtrC CSendingServiceInfo::ServiceAddress() const
	{
	return Ptr(iServiceInfoImpl->iAddress);
	}

EXPORT_C void CSendingServiceInfo::SetServiceId(TUid aServiceId)
	{
	iServiceInfoImpl->iServiceId = aServiceId;
	}

EXPORT_C TUid CSendingServiceInfo::ServiceId() const
	{
	return iServiceInfoImpl->iServiceId;
	}

EXPORT_C void CSendingServiceInfo::SetServiceProviderId(TUid aServiceProviderId)
	{
	iServiceInfoImpl->iProviderId = aServiceProviderId;
	}

EXPORT_C TUid CSendingServiceInfo::ServiceProviderId() const
	{
	return iServiceInfoImpl->iProviderId;
	}

EXPORT_C void CSendingServiceInfo::SetTechnologyTypeId(TUid aTechnologyType)
	{
	iServiceInfoImpl->iTechnologyType = aTechnologyType;
	}

EXPORT_C TUid CSendingServiceInfo::TechnologyTypeId() const
	{
	return iServiceInfoImpl->iTechnologyType;
	}

EXPORT_C void CSendingServiceInfo::SetServiceCapabilities(TSendingCapabilities aServiceCapabilities)
	{
	iServiceInfoImpl->iCapabilities = aServiceCapabilities;
	}

EXPORT_C TSendingCapabilities CSendingServiceInfo::ServiceCapabilities() const
	{
	return iServiceInfoImpl->iCapabilities;
	}

EXPORT_C void CSendingServiceInfo::SetServiceFeatures(TInt aServiceFeatures)
	{
	iServiceInfoImpl->iFeatures = aServiceFeatures;
	}

EXPORT_C TInt CSendingServiceInfo::ServiceFeatures() const
	{
	return iServiceInfoImpl->iFeatures;
	}

// ---- CSendUi: no sending services
CSendUi::CSendUi()
	{
	}

void CSendUi::ConstructL()
	{
	iSendUiImpl = new (ELeave) CSendUiImpl;
	}

EXPORT_C CSendUi* CSendUi::NewL()
	{
	CSendUi* self = NewLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CSendUi* CSendUi::NewLC()
	{
	CSendUi* self = new (ELeave) CSendUi;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

EXPORT_C CSendUi::~CSendUi()
	{
	delete iSendUiImpl;
	}

// 2026-12-08 (the phone): the item is added, dimmed (hidden in an Avkon menu). Nothing added made S60's Notepad and
// Calendar panic EIKCOCTL 8 (EEikPanicNoSuchMenuItem) as soon as their Options menu opened with a note or an entry:
// they dim it, or mark it item-specific, right after asking for it
static void AddDimmedItemL(CEikMenuPane& aMenuPane, TInt aIndex, TInt aCommandId, const TDesC& aText)
	{
	CEikMenuPaneItem::SData data;
	data.iCommandId = aCommandId;
	data.iCascadeId = 0;
	data.iFlags = EEikMenuItemDimmed;
	data.iText = aText;
	data.iExtraText = KNullDesC;
	const TInt count = aMenuPane.NumberOfItemsInPane();
	aMenuPane.InsertMenuItemL(data, aIndex < 0 || aIndex > count ? count : aIndex);
	}

EXPORT_C void CSendUi::AddSendMenuItemL(CEikMenuPane& aMenuPane, TInt aIndex, TInt aCommandId,
	TSendingCapabilities /*aRequiredCapabilities*/)
	{
	AddDimmedItemL(aMenuPane, aIndex, aCommandId, FPTXT("Send", "שלח"));
	}

EXPORT_C void CSendUi::AddTypedMenuItemL(TSendUiMenuType aMenuType, CEikMenuPane& aMenuPane, TInt aIndex,
	TInt aCommandId, TSendingCapabilities /*aRequiredCapabilities*/)
	{
	AddDimmedItemL(aMenuPane, aIndex, aCommandId, aMenuType == EWriteMenu ? FPTXT("Write", "כתוב") : FPTXT("Send", "שלח"));
	}

// no service to choose: the query is "cancelled"
EXPORT_C TUid CSendUi::ShowSendQueryL(const CMessageData* /*aMessageData*/,
	TSendingCapabilities /*aRequiredCapabilities*/, CArrayFix<TUid>* /*aServicesToDim*/, const TDesC& /*aTitleText*/)
	{
	return KNullUid;
	}

EXPORT_C TUid CSendUi::ShowTypedQueryL(TSendUiMenuType /*aMenuType*/, const CMessageData* /*aMessageData*/,
	TSendingCapabilities /*aRequiredCapabilities*/, CArrayFix<TUid>* /*aServicesToDim*/, const TDesC& /*aTitleText*/)
	{
	return KNullUid;
	}

EXPORT_C void CSendUi::ShowQueryAndSendL(const CMessageData* /*aMessageData*/,
	TSendingCapabilities /*aRequiredCapabilities*/, CArrayFix<TUid>* /*aServicesToDim*/, TUid /*aBioTypeUid*/,
	TBool /*aLaunchEditorEmbedded*/, const TDesC& /*aTitleText*/)
	{
	}

EXPORT_C void CSendUi::ShowTypedQueryAndSendL(TSendUiMenuType /*aMenuType*/, const CMessageData* /*aMessageData*/,
	TSendingCapabilities /*aRequiredCapabilities*/, CArrayFix<TUid>* /*aServicesToDim*/, TUid /*aBioTypeUid*/,
	TBool /*aLaunchEditorEmbedded*/, const TDesC& /*aTitleText*/)
	{
	}

EXPORT_C void CSendUi::CreateAndSendMessageL(TUid /*aServiceUid*/, const CMessageData* /*aMessageData*/,
	TUid /*aBioTypeUid*/, TBool /*aLaunchEditorEmbedded*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C TBool CSendUi::ValidateServiceL(TUid /*aServiceUid*/, TSendingCapabilities /*aRequiredCapabilities*/)
	{
	return EFalse;
	}

EXPORT_C TInt CSendUi::ServiceCapabilitiesL(TUid /*aServiceUid*/, TSendingCapabilities& aServiceCapabilities)
	{
	aServiceCapabilities = TSendingCapabilities();
	return KErrNotSupported;
	}

// 2026-12-08: S60's Calendar asks it in CCalenSend::ConstructL (its Options menu on an entry): no BIO messages
EXPORT_C TBool CSendUi::CanSendBioMessage(TUid /*aBioMessageUid*/) const
	{
	return EFalse;
	}

EXPORT_C void CSendUi::AvailableServicesL(RPointerArray<CSendingServiceInfo>& /*aServiceList*/,
	TUid /*aServiceProvider*/)
	{
	}

EXPORT_C TUid CSendUi::TechnologyType(TUid /*aServiceUid*/) const
	{
	return KNullUid;
	}

// ---- the plug-in side: no plug-ins, no message server
EXPORT_C CSendingService* CSendingService::NewL(const TUid& /*aImplementationUid*/, CCoeEnv& /*aCoeEnv*/,
	CSendUiSingleton& /*aSingleton*/)
	{
	User::Leave(KErrNotSupported);
	return NULL;
	}

EXPORT_C CSendingService::CSendingService(CCoeEnv& aCoeEnv, CSendUiSingleton& aSingleton)
	: iCoeEnv(aCoeEnv), iSingleton(aSingleton)
	{
	}

EXPORT_C CSendingService::~CSendingService()
	{
	}

EXPORT_C CSendUiSingleton* CSendUiSingleton::NewL()
	{
	return new (ELeave) CSendUiSingleton;
	}

EXPORT_C CMsvSession& CSendUiSingleton::MsvSessionL()
	{
	User::Leave(KErrNotSupported);
	return *reinterpret_cast<CMsvSession*>(this);	// not reached
	}

EXPORT_C CClientMtmRegistry& CSendUiSingleton::ClientMtmRegistryL()
	{
	User::Leave(KErrNotSupported);
	return *reinterpret_cast<CClientMtmRegistry*>(this);	// not reached
	}

EXPORT_C CMtmUiRegistry& CSendUiSingleton::MtmUiRegistryL()
	{
	User::Leave(KErrNotSupported);
	return *reinterpret_cast<CMtmUiRegistry*>(this);	// not reached
	}

EXPORT_C CMtmUiDataRegistry& CSendUiSingleton::MtmUiDataRegistryL()
	{
	User::Leave(KErrNotSupported);
	return *reinterpret_cast<CMtmUiDataRegistry*>(this);	// not reached
	}
