#include "pico_page/platform.h"
#include "usb_block_range.h"
#include "boards/common/display/epdiy/panel/epd_board_adapter.h"
#include "config.h"

#include <algorithm>
#include <atomic>
#include <cstring>

#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/esp_cache_private.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"

namespace {
constexpr char tag[] = "metalio_usb";
enum class UsbDriverState { Stopped, Running, Unconfirmed };
enum class MediaReadiness { Ready, Unavailable };

sdmmc_card_t card{};
std::atomic<bool> accepting{false}, invalidated{false}, ejected{false};
bool host_started = false;
UsbDriverState usb_driver = UsbDriverState::Stopped;
std::uint8_t* sector = nullptr;
void* dma_buffer = nullptr;
constexpr std::uint32_t sector_bytes = 512;
constexpr std::uint32_t kTransferSectors = 32; // 16 KB multi-sector DMA block (CMD18/CMD25)
constexpr std::size_t kTransferBytes = kTransferSectors * sector_bytes;
constexpr std::size_t s31_dma_bytes = 4096;

enum {
    kItfNumMsc = 0,
    kItfNumTotal,
};
enum {
    kEdptMscOut = 0x01,
    kEdptMscIn = 0x81,
};
constexpr int kTusbDescTotalLen = TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN;

const tusb_desc_device_t kDeviceDesc = {
    .bLength = sizeof(kDeviceDesc),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x303A,
    .idProduct = 0x4002,
    .bcdDevice = 0x0100,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

const std::uint8_t kMscFsConfigDesc[] = {
    TUD_CONFIG_DESCRIPTOR(1, kItfNumTotal, 0, kTusbDescTotalLen, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_MSC_DESCRIPTOR(kItfNumMsc, 0, kEdptMscOut, kEdptMscIn, 64),
};

#if CONFIG_IDF_TARGET_ESP32S31
const std::uint8_t kMscHsConfigDesc[] = {
    TUD_CONFIG_DESCRIPTOR(1, kItfNumTotal, 0, kTusbDescTotalLen, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_MSC_DESCRIPTOR(kItfNumMsc, 0, kEdptMscOut, kEdptMscIn, 512),
};
#endif

bool check_s31_dma_buffer(int slot, const void* buffer, std::size_t size) {
    return esp_ptr_internal(buffer) && sdmmc_host_check_buffer_alignment(slot, buffer, size);
}

MediaReadiness check_media() {
    if (!accepting.load() || invalidated.load() || ejected.load()) return MediaReadiness::Unavailable;
    return MediaReadiness::Ready;
}

void report_media_unavailable(std::uint8_t lun) {
    tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3a, 0);
}

std::int32_t transfer(std::uint8_t lun, std::uint32_t lba, std::uint32_t offset, void* buffer,
                      std::uint32_t size, bool write) {
    if (lun || !accepting.load() || !buffer || size > INT32_MAX) return -1;
    const std::uint64_t start = std::uint64_t(lba) * sector_bytes + offset;
    if (!pico_page::usb_block_range(card.csd.capacity, lba, offset, size)) {
        tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x21, 0);
        return -1;
    }
    auto readiness = check_media();
    auto* bytes = static_cast<std::uint8_t*>(buffer);
    std::uint32_t done = 0;
    while (readiness == MediaReadiness::Ready && done < size) {
        const auto position = start + done;
        const auto block = static_cast<std::uint32_t>(position / sector_bytes);
        const auto within = static_cast<std::uint32_t>(position % sector_bytes);
        const std::uint32_t remaining = size - done;
        bool ok = true;
        std::uint32_t count = 0;
        if (within == 0 && remaining >= sector_bytes) {
            // Fast path: multi-sector DMA transfer (up to 16 KB / 32 sectors per SDMMC command)
            const std::uint32_t sectors = std::min(remaining / sector_bytes, kTransferSectors);
            count = sectors * sector_bytes;
            if (write) {
                std::memcpy(sector, bytes + done, count);
                ok = sdmmc_write_sectors(&card, sector, block, sectors) == ESP_OK;
            } else {
                ok = sdmmc_read_sectors(&card, sector, block, sectors) == ESP_OK;
                if (ok) std::memcpy(bytes + done, sector, count);
            }
        } else {
            // Unaligned or partial-sector fallback (read-modify-write)
            count = std::min(remaining, sector_bytes - within);
            ok = sdmmc_read_sectors(&card, sector, block, 1) == ESP_OK;
            if (ok && write) {
                std::memcpy(sector + within, bytes + done, count);
                ok = sdmmc_write_sectors(&card, sector, block, 1) == ESP_OK;
            } else if (ok) {
                std::memcpy(bytes + done, sector + within, count);
            }
        }
        if (!ok) {
            invalidated.store(true);
            tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, write ? 0x0c : 0x11, 0);
            return -1;
        }
        done += count;
        if (done < size) readiness = check_media();
    }
    if (readiness != MediaReadiness::Ready) {
        report_media_unavailable(lun);
        return -1;
    }
    return static_cast<std::int32_t>(size);
}
}

