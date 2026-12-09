// sdcard.cpp -- the Nokia 215's memory card (SD/SDHC) as local drive 1, which the board's estart.txt mounts as E:.
//
// FP_Symbian (2026). EPL-1.0. The card access follows FPDoom ums9117/sdio.c (sdio_init, sdcard_init, sdio_read_block,
// sdio_write_block; Ilya Kurdyukov, public domain): the SDIO0 controller at 0x20300000, its clock gates and resets
// (0x20E01000), its base clock select (0x2150006C), its pins (0x402A0120, 0x402A0520) and the PMIC's SD power (ADI
// 0x40608D00, 0x40608D0C), its CMD6 high speed switch; the controller's SDMA (address at 0x58, as FPDoom) from a
// buffer in physically contiguous, uncached RAM. Runs of up to 64 KB a command (CMD18/CMD25 with the automatic
// CMD12, 2026-12-08), single blocks with CMD17/CMD24. The media driver around it is the shape of the board's
// memdisk.cpp (Syborg's mednvmemory, Nokia, EPL-1.0).
//
// Polled, as FPDoom: a request waits for its command in the drive thread (spinning for a short one, sleeping a tick
// at a time for a long one). The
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
	// SDHCI's transfer mode: several blocks, the block count register, and CMD12 sent by the controller at the end
	ECmdMulti = 1 << 5, ECmdBlkCnt = 1 << 1, ECmdAutoCmd12 = 1 << 2,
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

// a number in decimal ("[sd] <what> <value>"), for the speeds
static void SdLogDec(const char* aWhat, TUint aValue)
	{
	char buf[16];
	TInt n = sizeof(buf);
	buf[--n] = 0;
	buf[--n] = '\n';
	do
		{
		buf[--n] = (char)('0' + aValue % 10);
		aValue /= 10;
		}
	while (aValue && n > 0);
	ekseam_puts("[sd] ");
	ekseam_puts(aWhat);
	ekseam_puts(" ");
	ekseam_puts(buf + n);
	}

// the DMA buffer is normal uncached memory (EMapAttrBufferedNC, as lcd.cpp's send buffer): its writes may wait in
// the write buffer, so a DSB before the controller is told to read it, and one after a transfer, before it is read
static inline void DataSync()
	{
	asm volatile("dsb" : : : "memory");
	}

const TPhysAddr KNoDma = 0;
const TInt KPageRun = 8;				// blocks in a 4 KB page
const TInt KBigRun = 128;				// blocks in the run area (64 KB)
const TUint KRunBytes = KBigRun * 512;
// SDHCI's block size register, bits 12..14: the SDMA buffer boundary, 7 = 512 KB (FPDoom wrote 0, 4 KB). The run
// area is 64 KB in a 128 KB aligned block, so a transfer never crosses (or ends on) a 512 KB boundary; if the
// controller still pauses at 4 KB (the DMA interrupt), Command restarts it at the next page
const TUint32 KSdmaBoundary512K = 7 << 12;
const TUint KSpinMs = 2;				// a short command is waited for by spinning, up to this long
const TUint KBusyMs = 5;				// and the drive thread sleeps a tick after this long without one

