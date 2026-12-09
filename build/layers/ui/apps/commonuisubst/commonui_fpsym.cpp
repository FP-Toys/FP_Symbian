// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// commonui_fpsym.cpp -- a stand-in commonui.dll for old .sis apps: the document handler (CDocumentHandler), plainly.
//
// Why (2026-11-30, docs/work-plan.md task 14): S60's commonui.dll (classicui commonuis/CommonUi) needs the phonebook,
// DRM, the SIP and service provider settings, the installer client and more, which this build has not. Quickoffice's
// file manager makes a CDocumentHandler when it starts (its file list plugin, ces_filelistfmplugin.dll: NewL,
// InParamListL, OpenTempFileL, SetExitObserver, OpenFileEmbeddedL); with a stub DLL it was killed there.
// Here the document handler hands a file to the application registered for its data type, through the app list
// server (RApaLsSession::StartDocument): not embedded, so the application opens in its own window, and the exit
// observer is never told. The parameter list is a real one (servicehandler.dll).
// 2026-12-08 (the phone: S60's Calendar panicked EUSRNIMP on a call into another stand-in, sendui): EVERY export of
// the 2010 library's .def (COMMONUIU.DEF beside this file) is implemented now: the document handler also saves,
// copies and moves files (Calendar's "Save" of an attachment), and the item finder, its "Find" menu and the find item
// dialog find nothing (Notepad's and Calendar's "Find"). No call into commonui can be the unimplemented-export stub.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <apgcli.h>
#include <apacmdln.h>
#include <apmstd.h>
#include <apgtask.h>
#include <coemain.h>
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

// our own applications by the file's extension, as Files (apps/fpexplorer) opens them (2026-12-07, S60's File
// manager): pictures in the Gallery, text in the editor, Word and Excel files in Documents, PDF in the reader, and
// .sis/.jar packages in the installer. Most of these types have no recognizer or registered application in this build,
// so the app list server alone found nothing ("File can't be opened"). KErrNotFound: not one of ours
static TBool HasExt(const TDesC& aExt, const TText* const* aList, TInt aCount)
	{
	for (TInt i = 0; i < aCount; i++)
		if (aExt.CompareF(TPtrC(aList[i])) == 0)
			return ETrue;
	return EFalse;
	}

// our applications' UIDs (their .mmp files), to find one that is running
static TUint32 AppUidOf(const TText* aExe)
	{
	const TPtrC exe(aExe);
	if (exe == _L("fpgallery.exe")) return 0xE0FB0069;
	if (exe == _L("fpedit.exe")) return 0xE0FB0035;
	if (exe == _L("fpword.exe")) return 0xE0FB0080;
	if (exe == _L("fppdf.exe")) return 0xE0FB0062;
	return 0;
	}

static TInt OpenByExtension(RApaLsSession& aLs, const TDesC& aFileName)
	{
	static const TText* const KImages[] = { (const TText*)L".jpg", (const TText*)L".jpeg", (const TText*)L".png",
		(const TText*)L".gif", (const TText*)L".bmp", (const TText*)L".mbm" };
	static const TText* const KTexts[] = { (const TText*)L".txt", (const TText*)L".log", (const TText*)L".ini",
		(const TText*)L".md", (const TText*)L".xml", (const TText*)L".htm", (const TText*)L".html",
		(const TText*)L".cfg" };
	static const TText* const KDocs[] = { (const TText*)L".docx", (const TText*)L".doc", (const TText*)L".xlsx",
		(const TText*)L".csv" };
	static const TText* const KPackages[] = { (const TText*)L".sis", (const TText*)L".sisx", (const TText*)L".jar",
		(const TText*)L".jad" };
	const TPtrC ext = TParsePtrC(aFileName).Ext();
	const TText* exe = NULL;
	if (HasExt(ext, KImages, sizeof(KImages) / sizeof(KImages[0])))
		exe = (const TText*)L"fpgallery.exe";
	else if (HasExt(ext, KTexts, sizeof(KTexts) / sizeof(KTexts[0])))
		exe = (const TText*)L"fpedit.exe";
	else if (HasExt(ext, KDocs, sizeof(KDocs) / sizeof(KDocs[0])))
		exe = (const TText*)L"fpword.exe";
	else if (ext.CompareF(_L(".pdf")) == 0)
		exe = (const TText*)L"fppdf.exe";
	else if (HasExt(ext, KPackages, sizeof(KPackages) / sizeof(KPackages[0])))
		{
		// the installer is a plain program: the package's name on its command line, as Files starts it
		RProcess installer;
		TInt r = installer.Create(_L("fpinstall.exe"), aFileName);
		if (r == KErrNone)
			{
			installer.Resume();
			installer.Close();
			}
		return r;
		}
	if (!exe)
		return KErrNotFound;
	// the application running already (the phone, 2026-12-07: a spreadsheet from File manager while Documents was
	// open did not open): the file goes to it (CEikAppUi::OpenFileL, which our applications override) and it comes to
	// the front, as S60's document handler does. Else a new one with the file on its command line
	const TUint32 uid = AppUidOf(exe);
	CCoeEnv* env = CCoeEnv::Static();
	if (uid && env)
		{
		TApaTask task = TApaTaskList(env->WsSession()).FindApp(TUid::Uid(uid));
		if (task.Exists())
			{
			const TInt sent = task.SwitchOpenFile(aFileName);
			task.BringToForeground();
			RDebug::Print(_L("commonui: %S to the running 0x%08x -> %d"), &aFileName, uid, sent);
			return sent;
			}
		}
	CApaCommandLine* cmd = NULL;
	TRAPD(r, cmd = CApaCommandLine::NewL());
	if (r != KErrNone)
		return r;
	TRAP(r, cmd->SetExecutableNameL(TPtrC(exe)); cmd->SetDocumentNameL(aFileName));
	cmd->SetCommandL(EApaCommandOpen);
	if (r == KErrNone)
		r = aLs.StartApp(*cmd);
	delete cmd;
	return r;
	}

