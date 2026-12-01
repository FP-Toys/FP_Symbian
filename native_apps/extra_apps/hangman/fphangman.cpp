// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fphangman.cpp -- Word guessing game with progressive hangman drawing.
//
// Keys:
//   2-9               T9 letter input (press multiple times for each letter on key)
//   select             confirm letter
//   left soft          new word
//   right soft         exit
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
const TUid KUidHangman = { 0xE0FB0079 };
const TInt KMaxWrong = 6;

const char* KWords[] = {
	"ABSTRACT","BALANCE","CABINET","DAMAGE","ECONOMY","FACTORY","GALLERY","HABITAT",
	"IMAGINE","JACKET","KITCHEN","LANTERN","MACHINE","NATURAL","OBSERVE","PACKAGE",
	"QUALIFY","RAINBOW","SILENCE","TROUBLE","UNIFORM","VENTURE","WEATHER","YELLOW",
	"ACCOUNT","BLANKET","CAPTAIN","DEFENSE","EASTERN","FICTION","GLACIER","HARVEST",
	"INSTALL","JOURNEY","KINGDOM","LIBRARY","MEDICAL","NETWORK","ORGANIC","PATTERN",
	"QUARTER","REALITY","SHELTER","THUNDER","UTILITY","VILLAGE","WESTERN","CRYSTAL",
	"ANCIENT","BROTHER","CLIMATE","DIGITAL","ELEMENT","FOREVER","GRAVITY","HISTORY",
	"INTENSE","JUSTICE","KINDRED","LEATHER","MINERAL","NOTHING","OPINION","PROMISE",
	"QUANTUM","RESOLVE","SPECIAL","TONIGHT","UNUSUAL","VARIETY","WARRIOR","ZEALOUS",
	"BENEFIT","COMFORT","DYNAMIC","EXTREME","FASHION","GENERAL","HIGHWAY","INSIGHT",
	"JIGGLER","KEYHOLE","LITERAL","MONTHLY","NOMINAL","ORBITAL","PERSIST","QUICKLY",
	"RESPECT","SURVIVE","TRAFFIC","UPGRADE","VIOLENT","WHISPER","COMPLEX","DEVELOP",
	"EXPLORE","FORWARD","GROWING","HUNTING"
	};
const TInt KWordCount = sizeof(KWords) / sizeof(KWords[0]);

// T9 mapping: key '2'=ABC, '3'=DEF, etc.
const char* KT9Map[] = { NULL, NULL, "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ" };
}

