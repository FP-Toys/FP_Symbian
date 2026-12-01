// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// commonui_fpsym.cpp -- a stand-in commonui.dll for old .sis apps: the document handler (CDocumentHandler), plainly.
//
// Why (2026-11-30, docs/work-plan.md task 14): S60's commonui.dll (classicui commonuis/CommonUi) needs the phonebook,
// DRM, the SIP and service provider settings, the installer client and more, which this build has not. Quickoffice's
// file manager makes a CDocumentHandler when it starts (its file list plugin, ces_filelistfmplugin.dll: NewL,
// InParamListL, OpenTempFileL, SetExitObserver, OpenFileEmbeddedL); with a stub DLL it was killed there.
// Here the document handler hands a file to the application registered for its data type, through the app list
// server (RApaLsSession::StartDocument): not embedded, so the application opens in its own window, and the exit
// observer is never told. The parameter list is a real one (servicehandler.dll). The rest of the 2010 library's
// exports (COMMONUIU.DEF beside this file: CErrorUI, CFindItemEngine and more) are left to the emitter's
// unimplemented-export stubs: they panic if called.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <apgcli.h>
#include <apmstd.h>
#include <documenthandler.h>
#include <aiwgenericparam.h>

CDocumentHandler::CDocumentHandler()
	{
	}

void CDocumentHandler::ConstructL()
	{
	}

EXPORT_C CDocumentHandler* CDocumentHandler::NewL()
	{
	CDocumentHandler* self = NewLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CDocumentHandler* CDocumentHandler::NewLC()
	{
	CDocumentHandler* self = new (ELeave) CDocumentHandler;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

EXPORT_C CDocumentHandler* CDocumentHandler::NewL(CEikProcess* /*aProcess*/)
	{
	return NewL();
	}

EXPORT_C CDocumentHandler* CDocumentHandler::NewLC(CEikProcess* /*aProcess*/)
	{
	return NewLC();
	}

EXPORT_C CDocumentHandler::~CDocumentHandler()
	{
	delete iInParams;
	if (iApaLs)
		{
		iApaLs->Close();
		delete iApaLs;
		}
	iSharableFS.Close();
	}

// the app list server, connected the first time
RApaLsSession* CDocumentHandler::ApaLs()
	{
	if (!iApaLs)
		{
		RApaLsSession* ls = new RApaLsSession;
		if (ls && ls->Connect() == KErrNone)
			iApaLs = ls;
		else
			delete ls;
		}
	return iApaLs;
	}

// a handle to an existing file that another process may use (the file server session is shared)
EXPORT_C void CDocumentHandler::OpenTempFileL(const TDesC& aFileName, RFile& aSharableFile)
	{
	if (!iSharableFS.Handle())
		{
		User::LeaveIfError(iSharableFS.Connect());
		User::LeaveIfError(iSharableFS.ShareProtected());
		}
	User::LeaveIfError(aSharableFile.Open(iSharableFS, aFileName, EFileShareReadersOnly | EFileRead));
	}

EXPORT_C CAiwGenericParamList& CDocumentHandler::InParamListL()
	{
	if (!iInParams)
		iInParams = CAiwGenericParamList::NewL();
	return *iInParams;
	}

EXPORT_C const CAiwGenericParamList* CDocumentHandler::OutParamList()
	{
	return NULL;
	}

// the application for the file: by the data type when there is one, else by what the recognizers say
EXPORT_C TInt CDocumentHandler::OpenFileL(RFile& aSharableFile, TDataType& aDataType)
	{
	RApaLsSession* ls = ApaLs();
	if (!ls)
		return KErrNotReady;
	TThreadId thread;
	const TInt r = aDataType.Des8().Length() ? ls->StartDocument(aSharableFile, aDataType, thread)
		: ls->StartDocument(aSharableFile, thread);
	TFileName name;
	aSharableFile.FullName(name);
	RDebug::Print(_L("commonui: open %S -> %d"), &name, r);
	return r;
	}

EXPORT_C TInt CDocumentHandler::OpenFileEmbeddedL(RFile& aSharableFile, TDataType& aDataType,
		const CAiwGenericParamList& /*aParamList*/)
	{
	return OpenFileL(aSharableFile, aDataType);
	}

EXPORT_C TInt CDocumentHandler::OpenFileEmbeddedL(RFile& aSharableFile, TDataType& aDataType)
	{
	return OpenFileL(aSharableFile, aDataType);
	}

EXPORT_C TInt CDocumentHandler::OpenFileL(const TDesC& aFileName, TDataType& aDataType)
	{
	RApaLsSession* ls = ApaLs();
	if (!ls)
		return KErrNotReady;
	TThreadId thread;
	const TInt r = aDataType.Des8().Length() ? ls->StartDocument(aFileName, aDataType, thread)
		: ls->StartDocument(aFileName, thread);
	RDebug::Print(_L("commonui: open %S -> %d"), &aFileName, r);
	return r;
	}

EXPORT_C TInt CDocumentHandler::OpenFileEmbeddedL(const TDesC& aFileName, TDataType& aDataType)
	{
	return OpenFileL(aFileName, aDataType);
	}

// an application is registered for the type
EXPORT_C TBool CDocumentHandler::CanOpenL(const TDataType& aDataType)
	{
	RApaLsSession* ls = ApaLs();
	TUid uid = KNullUid;
	return ls && ls->AppForDataType(aDataType, uid) == KErrNone && uid != KNullUid;
	}

EXPORT_C TBool CDocumentHandler::CanHandleL(const TDataType& aDataType)
	{
	return CanOpenL(aDataType);
	}

EXPORT_C TInt CDocumentHandler::HandlerAppUid(TUid& aUid)
	{
	aUid = KNullUid;
	return KErrNotFound;
	}

EXPORT_C void CDocumentHandler::SetExitObserver(MAknServerAppExitObserver* /*aObserver*/)
	{
	}