// the application for the file: one of ours by its extension, else by the data type when there is one, else by what
// the recognizers say
EXPORT_C TInt CDocumentHandler::OpenFileL(RFile& aSharableFile, TDataType& aDataType)
	{
	RApaLsSession* ls = ApaLs();
	if (!ls)
		return KErrNotReady;
	{
	TFileName full;
	aSharableFile.FullName(full);
	const TInt own = OpenByExtension(*ls, full);
	if (own != KErrNotFound)
		{
		RDebug::Print(_L("commonui: open %S (by its extension) -> %d"), &full, own);
		return own;
		}
	}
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
	const TInt own = OpenByExtension(*ls, aFileName);
	if (own != KErrNotFound)
		{
		RDebug::Print(_L("commonui: open %S (by its extension) -> %d"), &aFileName, own);
		return own;
		}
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

// --- the item finder and its "Find" menu (2026-12-07, S60's Notepad: apps/../components_ui.py "npdlib"). This
// build has no phone, messaging or browser to hand a found number, address or link to, so they find nothing: the
// finder never has a current item, and the menu adds no item and handles no command. Declared here by the 2010
// headers' names and signatures (itemfinder.h, finditemmenu.h: the mangled names in COMMONUIU.DEF); the nested
// CFindItemExt keeps the real one's layout, since its users read iItemType through the reference they get
class CEikRichTextEditor;
class CEikMenuPane;
class MItemFinderObserver;
class TCharFormat;
class CRichText;

class CItemFinder : public CBase
	{
public:
	enum TItemType { ENoneSelected = 0, EUrlAddress = 1, EEmailAddress = 2, EPhoneNumber = 4, EUriScheme = 8 };
	enum TFindDirection { EInit = 0, ENextDown = 1, ENextUp = 2, EInitDown = 3, EInitUp = 4 };
	class CFindItemExt : public CBase
		{
	public:
		IMPORT_C ~CFindItemExt();
		TItemType iItemType;
		HBufC* iItemDescriptor;
		TInt iStart;
		TInt iEnd;
		};
	IMPORT_C static CItemFinder* NewL(TInt aFindFlags);
	IMPORT_C TBool NextItemOrScrollL(TFindDirection aDirection);
	IMPORT_C void SetFindModeL(TInt aFindFlags);
	IMPORT_C void SetEditor(CEikRichTextEditor** aEditor);
	IMPORT_C TInt PositionOfNextItem(TFindDirection aDirection);
	IMPORT_C void ResetCurrentItem();
	IMPORT_C CFindItemExt& CurrentItemExt();
	IMPORT_C TPtrC CurrentSelection();
	// 2026-12-08: the rest of the .def's CItemFinder (its observer, its tap handling and its MParser functions)
	IMPORT_C void AddObserver(MItemFinderObserver& aObserver);
	IMPORT_C TItemType CurrentItem();
	IMPORT_C TBool ParseThisText(const CRichText& aTextObj, TBool aAllowBack, TInt aStartScan, TInt aScanLength,
		TInt& aStartTag, TInt& aTagLength);
	IMPORT_C const TDesC& CreateDoItText(const CRichText& aTextObj, TInt aStartText, TInt aLength);
	IMPORT_C TBool ItemWasTappedL(const TPoint aTappedPoint);
	IMPORT_C void SetExternalLinks(CArrayPtrFlat<CFindItemExt>* aLinks);
	IMPORT_C void ActivateThisTextL(const CRichText& aTextObj, TInt aStartText, TInt aLength);
	IMPORT_C void GetRolloverFormat(TCharFormat& aFormat);
	IMPORT_C void GetRecogniseFormat(TCharFormat& aFormat);
	IMPORT_C void MParser_Reserved_2();
	IMPORT_C TBool ConfirmCursorOverTag(const CRichText& aTextObj, TInt aTagStart, TInt aTagLen, TInt aCurPos);
	IMPORT_C void ResolveAndSetItemTypeL(TInt aStart);
	IMPORT_C void Release();
	IMPORT_C TBool ReformatOnRollover() const;
	IMPORT_C TBool ReformatOnRecognise() const;
	~CItemFinder();
private:
	CFindItemExt* iCurrentItemExt;
	};

EXPORT_C CItemFinder::CFindItemExt::~CFindItemExt()
	{
	delete iItemDescriptor;
	}

EXPORT_C CItemFinder* CItemFinder::NewL(TInt /*aFindFlags*/)
	{
	CItemFinder* self = new (ELeave) CItemFinder;
	CleanupStack::PushL(self);
	self->iCurrentItemExt = new (ELeave) CFindItemExt;
	self->iCurrentItemExt->iItemType = ENoneSelected;
	CleanupStack::Pop(self);
	return self;
	}

CItemFinder::~CItemFinder()
	{
	delete iCurrentItemExt;
	}

EXPORT_C TBool CItemFinder::NextItemOrScrollL(TFindDirection /*aDirection*/)
	{
	return EFalse;		// nothing found: the editor scrolls as it would without a finder
	}

EXPORT_C void CItemFinder::SetFindModeL(TInt /*aFindFlags*/)
	{
	}

EXPORT_C void CItemFinder::SetEditor(CEikRichTextEditor** /*aEditor*/)
	{
	}

EXPORT_C TInt CItemFinder::PositionOfNextItem(TFindDirection /*aDirection*/)
	{
	return KErrNotFound;
	}

EXPORT_C void CItemFinder::ResetCurrentItem()
	{
	}

EXPORT_C CItemFinder::CFindItemExt& CItemFinder::CurrentItemExt()
	{
	return *iCurrentItemExt;
	}

EXPORT_C TPtrC CItemFinder::CurrentSelection()
	{
	return TPtrC();
	}

EXPORT_C void CItemFinder::AddObserver(MItemFinderObserver& /*aObserver*/)
	{
	}

EXPORT_C CItemFinder::TItemType CItemFinder::CurrentItem()
	{
	return ENoneSelected;
	}

EXPORT_C TBool CItemFinder::ParseThisText(const CRichText& /*aTextObj*/, TBool /*aAllowBack*/, TInt /*aStartScan*/,
	TInt /*aScanLength*/, TInt& aStartTag, TInt& aTagLength)
	{
	aStartTag = 0;
	aTagLength = 0;
	return EFalse;
	}

EXPORT_C const TDesC& CItemFinder::CreateDoItText(const CRichText& /*aTextObj*/, TInt /*aStartText*/,
	TInt /*aLength*/)
	{
	return KNullDesC;
	}

EXPORT_C TBool CItemFinder::ItemWasTappedL(const TPoint /*aTappedPoint*/)
	{
	return EFalse;
	}

// the links stay the caller's (nothing is found in them)
EXPORT_C void CItemFinder::SetExternalLinks(CArrayPtrFlat<CFindItemExt>* /*aLinks*/)
	{
	}

EXPORT_C void CItemFinder::ActivateThisTextL(const CRichText& /*aTextObj*/, TInt /*aStartText*/, TInt /*aLength*/)
	{
	}

EXPORT_C void CItemFinder::GetRolloverFormat(TCharFormat& /*aFormat*/)
	{
	}

EXPORT_C void CItemFinder::GetRecogniseFormat(TCharFormat& /*aFormat*/)
	{
	}

EXPORT_C void CItemFinder::MParser_Reserved_2()
	{
	}

EXPORT_C TBool CItemFinder::ConfirmCursorOverTag(const CRichText& /*aTextObj*/, TInt /*aTagStart*/,
	TInt /*aTagLen*/, TInt /*aCurPos*/)
	{
	return EFalse;
	}

EXPORT_C void CItemFinder::ResolveAndSetItemTypeL(TInt /*aStart*/)
	{
	}

EXPORT_C void CItemFinder::Release()
	{
	}

EXPORT_C TBool CItemFinder::ReformatOnRollover() const
	{
	return EFalse;
	}

EXPORT_C TBool CItemFinder::ReformatOnRecognise() const
	{
	return EFalse;
	}

// Avkon's item finder (2010 aknitemfinder.h): only its item type is named here
class CAknItemFinder
	{
public:
	enum TItemType { ENoneSelected = 0 };
	};

class CFindItemMenu : public CBase
	{
public:
	enum TMenuItem { ECallItem = 0 };
	IMPORT_C static CFindItemMenu* NewL(const TInt aCommandId);
	// 2026-12-08: the rest of the .def's CFindItemMenu
	IMPORT_C void HandleCallL(const TDesC& aSenderDescriptor);
	IMPORT_C void HandleVoIPCallL(const TDesC& aSenderDescriptor);
	IMPORT_C void SetCallbackNumber(const TDesC& aPhoneNumber);
	IMPORT_C void AddItemFinderMenuL(CAknItemFinder* aItemFinder, CEikMenuPane* aMenuPane, TInt aIndex,
		const TDesC& aSenderDescriptor, TBool aKnownSender, TBool aIsContextMenu);
	IMPORT_C void AddItemFindMenuL(CItemFinder* aItemFinder, CEikMenuPane* aMenuPane, TInt aIndex,
		const TDesC& aSenderDescriptor, TBool aKnownSender, TBool aIsContextMenu);
	IMPORT_C void SetSenderDescriptorType(CAknItemFinder::TItemType aType);
	IMPORT_C void SetSenderDescriptorType(CItemFinder::TItemType aType);
	IMPORT_C void SetSenderHighlightStatus(TBool aStatus);
	IMPORT_C void SetSenderDisplayText(const TDesC& aText);
	IMPORT_C void SetMenuItemVisibility(TMenuItem aItem, TBool aVisible);
	IMPORT_C static CFindItemMenu* NewLC(const TInt aCommandId);
	IMPORT_C void DisplayFindItemMenuItemL(CEikMenuPane& aMenuPane, const TInt aIndex);
	IMPORT_C void DisplayFindItemCascadeMenuL(CEikMenuPane& aMenuPane) const;
	IMPORT_C TBool CommandIsValidL(const TInt aCommandId) const;
	IMPORT_C TInt SearchCase(const TInt aCommandId) const;
	IMPORT_C void UpdateItemFinderMenuL(TInt aResource, CEikMenuPane* aMenuPane);
	IMPORT_C void HandleItemFinderCommandL(TInt aCommand);
	IMPORT_C void AttachItemFinderMenuL(TInt aResource);
	};

EXPORT_C CFindItemMenu* CFindItemMenu::NewL(const TInt /*aCommandId*/)
	{
	return new (ELeave) CFindItemMenu;
	}

EXPORT_C CFindItemMenu* CFindItemMenu::NewLC(const TInt aCommandId)
	{
	CFindItemMenu* self = NewL(aCommandId);
	CleanupStack::PushL(self);
	return self;
	}

EXPORT_C void CFindItemMenu::DisplayFindItemMenuItemL(CEikMenuPane& /*aMenuPane*/, const TInt /*aIndex*/)
	{
	}

EXPORT_C void CFindItemMenu::DisplayFindItemCascadeMenuL(CEikMenuPane& /*aMenuPane*/) const
	{
	}

EXPORT_C TBool CFindItemMenu::CommandIsValidL(const TInt /*aCommandId*/) const
	{
	return EFalse;
	}

EXPORT_C TInt CFindItemMenu::SearchCase(const TInt /*aCommandId*/) const
	{
	return 0;
	}

EXPORT_C void CFindItemMenu::UpdateItemFinderMenuL(TInt /*aResource*/, CEikMenuPane* /*aMenuPane*/)
	{
	}

EXPORT_C void CFindItemMenu::HandleItemFinderCommandL(TInt /*aCommand*/)
	{
	}

EXPORT_C void CFindItemMenu::AttachItemFinderMenuL(TInt /*aResource*/)
	{
	}

// no phone: nothing to call
EXPORT_C void CFindItemMenu::HandleCallL(const TDesC& /*aSenderDescriptor*/)
	{
	}

EXPORT_C void CFindItemMenu::HandleVoIPCallL(const TDesC& /*aSenderDescriptor*/)
	{
	}

EXPORT_C void CFindItemMenu::SetCallbackNumber(const TDesC& /*aPhoneNumber*/)
	{
	}

// the "Find" menu adds no item (nothing is found): S60's Notepad viewer asks for it in DynInitMenuPaneL
EXPORT_C void CFindItemMenu::AddItemFinderMenuL(CAknItemFinder* /*aItemFinder*/, CEikMenuPane* /*aMenuPane*/,
	TInt /*aIndex*/, const TDesC& /*aSenderDescriptor*/, TBool /*aKnownSender*/, TBool /*aIsContextMenu*/)
	{
	}

EXPORT_C void CFindItemMenu::AddItemFindMenuL(CItemFinder* /*aItemFinder*/, CEikMenuPane* /*aMenuPane*/,
	TInt /*aIndex*/, const TDesC& /*aSenderDescriptor*/, TBool /*aKnownSender*/, TBool /*aIsContextMenu*/)
	{
	}

EXPORT_C void CFindItemMenu::SetSenderDescriptorType(CAknItemFinder::TItemType /*aType*/)
	{
	}

EXPORT_C void CFindItemMenu::SetSenderDescriptorType(CItemFinder::TItemType /*aType*/)
	{
	}

EXPORT_C void CFindItemMenu::SetSenderHighlightStatus(TBool /*aStatus*/)
	{
	}

EXPORT_C void CFindItemMenu::SetSenderDisplayText(const TDesC& /*aText*/)
	{
	}

EXPORT_C void CFindItemMenu::SetMenuItemVisibility(TMenuItem /*aItem*/, TBool /*aVisible*/)
	{
	}

// the find item dialog (finditemdialog.h; S60's Notepad: Find > phone number, mail address, link; Calendar's entry
// view the same): nothing is found, so there is no list to show. ExecuteLD returns at once, as the 2010 dialog does
// when the user leaves it, and deletes the dialog. Its CAknDialog functions are exported but never reached
#include <finditemengine.h>
#include <coedef.h>		// TKeyResponse
#include <w32std.h>		// TKeyEvent, TEventCode

class CFindItemDialog : public CBase
	{
public:
	IMPORT_C static CFindItemDialog* NewL(const TDesC& aPlainText,
		const CFindItemEngine::TFindItemSearchCase aSearchCase);
	IMPORT_C ~CFindItemDialog();
	IMPORT_C TInt ExecuteLD();
	IMPORT_C TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);
	IMPORT_C void ProcessCommandL(TInt aCommandId);
	IMPORT_C void DynInitMenuPaneL(TInt aMenuId, CEikMenuPane* aMenuPane);
	};

