// lcd.cpp -- the framebuffer driver for the Nokia 215's LCD: the display HAL group the window server's screen
// driver (scdv.dll, sgeneric) reads.
//
// FP_Symbian (2026). EPL-1.0. The HAL functions follow Syborg's svpframebuffer.cpp (Nokia/Accenture, EPL-1.0); the
// hardware part is ours.
//
// One 16-bit mode: 240 x 320, RGB565 (EColor64K), 480 bytes per line.
//
// The LCD is on SPI, not scanned out: a frame is sent when the LCDC is told to, and sending one takes some 40 to
// 80 ms (the phone's frame counters). The window server draws into a buffer of its own (iUserAddr: ordinary RAM,
// cached). The LCDC never reads that buffer: it reads one of two "send" buffers (iSend, uncached), each a complete
// picture.
//   - The window server's update is complete (KFpDisplayHalFrameReady, from the screen driver's surface update):
//     its picture is copied into the send buffer the LCDC is not reading (a cached-to-uncached copy, about a
//     millisecond), and becomes the pending picture. Nothing more: no waiting.
//   - The timer (every KFrameMs, in its ISR) starts a frame from the pending picture when the LCDC is free and the
//     window server has been quiet for KQuietTicks (or the picture has waited KMaxTicks): a redraw done in several
//     steps (cleared first, the list drawn after, the highlight after that) reaches the LCD only as its last step.
//     ums_lcd_frame (console.cpp) points the LCDC at the buffer and starts it; it never waits either.
// History (the phone):
//   - 2026-12-02: a frame every 50 ms on the timer, from the memory the window server drew into: half-drawn
//     pictures (the Options menu flickered at every arrow key). Then a frame only when an update came.
//   - 2026-12-08 (c3bd171): the window server's own buffer, and on each update this driver waited (busy, in the
//     window server's thread) for the last frame to be sent, then copied the picture into the framebuffer. The whole
//     phone became slow (the window server, the highest-priority user thread, spun for up to a frame's time on every
//     update, a dozen times a second), and the flicker stayed: each intermediate step of a redraw was still sent.
// The console's framebuffer (phys 83F80000, KHwLinFb) is not used from the handover on; a halt takes it back.
//
// What is not done: display power (on/off just sets the state; the backlight stays as the boot left it), palettes,
// other modes, the RDisplayChannel (GCE) device: the non-NGA window server does not use it.

#include <kernel/kernel.h>
#include <videodriver.h>
#include "ums9117_priv.h"

extern "C" void ekseam_puts(const char* s);
extern "C" void ekseam_puthex(unsigned v);

const TInt KFbBytesPerLine = KFbWidth * 2;
const TInt KFbSize = KFbBytesPerLine * KFbHeight;		// 0x25800
const TInt KFbMapSize = (KFbSize + 0xFFF) & ~0xFFF;		// 0x26000
// The timer ticks every KFrameMs. Until the window server says that an update is complete
// (KFpDisplayHalFrameReady, from the screen driver's surface update: toolchain/shims/surfaceupdateclient_null.cpp
// as apply.sh changes it), its picture as it is, every other tick. From then on as described above.
const TInt KFrameMs = 20;
// a pending picture is sent once KQuietTicks ticks have passed with no new update (at least 40 ms of quiet), or
// once it is KMaxTicks old (at least 140 ms: a long animation or scrolling still moves on the screen)
// 2026-12-09 (the phone: the Calendar's menus still flickered): KMaxTicks was 8 (160 ms), shorter than a Calendar
// redraw on the phone, so a half-done redraw was sent; now 15 (300 ms)
const TUint32 KQuietTicks = 3;
const TUint32 KMaxTicks = 15;
// after a second with no update at all, the window server's picture once more (drawing that did not call the
// screen driver's Update), but only a picture that has changed since the last frame and stayed the same for
// KStableTicks ticks. 2026-12-09: it used to be sent every second, as it was: a redraw that started after a quiet
// second could be caught half done (the Calendar's menus flickered on the phone)
const TUint32 KBackupTicks = 50;
const TUint32 KStableTicks = 3;
const TInt KFpDisplayHalFrameReady = 0x46500001;		// our own function in the display HAL group
const TInt KFpDisplayHalBacklight = 0x46500002;		// ours too: a1 0 the backlight off, 1 on (the home screen's End)
const TInt KFpDisplayHalBrightness = 0x46500003;	// ours too: a1 the backlight in percent, 1 .. 100 (Settings > Display)
// 2.4" panel, 1440 twips per inch: about 36.6 x 48.8 mm
const TInt KWidthInTwips = 2074;
const TInt KHeightInTwips = 2765;

