// console.cpp -- a text console on the Nokia 215's LCD, in place of a UART.
//
// FP_Symbian (2026). EPL-1.0. The font (font8x16.h) is FPDoom's fpmenu font (public domain), as in
// probes/common/font8x16.h.
//
// The framebuffer is the bootstrap's (phys 83F80000, mapped at KHwLinFb as a hardware bank, so strongly ordered:
// no cache maintenance). The LCD refresh is the sequence of FPDoom sys_start_refresh for this phone (page_reset = 1,
// spi_mode 1), the same as LifeSign in build/boards/ums9117/ums9117.s, which worked on the phone with the MMU on.
//
// Layout while running: 240x320 = 30 columns x 20 rows of 8x16.
//   rows 0-11:  the FIRST lines, kept: once full they never scroll, so the start of the boot stays readable
//   row 12:     a separator, drawn when the first 12 lines are full
//   rows 13-18: the LATEST lines, a 6-line window that scrolls
//   row 19:     the status line: Idle's tick text, and the line count ("L123")
// Every screen row is also stored as text: the first 12 rows, and a ring of the last KRingRows. ums_console_halt()
// (called by the seam at the first kernel fault) stops everything and shows those rows as pages, one every 7
// seconds, for ever: a photo of each page gives the whole fault report.
//
// History: the first kernel run on the phone (2026-11-25) printed so many lines that the screen scrolled unreadably
// (L1955); the photo showed a fault ("Kern::Fault: Exception") with most of the register dump scrolled away.
//
// Every operation runs with interrupts disabled, and the screen is refreshed after each newline (synchronously,
// a full frame). Usable from the very start (HwInit0) to a kernel fault: no heap, no constructors, only .bss.
//
// Since v0.4 the console does not draw while running: ums_console_init puts the boot splash on the screen
// (splash.h, tools/mksplash.ps1), and the lines only go to the USB log and to the kept rows.
//
// When the OS's framebuffer driver (lcd.cpp) comes up it takes the screen (ums_console_handover): the LCD then
// shows lcd.cpp's buffers, which its timer sends through ums_lcd_frame (since 2026-12-08 not this framebuffer, which
// stays the console's). The console then only keeps its text (and sends it over USB); a halt takes the screen back to show the pages.

#include "ums9117_priv.h"

static const TUint8 KFont[] =
	{
#include "font8x16.h"
	};

const TInt KCols = KFbWidth / 8;			// 30
const TInt KRows = KFbHeight / 16;			// 20
const TInt KHeadRows = 12;					// rows 0-11: the first lines, kept
const TInt KSepRow = 12;					// the separator
const TInt KTailFirst = 13;					// rows 13-18: the latest lines
const TInt KTailRows = 6;
const TInt KStatusRow = KRows - 1;			// 19
const TInt KPageRows = KRows - 1;			// 19 text rows per page when halted
const TInt KRingRows = 4 * KPageRows;		// 76: the last screen rows, kept as text
const TUint16 KColourBg = 0x0000;			// black
const TUint16 KColourText = 0xFFFF;			// white
const TUint16 KColourStatus = 0x07E0;		// green
const TUint16 KColourSep = 0xFD20;			// orange
const TUint16 KColourHalt = 0xF800;			// red

static TInt Col;
static TInt Row;
static TBool Ready;
static TBool Tail;							// the first rows are full: new lines go to the window
static TUint32 Lines;						// screen rows written so far
static char StatusText[KCols + 1];			// set by ums_console_status (Idle's tick line)

static char CurText[KCols + 1];				// the screen row being written
static char HeadText[KHeadRows][KCols + 1];	// the first rows
static char RingText[KRingRows][KCols + 1];	// the last rows (ring)
static TInt RingNext;						// next slot in the ring
static TInt RingCount;						// rows in the ring

static void DrawStatus();

static inline volatile TUint16* Fb()
	{
	return (volatile TUint16*)KHwLinFb;
	}

