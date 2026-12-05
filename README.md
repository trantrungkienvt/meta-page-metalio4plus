# Meta Page — Metalio E-Ink4-Plus (Firmware 1.0.0)

**Read your own books, pick up right where you left off.**

Open-source, English-first e-reader firmware for the **Metalio E-Ink4-Plus** (`ESP32-S31NRV16`, 16 MB Flash, 16 MB PSRAM, 684×1216 E-Ink display, dual warm/cool frontlight), forked from upstream Pico Page.

- **Web Flasher (Chrome / Edge)**: https://trantrungkienvt.github.io/meta-page-metalio4plus/
- **OTA Manifest (`gh-pages` branch)**: https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json

> [!IMPORTANT]
> **Migrating to Meta Page 1.0.0**: Version `1.0.0` unifies everything under **Meta Page** (internal firmware ID `meta_page_ota7`, TF card data folder `MetaPage/`, book sidecar `.metapage/`). Devices running stock firmware or older `0.9.x` builds **must perform a Full Clean Install (Erase Flash)** via the [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) once. From **1.0.0** onward, all future updates (`1.0.1`, `1.1.0`, …) install seamlessly over Wi-Fi OTA.

## What's New in 1.0.0

- **Full Meta Page Identity**: Unified device UI (Welcome, About, Sleep screen, Wi-Fi Transfer, USB storage `Meta Page` / `MetaPage`, KOReader sync), internal firmware ID (`meta_page_ota7`), and TF card storage (`MetaPage/`, `.metapage/`).
- **Embedded Literata Font (OFL 1.1, Default Everywhere)**: `Literata.ttf` (open-source serif reading font with full English + Vietnamese coverage) is embedded directly in firmware and used by default for the UI, Library titles/authors, and reading body text — no need to copy fonts into `Fonts/`.
- **Library EPUB Metadata**: Library list and Continue Reading cards display each EPUB's **Title & Author** from book metadata (with fast RAM + TF card metadata caching) instead of raw filenames.
- **Slim English-First Firmware (~3.18 MB, 56% Free in 7 MiB OTA Slot)**: Lightweight English-default build with fast boot and generous headroom for OTA updates.
- **Balanced (GL16) Fade Fix**: Restored symmetric 18B/18W drive in the GL16 waveform so text no longer fades across consecutive page turns in Balanced refresh mode.
- **Faster EPUB Opening & Storage I/O**: 4-bit SDMMC upgraded to 40 MHz High-Speed (with 20 MHz fallback), 16 KiB DMA transfer buffer, single-pass SHA-256 + KOReader partial MD5 hashing, 8 MiB PSRAM cache, and 96 cover slots.
- **Updated Help for Metalio Hardware**: Settings → Help matches Metalio's physical buttons (`Vol+ (K1)` / `BOOT (K2)` / `Vol- (K3)`), 3×3 reading touch zones, and frontlight controls.
- **Wi-Fi OTA Updates**: Dual 7 MiB OTA slots (`ota_0` + `ota_1`) with automatic rollback, pre-configured to check `https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json`.

## Core Features

- **Offline Reading**: Opens EPUB and TXT directly from the TF card with Table of Contents, internal links, and image zoom. All books, fonts, settings, and reading progress are stored as plain files on the TF card.
- **Live Typography Preview**: Customize font, weight, size, line spacing, margins, paragraph spacing, indentation, and fullscreen mode with live preview and per-book or global presets.
- **E-Ink Refresh Modes**: Clean, Balanced, and Fast refresh modes; press `BOOT (K2)` on any interactive screen for an immediate full refresh.
- **KOReader Sync (KOSync)**: Exact position sync for matching EPUB files with manual confirmation before changing pages or overwriting remote progress.
- **File Transfer & Dictionaries**: Transfer books/fonts/lockscreens via TF card reader, USB File Transfer, or Wi-Fi Transfer (local network or device hotspot). Supports offline StarDict dictionaries via long-press.
- **Custom Sleep Screens**: Book cover, keep reading screen, minimal screensaver, or custom PNG/JPEG lock screen images.

## Hardware Controls (Metalio E-Ink4-Plus)