class DSdCard
	{
public:
	TInt Init();			// controller and card -> KErrNone, or KErrNotReady (no card)
	TInt ReadBlock(TUint32 aBlock, TUint8* aOut);
	TInt ReadBlocks(TUint32 aBlock, TInt aCount);		// into RunBuf(), aCount <= RunMax()
	TInt WriteBlock(TUint32 aBlock, const TUint8* aIn);
	TInt WriteBlocks(TUint32 aBlock, TInt aCount);		// from RunBuf(), aCount <= RunMax()
	TUint32 Blocks() const	{ return iBlocks; }
	TUint8* RunBuf() const	{ return iRun; }
	TInt RunMax() const		{ return iRunMax; }
	TBool HighSpeed() const	{ return iHighSpeed; }
	TUint DmaPauses() const	{ return iDmaPauses; }
private:
	TUint32 Command(TUint32 aTr, TUint32 aArg, TUint32 aInt, TPhysAddr aDma, TUint32* aResp, TInt aCount = 1,
			TUint aBlkSize = 512, TUint aTimeoutMs = 1000);
	TInt ReadOne(TUint32 aBlock);							// one block into iOne
	TInt ReadRun(TUint32 aBlock, TInt aCount, TUint aOffset);
	TInt WriteRun(TUint32 aBlock, TInt aCount, TUint aOffset);
	TInt WaitReady();
	TInt StepBack(TBool aError, TInt aCount);
	void Stop();
	void TryHighSpeed(TUint aVer, TUint32 aCcc);
	void SlowDown();
	void ResetLines();
	void ClockOn();
	void ClockOff();
	void Freq(TUint aHz);
	TInt Buffer();
private:
	DPlatChunkHw* iClkChunk;
	DPlatChunkHw* iBufChunk;
	TUint8* iRun;			// the run area: KBigRun blocks (or KPageRun, if no 64 KB could be had), the DMA's
	TPhysAddr iRunPhys;		// physically contiguous, uncached
	TInt iRunMax;			// blocks a command
	TUint8* iOne;			// one page after it: single blocks (and CMD6's status), so that a run stays in place
	TPhysAddr iOnePhys;		// while its blocks are read again one at a time
	TUint iShift;			// 9: a byte-addressed (standard capacity) card, 0: a block-addressed (SDHC) one
	TUint32 iBlocks;
	TUint32 iRca;
	TBool iHighSpeed;		// CMD6 switched the card to high speed, and the clock is the base clock undivided
	TBool iNoMulti;			// multi-block reads failed: one block a command from then on (reads and writes)
	TInt iMultiChecked;		// multi-block reads compared with single-block ones so far (ReadRun)
	TInt iBigChecked;		// of them, runs past one page
	TBool iNoMultiWrite;	// a multi-block write failed: one block a command from then on
	TInt iWriteChecked;		// multi-block writes read back and compared so far (WriteRun)
	TInt iBigWriteChecked;
	TUint iDmaPauses;		// DMA interrupts (4 KB boundaries) seen: 0 if the 512 KB boundary is honoured
	TUint32 iBusyFrom;		// the time the drive thread last slept, or began a run of commands
	TUint32 iLastEnd;		// the time the last command ended
	TUint iInhibitLogs;
public:
	TBool iCanSleep;		// set once the card is up: the waits then sleep (not during the start's probe)
	};

static inline TBool Ok(TUint32 aStatus)	{ return (aStatus & EIntCmdComplete) && !(aStatus & EIntErr); }

TInt DSdCard::Buffer()
	{
	// the run area, 64 KB, in a 128 KB aligned block (see KSdmaBoundary512K), and one page after it for single blocks.
	// Allocated at start (the media glue's probe), when the physical RAM is not yet broken up
	TInt size = KRunBytes + 0x1000;
	TInt r = Epoc::AllocPhysicalRam(size, iRunPhys, 17);
	iRunMax = KBigRun;
	if (r != KErrNone)
		{
		size = 0x2000;			// two pages: one for runs, one for single blocks (the old 4 KB runs)
		r = Epoc::AllocPhysicalRam(size, iRunPhys);
		iRunMax = KPageRun;
		SdLog("no 64 KB buffer; blocks a command", KPageRun);
		}
	if (r != KErrNone)
		return r;
	r = DPlatChunkHw::New(iBufChunk, iRunPhys, size, EMapAttrSupRw | EMapAttrBufferedNC);
	if (r != KErrNone)
		return r;
	iRun = (TUint8*)iBufChunk->LinearAddress();
	iOne = iRun + size - 0x1000;
	iOnePhys = iRunPhys + size - 0x1000;
	SdLog("dma buffer", iRunPhys);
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
	TUint j = (KSdioBaseFreq - 1) / aHz;		// 25 MHz -> 1: the base clock halved, 13 MHz; 26 MHz -> 0: undivided
	if (j > 0x3FF)
		j = 0x3FF;
	ClockOff();
	Sd(ESdClkCtrl) = (Sd(ESdClkCtrl) & ~0xFFC0) | (j & 0xFF) << 8 | (j >> 8) << 6;
	ClockOn();
	}

