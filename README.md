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

- Complete **Literata Duo** editorial E-Ink UI redesign across all tabs, reading menus, modals, and sub-screens.
- Unified 1-row in-book menu (`Contents · Layout · Sync · Mode`) with enlarged Live Preview, single-line action bar, and wrap-around pagination.
- New **Bookshelf Collage** lock screen with 15° tilted real book covers, **Recent / Random** order switch, custom title, and live preview.
- Upgraded **File Explorer** with **Copy / Paste**, **Move**, **Rename**, **New Folder**, and **Delete**.
- Added **Frontlight toggle** to the AI button, +50% stronger haptic vibration, Header & Footer dropdown menus, and human-readable `MetaPage/books/<Book Name>/` progress folders.
- Fixed Panel VCOM 50 mV slider dragging, Quick Jump cursor alignment, Help hardware guide for Metalio E-Ink 4 Plus, and truncated labels in Year Calendar, Book Statistics, and About.

## Key Features

- **Literata Duo UI & Offline Reading**: Embedded **Literata Regular & Bold (OFL 1.1)** with full English and Vietnamese support, direct EPUB/TXT reading, inline EPUB **Footnote Popup**, **Dark Mode**, **Quick Jump** (by chapter or percentage), and live **Publisher / Uniform** layout preview (font, 5-level weight, size, spacing, margins, paragraph gap, indent, alignment).
- **Bookshelf Collage & Flexible Sleep**: 5 sleep screen styles (**Book Cover**, **Keep Book Page**, **Simple**, **Custom Image / Transparent PNG Overlay**, and **Bookshelf Collage** with Recent/Random shuffle & custom sticker title), plus two-stage **Auto Sleep** (`0–60 min`) and **Auto Power Off** (`0–360 min`) with ~0–1% overnight drain.
- **E-Ink Display & Dual Frontlight**: **Clear**, **Balanced** (16-gray), and **Fast** refresh modes, configurable full-refresh interval, experimental page-turn effects, live **Panel VCOM** calibration slider (`-1000` to `-3000 mV`, step `50 mV`), immediate HV rail cutoff for outdoor sunlight stability, and draggable **Brightness / Warmth** sliders with `±1%` fine control.
- **Header, Footer & Reading Statistics**: Customizable reading header/footer with modal dropdown pickers (title, clock, progress, battery, progress bar thickness) and built-in **Reading Statistics** (daily chart, year/month heatmap calendars, and per-book stats).
- **Controls, Touch & Haptics**: Remap all 6 hardware/capacitive keys (`AI` including global Frontlight toggle, `Vol+`, `Vol−`, `Orange dot`, `Left/Right pill`), `3×3` reading tap zones, and haptic vibration feedback.
- **File Explorer, Fonts & Connect**: Built-in **File Explorer** (**Copy / Paste**, **Move**, **Rename**, **New Folder**, **Delete**), Wi-Fi **Download Fonts** (CJK fallbacks, up to 6 active simultaneously), **USB & Wi-Fi Transfer**, **KOReader Sync**, **StarDict** offline dictionaries, readable `MetaPage/books/` progress storage, and one-tap **Wi-Fi OTA** updates.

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
