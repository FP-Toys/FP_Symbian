;/*
;* Copyright (c) 2009 Nokia Corporation and/or its subsidiary(-ies).
;* All rights reserved.
;* This component and the accompanying materials are made available
;* under the terms of the License "Eclipse Public License v1.0"
;* which accompanies this distribution, and is available
;* at the URL "http://www.eclipse.org/legal/epl-v10.html".
;*
;* Initial Contributors:
;* Nokia Corporation - initial contribution.
;*
;* Contributors:
;* NTT DOCOMO, INC - Fix for bug 1291 "E32test t_tock.exe failed to load Logical Device"
;* FP_Symbian (2026) - UMS9117 / Nokia 215 4G version, from the Syborg syborg.s
;*
;* Description:
;* Bootstrap platform-specific layer (PSL) for the Unisoc UMS9117 in the Nokia 215 4G (2024).
;*
;* What differs from syborg.s (design: FP_Symbian docs/bootstrap-design.md):
;*   - RAM: one bank, 64MB at 0x80000000, already initialised (FPDoom). The ROM image runs from RAM wherever the
;*     loader put it: bootmain.s sees the PC inside the RAM bank, sets KBootFlagRunFromRAM and excises the image.
;*     GetRomBanks returns an empty list.
;*   - super page at the end of RAM, base added (Syborg's RAM starts at 0). It is zeroed first: on the phone that RAM
;*     holds whatever FPDoom left there, while QEMU starts with zeroed RAM.
;*   - no UART: DoWriteC is empty. Instead, with CFG_UmsLifeSign (config.inc; off since v0.4, when symboot and the
;*     kernel show a splash) LifeSign paints one colour band per milestone on the LCD, through the
;*     LCDC and the LCD's SPI, with the refresh sequence of FPDoom (ums9117/syscode.c sys_start_refresh with
;*     page_reset = 1, spi_mode 1). It works with the MMU off (physical addresses) and on (linear), via GET_ADDRESS.
;*   - hardware banks: the UMS9117 AP, AON, GIC and SPI0 regions, and the bands' framebuffer.
;*   - RestartEntry: there is no flash to jump to; it stops.
;*   - with CFG_UmsStopBeforeKernel (config.inc) FinalInitialise stops instead of returning.
;*
;* Bands, top to bottom (40 lines each):
;*   0 blue     InitialiseHardware entered (MMU off)
;*   1 cyan     InitCpu returned, super page set up
;*   2 yellow   GetRamBanks (RAM configuration)
;*   3 magenta  ReservePhysicalMemory (ROM image excised: "Running from RAM")
;*   4 orange   GetHwBanks (page tables being built, MMU still off)
;*   5 green    FinalInitialise: MMU ON, drawn through the linear mappings
;*   7 white    stopped before the kernel (CFG_UmsStopBeforeKernel)
;*   all red    Fault
;*/

		GBLL	__VARIANT_S__		; indicates that this is platform-specific code
		GBLL	__UMS9117_S__		; indicates which source file this is

		INCLUDE	bootcpu.inc
		INCLUDE	ums9117.inc

		IMPORT	ResetEntry

KColourBlue		EQU	0x001F
KColourCyan		EQU	0x07FF
KColourYellow		EQU	0xFFE0
KColourMagenta		EQU	0xF81F
KColourOrange		EQU	0xFD20
KColourGreen		EQU	0x07E0
KColourWhite		EQU	0xFFFF
KColourRed		EQU	0xF800

		AREA |Boot$$Code|, CODE, READONLY, ALIGN=6

;*******************************************************************************
; Initialise hardware. Entered from ResetEntry (bootmain.s) in SVC mode, interrupts off, MMU off (the loader turned
; it off), NO STACK. R12 = TheRomHeader. Leave with R10 = physical address of the super page.
;*******************************************************************************
	EXPORT	InitialiseHardware
