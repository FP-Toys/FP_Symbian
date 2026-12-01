// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpconvert.cpp -- Unit converter: length, weight, temperature, volume, speed.
//
// Keys:
//   left / right     switch category
//   up / down        select source unit
//   0-9              enter value
//   *                decimal point
//   #                backspace
//   left soft        clear input
//   right soft       exit
#include <e32base.h>
#include <e32debug.h>
#include <e32math.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidConvert = { 0xE0FB006B };

struct TUnit { const TText* iName; TReal iToBase; TReal iOffset; };

// length -> base = metre
const TUnit KLength[] = {
	{ _S("mm"),    0.001,   0.0 },
	{ _S("cm"),    0.01,    0.0 },
	{ _S("m"),     1.0,     0.0 },
	{ _S("km"),    1000.0,  0.0 },
	{ _S("inch"),  0.0254,  0.0 },
	{ _S("ft"),    0.3048,  0.0 },
	{ _S("mile"),  1609.344,0.0 },
	};
// weight -> base = kg
const TUnit KWeight[] = {
	{ _S("mg"),  0.000001, 0.0 },
	{ _S("g"),   0.001,    0.0 },
	{ _S("kg"),  1.0,      0.0 },
	{ _S("lb"),  0.453592, 0.0 },
	{ _S("oz"),  0.0283495,0.0 },
	};
// temperature: special handling (not simple multiply)
const TUnit KTemp[] = {
	{ _S("\xb0""C"), 0.0, 0.0 },
	{ _S("\xb0""F"), 0.0, 0.0 },
	{ _S("K"),       0.0, 0.0 },
	};
// volume -> base = litre
const TUnit KVolume[] = {
	{ _S("ml"),    0.001,     0.0 },
	{ _S("L"),     1.0,       0.0 },
	{ _S("gal"),   3.78541,   0.0 },
	{ _S("fl oz"), 0.0295735, 0.0 },
	};
// speed -> base = m/s
const TUnit KSpeed[] = {
	{ _S("km/h"),  0.277778, 0.0 },
	{ _S("mph"),   0.44704,  0.0 },
	{ _S("m/s"),   1.0,      0.0 },
	{ _S("knots"), 0.514444, 0.0 },
	};

struct TCategory
	{
	const TText* iName;
	const TUnit* iUnits;
	TInt iCount;
	TBool iIsTemp;
	};

const TCategory KCats[] = {
	{ _S("Length"), KLength, 7, EFalse },
	{ _S("Weight"), KWeight, 5, EFalse },
	{ _S("Temp"),   KTemp,   3, ETrue  },
	{ _S("Volume"), KVolume, 4, EFalse },
	{ _S("Speed"),  KSpeed,  4, EFalse },
	};
const TInt KNumCats = 5;

TReal ConvertTemp(TReal aVal, TInt aFrom, TInt aTo)
	{
	// convert to Celsius first
	TReal c = aVal;
	if (aFrom == 1) c = (aVal - 32.0) * 5.0 / 9.0;      // F->C
	else if (aFrom == 2) c = aVal - 273.15;               // K->C
	// convert from Celsius to target
	if (aTo == 0) return c;
	if (aTo == 1) return c * 9.0 / 5.0 + 32.0;           // C->F
	return c + 273.15;                                     // C->K
	}
}

class CConvertView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iInput = _L("0");
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice0)
			{ iInput = _L("0"); iHasDot = EFalse; DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyLeftArrow)
			{ iCat = (iCat + KNumCats - 1) % KNumCats; iUnit = 0; }
		else if (aKey.iCode == EKeyRightArrow)
			{ iCat = (iCat + 1) % KNumCats; iUnit = 0; }
		else if (aKey.iCode == EKeyUpArrow)
			{ iUnit = (iUnit + KCats[iCat].iCount - 1) % KCats[iCat].iCount; }
		else if (aKey.iCode == EKeyDownArrow)
			{ iUnit = (iUnit + 1) % KCats[iCat].iCount; }
		else if (aKey.iCode >= '0' && aKey.iCode <= '9')
			{
			if (iInput.Length() == 1 && iInput[0] == '0' && !iHasDot)
				iInput.Zero();
			if (iInput.Length() < 15) iInput.Append((TChar)aKey.iCode);
			}
		else if (aKey.iCode == '*' && !iHasDot)
			{ iHasDot = ETrue; if (iInput.Length() < 15) iInput.Append('.'); }
		else if (aKey.iCode == '#')
			{
			if (iInput.Length() > 1) { if (iInput[iInput.Length()-1] == '.') iHasDot = EFalse; iInput.SetLength(iInput.Length()-1); }
			else { iInput = _L("0"); iHasDot = EFalse; }
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<20> title;
		title.Append(TPtrC(KCats[iCat].iName));
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("Clear"), _L("Exit"));

		// category tabs
		TInt tabW = body.Width() / KNumCats;
		for (TInt i = 0; i < KNumCats; i++)
			{
			TRect tab(TPoint(body.iTl.iX + i * tabW, body.iTl.iY), TSize(tabW, lh));
			if (i == iCat) FpUi::Fill(gc, tab, FpUi::Accent());
			TPtrC catName(KCats[i].iName);
			FpUi::Text(gc, *font, tab, catName, 0, i == iCat ? KRgbWhite : FpUi::Dim());
			}
		body.iTl.iY += lh + 2;

		// input line
		TBuf<40> inp;
		inp.Append(iInput);
		inp.Append(' ');
		inp.Append(TPtrC(KCats[iCat].iUnits[iUnit].iName));
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), inp, -1, FpUi::Accent());
		body.iTl.iY += lh + 4;

		// parse value
		TLex lex(iInput);
		TReal val = 0.0;
		lex.Val(val);

		// conversions
		const TCategory& cat = KCats[iCat];
		for (TInt i = 0; i < cat.iCount; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * lh), TSize(body.Width(), lh));
			if (i == iUnit) FpUi::Fill(gc, row, FpUi::Selection());

			TReal result;
			if (cat.iIsTemp)
				result = ConvertTemp(val, iUnit, i);
			else
				result = val * cat.iUnits[iUnit].iToBase / cat.iUnits[i].iToBase;

			TBuf<60> line;
			TRealFormat fmt(12, 4);
			line.Num(result, fmt);
			// trim trailing zeros
			if (line.Locate('.') != KErrNotFound)
				{
				while (line.Length() > 1 && line[line.Length()-1] == '0') line.SetLength(line.Length()-1);
				if (line[line.Length()-1] == '.') line.SetLength(line.Length()-1);
				}
			line.Append(' ');
			line.Append(TPtrC(cat.iUnits[i].iName));
			FpUi::Text(gc, *font, row, line, -1, i == iUnit ? KRgbWhite : FpUi::Text());
			}
		}

	TBuf<16> iInput;
	TInt iCat;
	TInt iUnit;
	TBool iHasDot;
	};

class CConvertAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CConvertView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CConvertAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CConvertView* iView;
	};
class CConvertDoc : public CAknDocument { public: CConvertDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CConvertAppUi; } };
class CConvertApp : public CAknApplication { TUid AppDllUid() const { return KUidConvert; } CApaDocument* CreateDocumentL() { return new (ELeave) CConvertDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CConvertApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