class DUmsLcd : public DBase
	{
public:
	DUmsLcd();
	TInt Create();
	TInt HalFunction(TInt aFunction, TAny* a1, TAny* a2);
	static void FrameTick(TAny* aPtr);
	void FrameSent();
private:
	void ModeInfo(TVideoInfoV01& aInfo);
	void Backlight(TBool aOn);
	void Brightness(TInt aPercent);
private:
	TBool CopyToSendBuffer();
	TBool StartPending();
private:
	DPlatChunkHw* iChunk;		// the window server's buffer (ordinary RAM, cached)
	TLinAddr iUserAddr;			// its address, the same in the kernel and in user mode
	DPlatChunkHw* iSendChunk;	// the two send buffers, one after the other (uncached, buffered)
	TLinAddr iSendAddr;
	TPhysAddr iSendPhys;
	TInt iLast;					// the send buffer of the last frame started (the LCDC may be reading it)
	TInt iPending;				// the send buffer holding a picture not sent yet, or -1
	volatile TBool iCopying;	// a picture is being copied into a send buffer: the timer starts no frame
	NFastMutex iCopyLock;		// the threads' copies (KFpDisplayHalFrameReady), one at a time
	TBool iDisplayOn;
	NTimer iFrameTimer;
	TUint32 iTicks;				// timer ticks so far
	TUint32 iFrames;			// frames started so far
	TUint32 iUpdates;			// the window server's complete updates so far
	TBool iSynced;				// the window server has said when its updates are complete
	TUint32 iQuiet;				// ticks since the last update
	TUint32 iAge;				// ticks the pending picture has waited
	TUint32 iSentSum;			// Checksum of the last picture copied for a frame
	TUint32 iBackupSum;			// the backup's last look at the window server's picture
	TUint32 iStable;			// ticks that picture has stayed the same
	TUint32 iForced;			// frames sent because the pending picture got too old (diagnostics)
	TUint32 iBackups;			// frames sent by the backup (diagnostics)
	TBool iBlSaved;				// the backlight's registers as the loader left them (lit), kept at the first "off"
	TUint iBlCtrl;				// PMIC 0x406081d8 (bit 0: off)
	TUint iBlMask;				// PMIC 0x40608180 (the LED channels)
	TInt iBrightness;			// the last percent set (0: none, the loader's level)
	};

// the PMIC over the ADI bus, as FPDoom's adi_read and adi_write (keypad.cpp, sdcard.cpp)
static TUint LcdAdiRead(TUint32 aAddr)
	{
	Reg32(KHwLinAdi + KAdiReadAddr) = aAddr;
	TInt32 a;
	TInt n = 100000;
	while ((a = (TInt32)Reg32(KHwLinAdi + KAdiReadData)) < 0 && --n) {}
	return (TUint)a & 0xFFFF;
	}

static void LcdAdiWrite(TUint32 aAddr, TUint aValue)
	{
	TInt n = 100000;
	while ((Reg32(KHwLinAdi + 0x30) & 0x800) && --n) {}
	Reg32(KHwLinBaseAon + (aAddr - 0x40000000)) = aValue;
	}

