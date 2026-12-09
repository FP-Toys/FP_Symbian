// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// connect/sbeclient.h -- the secure backup engine client's types only, for Nokia's File Browser (2026-12-07): this
// build has no backup engine (remoteconn), and File Browser's backup mode commands report "not supported"
// (patches_fpsym/n8.app.rndtools.patch). Values as in the S60 SDK's sbdefs.h
#ifndef FPSYM_SBECLIENT_H
#define FPSYM_SBECLIENT_H
#include <e32base.h>
namespace conn
	{
	enum TBURPartType { EBURUnset = 0, EBURNormal = 1, EBURBackupFull = 2, EBURBackupPartial = 3,
		EBURRestoreFull = 4, EBURRestorePartial = 5 };
	enum TBackupIncType { ENoBackup = 0, EBackupBase = 1, EBackupIncrement = 2 };
	class CSBEClient;
	}
#endif