EXPORT_C CFindItemDialog* CFindItemDialog::NewL(const TDesC& /*aPlainText*/,
	const CFindItemEngine::TFindItemSearchCase /*aSearchCase*/)
	{
	return new (ELeave) CFindItemDialog;
	}

EXPORT_C CFindItemDialog::~CFindItemDialog()
	{
	}

EXPORT_C TInt CFindItemDialog::ExecuteLD()
	{
	RDebug::Printf("commonui: find item dialog: nothing found");
	delete this;
	return 0;
	}

EXPORT_C TKeyResponse CFindItemDialog::OfferKeyEventL(const TKeyEvent& /*aKeyEvent*/, TEventCode /*aType*/)
	{
	return EKeyWasNotConsumed;
	}

EXPORT_C void CFindItemDialog::ProcessCommandL(TInt /*aCommandId*/)
	{
	}

EXPORT_C void CFindItemDialog::DynInitMenuPaneL(TInt /*aMenuId*/, CEikMenuPane* /*aMenuPane*/)
	{
	}

// the phonebook's AIW notification interface (2010 MPbkAiwNotify): no phonebook
class CAiwGenericParamList;
class MPBAiwNotify
	{
public:
	IMPORT_C TInt HandleNotifyL(TInt aCmdId, TInt aEventId, CAiwGenericParamList& aEventParamList,
		const CAiwGenericParamList& aInParamList);
	};