// the backlight (2026-12-06, End on the home screen turns the screen off): FPDoom's sys_brightness for UMS9117
// (fpdoom_bt/ums9117/syscode.c, BACKLIGHT_METHOD 1): bit 0 of 0x406081d8 switches the white LED driver off, and
// 0x40608180 holds the channels in use. Off keeps both as the loader left them; on puts them back. Not tested on the
// phone yet
// the brightness (2026-12-07, the user's list): FPDoom's sys_brightness again (fpdoom_bt/ums9117/syscode.c,
// BACKLIGHT_METHOD 1, public domain): each LED channel in use has a current in the low 6 bits of 0x406081b8 + 4 * i,
// and 100 % is FPDoom's bl_extra for the channel (ums9117/entry.c: 0x1f, 0x1f, 0x1f, 0x2f; FPDoom starts at 50 %).
// The channels in use: those 0x40608180 enables, as the loader left it (0xc << 4 * i). The values before and after
// go to the log, for comparing with the loader's level. Not tested on the phone yet
void DUmsLcd::Brightness(TInt aPercent)
	{
	static const TUint KFullCurrent[4] = { 0x1f, 0x1f, 0x1f, 0x2f };
	if (aPercent < 1) aPercent = 1;
	if (aPercent > 100) aPercent = 100;
	const TUint mask = iBlSaved ? iBlMask : LcdAdiRead(0x40608180);
	for (TInt i = 0; i < 4; ++i)
		{
		if (!(mask >> (i * 4) & 0xc))
			continue;
		const TUint32 reg = 0x406081b8 + i * 4;
		const TUint before = LcdAdiRead(reg);
		TUint current = (aPercent * KFullCurrent[i] + 50) / 100;
		if (!current) current = 1;
		LcdAdiWrite(reg, (before & ~0x3fu) | current);
		ekseam_puts("[lcd] brightness: percent, channel, before, after ");
		ekseam_puthex((aPercent << 24) | (i << 16) | ((before & 0x3f) << 8) | current);
		}
	iBrightness = aPercent;
	}

void DUmsLcd::Backlight(TBool aOn)
	{
	if (!aOn)
		{
		if (!iBlSaved)
			{
			iBlCtrl = LcdAdiRead(0x406081d8);
			iBlMask = LcdAdiRead(0x40608180);
			iBlSaved = ETrue;
			}
		LcdAdiWrite(0x40608180, 0);
		LcdAdiWrite(0x406081d8, iBlCtrl | 1);
		}
	else if (iBlSaved)
		{
		LcdAdiWrite(0x406081d8, iBlCtrl);
		LcdAdiWrite(0x40608180, iBlMask);
		}
	ekseam_puts(aOn ? "[lcd] backlight on\n" : "[lcd] backlight off\n");
	}

static TInt DoHalFunction(TAny* aPtr, TInt aFunction, TAny* a1, TAny* a2)
	{
	return ((DUmsLcd*)aPtr)->HalFunction(aFunction, a1, a2);
	}

DUmsLcd::DUmsLcd()
	: iPending(-1), iFrameTimer(&FrameTick, this)
	{
	}

// Diagnostics (the first phone run with the window server showed no change on the screen): every KReportTicks
// timer ticks, for the first KReportMax reports, a log line with the frames started so far and three pixels of
// the framebuffer (top left, centre, bottom right), so the log tells whether the refresh runs and whether the
// window server drew anything. From the timer ISR: the console line goes out over USB with interrupts off.
// Since 2026-12-08 also the window server's complete updates so far ("updates"), and for three minutes.
const TUint32 KReportTicks = 250;		// 5 s
const TUint32 KReportMax = 36;

