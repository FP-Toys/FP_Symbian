// memdisk.cpp -- drive C: of the ums9117 board: a fixed-size disk in RAM, as a plain block device.
//
// FP_Symbian (2026). EPL-1.0. A copy of the 2010 kernel's drivers/medint/iram.cpp (Nokia, EPL-1.0), with the
// capabilities of Syborg's mednvmemory (syborg_mednvmemory.cpp Caps, Nokia, EPL-1.0). Changes, marked "ums9117:":
//   - the media says EMediaHardDisk, not EMediaRam, and is not of variable size. With EMediaRam the FAT file
//     system (sfat) takes its RAM-drive path (CRamFatTable): an indirection table where the second FAT would be,
//     clusters placed through it, the drive growing and shrinking with the files. A plain FAT16 image (Phorepoc's
//     tools/mkfat.py, the same layout as Syborg's C: image) then reads as corrupt (KErrCorrupt on opening
//     C:\Resource\Fonts). As a hard disk, sfat uses the ordinary FAT, as on Syborg.
//   - no Enlarge/Reduce: the size is what the media glue set (kernel/ekern_media_glue.cpp fills it at boot from
//     the image with the bitmap font).
// The storage is still the kernel's RAM drive chunk (TInternalRamDrive: Base, Size, Wait/Signal, Unlock), so the
// memory model keeps managing it.

#include "locmedia.h"
#include "platform.h"
#include "variantmediadef.h"

_LIT(KPddName, "Media.IRam");

const TInt KSectorSize = 512;

class DPhysicalDeviceMediaIRam : public DPhysicalDevice
	{
public:
	DPhysicalDeviceMediaIRam();
	virtual TInt Install();
	virtual void GetCaps(TDes8& aDes) const;
	virtual TInt Create(DBase*& aChannel, TInt aMediaId, const TDesC8* anInfo, const TVersion& aVer);
	virtual TInt Validate(TInt aDeviceType, const TDesC8* anInfo, const TVersion& aVer);
	virtual TInt Info(TInt aFunction, TAny* a1);
	};

class DMediaDriverIRam : public DMediaDriver
	{
public:
	DMediaDriverIRam(TInt aMediaId);
public:
	virtual TInt Request(TLocDrvRequest& aRequest);
	virtual void Disconnect(DLocalDrive* aLocalDrive, TThreadMessage* aMsg);
	virtual TInt PartitionInfo(TPartitionInfo &anInfo);
	virtual void NotifyPowerDown();
	virtual void NotifyEmergencyPowerDown();
public:
	TInt DoCreate(TInt aMediaId);
	TInt Caps(TLocDrvRequest& aRequest);
	TInt Read(TLocDrvRequest& aRequest);
	TInt Write(TLocDrvRequest& aRequest);
	TInt Format(TLocDrvRequest& aRequest);
	};

DPhysicalDeviceMediaIRam::DPhysicalDeviceMediaIRam()
	{
	iUnitsMask=0x1;
	iVersion=TVersion(KMediaDriverInterfaceMajorVersion,KMediaDriverInterfaceMinorVersion,KMediaDriverInterfaceBuildVersion);
	}

TInt DPhysicalDeviceMediaIRam::Install()
	{
	return SetName(&KPddName);
	}

void DPhysicalDeviceMediaIRam::GetCaps(TDes8& /*aDes*/) const
	{
	}

TInt DPhysicalDeviceMediaIRam::Create(DBase*& aChannel, TInt aMediaId, const TDesC8* /* anInfo */,const TVersion &aVer)
	{
	if (!Kern::QueryVersionSupported(iVersion,aVer))
		return KErrNotSupported;
	TInt r=KErrNoMemory;
	DMediaDriverIRam* pD=new DMediaDriverIRam(aMediaId);
	aChannel=pD;
	if (pD)
		r=pD->DoCreate(aMediaId);
	TInternalRamDrive::Unlock();		// the RAM drive's domain stays open for this driver (as in iram.cpp)
	return r;
	}

TInt DPhysicalDeviceMediaIRam::Validate(TInt aDeviceType, const TDesC8* /*anInfo*/, const TVersion& aVer)
	{
	if (!Kern::QueryVersionSupported(iVersion,aVer))
		return KErrNotSupported;
	if (aDeviceType!=MEDIA_DEVICE_IRAM)
		return KErrNotSupported;
	return KErrNone;
	}

TInt DPhysicalDeviceMediaIRam::Info(TInt aFunction, TAny*)
	{
	if (aFunction==EPriority)
		return KMediaDriverPriorityNormal;
	return KErrNotSupported;
	}

DMediaDriverIRam::DMediaDriverIRam(TInt aMediaId)
	:	DMediaDriver(aMediaId)
	{}

TInt DMediaDriverIRam::DoCreate(TInt /*aMediaId*/)
	{
	TInt size=TInternalRamDrive::Size();
	if (size<=0)
		return KErrGeneral;		// ums9117: the media glue did not fill the RAM drive
	SetTotalSizeInBytes(size);
	return(KErrNone);
	}