EXPORT_C TInt MPBAiwNotify::HandleNotifyL(TInt /*aCmdId*/, TInt /*aEventId*/, CAiwGenericParamList& /*aEventParamList*/,
	const CAiwGenericParamList& /*aInParamList*/)
	{
	return KErrNone;
	}

// ---- CAiwGenericParamConsumer (2026-12-07): S60's File manager's document derives from it (CFileManagerDocument),
// and with the unimplemented-export stub its constructor panicked (EUSRNIMP) before the application had a window.
// As in the 2010 library (classicui commonuis/CommonUi/src/GenericParamConsumer.cpp, EPL-1.0, Nokia): the embedding
// parameters are read from the document's store and the output ones written back
#include <GenericParamConsumer.h>
#include <s32mem.h>
#include <s32stor.h>

// commonuis/CommonUi/inc/DocConstants.h
const TUid KUidEmbedInputStream  = { 0x1000 };
const TUid KUidEmbedOutputStream = { 0x2000 };

EXPORT_C CAiwGenericParamConsumer::CAiwGenericParamConsumer(CEikApplication& aApp) : CAknDocument(aApp)
	{
	}

EXPORT_C CAiwGenericParamConsumer::~CAiwGenericParamConsumer()
	{
	delete iParams;
	}

EXPORT_C void CAiwGenericParamConsumer::RestoreL(const CStreamStore& aStore, const CStreamDictionary& aStreamDic)
	{
	RStoreReadStream stream;
	TStreamId id = aStreamDic.At(KUidEmbedInputStream);
	delete iParams;
	iParams = NULL;
	iParams = CAiwGenericParamList::NewL();
	stream.OpenLC(aStore, id);
	iParams->InternalizeL(stream);
	CleanupStack::PopAndDestroy();  // stream
	iStore = const_cast<CStreamStore*>(&aStore);
	iStreamDic = const_cast<CStreamDictionary*>(&aStreamDic);
	}

