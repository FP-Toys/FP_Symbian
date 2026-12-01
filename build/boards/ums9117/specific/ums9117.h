// ums9117.h -- the Unisoc UMS9117 (Nokia 215 4G, 2024) as the kernel variant sees it.
//
// FP_Symbian (2026). EPL-1.0. Structure from Syborg's specific/syborg.h (Nokia, EPL-1.0); the contents are ours.
//
// Linear addresses: the bootstrap maps the hardware banks in GetHwBanks order from KPrimaryIOBase (0xC6000000),
// each rounded up to its unit (build/boards/ums9117/ums9117.inc). Those mappings stay in place for the kernel.
// Hardware facts: FP_Symbian docs/hardware.md, checked on the phone (probes/symprobe, symtick, symload, symboot).

#ifndef __UMS9117_H__
#define __UMS9117_H__

#include <e32const.h>
#include <platform.h>
#include <e32hal.h>
#include <assp.h>
#include <kern_priv.h>
#include <mmboot.h>     // KPrimaryIOBase

// --- linear bases (ums9117.inc: KHwLin*) ---
const TUint KHwLinBaseAp    = KPrimaryIOBase + 0x00000000;	// phys 20000000, 16MB
const TUint KHwLinBaseAon   = KPrimaryIOBase + 0x01000000;	// phys 40000000, 7MB
const TUint KHwLinBaseGic   = KPrimaryIOBase + 0x01700000;	// phys 12000000, 64KB
const TUint KHwLinBaseSpi0  = KPrimaryIOBase + 0x01710000;	// phys 70B00000, 4KB: the LCD's SPI
const TUint KHwLinFb        = KPrimaryIOBase + 0x01720000;	// phys 83F80000: the bootstrap's framebuffer

const TUint KHwLinLcdc      = KHwLinBaseAp  + 0x00800000;	// phys 20800000
const TUint KHwLinPike2     = KHwLinBaseAon + 0x00050000;	// phys 40050000: the tick timer
const TUint KHwLinSysCnt    = KHwLinBaseAon + 0x00230000;	// phys 40230000: 1 kHz free-running counter
const TUint KHwLinAonApb    = KHwLinBaseAon + 0x002E0000;	// phys 402E0000: clock gates
const TUint KHwLinGicd      = KHwLinBaseGic + 0x1000;		// GIC-400 distributor
const TUint KHwLinGicc      = KHwLinBaseGic + 0x2000;		// GIC-400 CPU interface

const TPhysAddr KHwFbPhys   = 0x83F80000;	// what the LCDC reads (img.y_base_addr = phys >> 2)
const TInt KFbWidth  = 240;
const TInt KFbHeight = 320;

// --- GIC-400 (probes/symprobe: 160 lines, one CPU interface, Security Extensions) ---
const TInt KNumGicInts = 160;
const TUint KGicdCtlr       = 0x000;
const TUint KGicdIgroupr    = 0x080;
const TUint KGicdIsenabler  = 0x100;
const TUint KGicdIcenabler  = 0x180;
const TUint KGicdIcpendr    = 0x280;
const TUint KGicdIpriorityr = 0x400;
const TUint KGicdItargetsr  = 0x800;
const TUint KGiccCtlr       = 0x00;
const TUint KGiccPmr        = 0x04;
const TUint KGiccBpr        = 0x08;
const TUint KGiccIar        = 0x0C;
const TUint KGiccEoir       = 0x10;

// --- interrupt ids (GIC ids: SPI n = n + 32) ---
const TInt KIntIdPike2 = 60;	// SPI 28 (probes/symtick: works, 99 ticks/s at 100 Hz)