// --- the LCD refresh: FPDoom's sequence (ums9117.s LifeSign) ---
static inline volatile TUint32& Spi(TUint aOffset) { return Reg32(KHwLinBaseSpi0 + aOffset); }
static inline volatile TUint32& Lcdc(TUint aOffset) { return Reg32(KHwLinLcdc + aOffset); }

static void SpiIdle()
	{
	while (!(Spi(0x34) & 0x80)) {}		// STS2: TX FIFO really empty
	while (Spi(0x34) & 0x100) {}		// STS2: not busy
	}

// An LCDC frame was started and not yet seen done. The console waits for each frame (Refresh); the OS's
// framebuffer driver (lcd.cpp) only starts one and checks it on its next turn (ums_lcd_frame).
static TBool FrameBusy;

// the OS's framebuffer driver owns the screen (ums_console_handover): the console keeps its text (the kept rows,
// and the USB log) but does not draw or refresh, until a halt takes the screen back
static TBool Handover;

static void WaitFrame()
	{
	if (!FrameBusy)
		return;
	for (TUint32 n = 0x01000000; n && !(Lcdc(0x11C) & 1); --n) {}
	Lcdc(0x114) |= 1;
	FrameBusy = EFalse;
	}

// aBase: the physical address the LCDC reads the frame from (the console's framebuffer, or one of lcd.cpp's)
static void StartFrame(TPhysAddr aBase)
	{
	SpiIdle();
	// page reset: command 0x2C (Memory Write) on an 8-bit channel
	Spi(0x4C) &= ~0x4000u;									// CTL7: RGB565_EN off
	Spi(0x08) = (Spi(0x08) & ~0x7Cu) | (8u << 2);			// CTL0: channel length 8
	Spi(0x54) &= ~(0x8000u | 0x3FFu);						// CTL8: C/D = command, tx length high = 0
	Spi(0x58) = (Spi(0x58) & ~0xFFFFu) | 1;					// CTL9: tx length = 1
	Spi(0x64) |= 2;											// CTL12: SW_TX_REQ
	Spi(0x00) = 0x2C;										// TXD
	while (!(Spi(0x28) & 0x100)) {}							// INT_RAW: TX end
	Spi(0x24) |= 0x100;										// INT_CLR
	while (Spi(0x34) & 0x100) {}
	while (!(Spi(0x34) & 0x80)) {}
	Spi(0x54) |= 0x8000u;									// C/D = data
	Spi(0x4C) |= 0x4000u;									// RGB565_EN on
	Spi(0x08) = (Spi(0x08) & ~0x7Cu) | (17u << 2);			// channel length 17
	// next frame: 240 x 320 = 76800 = 0x12C00 pixels
	SpiIdle();
	Spi(0x54) = (Spi(0x54) & ~0x3FFu) | 1;
	Spi(0x58) = (Spi(0x58) & ~0xFFFFu) | 0x2C00;
	Spi(0x64) |= 2;
	// LCDC: our framebuffer, start
	Lcdc(0x024) = aBase >> 2;
	Lcdc(0x110) |= 1;
	Lcdc(0x000) |= 8;
	FrameBusy = ETrue;
	}

// a whole frame, synchronously (the console's own refresh)
static void Refresh()
	{
	if (Handover)
		return;
	WaitFrame();
	StartFrame(KHwFbPhys);
	WaitFrame();							// bounded
	}

