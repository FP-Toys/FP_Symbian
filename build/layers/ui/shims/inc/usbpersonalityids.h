// usbpersonalityids.h -- FP_Symbian ui layer: stand-in for mw.usbservices' USB personality ids.
//
// FP_Symbian (2026). EPL-1.0.
//
// The skin server (AknsSrvSettings.cpp) compares the USB watcher's selected-personality property with
// KUsbPersonalityIdMS (mass storage), and that is all it takes from this header (2026-11-25). The property is never
// published in FP_Symbian (UsbWatcherInternalPSKeys.h says why), so the comparison is never made. The value is a
// placeholder, NOT the real id: replace this header with the real one if a USB watcher is ever built.

#ifndef USBPERSONALITYIDS_H
#define USBPERSONALITYIDS_H

const TInt KUsbPersonalityIdMS = 0x7FFF0001;	// FP_Symbian placeholder, see above

#endif
