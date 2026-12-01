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
;* FP_Symbian (2026) - UMS9117 / Nokia 215 4G version, from the Syborg config.inc
;*
;* Description:
;* Bootstrap configuration for the Unisoc UMS9117 (Cortex-A7, single core, 64MB at 0x80000000).
;*
;*/

; Include to enable tracing (DoWriteC is empty: there is no UART, see ums9117.s)
;	GBLL	CFG_DebugBootRom

; The kernel is built for Cortex-A8 / ARMv7 (symbian-2010: __CPU_CORTEX_A8N__). The A7 runs the same code: the cache
; maintenance reads CLIDR/CCSIDR at runtime (docs/bootstrap-design.md, 7.1).
	GBLL    CFG_CPU_CORTEX_A8N

; NOT defined on purpose:
;	CFG_TrustZone_Secure  - the A8N bootstrap would then write ACTLR (docs/baseport-plan.md, risks); we stay in the
;	                        Secure world as FPDoom leaves us, and the A8N code does not need to know
;	CFG_BootedInSecureState - would call SwitchToNonSecureState
;	CFG_BootLoader, CFG_CopyRomToAddress - would copy the image; it already runs from RAM (bootmain.s:259-311)
;	CFG_CopyFlashToRam    - set in Syborg's config.inc, but nothing in the source uses it

; Stop in FinalInitialise (white band, endless loop) instead of entering the kernel. Was on for the first test on the
; phone (next-steps.md, 2.4: roms/ums9117-v0.1-bootstrap.rom), while the kernel still held Syborg's variant and
; drivers. Off since the ums9117 variant is linked in (step 3).
;	GBLL	CFG_UmsStopBeforeKernel

; The bootstrap's milestone colour bands on the LCD (ums9117.s LifeSign). On for the first boots (roms v0.1-v0.3);
; off since v0.4: symboot draws the splash and the kernel keeps it. A fault still paints the screen red.
;	GBLL	CFG_UmsLifeSign

; Variant number (super page iActiveVariant). Syborg: 0x0B0A0001
	INIT_NUMERIC_CONSTANT	CFG_HWVD, 0x09117001

	END
