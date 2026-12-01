// sdcard.cpp -- the Nokia 215's memory card (SD/SDHC) as local drive 1, which the board's estart.txt mounts as E:.
//
// FP_Symbian (2026). EPL-1.0. The card access follows FPDoom ums9117/sdio.c (sdio_init, sdcard_init, sdio_read_block,
// sdio_write_block; Ilya Kurdyukov, public domain): the SDIO0 controller at 0x20300000, its clock gates and resets
// (0x20E01000), its base clock select (0x2150006C), its pins (0x402A0120, 0x402A0520) and the PMIC's SD power (ADI
// 0x40608D00, 0x40608D0C); one 512-byte block per command (CMD17/CMD24), with the controller's ADMA from a buffer in
// physically contiguous, uncached RAM. The media driver around it is the shape of the board's memdisk.cpp (Syborg's
// mednvmemory, Nokia, EPL-1.0).
//
// Polled, as FPDoom: a request waits for its command in the drive thread (a few hundred microseconds a block). The
// card is set up when the drive is first opened (DoCreate); without a card (ACMD41 times out) the drive is "not
// ready" and the file browser shows nothing for E:. A card swapped while running is not seen.
// The media driver is created even when the card is not there (2026-11-30, the phone: DoCreate failing made the file
// server's TBusLocalDrive::Connect fail at start, Fserv fault 7 EInitConnectLocalDrive, and the kernel stopped):
// every request then answers KErrNotReady, as a removable drive without a medium does.
// Partitions: the MBR's first FAT partition, or the whole card when sector 0 is a FAT boot sector itself.
// Run on the phone 2026-11-30 (a 32 GB card, FAT32). C: in a file on the card (\FPSYM\C.IMG, local drive 0, below):
// written 2026-11-30, its FAT reader tried on the computer (tools/sdfat-test), not run on the phone yet.
#include "locmedia.h"
#include "platform.h"
#include "variantmediadef.h"
#include "ums9117_priv.h"

_LIT(KSdPddName, "Media.Sd");

extern "C" void ekseam_puts(const char* s);
extern "C" void ekseam_puthex(unsigned v);

// --- the hardware (FPDoom ums9117/sdio.c) ---
const TUint KSdioLin      = KHwLinBaseAp + 0x00300000;		// phys 20300000: SDIO0
const TUint KAhbLin       = KHwLinBaseAp + 0x00E00000;		// phys 20E00000: AHB enables and resets
const TUint KPinLin       = KHwLinBaseAon + 0x002A0000;		// phys 402A0000: pin control
const TPhysAddr KClkSelPhys = 0x21500000;					// +0x6C: the SDIO base clock select (not in the
															// bootstrap's mappings: mapped here)
const TUint KSdioBaseFreq = 26000000;

enum		// SDIO0 registers (FPDoom sdio_base_t)
	{
	ESdBlkCnt = 0x00, ESdBlkSize = 0x04, ESdArg = 0x08, ESdTrMode = 0x0C, ESdResp = 0x10,
	ESdState = 0x24, ESdCtrl1 = 0x28, ESdClkCtrl = 0x2C, ESdIntSt = 0x30, ESdIntEn = 0x34, ESdIntSig = 0x38,
	ESdCtrl2 = 0x3C, ESdAdmaLo = 0x58, ESdAdmaHi = 0x5C
	};

enum
	{
	ECmdData = 1 << 21, ECmdIndChk = 1 << 20, ECmdCrcChk = 1 << 19, ESubCmd = 1 << 18,
	EResp0 = 0 << 16, EResp136 = 1 << 16, EResp48 = 2 << 16, EResp48Busy = 3 << 16,
	ECmdRead = 1 << 4, ECmdDma = 1 << 0,
	EIntRespErr = 1 << 27, EIntDataEnd = 1 << 22, EIntDataCrc = 1 << 21, EIntDataTimeout = 1 << 20,
	EIntCmdIndex = 1 << 19, EIntCmdEnd = 1 << 18, EIntCmdCrc = 1 << 17, EIntCmdTimeout = 1 << 16, EIntErr = 1 << 15,
	EIntDma = 1 << 3, EIntTrComplete = 1 << 1, EIntCmdComplete = 1 << 0
	};

const TUint32 KIntCommon = EIntCmdComplete | EIntRespErr | EIntCmdIndex | EIntCmdEnd | EIntCmdCrc | EIntCmdTimeout;
const TUint32 KIntCmd2 = EIntCmdComplete | EIntRespErr | EIntCmdEnd | EIntCmdCrc | EIntCmdTimeout;
const TUint32 KIntAcmd41 = EIntCmdComplete | EIntRespErr | EIntCmdEnd | EIntCmdTimeout;
const TUint32 KIntData = KIntCmd2 | EIntDataEnd | EIntDataCrc | EIntDataTimeout | EIntTrComplete | EIntDma;

static inline TUint32 Cmd(TUint aIndex, TUint32 aResp)	{ return aIndex << 24 | aResp; }

static inline volatile TUint32& Sd(TUint aReg)	{ return Reg32(KSdioLin + aReg); }

// the card's start, step by step, in the log ("[sd] <what> <value>"): which command a card does not answer
// (2026-11-30: on the phone, "card init ffffffee" with a card in, and no more said)
static void SdLog(const char* aWhat, TUint aValue)
	{
	ekseam_puts("[sd] ");
	ekseam_puts(aWhat);
	ekseam_puts(" ");
	ekseam_puthex(aValue);
	}

static TUint32 NowMs()
	{
	return Reg32(KHwLinSysCnt + 0x0C);		// 1 kHz (keypad.cpp)
	}

