// ekern_seam.cpp -- the modern-toolchain glue for linking the from-source EKA2 kernel. Everything here bridges a
// difference between the 2010 RVCT/GCCE build and our arm-none-eabi EABI toolchain, or hooks the Syborg board's
// built-in drivers in where a ROM would have loaded them from files; none of it is Symbian logic.
//
// FP_Symbian (2026): the ums9117 copy of Phorepoc symbian-2010 kernel/ekern_seam.cpp (EPL-1.0), at commit
// aed9b5cc761c7ea4dfad24b09b20e57289c91328. Changes, all marked "ums9117:" below:
//   a. ekseam_puts/puthex write to the screen console (specific/console.cpp), not to Syborg's UART at C6006004:
//      on the 215 that linear address is inside the AP register bank (phys 20006004).
//   b. HwInit0 clears the screen and starts the console first.
//   c. the entry trampoline does not write its marker to the UART address; it branches straight to _E32Startup.
//   d. K::StartKernelServer does not bring up Syborg's framebuffer, media and input drivers (they are not linked);
//      it brings up locmedia with the kernel's internal RAM drive instead (ekern_media_glue.cpp).
//   e. K::Fault / Kern::Fault print the CPU's fault registers (DFSR, DFAR, IFSR, IFAR, CPSR) and the caller, then
//      STOP (ums_console_halt: the kept console lines as pages on the screen) instead of going on into the real
//      fault path. The first kernel run on the phone faulted and then printed ~2000 lines in a loop.
//
//  1. Name-mangling aliases: the hand-written .cia files reference GCC2-mangled names (Foo__Fv) but the .cpp define
//     the same functions with EABI mangling (_Z...). They are mapped at link time with `ld --defsym`
//     (kernel/link_ekern.sh): Des8PanicBadDesType__Fv, Des8PanicPosOutOfRange__Fv, Check__14DBTraceFilter2Ul and
//     _ZN1K9MsgInfoE (the .cia's spelling of K::MsgInfo).
//  2. Sized operator delete (_ZdlPvj): modern GCC emits calls to the C++14 sized delete, which Symbian's gcchelp.cpp
//     (unsized _ZdlPv only) doesn't provide -> forward it. __cxa_pure_virtual likewise.
//  3. HwInit0(): the uniprocessor early hardware-init hook is `extern` in nk_entry.cia but has no definition in the
//     2010 source. Its job here is PP::InitSuperPageFromRom, which kernel/arm/k_entry.cia (kc_exe.lib, used by real
//     ekern builds) would have called.
//  4. TDesC8::Mid(TInt,TInt): the hand-written naked .cia is miscompiled by modern GCC; replaced by plain C++.
//  5. The kernel extensions and the first user process: P::StartExtensions has nothing to start (the drivers
//     are linked into ekern), K::StartKernelServer starts the file server.
//  6. The variant "DLL" entry, the MMU domain default, the entry trampoline.
//  7. A small trace: a line per user process created, per thread panic and per kernel fault.

#include <e32def.h>
#include <kernel/kern_priv.h>
#include <memmodel.h>

// --- crash-monitor stubs (the exmon module is a separate ROM component) -----------------
__asm__(
  ".global TheMonitorPtr\n .data\n .balign 4\n TheMonitorPtr: .word 0\n .text\n"
);
extern "C" void _ZN7Monitor5LeaveEi() {}

// --- 2. sized operator delete -> unsized ------------------------------------------------
void operator delete(TAny* aPtr) __NO_THROW;              // provided by gcchelp.cpp
void operator delete(TAny* aPtr, TUint /*aSize*/) __NO_THROW { operator delete(aPtr); }
void operator delete[](TAny* aPtr) __NO_THROW;
void operator delete[](TAny* aPtr, TUint /*aSize*/) __NO_THROW { operator delete[](aPtr); }

