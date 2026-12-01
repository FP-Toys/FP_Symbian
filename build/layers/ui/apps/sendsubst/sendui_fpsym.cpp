// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// sendui_fpsym.cpp -- a stand-in sendui.dll for old .sis apps: "Send" that sends nothing.
//
// Why: S60 3rd Edition apps import the Send UI (CSendUi, CMessageData) for their "Send" menu, and many create it in
// their app UI's ConstructL. This build has no messaging (no message server, MTMs or SendUi's service plug-ins), and
// a stub DLL panics (EUSRNIMP) on the first call, so such an app would not start. Here creating the objects
// succeeds and sending leaves KErrNotSupported, which the app shows as an error note.
// The functions are the ones DEdit 0.76.3 imports (ordinals 6, 10, 49 and 50; read from its import table,
// 2026-11-29); the export table is the 2010 library's (SENDUIU.DEF, beside this file: Nokia's
// sf/mw/messagingmw/messagingfw/senduiservices/eabi/SENDUIU.DEF from the N8 source release RM-596 10.011.012,
// EPL-1.0, distribution policy 7), so an app's other ordinals stay the emitter's unimplemented-export stub.
// The classes are declared here, by the 2010 headers' names and signatures (the mangled names in the .def): the
// app reaches the objects only through these exports and the CBase virtual destructor.
#include <e32base.h>

class CMessageData : public CBase
	{
public:
	IMPORT_C static CMessageData* NewL();
	IMPORT_C void AppendAttachmentL(const TDesC& aFilePath);
	};

class CSendUi : public CBase
	{
public:
	IMPORT_C static CSendUi* NewL();
	IMPORT_C void CreateAndSendMessageL(TUid aServiceUid, const CMessageData* aMessageData, TUid aBioTypeUid,
		TBool aLaunchEmbedded);
	};

EXPORT_C CMessageData* CMessageData::NewL()
	{
	return new (ELeave) CMessageData;
	}

EXPORT_C void CMessageData::AppendAttachmentL(const TDesC& /*aFilePath*/)
	{
	}

EXPORT_C CSendUi* CSendUi::NewL()
	{
	return new (ELeave) CSendUi;
	}

EXPORT_C void CSendUi::CreateAndSendMessageL(TUid /*aServiceUid*/, const CMessageData* /*aMessageData*/,
	TUid /*aBioTypeUid*/, TBool /*aLaunchEmbedded*/)
	{
	User::Leave(KErrNotSupported);
	}