static void WaitMs(TUint aMs)
	{
	const TUint32 t0 = NowMs();
	while (NowMs() - t0 < aMs) {}
	}

static TUint AdiRead(TUint32 aAddr)		// keypad.cpp
	{
	Reg32(KHwLinAdi + KAdiReadAddr) = aAddr;
	TInt32 a;
	TInt n = 100000;
	while ((a = (TInt32)Reg32(KHwLinAdi + KAdiReadData)) < 0 && --n) {}
	return (TUint)a & 0xFFFF;
	}

static void AdiWrite(TUint32 aAddr, TUint aValue)	// FPDoom adi_write: wait for the write FIFO, then the register
	{
	const TUint32 t0 = NowMs();
	while ((Reg32(KHwLinAdi + 0x30) & 0x800) && NowMs() - t0 < 3) {}
	Reg32(KHwLinBaseAon + (aAddr - 0x40000000)) = aValue;
	}

class DSdCard
	{
public:
	TInt Init();			// controller and card -> KErrNone, or KErrNotReady (no card)
	TInt ReadBlock(TUint32 aBlock, TUint8* aOut);
	TInt WriteBlock(TUint32 aBlock, const TUint8* aIn);
	TUint32 Blocks() const	{ return iBlocks; }
private:
	TUint32 Command(TUint32 aTr, TUint32 aArg, TUint32 aInt, TBool aData, TUint32* aResp);
	void ResetLines();
	void ClockOn();
	void ClockOff();
	void Freq(TUint aHz);
	TInt Buffer();
private:
	DPlatChunkHw* iClkChunk;
	DPlatChunkHw* iBufChunk;
	TPhysAddr iBufPhys;
	TUint8* iBuf;			// 512 bytes, uncached, physically contiguous (the ADMA reads and writes it)
	TUint iShift;			// 9: a byte-addressed (standard capacity) card, 0: a block-addressed (SDHC) one
	TUint32 iBlocks;
public:
	TBool iCanSleep;		// set once the card is up: the waits then sleep (not during the start's probe)
	};

TInt DSdCard::Buffer()
	{
	TInt r = Epoc::AllocPhysicalRam(Kern::RoundToPageSize(512), iBufPhys);
	if (r != KErrNone)
		return r;
	r = DPlatChunkHw::New(iBufChunk, iBufPhys, Kern::RoundToPageSize(512), EMapAttrSupRw | EMapAttrFullyBlocking);
	if (r != KErrNone)
		return r;
	iBuf = (TUint8*)iBufChunk->LinearAddress();
	return KErrNone;
	}

void DSdCard::ClockOn()
	{
	Sd(ESdClkCtrl) |= 1;						// internal clock
	TInt n = 1000000;
	while (!(Sd(ESdClkCtrl) & 2) && --n) {}		// stable
	Sd(ESdClkCtrl) |= 4;						// SD clock
	}

void DSdCard::ClockOff()
	{
	Sd(ESdClkCtrl) &= ~4;
	Sd(ESdClkCtrl) &= ~1;
	}

void DSdCard::Freq(TUint aHz)
	{
	TUint j = (KSdioBaseFreq - 1) / aHz;
	if (j > 0x3FF)
		j = 0x3FF;
	ClockOff();
	Sd(ESdClkCtrl) = (Sd(ESdClkCtrl) & ~0xFFC0) | (j & 0xFF) << 8 | (j >> 8) << 6;
	ClockOn();
	}

// one command; with aData, one 512-byte block through iBuf -> the interrupt status
TUint32 DSdCard::Command(TUint32 aTr, TUint32 aArg, TUint32 aInt, TBool aData, TUint32* aResp)
	{
	if (!(aTr & ECmdData))
		aTr |= ESubCmd;
	Sd(ESdIntEn) = 0;
	Sd(ESdIntSt) = ~0u;
	Sd(ESdIntEn) = aInt;
	if (aData)
		{
		Sd(ESdBlkSize) = 512;
		Sd(ESdBlkCnt) = 1;
		Sd(ESdAdmaLo) = iBufPhys;
		Sd(ESdAdmaHi) = 0;
		}
	Sd(ESdArg) = aArg;
	Sd(ESdTrMode) = aTr;
	const TUint32 done = aData ? (EIntTrComplete | EIntErr) : (EIntCmdComplete | EIntErr);
	TUint32 st;
	const TUint32 t0 = NowMs();
	while (!((st = Sd(ESdIntSt)) & done))
		{
		const TUint32 ms = NowMs() - t0;
		if (ms > 1000)
			return EIntErr | EIntCmdTimeout;
		// past the first millisecond (a block read is a few hundred microseconds; a write waits for the card to
		// program it): the CPU to the other threads, a tick at a time. The drive threads of the file server run
		// above the UI's, and spinning here froze the phone while a package was installed (2026-11-30)
		if (ms >= 1 && iCanSleep)
			NKern::Sleep(1);
		}
	if (!(st & EIntErr) && aResp)
		{
		for (TInt i = 0; i < 4; ++i)
			aResp[i] = Sd(ESdResp + 4 * i);
		}
	return st;
	}

