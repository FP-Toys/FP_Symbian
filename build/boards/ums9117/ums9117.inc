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
;* FP_Symbian (2026) - UMS9117 / Nokia 215 4G version, from the Syborg syborg.inc
;*
;* Description:
;* Physical and linear addresses of the Nokia 215 4G (2024), Unisoc UMS9117.
;* Sources: FP_Symbian docs/hardware.md (checked on the phone with probes/symprobe, symtick, symload) and
;* FPDoom ums9117/syscode.c, lcd_spi.h (public domain).
;*
;*/

;---------------------------------------------------------------------------
; RAM
;---------------------------------------------------------------------------
KHwRamBaseAddr		EQU	0x80000000
KHwRamSizeMb		EQU	64
; super page at the end of RAM, as on Syborg, but with the base added: Syborg computes (KHwRamSizeMb << 20) - 0x2000
; because its RAM starts at 0 (docs/bootstrap-design.md, 7.2)
KHwSuperPagePhys	EQU	KHwRamBaseAddr + (KHwRamSizeMb << 20) - 0x2000	; 0x83FFE000

; The bootstrap's own framebuffer for the colour bands (240x320 RGB565 = 0x25800 bytes). Taken out of RAM by
; ReservePhysicalMemory (ExciseRamArea), and mapped as a hardware bank, so it is reachable before and after the MMU.
KHwFbPhys		EQU	0x83F80000
KHwFbReserveSize	EQU	0x00040000	; 4 x 64KB
KHwFbWidth		EQU	240
KHwFbHeight		EQU	320
; precomputed, so the bootstrap does not depend on how armasm2gas translates :SHR: and the like
KHwFbPhysShr2		EQU	0x20FE0000	; KHwFbPhys >> 2, for LCDC img.y_base_addr
KHwFbBandBytes		EQU	19200		; 40 lines x 240 pixels x 2 bytes: 8 bands of 40 lines
KHwFbBandWords		EQU	4800		; the same in 32-bit words (2 pixels per word)
KHwFbTxLenHi		EQU	1		; 76800 pixels = 0x12C00: SPI tx length, bits 16-19
KHwFbTxLenLo		EQU	0x2C00		; and bits 0-15
KHwSuperPageClear	EQU	0x2000		; super page + CPU page, zeroed by InitialiseHardware

;---------------------------------------------------------------------------
; Hardware banks (physical), in GetHwBanks order
;---------------------------------------------------------------------------
KHwBaseAp		EQU	0x20000000	; 16MB: DMA 20100000, USB 20200000, SDIO 20300000, LCDC 20800000, AP_AHB 20E00000
KHwBaseAon		EQU	0x40000000	; 7MB: pike2 40050000, SYSCNT 40230000, keypad 40250000, AON_APB 402E0000, ADI 40600000
KHwBaseGic		EQU	0x12000000	; 64KB: GICD 12001000, GICC 12002000, GICH 12004000, GICV 12006000
KHwBaseSpi0		EQU	0x70B00000	; 4KB: the LCD's SPI (FPDoom syscode.c: sys_data.spi = 0x70b << 20)

KHwBaseLcdc		EQU	KHwBaseAp + 0x00800000
KHwBasePike2		EQU	KHwBaseAon + 0x00050000
KHwBaseSysCnt		EQU	KHwBaseAon + 0x00230000
KHwBaseAonApb		EQU	KHwBaseAon + 0x002E0000
KHwBaseGicd		EQU	KHwBaseGic + 0x1000
KHwBaseGicc		EQU	KHwBaseGic + 0x2000

;---------------------------------------------------------------------------
; Linear addresses. bootmain.s (Map HW, 701-748) gives each bank the next linear address from KPrimaryIOBase
; (0xC6000000), rounded up to the bank's unit (4K, 64K or 1M). KKernelDataBase is 0xC8000000, so all must end below it.
;   AP    16 x 1M   C6000000 - C7000000
;   AON    7 x 1M   C7000000 - C7700000
;   GIC    1 x 64K  C7700000 - C7710000
;   SPI0   1 x 4K   C7710000 - C7711000
;   FB     4 x 64K  C7720000 - C7760000   (rounded up to 64K)
;---------------------------------------------------------------------------
KHwLinBaseAp		EQU	KPrimaryIOBase + 0x00000000
KHwLinBaseAon		EQU	KPrimaryIOBase + 0x01000000
KHwLinBaseGic		EQU	KPrimaryIOBase + 0x01700000
KHwLinBaseSpi0		EQU	KPrimaryIOBase + 0x01710000
KHwLinFb		EQU	KPrimaryIOBase + 0x01720000

KHwLinBaseLcdc		EQU	KHwLinBaseAp + 0x00800000
KHwLinBasePike2		EQU	KHwLinBaseAon + 0x00050000
KHwLinBaseSysCnt	EQU	KHwLinBaseAon + 0x00230000
KHwLinBaseAonApb	EQU	KHwLinBaseAon + 0x002E0000
KHwLinBaseGicd		EQU	KHwLinBaseGic + 0x1000
KHwLinBaseGicc		EQU	KHwLinBaseGic + 0x2000

;---------------------------------------------------------------------------
; LCDC registers (FPDoom fpdoom/syscode.h, lcdc_base_t)
;---------------------------------------------------------------------------
LCDC_CTRL		EQU	0x000		; bit 3 = start refresh
LCDC_IMG_Y_BASE		EQU	0x024		; img.y_base_addr = physical address >> 2
LCDC_IRQ_EN		EQU	0x110
LCDC_IRQ_CLR		EQU	0x114
LCDC_IRQ_RAW		EQU	0x11C		; bit 0 = refresh done

;---------------------------------------------------------------------------
; SPI registers (FPDoom ums9117/lcd_spi.h, spi_base_t)
;---------------------------------------------------------------------------
SPI_TXD			EQU	0x00
SPI_CTL0		EQU	0x08		; bits 2-6 = channel length
SPI_INT_CLR		EQU	0x24
SPI_INT_RAW		EQU	0x28		; bit 8 = TX end
SPI_STS2		EQU	0x34		; bit 7 = TX FIFO really empty, bit 8 = busy
SPI_CTL7		EQU	0x4C		; bit 14 = RGB565_EN
SPI_CTL8		EQU	0x54		; bits 0-9 = tx length high / dummy, bit 15 = C/D (1 = data)
SPI_CTL9		EQU	0x58		; bits 0-15 = tx length low
SPI_CTL12		EQU	0x64		; bit 1 = SW_TX_REQ

	END
