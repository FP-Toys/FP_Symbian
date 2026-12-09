// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fptext.h -- our applications' texts in the device's language (docs/ui-roadmap.md stage 8.4, 2026-12-08).
//
// With the device language Hebrew (57: Settings > Device language; bootui loads its locale) our applications show
// Hebrew. They have no resource files of their own (the S60 ones are translated from i18n/hebrew.xlsx), so each text
// is in the code twice: FPTXT("Back", "חזור") is a TPtrC, the Hebrew one when User::Language() is Hebrew. The source
// is UTF-8; GCC with -fshort-wchar makes the L"" literal UTF-16, as TText wants. Format specifiers (%S, %d) the same
// in both. Not cached: a static would be writable data in our DLLs (commonui, sendui). fpui.h includes this; the
// programs without fpui.h include "../common/fptext.h"
#ifndef FPTEXT_H
#define FPTEXT_H

#include <e32std.h>

namespace FpUi
	{
	inline TBool Hebrew()	{ return User::Language() == ELangHebrew; }
	}

#define FPTXT(aEn, aHe) (FpUi::Hebrew() ? TPtrC((const TText*)L ## aHe) : TPtrC((const TText*)L ## aEn))

#endif // FPTEXT_H