// lcd.cpp's periodic refresh (timer ISR or any context): if the last frame is done, start the next, from aBase;
// never waits for the LCD. Interrupts off only while programming the controllers. Returns whether a frame was
// started. lcd.cpp's buffers are uncached (normal, buffered): the barrier makes the last writes to them reach the
// memory before the LCDC starts reading.
extern "C" TBool ums_lcd_frame(TPhysAddr aBase)
	{
	TInt irq = NKern::DisableAllInterrupts();
	if (Handover && FrameBusy)
		{
		if (!(Lcdc(0x11C) & 1))
			{
			NKern::RestoreInterrupts(irq);	// still sending the last one
			return EFalse;
			}
		Lcdc(0x114) |= 1;
		FrameBusy = EFalse;
		}
	if (!Handover)							// a halt took the screen back
		{
		NKern::RestoreInterrupts(irq);
		return EFalse;
		}
	asm volatile("mcr p15, 0, %0, c7, c10, 4" : : "r" (0) : "memory");	// DSB (drain write buffer on ARMv5)
	StartFrame(aBase);
	NKern::RestoreInterrupts(irq);
	return ETrue;
	}

// lcd.cpp: whether the LCDC is still sending the last frame (2026-12-08). Interrupts off only for the check
extern "C" TBool ums_lcd_busy()
	{
	TInt irq = NKern::DisableAllInterrupts();
	const TBool busy = Handover && FrameBusy && !(Lcdc(0x11C) & 1);
	NKern::RestoreInterrupts(irq);
	return busy;
	}

// lcd.cpp: from now on the screen is the OS's
extern "C" void ums_console_handover()
	{
	TInt irq = NKern::DisableAllInterrupts();
	if (!Ready)
		ums_console_init();
	WaitFrame();
	Handover = ETrue;
	NKern::RestoreInterrupts(irq);
	}

// --- drawing ---
static void FillRows(TInt aFirstPixelRow, TInt aPixelRows, TUint16 aColour)
	{
	if (Handover)
		return;
	volatile TUint32* p = (volatile TUint32*)(Fb() + aFirstPixelRow * KFbWidth);
	TUint32 w = aColour | ((TUint32)aColour << 16);
	for (TInt i = aPixelRows * KFbWidth / 2; i > 0; --i)
		*p++ = w;
	}

static void DrawChar(TInt aCol, TInt aRow, TUint aChar, TUint16 aColour)
	{
	if (Handover)
		return;
	if (aChar < 0x20 || aChar >= 0x80)
		aChar = '?';
	const TUint8* glyph = KFont + (aChar - 0x20) * 16;
	volatile TUint16* p = Fb() + aRow * 16 * KFbWidth + aCol * 8;
	for (TInt y = 0; y < 16; y++, p += KFbWidth)
		{
		TUint8 bits = glyph[y];
		for (TInt x = 0; x < 8; x++)
			p[x] = (bits & (0x80 >> x)) ? aColour : KColourBg;
		}
	}

// scroll text rows aFirst .. aFirst + aRows - 1 up by one row, and clear the last of them
static void ScrollRows(TInt aFirst, TInt aRows)
	{
	if (Handover)
		return;
	volatile TUint32* dst = (volatile TUint32*)(Fb() + aFirst * 16 * KFbWidth);
	volatile TUint32* src = dst + 16 * KFbWidth / 2;
	for (TInt i = (aRows - 1) * 16 * KFbWidth / 2; i > 0; --i)
		*dst++ = *src++;
	FillRows((aFirst + aRows - 1) * 16, 16, KColourBg);
	}

static void DrawText(TInt aRow, const char* aText, TUint16 aColour)
	{
	FillRows(aRow * 16, 16, KColourBg);
	for (TInt c = 0; c < KCols && aText[c]; c++)
		DrawChar(c, aRow, (unsigned char)aText[c], aColour);
	}

static void CopyText(char* aDst, const char* aSrc)
	{
	TInt i = 0;
	for (; i < KCols && aSrc[i]; i++)
		aDst[i] = aSrc[i];
	aDst[i] = 0;
	}

static char* Decimal(char* aOut, TUint32 aValue)
	{
	char digits[12];
	TInt d = 0;
	do { digits[d++] = (char)('0' + aValue % 10); aValue /= 10; } while (aValue);
	while (d) *aOut++ = digits[--d];
	*aOut = 0;
	return aOut;
	}

