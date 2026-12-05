// lcd.cpp -- the framebuffer driver for the Nokia 215's LCD: the display HAL group the window server's screen
// driver (scdv.dll, sgeneric) reads.
//
// FP_Symbian (2026). EPL-1.0. The HAL functions follow Syborg's svpframebuffer.cpp (Nokia/Accenture, EPL-1.0); the
// hardware part is ours.
//
// The screen is the bootstrap's framebuffer (phys 83F80000, reserved by the bootstrap, what the LCDC reads), as one
// 16-bit mode: 240 x 320, RGB565 (EColor64K), 480 bytes per line. It is mapped a second time for user mode
// (DPlatChunkHw, global): the window server draws into it directly. Strongly ordered like the kernel's own mapping
// of it (KHwLinFb), so the two never disagree on attributes and the LCDC's DMA sees every write without any cache
// maintenance.
//
// The LCD is on SPI, not scanned out: a frame is sent when the LCDC is told to. A nanokernel timer starts one every
// KFrameMs (ums_lcd_frame in console.cpp: starts the next frame if the last is done, never waits). The console
// hands the screen over when this driver comes up, and takes it back at a halt.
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
const TInt KFbMapSize = (KFbSize + 0xFFF) & ~0xFFF;		// 0x26000: below the USB log buffer at +0x28000
// The timer ticks every KFrameMs. Until the window server says that an update is complete
// (KFpDisplayHalFrameReady, from the screen driver's surface update: toolchain/shims/surfaceupdateclient_null.cpp
// as apply.sh changes it), a frame every other tick, as before. From then on a frame only when an update came (at
// once if the LCDC is free, else at the next tick), and one a second besides: a frame sent in the middle of a
// redraw showed it half done (2026-12-02, the phone: the Options menu flickered at every arrow key)
const TInt KFrameMs = 20;
const TUint32 KBackupTicks = 50;						// a frame a second besides, in step with the window server
const TInt KFpDisplayHalFrameReady = 0x46500001;		// our own function in the display HAL group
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
private:
	DPlatChunkHw* iChunk;
	TLinAddr iUserAddr;			// the user-mode mapping of the framebuffer
	TBool iDisplayOn;
	NTimer iFrameTimer;
	TUint32 iTicks;				// timer ticks so far
	TUint32 iFrames;			// frames started so far
	TBool iSynced;				// the window server has said when its updates are complete
	TBool iPending;				// an update came, its frame not sent yet
	TUint32 iIdle;				// ticks since the last frame (in step)
	};

static TInt DoHalFunction(TAny* aPtr, TInt aFunction, TAny* a1, TAny* a2)
	{
	return ((DUmsLcd*)aPtr)->HalFunction(aFunction, a1, a2);
	}

DUmsLcd::DUmsLcd()
	: iFrameTimer(&FrameTick, this)
	{
	}

// Diagnostics (the first phone run with the window server showed no change on the screen): every KReportTicks
// timer ticks, for the first KReportMax reports, a log line with the frames started so far and three pixels of
// the framebuffer (top left, centre, bottom right), so the log tells whether the refresh runs and whether the
// window server drew anything. From the timer ISR: the console line goes out over USB with interrupts off.
const TUint32 KReportTicks = 250;		// 5 s
const TUint32 KReportMax = 12;

static void Report(TUint32 aTicks, TUint32 aFrames, TBool aOn)
	{
	volatile TUint16* fb = (volatile TUint16*)KHwLinFb;
	TUint32 tl = fb[0];
	TUint32 mid = fb[(KFbHeight / 2) * KFbWidth + KFbWidth / 2];
	TUint32 br = fb[KFbHeight * KFbWidth - 1];
	ekseam_puts("[lcd] ticks ");
	ekseam_puthex(aTicks);
	ekseam_puts("[lcd] frames ");
	ekseam_puthex(aFrames);
	ekseam_puts("[lcd] on ");
	ekseam_puthex((unsigned)aOn);
	ekseam_puts("[lcd] pixels tl/mid/br ");
	ekseam_puthex((tl << 16) | mid);
	ekseam_puthex(br);
	}

void DUmsLcd::FrameTick(TAny* aPtr)
	{
	DUmsLcd* lcd = (DUmsLcd*)aPtr;
	++lcd->iTicks;
	if (lcd->iDisplayOn)
		{
		const TBool send = lcd->iSynced ? (lcd->iPending || ++lcd->iIdle >= KBackupTicks) : (lcd->iTicks & 1);
		if (send && ums_lcd_frame())
			lcd->FrameSent();
		}
	if (lcd->iTicks % KReportTicks == 0 && lcd->iTicks / KReportTicks <= KReportMax)
		Report(lcd->iTicks, lcd->iFrames, lcd->iDisplayOn);
	lcd->iFrameTimer.Again(KFrameMs);
	}

// a frame has started (from the timer's ISR, or from a thread with interrupts off)
void DUmsLcd::FrameSent()
	{
	++iFrames;
	iPending = EFalse;
	iIdle = 0;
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
	NKern::ThreadEnterCS();
	TInt r = DPlatChunkHw::New(iChunk, KHwFbPhys, KFbMapSize, EMapAttrUserRw | EMapAttrFullyBlocking);
	NKern::ThreadLeaveCS();
	if (r != KErrNone)
		return r;
	iUserAddr = iChunk->LinearAddress();
	ekseam_puts("[lcd] user mapping at ");
	ekseam_puthex(iUserAddr);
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
		// the window server's update is complete: its frame now, or at the next tick if the LCDC is busy
		if (!iSynced)
			{
			iSynced = ETrue;
			ekseam_puts("[lcd] frames follow the window server's updates now\n");
			}
		TInt irq = NKern::DisableAllInterrupts();
		iPending = ETrue;
		if (iDisplayOn && ums_lcd_frame())		// it turns the interrupts off as well: nested, restored in order
			FrameSent();
		NKern::RestoreInterrupts(irq);
		break;
		}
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