EXPORT_C void CAiwGenericParamConsumer::SetOutputParamsL(const CAiwGenericParamList* aParamList)
	{
	if (iStore && iStreamDic && aParamList)
		{
		RStoreWriteStream outStream;
		TStreamId id = outStream.CreateLC(*iStore);
		aParamList->ExternalizeL(outStream);
		iStore->CommitL();
		CleanupStack::PopAndDestroy(); // outStream
		iStreamDic->AssignL(KUidEmbedOutputStream, id);
		outStream.CreateLC(*iStore);
		iStreamDic->ExternalizeL(outStream);
		iStore->CommitL();
		CleanupStack::PopAndDestroy();
		}
	}

// --- the error note (2026-12-08, S60's Calendar: its notifier shows one when the entry view fails to open, and the
// stub panicked there instead): the system's text for the error, through the text resolver (commonengine), in a
// global error note. The query is shown as a note too; both answer whether there was text to show
#include <ErrorUI.h>
#include <textresolver.h>
#include <AknGlobalNote.h>
#include "../common/fptext.h"	// FPTXT: the texts in Hebrew with the device language Hebrew

EXPORT_C CErrorUI* CErrorUI::NewL()
	{
	CErrorUI* self = ConstructLC();
	CleanupStack::Pop(self);
	return self;
	}

