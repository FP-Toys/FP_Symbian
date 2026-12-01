// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fp2048.cpp -- FP_Symbian's 2048: slide numbered tiles on a 4x4 grid; matching tiles merge and double.
//
// Keys:
//   arrows or 2/4/6/8     slide tiles in that direction
//   left soft key          new game
//   right soft key         back (exit)
// The best score is kept in <drive>:\private\E0FB0061\best.txt.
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
const TUid KUid2048 = { 0xE0FB0061 };
const TInt KSize = 4;
_LIT(KTitle, "2048");
_LIT(KBestFile, "?:\\private\\E0FB0061\\best.txt");

TRgb TileColour(TInt aVal)
	{
	switch (aVal)
		{
		case 2:    return TRgb(0xEE, 0xE4, 0xDA);
		case 4:    return TRgb(0xED, 0xE0, 0xC8);
		case 8:    return TRgb(0xF2, 0xB1, 0x79);
		case 16:   return TRgb(0xF5, 0x95, 0x63);
		case 32:   return TRgb(0xF6, 0x7C, 0x5F);
		case 64:   return TRgb(0xF6, 0x5E, 0x3B);
		case 128:  return TRgb(0xED, 0xCF, 0x72);
		case 256:  return TRgb(0xED, 0xCC, 0x61);
		case 512:  return TRgb(0xED, 0xC8, 0x50);
		case 1024: return TRgb(0xED, 0xC5, 0x3F);
		case 2048: return TRgb(0xED, 0xC2, 0x2E);
		default:   return TRgb(0x3C, 0x3A, 0x32);
		}
	}

TRgb TileTextColour(TInt aVal)
	{
	return aVal <= 4 ? TRgb(0x77, 0x6E, 0x65) : KRgbWhite;
	}
}

