/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* swispubsubdefs.h -- FP_Symbian ui layer: the Software Install (SWI) publish & subscribe definitions apparc's
 * installation monitor (appfw/apparchitecture/apfile/apinstallationmonitor.*) reads.
 *
 * The real header is in the software installer's package (mw.appinstall / os security's SWI), which the ui layer does
 * not have. This build has no software installer at all: the KUidSoftwareInstallKey property is never published, so
 * apparc's monitor only ever sees "no install in progress". The names and the bit layout follow the Symbian public
 * API (operation in the low byte, status in the next one); the numeric property key is ours and is never defined by
 * anyone.
 *
 * Found through -idirafter toolchain/shims_ui/inc (build/layers/ui/components_ui.py). */
#ifndef FPSYM_SWISPUBSUBDEFS_H
#define FPSYM_SWISPUBSUBDEFS_H

#include <e32def.h>

namespace Swi
	{
	const TInt KUidSoftwareInstallKey = 0x102047B7;

	enum TSwisOperation
		{
		ESwisNone = 0x00,
		ESwisInstall = 0x01,
		ESwisUninstall = 0x02,
		ESwisRestore = 0x04
		};
	const TInt KSwisOperationMask = 0xFF;

	enum TSwisOperationStatus
		{
		ESwisStatusNone = 0x0000,
		ESwisStatusSuccess = 0x0100,
		ESwisStatusAborted = 0x0200
		};
	const TInt KSwisOperationStatusMask = 0xFF00;
	}

#endif