InitialiseHardware	ROUT
		mov		r13, lr						; save return address (no stack yet)
		mov		r0, #0
		ldr		r1, =KColourBlue
		bl		LifeSign					; band 0: bootstrap entered

		adrl	r1, ParameterTable				; pass address of parameter table
		bl		InitCpu						; initialise CPU/MMU registers (MMU stays off)

		ldr		r10, =KHwSuperPagePhys				; R10 = super page
		mov		r0, #0						; zero the super page and the CPU page:
		mov		r1, #0						; the phone's RAM is not zeroed at reset
		ldr		r2, =KHwSuperPageClear
		mov		r3, r10
1		stmia	r3!, {r0, r1}
		subs	r2, r2, #8
		bne		%BT1

		ldr		r7, =CFG_HWVD					; variant number
		str		r7, [r10, #SSuperPageBase_iActiveVariant]
		mov		r1, #0
		str		r1, [r10, #SSuperPageBase_iHwStartupReason]	; reset reason: cold
		add		r1, r10, #CpuPageOffset
		str		r1, [r10, #SSuperPageBase_iMachineData]
		bl		GetBootTableAddress
		str		r0, [r10, #SSuperPageBase_iBootTable]		; set the boot function table
		str		r12, [r10, #SSuperPageBase_iCodeBase]		; set the base address of bootstrap code
		mrc		p15, 0, r0, c0, c0, 0				; read CPU ID from CP15
		str		r0, [r10, #SSuperPageBase_iCpuId]

		mov		r4, r13						; LifeSign keeps r4-r13
		mov		r0, #1
		ldr		r1, =KColourCyan
		bl		LifeSign					; band 1: InitCpu returned, super page set up
		add		sp, r10, #CpuBootStackTop			; set up a boot stack
		bx		r4						; return

;*******************************************************************************
; LifeSign: paint band R0 (0..7, 40 lines each) in RGB565 colour R1, then refresh the LCD.
; MMU off or on (GET_ADDRESS). No stack. Modifies R0-R3 only.
; The framebuffer and the SPI are mapped strongly ordered (BTP_Hw), and with the MMU off every access is
; non-cacheable, so no cache maintenance is needed.
;*******************************************************************************
LifeSign	ROUT
	IF	:DEF: CFG_UmsLifeSign
		; the milestone bands are on (config.inc)
	ELSE
		bx		lr						; bands off: symboot's splash stays on the screen
	ENDIF
LifeSignPaint								; Fault comes here directly: it always paints
		orr		r1, r1, r1, lsl #16				; two pixels per word
		GET_ADDRESS	r2, KHwFbPhys, KHwLinFb
		ldr		r3, =KHwFbBandBytes
		mla		r2, r0, r3, r2					; r2 = start of band
		ldr		r3, =KHwFbBandWords
1		str		r1, [r2], #4
		subs	r3, r3, #1
		bne		%BT1

		GET_ADDRESS	r2, KHwBaseSpi0, KHwLinBaseSpi0
2		ldr		r3, [r2, #SPI_STS2]				; wait: TX FIFO really empty
		tst		r3, #0x80
		beq		%BT2
3		ldr		r3, [r2, #SPI_STS2]				; wait: not busy
		tst		r3, #0x100
		bne		%BT3

		; page reset (FPDoom default page_reset = 1): command 0x2C (Memory Write) on an 8-bit channel
		ldr		r3, [r2, #SPI_CTL7]
		bic		r3, r3, #0x4000					; RGB565_EN off
		str		r3, [r2, #SPI_CTL7]
		ldr		r3, [r2, #SPI_CTL0]
		bic		r3, r3, #0x7C					; channel length = 8
		orr		r3, r3, #0x20
		str		r3, [r2, #SPI_CTL0]
		ldr		r3, [r2, #SPI_CTL8]
		bic		r3, r3, #0x8000					; C/D = command
		bic		r3, r3, #0x300
		bic		r3, r3, #0xFF					; tx length high = 0, dummy = 0
		str		r3, [r2, #SPI_CTL8]
		ldr		r3, [r2, #SPI_CTL9]
		mov		r3, r3, lsr #16
		mov		r3, r3, lsl #16
		orr		r3, r3, #1					; tx length = 1
		str		r3, [r2, #SPI_CTL9]
		ldr		r3, [r2, #SPI_CTL12]
		orr		r3, r3, #2					; SW_TX_REQ
		str		r3, [r2, #SPI_CTL12]
		mov		r3, #0x2C
		str		r3, [r2, #SPI_TXD]
4		ldr		r3, [r2, #SPI_INT_RAW]				; wait: TX end
		tst		r3, #0x100
		beq		%BT4
		ldr		r3, [r2, #SPI_INT_CLR]
		orr		r3, r3, #0x100
		str		r3, [r2, #SPI_INT_CLR]
5		ldr		r3, [r2, #SPI_STS2]				; wait: not busy
		tst		r3, #0x100
		bne		%BT5
6		ldr		r3, [r2, #SPI_STS2]				; wait: TX FIFO really empty
		tst		r3, #0x80
		beq		%BT6
		ldr		r3, [r2, #SPI_CTL8]
		orr		r3, r3, #0x8000					; C/D = data
		str		r3, [r2, #SPI_CTL8]
		ldr		r3, [r2, #SPI_CTL7]
		orr		r3, r3, #0x4000					; RGB565_EN on (spi_mode 1)
		str		r3, [r2, #SPI_CTL7]
		ldr		r3, [r2, #SPI_CTL0]
		bic		r3, r3, #0x7C					; channel length = 17 (spi_mode 1)
		orr		r3, r3, #0x44
		str		r3, [r2, #SPI_CTL0]

		; next frame (FPDoom spi_refresh_next): tx length = 240 x 320 pixels
7		ldr		r3, [r2, #SPI_STS2]
		tst		r3, #0x80
		beq		%BT7
8		ldr		r3, [r2, #SPI_STS2]
		tst		r3, #0x100
		bne		%BT8
		ldr		r3, [r2, #SPI_CTL8]
		bic		r3, r3, #0x300
		bic		r3, r3, #0xFF
		orr		r3, r3, #KHwFbTxLenHi
		str		r3, [r2, #SPI_CTL8]
		ldr		r3, [r2, #SPI_CTL9]
		mov		r3, r3, lsr #16
		mov		r3, r3, lsl #16
		orr		r3, r3, #KHwFbTxLenLo
		str		r3, [r2, #SPI_CTL9]
		ldr		r3, [r2, #SPI_CTL12]
		orr		r3, r3, #2					; SW_TX_REQ
		str		r3, [r2, #SPI_CTL12]

		; LCDC: show our framebuffer, start the refresh, wait for it (bounded, so a dead LCD cannot hang the boot)
		GET_ADDRESS	r2, KHwBaseLcdc, KHwLinBaseLcdc
		ldr		r3, =KHwFbPhysShr2				; the LCDC reads physical memory
		str		r3, [r2, #LCDC_IMG_Y_BASE]
		ldr		r3, [r2, #LCDC_IRQ_EN]
		orr		r3, r3, #1
		str		r3, [r2, #LCDC_IRQ_EN]
		ldr		r3, [r2, #LCDC_CTRL]
		orr		r3, r3, #8					; start refresh
		str		r3, [r2, #LCDC_CTRL]
		ldr		r0, =0x01000000
9		ldr		r3, [r2, #LCDC_IRQ_RAW]
		tst		r3, #1
		bne		%FT10
		subs	r0, r0, #1
		bne		%BT9
10		ldr		r3, [r2, #LCDC_IRQ_CLR]
		orr		r3, r3, #1
		str		r3, [r2, #LCDC_IRQ_CLR]
		bx		lr

		LTORG

;*******************************************************************************
; List of hardware banks to map (bootmain.s, Map HW). Linear addresses: ums9117.inc.
;*******************************************************************************
	EXPORT	GetHwBanks
GetHwBanks	ROUT
		push	{r1-r3, lr}
		mov		r0, #4
		ldr		r1, =KColourOrange
		bl		LifeSign					; band 4: page tables being built
		adr		r0, %FT1
		pop		{r1-r3, pc}
1
		HW_MAPPING	KHwBaseAp,	16,	HW_MULT_1M	; C6000000
		HW_MAPPING	KHwBaseAon,	7,	HW_MULT_1M	; C7000000
		HW_MAPPING	KHwBaseGic,	1,	HW_MULT_64K	; C7700000
		HW_MAPPING	KHwBaseSpi0,	1,	HW_MULT_4K	; C7710000
		HW_MAPPING	KHwFbPhys,	4,	HW_MULT_64K	; C7720000 (bands' framebuffer)
		DCD		0						; terminator

;*******************************************************************************
; Fault: paint the whole screen red and stop. No stack needed.
;*******************************************************************************
	EXPORT	Fault
Fault	ROUT
		mov		r4, #0
1		mov		r0, r4
		ldr		r1, =KColourRed
		bl		LifeSignPaint
		add		r4, r4, #1
		cmp		r4, #8
		blo		%BT1
2		b		%BT2

;*******************************************************************************
; Reboot. Syborg turns the MMU off and jumps to NOR flash; the 215 has nothing to jump to (the loader is gone), so
; it stops with interrupts off.
;*******************************************************************************
		ALIGN	32, 0
	EXPORT	RestartEntry
RestartEntry	ROUT
		GETCPSR	r1
		orr		r1, #0xC0
		SETCPSR	r1						; disable interrupts
1		b		%BT1

;*******************************************************************************
; RAM banks: one, accepted verbatim (no testing): 64MB at 0x80000000.
;*******************************************************************************
	EXPORT	GetRamBanks
GetRamBanks	ROUT
		push	{r1-r3, lr}
		mov		r0, #2
		ldr		r1, =KColourYellow
		bl		LifeSign					; band 2: RAM configuration
		ldr		r1, =KHwRamBaseAddr
		orr		r1, r1, #RAM_VERBATIM				; prevent testing
		mov		r2, #KHwRamSizeMb
		mov		r2, r2, lsl #20					; R2 = RAM size in bytes (not minus the base: Syborg's base is 0)
		mov		r3, #0
		mov		lr, #0						; terminator
		add		r0, r10, #CpuPageOffset
		stm		r0, {r1-r3, lr}					; store single bank descriptor and terminator
		pop		{r1-r3, pc}

;*******************************************************************************
; ROM banks: none. The image runs from RAM (bootmain.s skips this when KBootFlagRunFromRAM is set).
;*******************************************************************************
	EXPORT	GetRomBanks
GetRomBanks	ROUT
		adr		r0, RomBanksNone
		bx		lr
RomBanksNone
		DCD		0, 0, 0, 0					; terminator

	EXPORT	SetupRamBank
SetupRamBank	ROUT
		bx		lr

	EXPORT	SetupRomBank
SetupRomBank	ROUT
		bx		lr

;*******************************************************************************
; Reserve the bands' framebuffer: the kernel must never treat it as RAM.
; bootmain.s: R10 = super page, R11 = end of the pre-allocation list, R13 = stack. R0-R3 may be modified.
; ExciseRamArea needs R9 = first RAM bank, R11 = 0 (no ROM entries); both are restored.
;*******************************************************************************
	EXPORT	ReservePhysicalMemory
ReservePhysicalMemory	ROUT
		push	{r9, r11, lr}
		mov		r0, #3
		ldr		r1, =KColourMagenta
		bl		LifeSign					; band 3: the ROM image has been excised
		ldr		r0, =KHwFbPhys
		ldr		r1, =KHwFbReserveSize
		mov		r2, #0
		ldr		r9, [r10, #SSuperPageBase_iRamBootData]
		mov		r11, #0
		bl		ExciseRamArea
		pop		{r9, r11, pc}

;*******************************************************************************
; Last call before the kernel. The MMU is on: LifeSign reaches the LCD through the linear mappings.
;*******************************************************************************
	EXPORT	FinalInitialise
FinalInitialise ROUT
		push	{r0-r3, lr}
		mov		r0, #5
		ldr		r1, =KColourGreen
		bl		LifeSign					; band 5: MMU on
	IF	:DEF: CFG_UmsStopBeforeKernel
		mov		r0, #7
		ldr		r1, =KColourWhite
		bl		LifeSign					; band 7: stopped before the kernel
1		b		%BT1
	ENDIF
		pop		{r0-r3, pc}

;*******************************************************************************
; Debug output: there is no UART on the 215.
;*******************************************************************************
	EXPORT	DoWriteC
DoWriteC	ROUT
		bx		lr

;*******************************************************************************
; Parameters
;
; BPR_TTBRExtraBits: the cache attributes of the MMU's page-table walks (TTBR bits 0-6). Without it bootcpu.s
; EnableMmu uses 0x18: outer write-back, INNER NON-CACHEABLE. On the Cortex-A8 the L2 is outer, so walks see what
; the kernel pushes to L2 when it updates a PTE (ARMv7: clean to PoU only, cache_maintenance.inl). On the
; Cortex-A7 the L2 is inner: with 0x18 the walker reads memory past both L1 and L2, misses the new entry, and the
; kernel faults on its own new page table (seen on the phone 2026-11-25: Data Abort, DFSR 0x807 = translation
; fault (page) on a write, DFAR C2002000 in KPageTableBase, PC in big_fill called while zeroing it).
; 0x59 = IRGN 11 (bits 0, 6: inner write-back) | RGN 11 (bits 3-4: outer write-back), non-shareable: the
; Multiprocessing Extensions encoding the A7 uses, and what Linux sets for one core on ARMv7 (TTB_FLAGS_UP).
; The kernel keeps these bits on every TTBR0 write (KTTBRExtraBitsMask, multiple/arm/xsched.cia).
;*******************************************************************************
GetParameters ROUT
		adr		r1, ParameterTable
		b		FindParameter
ParameterTable
		DCD		BPR_TTBRExtraBits,	0x59			; parameter number, parameter value
		DCD		-1						; terminator

;*******************************************************************************
; Boot table (as Syborg)
;*******************************************************************************
GetBootTableAddress	ROUT
		adr		r0, Ums9117BootTable
		bx		lr

Ums9117BootTable
		DCD	DoWriteC					; output a debug character
		DCD	GetRamBanks					; get list of RAM banks
		DCD	SetupRamBank					; set up a RAM bank
		DCD	GetRomBanks					; get list of ROM banks
		DCD	SetupRomBank					; set up a ROM bank
		DCD	GetHwBanks					; get list of HW banks
		DCD	ReservePhysicalMemory				; reserve physical RAM if required
		DCD	GetParameters					; get addresses for direct memory model
		DCD	FinalInitialise					; Final initialisation before booting the kernel
		DCD	HandleAllocRequest				; allocate memory (usually in generic code)
		DCD	GetPdeValue					; usually in generic code
		DCD	GetPteValue					; usually in generic code
		DCD	PageTableUpdate					; usually in generic code
		DCD	EnableMmu					; Enable the MMU (usually in generic code)

	IF	CFG_MMMultiple :LAND: CFG_ARMV7
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RORO, MEMORY_FULLY_CACHED,		1,  1,  0,  0	; ROM
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWNO, MEMORY_FULLY_CACHED,		0,  1,  0,  0	; kernel data/stack/heap
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWNO, MEMORY_FULLY_CACHED,		0,  1,  0,  0	; super page/CPU page
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWNO, MEMORY_FULLY_CACHED,		0,  1,  0,  0	; page directory/tables
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RONO, MEMORY_FULLY_CACHED,		1,  1,  0,  0	; exception vectors
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWNO, MEMORY_STRONGLY_ORDERED,		0,  1,  0,  0	; hardware registers
		DCD         0										; unused (minicache flush)
		DCD         0										; unused (maincache flush)
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWNO, MEMORY_FULLY_CACHED,		0,  1,  0,  0	; page table info
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RWRW, MEMORY_FULLY_CACHED,		1,  1,  0,  0	; user RAM
		BTP_ENTRY   CLIENT_DOMAIN, PERM_RONO, MEMORY_STRONGLY_ORDERED,		1,  1,  0,  0	; temporary identity mapping
		BTP_ENTRY   CLIENT_DOMAIN, UNC_PERM,  MEMORY_STRONGLY_ORDERED,		0,  1,  0,  0	; uncached
	ELSE
		! 1, "ums9117.s: only the multiple memory model on ARMv7 is supported"
	ENDIF

		END
