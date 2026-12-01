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
//   #: the case and digit mode, in turn: abc -> Abc (the next letter upper case) -> ABC -> 123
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
#include <coeinput.h>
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
enum TMode { EModeLower, EModeFirstUpper, EModeUpper, EModeDigits, EModeCount };

class CFpFep;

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
	~CFpFep() { delete iControl; }
	void ConstructL(const CCoeFepParameters& aFepParameters)
		{
		BaseConstructL(aFepParameters);
		iLastKey = -1;
		iControl = new (ELeave) CFpFepControl(*this);
		iControl->ConstructL();
		}
	TBool EditorHasText() const
		{
		MCoeFepAwareTextEditor* editor = CCoeEnv::Static()->AppUi()->InputCapabilities().FepAwareTextEditor();
		return editor && editor->DocumentLengthForFep() > 0;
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
		if (iMode == EModeDigits && key != 10)
			{
			iLastKey = -1;
			return EFalse;		// the digit itself
			}
		const char* taps = KTaps[key];
		// not a loop: GCC turns a counting loop into a call to strlen, which no DLL here exports (a link stub)
		const TInt n = User::StringLength(reinterpret_cast<const TUint8*>(taps));
		TTime now;
		now.UniversalTime();
		const TBool again = key == iLastKey && now.MicroSecondsFrom(iLastTime).Int64() < KTapUs;
		iTap = again ? (iTap + 1) % n : 0;
		TUint ch = (TUint8)taps[iTap];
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
	void NextMode()
		{
		iMode = (iMode + 1) % EModeCount;
		iLastKey = -1;
		RDebug::Printf("fpfep: mode %d", iMode);
		}
	// a key that is not a tap ends the current character (and Abc goes back to abc after one letter)
	void EndTap()
		{
		if (iLastKey >= 0 && iPendingFirstUpper)
			iMode = EModeLower;
		iLastKey = -1;
		iPendingFirstUpper = EFalse;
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
	void HandleGainingForeground() {}
	void HandleLosingForeground() {}
	void HandleChangeInFocus() {}
	void HandleDestructionOfFocusedItem() {}
private:
	CFpFepControl* iControl;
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
			if (iFep.EditorHasText())
				{
				iFep.BackspaceL();
				response = EKeyWasConsumed;
				}
			}
		else if (aKeyEvent.iCode == '#' || aKeyEvent.iScanCode == EStdKeyHash)
			{
			iFep.NextMode();
			response = EKeyWasConsumed;
			}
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
