// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fptime.cpp -- the system time at start, from the computer that loaded the ROM.
//
// Why (2026-11-30): the Nokia 215 under Symbian has no network time and keeps nothing between runs (it is loaded into
// RAM over USB each time). The computer that sends the ROM knows the time: build/tools/settime.py writes it into the
// ROM image, into Z:\sys\data\fpsym_time.txt, just before the image goes out (mac/run_symboot.sh; build/run.sh on the
// emulator). The file in the build is the placeholder "FPSYMTIME 0000000000 +00000" (UTC seconds since 1970, then
// the local offset in seconds); settime.py replaces the digits in place. bootui runs this first (bootui.txt) and waits
// for it to end. A placeholder of zeros: the time is left alone.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <hal.h>

_LIT(KTimeFile, "z:\\sys\\data\\fpsym_time.txt");
_LIT8(KMarker, "FPSYMTIME ");

static TInt SetTimeL()
	{
	RFs fs;
	User::LeaveIfError(fs.Connect());
	CleanupClosePushL(fs);
	RFile file;
	User::LeaveIfError(file.Open(fs, KTimeFile, EFileRead));
	CleanupClosePushL(file);
	TBuf8<64> text;
	User::LeaveIfError(file.Read(text));
	CleanupStack::PopAndDestroy(2, &fs);
	if (text.Find(KMarker) != 0)
		return KErrCorrupt;
	TLex8 lex(text.Mid(KMarker().Length()));
	TInt64 seconds = 0;
	TInt offset = 0;
	User::LeaveIfError(lex.Val(seconds));
	lex.SkipSpace();
	User::LeaveIfError(lex.Val(offset));
	if (seconds <= 0)
		return KErrNotFound;
	TTime t;
	User::LeaveIfError(t.Set(_L("19700000:000000.000000")));
	// the computer wrote the time before the system started (the image's transfer, the boot; 2 minutes and more on the
	// emulator, 2026-11-30): this boot's run time so far is added
	TInt tick = 0;
	if (HAL::Get(HAL::ENanoTickPeriod, tick) != KErrNone || tick <= 0)
		tick = 1000;
	const TInt64 up = TInt64(User::NTickCount()) * tick;
	t += TTimeIntervalMicroSeconds(seconds * 1000000 + up);
	return User::SetUTCTimeAndOffset(t, TTimeIntervalSeconds(offset));
	}

GLDEF_C TInt E32Main()
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();
	TInt r = KErrNoMemory;
	if (cleanup)
		{
		TRAPD(err, r = SetTimeL());
		if (err != KErrNone)
			r = err;
		delete cleanup;
		}
	RDebug::Printf("fptime: system time from the computer -> %d", r);
	return KErrNone;
	}