| Control | Action |
|---|---|
| `Vol+ (K1)` / `Vol- (K3)` | Previous / Next page (or list navigation) |
| `BOOT (K2)` | Immediate full E-Ink refresh |
| Power button | Sleep / wake (long press for power menu) |
| Reading screen (3×3 touch grid) | Top-center opens reading tools; all other zones turn pages |

## TF Card Folder Structure

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts
├── LockScreens/    Optional PNG / JPEG sleep screen images
└── Dictionaries/   Optional StarDict dictionaries
```

> [!IMPORTANT]
> The device does not support TF card hot-swapping — power off or reboot after removing/inserting the card. When moving or backing up books, keep the accompanying `<filename>.metapage/` folder next to each book to preserve reading progress and cache.

## Repository Layout

| Path | Purpose |
|---|---|
| `firmware/` | ESP-IDF v6.1 project, shared reader components, and `platform_metalio_e_ink4_plus` |
| `tools/` | Build scripts, `metalio_ota_manifest.py`, host simulator (`tools/host/`), and utilities |
| `tests/` | Unit & regression tests |
| `.github/workflows/metalio4plus-ota.yml` | Cloud build & automatic OTA publishing workflow |
| `run_simulator.bat` | One-click Windows 11 desktop simulator launcher |

## Building & Flashing Locally (Windows / ESP-IDF v6.1)

Requires **ESP-IDF v6.1** (exact minor version checked by `firmware/CMakeLists.txt`).

### 1. Build Firmware (Clean Release Version)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
Set-Location firmware
idf.py -B build-metalio4plus `
  -D "PICO_PAGE_BOARD=metalio_e_ink4_plus" `
  -D "SDKCONFIG_DEFAULTS=board_metalio_e_ink4_plus/sdkconfig.defaults" `
  build merge-bin -o meta_page_metalio4plus_merged.bin
```

Outputs:
- `firmware/build-metalio4plus/meta_page_ota7.bin` — OTA application image (~3.33 MB)
- `firmware/build-metalio4plus/meta_page_metalio4plus_merged.bin` — Full flash image from `0x0`

### 2. Flash via USB (Preserves `nvs` & `phy_init`)

Replace `COM6` with your device's serial port:

```powershell
Set-Location firmware\build-metalio4plus
python -m esptool --chip esp32s31 -p COM6 -b 460800 `
  --before default-reset --after hard-reset --no-stub write-flash `
  --flash-mode dio --flash-size 16MB --flash-freq 80m `
  0x2000 bootloader/bootloader.bin `
  0x8000 partition_table/partition-table.bin `
  0x10000 meta_page_ota7.bin `
  0xe10000 ota_data_initial.bin
```

### 3. Run the Windows 11 Desktop Simulator

Requires MSYS2 UCRT64 (`C:\msys64\ucrt64\bin`) with CMake, Ninja, SDL2, OpenSSL, and curl:

```powershell
.\run_simulator.bat
```

## Publishing Wi-Fi OTA Updates

Devices running **Meta Page 1.0.0+** can update entirely over Wi-Fi (**Settings → Firmware Update → Check for updates**).

### Option 1: Automatic Cloud Build (GitHub Actions — Zero Setup)
1. Bump the version in `firmware/version.txt` (e.g., `1.0.1`), commit, and push to `main`.
2. Run **Actions → Build & Publish Meta Page OTA → Run workflow** (or push a tag such as `v1.0.1`).
3. GitHub Actions automatically builds on ESP-IDF v6.1 and publishes `manifest.json` + `meta-page-<version>-metalio_e_ink4_plus.bin` to the `gh-pages` branch of this repository (updating both Wi-Fi OTA and the Web Flasher).

### Option 2: Manual Local Packaging
```powershell
python tools\metalio_ota_manifest.py --notes "Describe changes in this release"
```
Push the generated `manifest.json` and `meta-page-<version>-metalio_e_ink4_plus.bin` from `firmware/build-metalio4plus/ota-release/` to the `gh-pages` branch.

## Acknowledgements & License

**Meta Page** is an independent fork of upstream [Pico Page](https://picopage.wulu.zone/) (licensed under [GPL-3.0-or-later](LICENSE) with the ESP-IDF linking exception), built on [ESP-IDF](https://github.com/espressif/esp-idf), epdiy, and KOReader/CREngine references.

The embedded default reading font **Literata** is licensed under the [SIL Open Font License 1.1 (OFL-1.1)](https://scripts.sil.org/OFL).
