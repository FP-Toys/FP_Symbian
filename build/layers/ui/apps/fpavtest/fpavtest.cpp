// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpavtest.cpp -- roadmap task 1.4: a plain Avkon application, written as an S60 3rd edition application is (its
// resource file's EIK_APP_INFO gives the status pane, Options/Exit and the menu), kept in the ROM as a test of the
// Avkon chrome: the title pane, the navigation pane with two tabs (left and right), a list with icons, an in-app note
// and query, and a PIN code query (task 1.5: its tacticon); the global UI's note, confirmation query, progress note,
// list query, and a note with softkeys (task 2.1: AknCapServer draws them, over this application); and a panic, for
// eiksrv's "Program closed" note (task 2.2). Hidden from the menu (fpavtest_reg.rss): started from eshell,
// "fpavtest". Each step is written to the serial log, "fpavtest: ..."
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <eikspane.h>
#include <avkon.hrh>
#include <avkon.rsg>
#include <aknlists.h>
#include <eikclbd.h>
#include <akniconarray.h>
#include <akniconutils.h>
#include <gulicon.h>
#include <aknnotewrappers.h>
#include <aknquerydialog.h>
#include <aknglobalnote.h>
#include <aknglobalconfirmationquery.h>
#include <aknglobalprogressdialog.h>
#include <akngloballistquery.h>
#include <badesca.h>
#include <akntitle.h>
#include <aknnavi.h>
#include <aknnavide.h>
#include <akntabgrp.h>
#include <fpavtest.rsg>
#include "fpavtest.hrh"

const TUid KUidFpAvTest = { 0xE0FB0081 };
// the menu's icons (menu/fpmenuicons.py): the icon i at 16384 + 2i, its mask after it
_LIT(KIconFile, "z:\\resource\\apps\\fpmenuicons.mif");
const TInt KIcons = 4;

// the global confirmation query: shown by AknCapServer; its request completes with the key chosen
class CGlobalQuery : public CActive
	{
public:
	CGlobalQuery() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); }
	~CGlobalQuery() { Cancel(); delete iQuery; }
	void ShowL()
		{
		if (IsActive())
			return;
		if (!iQuery)
			iQuery = CAknGlobalConfirmationQuery::NewL();
		iQuery->ShowConfirmationQueryL(iStatus, _L("A global query: it stays until a key"), R_AVKON_SOFTKEYS_YES_NO);
		SetActive();
		RDebug::Printf("fpavtest: global query shown");
		}
private:
	void RunL() { RDebug::Printf("fpavtest: global query answered %d", iStatus.Int()); }
	void DoCancel() { if (iQuery) iQuery->CancelConfirmationQuery(); }
	CAknGlobalConfirmationQuery* iQuery;
	};

// the global progress note: KSteps steps a second apart, then finished; Cancel ends it sooner
class CGlobalProgress : public CActive
	{
public:
	CGlobalProgress() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); }
	~CGlobalProgress() { Cancel(); delete iTicker; delete iDialog; }
	void ShowL()
		{
		if (IsActive())
			return;
		delete iDialog;
		iDialog = NULL;
		iDialog = CAknGlobalProgressDialog::NewL();
		iDialog->ShowProgressDialogL(iStatus, _L("A global progress note"), 0, KSteps);
		SetActive();
		iStep = 0;
		if (!iTicker)
			iTicker = CPeriodic::NewL(EPriorityStandard);
		iTicker->Start(1000000, 1000000, TCallBack(Tick, this));
		RDebug::Printf("fpavtest: global progress shown");
		}
private:
	enum { KSteps = 10 };
	static TInt Tick(TAny* aSelf) { static_cast<CGlobalProgress*>(aSelf)->Step(); return ETrue; }
	void Step()
		{
		if (++iStep < KSteps)
			iDialog->UpdateProgressDialog(iStep, KSteps);
		else
			{
			iTicker->Cancel();
			iDialog->ProcessFinished();
			}
		}
	void RunL()
		{
		iTicker->Cancel();
		RDebug::Printf("fpavtest: global progress ended %d at step %d", iStatus.Int(), iStep);
		}
	void DoCancel() { iTicker->Cancel(); iDialog->CancelProgressDialog(); }
	CAknGlobalProgressDialog* iDialog;
	CPeriodic* iTicker;
	TInt iStep;
	};

