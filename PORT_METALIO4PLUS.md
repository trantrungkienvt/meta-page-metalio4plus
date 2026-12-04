# Pico Page — Metalio E-Ink4-Plus Port

Port of **Pico Page** reading firmware from Read Pico (`esp32s3`) to **Metalio E-Ink4-Plus** (`esp32s31`).

## Hardware Mapping

| Subsystem | Read Pico (`platform_read_pico`) | Metalio E-Ink4-Plus (`platform_metalio_e_ink4_plus`) |
|---|---|---|
| **MCU** | ESP32-S3 (Xtensa, 16 MB Flash, 80 MHz Octal PSRAM) | ESP32-S31 (RISC-V, 16 MB Flash, 200 MHz Octal PSRAM) |
| **Display** | 4.7" 684×1216 (native 1216×684) EPDiy + SY7636A | 4.7" 684×1216 (`E0470A14_AF` / `ED047TC2_1216`) EPDiy + TPS65185 + TCA9555 |
| **Touch** | CST836U + 3 touch keys | FT6336U (`0x38`, INT=GPIO5, RST=TCA9555 P12) + 3 bezel virtual keys |
| **Buttons** | K1 / K2 / K3 + PMU Power | Bezel `PREV` / `Vol+` (P10) → **K1**; Bezel `HOME` / `BOOT` (GPIO61) → **K2** (ForceRefresh); Bezel `NEXT` / `Vol-` (P11) → **K3**; `POWER` (P17) → **Power / PowerLong** |
| **Storage** | 1-bit SDMMC | 4-bit SDMMC Slot 0 (CLK=24, CMD=25, D0..D3=20..23) + S31 internal DMA buffer |
| **USB MSC** | ESP32-S3 OTG FS | ESP32-S31 HS UTMI + `ANA_SW` (GPIO36 low = MSC, high = normal) |
| **Battery** | Read Pico PMU | TI BQ27220 (`0x55`) on shared I2C (`I2C_NUM_1`, SDA=GPIO0, SCL=GPIO1) |
| **RTC** | Read Pico PMU | NXP PCF8563 (`0x51`) on shared I2C |
| **Sleep / Power Off** | S3 light sleep + PMU host power-off | S31 light sleep (`s31_sleep_sdk.cmake` PMU PSRAM clock handoff) + EXT1 wake on GPIO2 + TCA9555 P13 power-off pulse train |
| **Frontlight** | None | `FL_COOL_PIN` (GPIO6) / `FL_WARM_PIN` (GPIO7) forced off at boot & sleep |

## Build Instructions (ESP-IDF v6.1)

1. Install & activate **ESP-IDF v6.1** (with `esp32s31` target support).
2. Prepare fonts (first time only):
   ```sh
   python3 tools/setup_fonts.py
   ```
3. Build for Metalio E-Ink4-Plus:
   - **Windows PowerShell**:
     ```powershell
     .\tools\build_metalio4plus.ps1
     ```
   - **Linux / macOS / Git Bash**:
     ```sh
     sh tools/build_metalio4plus.sh
     ```
4. Flash to Metalio E-Ink4-Plus (back up your original flash first!):
   ```sh
   idf.py -C firmware -B firmware/build-metalio4plus -p <PORT> flash monitor
   ```

> [!WARNING]
> Flashing replaces the partition table (`partitions.build.csv`, 2× 7 MB OTA slots) and firmware on internal Flash. Back up the original Metalio firmware and calibration data before flashing.

## On-Device Verification Checklist

- [ ] First compile with ESP-IDF v6.1 (`esp32s31` target)
- [ ] Boot & display geometry (`684×1216`), VCOM (`EPD_VCOM_MV = 1200`), GC16 clear & GL16 partial refresh
- [ ] FT6336U touch accuracy & bezel virtual keys (`PREV`=K1, `HOME`=K2, `NEXT`=K3)
- [ ] Physical buttons (`Vol+`=K1, `Vol-`=K3, `BOOT`=K2, `Power` short=Sleep, `Power` long=Power menu)
- [ ] 4-bit SDMMC mount at `/sdcard` & reading EPUB/TXT from `Books/`
- [ ] USB MSC (`ANA_SW` switching + High-Speed transfer + safe eject)
- [ ] Wi-Fi station / AP upload portal / KOReader sync + PCF8563 RTC persistence
- [ ] BQ27220 battery percentage & charging status
- [ ] S31 light sleep & wake via Power button; hardware power-off via P13 pulse train
