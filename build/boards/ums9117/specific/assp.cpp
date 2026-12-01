// assp.cpp -- the UMS9117 variant (Asic) for the Nokia 215 4G.
//
// FP_Symbian (2026). EPL-1.0. Structure from Syborg's specific/assp.cpp and syborg.cpp (Nokia, EPL-1.0).
//
// What differs from Syborg:
//   - interrupts: the GIC-400 (interrupts.cpp), not Syborg's SIC;
//   - tick: the Spreadtrum pike2 timer at 32768 Hz, load 33 -> 1007 us (probes/symtick), not Syborg's 1 MHz timer;
//     the ARM generic timer does not run on this SoC (probes/symprobe: CNTFRQ = 0);
//   - debug output: a text console on the LCD (console.cpp), not a UART;
//   - Idle: before waiting for an interrupt, redraws the bottom line of the screen once a second with the tick
//     count, so a running kernel is visible on the phone.

#include "ums9117_priv.h"
#include <hal_data.h>

GLDEF_D Ums9117 TheVariant;

extern void Ums9117WFIIdle();

DECLARE_STANDARD_ASSP()

EXPORT_C Asic* VariantInitialise()
	{
	return &TheVariant;
	}

EXPORT_C Ums9117::Ums9117()
	{
	}

EXPORT_C TMachineStartupType Ums9117::StartupReason()
	{
	return EStartupColdReset;
	}

EXPORT_C void Ums9117::Init1()
	{
	ums_console_puts("[ums9117] Init1: GIC-400\n");
	Ums9117Interrupt::Init1();
	}

EXPORT_C void Ums9117::Init3()
	{
	ums_console_puts("[ums9117] Init3: tick on pike2\n");
	NTimerQ& m = *(NTimerQ*)NTimerQ::TimerAddress();
	m.iRounding = -5;

	TInt r = Interrupt::Bind(KIntIdPike2, Ums9117Interrupt::MsTimerTick, &m);
	if (r != KErrNone)
		Kern::Fault("BindMsTick", r);

	// the pike2 clock gates are off after FPDoom (probes/symtick)
	Reg32(KHwLinAonApb + KAonApbEb0Set) = KAonPike2GateBit;
	Reg32(KHwLinAonApb + KAonApbClkEb0Set) = KAonPike2GateBit;

	// stop, clear, load, periodic + interrupt
	Reg32(KHwLinPike2 + KPike2Ctl) &= ~(KPike2CtlEnable | KPike2CtlPeriodic);
	Reg32(KHwLinPike2 + KPike2Int) = KPike2IntClear;
	Reg32(KHwLinPike2 + KPike2Load) = KTickLoad;
	Reg32(KHwLinPike2 + KPike2Int) = KPike2IntEnable;

	r = Interrupt::Enable(KIntIdPike2);
	if (r != KErrNone)
		Kern::Fault("EnbMsTick", r);

	Reg32(KHwLinPike2 + KPike2Ctl) |= KPike2CtlPeriodic | KPike2CtlEnable;
	ums_console_puts("[ums9117] Init3 done\n");
	}

// "tick 12345  12 s" on the bottom line, once a second
static void Heartbeat()
	{
	static TUint32 LastSecond = 0xFFFFFFFFu;
	TUint32 ticks = NKern::TickCount();
	TUint32 seconds = (TUint32)(((TUint64)ticks * KMsTickPeriodUs) / 1000000u);
	if (seconds == LastSecond)
		return;
	LastSecond = seconds;
	char text[40];
	char digits[12];
	TInt n = 0, d;
	const char* label = "tick ";
	while (*label) text[n++] = *label++;
	d = 0; do { digits[d++] = (char)('0' + ticks % 10); ticks /= 10; } while (ticks);
	while (d) text[n++] = digits[--d];
	text[n++] = ' '; text[n++] = ' ';
	d = 0; do { digits[d++] = (char)('0' + seconds % 10); seconds /= 10; } while (seconds);
	while (d) text[n++] = digits[--d];
	text[n++] = ' '; text[n++] = 's';
	text[n] = 0;
	ums_console_status(text);
	}

EXPORT_C void Ums9117::Idle()
	{
	Heartbeat();
	TInt irq = NKern::DisableAllInterrupts();
	Ums9117WFIIdle();
	NKern::RestoreInterrupts(irq);
	}

EXPORT_C void Ums9117::DebugOutput(TUint aLetter)
	{
	ums_console_putc(aLetter);
	}

EXPORT_C TInt Ums9117::MsTickPeriod()
	{
	return KMsTickPeriodUs;
	}

// no RTC driver yet
EXPORT_C TInt Ums9117::SystemTimeInSecondsFrom2000(TInt& /*aTime*/)
	{
	return KErrNone;
	}

EXPORT_C TInt Ums9117::SetSystemTimeInSecondsFrom2000(TInt /*aTime*/)
	{
	return KErrNone;
	}

// ns per iteration of Kern::NanoWait's loop: 2 cycles; at 768 MHz to 1 GHz that is 2-2.6 ns. Rounded up, so waits
// are never shorter than asked.
EXPORT_C TUint32 Ums9117::NanoWaitCalibration()
	{
	return 3;
	}

TInt Ums9117::VariantHal(TInt aFunction, TAny* a1, TAny* /*a2*/)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Ums9117::VariantHal(%d)", aFunction));
	switch (aFunction)
		{
		case EVariantHalVariantInfo:
			{
			TVariantInfoV01Buf infoBuf;
			TVariantInfoV01& info = infoBuf();
			const TInt KMachineUid_Ums9117 = 0x09117001;	// same as CFG_HWVD (config.inc)
			info.iRomVersion = Epoc::RomHeader().iVersion;
			info.iMachineUniqueId = (TInt64(KMachineUid_Ums9117) << 32);
			info.iLedCapabilities = 0;
			info.iProcessorClockInKHz = 1000000;
			info.iSpeedFactor = 0;
			Kern::InfoCopy(*(TDes8*)a1, infoBuf);
			return KErrNone;
			}
		case EVariantHalDebugPortSet:
			{
			// one "port": the screen console
			TUint32 thePort = (TUint32)a1;
			if (thePort != 0 && thePort != (TUint32)KNullDebugPort)
				return KErrNotSupported;
			Kern::SuperPage().iDebugPort = thePort;
			return KErrNone;
			}
		case EVariantHalDebugPortGet:
			{
			TUint32 thePort = Kern::SuperPage().iDebugPort;
			kumemput32(a1, &thePort, sizeof(TUint32));
			return KErrNone;
			}
		case EVariantHalSwitches:
		case EVariantHalLedMaskGet:
			{
			TUint32 x = 0;
			kumemput32(a1, &x, sizeof(x));
			return KErrNone;
			}
		case EVariantHalLedMaskSet:
			return KErrNone;
		case EVariantHalCustomRestartReason:
			{
			TInt x = Kern::SuperPage().iHwStartupReason;
			kumemput32(a1, &x, sizeof(TInt));
			return KErrNone;
			}
		default:
			return KErrNotSupported;
		}
	}

TPtr8 Ums9117::MachineConfiguration()
	{
	return TPtr8((TUint8*)&Kern::MachineConfig(), 40, 40);
	}