// the status line: Idle's text on the left, the line count on the right ("L123"). Drawn on every new line too, so
// the count moves even when the kernel never gets to Idle.
static void DrawStatus()
	{
	char text[KCols + 1];
	TInt n = 0;
	for (; n < KCols && StatusText[n]; n++)
		text[n] = StatusText[n];
	for (; n < KCols; n++)
		text[n] = ' ';
	text[KCols] = 0;
	char count[14];
	count[0] = 'L';
	TInt len = Decimal(count + 1, Lines) - count;
	for (TInt i = 0; i < len; i++)
		text[KCols - len + i] = count[i];
	DrawText(KStatusRow, text, KColourStatus);
	}

// the current screen row is complete: keep it as text
static void CommitRow()
	{
	CurText[Col < KCols ? Col : KCols] = 0;
	if (Lines < (TUint32)KHeadRows)
		CopyText(HeadText[Lines], CurText);
	CopyText(RingText[RingNext], CurText);
	RingNext = (RingNext + 1) % KRingRows;
	if (RingCount < KRingRows)
		++RingCount;
	CurText[0] = 0;
	}

static void NewLine()
	{
	CommitRow();
	Col = 0;
	++Lines;
	DrawStatus();
	if (!Tail)
		{
		if (++Row < KHeadRows)
			return;
		Tail = ETrue;							// the first rows stay as they are from now on
		DrawText(KSepRow, "------ latest lines ------", KColourSep);
		Row = KTailFirst;
		return;
		}
	if (++Row >= KTailFirst + KTailRows)
		{
		ScrollRows(KTailFirst, KTailRows);
		Row = KTailFirst + KTailRows - 1;
		}
	}

static void PutcLocked(TUint aChar)
	{
	ums_usb_putc(aChar);						// the same text to libc_server on the PC (usblog.cpp)
	if (aChar == '\r')
		return;
	if (aChar == '\n')
		{
		NewLine();
		Refresh();
		return;
		}
	if (Col >= KCols)
		NewLine();
	if (aChar < 0x20 || aChar >= 0x80)
		aChar = '?';
	CurText[Col] = (char)aChar;
	DrawChar(Col++, Row, aChar, KColourText);
	}

// --- the boot splash (splash.h, generated by tools/mksplash.ps1) ---
#include "splash.h"

static void DrawSplash()
	{
	volatile TUint16* p = Fb();
	volatile TUint16* end = p + KFbWidth * KFbHeight;
	for (TInt i = 0; i + 1 < KSplashRleWords && p < end; i += 2)
		{
		TUint16 colour = KSplashRle[i + 1];
		for (TInt n = KSplashRle[i]; n > 0 && p < end; --n)
			*p++ = colour;
		}
	}

static void WaitMs(TUint32 aMs);
const TUint32 KSplashMs = 2000;			// the splash stays this long before the kernel goes on (user: 2 s)

// --- the interface ---
// At the start: the splash on the screen, for KSplashMs (the window server's eshell window covers it soon after the
// boot goes on), and from then on the console does not draw (as after the framebuffer driver's handover): its lines
// go to the USB log and are kept as text for a halt, which takes the screen back.
extern "C" void ums_console_init()
	{
	TInt irq = NKern::DisableAllInterrupts();
	DrawSplash();
	Handover = EFalse;
	Refresh();
	Handover = ETrue;
	WaitMs(KSplashMs);
	Col = 0;
	Row = 0;
	Tail = EFalse;
	Lines = 0;
	RingNext = 0;
	RingCount = 0;
	CurText[0] = 0;
	StatusText[0] = 0;
	Ready = ETrue;
	Refresh();
	NKern::RestoreInterrupts(irq);
	}

