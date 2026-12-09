// keypad.cpp -- the Nokia 215's keys as Symbian key events, with multi-tap letters for eshell.
//
// FP_Symbian (2026). EPL-1.0. The hardware access follows FPDoom (ums9117/syscode.c sys_event, eic_read, adi_read;
// ums9117/syscomm.c sys_getkeymap; public domain). The key map is the phone's own (TA-1618 keymap.bin, from its
// firmware), the one FPDoom loads (FP_Games/Nokia215_4G_2024/workdir/keymap.bin).
//
// Reading: FPDoom (symboot) already configured the keypad controller and the PMIC's EIC before the jump, so this
// driver only polls, every KPollMs, from a nanokernel timer that queues a DFC (Kern::AddEvent wants a thread):
//   - the keypad: INT_RAW bits 0-3 are presses, 4-7 releases, each with a status byte (slot i & 3) giving the row
//     (bits 4-6) and the column (bits 0-2); cleared through INT_CLR. FPDoom drops the batch when status bit 3 is set.
//   - the '8' key: not in the matrix on the TA-1618 (FPDoom: eic9_key = 0x38), but on the PMIC's EIC line 9, read
//     over the ADI bus (EIC_DBNC_DATA bit 9, high = pressed).
//
// Typing: eshell needs letters, the phone has 12 keys. Presses become characters, as on a phone:
//   - letters mode (at start): 2..9 multi-tap a-z (abc def ghi jkl mno pqrs tuv wxyz). Pressing the same key again
//     within KTapMs replaces the last character (Backspace, then the next letter). 0 = space, then '0'.
//     1 = . \ : - _ 1 (paths).
//   - digits mode: the digits themselves.
//   - '#' switches between the two modes (no character).
//   - '*' is multi-tap in both modes: / * ? + "  (eshell's switches such as /p and /?, wildcards, ATTRIB +R,
//     quoted names; docs/eshell-commands.md).
//   - centre and call: Enter. Right soft key: Backspace. Left soft key: Escape. Arrows: the arrow keys (eshell's
//     line editor: history and cursor).
// Each character is a key down and up of the standard scan code (Syborg's EKDATA, a UK PC layout, turns it into the
// character); ':' '*' '_' '?' '+' '"' with Shift.
// The power key is NOT used. v0.4 closed the USB log on it (libc_server then exited): without a battery the line
// changes by itself, so libc_server quit a few seconds after boot while Symbian kept running on USB power, and the
// next run met that running phone instead of the boot ROM: spd_dump "ver expected" (2026-11-25). Removed.
// What is not done: auto-repeat, a mode indicator on the screen.
//
// S60 keys (FPSYM_S60_KEYS, defined by the ui layer, build/layers/ui/apply.sh; 2026-11-30): S60 applications expect
// the soft keys, the selection key and the call keys as device keys (docs/ui-keys-map.md, section B):
//   left soft key = EStdKeyDevice0 (Options), right soft key = EStdKeyDevice1 (Back; fpfep makes it Clear in an editor
//   with text), centre = EStdKeyDevice3 (OK), call = EStdKeyYes, power/end = EStdKeyNo (fphome closes the app in front).
//   The digits, '*' (EStdKeyNkpAsterisk) and '#' (EStdKeyHash) are sent as themselves, no multi-tap here: S60
//   applications get digits (a calculator, menus), and letters come from the FEP in editors (build/layers/ui/apps/
//   fpfep), as AknFep makes them on S60 phones. eshell's console (econswserv, patched by the ui layer,
//   patches_fpsym) maps the device keys back (Device0 Escape, Device1 Backspace, Device3 and Yes Enter) and makes the
//   multi-tap letters for eshell itself.
// The power key: PMIC EIC line 1 (EIC_DBNC_DATA bit 1, low = pressed), the end key of the 215. Without a battery the
// line changes by itself (see above), so a press counts only after KEndStable polls in the same state.
// Diagnostics (2026-11-30, the left key never reached this driver in any log since 2026-11-25): the controller's
// CTRL register at start, then every change of DBG_STAT1/2 and every batch, dropped ones too, for the first KDiagMax.

#include <kernel/kernel.h>
#include <e32keys.h>
#include "ums9117_priv.h"

extern "C" void ekseam_puts(const char* s);
extern "C" void ekseam_puthex(unsigned v);

const TInt KPollMs = 20;
const TInt KTapMs = 1000;
const TInt KStarHoldMaxMs = 5000;	// S60: '*' held: its key-up sent after this at the latest (a release not seen)
const TInt KEndStable = 4;		// polls (80 ms) of the same power-key state before it counts
const TInt KDiagMax = 64;		// diagnostic lines

