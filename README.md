# FP_Symbian

<p align="center">
  <img src="build/boards/ums9117/art/logo.png" alt="FP_Symbian logo" width="400">
</p>

A port of Symbian OS — from the 2010 open-source release — to the **Nokia 215 4G (2024)**, a modern feature phone with a Unisoc UMS9117 SoC (Cortex-A7, 64 MB RAM, 240×320 screen). It boots to our own home screen and the Symbian^3 menu, in an S60 look of our own, with Hebrew display and Hebrew typing; the long-term goal is a full classic S60 keypad interface.

**Current version: v0.0.4** — a second device language, Hebrew (English remains the default; Hebrew mirrors the S60 interface right-to-left), the S60 Control Panel, S60 applications (File manager, Calendar with alarms, Notepad, Calculator), Documents with spreadsheets and large files, PDF with images and Hebrew.
Previous: v0.0.3 — S60 look, the Symbian^3 menu, Hebrew display and typing, Java apps; v0.0.2 — graphical home screen with S60 3rd Edition app compatibility; v0.0.1 — text shell (eshell).

<p align="center">
  <img src="build/boards/ums9117/art/emulator-home.png" alt="Home screen (v0.0.3, emulator)" height="320">
  &nbsp;&nbsp;
  <img src="build/boards/ums9117/art/emulator-menu.png" alt="Symbian^3 menu (v0.0.3, emulator)" height="320">
  &nbsp;&nbsp;
  <img src="build/boards/ums9117/art/phone-eshell.webp" alt="eshell on Nokia 215" height="320">
</p>

## Status

| Milestone | Description | Status |
|---|---|---|
| Kernel + eshell on emulator | QEMU Syborg, 64 MB, FAT12 C: drive | Done |
| Hardware probes on phone | GIC-400, pike2 timer, MMU-off execution, framebuffer | Done |
| Bootstrap + variant | `ums9117.s`, GIC, timer, screen, keypad — kernel boots on the phone | Done |
| **v0.0.1 — CLI** | eshell on the 215's screen with full keypad | Done |
| **v0.0.2 — GUI** | Avkon UI stack (211 components), home screen, S60 SIS apps run | Done |
| **v0.0.3 — S60 look** | Symbian^3 menu, our own skin, Hebrew display and multi-tap Hebrew typing with an input-language indicator, Word with formatting on a selection, MIDlets as apps, Gallery, global notes, keypad lock | Done |
| **v0.0.4 — A second language and S60 apps** | Hebrew as a second device language, selectable in Settings (the S60 interface mirrored right-to-left), S60 settings (language, date and time, dark mode, brightness, keypad lock and code), File manager, Calendar with alarms, Notepad, Calculator, Documents in a Quickoffice-like layout with .xlsx/.csv and no size limit, PDF with images and Hebrew text | Done |
| S60 key mapping | Softkeys, OK, dial/hangup for S60 apps | Done |
| AknFep input | Multi-tap text input inside S60 apps | Done |
| SD card | FAT32 via SDIO, SIS install from card | Done |
| Sound | Audio output | Planned |
| S60-style UI | Full classic S60 keypad interface replacing our basic UI | Partially done |
| Full S60 app compatibility | Complete support for S60 3rd Edition apps | Partially done |
| Telephony | Calls and SMS via Mocor | Not planned yet |

## Hardware

| Component | Details |
|---|---|
| SoC | Unisoc UMS9117 (Cortex-A7 r0p5, single core, ARMv7-A) |
| RAM | 64 MB at `0x80000000` |
| Display | 240×320 RGB565, ST7789P3 via SPI + LCDC at `0x20800000` |
| Interrupt controller | ARM GIC-400 (GICv2), 160 lines |
| Tick timer | Spreadtrum pike2 at `0x40050000`, 32768 Hz, SPI 28 |
| Generic timer | Present but **not running** (`CNTFRQ = 0`) |
| Keypad | GPIO matrix, SPI 36 |
| SD card | SDIO at `0x20300000` |


## Architecture