class CHangmanView : public CCoeControl
	{
public:
	~CHangmanView() { delete iInputTimer; }

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iInputTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iWins = 0;
		NewWord();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		if (aKey.iCode == EKeyDevice0)
			{ NewWord(); DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}

		if (iGameOver) { DrawDeferred(); return EKeyWasConsumed; }

		if (aKey.iCode >= '2' && aKey.iCode <= '9')
			{
			TInt key = aKey.iCode - '0';
			if (iCurrentKey == key)
				{
				const char* letters = KT9Map[key];
				TInt len = User::StringLength((const TUint8*)letters);
				iKeyPressCount = (iKeyPressCount + 1) % len;
				}
			else
				{
				CommitLetter();
				iCurrentKey = key;
				iKeyPressCount = 0;
				}
			iInputTimer->Cancel();
			iInputTimer->Start(800000, 800000, TCallBack(InputTimeout, this));
			iPendingChar = KT9Map[iCurrentKey][iKeyPressCount];
			}
		else if (FpUi::IsSelect(aKey.iCode))
			CommitLetter();
		else
			return EKeyWasNotConsumed;

		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	static TInt InputTimeout(TAny* aPtr)
		{
		CHangmanView* self = static_cast<CHangmanView*>(aPtr);
		self->iInputTimer->Cancel();
		self->CommitLetter();
		self->DrawDeferred();
		return KErrNone;
		}

	void CommitLetter()
		{
		iInputTimer->Cancel();
		if (iPendingChar == 0 || iGameOver) { iPendingChar = 0; iCurrentKey = -1; return; }

		TChar ch = iPendingChar;
		iPendingChar = 0;
		iCurrentKey = -1;

		// already guessed?
		for (TInt i = 0; i < iGuessed.Length(); i++)
			if (iGuessed[i] == (TUint)ch) return;
		iGuessed.Append(ch);

		// check if letter in word
		TBool found = EFalse;
		for (TInt i = 0; i < iWord.Length(); i++)
			if (iWord[i] == (TUint)ch) found = ETrue;
		if (!found)
			iWrong++;

		// check game over
		if (iWrong >= KMaxWrong)
			{ iGameOver = ETrue; iMessage = _L("Lost!"); }
		else
			{
			TBool won = ETrue;
			for (TInt i = 0; i < iWord.Length(); i++)
				{
				TBool revealed = EFalse;
				for (TInt j = 0; j < iGuessed.Length(); j++)
					if (iGuessed[j] == (TUint)iWord[i]) revealed = ETrue;
				if (!revealed) { won = EFalse; break; }
				}
			if (won)
				{ iGameOver = ETrue; iWins++; iMessage = _L("Won!"); }
			}
		}

	void NewWord()
		{
		TTime now; now.HomeTime();
		TInt idx = Abs((TInt)(now.Int64() % KWordCount));
		const char* w = KWords[idx];
		iWord.Zero();
		for (TInt i = 0; w[i]; i++)
			iWord.Append((TChar)w[i]);
		iGuessed.Zero();
		iWrong = 0;
		iGameOver = EFalse;
		iPendingChar = 0;
		iCurrentKey = -1;
		iMessage.Zero();
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<20> title;
		title.Format(_L("Hangman  W:%d"), iWins);
		TRect body = FpUi::Frame(gc, Rect(), *font, title, _L("New"), _L("Exit"));

		// draw gallows + figure
		TInt gx = body.iTl.iX + body.Width() / 2;
		TInt gy = body.iTl.iY + 4;
		gc.SetPenColor(FpUi::Dim());
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		// base
		gc.DrawLine(TPoint(gx - 20, gy + 60), TPoint(gx + 20, gy + 60));
		// pole
		gc.DrawLine(TPoint(gx - 10, gy + 60), TPoint(gx - 10, gy));
		// top bar
		gc.DrawLine(TPoint(gx - 10, gy), TPoint(gx + 10, gy));
		// rope
		gc.DrawLine(TPoint(gx + 10, gy), TPoint(gx + 10, gy + 8));

		gc.SetPenColor(FpUi::Text());
		if (iWrong >= 1) // head
			gc.DrawEllipse(TRect(gx + 4, gy + 8, gx + 16, gy + 20));
		if (iWrong >= 2) // body
			gc.DrawLine(TPoint(gx + 10, gy + 20), TPoint(gx + 10, gy + 38));
		if (iWrong >= 3) // left arm
			gc.DrawLine(TPoint(gx + 10, gy + 24), TPoint(gx, gy + 32));
		if (iWrong >= 4) // right arm
			gc.DrawLine(TPoint(gx + 10, gy + 24), TPoint(gx + 20, gy + 32));
		if (iWrong >= 5) // left leg
			gc.DrawLine(TPoint(gx + 10, gy + 38), TPoint(gx, gy + 50));
		if (iWrong >= 6) // right leg
			gc.DrawLine(TPoint(gx + 10, gy + 38), TPoint(gx + 20, gy + 50));

		TInt wy = gy + 66;
		// word display
		TBuf<40> display;
		for (TInt i = 0; i < iWord.Length(); i++)
			{
			TBool revealed = EFalse;
			for (TInt j = 0; j < iGuessed.Length(); j++)
				if (iGuessed[j] == (TUint)iWord[i]) revealed = ETrue;
			if (revealed || iGameOver)
				display.Append(iWord[i]);
			else
				display.Append('_');
			display.Append(' ');
			}
		FpUi::Text(gc, *font, TRect(body.iTl.iX, wy, body.iBr.iX, wy + lh), display, 0, FpUi::Text());
		wy += lh + 2;

		// guessed letters
		if (iGuessed.Length())
			{
			TBuf<60> guessedBuf(_L("Used: "));
			guessedBuf.Append(iGuessed);
			FpUi::Text(gc, *font, TRect(body.iTl.iX, wy, body.iBr.iX, wy + lh), guessedBuf, 0, FpUi::Dim());
			wy += lh;
			}

		// pending input char
		if (iPendingChar)
			{
			TBuf<10> pending;
			pending.Format(_L("[%c]"), iPendingChar);
			FpUi::Text(gc, *font, TRect(body.iTl.iX, wy, body.iBr.iX, wy + lh), pending, 0, FpUi::Accent());
			wy += lh;
			}

		// message
		if (iMessage.Length())
			FpUi::Text(gc, *font, TRect(body.iTl.iX, wy, body.iBr.iX, wy + lh), iMessage, 0,
					iWrong >= KMaxWrong ? TRgb(0xE0, 0x40, 0x40) : TRgb(0x40, 0xE0, 0x40));
		}

	TBuf<20> iWord;
	TBuf<26> iGuessed;
	TInt iWrong;
	TBool iGameOver;
	TInt iWins;
	TBuf<20> iMessage;
	TChar iPendingChar;
	TInt iCurrentKey;
	TInt iKeyPressCount;
	CPeriodic* iInputTimer;
	};

class CHangmanAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CHangmanView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CHangmanAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CHangmanView* iView;
	};
class CHangmanDoc : public CAknDocument { public: CHangmanDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CHangmanAppUi; } };
class CHangmanApp : public CAknApplication { TUid AppDllUid() const { return KUidHangman; } CApaDocument* CreateDocumentL() { return new (ELeave) CHangmanDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CHangmanApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
