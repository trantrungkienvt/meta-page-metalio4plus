# Meta Page

**Read your own books, pick up right where you left off.**

Open-source e-reader firmware for the **Metalio E-Ink4-Plus** (`ESP32-S31NRV16`, 4.7" 684×1216 E-Ink, 16 MB Flash, 16 MB PSRAM, dual warm/cool frontlight). Copy EPUB or TXT files onto your TF card for offline reading, or sync exact positions with KOReader.

[Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) · [Releases (VI / EN)](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-gallery-1.png">
    <img src="docs/screenshots/readme-gallery-1.png" width="880" alt="Metalio E-Ink4-Plus showing Library, Reading View, Reading Tools, and Live Layout Preview">
  </a>
</p>
<p align="center">Library · Reading View · Reading Tools (±1% Bright / Warm) · Live Layout Preview</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-2.png">
    <img src="docs/screenshots/readme-gallery-2.png" width="880" alt="Metalio E-Ink4-Plus showing Controls & Touch & Vibrate, Reading & Panel VCOM, Download Fonts, and File Explorer">
  </a>
</p>
<p align="center">Controls, Touch &amp; Vibrate · Refresh &amp; Panel VCOM · Download Fonts (CJK Fallback) · File Explorer</p>

> [!NOTE]
> **Meta Page** is built specifically for **Metalio E-Ink4-Plus**. The [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) supports flashing the latest release or any older version (`1.0.0+`). See [Releases](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) for changelogs.

## Key Features

- **Offline Reading & Typography**: Opens EPUB and TXT directly from the TF card with embedded **Literata (OFL 1.1)** (English & Vietnamese), inline EPUB **Footnote Popup**, instant page count, **Dark Mode**, and live **Publisher / Uniform** layout preview (font, weight, size, line spacing, margins, paragraph gap, Header & Footer).
- **Download Fonts & Multi-Fallback**: Download compact E-Ink CJK fonts (**Chinese / Japanese / Korean**) directly over Wi-Fi in **Settings → Download Fonts** and enable up to 6 fallback fonts simultaneously while keeping your main reading font.
- **E-Ink Display & Frontlight**: **Clear**, **Balanced** (16-gray), and **Fast** refresh modes, live **Panel VCOM** slider (`-1000` to `-3000 mV`, step `50 mV`, with Reset), immediate HV rail cutoff after every frame for outdoor sunlight stability, and redesigned **Reading Tools** with draggable **Bright / Warm** sliders plus `±1%` fine-step buttons.
- **Battery & Overnight Sleep**: True 1% battery (`BQ27220`), `CX25601N` charger init, configurable **Auto Sleep** (`0–60 min`) & **Auto Power Off** (`0–360 min`), and **Book Cover** sleep screen from both Reading and Library.
- **Controls, Touch & Vibrate**: Remap all 6 keys (`AI`, `Vol+`, `Vol-`, `Orange dot`, `Left/Right pill`), `3×3` reading touch zones, and toggle **Vibrate** haptic feedback ON/OFF.
- **Transfer, File Explorer & Sync**: Built-in **File Explorer** (browse TF card, open books, recursive delete), clean `/Books/` folder (`MetaPage/books/` metadata), USB & Wi-Fi Transfer, KOReader Sync (KOSync), StarDict dictionaries, and Wi-Fi OTA updates.

## Quick Start

1. Connect **Metalio E-Ink4-Plus** via USB data cable and open the [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) in Chrome or Edge.
2. For first-time installation from stock firmware, choose **Full Clean Install (Erase Flash)**; devices already on Meta Page `1.0.0+` can update over Wi-Fi via **Settings → Firmware Update**.
3. Copy EPUB/TXT books into `Books/` on the TF card (via card reader, USB Transfer, or Wi-Fi Transfer).

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts & downloaded CJK fallbacks
├── LockScreens/    Optional PNG / JPEG sleep screen images
├── Dictionaries/   Optional StarDict dictionaries
└── MetaPage/       Settings, reading progress (MetaPage/books/), cache & logs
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