class C2048View : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		LoadBest();
		NewGame();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;

		TBool moved = EFalse;
		if (aKey.iCode == EKeyUpArrow || aKey.iCode == '2')
			moved = SlideUp();
		else if (aKey.iCode == EKeyDownArrow || aKey.iCode == '8')
			moved = SlideDown();
		else if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
			moved = SlideLeft();
		else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
			moved = SlideRight();
		else if (aKey.iCode == EKeyDevice0 || (iGameOver && FpUi::IsSelect(aKey.iCode)))
			{
			NewGame();
			DrawDeferred();
			return EKeyWasConsumed;
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		else
			return EKeyWasNotConsumed;

		if (moved && !iGameOver)
			{
			AddRandom();
			if (iScore > iBest)
				{
				iBest = iScore;
				SaveBest();
				}
			CheckGameOver();
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void NewGame()
		{
		Mem::FillZ(iGrid, sizeof(iGrid));
		iScore = 0;
		iGameOver = EFalse;
		iWon = EFalse;
		AddRandom();
		AddRandom();
		}

	void AddRandom()
		{
		TInt empty[KSize * KSize];
		TInt n = 0;
		for (TInt r = 0; r < KSize; r++)
			for (TInt c = 0; c < KSize; c++)
				if (iGrid[r][c] == 0)
					empty[n++] = r * KSize + c;
		if (!n) return;
		TTime now;
		now.HomeTime();
		TInt idx = Abs((TInt)(now.Int64() % n));
		TInt cell = empty[idx];
		iGrid[cell / KSize][cell % KSize] = (Abs((TInt)(now.Int64() / n)) % 10 < 9) ? 2 : 4;
		}

	TBool SlideLeft()
		{
		TBool moved = EFalse;
		for (TInt r = 0; r < KSize; r++)
			if (SlideRow(iGrid[r])) moved = ETrue;
		return moved;
		}

	TBool SlideRight()
		{
		TBool moved = EFalse;
		for (TInt r = 0; r < KSize; r++)
			{
			Reverse(iGrid[r]);
			if (SlideRow(iGrid[r])) moved = ETrue;
			Reverse(iGrid[r]);
			}
		return moved;
		}

	TBool SlideUp()
		{
		Transpose();
		TBool moved = SlideLeft();
		Transpose();
		return moved;
		}

	TBool SlideDown()
		{
		Transpose();
		TBool moved = SlideRight();
		Transpose();
		return moved;
		}

	TBool SlideRow(TInt* aRow)
		{
		TInt orig[KSize];
		Mem::Copy(orig, aRow, sizeof(orig));
		// compact left
		TInt tmp[KSize] = {0};
		TInt pos = 0;
		for (TInt i = 0; i < KSize; i++)
			if (aRow[i]) tmp[pos++] = aRow[i];
		// merge
		for (TInt i = 0; i < KSize - 1; i++)
			{
			if (tmp[i] && tmp[i] == tmp[i + 1])
				{
				tmp[i] *= 2;
				iScore += tmp[i];
				if (tmp[i] == 2048) iWon = ETrue;
				tmp[i + 1] = 0;
				}
			}
		// compact again
		pos = 0;
		for (TInt i = 0; i < KSize; i++)
			if (tmp[i]) aRow[pos++] = tmp[i];
		for (; pos < KSize; pos++) aRow[pos] = 0;
		return Mem::Compare((const TUint8*)orig, sizeof(orig), (const TUint8*)aRow, sizeof(orig)) != 0;
		}

	void Reverse(TInt* aRow)
		{
		for (TInt i = 0; i < KSize / 2; i++)
			{ TInt t = aRow[i]; aRow[i] = aRow[KSize - 1 - i]; aRow[KSize - 1 - i] = t; }
		}

	void Transpose()
		{
		for (TInt r = 0; r < KSize; r++)
			for (TInt c = r + 1; c < KSize; c++)
				{ TInt t = iGrid[r][c]; iGrid[r][c] = iGrid[c][r]; iGrid[c][r] = t; }
		}

	void CheckGameOver()
		{
		for (TInt r = 0; r < KSize; r++)
			for (TInt c = 0; c < KSize; c++)
				{
				if (iGrid[r][c] == 0) return;
				if (c < KSize - 1 && iGrid[r][c] == iGrid[r][c + 1]) return;
				if (r < KSize - 1 && iGrid[r][c] == iGrid[r + 1][c]) return;
				}
		iGameOver = ETrue;
		}

	void LoadBest()
		{
		iBest = 0;
		TFileName path(KBestFile);
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		path[0] = 'E';
		if (f.Open(fs, path, EFileRead) != KErrNone)
			{
			path[0] = 'C';
			if (f.Open(fs, path, EFileRead) != KErrNone)
				return;
			}
		TBuf8<20> buf;
		f.Read(buf);
		f.Close();
		TLex8 lex(buf);
		lex.Val(iBest);
		}

	void SaveBest()
		{
		TFileName path(KBestFile);
		RFs& fs = iCoeEnv->FsSession();
		path[0] = 'E';
		fs.MkDirAll(path.Left(path.LocateReverse('\\') + 1));
		if (path[0] == 'E')
			{
			TDriveInfo info;
			if (fs.Drive(info, EDriveE) != KErrNone || info.iType == EMediaNotPresent)
				path[0] = 'C';
			}
		if (path[0] == 'C')
			fs.MkDirAll(path.Left(path.LocateReverse('\\') + 1));
		RFile f;
		if (f.Replace(fs, path, EFileWrite) == KErrNone)
			{
			TBuf8<20> buf;
			buf.Num(iBest);
			f.Write(buf);
			f.Close();
			}
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();

		TBuf<40> titleBuf;
		titleBuf.Format(_L("2048  Score:%d"), iScore);
		TRect body = FpUi::Frame(gc, Rect(), *font,
				titleBuf, iGameOver ? _L("New") : _L("New"), _L("Exit"));

		// best score line
		TBuf<30> bestBuf;
		bestBuf.Format(_L("Best: %d"), iBest);
		const TInt lh = FpUi::LineHeight(*font);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), bestBuf, 1, FpUi::Dim());
		body.iTl.iY += lh;

		// grid
		const TInt margin = 4;
		const TInt gridSize = Min(body.Width() - margin * 2, body.Height() - margin * 2);
		const TInt cellSize = (gridSize - (KSize + 1) * 2) / KSize;
		const TInt totalGrid = cellSize * KSize + (KSize + 1) * 2;
		const TInt gx = body.iTl.iX + (body.Width() - totalGrid) / 2;
		const TInt gy = body.iTl.iY + (body.Height() - totalGrid) / 2;

		// grid background
		FpUi::Fill(gc, TRect(gx, gy, gx + totalGrid, gy + totalGrid), TRgb(0xBB, 0xAD, 0xA0));

		for (TInt r = 0; r < KSize; r++)
			for (TInt c = 0; c < KSize; c++)
				{
				const TInt x = gx + 2 + c * (cellSize + 2);
				const TInt y = gy + 2 + r * (cellSize + 2);
				const TRect cell(x, y, x + cellSize, y + cellSize);
				const TInt val = iGrid[r][c];
				if (val == 0)
					FpUi::Fill(gc, cell, TRgb(0xCD, 0xC1, 0xB4));
				else
					{
					FpUi::Fill(gc, cell, TileColour(val));
					TBuf<6> num;
					num.Num(val);
					FpUi::Text(gc, *font, cell, num, 0, TileTextColour(val));
					}
				}

		// game over / won overlay
		if (iGameOver)
			{
			FpUi::Text(gc, *font, TRect(TPoint(gx, gy + totalGrid / 2 - lh), TSize(totalGrid, lh * 2)),
					_L("Game Over!"), 0, TRgb(0xE0, 0x40, 0x40));
			}
		else if (iWon)
			{
			FpUi::Text(gc, *font, TRect(TPoint(gx, gy - lh - 2), TSize(totalGrid, lh)),
					_L("You reached 2048!"), 0, TRgb(0xED, 0xC2, 0x2E));
			}
		}

	TInt iGrid[KSize][KSize];
	TInt iScore;
	TInt iBest;
	TBool iGameOver;
	TBool iWon;
	};

class C2048AppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) C2048View;
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		}
	~C2048AppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	C2048View* iView;
	};

class C2048Doc : public CAknDocument
	{
public:
	C2048Doc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) C2048AppUi; }
	};

class C2048App : public CAknApplication
	{
	TUid AppDllUid() const { return KUid2048; }
	CApaDocument* CreateDocumentL() { return new (ELeave) C2048Doc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new C2048App; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
