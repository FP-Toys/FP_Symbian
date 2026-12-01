# FP_Symbian

<p align="center">
  <img src="build/boards/ums9117/art/logo.png" alt="FP_Symbian logo" width="400">
</p>

A port of Symbian OS — from the 2010 open-source release — to the **Nokia 215 4G (2024)**, a $30 feature phone with a Unisoc UMS9117 SoC (Cortex-A7, 64 MB RAM, 240×320 screen).

**Version: v0.0.1** — Symbian boots to **eshell** (command-line shell) on the phone's screen with full keypad input.

<p align="center">
  <img src="build/boards/ums9117/art/phone-eshell.webp" alt="eshell on Nokia 215" height="360">
</p>

## What works

- Symbian kernel (EKA2) with our `ums9117` board variant
- File server, window server, font/bitmap server
- eshell on a 240×320 framebuffer console
- Keypad: multi-tap letters (2–9), digits (`#` to toggle), `*` for `/ * ? + "`, arrows, Enter, Backspace
- USB serial log via symboot

## Hardware

| Component | Details |
|---|---|
| SoC | Unisoc UMS9117 (Cortex-A7 r0p5, single core, ARMv7-A) |
| RAM | 64 MB at `0x80000000` |
| Display | 240×320 RGB565, ST7789P3 via SPI + LCDC at `0x20800000` |
| Interrupt controller | ARM GIC-400 (GICv2), 160 lines |
| Tick timer | Spreadtrum pike2 at `0x40050000`, 32768 Hz, SPI 28 |

## Architecture

The original Symbian kernel is **not modified**. All our work is in a new board variant (`ums9117`):

```
 ┌─────────────────────────────────────────────┐
 │  Window server, file server, eshell         │  From 2010 source, unmodified
 ├─────────────────────────────────────────────┤
 │  Kernel EKA2: nkern + Multiple memory model │  Built by Phorepoc/symbian-2010
 ├─────────────────────────────────────────────┤
 │  variant ums9117  ← our port                │  GIC-400, pike2 timer, screen,
 │  (replaces Syborg)                          │  keypad, RAM drive
 ├─────────────────────────────────────────────┤
 │  bootstrap ums9117.s  ← our port            │  Page tables, MMU, entry()
 ├─────────────────────────────────────────────┤
 │  UMS9117: Cortex-A7, 64 MB, GIC-400        │
 └─────────────────────────────────────────────┘
```

### Boot chain

```
PC (spd_dump) ──USB──▶ BootROM ──▶ t117_fdl1.bin (first-stage loader)
                                       │
                                       ▼
                                   symboot.bin (our loader, based on FPDoom)
                                     1. Copies ROM image to 0x83000000
                                     2. Cleans caches, disables MMU
                                     3. Jumps to bootstrap
                                       │
                                       ▼
                                   ums9117.s → page tables → MMU on → entry()
                                       │
                                       ▼
                                   Symbian kernel
```

## Building

Prerequisites: case-sensitive volume at `/Volumes/FPSym`, Docker via colima with Rosetta. See `build/README.md`.

```bash
sh build/build.sh ums9117
```

## Running

### Emulator

```bash
sh build/run.sh syborg64 64 build/out/syborg64/c_drive.img
```

### Phone

Remove battery, hold `*`, connect USB cable:

**Mac:**
```bash
mac/run_symboot.sh build/out/ums9117/minigui.rom
```

**Windows:** use the loader tools in `probes/run/`.

## Licenses

| Component | License |
|---|---|
| Symbian 2010 source | EPL-1.0 |
| Phorepoc additions | EPL-2.0 |
| FPDoom, libc_server, spreadtrum_flash | Unlicense (public domain) |
| libusb | LGPL-2.1 |
| Our code and documentation | EPL-1.0 ([`LICENSE`](LICENSE)) |

## Links

- [Phorepoc/symbian-2010](https://github.com/Phorepoc/symbian-2010) — build system and Syborg reference
- [NeoSymbian](https://github.com/NeoSymbian) — Symbian on Pixel 3a (patches, tools)
- [SymbianSource](https://github.com/SymbianSource) — original 2010 source
- [FPDoom](https://github.com/ilyakurdyukov/fpdoom) — bare-metal apps on feature phones
- [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) — USB loader tools