// one command; with aDma, aCount blocks of aBlkSize to or from that physical address -> the interrupt status
TUint32 DSdCard::Command(TUint32 aTr, TUint32 aArg, TUint32 aInt, TPhysAddr aDma, TUint32* aResp, TInt aCount,
		TUint aBlkSize, TUint aTimeoutMs)
	{
	if (!(aTr & ECmdData))
		aTr |= ESubCmd;
	// SDHCI: no command while the controller still has the last one (CMD inhibit), and none with data or a busy
	// signal while the data lines are in use (DAT inhibit). Normally clear at once; bounded, and said in the log
	// (after three timeouts, no more waiting: the bits would then not mean what SDHCI says)
	const TUint32 inhibit = (aDma || (aTr & EResp48Busy) == EResp48Busy) ? 3 : 1;
	if (iInhibitLogs < 3 && (Sd(ESdState) & inhibit))
		{
		const TUint32 t0 = NowMs();
		while (Sd(ESdState) & inhibit)
			{
			const TUint32 ms = NowMs() - t0;
			if (ms > 250)
				{
				++iInhibitLogs;
				SdLog("busy before a command; state", Sd(ESdState));
				break;
				}
			if (ms >= KSpinMs && iCanSleep)
				NKern::Sleep(1);
			}
		}
	Sd(ESdIntEn) = 0;
	Sd(ESdIntSt) = ~0u;
	Sd(ESdIntEn) = aInt;
	if (aDma)
		{
		DataSync();			// the buffer's contents (a write) in memory before the DMA reads it
		Sd(ESdBlkSize) = KSdmaBoundary512K | aBlkSize;
		Sd(ESdBlkCnt) = aCount;
		Sd(ESdAdmaLo) = aDma;
		Sd(ESdAdmaHi) = 0;
		}
	const TUint32 t0 = NowMs();
	if (t0 - iLastEnd > 2)
		iBusyFrom = t0;		// the card was idle: a new run of commands
	Sd(ESdArg) = aArg;
	Sd(ESdTrMode) = aTr;
	const TUint32 done = aDma ? (EIntTrComplete | EIntErr) : (EIntCmdComplete | EIntErr);
	// a transfer of more than four pages takes more than a millisecond (13 MB/s at most): sleep from the start. A
	// shorter one is spun for (a block is some 100 to 500 us, and a sleep cost a tick: 1.5 ms a block, 2026-12-07),
	// but not for more than KBusyMs on end: the file server's drive threads run above the UI's, and spinning without
	// end froze the phone while a package was installed (2026-11-30)
	const TUint spin = aCount > 4 * KPageRun ? 0 : KSpinMs;
	TPhysAddr next = (aDma & ~0xFFFu) + 0x1000;
	TUint32 st;
	for (;;)
		{
		st = Sd(ESdIntSt);
		if (st & done)
			break;
		if (aDma && (st & EIntDma))
			{
			// SDMA stopped at a buffer boundary: on to the next page (data is sequential in the buffer)
			if (iDmaPauses++ == 0)
				SdLog("dma paused at a boundary; address", Sd(ESdAdmaLo));
			Sd(ESdIntSt) = EIntDma;
			Sd(ESdAdmaLo) = next;
			Sd(ESdAdmaHi) = 0;
			next += 0x1000;
			continue;
			}
		const TUint32 now = NowMs();
		if (now - t0 > aTimeoutMs)
			{
			DataSync();
			iLastEnd = NowMs();
			return EIntErr | EIntCmdTimeout;
			}
		if (iCanSleep && (now - t0 >= spin || now - iBusyFrom >= KBusyMs))
			{
			NKern::Sleep(1);
			iBusyFrom = NowMs();
			}
		}
	DataSync();				// the DMA's data (a read) is read only after its completion was seen
	iLastEnd = NowMs();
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
	SdLog("cmd0", Command(Cmd(0, EResp0), 0, EIntCmdComplete, KNoDma, NULL));
	TUint ver = 0;
	TUint32 t0 = NowMs();
	for (;;)
		{
		const TUint32 st = Command(Cmd(8, EResp48) | ECmdIndChk | ECmdCrcChk, 0x1AA, KIntCommon, KNoDma, resp);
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
		TUint32 st = Command(Cmd(55, EResp48) | ECmdIndChk | ECmdCrcChk, 0, KIntCommon, KNoDma, NULL);
		if (tries == 0)
			SdLog("cmd55", st);
		if (st & EIntCmdComplete)
			st = Command(Cmd(41, EResp48), 0xFF8000 | ver << 30, KIntAcmd41, KNoDma, resp);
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
	const TUint32 s = Command(Cmd(2, EResp136) | ECmdCrcChk, 0, KIntCmd2, KNoDma, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd2 failed", s);
		return KErrNotReady;
		}
	}
	{
	const TUint32 s = Command(Cmd(3, EResp48) | ECmdIndChk | ECmdCrcChk, 0, KIntCommon, KNoDma, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd3 failed", s);
		return KErrNotReady;
		}
	}
	const TUint32 rca = resp[0] & 0xFFFF0000;
	iRca = rca;
	{
	const TUint32 s = Command(Cmd(9, EResp136) | ECmdCrcChk, rca, KIntCmd2, KNoDma, resp);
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
	const TUint32 ccc = resp[2] >> 12 & 0xFFF;		// the command classes: CSD bits 84..95
	Freq(25000000);
	{
	const TUint32 s = Command(Cmd(7, EResp48Busy) | ECmdIndChk | ECmdCrcChk, rca, KIntCommon, KNoDma, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd7 failed", s);
		return KErrNotReady;
		}
	}
	TUint32 st = Command(Cmd(55, EResp48) | ECmdIndChk | ECmdCrcChk, rca, KIntCommon, KNoDma, NULL);
	if (st & EIntCmdComplete)
		st = Command(Cmd(6, EResp48) | ECmdIndChk | ECmdCrcChk, 2, KIntCommon, KNoDma, resp);
	if (st & EIntCmdComplete)
		Sd(ESdCtrl1) = (Sd(ESdCtrl1) & ~0x22) | 2;		// 4-bit bus
	{
	const TUint32 s = Command(Cmd(16, EResp48) | ECmdIndChk | ECmdCrcChk, 512, KIntCommon, KNoDma, resp);
	if (!(s & EIntCmdComplete))
		{
		SdLog("cmd16 failed", s);
		return KErrNotReady;
		}
	}
	TryHighSpeed(ver, ccc);
	ekseam_puts("[sd] card blocks ");
	ekseam_puthex(iBlocks);
	return KErrNone;
	}

// FPDoom sdcard_init (SDIO_HIGHSPEED, on by default there): CMD6 asks whether the card has high speed (function 1
// of group 1) and then switches to it, and the clock goes from 13 MHz (the 26 MHz base halved) to the base clock
// undivided. FPDoom asks for "50 MHz", which its divider makes 26 MHz; it leaves the controller's high speed bit
// off, as here. Only an SD 2.0 card (CMD8 answered) that has the switch command class (10); a read or write error
// later goes back to 13 MHz (SlowDown)
void DSdCard::TryHighSpeed(TUint aVer, TUint32 aCcc)
	{
	if (!aVer || !(aCcc & (1 << 10)))
		{
		SdLog("high speed not tried; ccc", aCcc);
		return;
		}
	for (TUint mode = 0; mode < 2; ++mode)		// 0: check, 1: switch
		{
		for (TInt b = 0; b < 64; ++b)
			iOne[b] = 0;
		const TUint32 st = Command(Cmd(6, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdRead | ECmdData,
				0xFFFFF1 | mode << 31, KIntData, iOnePhys, NULL, 1, 64);
		if (!Ok(st))
			{
			SdLog("cmd6 failed", st);
			ResetLines();
			return;
			}
		// the switch status: byte 13 bit 1, function 1 of group 1 supported; byte 16 low nibble, the function
		// group 1 would have (mode 0) or has (mode 1)
		if ((iOne[16] & 15) != 1 || !(iOne[13] & 2))
			{
			SdLog("no high speed; cmd6 status", iOne[13] << 8 | iOne[16]);
			return;
			}
		}
	Freq(KSdioBaseFreq);
	iHighSpeed = ETrue;
	SdLog("high speed, clock", Sd(ESdClkCtrl));
	}

void DSdCard::SlowDown()
	{
	if (!iHighSpeed)
		return;
	iHighSpeed = EFalse;
	Freq(25000000);
	SdLog("high speed off after an error; clock", Sd(ESdClkCtrl));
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

// after a failed multi-block command the automatic CMD12 may not have been sent, and the card would stay in its data
// state, refusing the next read or write: CMD12 by hand (SDHCI's abort command type), its error ignored (a card
// already back in the transfer state calls it illegal)
void DSdCard::Stop()
	{
	const TUint32 st = Command(Cmd(12, EResp48Busy) | ECmdIndChk | ECmdCrcChk | 3 << 22, 0, KIntCommon, KNoDma, NULL);
	ResetLines();
	if (!Ok(st))
		SdLog("  cmd12", st);
	}

// a block, tried KTries times; a failure is said in the log ("[sd] read error" with the block and the status), so
// that a "corrupt" file or "data is corrupt" in a program can be told from the card's own errors (2026-11-30)
const TInt KTries = 3;

TInt DSdCard::ReadOne(TUint32 aBlock)
	{
	for (TInt i = 0; i < KTries; ++i)
		{
		const TUint32 st = Command(Cmd(17, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdRead | ECmdData,
				aBlock << iShift, KIntData, iOnePhys, NULL);
		if (Ok(st))
			{
			if (i)
				SdLog("read ok on try", i + 1);
			return KErrNone;
			}
		SdLog("read error, block", aBlock);
		SdLog("  status", st);
		ResetLines();
		SlowDown();
		}
	return KErrCorrupt;
	}

TInt DSdCard::ReadBlock(TUint32 aBlock, TUint8* aOut)
	{
	const TInt r = ReadOne(aBlock);
	if (r == KErrNone)
		memcpy(aOut, iOne, 512);
	return r;
	}

// whole runs of blocks into the run area, in one command each: CMD18 with the controller's automatic CMD12.
// History: one block a command cost 1.5 ms a block (2026-12-07); then up to 8 blocks (one page), some 0.5 MB/s
// (2026-12-08: a command's own latency and a tick's sleep for every 4 KB). Now up to 64 KB a command, straight from
// the DMA buffer to the client. Falling back, a step at a time and for good, each said in the log: a read error at
// high speed -> 13 MHz; a large run that fails or reads differently -> one page a command; a page run that
// does -> one block a command
TInt DSdCard::ReadBlocks(TUint32 aBlock, TInt aCount)
	{
	TInt k = 0;
	TInt steps = 0;
	while (k < aCount)
		{
		const TInt n = Min(aCount - k, iNoMulti ? 1 : iRunMax);
		TInt r = n == 1 ? ReadBlock(aBlock + k, iRun + 512 * k) : ReadRun(aBlock + k, n, 512 * k);
		if (r == KErrNotSupported)		// fallen back a step: the same blocks again
			{
			if (++steps < 8)
				continue;
			r = KErrCorrupt;
			}
		if (r != KErrNone)
			return r;
		k += n;
		}
	return KErrNone;
	}

// a multi-block read went wrong (aError: an error; else other data than single-block reads): one step back
TInt DSdCard::StepBack(TBool aError, TInt aCount)
	{
	if (aError && iHighSpeed)
		SlowDown();
	else if (aCount > KPageRun)
		{
		iRunMax = KPageRun;
		SdLog("large multi-block reads off; blocks a command from now", KPageRun);
		}
	else
		{
		iNoMulti = ETrue;
		SdLog("multi-block reads off; one block a command from now", 1);
		}
	return KErrNotSupported;
	}

static TBool SameBlock(const TUint8* aA, const TUint8* aB)
	{
	TInt k = 0;
	while (k < 512 && aA[k] == aB[k])
		++k;
	return k == 512;
	}

TInt DSdCard::ReadRun(TUint32 aBlock, TInt aCount, TUint aOffset)
	{
	const TUint32 st = Command(Cmd(18, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdRead | ECmdData | ECmdMulti
			| ECmdBlkCnt | ECmdAutoCmd12, aBlock << iShift, KIntData, iRunPhys + aOffset, NULL, aCount);
	if (!Ok(st))
		{
		SdLog("multi-block read failed; blocks", aCount);
		SdLog("  status", st);
		ResetLines();
		Stop();
		return StepBack(ETrue, aCount);
		}
	// the first few runs (and the first two past a page) are read again a block at a time and compared: wrong data
	// with no error from the controller would go on to the file system (and from it to a write)
	const TBool big = aCount > KPageRun;
	if (iMultiChecked < 4 || (big && iBigChecked < 2))
		{
		++iMultiChecked;
		if (big)
			++iBigChecked;
		const TUint8* run = iRun + aOffset;
		for (TInt i = 0; i < aCount; ++i)
			{
			const TInt r = ReadOne(aBlock + i);
			if (r != KErrNone)
				return r;
			if (!SameBlock(iOne, run + 512 * i))
				{
				SdLog("multi-block read differs; block", aBlock + i);
				return StepBack(EFalse, aCount);
				}
			}
		if (iMultiChecked == 4)
			SdLog("multi-block reads checked, blocks a command", iRunMax);
		if (big && iBigChecked == 2)
			SdLog("large multi-block reads checked; blocks", aCount);
		}
	return KErrNone;
	}

TInt DSdCard::WriteBlock(TUint32 aBlock, const TUint8* aIn)
	{
	for (TInt i = 0; i < KTries; ++i)
		{
		memcpy(iOne, aIn, 512);
		const TUint32 st = Command(Cmd(24, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdData,
				aBlock << iShift, KIntData & ~EIntDataEnd, iOnePhys, NULL);
		if (Ok(st))
			{
			if (i)
				SdLog("write ok on try", i + 1);
			return KErrNone;
			}
		SdLog("write error, block", aBlock);
		SdLog("  status", st);
		ResetLines();
		SlowDown();
		}
	return KErrCorrupt;
	}

// after a multi-block write: CMD13 until the card is back in the transfer state and ready for data (it programs the
// blocks after the automatic CMD12, with DAT0 held low)
TInt DSdCard::WaitReady()
	{
	const TUint32 t0 = NowMs();
	for (;;)
		{
		TUint32 resp[4];
		const TUint32 st = Command(Cmd(13, EResp48) | ECmdIndChk | ECmdCrcChk, iRca, KIntCommon, KNoDma, resp);
		if (Ok(st) && (resp[0] & 0x100) && (resp[0] >> 9 & 15) == 4)
			return KErrNone;
		if (!Ok(st))
			ResetLines();
		const TUint32 ms = NowMs() - t0;
		if (ms > 1000)
			{
			SdLog("card busy after a write; status", Ok(st) ? resp[0] : st);
			return KErrTimedOut;
			}
		if (ms >= 1 && iCanSleep)
			NKern::Sleep(1);
		}
	}

// whole runs from the run area, CMD25 with the automatic CMD12 (2026-12-08; before, CMD24 a block). The first few
// (and the first two past a page) are read back a block at a time and compared. A failure or a difference: at high
// speed, 13 MHz first; then one block a command for good; the run is written again a block at a time
TInt DSdCard::WriteBlocks(TUint32 aBlock, TInt aCount)
	{
	TInt k = 0;
	TInt steps = 0;
	while (k < aCount)
		{
		const TInt n = Min(aCount - k, (iNoMulti || iNoMultiWrite) ? 1 : iRunMax);
		TInt r = n == 1 ? WriteBlock(aBlock + k, iRun + 512 * k) : WriteRun(aBlock + k, n, 512 * k);
		if (r == KErrNotSupported)
			{
			if (++steps < 8)
				continue;
			r = KErrCorrupt;
			}
		if (r != KErrNone)
			return r;
		k += n;
		}
	return KErrNone;
	}

TInt DSdCard::WriteRun(TUint32 aBlock, TInt aCount, TUint aOffset)
	{
	const TUint32 st = Command(Cmd(25, EResp48) | ECmdIndChk | ECmdCrcChk | ECmdDma | ECmdData | ECmdMulti
			| ECmdBlkCnt | ECmdAutoCmd12, aBlock << iShift, KIntData & ~EIntDataEnd, iRunPhys + aOffset, NULL,
			aCount, 512, 2000);
	const TInt rw = Ok(st) ? WaitReady() : KErrGeneral;
	if (rw != KErrNone)
		{
		SdLog("multi-block write failed; blocks", aCount);
		SdLog("  status", st);
		ResetLines();
		Stop();
		WaitReady();
		if (iHighSpeed)
			SlowDown();
		else
			{
			iNoMultiWrite = ETrue;
			SdLog("multi-block writes off; one block a command from now", 1);
			}
		return KErrNotSupported;
		}
	const TBool big = aCount > KPageRun;
	if (iWriteChecked < 4 || (big && iBigWriteChecked < 2))
		{
		++iWriteChecked;
		if (big)
			++iBigWriteChecked;
		const TUint8* run = iRun + aOffset;
		for (TInt i = 0; i < aCount; ++i)
			{
			const TInt r = ReadOne(aBlock + i);
			if (r != KErrNone)
				return r;
			if (!SameBlock(iOne, run + 512 * i))
				{
				SdLog("multi-block write differs, one block a command from now; block", aBlock + i);
				iNoMultiWrite = ETrue;
				return KErrNotSupported;
				}
			}
		if (iWriteChecked == 4)
			SdLog("multi-block writes checked, blocks a command", iRunMax);
		if (big && iBigWriteChecked == 2)
			SdLog("large multi-block writes checked; blocks", aCount);
		}
	return KErrNone;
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

// the speed, said once in the log: the first MB read (and 512 KB written) in requests of 32 KB or more, through the
// whole path (the card's commands and the copy to the client), so that the phone's log says how fast the card is
struct TSpeed
	{
	TUint32 iBytes;
	TUint32 iMs;
	TBool iSaid;
	};
static TSpeed TheReadSpeed, TheWriteSpeed;
const TInt KSpeedMinRequest = 32 * 1024;

static void Measure(TSpeed& aSpeed, TUint32 aBytes, TUint32 aMs, TUint32 aEnough, const char* aWhat)
	{
	if (aSpeed.iSaid || aBytes < (TUint32)KSpeedMinRequest)
		return;
	aSpeed.iBytes += aBytes;
	aSpeed.iMs += aMs;
	if (aSpeed.iBytes < aEnough)
		return;
	aSpeed.iSaid = ETrue;
	const TUint32 ms = aSpeed.iMs ? aSpeed.iMs : 1;
	SdLogDec(aWhat, (TUint)((TUint64)aSpeed.iBytes * 1000 / 1024 / ms));
	SdLogDec("  bytes", aSpeed.iBytes);
	SdLogDec("  ms", aSpeed.iMs);
	SdLogDec("  blocks a command", TheCard.RunMax());
	SdLogDec("  high speed", TheCard.HighSpeed());
	SdLogDec("  dma pauses", TheCard.DmaPauses());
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
	const TUint32 t0 = NowMs();
	const Int64 total = length;
	TInt done = 0;
	while (length > 0)
		{
		const TUint32 sector = (TUint32)(pos >> 9);
		const TUint32 block = aImage ? ImageLba(sector) : sector;
		const TInt offset = (TInt)(pos & 511);
		const TInt n = (TInt)Min<Int64>(512 - offset, length);
		TInt r;
		if (offset == 0 && length >= 1024)
			{
			// whole blocks that follow each other on the card: up to RunMax() of them in one command, through the
			// card's DMA buffer to or from the client in one copy (C:'s image is contiguous within a cluster)
			const TInt max = TheCard.RunMax();
			TInt run = 1;
			while (run < max && length >= 512 * (run + 1)
					&& (aImage ? ImageLba(sector + run) : sector + run) == block + run)
				++run;
			TUint8* buf = TheCard.RunBuf();
			if (aWrite)
				{
				TPtr8 des(buf, 512 * run, 512 * run);
				r = m.ReadRemote(&des, done);
				if (r == KErrNone)
					r = TheCard.WriteBlocks(block, run);
				}
			else
				{
				r = TheCard.ReadBlocks(block, run);
				if (r == KErrNone)
					{
					TPtrC8 des(buf, 512 * run);
					r = m.WriteRemote(&des, done);
					}
				}
			if (r != KErrNone)
				return r;
			pos += 512 * run;
			length -= 512 * run;
			done += 512 * run;
			continue;
			}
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
	if (total <= 0x7FFFFFFF)
		{
		if (aWrite)
			Measure(TheWriteSpeed, (TUint32)total, NowMs() - t0, 512 * 1024, "write KB/s");
		else
			Measure(TheReadSpeed, (TUint32)total, NowMs() - t0, 1024 * 1024, "read KB/s");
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
