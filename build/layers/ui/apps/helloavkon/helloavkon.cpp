// helloavkon.cpp -- FP_Symbian ui layer, layer 2 test: the smallest S60 (Avkon) application.
//
// FP_Symbian (2026). EPL-1.0.
//
// What it checks (docs/avkon-plan.md, layer 2): that an S60 application starts on the Avkon built from the 2010
// source: EikStart::RunApplication -> CAknApplication -> CAknDocument -> CAknAppUi -> one control that paints
// itself. No resource file of its own (ENoAppResourceFile), so only Avkon's and Uikon's resources are read. Every
// step is written with RDebug::Printf, so the emulator's serial log shows how far it got, and after 120 s it exits.
//
// Run from ESHELL: helloavkon

#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <featmgr.h>

const TUid KUidHelloAvkon = { 0xE0FB0002 };

class CHelloView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		}
private:
	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		TRect r = Rect();
		gc.SetPenStyle(CGraphicsContext::ENullPen);
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetBrushColor(KRgbWhite);
		gc.DrawRect(r);
		gc.SetBrushColor(TRgb(0x00, 0x99, 0x33));		// a green band at the top
		gc.DrawRect(TRect(r.iTl, TSize(r.Width(), r.Height() / 8)));
		const CFont* font = iCoeEnv->NormalFont();
		gc.UseFont(font);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		gc.SetPenColor(KRgbBlack);
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.DrawText(_L("Hello from Avkon"), TPoint(10, r.Height() / 8 + font->AscentInPixels() + 10));
		gc.DiscardFont();
		}
	};

class CHelloAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		RDebug::Printf("helloavkon: CAknAppUi::BaseConstructL");
		BaseConstructL(ENoAppResourceFile);
		RDebug::Printf("helloavkon: BaseConstructL done, client rect %d,%d %dx%d", ClientRect().iTl.iX,
			ClientRect().iTl.iY, ClientRect().Width(), ClientRect().Height());
		iView = new(ELeave) CHelloView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		iView->DrawNow();
		RDebug::Printf("helloavkon: view drawn");
		// exit after 120 s (build/run.sh saves the screen at the end of its run)
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iTimer->Start(120000000, 120000000, TCallBack(ExitTimer, this));
		}
	~CHelloAppUi()
		{
		delete iTimer;
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
private:
	static TInt ExitTimer(TAny* aThis)
		{
		RDebug::Printf("helloavkon: exit");
		static_cast<CHelloAppUi*>(aThis)->Exit();
		return EFalse;
		}
	void HandleCommandL(TInt aCommand)
		{
		RDebug::Printf("helloavkon: command %d", aCommand);
		if (aCommand == EEikCmdExit || aCommand == EAknSoftkeyExit)
			Exit();
		}
	CHelloView* iView;
	CPeriodic* iTimer;
	};

class CHelloDocument : public CAknDocument
	{
public:
	CHelloDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL()
		{
		RDebug::Printf("helloavkon: CreateAppUiL");
		return new(ELeave) CHelloAppUi;
		}
	};

class CHelloApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidHelloAvkon; }
	CApaDocument* CreateDocumentL()
		{
		RDebug::Printf("helloavkon: CreateDocumentL");
		return new(ELeave) CHelloDocument(*this);
		}
	};

static CApaApplication* NewApplication()
	{
	RDebug::Printf("helloavkon: NewApplication");
	return new CHelloApplication;
	}

GLDEF_C TInt E32Main()
	{
	RDebug::Printf("helloavkon: start");
	// probe (2026-11-25): CAknEnv::InstallAknEnvAsExtensionL left KErrNotFound after FeatMgrServer.exe started;
	// is it the feature manager?
	{
	CTrapCleanup* tc = CTrapCleanup::New();
	TRAPD(fe, FeatureManager::InitializeLibL());
	RDebug::Printf("helloavkon: probe FeatureManager::InitializeLibL -> %d", fe);
	if (fe == KErrNone)
		{
		RDebug::Printf("helloavkon: probe KFeatureIdPenSupport -> %d", FeatureManager::FeatureSupported(KFeatureIdPenSupport));
		FeatureManager::UnInitializeLib();
		}
	delete tc;
	}
	TInt r = EikStart::RunApplication(NewApplication);
	RDebug::Printf("helloavkon: RunApplication returned %d", r);
	return r;
	}
