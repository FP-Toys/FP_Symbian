// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsnake.cpp -- FP_Symbian's Snake: the snake grows with each piece of food; the walls and its own body end it.
//
// Why (2026-11-30, docs/work-plan.md task 13, the user's request): a basic game of our own on the phone.
//   arrows, or 2 4 6 8      turn (not straight back)
//   left soft key / select  start, pause, go on, play again
//   right soft key          back
// The board is the screen between the title and the soft keys, in 10-pixel cells. It speeds up every 5 pieces of
// food (180 ms a step, down to 70). The best score is kept in <drive>:\private\E0FB0037\best.txt, on the memory card
// when there is one (the Nokia 215's C: is a RAM drive that every start empties).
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
const TUid KUidFpSnake = { 0xE0FB0037 };
const TInt KCell = 10;
const TInt KStartUs = 180000;
const TInt KFastestUs = 70000;
const TInt KFasterBy = 15000;
_LIT(KBestFile, "?:\\private\\E0FB0037\\best.txt");
enum TState { EReady, ERunning, EPaused, EOver };
}

class CSnakeView : public CCoeControl
	{
public:
	~CSnakeView()
		{
		SaveBest();
		delete iTimer;
		iBody.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		TTime now;
		now.UniversalTime();
		iSeed = now.Int64();
		LoadBest();
		NewGameL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		const TUint c = aKey.iCode;
		TPoint dir(0, 0);
		if (c == EKeyUpArrow || c == '2')
			dir.SetXY(0, -1);
		else if (c == EKeyDownArrow || c == '8')
			dir.SetXY(0, 1);
		else if (c == EKeyLeftArrow || c == '4')
			dir.SetXY(-1, 0);
		else if (c == EKeyRightArrow || c == '6')
			dir.SetXY(1, 0);
		if (dir != TPoint(0, 0))
			{
			if (iState == ERunning && dir + iDir != TPoint(0, 0))		// not straight back into itself
				iNextDir = dir;
			return EKeyWasConsumed;
			}
		if (c == EKeyDevice0 || FpUi::IsSelect(c) || c == '5')
			{
			switch (iState)
				{
			case EReady:
			case EPaused:
				Run(ETrue);
				break;
			case ERunning:
				Run(EFalse);
				iState = EPaused;
				break;
			case EOver:
				NewGameL();
				Run(ETrue);
				break;
				}
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (c == EKeyDevice1 || c == EKeyBackspace)
			{
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

	// another application in front: the game waits
	void Pause()
		{
		if (iState == ERunning)
			{
			Run(EFalse);
			iState = EPaused;
			DrawDeferred();
			}
		}

private:
	TRect Board() const
		{
		const TInt line = FpUi::LineHeight(*iCoeEnv->NormalFont());
		const TRect body(TPoint(Rect().iTl.iX, Rect().iTl.iY + line), TPoint(Rect().iBr.iX, Rect().iBr.iY - line));
		const TInt cols = body.Width() / KCell, rows = body.Height() / KCell;
		const TPoint tl(body.iTl.iX + (body.Width() - cols * KCell) / 2, body.iTl.iY + (body.Height() - rows * KCell) / 2);
		return TRect(tl, TSize(cols * KCell, rows * KCell));
		}

	TInt Cols() const { return Board().Width() / KCell; }
	TInt Rows() const { return Board().Height() / KCell; }

	void NewGameL()
		{
		iBody.Reset();
		const TPoint mid(Cols() / 2, Rows() / 2);
		for (TInt i = 0; i < 4; ++i)
			iBody.AppendL(TPoint(mid.iX - i, mid.iY));
		iDir.SetXY(1, 0);
		iNextDir = iDir;
		iScore = 0;
		iStepUs = KStartUs;
		iState = EReady;
		PlaceFood();
		}

	void PlaceFood()
		{
		const TInt cells = Cols() * Rows();
		for (TInt tries = 0; tries < 1000; ++tries)
			{
			const TInt at = TInt(Math::Rand(iSeed) % TUint(cells));
			const TPoint p(at % Cols(), at / Cols());
			if (!OnBody(p, EFalse))
				{
				iFood = p;
				return;
				}
			}
		}

	// aSkipTail: the tail's cell is free in the step it moves away
	TBool OnBody(const TPoint& aP, TBool aSkipTail) const
		{
		const TInt n = iBody.Count() - (aSkipTail ? 1 : 0);
		for (TInt i = 0; i < n; ++i)
			if (iBody[i] == aP)
				return ETrue;
		return EFalse;
		}

	void Run(TBool aOn)
		{
		iTimer->Cancel();
		if (aOn)
			{
			iState = ERunning;
			iTimer->Start(iStepUs, iStepUs, TCallBack(Step, this));
			}
		}

	static TInt Step(TAny* aSelf)
		{
		CSnakeView* self = static_cast<CSnakeView*>(aSelf);
		TRAP_IGNORE(self->StepL());
		return 1;
		}

	void StepL()
		{
		iDir = iNextDir;
		const TPoint head = iBody[0] + iDir;
		const TBool eats = head == iFood;
		if (head.iX < 0 || head.iY < 0 || head.iX >= Cols() || head.iY >= Rows() || OnBody(head, !eats))
			{
			Run(EFalse);
			iState = EOver;
			if (iScore > iBest)
				{
				iBest = iScore;
				SaveBest();
				}
			RDebug::Printf("fpsnake: game over, score %d, best %d", iScore, iBest);
			DrawDeferred();
			return;
			}
		iBody.InsertL(head, 0);
		if (eats)
			{
			++iScore;
			if (iScore % 5 == 0 && iStepUs > KFastestUs)
				{
				iStepUs = Max(KFastestUs, iStepUs - KFasterBy);
				Run(ETrue);
				}
			PlaceFood();
			}
		else
			iBody.Remove(iBody.Count() - 1);
		DrawDeferred();
		}

	TFileName BestFile() const
		{
		TFileName name(KBestFile);
		TVolumeInfo v;
		name[0] = TText(iCoeEnv->FsSession().Volume(v, EDriveE) == KErrNone ? 'E' : 'C');
		return name;
		}

	void LoadBest()
		{
		RFile f;
		if (f.Open(iCoeEnv->FsSession(), BestFile(), EFileRead) == KErrNone)
			{
			TBuf8<16> b;
			f.Read(b);
			f.Close();
			TLex8(b).Val(iBest);
			}
		}

	void SaveBest()
		{
		RFs& fs = iCoeEnv->FsSession();
		const TFileName name = BestFile();
		fs.MkDirAll(name);
		RFile f;
		if (f.Replace(fs, name, EFileWrite) == KErrNone)
			{
			TBuf8<16> b;
			b.AppendNum(iBest);
			f.Write(b);
			f.Close();
			}
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TBuf<48> title;
		title.Format(_L("Snake  %d  (best %d)"), iScore, iBest);
		static const TText* const KLeft[] =
			{ (const TText*)L"Start", (const TText*)L"Pause", (const TText*)L"Go on", (const TText*)L"Again" };
		const TRect body = FpUi::Frame(gc, Rect(), font, title, TPtrC(KLeft[iState]), _L("Back"));
		const TRect board = Board();
		FpUi::Fill(gc, board, TRgb(0x0C, 0x1A, 0x10));
		gc.SetPenColor(FpUi::Dim());
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.DrawRect(board);
		FpUi::Fill(gc, Cell(board, iFood), TRgb(0xE0, 0x40, 0x30));
		for (TInt i = iBody.Count() - 1; i >= 0; --i)
			FpUi::Fill(gc, Cell(board, iBody[i]), i == 0 ? TRgb(0xB0, 0xFF, 0x60) : TRgb(0x40, 0xC0, 0x40));
		TPtrC say;
		TBuf<40> over;
		if (iState == EReady)
			say.Set(_L("Select: start"));
		else if (iState == EPaused)
			say.Set(_L("Paused"));
		else if (iState == EOver)
			{
			over.Format(_L("Game over: %d"), iScore);
			say.Set(over);
			}
		if (say.Length())
			{
			const TInt line = FpUi::LineHeight(font);
			const TRect band(TPoint(body.iTl.iX, body.iTl.iY + body.Height() / 3), TSize(body.Width(), line));
			FpUi::Fill(gc, band, FpUi::SoftBand());
			FpUi::Text(gc, font, band, say, 0, KRgbWhite);
			}
		}

	static TRect Cell(const TRect& aBoard, const TPoint& aP)
		{
		const TPoint tl(aBoard.iTl.iX + aP.iX * KCell, aBoard.iTl.iY + aP.iY * KCell);
		return TRect(tl + TPoint(1, 1), TSize(KCell - 1, KCell - 1));
		}

	CPeriodic* iTimer;
	RArray<TPoint> iBody;			// the head first
	TPoint iDir;
	TPoint iNextDir;
	TPoint iFood;
	TInt iScore;
	TInt iBest;
	TInt iStepUs;
	TState iState;
	TInt64 iSeed;
	};

class CSnakeAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CSnakeView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CSnakeAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (!aForeground && iView)
			iView->Pause();
		}
private:
	CSnakeView* iView;
	};

class CSnakeDocument : public CAknDocument
	{
public:
	CSnakeDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CSnakeAppUi; }
	};

class CSnakeApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpSnake; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CSnakeDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CSnakeApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