extern "C" void ums_console_putc(unsigned aChar)
	{
	if (!Ready)
		ums_console_init();
	TInt irq = NKern::DisableAllInterrupts();
	PutcLocked(aChar);
	NKern::RestoreInterrupts(irq);
	}

extern "C" void ums_console_puts(const char* aText)
	{
	if (!Ready)
		ums_console_init();
	TInt irq = NKern::DisableAllInterrupts();
	while (*aText)
		PutcLocked((unsigned char)*aText++);
	NKern::RestoreInterrupts(irq);
	}

extern "C" void ums_console_status(const char* aText)
	{
	if (!Ready)
		ums_console_init();
	TInt irq = NKern::DisableAllInterrupts();
	TInt n = 0;
	for (; n < KCols - 8 && aText[n]; n++)		// leave room for the line count
		StatusText[n] = aText[n];
	StatusText[n] = 0;
	DrawStatus();
	Refresh();
	NKern::RestoreInterrupts(irq);
	}

// the keypad's power key: send what is left of the log, a last line and the byte that makes libc_server exit (so
// log.txt is written out whole; without it, closing libc_server's window loses what it still buffers)
extern "C" void ums_console_close_log()
	{
	TInt irq = NKern::DisableAllInterrupts();
	ums_usb_flush();
	ums_usb_puts("[ums9117] log closed (power key)\n");
	ums_usb_quit();
	NKern::RestoreInterrupts(irq);
	}

extern "C" TUint32 ums_console_lines()
	{
	return Lines;
	}

// busy wait on the 1 kHz system counter (probes/symprobe: always running); works with interrupts off
static void WaitMs(TUint32 aMs)
	{
	volatile TUint32& cnt = Reg32(KHwLinSysCnt + 0x0C);
	TUint32 start = cnt;
	while (cnt - start < aMs) {}
	}

// Stop for good and show the kept rows as pages, for ever:
//   page 1:       the first rows of the boot
//   pages 2..n:   the last rows, oldest first (the fault report is at the end)
// The status line says which page, in red.
extern "C" void ums_console_halt(const char* aReason)
	{
	NKern::DisableAllInterrupts();
	if (!Ready)
		ums_console_init();
	WaitFrame();								// a frame the OS's refresh started
	Handover = EFalse;							// the screen is the console's again
	if (Col)
		CommitRow();							// keep the unfinished row too
	// the log on the PC: the rest of the text, the reason, and the byte that makes libc_server exit
	ums_usb_flush();
	ums_usb_puts("[ums9117] HALT: ");
	ums_usb_puts(aReason ? aReason : "?");
	ums_usb_putc('\n');
	ums_usb_quit();
	TInt tailPages = (RingCount + KPageRows - 1) / KPageRows;
	TInt pages = 1 + tailPages;
	char status[KCols + 1];
	for (;;)
		{
		for (TInt page = 0; page < pages; page++)
			{
			FillRows(0, KFbHeight, KColourBg);
			if (page == 0)
				{
				for (TInt r = 0; r < KHeadRows; r++)
					DrawText(r, HeadText[r], KColourText);
				}
			else
				{
				TInt first = (page - 1) * KPageRows;		// index among the kept rows, oldest = 0
				TInt oldest = (RingNext - RingCount + KRingRows) % KRingRows;
				for (TInt r = 0; r < KPageRows && first + r < RingCount; r++)
					DrawText(r, RingText[(oldest + first + r) % KRingRows], KColourText);
				}
			char* p = status;
			const char* h = "HALT ";
			while (*h) *p++ = *h++;
			p = Decimal(p, page + 1);
			*p++ = '/';
			p = Decimal(p, pages);
			*p++ = ' ';
			for (TInt i = 0; aReason && aReason[i] && p < status + KCols; i++)
				*p++ = aReason[i];
			*p = 0;
			DrawText(KStatusRow, status, KColourHalt);
			Refresh();
			WaitMs(15000);						// 15 s: long enough for a phone camera to focus
			}
		}
	}