TInt DSdCard::Init()
	{
	TInt r = DPlatChunkHw::New(iClkChunk, KClkSelPhys, 0x1000, EMapAttrSupRw | EMapAttrFullyBlocking);
	if (r == KErrNone)
		r = Buffer();
	if (r != KErrNone)
		return r;
	// sdio_init: enable, reset, pins, power, base clock, controller reset, 400 kHz, data timeout, no CMD23
	Reg32(KAhbLin + 0x1000) = 0x80;
	Reg32(KAhbLin + 0x1004) = 0x800;
	WaitMs(1);
	Reg32(KAhbLin + 0x2004) = 0x800;
	for (TUint i = 0; i < 6 * 4; i += 4)
		Reg32(KPinLin + 0x120 + i) = 0;
	TUint i;
	for (i = 0; i < 5 * 4; i += 4)
		Reg32(KPinLin + 0x520 + i) = 0x100080;
	Reg32(KPinLin + 0x520 + i) = 0x180000;
	AdiWrite(0x40608D00, AdiRead(0x40608D00) & ~1);		// SD core power on
	AdiWrite(0x40608D0C, AdiRead(0x40608D0C) & ~1);		// SD I/O power on
	volatile TUint32& clkSel = *(volatile TUint32*)(iClkChunk->LinearAddress() + 0x6C);
	clkSel = (clkSel & ~7) | 1;							// 26 MHz base
	Sd(ESdClkCtrl) |= 1 << 24;							// software reset
	TInt n = 1000000;
	while ((Sd(ESdClkCtrl) & (1 << 24)) && --n) {}
	Freq(400000);
	Sd(ESdClkCtrl) = (Sd(ESdClkCtrl) & ~(15 << 16)) | 8 << 16;
	Sd(ESdCtrl2) &= ~(1u << 27);
	SdLog("pwr core", AdiRead(0x40608D00));
	SdLog("pwr io", AdiRead(0x40608D0C));
	SdLog("ldo core", AdiRead(0x40608D04));
	SdLog("ldo io", AdiRead(0x40608D10));
	SdLog("clksel", clkSel);
	SdLog("clk", Sd(ESdClkCtrl));
	SdLog("state", Sd(ESdState));		// bit 16: a card in, 18: the card detect pin, 20..24: DAT0..3, CMD

	// sdcard_init
	TUint32 resp[4];
	SdLog("cmd0", Command(Cmd(0, EResp0), 0, EIntCmdComplete, EFalse, NULL));
	TUint ver = 0;
	TUint32 t0 = NowMs();
	for (;;)
		{
		const TUint32 st = Command(Cmd(8, EResp48) | ECmdIndChk | ECmdCrcChk, 0x1AA, KIntCommon, EFalse, resp);
		SdLog("cmd8", st);
		if (st & EIntCmdTimeout)
			{
			if (NowMs() - t0 > 500)
				break;
			WaitMs(20);
			}
		else if ((st & EIntCmdComplete) && resp[0] == 0x1AA)
			{
			ver = 1;
			break;
			}
		else
			{
			SdLog("cmd8 resp", resp[0]);
			return KErrNotReady;
			}
		}
	SdLog("sd ver", ver);
	t0 = NowMs();
	TUint tries = 0;
	TBool ready = EFalse;
	for (;;)
		{
		TUint32 st = Command(Cmd(55, EResp48) | ECmdIndChk | ECmdCrcChk, 0, KIntCommon, EFalse, NULL);
		if (tries == 0)
			SdLog("cmd55", st);
		if (st & EIntCmdComplete)
			st = Command(Cmd(41, EResp48), 0xFF8000 | ver << 30, KIntAcmd41, EFalse, resp);
		if (tries++ == 0)
			{
			SdLog("acmd41", st);
			SdLog("acmd41 resp", resp[0]);
			}
		TUint delay = 500;		// a timeout: usually no card
		if (!(st & EIntCmdTimeout))
			{
			if (!(st & EIntCmdComplete))
				break;
			if ((TInt32)resp[0] < 0)
				{
				ready = ETrue;
				break;
				}
			delay = 5000;		// some cards take more than half a second
			}
		if (NowMs() - t0 > delay)
			break;
		WaitMs(20);
		}
	SdLog("acmd41 tries", tries);
	SdLog("acmd41 last", resp[0]);
	if (!ready)
		return KErrNotReady;
	iShift = (ver == 1 && (resp[0] >> 30 & 1)) ? 0 : 9;		// CCS: block addressed
	{
	const TUint32 s = Command(Cmd(2, EResp136) | ECmdCrcChk, 0, KIntCmd2, EFalse, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd2 failed", s);
		return KErrNotReady;
		}
	}
	{
	const TUint32 s = Command(Cmd(3, EResp48) | ECmdIndChk | ECmdCrcChk, 0, KIntCommon, EFalse, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd3 failed", s);
		return KErrNotReady;
		}
	}
	const TUint32 rca = resp[0] & 0xFFFF0000;
	{
	const TUint32 s = Command(Cmd(9, EResp136) | ECmdCrcChk, rca, KIntCmd2, EFalse, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd9 failed", s);
		return KErrNotReady;
		}
	}
	// the size, from the CSD (the controller gives bits 8..135 in resp[0..3])
	if ((resp[3] >> 22 & 3) == 1)		// CSD 2.0: C_SIZE = bits 48..69 -> (C_SIZE + 1) * 512 KB
		iBlocks = ((resp[1] >> 8 & 0x3FFFFF) + 1) * 1024;
	else								// CSD 1.0
		{
		const TUint cSize = (resp[2] & 0x3) << 10 | resp[1] >> 22;
		const TUint mult = resp[1] >> 7 & 7;
		const TUint readBl = resp[2] >> 8 & 15;
		iBlocks = ((cSize + 1) << (mult + 2)) << readBl >> 9;
		}
	Freq(25000000);
	{
	const TUint32 s = Command(Cmd(7, EResp48Busy) | ECmdIndChk | ECmdCrcChk, rca, KIntCommon, EFalse, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd7 failed", s);
		return KErrNotReady;
		}
	}
	TUint32 st = Command(Cmd(55, EResp48) | ECmdIndChk | ECmdCrcChk, rca, KIntCommon, EFalse, NULL);
	if (st & EIntCmdComplete)
		st = Command(Cmd(6, EResp48) | ECmdIndChk | ECmdCrcChk, 2, KIntCommon, EFalse, resp);
	if (st & EIntCmdComplete)
		Sd(ESdCtrl1) = (Sd(ESdCtrl1) & ~0x22) | 2;		// 4-bit bus
	{
	const TUint32 s = Command(Cmd(16, EResp48) | ECmdIndChk | ECmdCrcChk, 512, KIntCommon, EFalse, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd16 failed", s);
		return KErrNotReady;
		}
	}
	ekseam_puts("[sd] card blocks ");
	ekseam_puthex(iBlocks);
	return KErrNone;
	}