static void Report(TUint32 aTicks, TUint32 aFrames, TUint32 aUpdates, TBool aOn, TLinAddr aPicture)
	{
	volatile TUint16* fb = (volatile TUint16*)aPicture;
	TUint32 tl = fb[0];
	TUint32 mid = fb[(KFbHeight / 2) * KFbWidth + KFbWidth / 2];
	TUint32 br = fb[KFbHeight * KFbWidth - 1];
	ekseam_puts("[lcd] ticks ");
	ekseam_puthex(aTicks);
	ekseam_puts("[lcd] frames ");
	ekseam_puthex(aFrames);
	ekseam_puts("[lcd] updates ");
	ekseam_puthex(aUpdates);
	ekseam_puts("[lcd] on ");
	ekseam_puthex((unsigned)aOn);
	ekseam_puts("[lcd] pixels tl/mid/br ");
	ekseam_puthex((tl << 16) | mid);
	ekseam_puthex(br);
	}

// the window server's picture into the send buffer the LCDC is not reading, as the pending picture. Not while
// another copy runs (the timer's, preempting the window server's: EFalse). From a thread or from the timer's ISR
inline TLinAddr SendBufferAddr(TLinAddr aBase, TInt aIndex) { return aBase + aIndex * KFbMapSize; }

// a cheap checksum of a picture: one word in 8 (about 19000 words, cached), enough to tell that it changed
static TUint32 Checksum(TLinAddr aPicture)
	{
	const TUint32* w = (const TUint32*)aPicture;
	TUint32 sum = 0;
	for (TInt i = 0; i < KFbSize / 4; i += 8)
		sum = (sum << 5) + (sum >> 27) + w[i];
	return sum;
	}

TBool DUmsLcd::CopyToSendBuffer()
	{
	TInt irq = NKern::DisableAllInterrupts();
	if (iCopying)
		{
		NKern::RestoreInterrupts(irq);
		return EFalse;
		}
	iCopying = ETrue;
	const TInt target = 1 - iLast;		// iLast cannot change while iCopying: the timer starts no frame
	NKern::RestoreInterrupts(irq);
	memcpy((TAny*)SendBufferAddr(iSendAddr, target), (const TAny*)iUserAddr, KFbSize);
	iSentSum = Checksum(iUserAddr);
	irq = NKern::DisableAllInterrupts();
	if (iPending < 0)
		iAge = 0;						// the age of the oldest update not on the screen yet
	iPending = target;
	iCopying = EFalse;
	NKern::RestoreInterrupts(irq);
	return ETrue;
	}

// the pending picture's frame, if the LCDC is free (the timer's ISR, not while a copy runs)
TBool DUmsLcd::StartPending()
	{
	if (iPending < 0 || !iDisplayOn || !ums_lcd_frame(iSendPhys + iPending * KFbMapSize))
		return EFalse;
	iLast = iPending;
	iPending = -1;
	FrameSent();
	return ETrue;
	}

void DUmsLcd::FrameTick(TAny* aPtr)
	{
	DUmsLcd* lcd = (DUmsLcd*)aPtr;
	++lcd->iTicks;
	++lcd->iQuiet;
	if (lcd->iPending >= 0)
		++lcd->iAge;
	if (!lcd->iCopying && lcd->iDisplayOn)
		{
		if (!lcd->iSynced)
			{
			// before the window server's first complete update: its picture as it is, every other tick
			if ((lcd->iTicks & 1) && !ums_lcd_busy() && lcd->CopyToSendBuffer())
				lcd->StartPending();
			}
		else if (lcd->iPending >= 0)
			{
			if (lcd->iQuiet >= KQuietTicks)
				lcd->StartPending();
			else if (lcd->iAge >= KMaxTicks && lcd->StartPending())
				++lcd->iForced;
			}
		else if (lcd->iQuiet >= KBackupTicks && !ums_lcd_busy())
			{
			// the backup: only a changed picture that has stayed the same for KStableTicks ticks
			const TUint32 sum = Checksum(lcd->iUserAddr);
			if (sum != lcd->iBackupSum)
				{
				lcd->iBackupSum = sum;
				lcd->iStable = 0;
				}
			else if (sum != lcd->iSentSum && ++lcd->iStable >= KStableTicks && lcd->CopyToSendBuffer())
				{
				lcd->iStable = 0;
				if (lcd->StartPending())
					++lcd->iBackups;
				}
			}
		}
	if (lcd->iTicks % KReportTicks == 0 && lcd->iTicks / KReportTicks <= KReportMax)
		{
		Report(lcd->iTicks, lcd->iFrames, lcd->iUpdates, lcd->iDisplayOn, lcd->iUserAddr);
		ekseam_puts("[lcd] forced/backup frames ");
		ekseam_puthex((lcd->iForced << 16) | (lcd->iBackups & 0xFFFF));
		}
	lcd->iFrameTimer.Again(KFrameMs);
	}

