// ums9117_priv.h -- the variant's classes.
//
// FP_Symbian (2026). EPL-1.0. Structure from Syborg's specific/syborg_priv.h (Nokia, EPL-1.0).

#ifndef __UMS9117_PRIV_H__
#define __UMS9117_PRIV_H__

#include <e32const.h>
#include <arm.h>
#include <assp.h>
#include "ums9117.h"

class Ums9117Interrupt : public Interrupt
	{
public:
	static void IrqDispatch();
	static void FiqDispatch();
	static void Init1();
	static void Spurious(TAny* anId);
	static void MsTimerTick(TAny* aPtr);

	static SInterruptHandler Handlers[KNumGicInts];
	};

class Ums9117 : public Asic
	{
public:
	IMPORT_C Ums9117();

public:
	// initialisation
	IMPORT_C virtual TMachineStartupType StartupReason();
	IMPORT_C virtual void Init1();
	IMPORT_C virtual void Init3();

	// power management
	IMPORT_C virtual void Idle();

	IMPORT_C virtual void DebugOutput(TUint aChar);

	// timing
	IMPORT_C virtual TInt MsTickPeriod();
	IMPORT_C virtual TInt SystemTimeInSecondsFrom2000(TInt& aTime);
	IMPORT_C virtual TInt SetSystemTimeInSecondsFrom2000(TInt aTime);
	IMPORT_C virtual TUint32 NanoWaitCalibration();

	// HAL
	virtual TInt VariantHal(TInt aFunction, TAny* a1, TAny* a2);

	// machine configuration
	virtual TPtr8 MachineConfiguration();
	};

GLREF_D Ums9117 TheVariant;

// the screen console (console.cpp): the 215 has no UART
extern "C" void ums_console_init();
extern "C" void ums_console_putc(unsigned aChar);
extern "C" void ums_console_puts(const char* aText);
extern "C" void ums_console_status(const char* aText);	// the bottom line, redrawn in place
extern "C" TUint32 ums_console_lines();
extern "C" void ums_console_halt(const char* aReason);	// never returns: shows the kept lines as pages
extern "C" void ums_console_handover();					// the OS's framebuffer driver takes the screen
extern "C" void ums_console_close_log();				// the rest of the log, then libc_server exits
extern "C" TBool ums_lcd_frame(TPhysAddr aBase);		// start the next LCD frame, from aBase, if the last is done (ETrue: started)
extern "C" TBool ums_lcd_busy();						// a frame is still being sent (the LCDC reads its buffer)

// the framebuffer driver (lcd.cpp): the display HAL group, the periodic LCD refresh
extern "C" void ums_lcd_init();

// the keys (keypad.cpp): polled, multi-tap letters, Kern::AddEvent
extern "C" void ums_keypad_init();

// the console over USB to libc_server (usblog.cpp)
extern "C" void ums_usb_putc(unsigned aChar);
extern "C" void ums_usb_puts(const char* aText);
extern "C" void ums_usb_flush();
extern "C" void ums_usb_quit();			// makes libc_server exit, so it writes log.txt out

#endif  // __UMS9117_PRIV_H__
