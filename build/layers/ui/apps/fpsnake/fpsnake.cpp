// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsnake.cpp -- FP_Symbian's Snake: the snake grows with each piece of food; only its own body ends it (no walls:
// it goes out at one side of the board and comes in at the other, 2026-12-03).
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
		// no walls, as in the old phones' Snake (the user, 2026-12-03): out at one side, in at the other
		TPoint head = iBody[0] + iDir;
		head.iX = (head.iX + Cols()) % Cols();
		head.iY = (head.iY + Rows()) % Rows();
		const TBool eats = head == iFood;
		if (OnBody(head, !eats))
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
		const TRect body = FpUi::Frame(gc, Rect(), font, title, TPtrC(KLeft[iState]), _L("Exit"));	// as every application (2026-12-03)
		const TRect board = Board();
		// the board (2026-12-02): a lawn in two greens, a rounded dark frame
		const TInt cols = board.Width() / KCell, rows = board.Height() / KCell;
		gc.SetPenStyle(CGraphicsContext::ENullPen);
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		for (TInt y = 0; y < rows; ++y)
			for (TInt x = 0; x < cols; ++x)
				{
				gc.SetBrushColor((x + y) & 1 ? TRgb(0x8C, 0xC8, 0x5A) : TRgb(0x9A, 0xD4, 0x66));
				gc.DrawRect(TRect(TPoint(board.iTl.iX + x * KCell, board.iTl.iY + y * KCell), TSize(KCell, KCell)));
				}
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		gc.SetPenColor(TRgb(0x3E, 0x6B, 0x2A));
		gc.SetPenSize(TSize(2, 2));
		gc.DrawRoundRect(TRect(board.iTl - TPoint(2, 2), board.iBr + TPoint(2, 2)), TSize(4, 4));
		gc.SetPenSize(TSize(1, 1));
		// the apple: a red ball with a light spot, a stem and a leaf
		const TRect food = Cell(board, iFood);
		gc.SetPenStyle(CGraphicsContext::ENullPen);
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetBrushColor(TRgb(0xD9, 0x2B, 0x2B));
		gc.DrawEllipse(TRect(food.iTl + TPoint(0, 1), food.iBr));
		gc.SetBrushColor(TRgb(0xFF, 0x9C, 0x9C));
		gc.DrawEllipse(TRect(food.iTl + TPoint(2, 3), TSize(3, 3)));
		gc.SetBrushColor(TRgb(0x2E, 0x8B, 0x2E));
		gc.DrawEllipse(TRect(TPoint(food.Center().iX, food.iTl.iY - 1), TSize(4, 3)));
		// the snake: rounded segments, from a light head to a darker tail
		const TInt n = iBody.Count();
		for (TInt k = n - 1; k >= 0; --k)
			{
			const TRect c = Cell(board, iBody[k]);
			const TRgb col = FpUi::Mix(TRgb(0x2F, 0x6F, 0xD6), TRgb(0x16, 0x3B, 0x7A), k, Max(n - 1, 1));
			gc.SetBrushColor(col);
			gc.DrawRoundRect(TRect(c.iTl - TPoint(1, 1), c.iBr + TPoint(1, 1)), TSize(KCell / 2, KCell / 2));
			}
		if (n)
			{
			// the head's eyes, looking where it goes
			const TRect hd = Cell(board, iBody[0]);
			const TPoint mid = hd.Center();
			const TPoint side(iDir.iY, iDir.iX);		// across the direction
			const TPoint fwd(iDir.iX * 2, iDir.iY * 2);
			for (TInt e = -1; e <= 1; e += 2)
				{
				const TPoint eye = mid + fwd + TPoint(side.iX * 2 * e, side.iY * 2 * e);
				gc.SetBrushColor(KRgbWhite);
				gc.DrawEllipse(TRect(eye - TPoint(2, 2), TSize(4, 4)));
				gc.SetBrushColor(TRgb(0x10, 0x10, 0x10));
				gc.DrawEllipse(TRect(eye + TPoint(iDir.iX, iDir.iY) - TPoint(1, 1), TSize(2, 2)));
				}
			}
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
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
			// a framed panel in the middle of the board, as the UI's popups
			const TInt line = FpUi::LineHeight(font);
			const TInt w = Min(board.Width() - 24, font.TextWidthInPixels(say) + 40);
			const TRect panel(TPoint(board.Center().iX - w / 2, board.Center().iY - line), TSize(w, line * 2));
			FpUi::PopupPanel(gc, panel);
			FpUi::Text(gc, font, panel, say, 0, FpUi::Strong());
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
