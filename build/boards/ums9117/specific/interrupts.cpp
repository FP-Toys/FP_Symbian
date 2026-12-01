// interrupts.cpp -- the ARM GIC-400 of the UMS9117, behind Symbian's Interrupt API.
//
// FP_Symbian (2026). EPL-1.0. Structure from Syborg's specific/interrupts.cpp (Nokia, EPL-1.0); the GIC code is
// ours, the same sequence as probes/symtick, which delivered timer interrupts on the phone.
//
// Interrupt ids are GIC ids (0-159): SGIs 0-15, PPIs 16-31, SPI n = n + 32. Everything is Group 0, Secure: the
// kernel runs in the Secure world (FPDoom leaves it there), and with GICC_CTLR.FIQEn = 0 Group 0 is signalled as IRQ.

#include "ums9117_priv.h"

SInterruptHandler Ums9117Interrupt::Handlers[KNumGicInts];

void Ums9117Interrupt::Init1()
	{
	__KTRACE_OPT(KBOOT, Kern::Printf("Ums9117Interrupt::Init1()"));

	for (TInt i = 0; i < KNumGicInts; i++)
		{
		Handlers[i].iPtr = (TAny*)i;
		Handlers[i].iIsr = Spurious;
		}

	// Distributor off while it is set up. Everything disabled and not pending: FPDoom leaves id 51 (SPI 19)
	// pending (probes/symtick).
	Reg32(KHwLinGicd + KGicdCtlr) = 0;
	TInt n;
	for (n = 0; n < KNumGicInts / 32; n++)
		{
		Reg32(KHwLinGicd + KGicdIcenabler + 4 * n) = 0xFFFFFFFFu;
		Reg32(KHwLinGicd + KGicdIcpendr + 4 * n) = 0xFFFFFFFFu;
		Reg32(KHwLinGicd + KGicdIgroupr + 4 * n) = 0;		// Group 0
		}
	for (n = 0; n < KNumGicInts / 4; n++)
		Reg32(KHwLinGicd + KGicdIpriorityr + 4 * n) = 0xA0A0A0A0u;
	for (n = 32 / 4; n < KNumGicInts / 4; n++)				// SPIs only: SGI/PPI targets are read-only
		Reg32(KHwLinGicd + KGicdItargetsr + 4 * n) = 0x01010101u;	// to CPU interface 0
	// level-sensitive is the reset value of GICD_ICFGR for SPIs, and what the pike2 needs: left as it is

	Reg32(KHwLinGicc + KGiccPmr) = 0xF0;
	Reg32(KHwLinGicc + KGiccBpr) = 0;
	Reg32(KHwLinGicc + KGiccCtlr) = 1;		// EnableGrp0, FIQEn = 0
	Reg32(KHwLinGicd + KGicdCtlr) = 1;		// EnableGrp0

	Arm::SetIrqHandler((TLinAddr)Ums9117Interrupt::IrqDispatch);
	Arm::SetFiqHandler((TLinAddr)Ums9117Interrupt::FiqDispatch);
	}

void Ums9117Interrupt::Spurious(TAny* anId)
	{
	Kern::Fault("SpuriousInt", (TInt)anId);
	}

EXPORT_C TInt Interrupt::Bind(TInt anId, TIsr anIsr, TAny* aPtr)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::Bind(%d, %x, %x)", anId, anIsr, aPtr));
	if (anId < 0 || anId >= KNumGicInts)
		return KErrArgument;
	SInterruptHandler& h = Ums9117Interrupt::Handlers[anId];
	TInt irq = NKern::DisableAllInterrupts();
	TInt r;
	if (h.iIsr != Ums9117Interrupt::Spurious)
		r = KErrInUse;
	else
		{
		h.iPtr = aPtr;
		h.iIsr = anIsr;
		r = KErrNone;
		}
	NKern::RestoreInterrupts(irq);
	return r;
	}

EXPORT_C TInt Interrupt::Unbind(TInt anId)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::Unbind(%d)", anId));
	if (anId < 0 || anId >= KNumGicInts)
		return KErrArgument;
	SInterruptHandler& h = Ums9117Interrupt::Handlers[anId];
	TInt irq = NKern::DisableAllInterrupts();
	TInt r;
	if (h.iIsr == Ums9117Interrupt::Spurious)
		r = KErrGeneral;
	else
		{
		Reg32(KHwLinGicd + KGicdIcenabler + 4 * (anId >> 5)) = 1u << (anId & 31);
		h.iPtr = (TAny*)anId;
		h.iIsr = Ums9117Interrupt::Spurious;
		r = KErrNone;
		}
	NKern::RestoreInterrupts(irq);
	return r;
	}

EXPORT_C TInt Interrupt::Enable(TInt anId)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::Enable(%d)", anId));
	if (anId < 0 || anId >= KNumGicInts)
		return KErrArgument;
	if (Ums9117Interrupt::Handlers[anId].iIsr == Ums9117Interrupt::Spurious)
		return KErrNotReady;
	Reg32(KHwLinGicd + KGicdIsenabler + 4 * (anId >> 5)) = 1u << (anId & 31);
	return KErrNone;
	}

EXPORT_C TInt Interrupt::Disable(TInt anId)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::Disable(%d)", anId));
	if (anId < 0 || anId >= KNumGicInts)
		return KErrArgument;
	Reg32(KHwLinGicd + KGicdIcenabler + 4 * (anId >> 5)) = 1u << (anId & 31);
	return KErrNone;
	}

EXPORT_C TInt Interrupt::Clear(TInt anId)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::Clear(%d)", anId));
	if (anId < 0 || anId >= KNumGicInts)
		return KErrArgument;
	Reg32(KHwLinGicd + KGicdIcpendr + 4 * (anId >> 5)) = 1u << (anId & 31);
	return KErrNone;
	}

EXPORT_C TInt Interrupt::SetPriority(TInt anId, TInt aPriority)
	{
	__KTRACE_OPT(KHARDWARE, Kern::Printf("Interrupt::SetPriority(%d, %d)", anId, aPriority));
	(void)anId; (void)aPriority;
	return KErrNotSupported;
	}
