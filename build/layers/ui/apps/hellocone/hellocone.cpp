// hellocone.cpp -- FP_Symbian ui layer, layer 1 test: the smallest program that uses CONE.
//
// FP_Symbian (2026). EPL-1.0.
//
// What it checks (docs/avkon-plan.md, layer 1): that cone.dll, egul.dll, viewcli.dll and fepbase.dll, built from the
// 2010 source by the ui layer, load and work. It creates a CONE environment (window server and font and bitmap
// server sessions, the root window group), one full-screen control that paints itself, waits, and exits. Every step
// is written with RDebug::Printf, so the emulator's serial log shows how far it got.
//
// Run from ESHELL: hellocone

#include <e32base.h>
#include <e32debug.h>
#include <coemain.h>
#include <coecntrl.h>
#include <coeaui.h>
#include <w32std.h>
#include <gdi.h>

class CHelloControl : public CCoeControl
	{
public:
	void ConstructL()
		{
		CreateWindowL();
		SetRect(TRect(TPoint(0, 0), iCoeEnv->ScreenDevice()->SizeInPixels()));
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
		gc.SetBrushColor(TRgb(0x00, 0x66, 0xCC));		// a blue band at the top
		gc.DrawRect(TRect(r.iTl, TSize(r.Width(), r.Height() / 8)));
		const CFont* font = iCoeEnv->NormalFont();
		gc.UseFont(font);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		gc.SetPenColor(KRgbBlack);
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.DrawText(_L("Hello from CONE"), TPoint(10, r.Height() / 8 + font->AscentInPixels() + 10));
		gc.DiscardFont();
		}
	};

static TInt StopScheduler(TAny*)
	{
	CActiveScheduler::Stop();
	return EFalse;
	}

static void RunL(CCoeEnv* aEnv)
	{
	RDebug::Printf("hellocone: CCoeEnv constructed");
	CHelloControl* control = new(ELeave) CHelloControl;
	CleanupStack::PushL(control);
	control->ConstructL();
	RDebug::Printf("hellocone: control ready");
	control->DrawNow();
	aEnv->WsSession().Flush();
	RDebug::Printf("hellocone: drawn");
	// stay on the screen for 120 s (build/run.sh saves the screen at the end of its run), then exit
	CPeriodic* timer = CPeriodic::NewL(CActive::EPriorityStandard);
	CleanupStack::PushL(timer);
	timer->Start(120000000, 120000000, TCallBack(StopScheduler));
	CActiveScheduler::Start();
	CleanupStack::PopAndDestroy(2, control);
	RDebug::Printf("hellocone: done");
	}

GLDEF_C TInt E32Main()
	{
	RDebug::Printf("hellocone: start");
	CCoeEnv* env = new CCoeEnv;
	if (!env)
		return KErrNoMemory;
	TRAPD(err, env->ConstructL());
	if (err != KErrNone)
		{
		RDebug::Printf("hellocone: CCoeEnv::ConstructL left %d", err);
		return err;
		}
	// CCoeEnv::RunL hands every window server event to the app UI (iAppUi->MonitorWsEvent), so a CONE program needs
	// one: without it the first event after the drawing was a NULL access (KERN-EXEC 3, emulator, 2026-11-25)
	CCoeAppUi* appUi = new CCoeAppUi;
	if (!appUi)
		err = KErrNoMemory;
	else
		{
		env->SetAppUi(appUi);			// the environment owns it now (DestroyEnvironment deletes it)
		TRAP(err, appUi->ConstructL());
		}
	if (err != KErrNone)
		{
		RDebug::Printf("hellocone: CCoeAppUi::ConstructL left %d", err);
		env->DestroyEnvironment();
		return err;
		}
	RDebug::Printf("hellocone: app UI ready");
	TRAP(err, RunL(env));
	RDebug::Printf("hellocone: RunL returned %d", err);
	env->DestroyEnvironment();
	return err;
	}