// after an error the controller's command and data lines stay in error until they are reset (SDHCI's software
// reset for CMD and DAT, bits 25 and 26 of the clock control word); without it every later command failed too
void DSdCard::ResetLines()
	{
	Sd(ESdClkCtrl) |= (1 << 25) | (1 << 26);
	TInt n = 100000;
	while ((Sd(ESdClkCtrl) & ((1 << 25) | (1 << 26))) && --n) {}
	Sd(ESdIntSt) = ~0u;
	}

// a block, tried KTries times; a failure is said in the log ("[sd] read error" with the block and the status), so
// that a "corrupt" file or "data is corrupt" in a program can be told from the card's own errors (2026-11-30)
const TInt KTries = 3;

TInt DSdCard::ReadBlock(TUint32 aBlock, TUint8* aOut)
	{
	for (TInt i = 0; i < KTries; ++i)
		{
		const TUint32 st = Command(Cmd(17, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdRead | ECmdData,
				aBlock << iShift, KIntData, ETrue, NULL);
		if ((st & EIntCmdComplete) && !(st & EIntErr))
			{
			memcpy(aOut, iBuf, 512);
			if (i)
				SdLog("read ok on try", i + 1);
			return KErrNone;
			}
		SdLog("read error, block", aBlock);
		SdLog("  status", st);
		ResetLines();
		}
	return KErrCorrupt;
	}

TInt DSdCard::WriteBlock(TUint32 aBlock, const TUint8* aIn)
	{
	for (TInt i = 0; i < KTries; ++i)
		{
		memcpy(iBuf, aIn, 512);
		const TUint32 st = Command(Cmd(24, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdData,
				aBlock << iShift, KIntData & ~EIntDataEnd, ETrue, NULL);
		if ((st & EIntCmdComplete) && !(st & EIntErr))
			{
			if (i)
				SdLog("write ok on try", i + 1);
			return KErrNone;
			}
		SdLog("write error, block", aBlock);
		SdLog("  status", st);
		ResetLines();
		}
	return KErrCorrupt;
	}

// --- the one card, shared ---
// E: (the card's file system) and, when the card has the image, C: (sdcard.cpp's DMediaDriverSdImage) use one
// controller. Their requests come from two file server drive threads, so each holds the lock while it talks to the
// card. The card is set up once: at start when the media glue looks for the C: image, else when E: is first opened.
static DSdCard TheCard;
static DMutex* TheCardLock;
static TBool TheCardTried;
static TInt TheCardResult;
_LIT(KSdLockName, "FpSdCard");

static TInt CardShared()
	{
	return TheCardLock ? KErrNone : Kern::MutexCreate(TheCardLock, KSdLockName, KMutexOrdGeneral0);
	}

static void CardLock()
	{
	NKern::ThreadEnterCS();
	Kern::MutexWait(*TheCardLock);
	}

static void CardUnlock()
	{
	Kern::MutexSignal(*TheCardLock);
	NKern::ThreadLeaveCS();
	}

// with the lock held
static TInt CardInit()
	{
	if (!TheCardTried)
		{
		TheCardTried = ETrue;
		TheCardResult = TheCard.Init();
		ekseam_puts("[sd] card init ");
		ekseam_puthex((TUint)TheCardResult);	// 0: a card; ffffffee (KErrNotReady): none, or it did not answer
		}
	return TheCardResult;
	}

// --- drive C: in a file on the card ---
// Why (2026-11-30, the user: installing to C: as the packages say, so that programs like Quickoffice, which look
// for their data on C:, work): the Nokia 215's C: is a 4 MB RAM drive that every start empties. When the card has
// \FPSYM\C.IMG (made by the "Memory" application: a FAT16 image with the bitmap font), C: is that file instead: the
// media glue (kernel/ekern_media_glue.cpp) finds it at start, before the file server, and registers local drive 0 on
// it. The file's clusters are mapped once (the image never changes size), and C:'s sectors are read and written in
// place on the card. E:'s FAT file system never touches those clusters: they are a file's data.
const TInt KSdImageDevice = EFixedMedia5;		// not one of d32locd.h's MEDIA_DEVICE_*: no other driver takes it
const TUint32 KMinImageBytes = 1 << 20;

struct TCardImage
	{
	TUint32* iClusterLba;	// the card sector of each cluster's first sector
	TUint32 iClusters;
	TUint32 iSpc;			// sectors a cluster
	Int64 iSize;			// bytes (the file's size, whole sectors)
	};
static TCardImage TheImage;

static inline TUint32 Le16(const TUint8* p)	{ return p[0] | p[1] << 8; }
static inline TUint32 Le32(const TUint8* p)	{ return p[0] | p[1] << 8 | p[2] << 16 | (TUint32)p[3] << 24; }

// the card's FAT file system (FAT16 or FAT32; the MBR's first FAT partition, or the whole card), read-only
class TCardFat
	{
public:
	TInt Mount();
	// aName: 11 characters, as in a directory entry ("FPSYM      ", "C       IMG"); aDir: 0, the root
	TInt Find(TUint32 aDir, const char* aName, TUint32& aCluster, TUint32& aSize, TBool& aIsDir);
	TUint32 Next(TUint32 aCluster);
	TBool IsEnd(TUint32 aCluster) const	{ return aCluster < 2 || aCluster >= (iFat32 ? 0x0FFFFFF8u : 0xFFF8u); }
	TUint32 Lba(TUint32 aCluster) const	{ return iData + (aCluster - 2) * iSpc; }
	TUint32 Spc() const					{ return iSpc; }
private:
	TInt Read(TUint32 aLba);
	TInt Entries(TUint32 aLba, const char* aName, TUint32& aCluster, TUint32& aSize, TBool& aIsDir);
	TUint8 iSec[512];
	TUint32 iSecLba;		// the sector in iSec (~0: none)
	TUint32 iFat, iData, iSpc, iRoot, iRootSectors, iClusters;
	TBool iFat32;
	};

TInt TCardFat::Read(TUint32 aLba)
	{
	if (aLba == iSecLba)
		return KErrNone;
	iSecLba = ~0u;
	const TInt r = TheCard.ReadBlock(aLba, iSec);
	if (r == KErrNone)
		iSecLba = aLba;
	return r;
	}

TInt TCardFat::Mount()
	{
	iSecLba = ~0u;
	TInt r = Read(0);
	if (r != KErrNone)
		return r;
	if (iSec[510] != 0x55 || iSec[511] != 0xAA)
		return KErrCorrupt;
	TUint32 base = 0;
	if (iSec[0] != 0xEB && iSec[0] != 0xE9)		// an MBR: its first FAT partition
		{
		for (TInt i = 0; i < 4 && !base; ++i)
			{
			const TUint8* e = iSec + 0x1BE + 16 * i;
			const TUint8 type = e[4];
			if (type == 0x01 || type == 0x04 || type == 0x06 || type == 0x0B || type == 0x0C || type == 0x0E)
				base = Le32(e + 8);
			}
		if (!base || (r = Read(base)) != KErrNone)
			return base ? r : KErrNotFound;
		}
	if (Le16(iSec + 11) != 512 || !iSec[13] || !iSec[16])
		return KErrCorrupt;
	iSpc = iSec[13];
	const TUint32 reserved = Le16(iSec + 14), nfats = iSec[16], rootEnts = Le16(iSec + 17);
	const TUint32 fatSize = Le16(iSec + 22) ? Le16(iSec + 22) : Le32(iSec + 36);
	const TUint32 total = Le16(iSec + 19) ? Le16(iSec + 19) : Le32(iSec + 32);
	iFat32 = rootEnts == 0 && Le16(iSec + 22) == 0;
	iFat = base + reserved;
	iRootSectors = (rootEnts * 32 + 511) / 512;
	iData = iFat + nfats * fatSize + iRootSectors;
	iRoot = iFat32 ? Le32(iSec + 44) : iFat + nfats * fatSize;	// FAT32: a cluster; FAT16: a sector
	iClusters = (total - (iData - base)) / iSpc;
	ekseam_puts(iFat32 ? "[sd] card FAT32, clusters " : "[sd] card FAT16, clusters ");
	ekseam_puthex(iClusters);
	return KErrNone;
	}

TUint32 TCardFat::Next(TUint32 aCluster)
	{
	const TUint32 at = aCluster * (iFat32 ? 4 : 2);
	if (aCluster >= iClusters + 2 || Read(iFat + at / 512) != KErrNone)
		return 0;
	const TUint8* p = iSec + at % 512;
	return iFat32 ? Le32(p) & 0x0FFFFFFF : Le16(p);
	}

// one sector of directory entries: KErrNone (found), KErrNotFound (not here), KErrEof (the directory's end)
TInt TCardFat::Entries(TUint32 aLba, const char* aName, TUint32& aCluster, TUint32& aSize, TBool& aIsDir)
	{
	const TInt r = Read(aLba);
	if (r != KErrNone)
		return r;
	for (TInt i = 0; i < 512; i += 32)
		{
		const TUint8* e = iSec + i;
		if (!e[0])
			return KErrEof;
		if (e[0] == 0xE5 || e[11] == 0x0F || (e[11] & 0x08))		// deleted, a long name's part, the volume label
			continue;
		TInt k = 0;
		while (k < 11 && e[k] == (TUint8)aName[k])
			++k;
		if (k == 11)
			{
			aCluster = Le16(e + 26) | (iFat32 ? Le16(e + 20) << 16 : 0);
			aSize = Le32(e + 28);
			aIsDir = (e[11] & 0x10) != 0;
			return KErrNone;
			}
		}
	return KErrNotFound;
	}

TInt TCardFat::Find(TUint32 aDir, const char* aName, TUint32& aCluster, TUint32& aSize, TBool& aIsDir)
	{
	if (!aDir && !iFat32)		// FAT16's root: a run of sectors
		{
		for (TUint32 s = 0; s < iRootSectors; ++s)
			{
			const TInt r = Entries(iRoot + s, aName, aCluster, aSize, aIsDir);
			if (r != KErrNotFound)
				return r == KErrEof ? KErrNotFound : r;
			}
		return KErrNotFound;
		}
	TUint32 c = aDir ? aDir : iRoot;
	for (TInt guard = 0; !IsEnd(c) && guard < 65536; ++guard, c = Next(c))
		for (TUint32 s = 0; s < iSpc; ++s)
			{
			const TInt r = Entries(Lba(c) + s, aName, aCluster, aSize, aIsDir);
			if (r != KErrNotFound)
				return r == KErrEof ? KErrNotFound : r;
			}
	return KErrNotFound;
	}

// \FPSYM\C.IMG on the card -> TheImage (with the lock held, the card set up)
static TInt FindCardImage()
	{
	TCardFat* fat = new TCardFat;
	if (!fat)
		return KErrNoMemory;
	TUint32 dir, cluster, size;
	TBool isDir;
	TInt r = fat->Mount();
	if (r == KErrNone)
		r = fat->Find(0, "FPSYM      ", dir, size, isDir);
	if (r == KErrNone && !isDir)
		r = KErrNotFound;
	if (r == KErrNone)
		r = fat->Find(dir, "C       IMG", cluster, size, isDir);
	if (r == KErrNone && (isDir || size < KMinImageBytes))
		r = KErrNotFound;
	if (r == KErrNone)
		{
		const TUint32 clusterBytes = fat->Spc() * 512;
		const TUint32 n = (size + clusterBytes - 1) / clusterBytes;
		TUint32* map = (TUint32*)Kern::Alloc(n * sizeof(TUint32));
		if (!map)
			r = KErrNoMemory;
		TUint32 i = 0;
		for (; r == KErrNone && i < n && !fat->IsEnd(cluster); ++i, cluster = fat->Next(cluster))
			map[i] = fat->Lba(cluster);
		if (r == KErrNone && i < n)
			r = KErrCorrupt;		// the chain is shorter than the file
		if (r == KErrNone)
			{
			TheImage.iClusterLba = map;
			TheImage.iClusters = n;
			TheImage.iSpc = fat->Spc();
			TheImage.iSize = Int64(size) & ~Int64(511);
			ekseam_puts("[sd] C: image bytes ");
			ekseam_puthex(size);
			}
		else
			Kern::Free(map);
		}
	delete fat;
	return r;
	}

// a sector of C: -> its sector on the card
static inline TUint32 ImageLba(TUint32 aSector)
	{
	return TheImage.iClusterLba[aSector / TheImage.iSpc] + aSector % TheImage.iSpc;
	}

// a read or write of any byte range on the card (aImage: of C:'s image, through its map), whole blocks, a partial
// first or last one through aBlock; with the lock held
static TInt CardTransfer(TLocDrvRequest& m, TBool aWrite, TUint8* aBlock, TBool aImage)
	{
	Int64 pos = m.Pos();
	Int64 length = m.Length();
	if (pos < 0 || length < 0)
		return KErrArgument;
	if (aImage && pos + length > TheImage.iSize)
		return KErrEof;
	TInt done = 0;
	while (length > 0)
		{
		const TUint32 sector = (TUint32)(pos >> 9);
		const TUint32 block = aImage ? ImageLba(sector) : sector;
		const TInt offset = (TInt)(pos & 511);
		const TInt n = (TInt)Min<Int64>(512 - offset, length);
		TInt r;
		if (aWrite)
			{
			if (offset || n < 512)
				{
				r = TheCard.ReadBlock(block, aBlock);
				if (r != KErrNone)
					return r;
				}
			TPtr8 des(aBlock + offset, n, n);
			r = m.ReadRemote(&des, done);
			if (r == KErrNone)
				r = TheCard.WriteBlock(block, aBlock);
			}
		else
			{
			r = TheCard.ReadBlock(block, aBlock);
			if (r == KErrNone)
				{
				TPtrC8 des(aBlock + offset, n);
				r = m.WriteRemote(&des, done);
				}
			}
		if (r != KErrNone)
			return r;
		pos += n;
		length -= n;
		done += n;
		}
	return KErrNone;
	}

// --- the media driver ---
class DPhysicalDeviceMediaSd : public DPhysicalDevice
	{
public:
	DPhysicalDeviceMediaSd()
		{
		iUnitsMask = 0x2;
		iVersion = TVersion(KMediaDriverInterfaceMajorVersion, KMediaDriverInterfaceMinorVersion,
				KMediaDriverInterfaceBuildVersion);
		}
	virtual TInt Install()		{ return SetName(&KSdPddName); }
	virtual void GetCaps(TDes8& /*aDes*/) const {}
	virtual TInt Create(DBase*& aChannel, TInt aMediaId, const TDesC8* anInfo, const TVersion& aVer);
	virtual TInt Validate(TInt aDeviceType, const TDesC8* /*anInfo*/, const TVersion& aVer)
		{
		if (!Kern::QueryVersionSupported(iVersion, aVer))
			return KErrNotSupported;
		return aDeviceType == MEDIA_DEVICE_MMC ? KErrNone : KErrNotSupported;
		}
	virtual TInt Info(TInt aFunction, TAny*)
		{
		return aFunction == EPriority ? KMediaDriverPriorityNormal : KErrNotSupported;
		}
	};

class DMediaDriverSd : public DMediaDriver
	{
public:
	DMediaDriverSd(TInt aMediaId) : DMediaDriver(aMediaId) {}
	TInt DoCreate();
	virtual TInt Request(TLocDrvRequest& aRequest);
	virtual void Disconnect(DLocalDrive* /*aLocalDrive*/, TThreadMessage*) {}
	virtual void NotifyPowerDown() {}
	virtual void NotifyEmergencyPowerDown() {}
	virtual TInt PartitionInfo(TPartitionInfo& anInfo);
private:
	TInt Caps(TLocDrvRequest& m);
	TUint8 iBlock[512];
	TBool iReady;			// the card answered at DoCreate
	};

TInt DPhysicalDeviceMediaSd::Create(DBase*& aChannel, TInt aMediaId, const TDesC8* /*anInfo*/, const TVersion& aVer)
	{
	if (!Kern::QueryVersionSupported(iVersion, aVer))
		return KErrNotSupported;
	DMediaDriverSd* d = new DMediaDriverSd(aMediaId);
	aChannel = d;
	if (!d)
		return KErrNoMemory;
	const TInt r = d->DoCreate();
	ekseam_puts("[sd] driver ");
	ekseam_puthex((TUint)r);
	return r;
	}

TInt DMediaDriverSd::DoCreate()
	{
	TInt r = CardShared();
	if (r != KErrNone)
		return r;
	CardLock();
	r = CardInit();
	TheCard.iCanSleep = ETrue;		// the file server's drive thread from here on: its waits may sleep
	CardUnlock();
	iReady = r == KErrNone;
	if (iReady)
		SetTotalSizeInBytes(Int64(TheCard.Blocks()) * 512);
	return KErrNone;		// no card: still a driver, every request "not ready" (the file server needs it)
	}

TInt DMediaDriverSd::Request(TLocDrvRequest& m)
	{
	if (!iReady)
		return KErrNotReady;	// no card (or it did not answer): DoCreate
	switch (m.Id())
		{
	case DLocalDrive::ECaps:	return Caps(m);
	case DLocalDrive::ERead:
	case DLocalDrive::EWrite:
		{
		CardLock();
		const TInt r = CardTransfer(m, m.Id() == DLocalDrive::EWrite, iBlock, EFalse);
		CardUnlock();
		return r;
		}
	case DLocalDrive::EFormat:	return KErrNone;		// FAT formats by writing; nothing to erase first
	default:					return KErrNotSupported;
		}
	}

TInt DMediaDriverSd::Caps(TLocDrvRequest& m)
	{
	TLocalDriveCapsV6& caps = *(TLocalDriveCapsV6*)m.RemoteDes();
	caps.iType = EMediaHardDisk;
	caps.iConnectionBusType = EConnectionBusInternal;
	caps.iDriveAtt = KDriveAttLocal | KDriveAttRemovable;
	caps.iMediaAtt = KMediaAttFormattable;
	caps.iFileSystemId = KDriveFileSysFAT;
	caps.iPartitionType = m.Drive()->iPartitionType;
	caps.iSize = m.Drive()->iPartitionLen;
	caps.iHiddenSectors = 0;
	caps.iEraseBlockSize = 512;
	caps.iBlockSize = 512;
	caps.iMaxBytesPerFormat = 512;
	SetTotalSizeInBytes(caps);
	return KErrNone;
	}

TInt DMediaDriverSd::PartitionInfo(TPartitionInfo& anInfo)
	{
	if (!iReady)
		{
		// no card: one empty partition. The primary media has no DFC queue (as the RAM drive), so the file
		// server's Connect opens this driver at once and needs its partition information to succeed
		// (locmedia.cpp DPrimaryMediaBase::OpenMediaDriver; KErrNotReady here was Fserv fault 7 again). Every
		// request then answers KErrNotReady and the mount of E: fails quietly
		anInfo.iMediaSizeInBytes = 0;
		anInfo.iPartitionCount = 1;
		anInfo.iEntry[0].iPartitionBaseAddr = 0;
		anInfo.iEntry[0].iPartitionLen = 0;
		anInfo.iEntry[0].iPartitionType = KPartitionTypeFAT16;
		return KErrNone;
		}
	const Int64 size = TotalSizeInBytes();
	anInfo.iMediaSizeInBytes = size;
	anInfo.iPartitionCount = 1;
	anInfo.iEntry[0].iPartitionBaseAddr = 0;
	anInfo.iEntry[0].iPartitionLen = size;
	anInfo.iEntry[0].iPartitionType = KPartitionTypeFAT16;
	CardLock();
	const TInt rb = TheCard.ReadBlock(0, iBlock);
	CardUnlock();
	if (rb != KErrNone || iBlock[510] != 0x55 || iBlock[511] != 0xAA)
		return KErrNone;
	// a FAT boot sector at 0 (a jump instruction): the whole card; else an MBR: its first FAT partition
	if (iBlock[0] == 0xEB || iBlock[0] == 0xE9)
		return KErrNone;
	for (TInt i = 0; i < 4; ++i)
		{
		const TUint8* e = iBlock + 0x1BE + 16 * i;
		const TUint8 type = e[4];
		const TUint32 first = e[8] | e[9] << 8 | e[10] << 16 | (TUint32)e[11] << 24;
		const TUint32 count = e[12] | e[13] << 8 | e[14] << 16 | (TUint32)e[15] << 24;
		if (type && count)
			{
			anInfo.iEntry[0].iPartitionBaseAddr = Int64(first) * 512;
			anInfo.iEntry[0].iPartitionLen = Int64(count) * 512;
			anInfo.iEntry[0].iPartitionType = type;
			break;
			}
		}
	return KErrNone;
	}

// called by the media glue (kernel/ekern_media_glue.cpp), after locmedia
DPhysicalDevice* CreatePhysicalDevice_sdcard()
	{
	return new DPhysicalDeviceMediaSd;
	}

TInt InitExtension_sdcard()
	{
	static const TInt KDrives[1] = { 1 };		// local drive 1: E: (estart.txt)
	DPrimaryMediaBase* pM = new DPrimaryMediaBase;
	if (!pM)
		return KErrNoMemory;
	_LIT(KSdDriveName, "Sd");
	return LocDrv::RegisterMediaDevice(MEDIA_DEVICE_MMC, 1, &KDrives[0], pM, 1, KSdDriveName);
	}

// --- C: on the card: the image's media driver (local drive 0, when the card has \FPSYM\C.IMG) ---
_LIT(KSdImagePddName, "Media.SdImg");

class DPhysicalDeviceMediaSdImage : public DPhysicalDevice
	{
public:
	DPhysicalDeviceMediaSdImage()
		{
		iUnitsMask = 0x1;
		iVersion = TVersion(KMediaDriverInterfaceMajorVersion, KMediaDriverInterfaceMinorVersion,
				KMediaDriverInterfaceBuildVersion);
		}
	virtual TInt Install()		{ return SetName(&KSdImagePddName); }
	virtual void GetCaps(TDes8& /*aDes*/) const {}
	virtual TInt Create(DBase*& aChannel, TInt aMediaId, const TDesC8* anInfo, const TVersion& aVer);
	virtual TInt Validate(TInt aDeviceType, const TDesC8* /*anInfo*/, const TVersion& aVer)
		{
		if (!Kern::QueryVersionSupported(iVersion, aVer))
			return KErrNotSupported;
		return aDeviceType == KSdImageDevice ? KErrNone : KErrNotSupported;
		}
	virtual TInt Info(TInt aFunction, TAny*)
		{
		return aFunction == EPriority ? KMediaDriverPriorityNormal : KErrNotSupported;
		}
	};

class DMediaDriverSdImage : public DMediaDriver
	{
public:
	DMediaDriverSdImage(TInt aMediaId) : DMediaDriver(aMediaId) {}
	virtual TInt Request(TLocDrvRequest& aRequest);
	virtual void Disconnect(DLocalDrive* /*aLocalDrive*/, TThreadMessage*) {}
	virtual void NotifyPowerDown() {}
	virtual void NotifyEmergencyPowerDown() {}
	virtual TInt PartitionInfo(TPartitionInfo& anInfo);
private:
	TUint8 iBlock[512];
	};

TInt DPhysicalDeviceMediaSdImage::Create(DBase*& aChannel, TInt aMediaId, const TDesC8* /*anInfo*/,
		const TVersion& aVer)
	{
	if (!Kern::QueryVersionSupported(iVersion, aVer))
		return KErrNotSupported;
	DMediaDriverSdImage* d = new DMediaDriverSdImage(aMediaId);
	aChannel = d;
	if (!d)
		return KErrNoMemory;
	d->SetTotalSizeInBytes(TheImage.iSize);
	TheCard.iCanSleep = ETrue;		// opened by the file server: its waits may sleep
	return KErrNone;
	}

TInt DMediaDriverSdImage::Request(TLocDrvRequest& m)
	{
	switch (m.Id())
		{
	case DLocalDrive::ECaps:
		{
		TLocalDriveCapsV6& caps = *(TLocalDriveCapsV6*)m.RemoteDes();
		caps.iType = EMediaHardDisk;
		caps.iConnectionBusType = EConnectionBusInternal;
		caps.iDriveAtt = KDriveAttLocal | KDriveAttInternal;	// the phone's own memory, as far as programs know
		caps.iMediaAtt = KMediaAttFormattable;
		caps.iFileSystemId = KDriveFileSysFAT;
		caps.iPartitionType = m.Drive()->iPartitionType;
		caps.iSize = m.Drive()->iPartitionLen;
		caps.iHiddenSectors = 0;
		caps.iEraseBlockSize = 512;
		caps.iBlockSize = 512;
		caps.iMaxBytesPerFormat = 512;
		SetTotalSizeInBytes(caps);
		return KErrNone;
		}
	case DLocalDrive::ERead:
	case DLocalDrive::EWrite:
		{
		CardLock();
		const TInt r = CardTransfer(m, m.Id() == DLocalDrive::EWrite, iBlock, ETrue);
		CardUnlock();
		return r;
		}
	case DLocalDrive::EFormat:	return KErrNone;
	default:					return KErrNotSupported;
		}
	}

// the whole image, one FAT partition (the "Memory" application makes it FAT16, as the RAM drive's)
TInt DMediaDriverSdImage::PartitionInfo(TPartitionInfo& anInfo)
	{
	anInfo.iMediaSizeInBytes = TheImage.iSize;
	anInfo.iPartitionCount = 1;
	anInfo.iEntry[0].iPartitionBaseAddr = 0;
	anInfo.iEntry[0].iPartitionLen = TheImage.iSize;
	anInfo.iEntry[0].iPartitionType = KPartitionTypeFAT16;
	return KErrNone;
	}

// the media glue, at start (before locmedia): the card set up and \FPSYM\C.IMG mapped -> KErrNone, and C: is it
TInt ProbeCardImage()
	{
	TInt r = CardShared();
	if (r != KErrNone)
		return r;
	CardLock();
	r = CardInit();
	if (r == KErrNone)
		r = FindCardImage();
	CardUnlock();
	return r;
	}

DPhysicalDevice* CreatePhysicalDevice_sdimage()
	{
	return new DPhysicalDeviceMediaSdImage;
	}

TInt InitExtension_sdimage()
	{
	static const TInt KDrives[1] = { 0 };		// local drive 0: C: (estart.txt)
	DPrimaryMediaBase* pM = new DPrimaryMediaBase;
	if (!pM)
		return KErrNoMemory;
	_LIT(KSdImageDriveName, "SdImg");
	return LocDrv::RegisterMediaDevice((TMediaDevice)KSdImageDevice, 1, &KDrives[0], pM, 1, KSdImageDriveName);
	}
