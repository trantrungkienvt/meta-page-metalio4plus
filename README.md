# Meta Page

<p align="left">
  <strong>English</strong> · <a href="README.vi.md">Tiếng Việt</a>
</p>

**Read your own books, pick up right where you left off.**

Open-source e-reader firmware for the **Metalio E-Ink 4 Plus** (`ESP32-S31NRV16`, 4.7" 684×1216 E-Ink, 16 MB Flash, 16 MB PSRAM, dual warm/cool frontlight). Copy EPUB or TXT files onto your TF card for distraction-free offline reading, or sync exact positions with KOReader.

[Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) · [Releases (EN / VI)](https://github.com/trantrungkienvt/meta-page-metalio4plus/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-gallery-1.png">
    <img src="docs/screenshots/readme-gallery-1.png" width="880" alt="Meta Page 2.0.0: Library, Reading View, Reading Tools, and Live Layout Preview">
  </a>
</p>
<p align="center">Library · Reading View · Reading Tools (Frontlight &amp; Dark Mode) · Live Layout Preview</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-2.png">
    <img src="docs/screenshots/readme-gallery-2.png" width="880" alt="Meta Page 2.0.0: Quick Jump, Reading Statistics, Power & Sleep, and Bookshelf Collage Lock Screen">
  </a>
</p>
<p align="center">Quick Jump · Reading Statistics · Power &amp; Sleep · Bookshelf Collage Lock Screen</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-3.png">
    <img src="docs/screenshots/readme-gallery-3.png" width="880" alt="Meta Page 2.0.0: KOReader Sync, Refresh & Panel VCOM, Header & Footer, and File Explorer">
  </a>
</p>
<p align="center">KOReader Sync · Refresh &amp; Panel VCOM · Header &amp; Footer · File Explorer</p>

> [!NOTE]
> **Meta Page** is built specifically for **Metalio E-Ink 4 Plus**. The [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) supports flashing the latest `2.0.0` release or any older version (`1.0.0+`). Devices already running Meta Page can update directly over Wi-Fi via **Settings → Firmware Update**.

## What's New in 2.0.0

- Refreshed the entire UI in a clean, high-contrast **Literata Duo** style for a consistent look across every screen.
- Consolidated the reader's navigation bar into a single row (**Contents · Layout · Sync · Mode**), expanded **Live Preview**, and added loop-around page turning.
- Introduced the **Bookshelf Collage** lock screen, displaying real book covers tilted at 15° with **Recent / Random** modes, custom titles, and live preview.
- Upgraded **File Explorer** with full file operations: **Copy / Paste**, **Move**, **Rename**, **New Folder**, and **Delete**.
- Mapped the **AI button** to toggle the frontlight, boosted haptic feedback by +50%, added dropdown menus for **Header & Footer**, and switched reading progress to readable file names in `MetaPage/books/`.
- Fixed the 50 mV **Panel VCOM** slider bug, centered the **Quick Jump** cursor, updated the **Metalio E-Ink 4 Plus** layout diagram in Help, and resolved text clipping in the yearly calendar, reading stats, and About screen.

## Key Features

- **Literata Duo & Offline Reading**: Built-in crisp **Literata Regular & Bold (OFL 1.1)** fonts; EPUB/TXT support, floating footnote popups, **Dark Mode**, **Quick Jump**, and live previews for **Publisher / Uniform** layouts.
- **Lock Screens & Long Battery Life**: 5 standby modes (**Book Cover**, **Keep Current Page**, **Minimal**, **Custom Image/PNG**, and **Bookshelf Collage**); two-stage sleep with **Auto Sleep** (`0–60 min`) and **Auto Power Off** (`0–360 min`) with roughly 0–1% overnight drain.
- **E-Ink & Dual-Tone Frontlight**: 3 refresh modes (**Clear**, **Balanced** 16-level grayscale, **Fast**), live **Panel VCOM** tuning (`-1000` to `-3000 mV` in `50 mV` steps), instant high-voltage cutoff, and **Brightness / Warmth** sliders with `±1%` fine controls.
- **Headers, Footers & Reading Stats**: Customize titles, clock, progress, and battery via dropdowns; track habits with a 7-day chart, monthly/yearly heatmaps, and per-book stats.
- **Buttons, Touch & Haptics**: Remap all 6 buttons (`AI`, `Vol+`, `Vol−`, `Orange Button`, and 2 bottom touch keys), customize the `3×3` in-reader touch grid, and toggle haptic feedback.
- **File Management & Connectivity**: Full **File Explorer**, Wi-Fi CJK font downloads (up to 6 fallback fonts), USB/Wi-Fi book transfer, **KOReader Sync**, **StarDict** offline dictionaries, and OTA updates.

## Quick Start

1. Connect **Metalio E-Ink 4 Plus** via USB data cable and open the [Web Flasher](https://trantrungkienvt.github.io/meta-page-metalio4plus/) in Chrome or Edge.
2. For first-time installation from stock firmware, choose **Full Clean Install (Erase Flash)**; devices already on Meta Page `1.0.0+` can update over Wi-Fi via **Settings → Firmware Update**.
3. Copy EPUB/TXT books into `Books/` on the TF card (via card reader, USB Transfer, or Wi-Fi Transfer).

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts & downloaded CJK fallbacks
├── LockScreens/    Optional PNG / JPEG sleep screen images
├── Dictionaries/   Optional StarDict dictionaries
└── MetaPage/       Settings, reading progress (MetaPage/books/<Book Name>/), cache & logs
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