// a frame has started (from the timer's ISR)
void DUmsLcd::FrameSent()
	{
	++iFrames;
	}

void DUmsLcd::ModeInfo(TVideoInfoV01& aInfo)
	{
	aInfo.iSizeInPixels.iWidth = KFbWidth;
	aInfo.iSizeInPixels.iHeight = KFbHeight;
	aInfo.iSizeInTwips.iWidth = KWidthInTwips;
	aInfo.iSizeInTwips.iHeight = KHeightInTwips;
	aInfo.iIsMono = EFalse;
	aInfo.iIsPalettized = EFalse;
	aInfo.iBitsPerPixel = 16;
	aInfo.iVideoAddress = iUserAddr;
	aInfo.iOffsetToFirstPixel = 0;
	aInfo.iOffsetBetweenLines = KFbBytesPerLine;
	aInfo.iIsPixelOrderRGB = ETrue;
	aInfo.iIsPixelOrderLandscape = EFalse;		// portrait panel
	aInfo.iDisplayMode = 0;
	}

TInt DUmsLcd::Create()
	{
	TPhysAddr phys;
	NKern::ThreadEnterCS();
	TInt r = Epoc::AllocPhysicalRam(KFbMapSize, phys);
	if (r == KErrNone)
		r = DPlatChunkHw::New(iChunk, phys, KFbMapSize, EMapAttrUserRw | EMapAttrCachedMax);
	if (r == KErrNone)
		r = Epoc::AllocPhysicalRam(2 * KFbMapSize, iSendPhys);
	if (r == KErrNone)
		r = DPlatChunkHw::New(iSendChunk, iSendPhys, 2 * KFbMapSize, EMapAttrSupRw | EMapAttrBufferedNC);
	NKern::ThreadLeaveCS();
	if (r != KErrNone)
		return r;
	iUserAddr = iChunk->LinearAddress();
	iSendAddr = iSendChunk->LinearAddress();
	// the console's last picture (the splash), until the first draw
	memcpy((TAny*)iUserAddr, (const TAny*)KHwLinFb, KFbSize);
	memcpy((TAny*)SendBufferAddr(iSendAddr, 0), (const TAny*)KHwLinFb, KFbSize);
	memcpy((TAny*)SendBufferAddr(iSendAddr, 1), (const TAny*)KHwLinFb, KFbSize);
	ekseam_puts("[lcd] user mapping at ");
	ekseam_puthex(iUserAddr);
	ekseam_puts("[lcd] send buffers at ");
	ekseam_puthex(iSendPhys);
	r = Kern::AddHalEntry(EHalGroupDisplay, DoHalFunction, this);
	if (r != KErrNone)
		return r;
	// from now on the screen is the window server's; until it draws, the console's last picture stays
	ums_console_handover();
	iDisplayOn = ETrue;
	iFrameTimer.OneShot(KFrameMs);
	return KErrNone;
	}

