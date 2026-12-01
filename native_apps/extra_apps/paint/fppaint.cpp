// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppaint.cpp -- pixel art drawing app.
//
// Keys:
//   arrows            move cursor
//   select            draw / erase pixel
//   1-8               choose color (1=white,2=red,3=green,4=blue,5=yellow,6=cyan,7=magenta,8=black)
//   *                 cycle brush size (1-3)
//   #                 clear canvas (confirm with select)
//   left soft         save to E:\Pictures\paintNNNN.mbm
//   right soft        exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <w32std.h>
#include <fbs.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidPaint = { 0xE0FB0077 };
const TInt KCanvasW = 64;
const TInt KCanvasH = 48;

const TRgb KPalette[8] =
	{
	KRgbWhite,                           // 1
	TRgb(0xF0, 0x20, 0x20),             // 2 red
	TRgb(0x20, 0xF0, 0x20),             // 3 green
	TRgb(0x20, 0x60, 0xF0),             // 4 blue
	TRgb(0xF0, 0xF0, 0x20),             // 5 yellow
	TRgb(0x20, 0xF0, 0xF0),             // 6 cyan
	TRgb(0xF0, 0x20, 0xF0),             // 7 magenta
	KRgbBlack                            // 8
	};
}

class CPaintView : public CCoeControl
	{
public:
	~CPaintView() { delete iBitmap; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		Mem::FillZ(iCanvas, sizeof(iCanvas));
		for (TInt r = 0; r < KCanvasH; r++)
			for (TInt c = 0; c < KCanvasW; c++)
				iCanvas[r][c] = -1; // empty
		iCurX = KCanvasW / 2;
		iCurY = KCanvasH / 2;
		iColor = 0;
		iBrush = 1;
		iConfirmClear = EFalse;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (iConfirmClear)
			{
			if (FpUi::IsSelect(aKey.iCode))
				{
				for (TInt r = 0; r < KCanvasH; r++)
					for (TInt c = 0; c < KCanvasW; c++)
						iCanvas[r][c] = -1;
				iMessage = _L("Cleared");
				}
			else
				iMessage = _L("Cancelled");
			iConfirmClear = EFalse;
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (aKey.iCode == EKeyUpArrow) { if (iCurY > 0) iCurY--; }
		else if (aKey.iCode == EKeyDownArrow) { if (iCurY < KCanvasH - 1) iCurY++; }
		else if (aKey.iCode == EKeyLeftArrow) { if (iCurX > 0) iCurX--; }
		else if (aKey.iCode == EKeyRightArrow) { if (iCurX < KCanvasW - 1) iCurX++; }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			PaintAt(iCurX, iCurY);
			iMessage.Zero();
			}
		else if (aKey.iCode >= '1' && aKey.iCode <= '8')
			{
			iColor = aKey.iCode - '1';
			iMessage.Format(_L("Color %d"), iColor + 1);
			}
		else if (aKey.iCode == '*')
			{
			iBrush = (iBrush % 3) + 1;
			iMessage.Format(_L("Brush %d"), iBrush);
			}
		else if (aKey.iCode == '#')
			{
			iConfirmClear = ETrue;
			iMessage = _L("Clear? OK=Yes");
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			SaveCanvas();
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void PaintAt(TInt x, TInt y)
		{
		TInt half = iBrush / 2;
		for (TInt dy = -half; dy <= half; dy++)
			for (TInt dx = -half; dx <= half; dx++)
				{
				TInt px = x + dx, py = y + dy;
				if (px >= 0 && px < KCanvasW && py >= 0 && py < KCanvasH)
					{
					if (iCanvas[py][px] == iColor)
						iCanvas[py][px] = -1; // erase
					else
						iCanvas[py][px] = iColor;
					}
				}
		}

	void SaveCanvas()
		{
		RFs& fs = iCoeEnv->FsSession();
		_LIT(KDir, "E:\\Pictures\\");
		_LIT(KDirC, "C:\\Pictures\\");

		TFileName dir(KDir);
		TDriveInfo info;
		if (fs.Drive(info, EDriveE) != KErrNone || info.iType == EMediaNotPresent)
			dir = KDirC;
		fs.MkDirAll(dir);

		// find next free filename
		TFileName path;
		for (TInt n = 1; n < 10000; n++)
			{
			path = dir;
			TBuf<20> name;
			name.Format(_L("paint%04d.mbm"), n);
			path.Append(name);
			TEntry entry;
			if (fs.Entry(path, entry) != KErrNone)
				break;
			}

		// create bitmap
		delete iBitmap;
		iBitmap = NULL;
		iBitmap = new CFbsBitmap;
		if (!iBitmap || iBitmap->Create(TSize(KCanvasW, KCanvasH), EColor16M) != KErrNone)
			{
			iMessage = _L("Bitmap error");
			return;
			}

		TBitmapUtil util(iBitmap);
		util.Begin(TPoint(0, 0));
		for (TInt r = 0; r < KCanvasH; r++)
			{
			util.SetPos(TPoint(0, r));
			for (TInt c = 0; c < KCanvasW; c++)
				{
				TRgb col = iCanvas[r][c] >= 0 ? KPalette[iCanvas[r][c]] : TRgb(0x10, 0x18, 0x28);
				util.SetPixel(col.Internal());
				if (c < KCanvasW - 1) util.IncXPos();
				}
			}
		util.End();

		TInt err = iBitmap->Save(path);
		if (err == KErrNone)
			{
			iMessage = _L("Saved: ");
			TParsePtrC p(path);
			iMessage.Append(p.NameAndExt());
			}
		else
			iMessage.Format(_L("Save err %d"), err);
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Paint"),
				_L("Save"), _L("Exit"));

		// status bar: color + brush + message
		TBuf<60> status;
		status.Format(_L("C:%d B:%d"), iColor + 1, iBrush);
		if (iMessage.Length()) { status.Append(' '); status.Append(iMessage); }
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), status, -1, FpUi::Dim());

		// color swatch
		TRect swatch(TPoint(body.iBr.iX - 14, body.iTl.iY + 2), TSize(10, lh - 4));
		FpUi::Fill(gc, swatch, KPalette[iColor]);

		body.iTl.iY += lh;

		// canvas area
		const TInt cellW = body.Width() / KCanvasW;
		const TInt cellH = (body.Height()) / KCanvasH;
		const TInt cell = Max(1, Min(cellW, cellH));
		const TInt bw = cell * KCanvasW;
		const TInt bh = cell * KCanvasH;
		const TInt bx = body.iTl.iX + (body.Width() - bw) / 2;
		const TInt by = body.iTl.iY + (body.Height() - bh) / 2;

		// draw canvas
		for (TInt r = 0; r < KCanvasH; r++)
			for (TInt c = 0; c < KCanvasW; c++)
				{
				TRect cr(bx + c * cell, by + r * cell, bx + (c + 1) * cell, by + (r + 1) * cell);
				if (iCanvas[r][c] >= 0)
					FpUi::Fill(gc, cr, KPalette[iCanvas[r][c]]);
				else
					FpUi::Fill(gc, cr, TRgb(0x10, 0x18, 0x28));
				}

		// draw cursor
		TRect curRect(bx + iCurX * cell, by + iCurY * cell,
					  bx + (iCurX + 1) * cell, by + (iCurY + 1) * cell);
		gc.SetPenColor(TRgb(0xFF, 0xFF, 0x00));
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		gc.DrawRect(curRect);
		}

	TInt iCanvas[KCanvasH][KCanvasW];
	TInt iCurX, iCurY;
	TInt iColor;
	TInt iBrush;
	TBuf<40> iMessage;
	TBool iConfirmClear;
	CFbsBitmap* iBitmap;
	};

class CPaintAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CPaintView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CPaintAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CPaintView* iView;
	};
class CPaintDoc : public CAknDocument { public: CPaintDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CPaintAppUi; } };
class CPaintApp : public CAknApplication { TUid AppDllUid() const { return KUidPaint; } CApaDocument* CreateDocumentL() { return new (ELeave) CPaintDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CPaintApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