namespace pico_page::platform {
bool start_usb_storage(std::string& error) {
    error.clear();
    if (host_started || usb_driver != UsbDriverState::Stopped || sector || dma_buffer) {
        error = "USB storage already initialized";
        return false;
    }
    if (!release_card_for_usb(error)) return false;

    // Ensure SDIO pins are released from any light-sleep hold before raw SDMMC init.
    for (int pin = 20; pin <= 25; ++pin) {
        gpio_hold_dis(static_cast<gpio_num_t>(pin));
    }

    const std::uint32_t dma_caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
    std::size_t alignment = 4;
    if (esp_cache_get_alignment(dma_caps, &alignment) != ESP_OK || alignment < 4) alignment = 4;
    sector = static_cast<std::uint8_t*>(heap_caps_aligned_alloc(alignment, kTransferBytes, dma_caps));
    dma_buffer = heap_caps_aligned_alloc(alignment, s31_dma_bytes, dma_caps);
    if (!sector || !dma_buffer) {
        heap_caps_free(sector); sector = nullptr;
        heap_caps_free(dma_buffer); dma_buffer = nullptr;
        error = "USB storage allocation failed";
        return false;
    }

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    // Use 20 MHz 4-bit SDMMC on ESP32-S31 so every microSD card initializes reliably for USB MSC.
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;
#if CONFIG_IDF_TARGET_ESP32S31
    host.check_buffer_alignment = check_s31_dma_buffer;
#endif
    host.dma_aligned_buffer = dma_buffer;
    host.unaligned_multi_block_rw_max_chunk_size = s31_dma_bytes / sector_bytes;

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = SDMMC_CLK_PIN;
    slot.cmd = SDMMC_CMD_PIN;
    slot.d0 = SDMMC_D0_PIN;
    slot.d1 = SDMMC_D1_PIN;
    slot.d2 = SDMMC_D2_PIN;
    slot.d3 = SDMMC_D3_PIN;
    slot.cd = slot.wp = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    auto result = sdmmc_host_init();
    host_started = result == ESP_OK;
    if (result == ESP_OK) result = sdmmc_host_init_slot(host.slot, &slot);
    if (result == ESP_OK) result = sdmmc_card_init(&host, &card);
    if (result == ESP_OK && card.csd.sector_size != sector_bytes) result = ESP_ERR_NOT_SUPPORTED;
    if (result != ESP_OK) {
        if (host_started) { sdmmc_host_deinit(); host_started = false; }
        heap_caps_free(sector); sector = nullptr;
        heap_caps_free(dma_buffer); dma_buffer = nullptr;
        error = esp_err_to_name(result);
        return false;
    }

    invalidated.store(false);
    ejected.store(false);
    accepting.store(true);

    // Metalio E-Ink4-Plus: route USB data lines to ESP32-S31 HS UTMI PHY via ANA_SW (low = MSC).
    gpio_hold_dis(ANA_SW_GPIO);
    epd_board_adapter_ana_sw_set(false);
    vTaskDelay(pdMS_TO_TICKS(150));

    tinyusb_config_t config = TINYUSB_DEFAULT_CONFIG();
    static const char* strings[] = {"\x09\x04", "Meta Page", "Metalio 4 Plus TF", "META-M4P-TF", "TF Card"};
    config.descriptor.device = &kDeviceDesc;
    config.descriptor.string = strings;
    config.descriptor.string_count = 5;
    config.descriptor.full_speed_config = kMscFsConfigDesc;
#if CONFIG_IDF_TARGET_ESP32S31
    config.descriptor.high_speed_config = kMscHsConfigDesc;
#endif

    result = tinyusb_driver_install(&config);
    if (result == ESP_OK) {
        usb_driver = UsbDriverState::Running;
        ESP_LOGI(tag, "USB MSC started (S31 HS UTMI @ 20MHz SDMMC)");
        return true;
    }
    accepting.store(false);
    epd_board_adapter_ana_sw_set(true);
    error = esp_err_to_name(result);
    if (result == ESP_ERR_TIMEOUT || result == ESP_ERR_INVALID_STATE || tud_inited()) {
        usb_driver = UsbDriverState::Unconfirmed;
    }
    return false;
}

bool stop_usb_storage(std::string& error) {
    error.clear();
    accepting.store(false);
    if (usb_driver != UsbDriverState::Stopped) {
        tud_disconnect();
        vTaskDelay(pdMS_TO_TICKS(150));
        usb_driver = UsbDriverState::Unconfirmed;
        const auto result = tinyusb_driver_uninstall();
        if (result != ESP_OK) {
            error = esp_err_to_name(result);
            return false;
        }
        usb_driver = UsbDriverState::Stopped;
        epd_board_adapter_ana_sw_set(true);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (host_started) {
        const auto result = sdmmc_host_deinit();
        if (result != ESP_OK) {
            error = esp_err_to_name(result);
            return false;
        }
        host_started = false;
    }
    heap_caps_free(sector); sector = nullptr;
    heap_caps_free(dma_buffer); dma_buffer = nullptr;
    return true;
}
}

extern "C" {
void msc_storage_mount_to_usb(void) {}
void msc_storage_mount_to_app(void) {}
void tud_msc_inquiry_cb(uint8_t, uint8_t vendor[8], uint8_t product[16], uint8_t revision[4]) {
    std::memcpy(vendor, "MetaPage", 8);
    std::memcpy(product, "Metalio4Plus TF ", 16);
    std::memcpy(revision, "1.0 ", 4);
}
bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    if (!lun && check_media() == MediaReadiness::Ready) return true;
    report_media_unavailable(lun);
    return false;
}
void tud_msc_capacity_cb(uint8_t, uint32_t* count, uint16_t* size) {
    *count = accepting.load() ? card.csd.capacity : 0;
    *size = sector_bytes;
}
bool tud_msc_start_stop_cb(uint8_t lun, uint8_t, bool start, bool load_eject) {
    if (lun || !accepting.load()) return false;
    if (load_eject) ejected.store(!start);
    return true;
}
int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void* buffer, uint32_t size) {
    return transfer(lun, lba, offset, buffer, size, false);
}
int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t size) {
    return transfer(lun, lba, offset, buffer, size, true);
}
int32_t tud_msc_scsi_cb(uint8_t lun, const uint8_t command[16], void*, uint16_t) {
    if (command[0] == 0x35 || command[0] == SCSI_CMD_PREVENT_ALLOW_MEDIUM_REMOVAL) return 0;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0);
    return -1;
}
}
