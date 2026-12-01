/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* hbsymbianvariant.h -- FP_Symbian ui layer stand-in for the Orbit (Hb) header of the same name.
 *
 * Hb (HbCore) is the Qt-based UI of the later Symbian releases; no package we have contains it. eiksrvui's
 * EIKSRVUI.CPP includes this header for ShowNotificationDialog(), which shows a panic note only when a thread panics
 * and KFeatureIdShowPanics (or the R&D support file) is on: neither is, in our ROM. Only what EIKSRVUI.CPP uses;
 * hbcore.lib is not registered, so the calls are link stubs. */
#ifndef FPSYM_HBSYMBIANVARIANT_H
#define FPSYM_HBSYMBIANVARIANT_H
#include <e32base.h>

class CHbSymbianVariant : public CBase
	{
public:
	enum TType { EInt, EBool, EUint, EReal, ERect, EPoint, ESize, EChar, EDes, EBinary, EDesArray, EVariantMap };
	IMPORT_C static CHbSymbianVariant* NewL(const TAny* aData, TType aDataType);
	};

class CHbSymbianVariantMap : public CBase
	{
public:
	IMPORT_C static CHbSymbianVariantMap* NewL();
	IMPORT_C TInt Add(const TDesC& aKey, CHbSymbianVariant* aVariant);
	};

#endif
