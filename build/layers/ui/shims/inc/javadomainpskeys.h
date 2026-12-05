// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// javadomainpskeys.h -- a stand-in for app.JRT's publish & subscribe keys (javaregistry.h says why). The Menu Content
// Service listens to the latest Java installation; nothing publishes it here. The value is the release's. 2026-12-02
#ifndef FPSYM_JAVADOMAINPSKEYS_H
#define FPSYM_JAVADOMAINPSKEYS_H

#include <e32base.h>

const TUint32 KPSUidJavaLatestInstallation = 0x10282567;

#endif
