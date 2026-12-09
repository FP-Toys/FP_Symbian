// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpfep.cpp -- FP_Symbian's FEP: multi-tap typing in editors, and the right soft key as Clear in an editor with text.
//
// Why (2026-11-30, docs/ui-keys-map.md): the Nokia 215 has no Clear (C) key. S60 phones deleted with it; S60's own
// FEP (AknFep) does not turn the right soft key into Clear for Latin text. The user's rule: the right soft key is
// "Back or delete". A FEP sees every key before the application (the control stack, ECoeStackPriorityFep) and knows
// the focused editor (CCoeEnv::InputCapabilities), so here: the right soft key (EKeyDevice1 = EKeyCBA2) in an editor
// that has text becomes a Backspace, and anywhere else it goes on to the application as Back.
//
// Multi-tap (2026-11-30): the keypad driver sends the digits themselves in its S60 mode (keypad.cpp, FPSYM_S60_KEYS),
// so that applications get digits (a calculator, menus); letters are made here, and only while an editor has the
// focus, as S60's AknFep does:
//   2..9: abc def ghi jkl mno pqrs tuv wxyz (the digit last); the same key again within KTapUs replaces the character
//   1: . , ? ! ' - @ 1     0: space, 0, new line     *: * + / = # " ( ) % &
//   #: the case and digit mode, in turn: abc -> Abc (the next letter upper case) -> ABC -> 123 -> Hebrew (2026-12-02:
//   the Nokia Hebrew keypad, KHebrewTaps)
// In 123 mode the digits go on to the editor unchanged (and * is still the symbols). Every other key goes on
// unchanged, and outside an editor every key does.
//
// Loaded by CONE in every application (CCoeEnv::EnsureCorrectFepIsLoadedL): the central repository 0x10272618's
// default FEP id "::E0FB0021" and its "on" state (apply.sh adds both).
#include <e32base.h>
#include <e32debug.h>
#include <e32keys.h>
#include <s32strm.h>
#include <coemain.h>
#include <coeaui.h>
#include <coecntrl.h>
#include <w32std.h>
#include <gdi.h>
#include <coeinput.h>
#include <fepitfr.h>
#include <centralrepository.h>
#include <f32file.h>
#include <fepbase.h>
#include <fepplugin.h>
#include <fepbutils.h>
#include <ecom/implementationproxy.h>

const TInt KFpFepImplementation = 0xE0FB0021;
const TInt KTapUs = 1000000;

static const char* const KTaps[11] =
	{
	" 0\r", ".,?!'-@1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9", "*+/=#\"()%&"
	};
// Hebrew (2026-12-02, docs/ui-roadmap.md step 7): the Nokia Hebrew keypad, 2..9 (the digit last); 0, 1 and * as above
static const TText* const KHebrewTaps[10] =
	{
	NULL, NULL,
	(const TText*)L"\u05D3\u05D4\u05D52",				// 2: dalet he vav
	(const TText*)L"\u05D0\u05D1\u05D23",				// 3: alef bet gimel
	(const TText*)L"\u05DE\u05DD\u05E0\u05DF4",		// 4: mem, final mem, nun, final nun
	(const TText*)L"\u05D9\u05DB\u05DA\u05DC5",		// 5: yod, kaf, final kaf, lamed
	(const TText*)L"\u05D6\u05D7\u05D86",				// 6: zayin het tet
	(const TText*)L"\u05E8\u05E9\u05EA7",				// 7: resh shin tav
	(const TText*)L"\u05E6\u05E5\u05E78",				// 8: tsadi, final tsadi, qof
	(const TText*)L"\u05E1\u05E2\u05E4\u05E39"		// 9: samekh, ayin, pe, final pe
	};
enum TMode { EModeLower, EModeFirstUpper, EModeUpper, EModeDigits, EModeHebrew, EModeCount };

class CFpFep;

