// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmines.cpp -- Classic Minesweeper: 8x10 grid, 10 mines.
//
// Keys:
//   arrows          move cursor
//   select          reveal cell
//   #               toggle flag
//   left soft       new game
//   right soft      exit
#include <e32base.h>
#include <e32math.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidMines = { 0xE0FB006A };
const TInt KCols = 8;
const TInt KRows = 10;
const TInt KMines = 10;
_LIT(KBestFile, "?:\\private\\E0FB006A\\best.txt");

enum TState { EPlaying, EWon, ELost };
enum TCellState { EHidden, ERevealed, EFlagged };

const TRgb KNumColors[9] = {
	FpUi::Background(),         // 0 (unused)
	TRgb(0x40, 0x80, 0xFF),    // 1 blue
	TRgb(0x40, 0xC0, 0x40),    // 2 green
	TRgb(0xFF, 0x40, 0x40),    // 3 red
	TRgb(0xA0, 0x40, 0xE0),    // 4 purple
	TRgb(0x80, 0x20, 0x20),    // 5 maroon
	TRgb(0x40, 0xD0, 0xD0),    // 6 cyan
	TRgb(0x60, 0x60, 0x60),    // 7 dark gray
	TRgb(0xA0, 0xA0, 0xA0),    // 8 gray
	};
}