EXPORT_C CErrorUI* CErrorUI::NewLC()
	{
	return ConstructLC();
	}

EXPORT_C CErrorUI* CErrorUI::NewL(CCoeEnv& /*aEnv*/)
	{
	return NewL();
	}

EXPORT_C CErrorUI* CErrorUI::NewLC(CCoeEnv& /*aEnv*/)
	{
	return ConstructLC();
	}

CErrorUI* CErrorUI::ConstructLC()
	{
	CErrorUI* self = new (ELeave) CErrorUI;
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

void CErrorUI::ConstructL()
	{
	iTextResolver = CTextResolver::NewL();
	}

EXPORT_C CErrorUI::~CErrorUI()
	{
	delete iTextResolver;
	}

EXPORT_C TBool CErrorUI::ShowGlobalErrorNoteL(TInt aError, CTextResolver::TErrorContext aContext)
	{
	RDebug::Printf("commonui: error note for %d", aError);
	const TDesC& text = iTextResolver->ResolveErrorString(aError, aContext);
	if (!text.Length())
		{
		return EFalse;
		}
	CAknGlobalNote* note = CAknGlobalNote::NewLC();
	note->ShowNoteL(EAknGlobalErrorNote, text);
	CleanupStack::PopAndDestroy(note);
	return ETrue;
	}

EXPORT_C TBool CErrorUI::ShowGlobalErrorQueryL(TInt aError, CTextResolver::TErrorContext aContext)
	{
	return ShowGlobalErrorNoteL(aError, aContext);
	}

// --- saving, copying and moving (2026-12-08, S60's Calendar: "Save" in an entry's attachment list calls
// CopyL(RFile, name)). S60's document handler asked for the memory and put the file in the folder for its type; here
// the file goes to "Others" on the memory card (E:\Others\) when there is one, else in the phone memory
// (C:\Data\Others\), under its own name, or "name(1).ext" when that is taken; a global note says where. The data type
// is not used (no type folders). GetPath gives that folder
_LIT(KFpSymSaveCard, "E:\\Others\\");
_LIT(KFpSymSavePhone, "C:\\Data\\Others\\");

// the folder to save in, made when missing
static void SaveFolderL(RFs& aFs, TDes& aFolder)
	{
	TVolumeInfo vol;
	aFolder = (aFs.Volume(vol, EDriveE) == KErrNone && !(vol.iDrive.iMediaAtt & KMediaAttWriteProtected))
		? KFpSymSaveCard() : KFpSymSavePhone();
	const TInt r = aFs.MkDirAll(aFolder);
	if (r != KErrNone && r != KErrAlreadyExists)
		User::Leave(r);
	}

// aFolder + the name (path parts dropped), with "(n)" before the extension while the name is taken
static void TargetNameL(RFs& aFs, const TDesC& aFolder, const TDesC& aName, TDes& aTarget)
	{
	TParsePtrC parse(aName);
	TPtrC name = parse.Name();
	TPtrC ext = parse.Ext();
	if (!name.Length() && !ext.Length())
		name.Set(_L("file"));
	for (TInt n = 0; n < 1000; n++)
		{
		aTarget = aFolder;
		if (aTarget.Length() + name.Length() + ext.Length() + 6 > aTarget.MaxLength())
			User::Leave(KErrBadName);
		aTarget.Append(name);
		if (n)
			{
			aTarget.Append('(');
			aTarget.AppendNum(n);
			aTarget.Append(')');
			}
		aTarget.Append(ext);
		TEntry entry;
		if (aFs.Entry(aTarget, entry) == KErrNotFound)
			return;
		}
	User::Leave(KErrAlreadyExists);
	}

static void SavedNoteL(const TDesC& aTarget)
	{
	RDebug::Print(_L("commonui: saved %S"), &aTarget);
	TBuf<KMaxFileName + 16> text;
	text.Append(FPTXT("Saved: ", "נשמר: "));
	text.Append(aTarget.Left(Min(aTarget.Length(), KMaxFileName)));
	CAknGlobalNote* note = CAknGlobalNote::NewLC();
	note->ShowNoteL(EAknGlobalConfirmationNote, text);
	CleanupStack::PopAndDestroy(note);
	}

// the content of an open file into a new file (aTarget)
static void CopyFromHandleL(RFs& aFs, const RFile& aFrom, const TDesC& aTarget)
	{
	RFile from;
	User::LeaveIfError(from.Duplicate(aFrom));
	CleanupClosePushL(from);
	TInt pos = 0;
	User::LeaveIfError(from.Seek(ESeekStart, pos));
	RFile to;
	User::LeaveIfError(to.Create(aFs, aTarget, EFileWrite | EFileShareExclusive));
	CleanupClosePushL(to);
	HBufC8* buf = HBufC8::NewLC(16 * 1024);
	TPtr8 p = buf->Des();
	TInt r = KErrNone;
	for (;;)
		{
		r = from.Read(p);
		if (r != KErrNone || p.Length() == 0)
			break;
		r = to.Write(p);
		if (r != KErrNone)
			break;
		}
	CleanupStack::PopAndDestroy(buf);
	if (r == KErrNone)
		r = to.Flush();
	CleanupStack::PopAndDestroy(&to);
	CleanupStack::PopAndDestroy(&from);
	if (r != KErrNone)
		{
		aFs.Delete(aTarget);
		User::Leave(r);
		}
	}

static TInt SaveBytesL(const TDesC8& aContent, const TDesC& aName)
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	TFileName folder, target;
	SaveFolderL(fs, folder);
	TargetNameL(fs, folder, aName, target);
	RFile file;
	User::LeaveIfError(file.Create(fs, target, EFileWrite | EFileShareExclusive));
	TInt r = file.Write(aContent);
	if (r == KErrNone)
		r = file.Flush();
	file.Close();
	if (r != KErrNone)
		fs.Delete(target);
	User::LeaveIfError(r);
	CleanupStack::PopAndDestroy(&fs);
	SavedNoteL(target);
	return KErrNone;
	}