// FPDoom's key codes (fpdoom/syscode.h KEYPAD_ENUM)
enum
	{
	KDial = 0x01, KUp = 0x04, KDown = 0x05, KLeft = 0x06, KRight = 0x07, KLSoft = 0x08, KRSoft = 0x09,
	KCenter = 0x0d, KHash = 0x23, KStar = 0x2a, K0 = 0x30, K9 = 0x39
	};

// The TA-1618's keymap.bin: 8 columns of 8 rows, -1 = no key. The row/column of a key -> FPDoom key code.
static const TInt8 KKeymap[8][8] =
	{
	{ 0x2a, 0x37, 0x31, 0x01, 0x34, -1, -1, -1 },	// column 0: *  7  1  call  4
	{ 0x30, 0x33, 0x32, 0x05, 0x35, -1, -1, -1 },	// column 1: 0  3  2  down  5
	{ 0x08, 0x06,   -1, 0x0d, 0x04, -1, -1, -1 },	// column 2: left soft  left  -  centre  up
	{ 0x23, 0x39, 0x36, 0x07, 0x09, -1, -1, -1 },	// column 3: #  9  6  right  right soft
	{ -1, -1, -1, -1, -1, -1, -1, -1 },
	{ -1, -1, -1, -1, -1, -1, -1, -1 },
	{ -1, -1, -1, -1, -1, -1, -1, -1 },
	{ -1, -1, -1, -1, -1, -1, -1, -1 },
	};
const TInt KEic9Key = 0x38;		// '8'

// multi-tap: the characters of each digit key in letters mode
// index 10 is the '*' key: eshell's switches ('/' at one press, '/?' for help), wildcards, ATTRIB's '+', quotes
const TInt KStarTaps = 10;
static const char* const KTaps[11] =
	{
	" 0", ".\\:-_1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9", "/*?+\""
	};
static const TInt KTapCount[11] = { 2, 6, 4, 4, 4, 4, 4, 5, 4, 5, 5 };	// (a loop would become strlen: not in ekern)

class DUmsKeypad : public DBase
	{
public:
	DUmsKeypad();
	void Start();
private:
	static void PollTick(TAny* aPtr);
	static void PollDfc(TAny* aPtr);
	void Poll();
	void KeyDown(TInt aCode);
	void SendScan(TInt aScanCode, TBool aShift);
	void SendChar(TUint aChar);
private:
	NTimer iTimer;
	TDfc iDfc;
	TBool iEic9Down;
	TBool iDigits;			// digits mode
	TInt iLastKey;			// the last multi-tap key, -1 none
	TUint32 iLastMs;
	TInt iTap;				// index in KTaps[iLastKey]
	TInt iReported;			// keys logged (the first few, to check the map)
	TInt iDiag;				// diagnostic lines written
	TUint32 iDbg1, iDbg2;	// the last DBG_STAT1/2 seen
#ifdef FPSYM_S60_KEYS
	TBool iStarDown;		// '*' sent down, its key-up not yet (the home screen's keypad lock: * held)
	TUint32 iStarMs;		// when it went down
	void StarUp();
	TBool iEndDown;			// the power key, as last counted
	TInt iEndCount;			// polls in a row with the other state
#endif
	};

static TUint32 NowMs()
	{
	return Reg32(KHwLinSysCnt + 0x0C);		// 1 kHz
	}

// FPDoom adi_read: one PMIC register over the ADI bus
static TUint AdiRead(TUint32 aAddr)
	{
	Reg32(KHwLinAdi + KAdiReadAddr) = aAddr;
	TInt32 a;
	TInt n = 100000;
	while ((a = (TInt32)Reg32(KHwLinAdi + KAdiReadData)) < 0 && --n) {}
	return (TUint)a & 0xFFFF;
	}

DUmsKeypad::DUmsKeypad()
	:	iTimer(&PollTick, this),
		iDfc(&PollDfc, this, Kern::DfcQue0(), 1),
		iLastKey(-1)
	{
	}

void DUmsKeypad::Start()
	{
	Reg32(KHwLinKeypad + KKpdIntClr) = 0xFFF;	// whatever was pressed under FPDoom
	TUint eic = AdiRead(KEicDbncData);
	iEic9Down = (eic >> 9) & 1;
#ifdef FPSYM_S60_KEYS
	iEndDown = !((eic >> 1) & 1);
#endif
	ekseam_puts("[kpd] ctrl ");
	ekseam_puthex(Reg32(KHwLinKeypad + KKpdCtrl));
	ekseam_puts("[kpd] eic ");
	ekseam_puthex(eic);
	iDbg1 = Reg32(KHwLinKeypad + KKpdDbgStat1);
	iDbg2 = Reg32(KHwLinKeypad + KKpdDbgStat2);
	iTimer.OneShot(KPollMs);
	}

