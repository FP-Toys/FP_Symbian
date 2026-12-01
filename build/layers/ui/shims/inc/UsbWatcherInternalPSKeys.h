// UsbWatcherInternalPSKeys.h -- FP_Symbian ui layer: stand-in for mw.usbservices' USB watcher P&S keys.
//
// FP_Symbian (2026). EPL-1.0.
//
// The skin server (AknsSrvSettings.cpp) attaches to the USB watcher's "selected personality" property to learn when
// the phone goes into USB mass-storage mode, and that is all it takes from this header (2026-11-25). The real
// header is in oss.FCL.sf.mw.usbservices, which is not downloaded. RProperty::Attach succeeds on a property nobody
// has defined, and nothing in FP_Symbian runs a USB watcher, so the property is never published and the skin
// server's subscriber never fires. The UID below is therefore FP_Symbian's own (its test block, like the
// feature manager's DSR in mkfeatures.py), NOT the USB watcher's real one: replace this header with the real one
// if a USB watcher is ever built.

#ifndef USBWATCHERINTERNALPSKEYS_H
#define USBWATCHERINTERNALPSKEYS_H

#include <e32std.h>

const TUid KPSUidUsbWatcher = { 0xE0FB0F01 };	// FP_Symbian placeholder, see above
const TUint32 KUsbWatcherSelectedPersonality = 0x00000001;

#endif