EXPORT_C TInt CDocumentHandler::SaveL(const TDesC8& aContent, TDataType& /*aDataType*/, const TUint /*aAttr*/)
	{
	return SaveBytesL(aContent, KNullDesC);
	}

EXPORT_C TInt CDocumentHandler::SaveL(const TDesC8& aContent, TDataType& /*aDataType*/, const TDesC& aName,
	const TUint /*aAttr*/)
	{
	return SaveBytesL(aContent, aName);
	}

EXPORT_C TInt CDocumentHandler::CopyL(const RFile& aFileOld, const TDesC& aNameNew, TDataType& /*aDataType*/,
	const TUint /*aAttr*/)
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	TFileName name(aNameNew);
	if (!TParsePtrC(name).NameAndExt().Length())
		aFileOld.Name(name);
	TFileName folder, target;
	SaveFolderL(fs, folder);
	TargetNameL(fs, folder, name, target);
	CopyFromHandleL(fs, aFileOld, target);
	CleanupStack::PopAndDestroy(&fs);
	SavedNoteL(target);
	return KErrNone;
	}

EXPORT_C TInt CDocumentHandler::CopyL(const TDesC& aFileNameOld, const TDesC& aNameNew, TDataType& aDataType,
	const TUint aAttr)
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	RFile from;
	User::LeaveIfError(from.Open(fs, aFileNameOld, EFileRead | EFileShareReadersOnly));
	CleanupClosePushL(from);
	const TInt r = CopyL(from, aNameNew.Length() ? aNameNew : aFileNameOld, aDataType, aAttr);
	CleanupStack::PopAndDestroy(2, &fs);
	return r;
	}

EXPORT_C TInt CDocumentHandler::MoveL(const TDesC& aFileNameOld, const TDesC& aNameNew, TDataType& aDataType,
	const TUint aAttr)
	{
	const TInt r = CopyL(aFileNameOld, aNameNew, aDataType, aAttr);
	if (r == KErrNone)
		{
		RFs fs;
		if (fs.Connect() == KErrNone)
			{
			fs.Delete(aFileNameOld);
			fs.Close();
			}
		}
	return r;
	}

// into the "Others" folder under the root the caller names, without a note
EXPORT_C TInt CDocumentHandler::SilentMoveL(const TDesC& aFileNameOld, const TDesC& aNameNew, const TDesC& aRootPath,
	TDataType& /*aDataType*/, const TUint /*aAttr*/)
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	TFileName folder(aRootPath);
	if (folder.Length() && folder[folder.Length() - 1] != '\\')
		folder.Append('\\');
	folder.Append(_L("Others\\"));
	TInt r = fs.MkDirAll(folder);
	if (r != KErrNone && r != KErrAlreadyExists)
		User::Leave(r);
	TFileName target;
	TargetNameL(fs, folder, aNameNew.Length() ? aNameNew : aFileNameOld, target);
	r = fs.Rename(aFileNameOld, target);
	if (r != KErrNone && r != KErrNotFound && r != KErrPathNotFound)		// another drive: copy and delete
		{
		RFile from;
		User::LeaveIfError(from.Open(fs, aFileNameOld, EFileRead | EFileShareReadersOnly));
		CleanupClosePushL(from);
		CopyFromHandleL(fs, from, target);
		CleanupStack::PopAndDestroy(&from);
		r = fs.Delete(aFileNameOld);
		}
	User::LeaveIfError(r);
	CleanupStack::PopAndDestroy(&fs);
	return KErrNone;
	}