void DUmsKeypad::PollTick(TAny* aPtr)
	{
	DUmsKeypad* k = (DUmsKeypad*)aPtr;
	k->iDfc.Add();							// from the timer ISR
	k->iTimer.Again(KPollMs);
	}

void DUmsKeypad::PollDfc(TAny* aPtr)
	{
	((DUmsKeypad*)aPtr)->Poll();
	}

void DUmsKeypad::Poll()
	{
	TUint32 event = Reg32(KHwLinKeypad + KKpdIntRaw) & 0xFF;
	TUint32 dbg1 = Reg32(KHwLinKeypad + KKpdDbgStat1), dbg2 = Reg32(KHwLinKeypad + KKpdDbgStat2);
	if ((dbg1 != iDbg1 || dbg2 != iDbg2) && iDiag < KDiagMax)
		{
		++iDiag;
		ekseam_puts("[kpd] dbg ");
		ekseam_puthex(dbg1);
		ekseam_puthex(dbg2);
		}
	iDbg1 = dbg1;
	iDbg2 = dbg2;
	if (event)
		{
		TUint32 status = Reg32(KHwLinKeypad + KKpdKeyStatus);
		Reg32(KHwLinKeypad + KKpdIntClr) = 0xFFF;
		if (iDiag < KDiagMax)
			{
			++iDiag;
			ekseam_puts("[kpd] batch ");
			ekseam_puthex(event);
			ekseam_puthex(status);
			}
		if (!(status & 8))						// FPDoom: a batch with bit 3 set is dropped
			{
#ifdef FPSYM_S60_KEYS
			// releases (bits 4-7, their status in slot i & 3): only '*' waits for its own (2026-12-04, the phone:
			// down and up came together, and the home screen could not tell that * was held)
			for (TInt i = 4; i < 8; i++)
				{
				if (!(event >> i & 1))
					continue;
				TUint s = (status >> ((i & 3) * 8)) & 0xFF;
				if (KKeymap[s & 7][(s >> 4) & 7] == KStar)
					StarUp();
				}
#endif
			for (TInt i = 0; i < 4; i++)		// presses only: the characters are sent on the press
				{
				if (!(event >> i & 1))
					continue;
				TUint s = (status >> (i * 8)) & 0xFF;
				TInt col = s & 7, row = (s >> 4) & 7;
				TInt code = KKeymap[col][row];
				if (iReported < 16)
					{
					++iReported;
					ekseam_puts("[kpd] key ");
					ekseam_puthex((TUint)(row << 8 | col << 4) << 8 | (code & 0xFF));
					}
				if (code >= 0)
					KeyDown(code);
				}
			}
		}
	TUint eic = AdiRead(KEicDbncData);
	TBool eic9 = (eic >> 9) & 1;
	if (eic9 != iEic9Down)
		{
		iEic9Down = eic9;
		if (eic9)
			KeyDown(KEic9Key);
		}
#ifdef FPSYM_S60_KEYS
	if (iStarDown && NowMs() - iStarMs > (TUint32)KStarHoldMaxMs)
		StarUp();
	TBool end = !((eic >> 1) & 1);			// low = pressed
	if (end != iEndDown)
		{
		if (++iEndCount >= KEndStable)
			{
			iEndDown = end;
			iEndCount = 0;
			if (iDiag < KDiagMax)
				{
				++iDiag;
				ekseam_puts(end ? "[kpd] end down " : "[kpd] end up ");
				ekseam_puthex(eic);
				}
			if (end)
				{
				iLastKey = -1;
				SendScan(EStdKeyNo, EFalse);
				}
			}
		}
	else
		iEndCount = 0;
#endif
	}

void DUmsKeypad::SendScan(TInt aScanCode, TBool aShift)
	{
	TRawEvent e;
	if (aShift)
		{
		e.Set(TRawEvent::EKeyDown, EStdKeyLeftShift);
		Kern::AddEvent(e);
		}
	e.Set(TRawEvent::EKeyDown, aScanCode);
	Kern::AddEvent(e);
	e.Set(TRawEvent::EKeyUp, aScanCode);
	Kern::AddEvent(e);
	if (aShift)
		{
		e.Set(TRawEvent::EKeyUp, EStdKeyLeftShift);
		Kern::AddEvent(e);
		}
	}

