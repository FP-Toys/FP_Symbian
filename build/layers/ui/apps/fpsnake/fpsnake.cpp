// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsnake.cpp -- FP_Symbian's Snake: the snake grows with each piece of food; only its own body ends it (no walls:
// it goes out at one side of the board and comes in at the other, 2026-12-03).
//
// Why (2026-11-30, docs/work-plan.md task 13, the user's request): a basic game of our own on the phone.
//   arrows, or 2 4 6 8      turn (not straight back)
//   select (or 5)           start, pause, go on, play again
//   Options                 Start / Continue, New game, Exit (opening it pauses the game)
//   Exit                    close
// An S60 game's frame since 2026-12-09 (the user: our applications should look like S60's): the score in the status
// pane's title, Options/Exit on the soft keys, the texts in fpsnake.rss (the Hebrew from i18n/hebrew.xlsx); the board
// stays drawn here, on the skin's background.
// The board is the client area (between the status pane and the soft keys), in 10-pixel cells. It speeds up every 5 pieces of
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
#include <akntitle.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <badesca.h>
#include <avkon.hrh>
#include <eikon.hrh>
#include <AknsDrawUtils.h>
#include <AknsBasicBackgroundControlContext.h>
#include <AknsUtils.h>
#include <fpsnake.rsg>
#include "fpsnake.hrh"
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
		delete iBg;
		delete iStrings;
		iBody.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPSNAKE_STRINGS);
		iBg = CAknsBasicBackgroundControlContext::NewL(KAknsIIDQsnBgAreaMain, aRect, EFalse);
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		TTime now;
		now.UniversalTime();
		iSeed = now.Int64();
		LoadBest();
		iShownScore = iShownBest = -1;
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
		if (FpUi::IsSelect(c) || c == '5')
			{
			switch (iState)
				{
			case EReady:
			case EPaused:
				Run(ETrue);
				break;
			case ERunning:
				Pause();
				break;
			case EOver:
				NewGameL();
				Run(ETrue);
				break;
				}
			DrawDeferred();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

	// the Options menu (CSnakeAppUi::HandleCommandL)
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EFpSnakeCmdStart:
		case EFpSnakeCmdContinue:
			if (iState == EOver)
				NewGameL();
			Run(ETrue);
			break;
		case EFpSnakeCmdNewGame:
			Run(EFalse);
			NewGameL();
			Run(ETrue);
			break;
		default:
			return;
			}
		DrawDeferred();
		}

	// the menu covers the board: the game waits under it
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId != R_FPSNAKE_MENU)
			return;
		Pause();
		aPane->SetItemDimmed(EFpSnakeCmdStart, iState != EReady);
		aPane->SetItemDimmed(EFpSnakeCmdContinue, iState != EPaused);
		}

	// another application in front, or the menu: the game waits
	void Pause()
		{
		if (iState == ERunning)
			{
			Run(EFalse);
			iState = EPaused;
			DrawDeferred();
			}
		}

	TTypeUid::Ptr MopSupplyObject(TTypeUid aId)
		{
		if (aId.iUid == MAknsControlContext::ETypeId && iBg)
			return MAknsControlContext::SupplyMopObject(aId, iBg);
		return CCoeControl::MopSupplyObject(aId);
		}

private:
	void SizeChanged()
		{
		if (iBg) iBg->SetRect(Rect());
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// the status pane's title: the score (the best is in the game-over panel)
	void UpdateTitleL()
		{
		if (iShownScore == iScore && iShownBest == iBest)
			return;
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		TBuf<64> t;
		t.Format(Str(EFpSnakeStrScore), iScore);
		title->SetTextL(t);
		iShownScore = iScore;
		iShownBest = iBest;
		}

	TRect Board() const
		{
		TRect body(Rect());
		body.Shrink(3, 3);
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
		TRAP_IGNORE(UpdateTitleL());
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
			UpdateTitleL();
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
			UpdateTitleL();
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
		// the skin's background around the board
		if (!AknsDrawUtils::Background(AknsUtils::SkinInstance(), iBg, this, gc, Rect()))
			FpUi::Fill(gc, Rect(), FpUi::Background());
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
			say.Set(Str(EFpSnakeStrReady));
		else if (iState == EPaused)
			say.Set(Str(EFpSnakeStrPaused));
		else if (iState == EOver)
			{
			over.Format(Str(EFpSnakeStrOver), iScore, iBest);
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
	TInt iShownScore;		// the title's (UpdateTitleL)
	TInt iShownBest;
	CAknsBasicBackgroundControlContext* iBg;
	CDesCArray* iStrings;	// r_fpsnake_strings (TFpSnakeString)
	};

class CSnakeAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(EAknEnableSkin);
		iView = new (ELeave) CSnakeView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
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
	void HandleCommandL(TInt aCommand)
		{
		if (aCommand == EEikCmdExit || aCommand == EAknCmdExit || aCommand == EAknSoftkeyExit
				|| aCommand == EAknSoftkeyBack)
			Exit();
		else if (iView)
			iView->CommandL(aCommand);
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView) iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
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