// a file of this content in the temporary folder, opened for the caller (who closes it)
EXPORT_C void CDocumentHandler::SaveTempFileL(const TDesC8& aContent, TDataType& /*aDataType*/,
	const TDesC& aFileName, RFile& aSharableFile)
	{
	if (!iSharableFS.Handle())
		{
		User::LeaveIfError(iSharableFS.Connect());
		User::LeaveIfError(iSharableFS.ShareProtected());
		}
	_LIT(KTempFolder, "C:\\System\\Temp\\");
	TInt r = iSharableFS.MkDirAll(KTempFolder);
	if (r != KErrNone && r != KErrAlreadyExists)
		User::Leave(r);
	TFileName path(KTempFolder);
	TParsePtrC parse(aFileName);
	path.Append(parse.NameAndExt().Length() ? parse.NameAndExt() : TPtrC(_L("temp.dat")));
	User::LeaveIfError(aSharableFile.Replace(iSharableFS, path, EFileWrite | EFileShareReadersOrWriters));
	r = aSharableFile.Write(aContent);
	TInt pos = 0;
	if (r == KErrNone)
		r = aSharableFile.Seek(ESeekStart, pos);
	if (r != KErrNone)
		{
		aSharableFile.Close();
		User::Leave(r);
		}
	}

EXPORT_C TBool CDocumentHandler::CanSaveL(const TDataType& /*aDataType*/)
	{
	return ETrue;
	}

// where files are saved (the 2010 one: the folder of the last one saved)
EXPORT_C TInt CDocumentHandler::GetPath(TDes& aPath)
	{
	RFs fs;
	TInt r = fs.Connect();
	if (r != KErrNone)
		return r;
	TFileName folder;
	TRAP(r, SaveFolderL(fs, folder));
	fs.Close();
	if (r == KErrNone)
		aPath = folder.Left(Min(folder.Length(), aPath.MaxLength()));
	return r;
	}

EXPORT_C void CDocumentHandler::CheckFileNameExtension(TDes& /*aFileName*/, const TDataType& /*aDatatype*/)
	{
	}

// no progressive download players
EXPORT_C TBool CDocumentHandler::CanHandleProgressivelyL(const TDataType& /*aDataType*/, TUid& aUid)
	{
	aUid = KNullUid;
	return EFalse;
	}

EXPORT_C void CDocumentHandler::GetProgressiveDownloadAppUidsL(RArray<TInt32>& aUidList)
	{
	aUidList.Reset();
	}

// --- the last exports of the .def (2026-12-08): the 2010 classes' non-virtual thunks (their CItemFinder is also an
// MParser, 4 bytes in; their CFindItemDialog's MEikMenuObserver is 156 bytes in) and the vtable of the 2010 rich
// text editor container. Nobody calls them but through the 2010 classes' own vtables; each thunk moves "this" back
// and goes to the function, as the compiler's thunk does
asm(
	"\t.text\n\t.arm\n\t.align 2\n"
#define FPSYM_THUNK(thunk, target, n) \
	"\t.globl " thunk "\n\t.type " thunk ",%function\n" thunk ":\n\tsub r0, r0, #" #n "\n\tb " target "\n"
	FPSYM_THUNK("_ZThn156_N15CFindItemDialog15ProcessCommandLEi", "_ZN15CFindItemDialog15ProcessCommandLEi", 156)
	FPSYM_THUNK("_ZThn156_N15CFindItemDialog16DynInitMenuPaneLEiP12CEikMenuPane",
		"_ZN15CFindItemDialog16DynInitMenuPaneLEiP12CEikMenuPane", 156)
	FPSYM_THUNK("_ZThn4_N11CItemFinder13ParseThisTextERK9CRichTextiiiRiS3_",
		"_ZN11CItemFinder13ParseThisTextERK9CRichTextiiiRiS3_", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder14CreateDoItTextERK9CRichTextii", "_ZN11CItemFinder14CreateDoItTextERK9CRichTextii", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder17ActivateThisTextLERK9CRichTextii",
		"_ZN11CItemFinder17ActivateThisTextLERK9CRichTextii", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder17GetRolloverFormatER11TCharFormat", "_ZN11CItemFinder17GetRolloverFormatER11TCharFormat", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder18GetRecogniseFormatER11TCharFormat",
		"_ZN11CItemFinder18GetRecogniseFormatER11TCharFormat", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder18MParser_Reserved_2Ev", "_ZN11CItemFinder18MParser_Reserved_2Ev", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder20ConfirmCursorOverTagERK9CRichTextiii",
		"_ZN11CItemFinder20ConfirmCursorOverTagERK9CRichTextiii", 4)
	FPSYM_THUNK("_ZThn4_N11CItemFinder7ReleaseEv", "_ZN11CItemFinder7ReleaseEv", 4)
	FPSYM_THUNK("_ZThn4_NK11CItemFinder18ReformatOnRolloverEv", "_ZNK11CItemFinder18ReformatOnRolloverEv", 4)
	FPSYM_THUNK("_ZThn4_NK11CItemFinder19ReformatOnRecogniseEv", "_ZNK11CItemFinder19ReformatOnRecogniseEv", 4)
#undef FPSYM_THUNK
	);

class CRichTextEditorContainer : public CBase
	{
public:
	virtual void FpSymKeyFunction();	// the first non-inline virtual: its vtable is emitted here
	};

void CRichTextEditorContainer::FpSymKeyFunction()
	{
	}
