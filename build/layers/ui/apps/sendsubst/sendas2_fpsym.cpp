// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// sendas2_fpsym.cpp -- a stand-in sendas2.dll for old .sis apps: a SendAs client with no message types.
//
// Why: as sendui_fpsym.cpp. S60 3rd Edition apps that build their own "Send" list ask SendAs for the message types
// (RSendAs::Connect, FilteredMessageTypesL, CSendAsMessageTypes). This build has no SendAs server: Connect returns
// KErrNotSupported, the type list is empty, creating or sending a message leaves KErrNotSupported and the
// asynchronous calls complete with it. Close does nothing (no session or subsession was opened).
// The export table is the 2010 library's (sendas2U.DEF, beside this file: Nokia's
// sf/mw/messagingmw/messagingfw/sendas/client/eabi/sendas2U.DEF from the N8 source release RM-596 10.011.012,
// EPL-1.0, distribution policy 7). 2026-12-08: every export is implemented (before, only the 13 DEdit 0.76.3 imports
// were, and any other one was the emitter's unimplemented-export stub, which panics EUSRNIMP). The account and
// message type lists are the real classes (their 2010 headers), so a caller can fill and read them; RSendAsMessage
// is declared here by its 2010 header's names (rsendasmessage.h pulls in the whole messaging client, msvapi.h).
#include <e32base.h>
#include <badesca.h>
#include <s32strm.h>
#include <rsendas.h>
#include <csendasaccounts.h>
#include <csendasmessagetypes.h>
#include <tsendasmessagetypefilter.h>

class CRichText;
class RFile;
class CMsvSendOperation
	{
public:
	class TSendOperationProgress;
	};

class RSendAsMessage : public RSubSessionBase
	{
public:
	enum TSendAsRecipientType
		{
		ESendAsRecipientTo = 0x01,
		ESendAsRecipientCc,
		ESendAsRecipientBcc
		};
	IMPORT_C void CreateL(RSendAs& aSendAs, TSendAsAccount aAccount);
	IMPORT_C void CreateL(RSendAs& aSendAs, TUid aMessageType);
	IMPORT_C void SendMessage(TRequestStatus& aStatus);
	IMPORT_C void SendMessageAndCloseL();
	IMPORT_C void SendMessageConfirmed(TRequestStatus& aStatus);
	IMPORT_C void SendMessageConfirmedAndCloseL();
	IMPORT_C void LaunchEditorAndCloseL();
	IMPORT_C void SaveMessageAndCloseL();
	IMPORT_C void ProgressL(CMsvSendOperation::TSendOperationProgress& aProgress);
	IMPORT_C void SetBodyTextL(const CRichText& aBody);
	IMPORT_C void SetBodyTextL(const TDesC& aBody);
	IMPORT_C void SetSubjectL(const TDesC& aSubject);
	IMPORT_C void SetBioTypeL(TUid aBioType);
	IMPORT_C void AddRecipientL(const TDesC& aAddress, TSendAsRecipientType aRecipientType);
	IMPORT_C void AddRecipientL(const TDesC& aAddress, const TDesC& aAlias, TSendAsRecipientType aRecipientType);
	IMPORT_C void AddAttachment(const TDesC& aFilePath, const TDesC8& aMimeType, TUint aCharset, TRequestStatus& aStatus);
	IMPORT_C void AddAttachment(const TDesC& aFilePath, const TDesC8& aMimeType, TRequestStatus& aStatus);
	IMPORT_C void AddAttachment(const TDesC& aFilePath, TRequestStatus& aStatus);
	IMPORT_C void AddAttachment(RFile& aFile, const TDesC8& aMimeType, TUint aCharset, TRequestStatus& aStatus);
	IMPORT_C void AddAttachment(RFile& aFile, const TDesC8& aMimeType, TRequestStatus& aStatus);
	IMPORT_C void AddAttachment(RFile& aFile, TRequestStatus& aStatus);
	IMPORT_C void AddLinkedAttachment(const TDesC& aFilePath, const TDesC8& aMimeType, TUint aCharset, TRequestStatus& aStatus);
	IMPORT_C void AddLinkedAttachment(const TDesC& aFilePath, const TDesC8& aMimeType, TRequestStatus& aStatus);
	IMPORT_C void AddLinkedAttachment(const TDesC& aFilePath, TRequestStatus& aStatus);
	IMPORT_C void CreateAttachmentL(const TDesC& aFileName, RFile& aAttachmentFile);
	IMPORT_C void CreateAttachmentL(const TDesC& aFileName, RFile& aAttachmentFile, const TDesC8& aMimeType);
	IMPORT_C void CreateAttachmentL(const TDesC& aFileName, RFile& aAttachmentFile, const TDesC8& aMimeType, TUint aCharset);
	IMPORT_C void Cancel();
	IMPORT_C void Close();
	IMPORT_C void SetCharacterSetL(const TUint aCharset);
private:
	TAny* iAny;
	};