// --- pike2 timer (Linux timer-sprd.c layout; probes/symtick) ---
const TUint KPike2Load  = 0x00;
const TUint KPike2Value = 0x08;
const TUint KPike2Ctl   = 0x10;		// bit 0 periodic, bit 1 enable
const TUint KPike2Int   = 0x14;		// bit 0 enable, bit 1 raw, bit 2 masked, bit 3 clear
const TUint KPike2CtlPeriodic = 1u << 0;
const TUint KPike2CtlEnable   = 1u << 1;
const TUint KPike2IntEnable   = 1u << 0;
const TUint KPike2IntClear    = 1u << 3;
// the gates that are off after FPDoom (probes/symtick): AON_APB EB0 bit 11, CLK_EB0 bit 11, set through +0x1000
const TUint KAonApbEb0Set    = 0x1000 + 0x000;
const TUint KAonApbClkEb0Set = 0x1000 + 0x134;
const TUint KAonPike2GateBit = 1u << 11;

// 32768 Hz / 33 = 993 Hz: a tick of 1007.08 us
const TUint32 KTickLoad = 33;
const TInt KMsTickPeriodUs = 1007;

// --- USB, to send the console to libc_server on the PC (FPDoom ums9117/usbio.c usb_write, public domain) ---
// The connection libc_server opened with FPDoom (symboot) is still up when the kernel runs: the endpoints stay
// configured, and libc_server keeps polling for commands. The kernel only SENDS (CMD_MESSAGE needs no reply).
// Endpoint 5 (bulk IN) is driven by the controller's linked-list DMA: a descriptor { buffer phys, 0x20, length,
// flags 5 } at a physical address. Descriptor and data live in the bootstrap's reserved region (83F80000-83FC0000,
// mapped strongly ordered at KHwLinFb), after the framebuffer: no cache maintenance, known physical address.
const TUint KHwLinUsbEp5    = KHwLinBaseAp + 0x00201BE0 + 5 * 32;	// phys 20201C80: the EP5 DMA channel
const TUint KUsbDmaOffset   = 0x28000;		// from the start of the reserved region (framebuffer: 0x25800 bytes)
const TPhysAddr KUsbDmaPhys = KHwFbPhys + KUsbDmaOffset;		// 83FA8000
const TUint KUsbDmaLin      = KHwLinFb + KUsbDmaOffset;
const TInt KUsbDmaMax       = 0x1000;		// one transfer: header + text

// libc_server's protocol (FPDoom fpdoom/cmd_def.h, libc_server.c read_msg)
const TUint KCmdMessage     = 0x80;		// printed by libc_server as "!!! <text>"
const TUint KChecksumInit   = 0x5A5A;
const TUint KCmdQuit        = 0xFF;		// not a command: libc_server stops with "unknown command" -> exit(1),
										// which flushes its output, so log.txt is complete

// --- keypad and EIC (FPDoom ums9117/syscode.c keypad_init/sys_event/eic_read, fpdoom/syscode.h keypad_base_t) ---
// FPDoom (symboot) set up the keypad (rows/columns, debounce, interrupts) and the EIC before the jump; keypad.cpp
// only reads them.
const TUint KHwLinKeypad    = KHwLinBaseAon + 0x00250000;	// phys 40250000
const TUint KKpdIntRaw      = 0x08;		// bits 0-3: presses, 4-7: releases (one status byte each, slot i & 3)
const TUint KKpdIntClr      = 0x10;
const TUint KKpdCtrl        = 0x00;		// enable, sleep, long; row mask bits 16-23, column mask 8-15
const TUint KKpdKeyStatus   = 0x2C;		// byte per slot: bits 0-2 column, 4-6 row
const TUint KKpdDbgStat1    = 0x34;		// FPDoom keypad_base_t dbg_stat1/2 (2026-11-30: read for the left key's diagnosis)
const TUint KKpdDbgStat2    = 0x38;
const TUint KHwLinAdi       = KHwLinBaseAon + 0x00600000;	// phys 40600000: the ADI bus to the PMIC
const TUint KAdiReadAddr    = 0x28;		// write the PMIC register address here
const TUint KAdiReadData    = 0x2C;		// then read: bit 31 busy, bits 0-15 the value
const TUint KEicDbncData    = 0x40608280;	// PMIC EIC debounced inputs: bit 1 power key (low = pressed),
											// bit 9 the TA-1618's '8' key (high = pressed)

static inline volatile TUint32& Reg32(TUint aAddr)
	{
	return *(volatile TUint32*)aAddr;
	}

#endif  // __UMS9117_H__
