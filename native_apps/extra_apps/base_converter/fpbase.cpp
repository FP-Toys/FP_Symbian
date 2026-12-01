// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpbase.cpp -- Number base converter: BIN / OCT / DEC / HEX with bit visualization.
//
// Keys:
//   0-9               enter digits (A-F via repeated presses on keys 2-7 in hex mode)
//   up / down          select active row (BIN=0, OCT=1, DEC=2, HEX=3)
//   *                  cycle input base
//   #                  clear value
//   left soft          toggle signed/unsigned (32-bit two's complement)
//   right soft         exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidBase = { 0xE0FB007A };
enum TBase { EBaseBin = 0, EBaseOct = 1, EBaseDec = 2, EBaseHex = 3 };

const char* KHexKeys[] = { NULL, NULL, "A", "B", "C", "D", "E", "F" };
}

class CBaseView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iValue = 0;
		iActive = EBaseDec;
		iSigned = EFalse;
		iInputBuf.Zero();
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
			iSigned = !iSigned;
			DrawDeferred();
			return EKeyWasConsumed;
			}
		if (aKey.iCode == EKeyUpArrow)
			{ iActive = (TBase)(((TInt)iActive + 3) % 4); iInputBuf.Zero(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ iActive = (TBase)(((TInt)iActive + 1) % 4); iInputBuf.Zero(); }
		else if (aKey.iCode == '*')
			{ iActive = (TBase)(((TInt)iActive + 1) % 4); iInputBuf.Zero(); }
		else if (aKey.iCode == '#')
			{ iValue = 0; iInputBuf.Zero(); }
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{
			if (iInputBuf.Length())
				{
				iInputBuf.SetLength(iInputBuf.Length() - 1);
				ParseInput();
				}
			}
		else if (aKey.iCode >= '0' && aKey.iCode <= '9')
			{
			TChar ch = (TChar)aKey.iCode;
			if (iActive == EBaseHex && aKey.iCode >= '2' && aKey.iCode <= '7')
				{
				// repeated press for hex letters
				TInt idx = aKey.iCode - '2';
				if (iLastHexKey == aKey.iCode && iHexPresses > 0)
					{
					// remove previous char and replace with hex letter
					if (iInputBuf.Length()) iInputBuf.SetLength(iInputBuf.Length() - 1);
					ch = KHexKeys[idx][0];
					iHexPresses = 0;
					}
				else
					{
					iLastHexKey = aKey.iCode;
					iHexPresses = 1;
					}
				}
			else
				{ iLastHexKey = 0; iHexPresses = 0; }

			TBool valid = EFalse;
			if (iActive == EBaseBin) valid = (ch == '0' || ch == '1');
			else if (iActive == EBaseOct) valid = (ch >= '0' && ch <= '7');
			else if (iActive == EBaseDec) valid = (ch >= '0' && ch <= '9');
			else valid = ETrue; // hex accepts all

			if (valid && iInputBuf.Length() < 32)
				{
				iInputBuf.Append(ch);
				ParseInput();
				}
			}
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void ParseInput()
		{
		if (iInputBuf.Length() == 0) { iValue = 0; return; }
		TUint32 val = 0;
		if (iActive == EBaseBin)
			{
			for (TInt i = 0; i < iInputBuf.Length(); i++)
				val = (val << 1) | (iInputBuf[i] == '1' ? 1 : 0);
			}
		else if (iActive == EBaseOct)
			{
			for (TInt i = 0; i < iInputBuf.Length(); i++)
				val = (val << 3) | (iInputBuf[i] - '0');
			}
		else if (iActive == EBaseDec)
			{
			for (TInt i = 0; i < iInputBuf.Length(); i++)
				val = val * 10 + (iInputBuf[i] - '0');
			}
		else // hex
			{
			for (TInt i = 0; i < iInputBuf.Length(); i++)
				{
				TChar c = iInputBuf[i];
				TInt d = 0;
				if (c >= '0' && c <= '9') d = c - '0';
				else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
				else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
				val = (val << 4) | d;
				}
			}
		iValue = val;
		}

	void FormatBin(TDes& aBuf, TUint32 aVal) const
		{
		aBuf.Zero();
		if (aVal == 0) { aBuf = _L("0"); return; }
		TBuf<32> rev;
		TUint32 v = aVal;
		while (v) { rev.Append(v & 1 ? '1' : '0'); v >>= 1; }
		for (TInt i = rev.Length() - 1; i >= 0; i--)
			aBuf.Append(rev[i]);
		}

	void FormatOct(TDes& aBuf, TUint32 aVal) const
		{
		aBuf.Zero();
		aBuf.AppendNum(aVal, EOctal);
		}

	void FormatHex(TDes& aBuf, TUint32 aVal) const
		{
		aBuf.Zero();
		aBuf.AppendNum(aVal, ::EHex);
		aBuf.UpperCase();
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Base Convert"),
				iSigned ? _L("Signed") : _L("Unsign"), _L("Exit"));

		// signed indicator
		if (iSigned)
			{
			TBuf<20> signBuf;
			TInt32 sv = (TInt32)iValue;
			signBuf.Format(_L("Signed: %d"), sv);
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), signBuf, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		// four rows: BIN, OCT, DEC, HEX
		_LIT(KLabels0, "BIN: ");
		_LIT(KLabels1, "OCT: ");
		_LIT(KLabels2, "DEC: ");
		_LIT(KLabels3, "HEX: ");
		const TDesC* labels[4] = { &KLabels0, &KLabels1, &KLabels2, &KLabels3 };

		TBuf<40> vals[4];
		FormatBin(vals[0], iValue);
		FormatOct(vals[1], iValue);
		vals[2].Num(iValue);
		FormatHex(vals[3], iValue);

		for (TInt i = 0; i < 4; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * (lh + 2)), TSize(body.Width(), lh));
			if (i == (TInt)iActive)
				FpUi::Fill(gc, row, FpUi::Selection());

			TBuf<60> line;
			line.Append(*labels[i]);
			line.Append(vals[i]);
			FpUi::Text(gc, *font, row, line, -1,
					i == (TInt)iActive ? KRgbWhite : FpUi::Text());
			}

		// bit pattern visualization
		TInt bitY = body.iTl.iY + 4 * (lh + 2) + 8;
		TInt bitSize = Min(6, (body.Width() - 8) / 32);
		TInt bitX = body.iTl.iX + (body.Width() - bitSize * 32) / 2;

		for (TInt b = 31; b >= 0; b--)
			{
			TInt col = 31 - b;
			TRect br(bitX + col * bitSize, bitY, bitX + (col + 1) * bitSize, bitY + bitSize);
			if (iValue & (1u << b))
				FpUi::Fill(gc, br, FpUi::Accent());
			else
				{
				gc.SetPenColor(FpUi::Dim());
				gc.SetBrushStyle(CGraphicsContext::ENullBrush);
				gc.DrawRect(br);
				}
			}

		// group labels (every 8 bits)
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Dim());
		TInt labelY = bitY + bitSize + font->AscentInPixels() + 2;
		for (TInt g = 0; g < 4; g++)
			{
			TBuf<4> gLabel;
			gLabel.Num(31 - g * 8);
			gc.DrawText(gLabel, TPoint(bitX + g * 8 * bitSize, labelY));
			}
		gc.DiscardFont();
		}

	TUint32 iValue;
	TBase iActive;
	TBool iSigned;
	TBuf<32> iInputBuf;
	TInt iLastHexKey;
	TInt iHexPresses;
	};

class CBaseAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CBaseView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CBaseAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CBaseView* iView;
	};
class CBaseDoc : public CAknDocument { public: CBaseDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CBaseAppUi; } };
class CBaseApp : public CAknApplication { TUid AppDllUid() const { return KUidBase; } CApaDocument* CreateDocumentL() { return new (ELeave) CBaseDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CBaseApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