// the global list query: "Install to", as fpinstall asks it; its request completes with the item chosen
class CGlobalList : public CActive
	{
public:
	CGlobalList() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); }
	~CGlobalList() { Cancel(); delete iQuery; delete iItems; }
	void ShowL()
		{
		if (IsActive())
			return;
		if (!iQuery)
			iQuery = CAknGlobalListQuery::NewL();
		if (!iItems)
			{
			iItems = new (ELeave) CDesCArrayFlat(2);
			iItems->AppendL(_L("Phone memory (C:)"));
			iItems->AppendL(_L("Memory card (E:)"));
			}
		iQuery->SetHeadingL(_L("Install to"));
		iQuery->ShowListQueryL(iItems, iStatus, 0);
		SetActive();
		RDebug::Printf("fpavtest: global list shown");
		}
private:
	void RunL() { RDebug::Printf("fpavtest: global list answered %d", iStatus.Int()); }
	void DoCancel() { if (iQuery) iQuery->CancelListQuery(); }
	CAknGlobalListQuery* iQuery;
	CDesCArrayFlat* iItems;
	};

class CFpAvView : public CCoeControl
	{
public:
	~CFpAvView() { delete iList; }
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iList = new (ELeave) CAknSingleGraphicStyleListBox;
		iList->SetContainerWindowL(*this);
		iList->ConstructL(this, EAknListBoxSelectionList);
		iList->CreateScrollBarFrameL(ETrue);
		iList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		CAknIconArray* icons = new (ELeave) CAknIconArray(KIcons);
		CleanupStack::PushL(icons);
		for (TInt i = 0; i < KIcons; ++i)
			{
			CFbsBitmap* bitmap = NULL;
			CFbsBitmap* mask = NULL;
			TRAPD(r, AknIconUtils::CreateIconL(bitmap, mask, KIconFile, 16384 + 2 * i, 16385 + 2 * i));
			if (r != KErrNone)
				{
				RDebug::Printf("fpavtest: icon %d not loaded (%d)", i, r);
				continue;
				}
			AknIconUtils::SetSize(bitmap, TSize(20, 20));
			CGulIcon* icon = CGulIcon::NewL(bitmap, mask);
			CleanupStack::PushL(icon);
			icons->AppendL(icon);
			CleanupStack::Pop(icon);
			}
		RDebug::Printf("fpavtest: %d icons", icons->Count());
		iList->ItemDrawer()->ColumnData()->SetIconArray(icons);
		CleanupStack::Pop(icons);
		CDesCArray* items = static_cast<CDesCArray*>(iList->Model()->ItemTextArray());
		items->AppendL(_L("0\tTitle and navigation"));
		items->AppendL(_L("1\tList with icons"));
		items->AppendL(_L("2\tNote and query"));
		items->AppendL(_L("3\tGlobal note and query"));
		iList->HandleItemAdditionL();
		SetRect(aRect);
		ActivateL();
		}
	// left and right are the tabs' (the application UI's): the list would take them (2026-12-04, the emulator)
	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aKey.iCode == EKeyLeftArrow || aKey.iCode == EKeyRightArrow)
			return EKeyWasNotConsumed;
		return iList->OfferKeyEventL(aKey, aType);
		}
	TInt CountComponentControls() const { return 1; }
	CCoeControl* ComponentControl(TInt) const { return iList; }
private:
	void SizeChanged() { if (iList) iList->SetRect(Rect()); }
	CAknSingleGraphicStyleListBox* iList;
	};

class CFpAvAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(EAknEnableSkin);
		RDebug::Printf("fpavtest: up, status pane %d", StatusPane() != NULL);
		TRAPD(r, SetUpPanesL());
		if (r != KErrNone)
			RDebug::Printf("fpavtest: the panes not set (%d)", r);
		iView = new (ELeave) CFpAvView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		iGlobalQuery = new (ELeave) CGlobalQuery;
		iGlobalProgress = new (ELeave) CGlobalProgress;
		iGlobalList = new (ELeave) CGlobalList;
		}
	~CFpAvAppUi()
		{
		delete iGlobalList;
		delete iGlobalProgress;
		delete iGlobalQuery;
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		delete iTabsDecorator;
		}
