// usblog.cpp -- the console's lines, sent to libc_server on the PC over the USB connection FPDoom opened.
//
// FP_Symbian (2026). EPL-1.0. The transfer is FPDoom's usb_write (ums9117/usbio.c) and the message format FPDoom's
// _debug_msg (fpdoom/libc.c), both public domain.
//
// Why: the phone's camera cannot focus on the LCD reliably, and the kernel's fault report is long. libc_server
// prints every CMD_MESSAGE as "!!! <text>" to its standard output, which run_symboot.bat redirects to log.txt.
// At a halt (ums_usb_quit) a byte that is not a command makes libc_server stop ("unknown command" -> exit(1)); exit
// flushes its output, so log.txt is complete. (Before this, the log was empty: libc_server never exited by itself.)
//
// Only sending: CMD_MESSAGE has no reply. Every transfer waits at most 1 s for the DMA to finish; if it does not
// (no PC, cable out), USB is given up for good, so the kernel never hangs on it.
// Called with interrupts disabled (from the console).

#include "ums9117_priv.h"

struct SUsbTrans					// FPDoom usb_trans_t
	{
	TUint32 iPtr;					// physical address of the data
	TUint16 iLen1;					// 0x20
	TUint16 iLen2;					// length
	TUint32 iFlags;					// 5
	};

const TInt KLineMax = 200;			// longer lines are sent in pieces
const TInt KMsgMax = 255;			// CMD_MESSAGE length is one byte

static TBool UsbDead;
static char Line[KLineMax];
static TInt LineLen;

// FPDoom fastchk16
static TUint Checksum(TUint aCrc, const TUint8* aSrc, TInt aLen)
	{
	while (aLen > 1)
		{
		aCrc += aSrc[1] << 8 | aSrc[0];
		aSrc += 2;
		aLen -= 2;
		}
	if (aLen)
		aCrc += *aSrc;
	aCrc = (aCrc >> 16) + (aCrc & 0xFFFF);
	aCrc += aCrc >> 16;
	return aCrc & 0xFFFF;
	}

static TUint32 SysCnt()
	{
	return Reg32(KHwLinSysCnt + 0x0C);	// 1 kHz
	}

// FPDoom usb_write, with the descriptor and the data in the reserved, uncached region
static void UsbSend(const TUint8* aData, TInt aLen)
	{
	if (UsbDead || aLen <= 0 || aLen > KUsbDmaMax - 16)
		return;
	volatile SUsbTrans* tr = (volatile SUsbTrans*)KUsbDmaLin;
	volatile TUint8* buf = (volatile TUint8*)(KUsbDmaLin + 16);
	for (TInt i = 0; i < aLen; i++)
		buf[i] = aData[i];
	tr->iPtr = KUsbDmaPhys + 16;
	tr->iLen1 = 0x20;
	tr->iLen2 = (TUint16)aLen;
	tr->iFlags = 5;

	Reg32(KHwLinUsbEp5 + 8) |= 4;
	Reg32(KHwLinUsbEp5 + 0x14) = KUsbDmaPhys;
	Reg32(KHwLinUsbEp5 + 4) |= 1;
	TUint32 start = SysCnt();
	TUint32 a;
	while (!((a = Reg32(KHwLinUsbEp5 + 8)) & (1u << 18)))
		{
		if (SysCnt() - start > 1000)
			{
			UsbDead = ETrue;			// nobody is reading: stop trying
			return;
			}
		}
	Reg32(KHwLinUsbEp5 + 8) = a | (1u << 26);
	}

// one CMD_MESSAGE: { 0x80, length, checksum (LE) } + text (FPDoom _debug_msg)
static void SendMessage(const char* aText, TInt aLen)
	{
	if (aLen > KMsgMax)
		aLen = KMsgMax;
	TUint8 pkt[4 + KMsgMax];
	TUint hdr = KCmdMessage | (aLen << 8);
	TUint chk = Checksum(KChecksumInit + hdr, (const TUint8*)aText, aLen);
	pkt[0] = (TUint8)hdr;
	pkt[1] = (TUint8)(hdr >> 8);
	pkt[2] = (TUint8)chk;
	pkt[3] = (TUint8)(chk >> 8);
	for (TInt i = 0; i < aLen; i++)
		pkt[4 + i] = (TUint8)aText[i];
	UsbSend(pkt, 4 + aLen);
	}

extern "C" void ums_usb_flush()
	{
	if (LineLen)
		SendMessage(Line, LineLen);
	LineLen = 0;
	}

extern "C" void ums_usb_putc(unsigned aChar)
	{
	if (aChar == '\r')
		return;
	if (aChar == '\n')
		{
		// an empty line is sent too ("!!! "), so the log keeps the console's blank lines
		SendMessage(Line, LineLen);
		LineLen = 0;
		return;
		}
	if (aChar < 0x20 || aChar >= 0x7F)
		aChar = '?';
	Line[LineLen++] = (char)aChar;
	if (LineLen == KLineMax)
		ums_usb_flush();
	}

extern "C" void ums_usb_puts(const char* aText)
	{
	while (*aText)
		ums_usb_putc((unsigned char)*aText++);
	}

// the last message, then the byte that makes libc_server exit (and so write out log.txt)
extern "C" void ums_usb_quit()
	{
	ums_usb_flush();
	TUint8 quit = (TUint8)KCmdQuit;
	UsbSend(&quit, 1);
	UsbDead = ETrue;			// nobody reads any more: do not wait 1 s on the next line
	}