// the input mode in the top right corner (top left in Hebrew) while an editor has the focus, as on every keypad phone (2026-12-03, the
// user): abc, Abc, ABC, 123, and the Hebrew letters (stored in display order: the window draws them as they are)
class CFpFepIndicator : public CCoeControl
	{
public:
	void ConstructL()
		{
		CreateWindowL();
		const TSize screen = iCoeEnv->ScreenDevice()->SizeInPixels();
		const CFont* font = iCoeEnv->NormalFont();
		const TSize size(font->TextWidthInPixels(_L("ABC")) + 12, font->HeightInPixels() + 6);
		// in Hebrew the title is on the right and the clock on the left: the indicator goes over the clock, as it
		// does on the right in English, and no longer covers the title (2026-12-09, the user: a new document's title
		// showed only "W")
		const TBool rtl = User::Language() == ELangHebrew;
		SetExtent(TPoint(rtl ? 4 : screen.iWidth - size.iWidth - 4, 3), size);
		Window().SetShadowDisabled(ETrue);
		MakeVisible(EFalse);
		ActivateL();
		}
	void Show(TBool aShow, TInt aMode)
		{
		if (aShow == IsVisible() && aMode == iMode)
			return;
		iMode = aMode;
		if (aShow)
			Window().SetOrdinalPosition(0);
		MakeVisible(aShow);
		if (aShow)
			DrawNow();
		}
private:
	void Draw(const TRect& /*aRect*/) const
		{
		static const TText* const KLabels[] =
			{ (const TText*)L"abc", (const TText*)L"Abc", (const TText*)L"ABC", (const TText*)L"123",
			  (const TText*)L"\x05D2\x05D1\x05D0" };
		CWindowGc& gc = SystemGc();
		const TRect r = Rect();
		gc.SetPenStyle(CGraphicsContext::ESolidPen);
		gc.SetPenColor(TRgb(0x83, 0x96, 0xB0));
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetBrushColor(TRgb(0x45, 0x5A, 0x78));
		gc.DrawRoundRect(r, TSize(4, 4));
		gc.SetBrushStyle(CGraphicsContext::ENullBrush);
		const CFont* font = iCoeEnv->NormalFont();
		gc.UseFont(font);
		gc.SetPenColor(TRgb(0xF2, 0xF6, 0xFB));
		const TPtrC label(KLabels[iMode < 5 ? iMode : 0]);
		const TInt x = (r.Width() - font->TextWidthInPixels(label)) / 2;
		const TInt y = (r.Height() + font->AscentInPixels() - font->DescentInPixels()) / 2;
		gc.DrawText(label, TPoint(x, y));
		gc.DiscardFont();
		}
	TInt iMode;
	};

// the FEP's key catcher on the application's control stack (no window: it only offers keys)
class CFpFepControl : public CCoeControl
	{
public:
	CFpFepControl(CFpFep& aFep) : iFep(aFep) {}
	~CFpFepControl();
	void ConstructL();
	TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aEventCode);
private:
	CFpFep& iFep;
	TBool iOnStack;
	};

