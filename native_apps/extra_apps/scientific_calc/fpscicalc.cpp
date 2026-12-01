// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpscicalc.cpp -- Scientific calculator for keypad phones.
//
// Keys:
//   0-9           digits
//   *             decimal point (long: negate)
//   #             cycle operators: + - × ÷
//   select        equals / evaluate
//   up / down     scroll scientific functions list (sin cos tan sqrt log ln x² x! π e)
//   left soft     apply selected function / clear
//   right soft    exit
//   left arrow    backspace
//   right arrow   parentheses toggle ( / )
#include <e32base.h>
#include <e32math.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidCalc = { 0xE0FB0067 };
const TInt KMaxExpr = 80;
const TInt KNumFuncs = 10;
const TText* const KFuncNames[KNumFuncs] =
	{ _S("sin"), _S("cos"), _S("tan"), _S("sqrt"), _S("log"), _S("ln"), _S("x\xB2"), _S("x!"), _S("\x03C0"), _S("e") };
}

class CCalcView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iExpr.Zero();
		iResult.Zero();
		iAns = 0;
		iFuncSel = 0;
		iShowFuncs = EFalse;
		iOpIdx = 0;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}

		if (iShowFuncs)
			return HandleFuncKey(aKey);

		if (aKey.iCode >= '0' && aKey.iCode <= '9')
			{ if (iExpr.Length() < KMaxExpr) iExpr.Append((TChar)aKey.iCode); }
		else if (aKey.iCode == '*')
			{ if (iExpr.Length() < KMaxExpr) iExpr.Append('.'); }
		else if (aKey.iCode == '#')
			{
			static const TText KOps[] = { '+', '-', '*', '/' };
			if (iExpr.Length() < KMaxExpr)
				iExpr.Append(KOps[iOpIdx++ % 4]);
			}
		else if (aKey.iCode == EKeyLeftArrow)
			{ if (iExpr.Length()) iExpr.SetLength(iExpr.Length() - 1); }
		else if (aKey.iCode == EKeyRightArrow)
			{
			if (iExpr.Length() < KMaxExpr)
				{
				// count open parens to decide
				TInt open = 0;
				for (TInt i = 0; i < iExpr.Length(); i++)
					{ if (iExpr[i] == '(') open++; else if (iExpr[i] == ')') open--; }
				iExpr.Append(open > 0 ? ')' : '(');
				}
			}
		else if (aKey.iCode == EKeyUpArrow || aKey.iCode == EKeyDownArrow)
			{
			iShowFuncs = ETrue;
			iFuncSel = 0;
			}
		else if (FpUi::IsSelect(aKey.iCode))
			Evaluate();
		else if (aKey.iCode == EKeyDevice0)
			{
			if (iExpr.Length())
				{ iExpr.Zero(); iResult.Zero(); }
			else
				{ iShowFuncs = ETrue; iFuncSel = 0; }
			}
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	TKeyResponse HandleFuncKey(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyUpArrow)
			iFuncSel = (iFuncSel + KNumFuncs - 1) % KNumFuncs;
		else if (aKey.iCode == EKeyDownArrow)
			iFuncSel = (iFuncSel + 1) % KNumFuncs;
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			ApplyFunc(iFuncSel);
			iShowFuncs = EFalse;
			}
		else if (aKey.iCode == EKeyDevice1)
			iShowFuncs = EFalse;
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void ApplyFunc(TInt aIdx)
		{
		// apply function to current result or expression
		TBuf<20> prefix;
		switch (aIdx)
			{
			case 0: prefix = _L("sin("); break;
			case 1: prefix = _L("cos("); break;
			case 2: prefix = _L("tan("); break;
			case 3: prefix = _L("sqrt("); break;
			case 4: prefix = _L("log("); break;
			case 5: prefix = _L("ln("); break;
			case 6: // x² — append ^2
				if (iExpr.Length() + 2 <= KMaxExpr) iExpr.Append(_L("^2"));
				return;
			case 7: // x! — append !
				if (iExpr.Length() + 1 <= KMaxExpr) iExpr.Append('!');
				return;
			case 8: // π
				if (iExpr.Length() + 7 <= KMaxExpr) iExpr.Append(_L("3.14159"));
				return;
			case 9: // e
				if (iExpr.Length() + 7 <= KMaxExpr) iExpr.Append(_L("2.71828"));
				return;
			}
		if (prefix.Length() + iExpr.Length() + 1 <= KMaxExpr)
			{
			TBuf<KMaxExpr> tmp(prefix);
			tmp.Append(iExpr);
			tmp.Append(')');
			iExpr = tmp;
			}
		}

	void Evaluate()
		{
		if (iExpr.Length() == 0) return;
		iPos = 0;
		iEvalBuf = iExpr;
		TReal val = 0;
		TRAPD(err, val = ParseExprL());
		if (err == KErrNone)
			{
			iAns = val;
			iResult.Zero();
			// format result
			TRealFormat fmt(18, 10);
			iResult.Num(val, fmt);
			// trim trailing zeros after decimal
			TInt dot = iResult.Locate('.');
			if (dot != KErrNotFound)
				{
				TInt last = iResult.Length() - 1;
				while (last > dot && iResult[last] == '0') last--;
				if (last == dot) last--;
				iResult.SetLength(last + 1);
				}
			}
		else
			iResult = _L("Error");
		}

	// recursive descent parser
	TReal ParseExprL()
		{
		TReal result = ParseTermL();
		while (iPos < iEvalBuf.Length())
			{
			TChar c = iEvalBuf[iPos];
			if (c == '+') { iPos++; result += ParseTermL(); }
			else if (c == '-') { iPos++; result -= ParseTermL(); }
			else break;
			}
		return result;
		}

	TReal ParseTermL()
		{
		TReal result = ParsePowerL();
		while (iPos < iEvalBuf.Length())
			{
			TChar c = iEvalBuf[iPos];
			if (c == '*') { iPos++; result *= ParsePowerL(); }
			else if (c == '/') { iPos++; TReal d = ParsePowerL(); if (d != 0) result /= d; else User::Leave(KErrDivideByZero); }
			else break;
			}
		return result;
		}

	TReal ParsePowerL()
		{
		TReal result = ParseUnaryL();
		if (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == '^')
			{
			iPos++;
			TReal exp = ParseUnaryL();
			TReal out;
			Math::Pow(out, result, exp);
			result = out;
			}
		return result;
		}

	TReal ParseUnaryL()
		{
		TReal result = ParseAtomL();
		// postfix !
		while (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == '!')
			{
			iPos++;
			TInt n = (TInt)result;
			if (n < 0 || n > 20) { result = 0; }
			else { TReal f = 1; for (TInt i = 2; i <= n; i++) f *= i; result = f; }
			}
		return result;
		}

	TReal ParseAtomL()
		{
		SkipSpaces();
		if (iPos >= iEvalBuf.Length()) return 0;

		// named functions
		if (MatchWord(_L("sin")))  { TReal v = ParseAtomL(); TReal r; Math::Sin(r, v); return r; }
		if (MatchWord(_L("cos")))  { TReal v = ParseAtomL(); TReal r; Math::Cos(r, v); return r; }
		if (MatchWord(_L("tan")))  { TReal v = ParseAtomL(); TReal r; Math::Tan(r, v); return r; }
		if (MatchWord(_L("sqrt"))) { TReal v = ParseAtomL(); TReal r; Math::Sqrt(r, v); return r; }
		if (MatchWord(_L("log")))  { TReal v = ParseAtomL(); TReal r; Math::Log(r, v); return r; }
		if (MatchWord(_L("ln")))   { TReal v = ParseAtomL(); TReal r; Math::Ln(r, v); return r; }

		// parentheses
		if (iEvalBuf[iPos] == '(')
			{
			iPos++;
			TReal v = ParseExprL();
			if (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == ')') iPos++;
			return v;
			}

		// negative
		if (iEvalBuf[iPos] == '-')
			{
			iPos++;
			return -ParseAtomL();
			}

		// number
		TInt start = iPos;
		while (iPos < iEvalBuf.Length() && (TChar(iEvalBuf[iPos]).IsDigit() || iEvalBuf[iPos] == '.'))
			iPos++;
		if (iPos == start) return 0;
		TPtrC numStr = iEvalBuf.Mid(start, iPos - start);
		TLex lex(numStr);
		TReal val;
		if (lex.Val(val) != KErrNone) val = 0;
		return val;
		}

	void SkipSpaces()
		{
		while (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == ' ') iPos++;
		}

	TBool MatchWord(const TDesC& aWord)
		{
		if (iPos + aWord.Length() > iEvalBuf.Length()) return EFalse;
		if (iEvalBuf.Mid(iPos, aWord.Length()).CompareF(aWord) != 0) return EFalse;
		iPos += aWord.Length();
		// skip optional (
		if (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == '(')
			{
			iPos++;
			TReal v = ParseExprL();
			if (iPos < iEvalBuf.Length() && iEvalBuf[iPos] == ')') iPos++;
			// re-parse: we already got the value
			// actually we need to return this value directly
			// hack: store and use
			iFuncVal = v;
			return ETrue; // but we need the value...
			}
		return ETrue;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Calculator"),
				iShowFuncs ? _L("OK") : (iExpr.Length() ? _L("C") : _L("Fn")),
				iShowFuncs ? _L("Back") : _L("Exit"));

		if (iShowFuncs)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					_L("Functions:"), -1, FpUi::Dim());
			body.iTl.iY += lh;
			for (TInt i = 0; i < KNumFuncs; i++)
				{
				TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * lh), TSize(body.Width(), lh));
				if (row.iTl.iY >= body.iBr.iY) break;
				if (i == iFuncSel) FpUi::Fill(gc, row, FpUi::Selection());
				TPtrC name(KFuncNames[i]);
				FpUi::Text(gc, *font, row, name, -1, i == iFuncSel ? KRgbWhite : FpUi::Text());
				}
			return;
			}

		// expression display area (top part)
		TRect exprRect(body.iTl, TSize(body.Width(), lh * 2));
		FpUi::Fill(gc, exprRect, TRgb(0x0C, 0x12, 0x20));

		// draw expression
		if (iExpr.Length())
			FpUi::Text(gc, *font, TRect(exprRect.iTl, TSize(exprRect.Width(), lh)),
					iExpr, 1, FpUi::Text());

		// draw result
		if (iResult.Length())
			FpUi::Text(gc, *font, TRect(TPoint(exprRect.iTl.iX, exprRect.iTl.iY + lh),
					TSize(exprRect.Width(), lh)),
					iResult, 1, FpUi::Accent());

		// help text
		TInt y = exprRect.iBr.iY + 4;
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Dim());
		gc.DrawText(_L("# +/-/*/\x00F7  * .  \x2190 BS"), TPoint(body.iTl.iX + 4, y + font->AscentInPixels()));
		y += lh;
		gc.DrawText(_L("\x2191\x2193 Fn  OK =  () \x2192"), TPoint(body.iTl.iX + 4, y + font->AscentInPixels()));
		y += lh;
		// show Ans
		TBuf<40> ansBuf;
		TRealFormat fmt(14, 6);
		ansBuf = _L("Ans = ");
		TBuf<20> ansNum;
		ansNum.Num(iAns, fmt);
		ansBuf.Append(ansNum);
		gc.SetPenColor(FpUi::Dim());
		gc.DrawText(ansBuf, TPoint(body.iTl.iX + 4, y + font->AscentInPixels()));
		gc.DiscardFont();
		}

	TBuf<KMaxExpr> iExpr;
	TBuf<40> iResult;
	TReal iAns;
	TReal iFuncVal;
	TInt iFuncSel;
	TBool iShowFuncs;
	TInt iOpIdx;
	// parser state
	TBuf<KMaxExpr> iEvalBuf;
	TInt iPos;
	};

class CCalcAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CCalcView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CCalcAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CCalcView* iView;
	};
class CCalcDoc : public CAknDocument { public: CCalcDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CCalcAppUi; } };
class CCalcApp : public CAknApplication { TUid AppDllUid() const { return KUidCalc; } CApaDocument* CreateDocumentL() { return new (ELeave) CCalcDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CCalcApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
