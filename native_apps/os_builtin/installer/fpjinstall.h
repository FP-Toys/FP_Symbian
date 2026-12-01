// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpjinstall.h -- fpinstall's MIDlet suites (.jar, .jad); fpjinstall.cpp says what it does
#ifndef FPJINSTALL_H
#define FPJINSTALL_H

#include <e32base.h>
#include <f32file.h>

namespace FpJava
	{
	// a .jar or a .jad, by its extension
	TBool IsMidletPackage(const TDesC& aPackage);
	// installs the suite to aDrive: its MIDlet-Name in aName and the number of MIDlets in aCount; leaves on an error,
	// with aWhy set when there is a reason to show
	void InstallL(RFs& aFs, const TDesC& aPackage, TChar aDrive, TDes& aName, TInt& aCount, TDes& aWhy);
	}

#endif