class CMinesView : public CCoeControl
	{
public:
	~CMinesView() { delete iTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		LoadBest();
		NewGame();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyDevice0)
			{
			NewGame();
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (iState != EPlaying)
			{ DrawDeferred(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyUpArrow)
			{ if (iCurR > 0) iCurR--; }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iCurR < KRows - 1) iCurR++; }
		else if (aKey.iCode == EKeyLeftArrow)
			{ if (iCurC > 0) iCurC--; }
		else if (aKey.iCode == EKeyRightArrow)
			{ if (iCurC < KCols - 1) iCurC++; }
		else if (FpUi::IsSelect(aKey.iCode))
			Reveal(iCurR, iCurC);
		else if (aKey.iCode == '#')
			{
			if (iCellState[iCurR][iCurC] == EHidden)
				iCellState[iCurR][iCurC] = EFlagged;
			else if (iCellState[iCurR][iCurC] == EFlagged)
				iCellState[iCurR][iCurC] = EHidden;
			}
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void NewGame()
		{
		Mem::FillZ(iMine, sizeof(iMine));
		Mem::FillZ(iAdj, sizeof(iAdj));
		for (TInt r = 0; r < KRows; r++)
			for (TInt c = 0; c < KCols; c++)
				iCellState[r][c] = EHidden;
		iCurR = KRows / 2;
		iCurC = KCols / 2;
		iState = EPlaying;
		iSeconds = 0;
		iTimer->Cancel();
		iTimer->Start(1000000, 1000000, TCallBack(Tick, this));

		// place mines randomly
		TTime now; now.HomeTime();
		TInt64 seed = now.Int64();
		TInt placed = 0;
		while (placed < KMines)
			{
			TInt r = (TInt)(Math::Rand(seed) % KRows);
			TInt c = (TInt)(Math::Rand(seed) % KCols);
			if (!iMine[r][c])
				{
				iMine[r][c] = 1;
				placed++;
				// update adjacency
				for (TInt dr = -1; dr <= 1; dr++)
					for (TInt dc = -1; dc <= 1; dc++)
						{
						TInt nr = r + dr, nc = c + dc;
						if (nr >= 0 && nr < KRows && nc >= 0 && nc < KCols)
							iAdj[nr][nc]++;
						}
				}
			}
		}

	void Reveal(TInt aR, TInt aC)
		{
		if (aR < 0 || aR >= KRows || aC < 0 || aC >= KCols) return;
		if (iCellState[aR][aC] != EHidden) return;

		iCellState[aR][aC] = ERevealed;

		if (iMine[aR][aC])
			{
			iState = ELost;
			iTimer->Cancel();
			// reveal all mines
			for (TInt r = 0; r < KRows; r++)
				for (TInt c = 0; c < KCols; c++)
					if (iMine[r][c]) iCellState[r][c] = ERevealed;
			return;
			}

		// flood fill for 0-adjacent
		if (iAdj[aR][aC] == 0)
			{
			for (TInt dr = -1; dr <= 1; dr++)
				for (TInt dc = -1; dc <= 1; dc++)
					Reveal(aR + dr, aC + dc);
			}

		CheckWin();
		}

	void CheckWin()
		{
		for (TInt r = 0; r < KRows; r++)
			for (TInt c = 0; c < KCols; c++)
				if (!iMine[r][c] && iCellState[r][c] != ERevealed) return;
		iState = EWon;
		iTimer->Cancel();
		if (iBest == 0 || iSeconds < iBest) { iBest = iSeconds; SaveBest(); }
		}

	static TInt Tick(TAny* aPtr)
		{
		CMinesView* self = static_cast<CMinesView*>(aPtr);
		self->iSeconds++;
		self->DrawDeferred();
		return KErrNone;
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
		if (f.Replace(fs, path, EFileWrite) == KErrNone)
			{ TBuf8<20> b; b.Num(iBest); f.Write(b); f.Close(); }
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		// count flags
		TInt flags = 0;
		for (TInt r = 0; r < KRows; r++)
			for (TInt c = 0; c < KCols; c++)
				if (iCellState[r][c] == EFlagged) flags++;

		TBuf<40> title;
		title.Format(_L("Mines %d/%d  %ds"), KMines - flags, KMines, iSeconds);
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("New"), _L("Exit"));

		// best
		if (iBest > 0)
			{
			TBuf<20> bestBuf;
			bestBuf.Format(_L("Best: %ds"), iBest);
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), bestBuf, 1, FpUi::Dim());
			body.iTl.iY += lh;
			}

		// grid
		const TInt cellW = (body.Width() - 4) / KCols;
		const TInt cellH = (body.Height() - 4) / KRows;
		const TInt cell = cellW < cellH ? cellW : cellH;
		const TInt gw = cell * KCols;
		const TInt gh = cell * KRows;
		const TInt gx = body.iTl.iX + (body.Width() - gw) / 2;
		const TInt gy = body.iTl.iY + (body.Height() - gh) / 2;

		for (TInt r = 0; r < KRows; r++)
			for (TInt c = 0; c < KCols; c++)
				{
				TRect cr(gx + c * cell, gy + r * cell, gx + (c + 1) * cell, gy + (r + 1) * cell);
				TBool isCursor = (r == iCurR && c == iCurC);

				if (iCellState[r][c] == ERevealed)
					{
					FpUi::Fill(gc, cr, TRgb(0x18, 0x20, 0x30));
					if (iMine[r][c])
						{
						// draw mine as filled circle
						FpUi::Fill(gc, TRect(cr.iTl.iX + cell/4, cr.iTl.iY + cell/4,
								cr.iBr.iX - cell/4, cr.iBr.iY - cell/4), TRgb(0xFF, 0x40, 0x40));
						}
					else if (iAdj[r][c] > 0)
						{
						TBuf<2> num;
						num.Num(iAdj[r][c]);
						gc.UseFont(font);
						gc.SetPenColor(KNumColors[iAdj[r][c]]);
						TInt tw = font->TextWidthInPixels(num);
						gc.DrawText(num, TPoint(cr.iTl.iX + (cell - tw) / 2,
								cr.iTl.iY + (cell + font->AscentInPixels()) / 2));
						gc.DiscardFont();
						}
					}
				else if (iCellState[r][c] == EFlagged)
					{
					FpUi::Fill(gc, cr, isCursor ? FpUi::Accent() : TRgb(0x2A, 0x35, 0x50));
					gc.UseFont(font);
					gc.SetPenColor(TRgb(0xFF, 0xA0, 0x00));
					gc.DrawText(_L("F"), TPoint(cr.iTl.iX + (cell - font->TextWidthInPixels(_L("F"))) / 2,
							cr.iTl.iY + (cell + font->AscentInPixels()) / 2));
					gc.DiscardFont();
					}
				else // hidden
					{
					FpUi::Fill(gc, cr, isCursor ? FpUi::Selection() : TRgb(0x2A, 0x35, 0x50));
					}

				// grid lines
				gc.SetPenColor(FpUi::Background());
				gc.DrawLine(TPoint(cr.iTl.iX, cr.iTl.iY), TPoint(cr.iBr.iX, cr.iTl.iY));
				gc.DrawLine(TPoint(cr.iTl.iX, cr.iTl.iY), TPoint(cr.iTl.iX, cr.iBr.iY));
				}

		// overlays
		if (iState == EWon)
			FpUi::Text(gc, *font, TRect(gx, gy + gh / 2 - lh, gx + gw, gy + gh / 2 + lh),
					_L("You Win!"), 0, FpUi::Accent());
		else if (iState == ELost)
			FpUi::Text(gc, *font, TRect(gx, gy + gh / 2 - lh, gx + gw, gy + gh / 2 + lh),
					_L("Game Over"), 0, TRgb(0xE0, 0x40, 0x40));
		}

	TInt iMine[KRows][KCols];
	TInt iAdj[KRows][KCols];
	TCellState iCellState[KRows][KCols];
	TInt iCurR, iCurC;
	TState iState;
	TInt iSeconds;
	TInt iBest;
	CPeriodic* iTimer;
	};

class CMinesAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CMinesView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CMinesAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CMinesView* iView;
	};
class CMinesDoc : public CAknDocument { public: CMinesDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CMinesAppUi; } };
class CMinesApp : public CAknApplication { TUid AppDllUid() const { return KUidMines; } CApaDocument* CreateDocumentL() { return new (ELeave) CMinesDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CMinesApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