static void Complete(TRequestStatus& aStatus)
	{
	TRequestStatus* status = &aStatus;
	User::RequestComplete(status, KErrNotSupported);
	}

// ---- the message type list: names and UIDs, as the 2010 class keeps them
CSendAsMessageTypes::CSendAsMessageTypes()
	{
	}

void CSendAsMessageTypes::ConstructL()
	{
	iMessageTypeNames = new (ELeave) CDesCArrayFlat(4);
	}

EXPORT_C CSendAsMessageTypes* CSendAsMessageTypes::NewL()
	{
	CSendAsMessageTypes* self = new (ELeave) CSendAsMessageTypes;
	CleanupStack::PushL(self);
	self->ConstructL();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CSendAsMessageTypes::~CSendAsMessageTypes()
	{
	delete iMessageTypeNames;
	iMessageTypeUids.Close();
	}

EXPORT_C const MDesCArray& CSendAsMessageTypes::AvailableMessageTypes() const
	{
	return *iMessageTypeNames;
	}

EXPORT_C TUid CSendAsMessageTypes::MessageTypeUid(TInt aIndex) const
	{
	return aIndex >= 0 && aIndex < iMessageTypeUids.Count() ? iMessageTypeUids[aIndex] : KNullUid;
	}

EXPORT_C TPtrC CSendAsMessageTypes::NameFromUidL(const TUid aUid) const
	{
	for (TInt i = 0; i < iMessageTypeUids.Count(); i++)
		if (iMessageTypeUids[i] == aUid)
			return (*iMessageTypeNames)[i];
	User::Leave(KErrNotFound);
	return TPtrC();
	}

EXPORT_C TUid CSendAsMessageTypes::UidFromNameL(const TDesC& aName) const
	{
	for (TInt i = 0; i < iMessageTypeNames->Count(); i++)
		if ((*iMessageTypeNames)[i] == aName)
			return iMessageTypeUids[i];
	User::Leave(KErrNotFound);
	return KNullUid;
	}

EXPORT_C TInt CSendAsMessageTypes::Count() const
	{
	return iMessageTypeUids.Count();
	}

EXPORT_C void CSendAsMessageTypes::Reset()
	{
	iMessageTypeNames->Reset();
	iMessageTypeUids.Reset();
	}

EXPORT_C void CSendAsMessageTypes::InternalizeL(RReadStream& aReadStream)
	{
	Reset();
	const TInt count = aReadStream.ReadInt32L();
	for (TInt i = 0; i < count; i++)
		{
		const TUid uid = TUid::Uid(aReadStream.ReadInt32L());
		const TInt len = aReadStream.ReadInt32L();
		HBufC* name = HBufC::NewLC(len);
		TPtr p = name->Des();
		aReadStream.ReadL(p, len);
		AppendMessageTypeL(*name, uid);
		CleanupStack::PopAndDestroy(name);
		}
	}

EXPORT_C void CSendAsMessageTypes::ExternalizeL(RWriteStream& aWriteStream) const
	{
	aWriteStream.WriteInt32L(Count());
	for (TInt i = 0; i < Count(); i++)
		{
		aWriteStream.WriteInt32L(iMessageTypeUids[i].iUid);
		aWriteStream.WriteInt32L((*iMessageTypeNames)[i].Length());
		aWriteStream.WriteL((*iMessageTypeNames)[i]);
		}
	}

EXPORT_C void CSendAsMessageTypes::AppendMessageTypeL(const TDesC& aMessageTypeName, TUid aMessageTypeUid)
	{
	iMessageTypeNames->AppendL(aMessageTypeName);
	TInt r = iMessageTypeUids.Append(aMessageTypeUid);
	if (r != KErrNone)
		{
		iMessageTypeNames->Delete(iMessageTypeNames->Count() - 1);
		User::Leave(r);
		}
	}

EXPORT_C void CSendAsMessageTypes::RemoveMessageType(TInt aIndex)
	{
	if (aIndex >= 0 && aIndex < Count())
		{
		iMessageTypeNames->Delete(aIndex);
		iMessageTypeUids.Remove(aIndex);
		}
	}

EXPORT_C TInt CSendAsMessageTypes::Size() const
	{
	TInt size = 4;
	for (TInt i = 0; i < Count(); i++)
		size += 8 + (*iMessageTypeNames)[i].Size();
	return size;
	}

// ---- the account list, as the 2010 class keeps it
CSendAsAccounts::CSendAsAccounts()
	{
	}

void CSendAsAccounts::ConstructL()
	{
	iAccountNames = new (ELeave) CDesCArrayFlat(4);
	}

EXPORT_C CSendAsAccounts* CSendAsAccounts::NewL()
	{
	CSendAsAccounts* self = new (ELeave) CSendAsAccounts;
	CleanupStack::PushL(self);
	self->ConstructL();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CSendAsAccounts::~CSendAsAccounts()
	{
	delete iAccountNames;
	iAccounts.Close();
	}

EXPORT_C TUid CSendAsAccounts::MessageType() const
	{
	return iMessageType;
	}

EXPORT_C void CSendAsAccounts::SetMessageType(TUid aMessageType)
	{
	iMessageType = aMessageType;
	}

EXPORT_C const MDesCArray& CSendAsAccounts::AccountNames() const
	{
	return *iAccountNames;
	}

EXPORT_C TSendAsAccount CSendAsAccounts::Account(TInt aIndex) const
	{
	return aIndex >= 0 && aIndex < iAccounts.Count() ? iAccounts[aIndex] : 0;
	}

EXPORT_C TPtrC CSendAsAccounts::NameFromAccountL(const TSendAsAccount aAccount) const
	{
	for (TInt i = 0; i < iAccounts.Count(); i++)
		if (iAccounts[i] == aAccount)
			return (*iAccountNames)[i];
	User::Leave(KErrNotFound);
	return TPtrC();
	}

EXPORT_C TSendAsAccount CSendAsAccounts::AccountFromNameL(const TDesC& aName) const
	{
	for (TInt i = 0; i < iAccountNames->Count(); i++)
		if ((*iAccountNames)[i] == aName)
			return iAccounts[i];
	User::Leave(KErrNotFound);
	return 0;
	}

EXPORT_C TInt CSendAsAccounts::Count() const
	{
	return iAccounts.Count();
	}

EXPORT_C void CSendAsAccounts::Reset()
	{
	iAccountNames->Reset();
	iAccounts.Reset();
	}

EXPORT_C void CSendAsAccounts::InternalizeL(RReadStream& aReadStream)
	{
	Reset();
	iMessageType = TUid::Uid(aReadStream.ReadInt32L());
	const TInt count = aReadStream.ReadInt32L();
	for (TInt i = 0; i < count; i++)
		{
		const TSendAsAccount account = aReadStream.ReadInt32L();
		const TInt len = aReadStream.ReadInt32L();
		HBufC* name = HBufC::NewLC(len);
		TPtr p = name->Des();
		aReadStream.ReadL(p, len);
		AppendAccountL(*name, account);
		CleanupStack::PopAndDestroy(name);
		}
	}

EXPORT_C void CSendAsAccounts::ExternalizeL(RWriteStream& aWriteStream) const
	{
	aWriteStream.WriteInt32L(iMessageType.iUid);
	aWriteStream.WriteInt32L(Count());
	for (TInt i = 0; i < Count(); i++)
		{
		aWriteStream.WriteInt32L(iAccounts[i]);
		aWriteStream.WriteInt32L((*iAccountNames)[i].Length());
		aWriteStream.WriteL((*iAccountNames)[i]);
		}
	}

EXPORT_C void CSendAsAccounts::AppendAccountL(const TDesC& aAccountName, TSendAsAccount aAccount)
	{
	iAccountNames->AppendL(aAccountName);
	TInt r = iAccounts.Append(aAccount);
	if (r != KErrNone)
		{
		iAccountNames->Delete(iAccountNames->Count() - 1);
		User::Leave(r);
		}
	}

EXPORT_C void CSendAsAccounts::RemoveAccount(TInt aIndex)
	{
	if (aIndex >= 0 && aIndex < Count())
		{
		iAccountNames->Delete(aIndex);
		iAccounts.Remove(aIndex);
		}
	}

EXPORT_C TInt CSendAsAccounts::Size() const
	{
	TInt size = 8;
	for (TInt i = 0; i < Count(); i++)
		size += 8 + (*iAccountNames)[i].Size();
	return size;
	}

// ---- the filter: a plain value
EXPORT_C TSendAsMessageTypeFilter::TSendAsMessageTypeFilter()
	: iMessageCapability(KNullUid), iValue(0), iCondition(RSendAs::ESendAsNoCondition)
	{
	}

EXPORT_C TSendAsMessageTypeFilter::TSendAsMessageTypeFilter(TUid aMsgCap)
	: iMessageCapability(aMsgCap), iValue(0), iCondition(RSendAs::ESendAsNoCondition)
	{
	}

EXPORT_C TSendAsMessageTypeFilter::TSendAsMessageTypeFilter(TUid aMsgCap, TInt aVal, RSendAs::TSendAsConditionType aCond)
	: iMessageCapability(aMsgCap), iValue(aVal), iCondition(aCond)
	{
	}

EXPORT_C void TSendAsMessageTypeFilter::Reset()
	{
	iMessageCapability = KNullUid;
	iValue = 0;
	iCondition = RSendAs::ESendAsNoCondition;
	}

// ---- the session: no server
EXPORT_C TInt RSendAs::Connect()
	{
	return KErrNotSupported;
	}

EXPORT_C TInt RSendAs::Connect(TInt /*aMessageSlots*/)
	{
	return KErrNotSupported;
	}

EXPORT_C void RSendAs::FilteredMessageTypesL(CSendAsMessageTypes& aMessageTypeInfo)
	{
	aMessageTypeInfo.Reset();
	}

EXPORT_C TInt RSendAs::FilterAgainstCapability(TUid /*aMessageCapability*/)
	{
	return KErrNone;
	}

EXPORT_C TInt RSendAs::FilterAgainstCapability(TUid /*aMessageCapability*/, TInt /*aValue*/,
	TSendAsConditionType /*aConditionType*/)
	{
	return KErrNone;
	}

EXPORT_C TInt RSendAs::ResetMessageFilter()
	{
	return KErrNone;
	}

EXPORT_C void RSendAs::AvailableAccountsL(TUid aMessageType, CSendAsAccounts& aAccounts)
	{
	aAccounts.Reset();
	aAccounts.SetMessageType(aMessageType);
	}

// ---- the message: nothing to create it in
EXPORT_C void RSendAsMessage::CreateL(RSendAs& /*aSendAs*/, TSendAsAccount /*aAccount*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::CreateL(RSendAs& /*aSendAs*/, TUid /*aMessageType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SendMessage(TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::SendMessageAndCloseL()
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SendMessageConfirmed(TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::SendMessageConfirmedAndCloseL()
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::LaunchEditorAndCloseL()
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SaveMessageAndCloseL()
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::ProgressL(CMsvSendOperation::TSendOperationProgress& /*aProgress*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SetBodyTextL(const CRichText& /*aBody*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SetBodyTextL(const TDesC& /*aBody*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SetSubjectL(const TDesC& /*aSubject*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SetBioTypeL(TUid /*aBioType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::AddRecipientL(const TDesC& /*aAddress*/, TSendAsRecipientType /*aRecipientType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::AddRecipientL(const TDesC& /*aAddress*/, const TDesC& /*aAlias*/,
	TSendAsRecipientType /*aRecipientType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::AddAttachment(const TDesC& /*aFilePath*/, const TDesC8& /*aMimeType*/,
	TUint /*aCharset*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddAttachment(const TDesC& /*aFilePath*/, const TDesC8& /*aMimeType*/,
	TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddAttachment(const TDesC& /*aFilePath*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddAttachment(RFile& /*aFile*/, const TDesC8& /*aMimeType*/, TUint /*aCharset*/,
	TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddAttachment(RFile& /*aFile*/, const TDesC8& /*aMimeType*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddAttachment(RFile& /*aFile*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddLinkedAttachment(const TDesC& /*aFilePath*/, const TDesC8& /*aMimeType*/,
	TUint /*aCharset*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddLinkedAttachment(const TDesC& /*aFilePath*/, const TDesC8& /*aMimeType*/,
	TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::AddLinkedAttachment(const TDesC& /*aFilePath*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::CreateAttachmentL(const TDesC& /*aFileName*/, RFile& /*aAttachmentFile*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::CreateAttachmentL(const TDesC& /*aFileName*/, RFile& /*aAttachmentFile*/,
	const TDesC8& /*aMimeType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::CreateAttachmentL(const TDesC& /*aFileName*/, RFile& /*aAttachmentFile*/,
	const TDesC8& /*aMimeType*/, TUint /*aCharset*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::Cancel()
	{
	}

EXPORT_C void RSendAsMessage::Close()
	{
	}

EXPORT_C void RSendAsMessage::SetCharacterSetL(const TUint /*aCharset*/)
	{
	User::Leave(KErrNotSupported);
	}
