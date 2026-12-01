// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fptetris.cpp -- FP_Symbian's Tetris: seven standard tetrominoes fall; complete rows to score.
//
// Keys:
//   left / right / 4 / 6   move piece
//   up / 2                  rotate clockwise
//   down / 8                soft drop
//   5 / select              hard drop
//   left soft key           start / pause / new game
//   right soft key          exit
// The board is 10 wide, 20 tall. Speed increases every 10 lines cleared.
// Best score saved to <drive>:\private\E0FB0065\best.txt.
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
const TUid KUidTetris = { 0xE0FB0065 };
const TInt KW = 10;
const TInt KH = 20;
const TInt KStartUs = 500000;
const TInt KFastestUs = 80000;
_LIT(KBestFile, "?:\\private\\E0FB0065\\best.txt");

enum TState { EReady, ERunning, EPaused, EOver };

// 7 tetrominoes, 4 rotations each, 4 cells (row, col offsets from pivot)
struct TPiece { TInt r[4]; TInt c[4]; };
const TPiece KPieces[7][4] =
	{
	// I
	{ {{0,0,0,0},{-1,0,1,2}}, {{-1,0,1,2},{0,0,0,0}}, {{0,0,0,0},{-1,0,1,2}}, {{-1,0,1,2},{0,0,0,0}} },
	// O
	{ {{0,0,1,1},{0,1,0,1}}, {{0,0,1,1},{0,1,0,1}}, {{0,0,1,1},{0,1,0,1}}, {{0,0,1,1},{0,1,0,1}} },
	// T
	{ {{0,0,0,1},{-1,0,1,0}}, {{-1,0,0,1},{0,0,1,0}}, {{0,1,1,1},{0,-1,0,1}}, {{-1,0,0,1},{0,-1,0,0}} },
	// S
	{ {{0,0,1,1},{0,1,-1,0}}, {{-1,0,0,1},{0,0,1,1}}, {{0,0,1,1},{0,1,-1,0}}, {{-1,0,0,1},{0,0,1,1}} },
	// Z
	{ {{0,0,1,1},{-1,0,0,1}}, {{-1,0,0,1},{1,1,0,0}}, {{0,0,1,1},{-1,0,0,1}}, {{-1,0,0,1},{1,1,0,0}} },
	// L
	{ {{0,0,0,1},{-1,0,1,1}}, {{-1,-1,0,1},{0,1,0,0}}, {{0,1,1,1},{-1,-1,0,1}}, {{-1,0,1,1},{0,0,-1,0}} },
	// J
	{ {{0,0,0,1},{-1,0,1,-1}}, {{-1,0,1,1},{0,0,0,1}}, {{0,1,1,1},{1,-1,0,1}}, {{-1,-1,0,1},{0,0,0,-1}} },
	};

const TRgb KColours[7] =
	{
	TRgb(0x00, 0xF0, 0xF0),	// I: cyan
	TRgb(0xF0, 0xF0, 0x00),	// O: yellow
	TRgb(0xA0, 0x00, 0xF0),	// T: purple
	TRgb(0x00, 0xF0, 0x00),	// S: green
	TRgb(0xF0, 0x00, 0x00),	// Z: red
	TRgb(0xF0, 0xA0, 0x00),	// L: orange
	TRgb(0x00, 0x00, 0xF0),	// J: blue
	};
}

