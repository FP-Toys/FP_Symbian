// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// sendas2_fpsym.cpp -- a stand-in sendas2.dll for old .sis apps: a SendAs client with no message types.
//
// Why: as sendui_fpsym.cpp. S60 3rd Edition apps that build their own "Send" list ask SendAs for the message types
// (RSendAs::Connect, FilteredMessageTypesL, CSendAsMessageTypes). This build has no SendAs server: Connect returns
// KErrNotSupported, the type list is empty, creating or sending a message leaves KErrNotSupported and the
// asynchronous calls complete with it. Close does nothing (no session or subsession was opened).
// The functions are the ones DEdit 0.76.3 imports (ordinals 4, 10, 11, 14, 18, 19, 21, 23, 38, 52, 67, 68, 79; its
// import table, 2026-11-29); the export table is the 2010 library's (sendas2U.DEF, beside this file: Nokia's
// sf/mw/messagingmw/messagingfw/sendas/client/eabi/sendas2U.DEF from the N8 source release RM-596 10.011.012,
// EPL-1.0, distribution policy 7). The classes are declared by the 2010 headers' names and signatures.
#include <e32base.h>
#include <badesca.h>

class CSendAsMessageTypes : public CBase
	{
public:
	IMPORT_C static CSendAsMessageTypes* NewL();
	~CSendAsMessageTypes();
	IMPORT_C const MDesCArray& AvailableMessageTypes() const;
	IMPORT_C TUid MessageTypeUid(TInt aIndex) const;
private:
	CDesCArrayFlat* iNames;
	};

class RSendAs : public RSessionBase
	{
public:
	IMPORT_C TInt Connect();
	IMPORT_C void FilteredMessageTypesL(CSendAsMessageTypes& aMessageTypeInfo);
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
	IMPORT_C void CreateL(RSendAs& aSendAs, TUid aMessageType);
	IMPORT_C void SetBodyTextL(const TDesC& aBody);
	IMPORT_C void AddRecipientL(const TDesC& aAddress, TSendAsRecipientType aRecipientType);
	IMPORT_C void AddRecipientL(const TDesC& aAddress, const TDesC& aAlias, TSendAsRecipientType aRecipientType);
	IMPORT_C void AddLinkedAttachment(const TDesC& aFilePath, TRequestStatus& aStatus);
	IMPORT_C void SendMessageConfirmed(TRequestStatus& aStatus);
	IMPORT_C void LaunchEditorAndCloseL();
	IMPORT_C void Close();
	};

static void Complete(TRequestStatus& aStatus)
	{
	TRequestStatus* status = &aStatus;
	User::RequestComplete(status, KErrNotSupported);
	}

EXPORT_C CSendAsMessageTypes* CSendAsMessageTypes::NewL()
	{
	CSendAsMessageTypes* self = new (ELeave) CSendAsMessageTypes;
	CleanupStack::PushL(self);
	self->iNames = new (ELeave) CDesCArrayFlat(1);
	CleanupStack::Pop(self);
	return self;
	}

CSendAsMessageTypes::~CSendAsMessageTypes()
	{
	delete iNames;
	}

EXPORT_C const MDesCArray& CSendAsMessageTypes::AvailableMessageTypes() const
	{
	return *iNames;
	}

EXPORT_C TUid CSendAsMessageTypes::MessageTypeUid(TInt /*aIndex*/) const
	{
	return KNullUid;
	}

EXPORT_C TInt RSendAs::Connect()
	{
	return KErrNotSupported;
	}

EXPORT_C void RSendAs::FilteredMessageTypesL(CSendAsMessageTypes& /*aMessageTypeInfo*/)
	{
	}

EXPORT_C void RSendAsMessage::CreateL(RSendAs& /*aSendAs*/, TUid /*aMessageType*/)
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::SetBodyTextL(const TDesC& /*aBody*/)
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

EXPORT_C void RSendAsMessage::AddLinkedAttachment(const TDesC& /*aFilePath*/, TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::SendMessageConfirmed(TRequestStatus& aStatus)
	{
	Complete(aStatus);
	}

EXPORT_C void RSendAsMessage::LaunchEditorAndCloseL()
	{
	User::Leave(KErrNotSupported);
	}

EXPORT_C void RSendAsMessage::Close()
	{
	}