class CFpFep : public CCoeFep
	{
public:
	CFpFep(CCoeEnv& aConeEnvironment) : CCoeFep(aConeEnvironment) {}
	~CFpFep() { delete iControl; delete iIndicator; }
	void ConstructL(const CCoeFepParameters& aFepParameters)
		{
		BaseConstructL(aFepParameters);
		iLastKey = -1;
		// the writing language of Settings (Language > Writing language, KCRUidAknFep 0x101F876D key 5): Hebrew (57)
		// starts in Hebrew, every other language in abc (2026-12-06; # still goes through every mode)
		TRAP_IGNORE(
			CRepository* fepRepository = CRepository::NewLC(TUid::Uid(0x101F876D));
			TInt language = 0;
			if (fepRepository->Get(5, language) == KErrNone && language == ELangHebrew)
				iMode = EModeHebrew;
			CleanupStack::PopAndDestroy(fepRepository);
			);
		// a mode whose language is not ticked in Settings (Writing language, below): the first one that is
		const TInt mask = WritingLanguages();
		for (TInt i = 0; i < EModeCount && !ModeAllowed(iMode, mask); ++i)
			iMode = (iMode + 1) % EModeCount;
		iForeground = ETrue;		// a FEP is made as its application starts, in front
		iControl = new (ELeave) CFpFepControl(*this);
		iControl->ConstructL();
		// the indicator: only where there is an application UI with windows (not in a server without one)
		if (CCoeEnv::Static()->AppUi())
			{
			iIndicator = new (ELeave) CFpFepIndicator;
			TRAPD(err, iIndicator->ConstructL());
			if (err != KErrNone)
				{
				delete iIndicator;
				iIndicator = NULL;
				}
			}
		}
	// the indicator shown while an editor has the focus and the application is in front
	void UpdateIndicator()
		{
		if (iIndicator)
			iIndicator->Show(iForeground && EditorFocused(), NumericOnly() ? TInt(EModeDigits) : iMode);
		}
	// an editor that takes digits only (a number, a PIN code): 123 in the corner, and the keys go to it as they are,
	// whatever mode # chose (2026-12-04, the emulator: a PIN query showed "abc")
	TBool NumericOnly() const
		{
		const TCoeInputCapabilities caps = CCoeEnv::Static()->AppUi()->InputCapabilities();
		// a field editor (time, date, number: CEikMfne) is FEP-aware too, and says it takes letters (the am/pm field:
		// 0x3000009), but it keeps no editor state, as a text editor does (CAknEdwinState, through Extension1):
		// its keys go to it as they are (2026-12-06, the emulator: the Settings' time query got letters for its digits)
		MCoeFepAwareTextEditor* editor = caps.FepAwareTextEditor();
		MCoeFepAwareTextEditor_Extension1* extension = editor ? editor->Extension1() : NULL;
		if (editor && (!extension || !extension->State(KNullUid)))
			return ETrue;
		// (not SupportsAllText: a dialog adds EAllText to its PIN editor's own, numbers and secret text: 0x3000101)
		return !caps.SupportsWesternAlphabetic() &&
			(caps.SupportsWesternNumericIntegerPositive() || caps.SupportsWesternNumericIntegerNegative() ||
			 caps.SupportsWesternNumericReal());
		}
	// a text editor (an edwin: it keeps a FEP state, CAknEdwinState, through Extension1) with text in it. Only then is
	// the right soft key a Backspace. 2026-12-09 (the emulator, S60's Calendar editor): a date, time or number field
	// (CEikMfne) is FEP-aware too, with its digits as its "document": the right soft key deleted the day of a date
	// field instead of being the editor's "Done", and the entry could not be saved. Such a field keeps no FEP state
	// (as NumericOnly says): the key goes on to the soft keys
	TBool EditorHasText() const
		{
		MCoeFepAwareTextEditor* editor = CCoeEnv::Static()->AppUi()->InputCapabilities().FepAwareTextEditor();
		if (!editor)
			return EFalse;
		MCoeFepAwareTextEditor_Extension1* extension = editor->Extension1();
		if (!extension || !extension->State(KNullUid))
			return EFalse;
		return editor->DocumentLengthForFep() > 0;
		}
	TBool EditorFocused() const
		{
		return CCoeEnv::Static()->AppUi()->InputCapabilities().FepAwareTextEditor() != NULL;
		}
	void BackspaceL()
		{
		TFixedArray<TUint, 1> keys;
		keys[0] = EKeyBackspace;
		SimulateKeyEventsL(keys.Array());
		iLastKey = -1;
		}
	// a digit key or '*' (aCode: its character) in an editor -> ETrue if it was turned into a character here
	TBool TapL(TUint aCode)
		{
		TInt key;
		if (aCode >= '0' && aCode <= '9')
			key = aCode - '0';
		else if (aCode == '*')
			key = 10;
		else
			return EFalse;
		if (NumericOnly())
			{
			iLastKey = -1;
			return EFalse;		// a number field: the key itself
			}
		if (iMode == EModeDigits && key != 10)
			{
			iLastKey = -1;
			return EFalse;		// the digit itself
			}
		const char* taps = KTaps[key];
		const TText* heb = (iMode == EModeHebrew && key >= 2 && key <= 9) ? KHebrewTaps[key] : NULL;
		// not a loop: GCC turns a counting loop into a call to strlen, which no DLL here exports (a link stub)
		const TInt n = heb ? User::StringLength(heb) : User::StringLength(reinterpret_cast<const TUint8*>(taps));
		TTime now;
		now.UniversalTime();
		const TBool again = key == iLastKey && now.MicroSecondsFrom(iLastTime).Int64() < KTapUs;
		iTap = again ? (iTap + 1) % n : 0;
		TUint ch = heb ? TUint(heb[iTap]) : TUint((TUint8)taps[iTap]);
		if (ch == '\r')
			ch = EKeyEnter;
		else if (ch >= 'a' && ch <= 'z' && (iMode == EModeUpper || iMode == EModeFirstUpper))
			ch -= 'a' - 'A';
		if (again)
			{
			TFixedArray<TUint, 2> keys;		// replace the last character
			keys[0] = EKeyBackspace;
			keys[1] = ch;
			SimulateKeyEventsL(keys.Array());
			}
		else
			{
			TFixedArray<TUint, 1> keys;
			keys[0] = ch;
			SimulateKeyEventsL(keys.Array());
			}
		iLastKey = key;
		iLastTime = now;
		iPendingFirstUpper = (iMode == EModeFirstUpper);
		return ETrue;
		}
	// the writing languages ticked in Settings > Language > Writing language (our GSLangPlugin patch,
	// patches_fpsym/oss.FCL.sf.mw.inputmethods.patch, 2026-12-07): bits 1 English (abc, Abc, ABC), 2 Hebrew, 4 numbers
	// (123), in C:\System\Data\fpwritelangs.ini. Read at every '#', so a change counts at once; all three without it
	static TInt WritingLanguages()
		{
		TInt mask = 7;
		RFs fs;
		if (fs.Connect() == KErrNone)
			{
			RFile f;
			if (f.Open(fs, _L("C:\\System\\Data\\fpwritelangs.ini"), EFileRead | EFileShareReadersOnly) == KErrNone)
				{
				TBuf8<8> b;
				TInt v = 0;
				if (f.Read(b) == KErrNone && TLex8(b).Val(v) == KErrNone && (v & 7))
					mask = v & 7;
				f.Close();
				}
			fs.Close();
			}
		return mask;
		}
	static TBool ModeAllowed(TInt aMode, TInt aMask)
		{
		if (aMode == EModeDigits) return (aMask & 4) != 0;
		if (aMode == EModeHebrew) return (aMask & 2) != 0;
		return (aMask & 1) != 0;
		}
	// '#': the next mode of a ticked language
	void NextMode()
		{
		const TInt mask = WritingLanguages();
		for (TInt i = 0; i < EModeCount; ++i)
			{
			iMode = (iMode + 1) % EModeCount;
			if (ModeAllowed(iMode, mask))
				break;
			}
		iLastKey = -1;
		RDebug::Printf("fpfep: mode %d", iMode);
		UpdateIndicator();
		}
	// a key that is not a tap ends the current character (and Abc goes back to abc after one letter)
	void EndTap()
		{
		if (iLastKey >= 0 && iPendingFirstUpper)
			iMode = EModeLower;
		iLastKey = -1;
		iPendingFirstUpper = EFalse;
		UpdateIndicator();
		}
	// CCoeFep
	void CancelTransaction() {}
	void IsOnHasChangedState() {}
	// MFepAttributeStorer: no settings
	TInt NumberOfAttributes() const { return 0; }
	TUid AttributeAtIndex(TInt /*aIndex*/) const { return KNullUid; }
	void WriteAttributeDataToStreamL(TUid /*aAttributeUid*/, RWriteStream& /*aStream*/) const {}
	void ReadAttributeDataFromStreamL(TUid /*aAttributeUid*/, RReadStream& /*aStream*/) {}
	// MCoeForegroundObserver, MCoeFocusObserver
	void HandleGainingForeground() { iForeground = ETrue; UpdateIndicator(); }
	void HandleLosingForeground() { iForeground = EFalse; UpdateIndicator(); }
	void HandleChangeInFocus() { UpdateIndicator(); }
	void HandleDestructionOfFocusedItem() {}
private:
	CFpFepControl* iControl;
	CFpFepIndicator* iIndicator;	// the input mode in the corner, or NULL
	TBool iForeground;
	TInt iMode;					// TMode
	TInt iLastKey;				// the last tapped key (0..9, 10 = '*'), -1 none
	TInt iTap;					// the character of that key
	TTime iLastTime;
	TBool iPendingFirstUpper;	// Abc: the letter being tapped is the upper case one
	};

