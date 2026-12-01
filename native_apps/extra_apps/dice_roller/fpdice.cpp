// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpdice.cpp -- Dice roller with configurable dice types and roll animation.
//
// Keys:
//   up / down       change number of dice (1-6)
//   left / right    change die type (d4,d6,d8,d10,d12,d20,d100)
//   select          roll
//   #               advantage (2d20 take highest)
//   *               disadvantage (2d20 take lowest)
//   left soft       clear history
//   right soft      exit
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
const TUid KUidDice = { 0xE0FB0075 };
const TInt KDieTypes[] = { 4, 6, 8, 10, 12, 20, 100 };
const TInt KNumDieTypes = 7;
const TInt KMaxDice = 6;
const TInt KAnimFrames = 10;
const TInt KAnimUs = 50000;
const TInt KMaxHistory = 10;

TInt RandRange(TInt max)
	{
	TTime t; t.HomeTime();
	TInt v = Abs((TInt)(t.Int64() % max)) + 1;
	return v;
	}
}

class CDiceView : public CCoeControl
	{
public:
	~CDiceView() { delete iTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iNumDice = 1; iDieIdx = 1; // d6
		Mem::FillZ(iResults, sizeof(iResults));
		iHistCount = 0;
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;
		if (iAnimating) return EKeyWasConsumed;

		if (aKey.iCode == EKeyDevice0)
			{ iHistCount = 0; DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }

		if (aKey.iCode == EKeyUpArrow)
			{ if (iNumDice < KMaxDice) iNumDice++; }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iNumDice > 1) iNumDice--; }
		else if (aKey.iCode == EKeyLeftArrow)
			{ if (iDieIdx > 0) iDieIdx--; }
		else if (aKey.iCode == EKeyRightArrow)
			{ if (iDieIdx < KNumDieTypes - 1) iDieIdx++; }
		else if (FpUi::IsSelect(aKey.iCode))
			StartRoll(EFalse, EFalse);
		else if (aKey.iCode == '#')
			StartRoll(ETrue, EFalse);
		else if (aKey.iCode == '*')
			StartRoll(EFalse, ETrue);
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void StartRoll(TBool adv, TBool disadv)
		{
		iAdvantage = adv; iDisadvantage = disadv;
		iAnimFrame = 0; iAnimating = ETrue;
		iTimer->Cancel();
		iTimer->Start(KAnimUs, KAnimUs, TCallBack(AnimTick, this));
		}

	static TInt AnimTick(TAny* p)
		{
		CDiceView* s = static_cast<CDiceView*>(p);
		TInt sides = KDieTypes[s->iDieIdx];

		if (s->iAdvantage || s->iDisadvantage)
			{
			s->iResults[0] = RandRange(20);
			s->iResults[1] = RandRange(20);
			}
		else
			{
			for (TInt i = 0; i < s->iNumDice; i++)
				s->iResults[i] = RandRange(sides);
			}

		s->iAnimFrame++;
		if (s->iAnimFrame >= KAnimFrames)
			{
			s->iTimer->Cancel();
			s->iAnimating = EFalse;
			s->AddToHistory();
			}
		s->DrawDeferred();
		return KErrNone;
		}

	void AddToHistory()
		{
		if (iHistCount >= KMaxHistory)
			{
			for (TInt i = 0; i < KMaxHistory - 1; i++)
				iHistory[i] = iHistory[i+1];
			iHistCount = KMaxHistory - 1;
			}
		TBuf<40>& h = iHistory[iHistCount];
		h.Zero();

		TInt total = 0;
		if (iAdvantage || iDisadvantage)
			{
			TInt pick = iAdvantage ? Max(iResults[0],iResults[1]) : Min(iResults[0],iResults[1]);
			h.Format(_L("2d20%s: %d,%d=%d"), iAdvantage ? _S("adv") : _S("dis"), iResults[0], iResults[1], pick);
			total = pick;
			}
		else
			{
			h.Format(_L("%dd%d: "), iNumDice, KDieTypes[iDieIdx]);
			for (TInt i = 0; i < iNumDice; i++)
				{
				if (i) h.Append('+');
				TBuf<6> n; n.Num(iResults[i]); h.Append(n);
				total += iResults[i];
				}
			h.Append('=');
			TBuf<6> tot; tot.Num(total); h.Append(tot);
			}
		iHistCount++;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<30> title;
		title.Format(_L("Dice %dd%d"), iNumDice, KDieTypes[iDieIdx]);
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("Clear"), _L("Exit"));

		// instructions
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
				_L("\x2191\x2193 qty  \x2190\x2192 type  OK roll"), 0, FpUi::Dim());
		body.iTl.iY += lh + 2;

		// results
		TInt total = 0;
		TInt count = iNumDice;
		if (iAdvantage || iDisadvantage) count = 2;

		TInt diceW = body.Width() / (count > 3 ? 3 : count);
		for (TInt i = 0; i < count; i++)
			{
			TInt col = i % 3;
			TInt row = i / 3;
			TRect dr(body.iTl.iX + col * diceW, body.iTl.iY + row * (lh * 2 + 4),
					 body.iTl.iX + (col + 1) * diceW, body.iTl.iY + row * (lh * 2 + 4) + lh * 2);

			FpUi::Fill(gc, TRect(dr.iTl.iX+2, dr.iTl.iY+2, dr.iBr.iX-2, dr.iBr.iY-2), TRgb(0x20,0x30,0x50));
			TBuf<6> val; val.Num(iResults[i]);
			gc.UseFont(font); gc.SetPenColor(FpUi::Accent());
			TInt tw = font->TextWidthInPixels(val);
			gc.DrawText(val, TPoint(dr.iTl.iX + (diceW-tw)/2, dr.iTl.iY + lh + font->AscentInPixels()/2));
			gc.DiscardFont();
			total += iResults[i];
			}

		// total / special
		TInt resH = ((count - 1) / 3 + 1) * (lh * 2 + 4);
		body.iTl.iY += resH + 2;

		TBuf<40> totalBuf;
		if (iAdvantage)
			totalBuf.Format(_L("Adv: %d"), Max(iResults[0], iResults[1]));
		else if (iDisadvantage)
			totalBuf.Format(_L("Dis: %d"), Min(iResults[0], iResults[1]));
		else
			totalBuf.Format(_L("Total: %d"), total);
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), totalBuf, 0, FpUi::Accent());
		body.iTl.iY += lh + 4;

		// history
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("History:"), -1, FpUi::Dim());
		body.iTl.iY += lh;
		for (TInt i = iHistCount - 1; i >= 0 && body.iTl.iY + lh <= body.iBr.iY; i--)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iHistory[i], -1, FpUi::Text());
			body.iTl.iY += lh;
			}
		}

	TInt iNumDice;
	TInt iDieIdx;
	TInt iResults[KMaxDice];
	TBool iAnimating;
	TInt iAnimFrame;
	TBool iAdvantage, iDisadvantage;
	CPeriodic* iTimer;
	TBuf<40> iHistory[KMaxHistory];
	TInt iHistCount;
	};

class CDiceAppUi : public CAknAppUi
	{
	void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CDiceView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	~CDiceAppUi(){if(iView){RemoveFromStack(iView);delete iView;}}
	CDiceView* iView;
	};
class CDiceDoc : public CAknDocument{public:CDiceDoc(CAknApplication& a):CAknDocument(a){}CEikAppUi* CreateAppUiL(){return new(ELeave)CDiceAppUi;}};
class CDiceApp : public CAknApplication{TUid AppDllUid()const{return KUidDice;}CApaDocument* CreateDocumentL(){return new(ELeave)CDiceDoc(*this);}};
EXPORT_C CApaApplication* NewApplication(){return new CDiceApp;}
GLDEF_C TInt E32Main(){return EikStart::RunApplication(NewApplication);}