TInt DMediaDriverIRam::Request(TLocDrvRequest& m)
	{
	TInt request=m.Id();
	TInt r=KErrNotSupported;
	NKern::ThreadEnterCS();
	TInternalRamDrive::Wait();
	switch (request)
		{
		case DLocalDrive::ECaps:
			r=Caps(m);
			break;
		case DLocalDrive::ERead:
			r=Read(m);
			break;
		case DLocalDrive::EWrite:
			r=Write(m);
			break;
		case DLocalDrive::EFormat:
			r=Format(m);
			break;
		default:				// ums9117: no EEnlarge/EReduce, the size is fixed
			r=KErrNotSupported;
			break;
		}
	TInternalRamDrive::Signal();
	NKern::ThreadLeaveCS();
	return r;
	}

void DMediaDriverIRam::Disconnect(DLocalDrive* /*aLocalDrive*/, TThreadMessage*)
	{
	}

void DMediaDriverIRam::NotifyPowerDown()
	{
	}

void DMediaDriverIRam::NotifyEmergencyPowerDown()
	{
	}

// ums9117: a fixed hard disk, as Syborg's mednvmemory says
TInt DMediaDriverIRam::Caps(TLocDrvRequest& m)
	{
	TLocalDriveCapsV6& caps=*(TLocalDriveCapsV6*)m.RemoteDes();
	caps.iType=EMediaHardDisk;
	caps.iConnectionBusType=EConnectionBusInternal;
	caps.iDriveAtt=KDriveAttLocal|KDriveAttInternal;
	caps.iMediaAtt=KMediaAttFormattable;
	caps.iFileSystemId=KDriveFileSysFAT;
	caps.iPartitionType=KPartitionTypeFAT16;
	caps.iSize=m.Drive()->iPartitionLen;
	caps.iHiddenSectors=0;
	caps.iEraseBlockSize=KSectorSize;
	caps.iBlockSize=KSectorSize;
	caps.iMaxBytesPerFormat=KSectorSize;
	SetTotalSizeInBytes(caps);
	return KErrNone;
	}

TInt DMediaDriverIRam::Read(TLocDrvRequest& m)
	{
	Int64 pos=m.Pos();
	Int64 length=m.Length();
	if (length<0 || pos<0 || (pos+length)>KMaxTInt)
		return KErrGeneral;
	TInt p=(TInt)pos;
	TInt l=(TInt)length;
	if (p+l>TInternalRamDrive::Size())
		return KErrGeneral;
	TPtrC8 des((TUint8*)TInternalRamDrive::Base()+p,l);
	TInt r=m.WriteRemote(&des,0);
	return r;
	}

TInt DMediaDriverIRam::Write(TLocDrvRequest& m)
	{
	Int64 pos=m.Pos();
	Int64 length=m.Length();
	if (length<0 || pos<0 || (pos+length)>KMaxTInt)
		return KErrGeneral;
	TInt p=(TInt)pos;
	TInt l=(TInt)length;
	if (p+l>TInternalRamDrive::Size())
		return KErrGeneral;
	TPtr8 des((TUint8*)TInternalRamDrive::Base()+p,l,l);
	TInt r=m.ReadRemote(&des,0);
	return r;
	}

TInt DMediaDriverIRam::Format(TLocDrvRequest& m)
	{
	Int64 pos=m.Pos();
	Int64 length=m.Length();
	if (length<0 || pos<0 || (pos+length)>KMaxTInt)
		return KErrGeneral;
	TInt p=(TInt)pos;
	TInt l=(TInt)length;
	if (p+l>TInternalRamDrive::Size())
		return KErrGeneral;
	memclr((TUint8*)TInternalRamDrive::Base()+p, l);
	return KErrNone;
	}

TInt DMediaDriverIRam::PartitionInfo(TPartitionInfo& anInfo)
	{
	anInfo.iPartitionCount=1;
	anInfo.iEntry[0].iPartitionBaseAddr=0;
	anInfo.iEntry[0].iPartitionLen=anInfo.iMediaSizeInBytes=TotalSizeInBytes();
	anInfo.iEntry[0].iPartitionType=KPartitionTypeFAT16;
	return KErrNone;
	}

DECLARE_EXTENSION_PDD()
	{
	return new DPhysicalDeviceMediaIRam;
	}

static const TInt IRamDriveNumbers[IRAM_DRIVECOUNT]={IRAM_DRIVELIST};
_LIT(KIRamDriveName,IRAM_DRIVENAME);

DECLARE_STANDARD_EXTENSION()
	{
	TInt r=KErrNoMemory;
	DPrimaryMediaBase* pM=new DPrimaryMediaBase;
	if (pM)
		{
		r=LocDrv::RegisterMediaDevice(MEDIA_DEVICE_IRAM,IRAM_DRIVECOUNT,&IRamDriveNumbers[0],pM,IRAM_NUMMEDIA,KIRamDriveName);
		}
	return r;
	}