CFpFepControl::~CFpFepControl()
	{
	if (iOnStack)
		static_cast<CCoeAppUi*>(iCoeEnv->AppUi())->RemoveFromStack(this);
	}

void CFpFepControl::ConstructL()
	{
	CCoeAppUi* appUi = static_cast<CCoeAppUi*>(iCoeEnv->AppUi());
	if (appUi)		// a CONE process without an application UI gets no FEP behaviour
		{
		appUi->AddToStackL(this, ECoeStackPriorityFep, ECoeStackFlagRefusesFocus | ECoeStackFlagSharable);
		iOnStack = ETrue;
		}
	}

TKeyResponse CFpFepControl::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aEventCode)
	{
	FEP_START_KEY_EVENT_HANDLER_NO_DOWN_UP_FILTER_L(iFep, aKeyEvent, aEventCode);
	TKeyResponse response = EKeyWasNotConsumed;
	if (aEventCode == EEventKey && iFep.EditorFocused())
		{
		if (aKeyEvent.iCode == EKeyDevice1)
			{
			const TBool clear = iFep.EditorHasText();
			RDebug::Printf("fpfep: right soft key in an editor: %s", clear ? "delete" : "to the soft keys");
			if (clear)
				{
				iFep.BackspaceL();
				response = EKeyWasConsumed;
				}
			}
		// '#'; also the pound sign: shift-3 on the emulator's keyboard (Syborg has no '#' key; the phone has none of it)
		else if (aKeyEvent.iCode == '#' || aKeyEvent.iScanCode == EStdKeyHash || aKeyEvent.iCode == 0xA3)
			{
			iFep.NextMode();
			response = EKeyWasConsumed;
			}
		// '*' held repeats (its key-up comes on its release since 2026-12-04): one symbol, not a run of them
		else if (aKeyEvent.iCode == '*' && aKeyEvent.iRepeats > 0)
			response = EKeyWasConsumed;
		else if (iFep.TapL(aKeyEvent.iCode))
			response = EKeyWasConsumed;
		else
			iFep.EndTap();
		}
	FEP_END_KEY_EVENT_HANDLER_NO_DOWN_UP_FILTER_L(iFep, aKeyEvent, aEventCode, response);
	}

class CFpFepPlugIn : public CCoeFepPlugIn
	{
public:
	static CFpFepPlugIn* NewL()
		{
		RDebug::Printf("fpfep: plug-in created");
		return new (ELeave) CFpFepPlugIn;
		}
	CCoeFep* NewFepL(CCoeEnv& aConeEnvironment, const CCoeFepParameters& aFepParameters)
		{
		RDebug::Printf("fpfep: NewFepL in %08x", RProcess().SecureId().iId);
		CFpFep* fep = new (ELeave) CFpFep(aConeEnvironment);
		CleanupStack::PushL(fep);
		fep->ConstructL(aFepParameters);
		CleanupStack::Pop(fep);
		return fep;
		}
	void SynchronouslyExecuteSettingsDialogL(CCoeEnv& /*aConeEnvironment*/) {}
	};

const TImplementationProxy ImplementationTable[] =
	{
	IMPLEMENTATION_PROXY_ENTRY(KFpFepImplementation, CFpFepPlugIn::NewL)
	};

EXPORT_C const TImplementationProxy* ImplementationGroupProxy(TInt& aTableCount)
	{
	aTableCount = sizeof(ImplementationTable) / sizeof(TImplementationProxy);
	return ImplementationTable;
	}
