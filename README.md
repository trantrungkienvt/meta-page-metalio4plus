# Meta Page

**Read your own books, pick up right where you left off.**

Open-source e-reader firmware for the **Metalio E-Ink4-Plus** (`ESP32-S31NRV16`, 4.7" 684×1216 E-Ink, 16 MB Flash, 16 MB PSRAM, dual warm/cool frontlight). Copy EPUB or TXT files onto your TF card for offline reading, or sync exact positions with KOReader.

[Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) · [Releases (VI / EN)](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-device-gallery.png">
    <img src="docs/screenshots/readme-device-gallery.png" width="880" alt="Four Metalio E-Ink4-Plus devices showing Library, Vietnamese Reading View, Layout Tools, and Controls & Touch & Vibrate">
  </a>
</p>
<p align="center">Library · Reading View · Layout &amp; Tools · Controls &amp; Touch &amp; Vibrate</p>

> [!NOTE]
> **Meta Page** is built specifically for **Metalio E-Ink4-Plus** (latest: **`1.6.0`**). The [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) supports flashing the latest release or any older version (`1.0.0` – `1.6.0`). See [Releases](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) for changelogs.

## Key Features

- **Offline Reading & Vietnamese Typography**: Opens EPUB and TXT directly from the TF card with embedded **Literata (OFL 1.1)** font, inline EPUB **Footnote Popup**, balanced margins, instant page count, and **Dark Mode**.
- **Live Layout Preview**: Customize Publisher/Uniform layout, font, weight, size, line spacing, margins, paragraph gap, and Header/Footer with live preview and per-book or global presets.
- **Battery, Overnight Sleep & Frontlight**: True 1% battery (`BQ27220`), `CX25601N` charger init, overnight sleep power optimization with configurable **Auto Sleep** (`0–60 min`) & **Auto Power Off** (`0–360 min`), night-friendly **Bright / Warm** sliders, and **Book Cover** sleep screen even from Library.
- **Controls, Touch & Vibrate**: Remap all 6 keys (`AI`, `Vol+`, `Vol-`, `Orange dot`, `Left/Right pill`), `3×3` reading touch zones, and toggle **Vibrate** haptic feedback ON/OFF.
- **Transfer, File Explorer & Sync**: Built-in **File Explorer** (browse SD card, open books, recursive delete), clean `/Books/` folder (book metadata stored in `MetaPage/books/`), USB & Wi-Fi Transfer, KOReader Sync (KOSync), StarDict dictionaries, and Wi-Fi OTA updates.

## Quick Start

1. Connect **Metalio E-Ink4-Plus** via USB data cable and open the [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) in Chrome or Edge.
2. For first-time installation from stock firmware, choose **Full Clean Install (Erase Flash)**; devices already on Meta Page `1.0.0+` can update directly over Wi-Fi via **Settings → Firmware Update**.
3. Copy EPUB/TXT books into `Books/` on the TF card (via card reader, USB Transfer, or Wi-Fi Transfer).

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts
├── LockScreens/    Optional PNG / JPEG sleep screen images
├── Dictionaries/   Optional StarDict dictionaries
└── MetaPage/       Settings, reading progress (MetaPage/books/), cache & data
```

> [!IMPORTANT]
> The device does not support TF card hot-swapping — power off or reboot after removing/inserting the card.

## Building Locally (Windows / ESP-IDF v6.1)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
idf.py -C firmware -B build\metalio4plus `
  -D PICO_PAGE_BOARD=metalio_e_ink4_plus `
  -D SDKCONFIG_DEFAULTS=board_metalio_e_ink4_plus/sdkconfig.defaults `
  build
```

Desktop simulator (MSYS2 UCRT64):

```powershell
.\run_simulator.bat
```

## Acknowledgements & License

**Meta Page** is an independent fork of [Pico Page](https://picopage.wulu.zone/) (licensed under [GPL-3.0-or-later](LICENSE) with the ESP-IDF linking exception), built on [ESP-IDF](https://github.com/espressif/esp-idf), epdiy, and KOReader/CREngine references. The embedded default font **Literata** is licensed under [SIL OFL 1.1](https://scripts.sil.org/OFL).
