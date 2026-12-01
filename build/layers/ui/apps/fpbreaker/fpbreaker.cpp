// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpbreaker.cpp -- Breakout / Brick Breaker game.
//
// Keys:
//   left / right / 4 / 6   move paddle
//   select                  launch ball
//   left soft               new game / pause
//   right soft               exit
#include <e32base.h>
#include <e32debug.h>
#include <e32math.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidBreaker = { 0xE0FB0078 };
const TInt KBrickCols = 8;
const TInt KBrickRows = 5;
const TInt KPaddleW = 30;
const TInt KPaddleH = 4;
const TInt KBallR = 3;
const TInt KTickUs = 30000;
_LIT(KBestFile, "?:\\private\\E0FB0078\\best.txt");

enum TState { EReady, ERunning, EPaused, EOver };

const TRgb KRowColours[5] =
	{
	TRgb(0xF0, 0x40, 0x40), // top - red (5x multiplier)
	TRgb(0xF0, 0xA0, 0x20), // orange
	TRgb(0xF0, 0xF0, 0x20), // yellow
	TRgb(0x40, 0xC0, 0x40), // green
	TRgb(0x40, 0x80, 0xF0), // bottom - blue (1x multiplier)
	};
}

class CBreakerView : public CCoeControl
	{
public:
	~CBreakerView() { delete iTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		LoadBest();
		iState = EReady;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice0)
			{
			if (iState == EReady || iState == EOver) NewGame();
			else if (iState == ERunning) { iState = EPaused; iTimer->Cancel(); }
			else if (iState == EPaused) Resume();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}

		if (iState == ERunning)
			{
			if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
				{ iPaddleX -= 8; if (iPaddleX < iFieldX) iPaddleX = iFieldX; }
			else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
				{ iPaddleX += 8; if (iPaddleX + KPaddleW > iFieldX + iFieldW) iPaddleX = iFieldX + iFieldW - KPaddleW; }
			else if (FpUi::IsSelect(aKey.iCode) && !iBallLaunched)
				{
				iBallLaunched = ETrue;
				iBallDX = 2;
				iBallDY = -2;
				}
			}
		else if (iState == EReady && FpUi::IsSelect(aKey.iCode))
			NewGame();

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void CalcField()
		{
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		iFieldX = Rect().iTl.iX + 4;
		iFieldY = Rect().iTl.iY + lh * 2 + 4;
		iFieldW = Rect().Width() - 8;
		iFieldH = Rect().Height() - lh * 3 - 8;

		iBrickW = (iFieldW - 2) / KBrickCols;
		iBrickH = Max(6, iFieldH / 15);
		}

	void NewGame()
		{
		CalcField();
		iScore = 0;
		iLives = 3;
		iBroken = 0;
		for (TInt r = 0; r < KBrickRows; r++)
			for (TInt c = 0; c < KBrickCols; c++)
				iBricks[r][c] = 1;
		ResetBall();
		iState = ERunning;
		Resume();
		}

	void ResetBall()
		{
		iPaddleX = iFieldX + (iFieldW - KPaddleW) / 2;
		iBallX = iPaddleX + KPaddleW / 2;
		iBallY = iFieldY + iFieldH - KPaddleH - KBallR - 2;
		iBallDX = 0;
		iBallDY = 0;
		iBallLaunched = EFalse;
		}

	void Resume()
		{
		iState = ERunning;
		iTimer->Cancel();
		iTimer->Start(KTickUs, KTickUs, TCallBack(Tick, this));
		}

	static TInt Tick(TAny* aPtr)
		{
		CBreakerView* self = static_cast<CBreakerView*>(aPtr);
		self->Update();
		self->DrawDeferred();
		return KErrNone;
		}

	void Update()
		{
		if (!iBallLaunched)
			{
			iBallX = iPaddleX + KPaddleW / 2;
			return;
			}

		iBallX += iBallDX;
		iBallY += iBallDY;

		// wall bounce
		if (iBallX - KBallR <= iFieldX) { iBallX = iFieldX + KBallR; iBallDX = -iBallDX; }
		if (iBallX + KBallR >= iFieldX + iFieldW) { iBallX = iFieldX + iFieldW - KBallR; iBallDX = -iBallDX; }
		if (iBallY - KBallR <= iFieldY) { iBallY = iFieldY + KBallR; iBallDY = -iBallDY; }

		// paddle
		TInt paddleTop = iFieldY + iFieldH - KPaddleH;
		if (iBallDY > 0 && iBallY + KBallR >= paddleTop && iBallY - KBallR < paddleTop + KPaddleH)
			{
			if (iBallX >= iPaddleX && iBallX <= iPaddleX + KPaddleW)
				{
				iBallY = paddleTop - KBallR;
				iBallDY = -iBallDY;
				// angle based on hit position
				TInt rel = iBallX - iPaddleX;
				if (rel < KPaddleW / 3) iBallDX = -Abs(iBallDX) - 1;
				else if (rel > KPaddleW * 2 / 3) iBallDX = Abs(iBallDX) + 1;
				if (iBallDX > 4) iBallDX = 4;
				if (iBallDX < -4) iBallDX = -4;
				}
			}

		// fall off bottom
		if (iBallY > iFieldY + iFieldH + KBallR)
			{
			iLives--;
			if (iLives <= 0)
				{
				iState = EOver;
				iTimer->Cancel();
				if (iScore > iBest) { iBest = iScore; SaveBest(); }
				return;
				}
			ResetBall();
			return;
			}

		// brick collision
		TInt brickStartY = iFieldY + 4;
		for (TInt r = 0; r < KBrickRows; r++)
			for (TInt c = 0; c < KBrickCols; c++)
				{
				if (!iBricks[r][c]) continue;
				TInt bx = iFieldX + 1 + c * iBrickW;
				TInt by = brickStartY + r * iBrickH;
				if (iBallX + KBallR >= bx && iBallX - KBallR <= bx + iBrickW &&
					iBallY + KBallR >= by && iBallY - KBallR <= by + iBrickH)
					{
					iBricks[r][c] = 0;
					iBroken++;
					iScore += 10 * (KBrickRows - r);
					iBallDY = -iBallDY;
					// speed up every 10 bricks
					if (iBroken % 10 == 0)
						{
						if (iBallDY > 0 && iBallDY < 5) iBallDY++;
						else if (iBallDY < 0 && iBallDY > -5) iBallDY--;
						}
					// check win
					TBool allGone = ETrue;
					for (TInt rr = 0; rr < KBrickRows && allGone; rr++)
						for (TInt cc = 0; cc < KBrickCols && allGone; cc++)
							if (iBricks[rr][cc]) allGone = EFalse;
					if (allGone)
						{
						iState = EOver;
						iTimer->Cancel();
						if (iScore > iBest) { iBest = iScore; SaveBest(); }
						}
					return; // one brick per tick
					}
				}
		}

	void LoadBest()
		{
		iBest = 0;
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(KBestFile);
		RFile f;
		path[0] = 'E';
		if (f.Open(fs, path, EFileRead) != KErrNone) { path[0] = 'C'; if (f.Open(fs, path, EFileRead) != KErrNone) return; }
		TBuf8<20> buf; f.Read(buf); f.Close();
		TLex8 lex(buf); lex.Val(iBest);
		}

	void SaveBest()
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName path(KBestFile);
		path[0] = 'E';
		TDriveInfo info;
		if (fs.Drive(info, EDriveE) != KErrNone || info.iType == EMediaNotPresent) path[0] = 'C';
		fs.MkDirAll(path.Left(path.LocateReverse('\\') + 1));
		RFile f;
		if (f.Replace(fs, path, EFileWrite) == KErrNone) { TBuf8<20> b; b.Num(iBest); f.Write(b); f.Close(); }
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<40> title;
		title.Format(_L("Breaker  %d"), iScore);
		const TDesC& left = iState == ERunning ? _L("Pause") :
				(iState == EPaused ? _L("Go") : _L("Start"));
		TRect body = FpUi::Frame(gc, Rect(), *font, title, left, _L("Exit"));

		TBuf<30> info;
		info.Format(_L("Lives:%d  Best:%d"), iLives, iBest);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), info, 0, FpUi::Dim());

		if (iState == EReady)
			{
			FpUi::Text(gc, *font, TRect(body.iTl.iX, body.iTl.iY + lh * 3, body.iBr.iX, body.iBr.iY),
					_L("Press Start"), 0, FpUi::Accent());
			return;
			}

		// field background
		TRect field(iFieldX, iFieldY, iFieldX + iFieldW, iFieldY + iFieldH);
		FpUi::Fill(gc, field, TRgb(0x08, 0x0C, 0x18));

		// bricks
		TInt brickStartY = iFieldY + 4;
		for (TInt r = 0; r < KBrickRows; r++)
			for (TInt c = 0; c < KBrickCols; c++)
				{
				if (!iBricks[r][c]) continue;
				TRect br(iFieldX + 1 + c * iBrickW, brickStartY + r * iBrickH,
						 iFieldX + 1 + (c + 1) * iBrickW - 1, brickStartY + (r + 1) * iBrickH - 1);
				FpUi::Fill(gc, br, KRowColours[r]);
				}

		// paddle
		TInt paddleTop = iFieldY + iFieldH - KPaddleH;
		FpUi::Fill(gc, TRect(iPaddleX, paddleTop, iPaddleX + KPaddleW, paddleTop + KPaddleH), FpUi::Accent());

		// ball
		gc.SetBrushColor(KRgbWhite);
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetPenStyle(CGraphicsContext::ENullPen);
		gc.DrawEllipse(TRect(iBallX - KBallR, iBallY - KBallR, iBallX + KBallR, iBallY + KBallR));

		if (iState == EOver)
			FpUi::Text(gc, *font, field, _L("Game Over"), 0, TRgb(0xE0, 0x40, 0x40));
		else if (iState == EPaused)
			FpUi::Text(gc, *font, field, _L("Paused"), 0, FpUi::Accent());
		}

	TInt iBricks[KBrickRows][KBrickCols];
	TInt iPaddleX;
	TInt iBallX, iBallY, iBallDX, iBallDY;
	TBool iBallLaunched;
	TInt iFieldX, iFieldY, iFieldW, iFieldH;
	TInt iBrickW, iBrickH;
	TInt iScore, iBest, iLives, iBroken;
	TState iState;
	CPeriodic* iTimer;
	};

class CBreakerAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CBreakerView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CBreakerAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CBreakerView* iView;
	};
class CBreakerDoc : public CAknDocument { public: CBreakerDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CBreakerAppUi; } };
class CBreakerApp : public CAknApplication { TUid AppDllUid() const { return KUidBreaker; } CApaDocument* CreateDocumentL() { return new (ELeave) CBreakerDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CBreakerApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
