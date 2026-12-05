// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpcalc.cpp -- FP_Symbian's calculator, for the keypad, as on Nokia keypad phones:
//   0..9        the number            #   the decimal point
//   arrows      + (up), - (down), x (left), / (right)        *   the next operation, in turn
//   select      =
//   right soft  clear the last digit; with nothing left, clear all; on an empty display, close
//   left soft   clear all
// Numbers are TReal; the display has 12 significant digits, as a pocket calculator.
#include <e32base.h>
#include <e32keys.h>
#include <e32math.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

const TUid KUidFpCalc = { 0xE0FB0031 };
const TInt KMaxDigits = 12;

class CCalcView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		ClearAll();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		const TUint c = aKey.iCode;
		if (c >= '0' && c <= '9')
			Digit(c);
		else if (c == '#' || aKey.iScanCode == EStdKeyHash)
			Point();
		else if (c == EKeyUpArrow)
			Operation('+');
		else if (c == EKeyDownArrow)
			Operation('-');
		else if (c == EKeyLeftArrow)
			Operation('x');
		else if (c == EKeyRightArrow)
			Operation('/');
		else if (c == '*' || aKey.iScanCode == EStdKeyNkpAsterisk)
			NextOperation();
		else if (FpUi::IsSelect(c))
			Equals();
		else if (c == EKeyDevice0)
			ClearAll();
		else if (c == EKeyDevice1 || c == EKeyBackspace)
			{
			if (Empty())
				{
				static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
				return EKeyWasConsumed;
				}
			ClearOne();
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TBool Empty() const { return iEntry.Length() == 0 && iOp == 0 && !iHaveAcc; }

	void ClearAll()
		{
		iEntry.Zero();
		iAcc = 0;
		iHaveAcc = EFalse;
		iOp = 0;
		iError = EFalse;
		iShowAcc = EFalse;
		}

	void ClearOne()
		{
		if (iError)
			{
			ClearAll();
			return;
			}
		if (iEntry.Length())
			iEntry.SetLength(iEntry.Length() - 1);
		else if (iOp)
			iOp = 0;
		else
			ClearAll();
		iShowAcc = EFalse;
		}

	TInt DigitCount() const
		{
		TInt n = 0;
		for (TInt i = 0; i < iEntry.Length(); ++i)
			if (iEntry[i] >= '0' && iEntry[i] <= '9')
				++n;
		return n;
		}

	void Digit(TUint aDigit)
		{
		if (iError)
			ClearAll();
		if (iShowAcc && !iOp)		// a new number after '=' starts again
			{
			iHaveAcc = EFalse;
			iShowAcc = EFalse;
			}
		iShowAcc = EFalse;
		if (DigitCount() >= KMaxDigits)
			return;
		if (iEntry.Length() == 1 && iEntry[0] == '0')
			iEntry.Zero();
		iEntry.Append(aDigit);
		}

	void Point()
		{
		if (iError)
			ClearAll();
		iShowAcc = EFalse;
		if (iEntry.Locate('.') != KErrNotFound)
			return;
		if (!iEntry.Length())
			iEntry.Append('0');
		iEntry.Append('.');
		}

	TReal EntryValue() const
		{
		TReal v = 0;
		TLex lex(iEntry);
		lex.Val(v, '.');
		return v;
		}

	// apply the pending operation to the accumulator and the entry
	TBool Apply()
		{
		if (!iEntry.Length())
			return ETrue;
		const TReal v = EntryValue();
		if (!iHaveAcc || !iOp)
			iAcc = v;
		else
			{
			switch (iOp)
				{
			case '+': iAcc += v; break;
			case '-': iAcc -= v; break;
			case 'x': iAcc *= v; break;
			case '/':
				if (v == 0)
					{
					iError = ETrue;
					return EFalse;
					}
				iAcc /= v;
				break;
				}
			}
		iHaveAcc = ETrue;
		iEntry.Zero();
		return ETrue;
		}

	void Operation(TUint aOp)
		{
		if (iError)
			return;
		if (iEntry.Length() || !iHaveAcc)
			Apply();
		iOp = aOp;
		iShowAcc = ETrue;
		}

	void NextOperation()
		{
		static const TUint KOps[4] = { '+', '-', 'x', '/' };
		TInt i = 0;
		while (i < 4 && KOps[i] != iOp)
			++i;
		Operation(KOps[(i + 1) % 4]);
		}

	void Equals()
		{
		if (iError)
			return;
		Apply();
		iOp = 0;
		iShowAcc = ETrue;
		}

	// the number on the display
	void Format(TDes& aText) const
		{
		if (iError)
			{
			aText = _L("Error");
			return;
			}
		if (!iShowAcc && iEntry.Length())
			{
			aText = iEntry;
			return;
			}
		if (!iHaveAcc)
			{
			aText = _L("0");
			return;
			}
		TRealFormat format(KMaxDigits + 2, KMaxDigits);
		format.iType = KRealFormatGeneral;
		format.iPoint = '.';
		format.iTriLen = 0;
		aText.Zero();
		if (aText.Num(iAcc, format) < 0)
			aText = _L("Error");
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TPtrC right(Empty() ? _L("Exit") : _L("Clear"));
		const TRect body = FpUi::Frame(gc, Rect(), font, _L("Calculator"), _L("Clear all"), right, _L("="));
		// the display panel
		const TRect panel(body.iTl.iX + 8, body.iTl.iY + 10, body.iBr.iX - 8, body.iTl.iY + 90);
		FpUi::Fill(gc, panel, TRgb(0xD8, 0xE4, 0xD0));
		TBuf<32> text;
		Format(text);
		// the pending operation, small, at the top left of the panel
		if (iOp)
			{
			TBuf<2> op;
			op.Append(iOp == 'x' ? TChar(0xD7) : (iOp == '/' ? TChar(0xF7) : TChar(iOp)));
			FpUi::Text(gc, font, TRect(panel.iTl, TSize(30, 22)), op, -1, TRgb(0x20, 0x30, 0x20));
			}
		const TBool numeric = text.Length() && (text[0] == '-' || (text[0] >= '0' && text[0] <= '9'));
		if (!numeric)
			{
			FpUi::Text(gc, font, panel, text, 1, TRgb(0x20, 0x30, 0x20));
			}
		else
			{
			// seven-segment digits, from the right
			const TInt dw = 15, dh = 34, gap = 3, t = 3;
			TInt x = panel.iBr.iX - 8;
			const TInt y = panel.iBr.iY - dh - 12;
			for (TInt i = text.Length() - 1; i >= 0 && x > panel.iTl.iX + dw; --i)
				{
				const TUint ch = text[i];
				if (ch == '.')
					{
					FpUi::Fill(gc, TRect(x - 4, y + dh - 4, x, y + dh), TRgb(0x20, 0x30, 0x20));
					x -= 6;
					continue;
					}
				x -= dw;
				const TInt d = (ch == '-') ? 10 : (ch >= '0' && ch <= '9' ? TInt(ch - '0') : 11);
				FpUi::SegmentDigit(gc, TRect(x, y, x + dw, y + dh), t, d, TRgb(0x20, 0x30, 0x20));
				x -= gap;
				}
			}
		// the key help, in a smaller font (the system font, wider since 2026-12-03, cut the third line)
		CWsScreenDevice& dev = *iCoeEnv->ScreenDevice();
		CFont* small = FpUi::ScaledFont(dev, font, 80);
		const CFont& hf = small ? *small : font;
		const TInt line = FpUi::LineHeight(hf);
		TInt y = panel.iBr.iY + 10;
		const TText* help[] =
			{
			(const TText*)L"Up +    Down -",
			(const TText*)L"Left x    Right /",
			(const TText*)L"* next operation",
			(const TText*)L"# point    Select =",
			};
		for (TInt i = 0; i < 4 && y + line <= body.iBr.iY; ++i, y += line)
			FpUi::TextFit(gc, hf, TRect(TPoint(body.iTl.iX, y), TSize(body.Width(), line)), TPtrC(help[i]), 0,
					FpUi::Dim());
		if (small)
			dev.ReleaseFont(small);
		}

	TBuf<KMaxDigits + 4> iEntry;	// the number being typed
	TReal iAcc;						// the result so far
	TBool iHaveAcc;
	TUint iOp;						// '+', '-', 'x', '/', 0 none
	TBool iShowAcc;					// the display shows iAcc (after an operation or '=')
	TBool iError;
	};

class CCalcAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CCalcView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CCalcAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
private:
	CCalcView* iView;
	};

class CCalcDocument : public CAknDocument
	{
public:
	CCalcDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CCalcAppUi; }
	};

class CCalcApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpCalc; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CCalcDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CCalcApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
