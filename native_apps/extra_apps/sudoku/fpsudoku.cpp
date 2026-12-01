// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsudoku.cpp -- Sudoku with generator. 9x9, three difficulty levels.
//
// Keys:
//   arrows        move cursor
//   1-9           place digit
//   0 / #         clear cell
//   *             hint (fill one empty cell)
//   left soft     new game (cycles difficulty)
//   right soft    exit
#include <e32base.h>
#include <e32std.h>
#include <e32math.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidSudoku = { 0xE0FB0074 };
const TInt KN = 9;

TInt RandN(TInt n)
	{
	TTime t; t.HomeTime();
	TInt v = Abs((TInt)(t.Int64() % n));
	return v;
	}
}

class CSudokuView : public CCoeControl
	{
public:
	~CSudokuView() { delete iTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iDiff = 0;
		Generate();
		StartTimer();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice0)
			{
			iDiff = (iDiff + 1) % 3;
			Generate();
			iSeconds = 0;
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyDevice1) { static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (iWon) { DrawDeferred(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyUpArrow) { if (iCurR > 0) iCurR--; }
		else if (aKey.iCode == EKeyDownArrow) { if (iCurR < 8) iCurR++; }
		else if (aKey.iCode == EKeyLeftArrow) { if (iCurC > 0) iCurC--; }
		else if (aKey.iCode == EKeyRightArrow) { if (iCurC < 8) iCurC++; }
		else if (aKey.iCode >= '1' && aKey.iCode <= '9')
			{
			if (!iFixed[iCurR][iCurC])
				{
				iGrid[iCurR][iCurC] = aKey.iCode - '0';
				CheckWin();
				}
			}
		else if (aKey.iCode == '0' || aKey.iCode == '#')
			{ if (!iFixed[iCurR][iCurC]) iGrid[iCurR][iCurC] = 0; }
		else if (aKey.iCode == '*')
			Hint();
		else if (FpUi::IsSelect(aKey.iCode))
			{} // no-op on select
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void Generate()
		{
		Mem::FillZ(iGrid, sizeof(iGrid));
		Mem::FillZ(iFixed, sizeof(iFixed));
		Mem::FillZ(iSolution, sizeof(iSolution));
		iWon = EFalse; iCurR = 4; iCurC = 4;

		// fill diagonal 3x3 boxes
		for (TInt b = 0; b < 3; b++)
			FillBox(b * 3, b * 3);
		// solve rest
		Solve(iGrid);
		Mem::Copy(iSolution, iGrid, sizeof(iGrid));

		// remove cells
		TInt toRemove = (iDiff == 0) ? 30 : (iDiff == 1) ? 40 : 50;
		TInt removed = 0;
		TInt attempts = 0;
		while (removed < toRemove && attempts < 200)
			{
			TInt r = RandN(9);
			TInt c = RandN(9);
			if (iGrid[r][c] != 0) { iGrid[r][c] = 0; removed++; }
			attempts++;
			}
		for (TInt r=0;r<9;r++) for(TInt c=0;c<9;c++)
			iFixed[r][c] = (iGrid[r][c] != 0) ? 1 : 0;
		}

	void FillBox(TInt sr, TInt sc)
		{
		TInt nums[9] = {1,2,3,4,5,6,7,8,9};
		// shuffle
		for (TInt i = 8; i > 0; i--)
			{ TInt j = RandN(i+1); TInt t=nums[i]; nums[i]=nums[j]; nums[j]=t; }
		TInt idx = 0;
		for (TInt r = sr; r < sr+3; r++)
			for (TInt c = sc; c < sc+3; c++)
				iGrid[r][c] = nums[idx++];
		}

	TBool Safe(TInt grid[9][9], TInt r, TInt c, TInt n) const
		{
		for (TInt i=0;i<9;i++) { if (grid[r][i]==n) return EFalse; if (grid[i][c]==n) return EFalse; }
		TInt br=(r/3)*3, bc=(c/3)*3;
		for (TInt i=br;i<br+3;i++) for(TInt j=bc;j<bc+3;j++) if(grid[i][j]==n) return EFalse;
		return ETrue;
		}

	TBool Solve(TInt grid[9][9])
		{
		for (TInt r=0;r<9;r++) for(TInt c=0;c<9;c++)
			{
			if (grid[r][c] != 0) continue;
			for (TInt n=1;n<=9;n++)
				{
				if (Safe(grid,r,c,n))
					{
					grid[r][c] = n;
					if (Solve(grid)) return ETrue;
					grid[r][c] = 0;
					}
				}
			return EFalse;
			}
		return ETrue;
		}

	TBool HasConflict(TInt r, TInt c) const
		{
		TInt v = iGrid[r][c];
		if (!v) return EFalse;
		for (TInt i=0;i<9;i++) { if (i!=c && iGrid[r][i]==v) return ETrue; if (i!=r && iGrid[i][c]==v) return ETrue; }
		TInt br=(r/3)*3, bc=(c/3)*3;
		for (TInt i=br;i<br+3;i++) for(TInt j=bc;j<bc+3;j++) if((i!=r||j!=c)&&iGrid[i][j]==v) return ETrue;
		return EFalse;
		}

	void CheckWin()
		{
		for (TInt r=0;r<9;r++) for(TInt c=0;c<9;c++)
			if (iGrid[r][c]==0 || HasConflict(r,c)) return;
		iWon = ETrue;
		}

	void Hint()
		{
		for (TInt r=0;r<9;r++) for(TInt c=0;c<9;c++)
			if (iGrid[r][c]==0) { iGrid[r][c]=iSolution[r][c]; iFixed[r][c]=1; CheckWin(); return; }
		}

	void StartTimer()
		{
		iSeconds = 0;
		iTimer->Cancel();
		iTimer->Start(1000000, 1000000, TCallBack(Tick, this));
		}

	static TInt Tick(TAny* p)
		{
		CSudokuView* s = static_cast<CSudokuView*>(p);
		if (!s->iWon) { s->iSeconds++; s->DrawDeferred(); }
		return KErrNone;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		static const TDesC* diffs[] = { &_L("Easy"), &_L("Medium"), &_L("Hard") };
		TBuf<30> title;
		title.Format(_L("Sudoku %S"), diffs[iDiff]);
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("New"), _L("Exit"));

		// timer
		TBuf<20> timeBuf;
		timeBuf.Format(_L("%d:%02d"), iSeconds/60, iSeconds%60);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), timeBuf, 1, FpUi::Dim());
		if (iWon) FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Solved!"), -1, FpUi::Accent());
		body.iTl.iY += lh;

		// grid
		const TInt avail = Min(body.Width() - 2, body.Height() - 2);
		const TInt cell = avail / 9;
		const TInt gw = cell * 9;
		const TInt gx = body.iTl.iX + (body.Width() - gw) / 2;
		const TInt gy = body.iTl.iY + 1;

		// background
		FpUi::Fill(gc, TRect(gx, gy, gx+gw, gy+gw), TRgb(0x18,0x20,0x30));

		for (TInt r=0;r<9;r++)
			for (TInt c=0;c<9;c++)
				{
				TRect cr(gx+c*cell, gy+r*cell, gx+(c+1)*cell, gy+(r+1)*cell);

				if (r == iCurR && c == iCurC)
					FpUi::Fill(gc, cr, FpUi::Selection());

				TInt v = iGrid[r][c];
				if (v)
					{
					TBuf<2> ch; ch.Num(v);
					TRgb col;
					if (HasConflict(r,c)) col = TRgb(0xE0,0x40,0x40);
					else if (iFixed[r][c]) col = FpUi::Accent();
					else col = FpUi::Text();
					gc.UseFont(font); gc.SetPenColor(col);
					TInt tw = font->TextWidthInPixels(ch);
					gc.DrawText(ch, TPoint(cr.iTl.iX+(cell-tw)/2, cr.iTl.iY+font->AscentInPixels()+(cell-lh)/2));
					gc.DiscardFont();
					}
				}

		// grid lines
		gc.SetPenColor(FpUi::Dim());
		for (TInt i=0;i<=9;i++)
			{
			TInt thick = (i%3==0) ? 1 : 0;
			gc.DrawLine(TPoint(gx+i*cell, gy), TPoint(gx+i*cell, gy+gw));
			gc.DrawLine(TPoint(gx, gy+i*cell), TPoint(gx+gw, gy+i*cell));
			if (thick)
				{
				gc.SetPenColor(FpUi::Accent());
				gc.DrawLine(TPoint(gx+i*cell+1, gy), TPoint(gx+i*cell+1, gy+gw));
				gc.DrawLine(TPoint(gx, gy+i*cell+1), TPoint(gx+gw, gy+i*cell+1));
				gc.SetPenColor(FpUi::Dim());
				}
			}
		}

	TInt iGrid[9][9];
	TInt iSolution[9][9];
	TInt iFixed[9][9];
	TInt iCurR, iCurC;
	TInt iDiff;
	TBool iWon;
	TInt iSeconds;
	CPeriodic* iTimer;
	};

class CSudokuAppUi : public CAknAppUi
	{
	void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CSudokuView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	~CSudokuAppUi(){if(iView){RemoveFromStack(iView);delete iView;}}
	CSudokuView* iView;
	};
class CSudokuDoc : public CAknDocument{public:CSudokuDoc(CAknApplication& a):CAknDocument(a){}CEikAppUi* CreateAppUiL(){return new(ELeave)CSudokuAppUi;}};
class CSudokuApp : public CAknApplication{TUid AppDllUid()const{return KUidSudoku;}CApaDocument* CreateDocumentL(){return new(ELeave)CSudokuDoc(*this);}};
EXPORT_C CApaApplication* NewApplication(){return new CSudokuApp;}
GLDEF_C TInt E32Main(){return EikStart::RunApplication(NewApplication);}