// The kernel objects reference __cxa_pure_virtual weakly; with no definition an abstract class's vtable slot holds 0
// and a pure virtual call jumps to address 0. Name the caller and fault properly.
extern "C" void ekseam_puts(const char* s);
extern "C" void ekseam_puthex(unsigned v);
extern "C" void __cxa_pure_virtual()
	{
	ekseam_puts("[EKERN] *** PURE VIRTUAL CALL from LR=");
	ekseam_puthex((unsigned)(unsigned long)__builtin_return_address(0));
	Kern::Fault("PURE-VIRTUAL", 0);
	}

// --- serial output -> ums9117: the screen console (change a) ------------------------------
extern "C" void ums_console_init();
extern "C" void ums_console_putc(unsigned aChar);
extern "C" void ums_console_puts(const char* aText);
extern "C" void ekseam_puts(const char* s)
	{
	ums_console_puts(s);
	}
extern "C" void ekseam_puthex(unsigned v)
	{
	char buf[12]; int n=0;
	buf[n++]='0'; buf[n++]='x';
	for (int i=28;i>=0;i-=4){ unsigned d=(v>>i)&0xF; buf[n++] = d<10 ? '0'+d : 'a'+d-10; }
	buf[n++]='\n'; buf[n]=0;
	ums_console_puts(buf);
	}

// --- 4. TDesC8::Mid(TInt,TInt) -------------------------------------------------------------
// The hand-written naked EABI Mid(aPos,aLength) returns TPtrC8 by sret (r0=&ret, r1=this, r2=aPos, r3=aLength).
// Modern GCC injects `mov r3,r0` at entry (stashing the sret pointer so it can `mov r0,r3` on return, per the C++
// memory-return ABI) -- but that CLOBBERS r3, which the naked asm uses as the incoming aLength. The result is a
// malformed TPtrC8 (DProcess::Create's kernel-process name descriptor: ValidateName panics the initial thread). Only
// the 3-arg Mid is affected (Left/Right/Mid(aPos) put their last arg in r2). A correct plain-C++ replacement,
// callers redirected with `ld --wrap`.
extern "C" const unsigned char* _ZNK6TDesC83PtrEv(const void* aThis);  // TDesC8::Ptr() const
extern "C" void __wrap__ZNK6TDesC83MidEii(unsigned* aRet, const void* aThis, int aPos, int aLength)
	{
	aRet[0] = (unsigned)aLength | 0x10000000u;                              // length | (EPtrC<<28)
	aRet[1] = (unsigned)(unsigned long)(_ZNK6TDesC83PtrEv(aThis) + aPos);   // Ptr() + aPos
	}

// --- 3. HwInit0 early hook -----------------------------------------------------------------
// Our entry is nkern's nk_entry.cia _E32Startup, which stores RomHeaderAddress/SuperPageAddress but -- unlike
// kernel/arm/k_entry.cia -- never calls PP::InitSuperPageFromRom. Without it the superpage iDebugMask (kernel and
// user trace masks), kernel config flags, BTrace filter and disabled capabilities are never copied from the ROM
// header. Call it here, with the same pre-constructor timing as k_entry.
extern "C" unsigned long RomHeaderAddress;
extern "C" unsigned long SuperPageAddress;
extern "C" void _ZN2PP20InitSuperPageFromRomEmm(unsigned long, unsigned long);   // PP::InitSuperPageFromRom
extern "C" void HwInit0()
	{
	ums_console_init();                                                         // ums9117: change b
	ekseam_puts("[EKERN] HwInit0: Symbian kernel\nrunning on the Nokia 215\n");
	_ZN2PP20InitSuperPageFromRomEmm(RomHeaderAddress, SuperPageAddress);
	}

// --- 5. extensions and the first user process -------------------------------------------------
// P::StartExtensions builds `new RArray<SExtInit1EntryPoint>(--K::ExtensionCount)` as the extension entry-point
// array. K::ExtensionCount = number of ROM kernel extensions counted in P::CreateVariant (incl. the variant); the
// pre-decrement excludes the variant. Our ROM carries ONLY the variant (the drivers are linked into ekern), so the
// count is 1 -> --==0 -> RArray granularity 0 trips RArrayBase's `aGranularity>0` assert (panic TCdtPanic 127),
// killing the system-critical supervisor thread. With no non-variant extensions there is nothing to start: skip.
extern "C" { extern int _ZN1K14ExtensionCountE; }
extern "C" void __real__ZN1P15StartExtensionsEv();
extern "C" void __wrap__ZN1P15StartExtensionsEv()
	{
	if (_ZN1K14ExtensionCountE <= 1)
		return;
	__real__ZN1P15StartExtensionsEv();
	}