The original Symbian kernel is **not modified**. All our work is in a new board variant (`ums9117`) and a UI layer on top:

```
 ┌─────────────────────────────────────────────┐
 │  Our UI (fphome) + S60 apps (.sis)          │  Our home screen, Avkon as compat layer
 ├─────────────────────────────────────────────┤
 │  Avkon / Uikon / CONE / skin / icon servers │  From 2010 source, unmodified
 ├─────────────────────────────────────────────┤
 │  Window server, file server, eshell         │  From 2010 source, unmodified
 ├─────────────────────────────────────────────┤
 │  Kernel EKA2: nkern + Multiple memory model │  Built by Phorepoc/symbian-2010
 ├─────────────────────────────────────────────┤
 │  variant ums9117  ← our port                │  GIC-400, pike2 timer, screen,
 │  (replaces Syborg)                          │  keypad, RAM/SD drive
 ├─────────────────────────────────────────────┤
 │  bootstrap ums9117.s  ← our port            │  Page tables, MMU, entry()
 ├─────────────────────────────────────────────┤
 │  UMS9117: Cortex-A7, 64 MB, GIC-400        │
 └─────────────────────────────────────────────┘
```

### Boot chain

The 215 has Secure Boot, so it cannot boot from internal storage directly. The only path is via USB, using the same mechanism as FPDoom:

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

The ROM runs from any physical address in RAM. The bootstrap maps it to linear address `0x80000000`.

## Building

### Prerequisites

- **Case-sensitive volume** at `/Volumes/FPSym` (macOS: `hdiutil attach ~/FPSym.sparsebundle`). Contains `symbian-2010`, `fpsym-src` (UI packages), `rcl3` (Symbian^3 packages, `build/sources-rcl3.lock`), `fpdoom_bt`, and `jrt` (Java).
- **Docker via colima** with Rosetta:
  ```bash
  colima start --vm-type vz --vz-rosetta --cpu 6 --memory 8 --disk 100 \
    --mount "$HOME:w" --mount /Volumes/FPSym:w --mount-type virtiofs
  ```
- Two Phorepoc Docker images (amd64, run via Rosetta): `ghcr.io/phorepoc/base` and `ghcr.io/phorepoc/qemu-syborg`.

### Build commands

Emulator (QEMU Syborg, 64 MB, 240×320):
```bash
LAYERS=ui sh build/build.sh syborg64
```

Phone (UMS9117):
```bash
LAYERS=ui sh build/build.sh ums9117
```

Output in `build/out/<board>-ui/`: `minigui.rom`, `minigui.rom.map`, `c_drive.img`, and `log/NN-<step>.log` per build step. A full build takes 10–17 minutes.

For the full ROM with Java (J2ME), run after the main build (the `docker run` line is at the top of each script):
```bash
build/layers/ui/java/build-fpjava.sh
build/layers/ui/java/rom-fpjava.sh
```

Partial builds (single component) use a scratch script on the Docker volume — see examples in `/Volumes/FPSym/scratch/mb-*.sh`.

## Running and testing

### Emulator

```bash
SECS=300 DELAY=70 TYPE="wait:5 f6 shot:menu kp_2 f6 shot:app" \
  sh build/run.sh syborg64-ui 128 build/out/syborg64-ui/c_drive.img
```

`TYPE` is a sequence of QEMU `sendkey` names: `f5` (left softkey), `f6` (select / menu), `f7` (right softkey), `kp_2`/`kp_8`/`kp_4`/`kp_6` (arrows), `kp_7` (dial), `kp_1` (hangup). Special commands: `wait:<sec>`, `shot:<name>` (screenshot), `mon:<cmd>` (QEMU monitor).

Output in `build/out/syborg64-ui/run-<MB>mb/`: `fb.png`, `shot-*`, `serial.log`.

Add `CATCH=1` to break on `User::Panic` / `Kern::Fault` and produce `catch-report.txt` with symbol names.


### Phone

Load ROM via USB — requires removing and reinserting the battery, then holding `*` while connecting the cable:

**Mac:**
```bash
mac/run_symboot.sh build/out/ums9117-ui/minigui.rom
```

