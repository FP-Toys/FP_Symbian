/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* hbdevicedialogsymbian.h -- FP_Symbian ui layer stand-in for the Orbit (Hb) header of the same name: only what
 * EIKSRVUI.CPP's ShowNotificationDialog() uses (hbsymbianvariant.h in this directory says why). */
#ifndef FPSYM_HBDEVICEDIALOGSYMBIAN_H
#define FPSYM_HBDEVICEDIALOGSYMBIAN_H
#include <e32base.h>
#include <hb/hbcore/hbsymbianvariant.h>

class MHbDeviceDialogObserver;

class CHbDeviceDialogSymbian : public CBase
	{
public:
	IMPORT_C static CHbDeviceDialogSymbian* NewL(TInt aFlags = 0);
	IMPORT_C TInt Show(const TDesC& aDeviceDialogType, const CHbSymbianVariantMap& aParameters,
		MHbDeviceDialogObserver* aObserver = 0);
	};

#endif