// exstart.cpp is linked into ekern (StartSecondary + StartSecondaryDfc + InitExtension). Normally a kernel extension
// whose Init1 enqueues StartSecondaryDfc on SvMsgQ; the supervisor DFC loop then runs StartSecondary ->
// Kern::ProcessCreate + Resume of the ROM's iSecondaryFile (the file server). StartSecondaryDfc's global constructor
// runs at kernel static-init, before SvMsgQ exists, so its DfcQ would be bound to NULL and Enque() is a no-op. Just
// call StartSecondary directly from here: we are already on the supervisor thread, the context the DFC would run in.
// ums9117 (change d): the built-in drivers are the board's framebuffer (specific/lcd.cpp: the display HAL group,
// takes the screen from the console), its keys (specific/keypad.cpp: Kern::AddEvent) and local media with drive C:
// (ekern_media_glue.cpp, specific/memdisk.cpp).
extern "C" void _Z14StartSecondaryPv(void*);
extern "C" void ums_lcd_init();               // specific/lcd.cpp
extern "C" void ums_keypad_init();            // specific/keypad.cpp
extern "C" void ekseam_load_media_drivers();  // ekern_media_glue.cpp: locmedia (ELOCD) + memdisk -> drive C:
extern "C" void __real__ZN1K17StartKernelServerEv();
extern "C" void __wrap__ZN1K17StartKernelServerEv()
	{
	ums_lcd_init();
	ums_keypad_init();
	ekseam_load_media_drivers();
	ekseam_puts("[EKERN] starting the file server\n");
	_Z14StartSecondaryPv(0);
	__real__ZN1K17StartKernelServerEv();
	}

// --- 7. trace ----------------------------------------------------------------------------------
// DProcess::Create: one "[proc] create <name>" line per process (the root name inside the process file name).
extern "C" int __real__ZN8DProcess6CreateEiR18TProcessCreateInfoP5HBuf8(void*, int, void*, void*);
extern "C" int __wrap__ZN8DProcess6CreateEiR18TProcessCreateInfoP5HBuf8(void* a, int b, void* c, void* d)
	{
	if (c)
		{
		const TProcessCreateInfo& ci = *(const TProcessCreateInfo*)c;
		const TInt off = ci.iRootNameOffset, len = ci.iRootNameLength;
		if (off >= 0 && len > 0 && off + len <= ci.iFileName.Length() && len < 60)
			{
			char nm[64];
			for (TInt i = 0; i < len; ++i)
				nm[i] = (char)ci.iFileName[off + i];
			nm[len] = '\n'; nm[len + 1] = 0;
			// ums9117: a process restarted in a loop (the first run with the window server: 28863 x ESHELL.EXE)
			// would flood the log; the first 400 creates, then every 1000th with its number (40 until 2026-12-09: a
			// session of the user's on the phone passed it, and the log looked as if no application had started since)
			static TUint32 Creates = 0;
			++Creates;
			if (Creates <= 400 || Creates % 1000 == 0)
				{
				if (Creates > 400)
					{ ekseam_puts("[proc] #"); ekseam_puthex(Creates); }
				ekseam_puts("[proc] create "); ekseam_puts(nm);
				}
			}
		}
	return __real__ZN8DProcess6CreateEiR18TProcessCreateInfoP5HBuf8(a, b, c, d);
	}

