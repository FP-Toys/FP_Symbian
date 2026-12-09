// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsettings.h -- FP_Symbian's own settings, shared by the Settings plug-ins (apps/fpgsplugin, which write them) and
// the home screen (apps/fphome, which acts on them): one small text file, C:\System\Data\fpsettings.ini, "key=value"
// lines. C: is kept on the phone (the card's C.IMG), so they survive a restart.
//   autolock   seconds of no key press before the keypad locks; 0: never
//   lockcode   1: a code is asked to unlock (the home screen's code lock), 0: the S60 keypad lock only
//   code       the lock code's hash (FpSettings::Hash), never the code itself
//   dark       1: the dark look (2026-12-06: the display settings)
//   brightness the phone's backlight in percent (20 .. 100, 2026-12-07); 0: as the loader left it
// The home screen reads the file again when its time changes, so a change applies at once.
#ifndef FPSETTINGS_H
#define FPSETTINGS_H

#include <e32base.h>
#include <f32file.h>

_LIT(KFpSettingsFile, "C:\\System\\Data\\fpsettings.ini");

class TFpSettings
	{
public:
	TFpSettings() : iAutoLock(0), iLockCode(EFalse), iCodeHash(0), iDark(EFalse), iBrightness(0) {}

	// the file's values; the defaults when there is no file (or a line is not there)
	void Load(RFs& aFs)
		{
		*this = TFpSettings();
		RFile f;
		if (f.Open(aFs, KFpSettingsFile, EFileRead | EFileShareReadersOrWriters) != KErrNone)
			return;
		TBuf8<256> text;
		f.Read(text);
		f.Close();
		TPtrC8 rest(text);
		while (rest.Length())
			{
			TInt nl = rest.Locate('\n');
			TPtrC8 line = nl < 0 ? rest : rest.Left(nl);
			rest.Set(nl < 0 ? TPtrC8() : rest.Mid(nl + 1));
			const TInt eq = line.Locate('=');
			if (eq <= 0)
				continue;
			TPtrC8 key = line.Left(eq);
			TLex8 lex(line.Mid(eq + 1));
			TUint32 v = 0;
			if (key.Compare(_L8("code")) == 0)
				lex.Val(v, EHex);
			else
				lex.Val(v, EDecimal);
			if (key.Compare(_L8("autolock")) == 0)
				iAutoLock = TInt(v);
			else if (key.Compare(_L8("lockcode")) == 0)
				iLockCode = v != 0;
			else if (key.Compare(_L8("code")) == 0)
				iCodeHash = v;
			else if (key.Compare(_L8("dark")) == 0)
				iDark = v != 0;
			else if (key.Compare(_L8("brightness")) == 0)
				iBrightness = TInt(Min(v, TUint32(100)));
			}
		}

	TInt Save(RFs& aFs) const
		{
		aFs.MkDirAll(KFpSettingsFile);
		TBuf8<128> text;
		text.Format(_L8("autolock=%d\nlockcode=%d\ncode=%08x\ndark=%d\nbrightness=%d\n"), iAutoLock, iLockCode ? 1 : 0,
			iCodeHash, iDark ? 1 : 0, iBrightness);
		RFile f;
		TInt err = f.Replace(aFs, KFpSettingsFile, EFileWrite);
		if (err == KErrNone)
			{
			err = f.Write(text);
			f.Close();
			}
		return err;
		}

	// a code's hash (FNV-1a over its digits): the file keeps this, so reading the file does not give the code
	static TUint32 Hash(const TDesC& aCode)
		{
		TUint32 h = 2166136261u;
		for (TInt i = 0; i < aCode.Length(); ++i)
			{
			h ^= TUint32(aCode[i]);
			h *= 16777619u;
			}
		return h;
		}

	TInt iAutoLock;
	TBool iLockCode;
	TUint32 iCodeHash;
	TBool iDark;
	TInt iBrightness;
	};

// the phone's display driver (boards/ums9117/specific/lcd.cpp): our function in the display HAL group, a1 the
// backlight in percent (1 .. 100). The emulator's driver does not know it (KErrNotSupported)
const TInt KFpDisplayHalBrightness = 0x46500003;

#endif
