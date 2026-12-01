// ekern_media_glue.cpp -- brings up the local-media stack with the internal RAM drive.
//
// FP_Symbian (2026): the ums9117 version of Phorepoc symbian-2010 kernel/ekern_media_glue.cpp (EPL-1.0), at commit
// aed9b5cc761c7ea4dfad24b09b20e57289c91328. Same pattern: each module's DECLARE_STANDARD_EXTENSION /
// DECLARE_EXTENSION_PDD entry is called directly from the supervisor thread, in ROM order; the colliding entry
// symbols are renamed with objcopy --redefine-sym in link_ekern.sh. What differs: drivers/medint/iram.cpp (the
// kernel's own RAM drive) instead of Syborg's mednvmemory (a QEMU device).
//
// Why: ESTART calls UserHal::DriveInfo, which the media HAL group answers; locmedia registers that group. Without
// it ESTART panicked (ESTART_7 = ELitFSInitDriveInfoFail, KErrNotSupported) and, being system critical, took the
// kernel down (K::Fault 4).
//
//   1. locmedia.cpp (ELOCD) InitExtension              -- the media HAL group
//   2. Kern::InstallLogicalDevice(CreateLogicalDevice)  -- the 'LocDrv' LDD (no ELOCD.LDD file in ROM)
//   3. Kern::InstallPhysicalDevice(CreatePhysicalDevice) -- the 'Media.IRam' PDD (no medint.pdd file)
//   4. iram.cpp InitExtension                          -- LocDrv::RegisterMediaDevice(EFixedMedia0, local drive 0)
#include <kernel/kernel.h>

extern "C" void ekseam_puts(const char* s);
extern "C" void ekseam_puthex(unsigned v);

TInt InitExtension_locmedia();
TInt InitExtension_medint();
DLogicalDevice* CreateLogicalDevice_locmedia();
DPhysicalDevice* CreatePhysicalDevice_medint();

static void Report(const char* aWhat, TInt aResult)
	{
	ekseam_puts(aWhat);
	ekseam_puts(" r=");
	ekseam_puthex((unsigned)aResult);		// ends the line itself
	}

// drive C:'s first contents (kernel/mkcdrive.py, linked by link_ekern.sh): a FAT16 image of ums_cdrive_size bytes,
// of which only the first ums_cdrive_head_size are not zero (the boot sector, the FATs, the root, the font)
extern "C" const TUint32 ums_cdrive_size;
extern "C" const TUint32 ums_cdrive_head_size;
extern "C" const TUint8 ums_cdrive_head[];

// Fill the RAM drive with that image (the RAM drive chunk exists: K::InitNvRam). estart.txt mounts C: without
// formatting it at a cold start, so the font stays.
static TInt FillRamDrive()
	{
	NKern::ThreadEnterCS();
	TInternalRamDrive::Wait();
	TInt r = TInternalRamDrive::Adjust((TInt)ums_cdrive_size);
	if (r == KErrNone)
		{
		// the RAM drive's domain is closed except between Unlock and Lock (as iram.cpp does); without this the
		// first write faulted (DFSR 0x81B: domain fault, page, write; DFAR = Base() = A0000000)
		TInternalRamDrive::Unlock();
		TUint8* base = (TUint8*)TInternalRamDrive::Base();
		memclr(base, ums_cdrive_size);
		memcpy(base, ums_cdrive_head, ums_cdrive_head_size);
		TInternalRamDrive::Lock();
		r = TInternalRamDrive::Size();
		}
	TInternalRamDrive::Signal();
	NKern::ThreadLeaveCS();
	return r;
	}

extern "C" void ekseam_load_media_drivers()
	{
	Report("[med] RAM drive filled, size", FillRamDrive());
	Report("[med] locmedia init", InitExtension_locmedia());

	DLogicalDevice* ld = CreateLogicalDevice_locmedia();
	Report("[med] LDD LocDrv", ld ? Kern::InstallLogicalDevice(ld) : KErrNoMemory);

	DPhysicalDevice* pd = CreatePhysicalDevice_medint();
	Report("[med] PDD Media.IRam", pd ? Kern::InstallPhysicalDevice(pd) : KErrNoMemory);

	Report("[med] IRam drive 0", InitExtension_medint());
	}