// DThread::Die: a panicking thread, with its category and reason. ums9117: also the first 400 other ends of a
// thread (kill/terminate), whatever the reason (0 too: ESHELL may just return), to see why a process ends by itself
// (ESHELL, restarted in a loop by the window server).
extern "C" void __real__ZN7DThread3DieE9TExitTypeiRK6TDesC8(void*, int, int, void*);
extern "C" void __wrap__ZN7DThread3DieE9TExitTypeiRK6TDesC8(void* a, int b, int c, void* d)
	{
	static TInt OtherEnds = 0;
	if (a && b != EExitPanic && OtherEnds < 400)
		{
		++OtherEnds;
		TBuf8<96> fn;
		((DThread*)a)->FullName(fn);
		fn.Append('\0');
		ekseam_puts(b == EExitKill ? "[EKERN] exit (kill) '" : "[EKERN] exit (terminate) '");
		ekseam_puts((const char*)fn.Ptr());
		ekseam_puts("' reason=");
		ekseam_puthex((unsigned)c);
		}
	if (b == EExitPanic && a)
		{
		TBuf8<96> fn;
		((DThread*)a)->FullName(fn);
		fn.Append('\0');
		ekseam_puts("[EKERN] panic in '"); ekseam_puts((const char*)fn.Ptr()); ekseam_puts("'");
		if (d)
			{
			const TDesC8& cat = *(const TDesC8*)d;
			TBuf8<40> k;
			k.Copy(cat.Left(Min(cat.Length(), 38)));
			k.Append('\0');
			ekseam_puts(" category='"); ekseam_puts((const char*)k.Ptr()); ekseam_puts("'");
			}
		ekseam_puts(" reason="); ekseam_puthex((unsigned)c);
		}
	__real__ZN7DThread3DieE9TExitTypeiRK6TDesC8(a, b, c, d);
	}

// ums9117: IPC completions with an error. ESHELL ended with KErrGeneral (-2) from Console::NewL (econswserv: the
// window server, fbserv), so: the first KIpcTraceMax messages a server completes with a negative reason, with the
// server thread, the function number and the client thread. The exec table (kernel/arm/cexec.cia) points at
// _asm_exec_MessageComplete, entered with r0 = the RMessageK, r1 = the reason, ip = the message's function and the
// system lock held (cipc.cia); the wrapper saves those, logs, and goes on into the real one.
const TInt KIpcTraceMax = 60;
extern "C" void ekseam_ipc_error(TInt aFunction, TInt aReason, RMessageK* aMsg)
	{
	static TInt Traced = 0;
	if (aReason >= 0 || Traced >= KIpcTraceMax)
		return;
	// the everyday ones (looking for files and drives that are not there): KErrNotFound, KErrAlreadyExists,
	// KErrPathNotFound, KErrNotReady, KErrEof, KErrBadName
	if (aReason == KErrNotFound || aReason == KErrAlreadyExists || aReason == KErrPathNotFound ||
			aReason == KErrNotReady || aReason == KErrEof || aReason == KErrBadName)
		return;
	++Traced;
	TBuf8<96> server;
	TheCurrentThread->FullName(server);
	server.Append('\0');
	ekseam_puts("[ipc] '"); ekseam_puts((const char*)server.Ptr());
	ekseam_puts("' fn="); ekseam_puthex((unsigned)aFunction);
	ekseam_puts("[ipc]   r="); ekseam_puthex((unsigned)aReason);
	DThread* client = aMsg ? aMsg->Thread() : NULL;
	if (client)
		{
		TBuf8<96> name;
		client->FullName(name);
		name.Append('\0');
		ekseam_puts("[ipc]   client '"); ekseam_puts((const char*)name.Ptr()); ekseam_puts("'\n");
		}
	}
__asm__(
	".text\n"
	".global __wrap__asm_exec_MessageComplete\n"
	"__wrap__asm_exec_MessageComplete:\n"
	"	stmfd sp!, {r0-r3, r12, lr}\n"
	"	mov r2, r0\n"				// the message
	"	mov r0, r12\n"				// the function (r1 is already the reason)
	"	bl ekseam_ipc_error\n"
	"	ldmfd sp!, {r0-r3, r12, lr}\n"
	"	b __real__asm_exec_MessageComplete\n"
);