TInt DUmsLcd::HalFunction(TInt aFunction, TAny* a1, TAny* a2)
	{
	TInt r = KErrNone;
	switch (aFunction)
		{
	case EDisplayHalScreenInfo:
		{
		TPckgBuf<TScreenInfoV01> p;
		p().iWindowHandleValid = EFalse;
		p().iWindowHandle = NULL;
		p().iScreenAddressValid = ETrue;
		p().iScreenAddress = (TAny*)iUserAddr;
		p().iScreenSize.iWidth = KFbWidth;
		p().iScreenSize.iHeight = KFbHeight;
		Kern::InfoCopy(*(TDes8*)a1, p);
		break;
		}
	case EDisplayHalWsRegisterSwitchOnScreenHandling:
		break;
	case KFpDisplayHalFrameReady:
		{
		// the window server's update is complete: its picture, whole, into a send buffer (the window server waits
		// here only for the copy, so it cannot draw into the picture meanwhile); the timer sends it once the window
		// server is quiet. The quiet starts now: an update copied by the timer's backup (preempting this) is older
		if (!iSynced)
			{
			iSynced = ETrue;
			ekseam_puts("[lcd] frames follow the window server's updates now\n");
			}
		// Updates come from more than one thread (the window server, and a process drawing to the screen directly
		// through its own screen device): one copy at a time, without spinning (the fast mutex lends its holder the
		// waiter's priority). CopyToSendBuffer cannot fail here: the only other copy is the timer's, in its ISR,
		// which is over before a thread runs
		NKern::FMWait(&iCopyLock);
		++iUpdates;
		iQuiet = 0;
		CopyToSendBuffer();
		iQuiet = 0;
		NKern::FMSignal(&iCopyLock);
		break;
		}
	case KFpDisplayHalBacklight:
		Backlight(a1 != NULL);
		break;
	case KFpDisplayHalBrightness:
		Brightness((TInt)a1);
		break;
	case EDisplayHalWsSwitchOnScreen:
		iDisplayOn = ETrue;
		break;
	case EDisplayHalModeCount:
		{
		TInt n = 1;
		kumemput32(a1, &n, sizeof(n));
		break;
		}
	case EDisplayHalSetMode:
		__SECURE_KERNEL(
			if (!Kern::CurrentThreadHasCapability(ECapabilityMultimediaDD,
					__PLATSEC_DIAGNOSTIC_STRING("Checked by Hal function EDisplayHalSetMode")))
				return KErrPermissionDenied;
			)
		r = ((TInt)a1 == 0) ? KErrNone : KErrArgument;
		break;
	case EDisplayHalMode:
		{
		TInt m = 0;
		kumemput32(a1, &m, sizeof(m));
		break;
		}
	case EDisplayHalSetState:
		__SECURE_KERNEL(
			if (!Kern::CurrentThreadHasCapability(ECapabilityPowerMgmt,
					__PLATSEC_DIAGNOSTIC_STRING("Checked by Hal function EDisplayHalSetState")))
				return KErrPermissionDenied;
			)
		iDisplayOn = (TBool)a1;
		break;
	case EDisplayHalState:
		kumemput32(a1, &iDisplayOn, sizeof(TBool));
		break;
	case EDisplayHalColors:
		{
		TInt c = 1 << 16;
		kumemput32(a1, &c, sizeof(c));
		break;
		}
	case EDisplayHalCurrentModeInfo:
		{
		TPckgBuf<TVideoInfoV01> p;
		ModeInfo(p());
		Kern::InfoCopy(*(TDes8*)a1, p);
		break;
		}
	case EDisplayHalSpecifiedModeInfo:
		{
		TInt mode;
		kumemget32(&mode, a1, sizeof(mode));
		if (mode != 0)
			return KErrArgument;
		TPckgBuf<TVideoInfoV01> p;
		ModeInfo(p());
		Kern::InfoCopy(*(TDes8*)a2, p);
		break;
		}
	case EDisplayHalSecure:
		{
		TBool secure = EFalse;
		kumemput32(a1, &secure, sizeof(secure));
		break;
		}
	default:
		r = KErrNotSupported;
		break;
		}
	return r;
	}

// called by the seam (K::StartKernelServer wrap) before the file server starts
extern "C" void ums_lcd_init()
	{
	DUmsLcd* lcd = new DUmsLcd;
	TInt r = lcd ? lcd->Create() : KErrNoMemory;
	ekseam_puts("[lcd] framebuffer 240x320x16 r=");
	ekseam_puthex((unsigned)r);
	}
