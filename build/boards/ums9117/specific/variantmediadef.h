// variantmediadef.h -- the ums9117 board's local drives.
//
// FP_Symbian (2026). EPL-1.0. The format is Syborg's specific/variantmediadef.h (Nokia, EPL-1.0).
//
// Only the kernel's internal RAM drive (drivers/medint/iram.cpp, no hardware): local drive 0, which the board's
// estart.txt mounts as C: (FAT, formatted at every cold start). The SD card is not touched.

#ifndef __VARIANTMEDIADEF_H__
#define __VARIANTMEDIADEF_H__

#define IRAM_DRIVECOUNT 1
#define IRAM_DRIVELIST  0       // C: (estart.txt)
#define IRAM_NUMMEDIA   1
#define IRAM_DRIVENAME "IRam"

#endif  // __VARIANTMEDIADEF_H__