// K::Fault / Kern::Fault: the fault reason and the caller (the crash monitor is stubbed, so a fault otherwise just
// halts silently).
// ums9117 (change e): then the CPU's fault status/address registers, and a halt that shows the console lines as
// pages. The real fault path is not entered.
extern "C" void ums_console_halt(const char* aReason);
static void ekseam_fault_regs()
	{
	unsigned dfsr, dfar, ifsr, ifar, cpsr;
	__asm__ volatile("mrc p15, 0, %0, c5, c0, 0" : "=r"(dfsr));		// data fault status
	__asm__ volatile("mrc p15, 0, %0, c6, c0, 0" : "=r"(dfar));		// data fault address
	__asm__ volatile("mrc p15, 0, %0, c5, c0, 1" : "=r"(ifsr));		// instruction fault status
	__asm__ volatile("mrc p15, 0, %0, c6, c0, 2" : "=r"(ifar));		// instruction fault address
	__asm__ volatile("mrs %0, cpsr" : "=r"(cpsr));
	ekseam_puts("DFSR="); ekseam_puthex(dfsr);
	ekseam_puts("DFAR="); ekseam_puthex(dfar);
	ekseam_puts("IFSR="); ekseam_puthex(ifsr);
	ekseam_puts("IFAR="); ekseam_puthex(ifar);
	ekseam_puts("CPSR="); ekseam_puthex(cpsr);
	}
extern "C" void __real__ZN1K5FaultENS_6TFaultE(int);
extern "C" void __wrap__ZN1K5FaultENS_6TFaultE(int aFault)
	{
	ekseam_puts("\n[EKERN] *** K::Fault reason="); ekseam_puthex((unsigned)aFault);
	ekseam_puts("[EKERN]     called from LR="); ekseam_puthex((unsigned)(unsigned long)__builtin_return_address(0));
	ekseam_fault_regs();
	ums_console_halt("K::Fault");
	}
extern "C" void __real__ZN4Kern5FaultEPKci(const char*, int);
extern "C" void __wrap__ZN4Kern5FaultEPKci(const char* cat, int reason)
	{
	ekseam_puts("\n[EKERN] *** Kern::Fault: ");
	ekseam_puts(cat ? cat : "(null)");
	ekseam_puts(" reason="); ekseam_puthex((unsigned)reason);
	ekseam_puts("[EKERN]     called from LR="); ekseam_puthex((unsigned)(unsigned long)__builtin_return_address(0));
	ekseam_fault_regs();
	ums_console_halt("Kern::Fault");
	}

// --- 6. entry trampoline ----------------------------------------------------------------------
// The ROM image's iEntryPoint. ums9117 (change c): Phorepoc's version writes a marker to the Syborg UART's virtual
// address first; here that address is inside the AP register bank, so it just branches to the real _E32Startup
// (r0/r1 = aRomHeader/aSuperPage untouched). The first line on the screen comes from HwInit0.
extern "C" void _E32Startup(unsigned, unsigned);
extern "C" __attribute__((naked, used)) void _ekern_entry()
	{
	__asm__ volatile("b     _E32Startup\n");
	}

// --- variant DLL entry (_E32Dll) ----------------------------------------------------------
// The variant's code (VariantInitialise/AsicInitialise/Ums9117::*) is statically linked into ekern, so the ROM
// "variant file" is just a TRomImageHeader whose export table points at those ekern functions and whose iEntryPoint
// is this minimal _E32Dll. InitData calls it with KModuleEntryReasonVariantInit0; the return value is the mode
// bitmask A::CreateVariant uses for staged VariantInitialise(i) calls (0 = just create the Asic via ordinal 1).
// CHECK_ROM_ENTRY_POINT only checks the header iFlags (Eka2), not this code, so a plain function suffices.
extern "C" { TInt __Variant_Flags__ = 0; }
extern "C" int _variant_e32dll(int /*aReason*/) { return __Variant_Flags__; }
extern "C" int _E32Dll(int /*aReason*/) { return 0; }

// --- MMU domain-access default (multiple model) ---------------------------------------------
// Arm::DefaultDomainAccess -- supervisor is a client of domain 0 (KSupervisorInitialDomainAccess).
namespace Arm { extern TUint32 DefaultDomainAccess; TUint32 DefaultDomainAccess = 0x00000001u; }
