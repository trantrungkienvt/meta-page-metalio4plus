# Meta Page — Metalio E-Ink4-Plus

**Read your own books, pick up right where you left off.**

Open-source e-reader firmware for the **Metalio E-Ink4-Plus** (`ESP32-S31NRV16`, 16 MB Flash, 16 MB PSRAM, 684×1216 E-Ink display, dual warm/cool frontlight), forked from Pico Page.

- **Web Flasher (Chrome / Edge, supports all versions `1.0.0` – `1.6.0`)**: https://trantrungkienvt.github.io/meta-page-metalio4plus/
- **Releases (VI / EN)**: https://github.com/trantrungkienvt/meta-page-metalio4plus/releases
- **OTA Manifest (`gh-pages`)**: https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/manifest.json

## Screenshots

| Library (Real Device) | Reading View (Literata) | Layout & Tools | File Explorer |
| :---: | :---: | :---: | :---: |
| ![Library on Metalio E-Ink4-Plus](docs/screenshots/device-library.jpg) | ![Vietnamese Reading View](docs/screenshots/reading.jpg) | ![Reading Layout Tools](docs/screenshots/layout-tools.jpg) | ![Built-in File Explorer](docs/screenshots/file-explorer.png) |

## Highlights (up to 1.6.0)

- **Reading & Typography**: Built-in **Literata (OFL 1.1)** font (English + Vietnamese), Publisher & Uniform layouts, Dark Mode, balanced margins, inline EPUB **Footnote Popup**, Page-Turn Effects (Ripple, Diagonal, TouchPosition), and instant page count display.
- **Battery, Sleep & Frontlight**: True 1% battery reporting (`BQ27220`), `CX25601N` charger init, overnight sleep power optimization with configurable **Auto Sleep** (`0–60 min`) & **Auto Power Off** (`0–360 min`), night-friendly warm/cool frontlight sliders, and Book Cover sleep screen even from Library.
- **Controls, Touch & Vibrate**: Remap all 6 keys (`AI`, `Vol+`, `Vol-`, `Orange dot`, `Left/Right pill`), `3×3` reading touch grid, and toggle **Vibrate** haptic feedback ON/OFF.
- **Storage & Transfer**: Built-in **File Explorer** (browse SD folders, open books, recursive delete), clean `/Books/` folder (per-book metadata stored in `MetaPage/books/`), USB File Transfer, Wi-Fi Transfer (local network or hotspot), KOReader Sync (KOSync), StarDict dictionaries, and Wi-Fi OTA updates.

## Hardware Controls (Default)

| Control | Default Action |
|---|---|
| `AI (Top)` / `Orange dot` | Full E-Ink refresh (customizable, including Library shortcut) |
| `Vol+` / `Left pill` | Previous page |
| `Vol-` / `Right pill` | Next page |
| `Power` | Sleep / wake (long press for power menu) |
| Reading screen (`3×3` grid) | Top-center opens toolbar; other 8 zones turn pages |

All 6 keys, `3×3` touch zones, and **Vibrate** can be customized in **Settings → Controls & Touch & Vibrate**.

## TF Card Folder Structure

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

Run the Windows desktop simulator (MSYS2 UCRT64):

```powershell
.\run_simulator.bat
```

## Acknowledgements & License

**Meta Page** is an independent fork of [Pico Page](https://picopage.wulu.zone/) (licensed under [GPL-3.0-or-later](LICENSE) with the ESP-IDF linking exception), built on [ESP-IDF](https://github.com/espressif/esp-idf), epdiy, and KOReader/CREngine references. The embedded default font **Literata** is licensed under [SIL OFL 1.1](https://scripts.sil.org/OFL).