**Windows:**
```
probes\run\run_symboot.bat
```

The loader tools are in `probes/run/`: `spd_dump.exe`, `t117_fdl1.bin`, `libc_server.exe`, `libusb-1.0.dll`, and `workdir/` with keymap and pinmap. Serial log is written to `probes/symboot/log.txt` (phone) or `serial.log` (emulator).

C: drive writes do not persist between runs. To test a SIS package: include it in `c_drive.img`, install via Files, and launch from the menu — all in one run. Use `KEEPC=1` to save the C: drive image after a run.

## Repo structure

```
FP_Symbian/
├── README.md                  This file
├── LICENSE                    EPL-1.0
├── build/
│   ├── build.sh, run.sh       Build and run scripts
│   ├── boards/                Board variants (syborg64, ums9117)
│   ├── layers/ui/             UI layer: Avkon config, our apps, patches
│   │   ├── apps/              Our apps (fphome, fpfiles, fpinstall, fpfep, ...)
│   │   ├── components_ui.py   Component registry (extends Phorepoc's)
│   │   └── apply.sh           Applies UI patches to the build volume
│   ├── tools/                 mksis.py, mkfat12.py, etc.
│   └── third_party/           Source attribution (NeoSymbian, Phorepoc)
├── roms/                      Archived ROMs that ran on the phone
├── native_apps/               Apps packaged as SIS for installation
├── mac/run_symboot.sh         Mac loader script (spdtool)
└── probes/                    Standalone hardware test apps
    ├── symprobe/              GIC, timers, ID registers
    ├── symtick/               pike2 tick interrupt via GIC
    ├── symload/               MMU-off execution and framebuffer
    ├── symboot/               The USB loader (symboot.bin)
    └── run/                   Windows loader tools
```

## Key design decisions

- **Symbian^3 from 2010** is the only open-source Symbian. S60 3rd Edition source was never published. The 2010 code includes QVGA non-touch layouts and a candybar skin, so it supports keypad phones.
- **Our own home screen** (`fphome`) and the **Symbian^3 menu** (Matrix) with a skin we drew ourselves (no Nokia graphics). Avkon is the UI of the system apps and the **compatibility layer** for S60 3rd Edition `.sis` apps; J2ME MIDlets run on phoneME. The long-term goal is a full S60-style keypad interface.
- **Variant linked statically into ekern** (like Phorepoc's Syborg setup), not as a separate DLL.
- **Source patches** applied by `neopatch.py` on each build — the original Symbian source is never modified on disk.
- **Phorepoc** provides the build system, toolchain, and Syborg reference. **NeoSymbian** provides kernel patches and build tool fixes from their Pixel 3a port. **fplinux** provided the UMS9117 driver knowledge (GIC, timer, LCDC, keypad, SDIO) that our variant is based on.

## Licenses

| Component | License |
|---|---|
| Symbian 2010 source | EPL-1.0 |
| Phorepoc additions | EPL-2.0 |
| NeoSymbian patches and tools | Apache-2.0 / EPL-1.0 / EPL-2.0 (per file) |
| phoneME (Java), phehost, and our changes to them | GPL-2.0 |
| DejaVu fonts | Bitstream Vera license |
| FPDoom, libc_server, spreadtrum_flash | Unlicense (public domain) |
| libusb | LGPL-2.1 |
| Our code and documentation | EPL-1.0 ([`LICENSE`](LICENSE)) |

## Links

- [Phorepoc/symbian-2010](https://github.com/Phorepoc/symbian-2010) — build system and Syborg reference
- [NeoSymbian](https://github.com/NeoSymbian) — Symbian on Pixel 3a (patches, tools)
- [SymbianSource](https://github.com/SymbianSource) — original 2010 source
- [fplinux](https://github.com/fplinux/fplinux) — Linux on feature phones (our UMS9117 drivers are based on fplinux)
- [FPDoom](https://github.com/ilyakurdyukov/fpdoom) — bare-metal apps on feature phones
- [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) — USB loader tools