private:
	void SetUpPanesL()
		{
		CEikStatusPane* sp = StatusPane();
		if (!sp)
			return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		title->SetTextL(_L("Avkon test"));
		CAknNavigationControlContainer* navi =
			static_cast<CAknNavigationControlContainer*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidNavi)));
		iTabsDecorator = navi->CreateTabGroupL();
		iTabs = static_cast<CAknTabGroup*>(iTabsDecorator->DecoratedControl());
		iTabs->SetTabFixedWidthL(KTabWidthWithTwoTabs);
		iTabs->AddTabL(0, _L("Notes"));
		iTabs->AddTabL(1, _L("List"));
		iTabs->SetActiveTabByIndex(0);
		navi->PushL(*iTabsDecorator);
		RDebug::Printf("fpavtest: title and tabs set");
		}
	void NextTab()
		{
		if (!iTabs)
			return;
		const TInt next = (iTabs->ActiveTabIndex() + 1) % iTabs->TabCount();
		iTabs->SetActiveTabByIndex(next);
		RDebug::Printf("fpavtest: tab %d", next);
		}
	// left and right, which the list leaves: the tabs
	TKeyResponse HandleKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType == EEventKey && iTabs && (aKey.iCode == EKeyLeftArrow || aKey.iCode == EKeyRightArrow))
			{
			NextTab();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}
	void HandleCommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EFpAvNote:
			{
			CAknInformationNote* note = new (ELeave) CAknInformationNote(ETrue);
			note->ExecuteLD(_L("An Avkon note"));
			RDebug::Printf("fpavtest: note shown");
			break;
			}
		case EFpAvQuery:
			{
			CAknQueryDialog* query = CAknQueryDialog::NewL();
			RDebug::Printf("fpavtest: query answered %d", query->ExecuteLD(R_FPAVTEST_QUERY));
			break;
			}
		case EFpAvPinQuery:
			{
			TBuf<8> pin;
			CAknTextQueryDialog* query = CAknTextQueryDialog::NewL(pin);
			const TInt r = query->ExecuteLD(R_FPAVTEST_PIN);
			RDebug::Printf("fpavtest: PIN query answered %d, %d digits", r, pin.Length());
			break;
			}
		case EFpAvGlobalNote:
			{
			CAknGlobalNote* note = CAknGlobalNote::NewLC();
			RDebug::Printf("fpavtest: global note %d", note->ShowNoteL(EAknGlobalInformationNote, _L("A global note")));
			CleanupStack::PopAndDestroy(note);
			break;
			}
		case EFpAvGlobalQuery:
			iGlobalQuery->ShowL();
			break;
		case EFpAvGlobalProgress:
			iGlobalProgress->ShowL();
			break;
		case EFpAvGlobalList:
			iGlobalList->ShowL();
			break;
		case EFpAvGlobalNoteOk:
			{
			CAknGlobalNote* note = CAknGlobalNote::NewLC();
			note->SetSoftkeys(R_AVKON_SOFTKEYS_OK_EMPTY);
			RDebug::Printf("fpavtest: global note with OK %d",
				note->ShowNoteL(EAknGlobalInformationNote, _L("A global note: OK closes it")));
			CleanupStack::PopAndDestroy(note);
			break;
			}
		case EFpAvPanic:
			RDebug::Printf("fpavtest: panic FPAVTEST 42");
			User::Panic(_L("FPAVTEST"), 42);
			break;
		case EFpAvNextTab:
			NextTab();
			break;
		case EAknSoftkeyExit:
		case EAknSoftkeyBack:
		case EAknCmdExit:
		case EEikCmdExit:
			Exit();
			break;
		default:
			break;
			}
		}
	CFpAvView* iView;
	CGlobalQuery* iGlobalQuery;
	CGlobalProgress* iGlobalProgress;
	CGlobalList* iGlobalList;
	CAknNavigationDecorator* iTabsDecorator;
	CAknTabGroup* iTabs;
	};

class CFpAvDoc : public CAknDocument
	{
public:
	CFpAvDoc(CAknApplication& a) : CAknDocument(a) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CFpAvAppUi; }
	};

class CFpAvApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpAvTest; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CFpAvDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CFpAvApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