class CTetrisView : public CCoeControl
	{
public:
	~CTetrisView() { delete iTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		LoadBest();
		iState = EReady;
		Mem::FillZ(iBoard, sizeof(iBoard));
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

		if (iState != ERunning) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
			TryMove(0, -1);
		else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
			TryMove(0, 1);
		else if (aKey.iCode == EKeyUpArrow || aKey.iCode == '2')
			TryRotate();
		else if (aKey.iCode == EKeyDownArrow || aKey.iCode == '8')
			{ if (!TryMove(1, 0)) Lock(); }
		else if (aKey.iCode == '5' || FpUi::IsSelect(aKey.iCode))
			{ while (TryMove(1, 0)) {} Lock(); }
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void NewGame()
		{
		Mem::FillZ(iBoard, sizeof(iBoard));
		Mem::FillZ(iBoardCol, sizeof(iBoardCol));
		iScore = 0;
		iLines = 0;
		iLevel = 0;
		iState = ERunning;
		SpawnPiece();
		Resume();
		}

	void Resume()
		{
		iState = ERunning;
		TInt us = KStartUs - iLevel * 40000;
		if (us < KFastestUs) us = KFastestUs;
		iTimer->Cancel();
		iTimer->Start(us, us, TCallBack(Tick, this));
		}

	static TInt Tick(TAny* aPtr)
		{
		CTetrisView* self = static_cast<CTetrisView*>(aPtr);
		if (!self->TryMove(1, 0))
			self->Lock();
		self->DrawDeferred();
		return KErrNone;
		}

	void SpawnPiece()
		{
		TTime now;
		now.HomeTime();
		iType = Abs((TInt)(now.Int64() % 7));
		iRot = 0;
		iPRow = 0;
		iPCol = KW / 2;
		if (!Fits(iPRow, iPCol, iType, iRot))
			{
			iState = EOver;
			iTimer->Cancel();
			if (iScore > iBest) { iBest = iScore; SaveBest(); }
			}
		}

	TBool TryMove(TInt dr, TInt dc)
		{
		if (Fits(iPRow + dr, iPCol + dc, iType, iRot))
			{ iPRow += dr; iPCol += dc; return ETrue; }
		return EFalse;
		}

	void TryRotate()
		{
		TInt newRot = (iRot + 1) % 4;
		if (Fits(iPRow, iPCol, iType, newRot))
			iRot = newRot;
		else if (Fits(iPRow, iPCol - 1, iType, newRot))
			{ iPCol--; iRot = newRot; }
		else if (Fits(iPRow, iPCol + 1, iType, newRot))
			{ iPCol++; iRot = newRot; }
		}

	TBool Fits(TInt aRow, TInt aCol, TInt aType, TInt aRot) const
		{
		const TPiece& p = KPieces[aType][aRot];
		for (TInt i = 0; i < 4; i++)
			{
			TInt r = aRow + p.r[i];
			TInt c = aCol + p.c[i];
			if (c < 0 || c >= KW || r >= KH) return EFalse;
			if (r >= 0 && iBoard[r][c]) return EFalse;
			}
		return ETrue;
		}

	void Lock()
		{
		const TPiece& p = KPieces[iType][iRot];
		for (TInt i = 0; i < 4; i++)
			{
			TInt r = iPRow + p.r[i];
			TInt c = iPCol + p.c[i];
			if (r >= 0 && r < KH && c >= 0 && c < KW)
				{
				iBoard[r][c] = 1;
				iBoardCol[r][c] = iType;
				}
			}
		ClearLines();
		SpawnPiece();
		}

	void ClearLines()
		{
		TInt cleared = 0;
		for (TInt r = KH - 1; r >= 0; r--)
			{
			TBool full = ETrue;
			for (TInt c = 0; c < KW; c++)
				if (!iBoard[r][c]) { full = EFalse; break; }
			if (full)
				{
				cleared++;
				for (TInt rr = r; rr > 0; rr--)
					{
					Mem::Copy(iBoard[rr], iBoard[rr - 1], KW * sizeof(TInt));
					Mem::Copy(iBoardCol[rr], iBoardCol[rr - 1], KW * sizeof(TInt));
					}
				Mem::FillZ(iBoard[0], KW * sizeof(TInt));
				r++;
				}
			}
		if (cleared)
			{
			static const TInt KScores[] = { 0, 100, 300, 500, 800 };
			iScore += KScores[Min(cleared, 4)] * (iLevel + 1);
			iLines += cleared;
			iLevel = iLines / 10;
			Resume();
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
		title.Format(_L("Tetris  L%d  %d"), iLevel, iScore);
		const TDesC& left = iState == ERunning ? _L("Pause") :
				(iState == EPaused ? _L("Go") : _L("Start"));
		TRect body = FpUi::Frame(gc, Rect(), *font, title, left, _L("Exit"));

		// best
		TBuf<20> bestBuf;
		bestBuf.Format(_L("Best: %d"), iBest);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), bestBuf, 1, FpUi::Dim());
		body.iTl.iY += lh;

		// board
		const TInt cellW = (body.Width() - 4) / KW;
		const TInt cellH = (body.Height() - 4) / KH;
		const TInt cell = Min(cellW, cellH);
		const TInt bw = cell * KW;
		const TInt bh = cell * KH;
		const TInt bx = body.iTl.iX + (body.Width() - bw) / 2;
		const TInt by = body.iTl.iY + (body.Height() - bh) / 2;

		// border
		gc.SetPenColor(FpUi::Dim());
		gc.DrawRect(TRect(bx - 1, by - 1, bx + bw + 1, by + bh + 1));

		// cells
		for (TInt r = 0; r < KH; r++)
			for (TInt c = 0; c < KW; c++)
				{
				TRect cr(bx + c * cell, by + r * cell, bx + (c + 1) * cell, by + (r + 1) * cell);
				if (iBoard[r][c])
					FpUi::Fill(gc, cr, KColours[iBoardCol[r][c]]);
				else
					FpUi::Fill(gc, cr, TRgb(0x18, 0x20, 0x30));
				}

		// current piece
		if (iState == ERunning || iState == EPaused)
			{
			const TPiece& p = KPieces[iType][iRot];
			for (TInt i = 0; i < 4; i++)
				{
				TInt r = iPRow + p.r[i];
				TInt c = iPCol + p.c[i];
				if (r >= 0 && r < KH && c >= 0 && c < KW)
					{
					TRect cr(bx + c * cell, by + r * cell, bx + (c + 1) * cell, by + (r + 1) * cell);
					FpUi::Fill(gc, cr, KColours[iType]);
					}
				}
			}

		// overlays
		if (iState == EReady)
			FpUi::Text(gc, *font, TRect(bx, by + bh / 2 - lh, bx + bw, by + bh / 2 + lh),
					_L("Press Start"), 0, FpUi::Accent());
		else if (iState == EPaused)
			FpUi::Text(gc, *font, TRect(bx, by + bh / 2 - lh, bx + bw, by + bh / 2 + lh),
					_L("Paused"), 0, FpUi::Accent());
		else if (iState == EOver)
			FpUi::Text(gc, *font, TRect(bx, by + bh / 2 - lh, bx + bw, by + bh / 2 + lh),
					_L("Game Over"), 0, TRgb(0xE0, 0x40, 0x40));
		}

	TInt iBoard[KH][KW];
	TInt iBoardCol[KH][KW];
	TInt iType, iRot, iPRow, iPCol;
	TInt iScore, iBest, iLines, iLevel;
	TState iState;
	CPeriodic* iTimer;
	};

class CTetrisAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CTetrisView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CTetrisAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CTetrisView* iView;
	};
class CTetrisDoc : public CAknDocument { public: CTetrisDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CTetrisAppUi; } };
class CTetrisApp : public CAknApplication { TUid AppDllUid() const { return KUidTetris; } CApaDocument* CreateDocumentL() { return new (ELeave) CTetrisDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CTetrisApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