// a character -> its scan code on Syborg's UK keymap (EKDATA)
void DUmsKeypad::SendChar(TUint aChar)
	{
	if (aChar >= 'a' && aChar <= 'z')
		SendScan('A' + (aChar - 'a'), EFalse);
	else if (aChar >= '0' && aChar <= '9')
		SendScan(aChar, EFalse);
	else switch (aChar)
		{
	case ' ':	SendScan(EStdKeySpace, EFalse); break;
	case '.':	SendScan(EStdKeyFullStop, EFalse); break;
	case '\\':	SendScan(EStdKeyBackSlash, EFalse); break;
	case '-':	SendScan(EStdKeyMinus, EFalse); break;
	case ':':	SendScan(EStdKeySemiColon, ETrue); break;
	case '_':	SendScan(EStdKeyMinus, ETrue); break;
	case '*':	SendScan('8', ETrue); break;
	case '/':	SendScan(EStdKeyForwardSlash, EFalse); break;
	case '?':	SendScan(EStdKeyForwardSlash, ETrue); break;
	case '+':	SendScan(EStdKeyEquals, ETrue); break;
	case '"':	SendScan('2', ETrue); break;
	default:	break;
		}
	}

#ifdef FPSYM_S60_KEYS
void DUmsKeypad::StarUp()
	{
	if (!iStarDown)
		return;
	iStarDown = EFalse;
	TRawEvent e;
	e.Set(TRawEvent::EKeyUp, EStdKeyNkpAsterisk);
	Kern::AddEvent(e);
	}
#endif

void DUmsKeypad::KeyDown(TInt aCode)
	{
#ifdef FPSYM_S60_KEYS
	// S60: the keys themselves (see the head of this file)
	if (aCode >= K0 && aCode <= K9)
		{
		SendScan(aCode, EFalse);				// '0'..'9' are their own scan codes
		return;
		}
	if (aCode == KStar)
		{
		// down now, up on its release (Poll): * held is the home screen's keypad lock
		StarUp();							// a release that was not seen
		TRawEvent e;
		e.Set(TRawEvent::EKeyDown, EStdKeyNkpAsterisk);
		Kern::AddEvent(e);
		iStarDown = ETrue;
		iStarMs = NowMs();
		return;
		}
	if (aCode == KHash)
		{
		SendScan(EStdKeyHash, EFalse);
		return;
		}
#endif
	TUint32 now = NowMs();
	if ((aCode >= K0 && aCode <= K9) || aCode == KStar)
		{
		TInt d = (aCode == KStar) ? KStarTaps : aCode - K0;
		if (iDigits && aCode != KStar)		// the '*' key is multi-tap in both modes
			{
			SendChar('0' + d);
			iLastKey = -1;
			return;
			}
		const char* taps = KTaps[d];
		TInt n = KTapCount[d];
		if (d == iLastKey && now - iLastMs < (TUint32)KTapMs)
			{
			iTap = (iTap + 1) % n;
			SendScan(EStdKeyBackspace, EFalse);		// replace the last character
			}
		else
			iTap = 0;
		iLastKey = d;
		iLastMs = now;
		SendChar(taps[iTap]);
		return;
		}
	iLastKey = -1;
	switch (aCode)
		{
	case KHash:		iDigits = !iDigits; break;
#ifdef FPSYM_S60_KEYS
	case KCenter:	SendScan(EStdKeyDevice3, EFalse); break;
	case KDial:		SendScan(EStdKeyYes, EFalse); break;
	case KRSoft:	SendScan(EStdKeyDevice1, EFalse); break;
	case KLSoft:	SendScan(EStdKeyDevice0, EFalse); break;
#else
	case KCenter:
	case KDial:		SendScan(EStdKeyEnter, EFalse); break;
	case KRSoft:	SendScan(EStdKeyBackspace, EFalse); break;
	case KLSoft:	SendScan(EStdKeyEscape, EFalse); break;
#endif
	case KUp:		SendScan(EStdKeyUpArrow, EFalse); break;
	case KDown:		SendScan(EStdKeyDownArrow, EFalse); break;
	case KLeft:		SendScan(EStdKeyLeftArrow, EFalse); break;
	case KRight:	SendScan(EStdKeyRightArrow, EFalse); break;
	default:		break;
		}
	}

// called by the seam (K::StartKernelServer wrap): the DFC queue 0 exists by then
extern "C" void ums_keypad_init()
	{
	DUmsKeypad* k = new DUmsKeypad;
	if (k)
		k->Start();
	ekseam_puts("[kpd] keypad polling ");
	ekseam_puthex(k ? 0 : (TUint)KErrNoMemory);
	}
