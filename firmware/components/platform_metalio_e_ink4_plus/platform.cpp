#include "pico_page/platform.h"
#include "display_geometry.h"
#include "panel_power.h"
#include "rtc_clock.h"
#include "touch_moves.h"
#include "pico_page/power_key.h"

#include "config.h"
#include "boards/common/bus/flash_access_priv.h"
#include "boards/common/bus/i2c/power_i2c.h"
#include "boards/common/bus/i2c/shared_i2c_bus.h"
#include "boards/common/display/epdiy/epd_highlevel.h"
#include "boards/common/display/epdiy/epdiy.h"
#include "boards/common/display/epdiy/panel/epd_board_adapter.h"
extern "C" {
#include "boards/common/display/epdiy/tps65185/tps65185.h"
}
#include "boards/common/display/epdiy/waveforms/my_waveform.h"
#include "boards/common/power/bq27220/bq27220_gauge.h"
#include "boards/common/power/s31_sleep/s31_sleep.h"
#include "boards/common/rtc/pcf8563/pcf8563.h"
#include "boards/common/sensor/sc7a20h/sc7a20h.h"
#include "boards/common/storage/sdmmc/sdmmc_storage.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <sys/stat.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/sdmmc_host.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_pm.h"
#include "esp_private/esp_cache_private.h"
#include "esp_private/esp_gpio_reserve.h"
#include "esp_rom_gpio.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "ff.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdmmc_cmd.h"
#include "soc/cnnt_io_mux_struct.h"
#include "soc/gpio_sig_map.h"

namespace {
constexpr char tag[] = "metalio_platform";
constexpr i2c_port_t kI2cPort = I2C_NUM_1;
constexpr int kI2cTimeoutMs = 50;
constexpr std::uint8_t kFtRegTdStatus = 0x02;
constexpr std::uint8_t kFtRegIntMode = 0xA4;
constexpr std::uint8_t kFtRegPmode = 0xA5;
constexpr std::uint8_t kFtPmodeHibernate = 0x03;
constexpr std::uint8_t kFtRegChipId = 0xA3;
constexpr int kFtEventDown = 0;
constexpr int kFtEventUp = 1;
constexpr int kFtEventContact = 2;
constexpr std::size_t kSdDmaBytes = 16384;
constexpr std::size_t kSdDmaFallbackBytes = 4096;
constexpr std::int64_t kDebounceUs = 15'000;
constexpr std::int64_t kPowerLongPressUs = 1'500'000;
std::atomic<int> auto_power_off_minutes_cfg{30};
std::atomic<bool> haptic_enabled{false};
std::atomic<bool> haptic_stopped{false};
std::atomic<int> screen_offset_x{0};
std::atomic<int> screen_offset_y{0};

constexpr std::uint32_t kRtcVcomMagic = 0x4D564332u; // "MVC2"
struct RtcVcomCache {
    std::uint32_t magic;
    std::uint32_t mv;
    std::uint32_t inv_mv;
    std::uint32_t flags; // bit0=detected, bit1=probed_done
};
RTC_NOINIT_ATTR RtcVcomCache rtc_vcom_cache;

std::mutex vcom_mutex;
pico_page::platform::PanelVcomInfo detected_vcom{1200, "default", false};
std::atomic<std::uint32_t> vcom_revision{1};
std::atomic<bool> vcom_bg_running{false};
std::atomic<bool> vcom_bg_cancel{false};
std::atomic<bool> vcom_nvs_dirty{false};
std::int64_t boot_rail_ready_us = 0;

void retain_rtc_vcom(int mv, bool detected, bool probed_done) {
    rtc_vcom_cache.magic = 0;
    const std::uint32_t u = static_cast<std::uint32_t>(std::clamp(mv, EPD_VCOM_MIN_MV, EPD_VCOM_MAX_MV));
    rtc_vcom_cache.mv = u;
    rtc_vcom_cache.inv_mv = ~u;
    rtc_vcom_cache.flags = (detected ? 1u : 0u) | (probed_done ? 2u : 0u);
    rtc_vcom_cache.magic = kRtcVcomMagic;
}

bool load_rtc_vcom(int& mv_out, bool& detected_out, bool& probed_done_out) {
    if (rtc_vcom_cache.magic == kRtcVcomMagic &&
        rtc_vcom_cache.inv_mv == ~rtc_vcom_cache.mv &&
        rtc_vcom_cache.mv >= static_cast<std::uint32_t>(EPD_VCOM_MIN_MV) &&
        rtc_vcom_cache.mv <= static_cast<std::uint32_t>(EPD_VCOM_MAX_MV)) {
        mv_out = static_cast<int>(rtc_vcom_cache.mv);
        detected_out = (rtc_vcom_cache.flags & 1u) != 0;
        probed_done_out = (rtc_vcom_cache.flags & 2u) != 0;
        return true;
    }
    return false;
}

void save_vcom_nvs(int mv, const std::string& src, bool detected, bool probed_done) {
    retain_rtc_vcom(mv, detected, probed_done);
    nvs_handle_t nvs = 0;
    if (nvs_open("meta_vcom", NVS_READWRITE, &nvs) == ESP_OK) {
        if (detected && mv >= EPD_VCOM_MIN_MV && mv <= EPD_VCOM_MAX_MV) {
            nvs_set_i32(nvs, "mv", static_cast<std::int32_t>(mv));
        }
        if (!src.empty()) {
            const std::string trimmed = src.size() > 47 ? src.substr(0, 47) : src;
            nvs_set_str(nvs, "src", trimmed.c_str());
        }
        nvs_set_u8(nvs, "done", probed_done ? 1 : 0);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
}

bool bt_wait_ms(int ms, const std::atomic<bool>* cancel) {
    while (ms > 0) {
        if (cancel && cancel->load(std::memory_order_relaxed)) return false;
        const int slice = ms < 10 ? ms : 10;
        vTaskDelay(pdMS_TO_TICKS(slice));
        ms -= slice;
    }
    return !(cancel && cancel->load(std::memory_order_relaxed));
}

bool bt_send_cmd(const char* cmd) {
    const std::size_t len = std::strlen(cmd);
    return uart_write_bytes(UART_NUM_1, cmd, len) == static_cast<int>(len) &&
           uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(100)) == ESP_OK;
}

// Reads one complete CR/LF-terminated ASCII line from UART1 before deadline_us.
// Returns: 1 = complete line read, 0 = timeout/cancelled.
int bt_read_line(char* out, std::size_t cap, std::int64_t deadline_us, const std::atomic<bool>* cancel) {
    std::size_t used = 0;
    bool overflow = false;
    while (esp_timer_get_time() < deadline_us) {
        if (cancel && cancel->load(std::memory_order_relaxed)) return 0;
        const std::int64_t left_ms = (deadline_us - esp_timer_get_time()) / 1000;
        if (left_ms <= 0) break;
        const TickType_t wait = pdMS_TO_TICKS(left_ms < 20 ? left_ms : 20);
        unsigned char ch = 0;
        const int n = uart_read_bytes(UART_NUM_1, &ch, 1, wait);
        if (n <= 0) continue;
        if (ch == '\r' || ch == '\n') {
            if (used > 0 && !overflow) {
                out[used] = '\0';
                return 1;
            }
            used = 0;
            overflow = false;
        } else if (ch >= 32 && ch < 127) {
            if (used + 1 < cap) out[used++] = static_cast<char>(ch);
            else overflow = true;
        }
    }
    if (used > 0 && !overflow) {
        out[used] = '\0';
        return 1;
    }
    return 0;
}

bool parse_slot470_line(const char* line, int& out_mv) {
    if (const char* marker = std::strstr(line, "AT+RDATA=470,V1|")) {
        const char* num = marker + 16;
        char* end = nullptr;
        const long mv = std::strtol(num, &end, 10);
        if (end && *end == '|' &&
            mv <= -EPD_VCOM_MIN_MV && mv >= -EPD_VCOM_MAX_MV && (mv % 10) == 0) {
            out_mv = static_cast<int>(-mv);
            return true;
        }
    } else if (const char* alt = std::strstr(line, "AT+RDATA=470,")) {
        const char* p = alt + 13;
        while (*p && *p != '-' && *p != '\r' && *p != '\n') ++p;
        if (*p == '-') {
            char* end = nullptr;
            const long mv = std::strtol(p, &end, 10);
            if (end && end != p &&
                mv <= -EPD_VCOM_MIN_MV && mv >= -EPD_VCOM_MAX_MV && (mv % 10) == 0) {
                out_mv = static_cast<int>(-mv);
                return true;
            }
        }
    }
    return false;
}

bool probe_bt_slot470(int bt_attempts, int settle_ms, const std::atomic<bool>* cancel,
                      pico_page::platform::PanelVcomInfo& out, std::string& bt_diag) {
    out = {EPD_VCOM_MV, "default", false};
    bt_diag = "BT no reply";
#if defined(BOARD_HAS_VCOM) && BOARD_HAS_VCOM
    if (settle_ms > 0 && !bt_wait_ms(settle_ms, cancel)) return false;

    uart_config_t ucfg{};
    ucfg.baud_rate = 115200;
    ucfg.data_bits = UART_DATA_8_BITS;
    ucfg.parity = UART_PARITY_DISABLE;
    ucfg.stop_bits = UART_STOP_BITS_1;
    ucfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    ucfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(UART_NUM_1, 1024, 0, 0, nullptr, 0) != ESP_OK) {
        bt_diag = "BT UART busy";
        return false;
    }

    std::string bt_ver;
    std::string last_reply;
    bool mode_ok = false;

    if (uart_param_config(UART_NUM_1, &ucfg) == ESP_OK &&
        uart_set_pin(UART_NUM_1, BT_AUDIO_TX_PIN, BT_AUDIO_RX_PIN,
                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK) {
        char line[192]{};
        // 1) CloudZao / TreaderOS AT handshake: AT+RX=2 -> 700ms -> AT+MODE=1 -> wait "SET MODE 1" (up to 1000ms).
        for (int m_try = 0; m_try < 2 && !mode_ok; ++m_try) {
            if (cancel && cancel->load(std::memory_order_relaxed)) break;
            uart_flush_input(UART_NUM_1);
            if (!bt_send_cmd("AT+RX=2\r\n")) break;
            if (!bt_wait_ms(700, cancel)) break;
            uart_flush_input(UART_NUM_1);
            if (!bt_send_cmd("AT+MODE=1\r\n")) break;
            const std::int64_t mode_deadline = esp_timer_get_time() + 1'000'000;
            while (bt_read_line(line, sizeof(line), mode_deadline, cancel) > 0) {
                if (std::strstr(line, "SET MODE 1")) {
                    mode_ok = true;
                    break;
                }
                if (std::strstr(line, "ERROR") || std::strstr(line, "FAIL")) {
                    last_reply = line;
                    break;
                }
            }
        }

        // 2) Best-effort BT firmware version query (slot 470 requires >= V1.08 per CloudZao docs).
        if (!(cancel && cancel->load(std::memory_order_relaxed))) {
            uart_flush_input(UART_NUM_1);
            if (bt_send_cmd("AT+GVER=1\r\n")) {
                const std::int64_t ver_deadline = esp_timer_get_time() + 300'000;
                while (bt_read_line(line, sizeof(line), ver_deadline, cancel) > 0) {
                    if (const char* gv = std::strstr(line, "AT+GVER=")) {
                        const char* v = gv + 8;
                        std::string parsed_v;
                        while (*v && *v != ' ' && parsed_v.size() < 12) parsed_v.push_back(*v++);
                        if (!parsed_v.empty()) {
                            bt_ver = parsed_v;
                            break;
                        }
                    }
                    if (std::strstr(line, "ERROR") || std::strstr(line, "FAIL")) break;
                }
            }
        }

        // 3) Read factory VCOM slot 470 (1800ms timeout per CloudZao/TreaderOS; abort immediately on ERROR/FAIL).
        for (int attempt = 0; attempt < bt_attempts && !out.detected; ++attempt) {
            if (cancel && cancel->load(std::memory_order_relaxed)) break;
            if (attempt > 0 && !bt_wait_ms(60, cancel)) break;
            uart_flush_input(UART_NUM_1);
            if (!bt_send_cmd("AT+RDATA=470\r\n")) break;
            const std::int64_t read_deadline = esp_timer_get_time() + 1'800'000;
            bool got_error = false;
            while (bt_read_line(line, sizeof(line), read_deadline, cancel) > 0) {
                int mv = 0;
                if (parse_slot470_line(line, mv)) {
                    out = {mv, "BT slot 470", true};
                    break;
                }
                last_reply = line;
                if (std::strstr(line, "ERROR") || std::strstr(line, "FAIL")) {
                    got_error = true;
                    break;
                }
                if (std::strstr(line, "AT+RDATA=470,")) {
                    break; // Empty or invalid slot 470 record
                }
            }
            if (got_error && mode_ok) break; // Chip responded in Mode 1 with explicit AT ERROR; retrying won't help.
        }
    }

    (void)uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(50));
    uart_driver_delete(UART_NUM_1);
    // Keep BT TX pin pulled high when idle so the chip never sees a spurious break.
    gpio_reset_pin(BT_AUDIO_TX_PIN);
    gpio_set_direction(BT_AUDIO_TX_PIN, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BT_AUDIO_TX_PIN, GPIO_PULLUP_ONLY);

    if (!out.detected) {
        if (last_reply.size() > 14) last_reply.resize(14);
        if (!bt_ver.empty()) {
            bt_diag = "BT " + bt_ver + (last_reply.empty() ? " no470" : (" " + last_reply));
        } else if (!last_reply.empty()) {
            bt_diag = "BT " + last_reply;
        } else {
            bt_diag = "BT no reply";
        }
        ESP_LOGW(tag, "BT slot 470 unavailable: %s (mode_ok=%d)", bt_diag.c_str(), mode_ok ? 1 : 0);
    }
#else
    (void)bt_attempts; (void)settle_ms; (void)cancel;
#endif
    return out.detected;
}

void vcom_bg_worker(void*) {
    const std::int64_t elapsed_ms = (esp_timer_get_time() - boot_rail_ready_us) / 1000;
    const int settle_ms = elapsed_ms < 700 ? static_cast<int>(700 - elapsed_ms) : 0;
    pico_page::platform::PanelVcomInfo probed{};
    std::string bt_diag;
    const bool ok = probe_bt_slot470(1, settle_ms, &vcom_bg_cancel, probed, bt_diag);
    if (!vcom_bg_cancel.load(std::memory_order_relaxed)) {
        if (ok) {
            {
                std::lock_guard<std::mutex> lock(vcom_mutex);
                detected_vcom = probed;
            }
            epd_set_vcom(probed.mv);
            retain_rtc_vcom(probed.mv, true, true);
            vcom_nvs_dirty.store(true, std::memory_order_release);
            vcom_revision.fetch_add(1, std::memory_order_release);
            ESP_LOGW(tag, "Async BT VCOM loaded: -%d mV (%s)", probed.mv, probed.source.c_str());
        } else {
            int cur_mv = EPD_VCOM_MV;
            {
                std::lock_guard<std::mutex> lock(vcom_mutex);
                cur_mv = detected_vcom.mv;
                if (!detected_vcom.detected) detected_vcom.source = bt_diag;
            }
            retain_rtc_vcom(cur_mv, false, true);
            vcom_nvs_dirty.store(true, std::memory_order_release);
            vcom_revision.fetch_add(1, std::memory_order_release);
        }
    }
    vcom_bg_running.store(false, std::memory_order_release);
    vTaskDelete(nullptr);
}

void flush_vcom_nvs_if_dirty() {
    if (!vcom_nvs_dirty.exchange(false, std::memory_order_acq_rel)) return;
    pico_page::platform::PanelVcomInfo snap{};
    {
        std::lock_guard<std::mutex> lock(vcom_mutex);
        snap = detected_vcom;
    }
    save_vcom_nvs(snap.mv, snap.source, snap.detected, true);
}

void stop_vcom_bg() {
    if (!vcom_bg_running.load(std::memory_order_acquire)) return;
    vcom_bg_cancel.store(true, std::memory_order_release);
    for (int i = 0; i < 250 && vcom_bg_running.load(std::memory_order_acquire); ++i) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    vcom_bg_cancel.store(false, std::memory_order_release);
}
SemaphoreHandle_t haptic_mutex = nullptr;
TaskHandle_t haptic_task = nullptr;
portMUX_TYPE haptic_lock = portMUX_INITIALIZER_UNLOCKED;
std::int64_t last_haptic_us = 0;

void haptic_worker(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!haptic_mutex) continue;
        xSemaphoreTake(haptic_mutex, portMAX_DELAY);
        if (!haptic_enabled.load(std::memory_order_relaxed) || haptic_stopped.load(std::memory_order_relaxed)) {
            xSemaphoreGive(haptic_mutex);
            continue;
        }
        if (epd_board_adapter_motor_set(true) == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(38));
        }
        if (epd_board_adapter_motor_set(false) != ESP_OK) {
            (void)epd_board_adapter_motor_set(false);
        }
        xSemaphoreGive(haptic_mutex);
    }
}

void haptic_stop() {
    haptic_stopped.store(true, std::memory_order_release);
    if (haptic_mutex) {
        xSemaphoreTake(haptic_mutex, portMAX_DELAY);
        (void)epd_board_adapter_motor_set(false);
        xSemaphoreGive(haptic_mutex);
    }
}

void haptic_resume() {
    haptic_stopped.store(false, std::memory_order_release);
}
constexpr ledc_mode_t kFlLedcMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kFlLedcTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kFlChCool = LEDC_CHANNEL_0;
constexpr ledc_channel_t kFlChWarm = LEDC_CHANNEL_1;
constexpr ledc_timer_bit_t kFlLedcRes = LEDC_TIMER_10_BIT;
constexpr std::uint32_t kFlDutyMax = 1023;
constexpr std::uint32_t kFlFreqHz = 20000;

constexpr gpio_num_t kSdPins[] = {
    SDMMC_CLK_PIN, SDMMC_CMD_PIN, SDMMC_D0_PIN, SDMMC_D1_PIN, SDMMC_D2_PIN, SDMMC_D3_PIN,
};
}

extern "C" void SdmmcStorage_ReleaseHold(void) {
    for (const gpio_num_t pin : kSdPins) {
        gpio_hold_dis(pin);
    }
    CNNT_PAD_CTRL.sdio_clk.sdio_clk_fun_wpd = 0;     CNNT_PAD_CTRL.sdio_clk.sdio_clk_fun_wpu = 1;
    CNNT_PAD_CTRL.sdio_cmd.sdio_cmd_fun_wpd = 0;     CNNT_PAD_CTRL.sdio_cmd.sdio_cmd_fun_wpu = 1;
    CNNT_PAD_CTRL.sdio_data0.sdio_data0_fun_wpd = 0; CNNT_PAD_CTRL.sdio_data0.sdio_data0_fun_wpu = 1;
    CNNT_PAD_CTRL.sdio_data1.sdio_data1_fun_wpd = 0; CNNT_PAD_CTRL.sdio_data1.sdio_data1_fun_wpu = 1;
    CNNT_PAD_CTRL.sdio_data2.sdio_data2_fun_wpd = 0; CNNT_PAD_CTRL.sdio_data2.sdio_data2_fun_wpu = 1;
    CNNT_PAD_CTRL.sdio_data3.sdio_data3_fun_wpd = 0; CNNT_PAD_CTRL.sdio_data3.sdio_data3_fun_wpu = 1;
}

namespace {
void sd_park_pins_for_sleep() {
    // Release dedicated SDIO mux, switch pad pull-ups to pull-downs, drive low and latch
    // before cutting P14 (VOUT) so the TF card cannot back-power through signal lines.
    CNNT_PAD_CTRL.sdio_clk.sdio_clk_fun_wpu = 0;     CNNT_PAD_CTRL.sdio_clk.sdio_clk_fun_wpd = 1;
    CNNT_PAD_CTRL.sdio_cmd.sdio_cmd_fun_wpu = 0;     CNNT_PAD_CTRL.sdio_cmd.sdio_cmd_fun_wpd = 1;
    CNNT_PAD_CTRL.sdio_data0.sdio_data0_fun_wpu = 0; CNNT_PAD_CTRL.sdio_data0.sdio_data0_fun_wpd = 1;
    CNNT_PAD_CTRL.sdio_data1.sdio_data1_fun_wpu = 0; CNNT_PAD_CTRL.sdio_data1.sdio_data1_fun_wpd = 1;
    CNNT_PAD_CTRL.sdio_data2.sdio_data2_fun_wpu = 0; CNNT_PAD_CTRL.sdio_data2.sdio_data2_fun_wpd = 1;
    CNNT_PAD_CTRL.sdio_data3.sdio_data3_fun_wpu = 0; CNNT_PAD_CTRL.sdio_data3.sdio_data3_fun_wpd = 1;
    CNNT_PAD_CTRL.ctrl.sdio_pad_pin_ctrl_ded_sel = 0;
    for (const gpio_num_t pin : kSdPins) {
        gpio_hold_dis(pin);
        esp_gpio_revoke(1ULL << static_cast<unsigned>(pin));
        esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
        gpio_config_t cfg{};
        cfg.pin_bit_mask = 1ULL << static_cast<unsigned>(pin);
        cfg.mode = GPIO_MODE_INPUT_OUTPUT;
        cfg.pull_up_en = GPIO_PULLUP_DISABLE;
        cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
        cfg.intr_type = GPIO_INTR_DISABLE;
        gpio_config(&cfg);
        gpio_set_level(pin, 0);
        gpio_hold_en(pin);
    }
}
}

namespace pico_page::platform {
namespace {
TaskHandle_t owner = nullptr;
bool attempted = false;
bool ready = false;
bool display_ready = false;
bool baseline_valid = false;
bool mounted = false;
bool usb_owns_card = false;
pico_page::CardIssue card_issue = pico_page::CardIssue::NotInserted;
std::string mount_error;

sdmmc_card_t* sd_card = nullptr;
void* sd_dma_buffer = nullptr;
std::size_t sd_dma_buffer_bytes = 0;

EpdiyHighlevelState display{};
PanelPower panel_power;
PresentTiming timing{};
PageWaveform page_waveform = PageWaveform::Gray16;
PageWaveform selected_effect = PageWaveform::Gray16;
bool page_effect_reverse = false;
PageTurnOrigin page_effect_origin = PageTurnOrigin::Middle;
bool page_dark_mode = false;
int cached_panel_temp = 25;
std::int64_t cached_panel_temp_us = 0;
bool frontlight_ready = false;
FrontlightState frontlight_state{};

esp_pm_lock_handle_t performance_lock = nullptr;
bool performance_high = false;

Battery battery_state{};
std::int64_t last_battery_poll = 0;
bool charger_initialized = false;
std::int64_t charger_retry_at = 0;
std::int64_t charge_valid_at = 0;

std::atomic<std::uint64_t> sequence{0};
QueueHandle_t input_events = nullptr;
TouchMoves touch_moves;
SemaphoreHandle_t input_lock = nullptr;
TaskHandle_t sampler = nullptr;
constexpr int kDefaultDeepSleepMinutes = 10;
constexpr std::uint32_t kDeepSleepResumeMagic = 0x4D504453u; // "MPDS"
struct DeepSleepResumeState {
    std::uint32_t magic;
    std::uint32_t resume_book;
};
RTC_NOINIT_ATTR DeepSleepResumeState deep_sleep_resume;

std::atomic<bool> sleep_resume_book_cfg{false};
bool pending_deep_sleep_resume_book = false;
bool woke_from_deep_sleep = false;
bool first_deep_wake_frame = false;

std::atomic<bool> sampler_paused{false};
std::atomic<bool> suppress_touch{true};
std::atomic<std::uint32_t> input_overflows{0};
std::atomic<bool> touch_present{false};

std::atomic<bool> power_short_pending{false};
std::atomic<bool> power_long_pending{false};
std::atomic<bool> suppress_power{true};
std::atomic<std::int64_t> power_ignore_until{0};
PowerKey power_key;

portMUX_TYPE touch_irq_mux = portMUX_INITIALIZER_UNLOCKED;
bool touch_irq_pending = true;

constexpr TickType_t kSamplePeriod = pdMS_TO_TICKS(10);
constexpr TickType_t kMotionSamplePeriod = pdMS_TO_TICKS(10);
constexpr TickType_t kIdleSamplePeriod = pdMS_TO_TICKS(40);
constexpr int kSettleSamples = 30;

// SC7A20H Motion Gesture state (Double-Tap Back v3 @ 400Hz + Wrist Flick v2 @ 200Hz)
std::atomic<int> motion_mode{0};         // 0=off, 1=double-tap back, 2=wrist flick
std::atomic<int> motion_sensitivity{2};  // 1=soft, 2=normal, 3=firm
std::uint64_t motion_sample_idx = 0;     // Exact crystal-paced FIFO sample clock (zero RTOS jitter)
enum class TapState { Idle, Peak1, Valley, Armed2 };
TapState tap_state = TapState::Idle;
std::uint64_t tap_first_idx = 0;
std::uint64_t tap_rearm_idx = 0;
std::uint64_t motion_lockout_idx = 0;
std::int64_t last_touch_us = 0;
int valley_quiet_samples = 0;
int tap1_peak_z = 0;
int tap1_sign = 0;  // +1 or -1 initial Z push direction
int acc_hist_count = 0;
int hz_prev1 = 0, hz_prev2 = 0, hz_prev3 = 0;
int hx_prev1 = 0, hy_prev1 = 0;
int acc_bx = 0, acc_by = 0, acc_bz = 0;
constexpr int kAccRingSize = 80;  // 200ms history at 400Hz
int acc_ring_bx[kAccRingSize]{};
int acc_ring_by[kAccRingSize]{};
int acc_ring_bz[kAccRingSize]{};
int acc_ring_idx = 0;
int tap1_bx = 0, tap1_by = 0, tap1_bz = 0;
// Wrist Flick (proven v1 @ 200Hz)
enum class FlickState { Idle, Tilted };
FlickState flick_state = FlickState::Idle;
bool flick_init = false;
int flick_fx = 0, flick_fy = 0;
int flick_gx = 0, flick_gy = 0;
int flick_start_x = 0, flick_start_y = 0;
int flick_dir = 0;  // -1=left, +1=right
std::int64_t flick_start_us = 0;
std::int64_t flick_cooldown_until = 0;

bool failure(std::string& error, const char* operation, esp_err_t result) {
    error = std::string(operation) + ": " + esp_err_to_name(result);
    ESP_LOGE(tag, "%s", error.c_str());
    return false;
}

bool on_owner(std::string& error) {
    if (owner == nullptr || owner != xTaskGetCurrentTaskHandle()) {
        error = "Metalio 4 Plus hardware must be used by its application task";
        return false;
    }
    return true;
}

void IRAM_ATTR touch_interrupt(void*) {
    portENTER_CRITICAL_ISR(&touch_irq_mux);
    touch_irq_pending = true;
    portEXIT_CRITICAL_ISR(&touch_irq_mux);
    BaseType_t woken = pdFALSE;
    if (sampler) vTaskNotifyGiveFromISR(sampler, &woken);
    if (woken) portYIELD_FROM_ISR();
}

void IRAM_ATTR boot_button_interrupt(void*) {
    BaseType_t woken = pdFALSE;
    if (sampler) vTaskNotifyGiveFromISR(sampler, &woken);
    if (woken) portYIELD_FROM_ISR();
}

void apply_frontlight_pwm(bool enabled, int brightness, int warmth) {
    if (!frontlight_ready) return;
    const int b = enabled ? std::clamp(brightness, 0, 100) : 0;
    if (b <= 0) {
        ledc_set_duty(kFlLedcMode, kFlChCool, 0);
        ledc_update_duty(kFlLedcMode, kFlChCool);
        ledc_set_duty(kFlLedcMode, kFlChWarm, 0);
        ledc_update_duty(kFlLedcMode, kFlChWarm);
        return;
    }
    const int w = std::clamp(warmth, 0, 100);
    // Safe 40% PWM ceiling with KiikoRead-style half-track low-light curve (0..50 -> 0..20%, 50..100 -> 20..100%)
    // and constant-luminance cool/warm mixing so total brightness stays even across all warmth levels.
    constexpr double kFlMaxOutputPercent = 40.0;
    const double eff_b = (b <= 50) ? (b * 20.0 / 50.0) : (20.0 + (b - 50) * 80.0 / 50.0);
    std::uint32_t total = static_cast<std::uint32_t>(std::lround(eff_b * kFlDutyMax * kFlMaxOutputPercent / 10000.0));
    if (total == 0) total = 1;
    const std::uint32_t cool_duty = (total * static_cast<std::uint32_t>(100 - w) + 50) / 100;
    const std::uint32_t warm_duty = (total * static_cast<std::uint32_t>(w) + 50) / 100;
    ledc_set_duty(kFlLedcMode, kFlChCool, cool_duty);
    ledc_update_duty(kFlLedcMode, kFlChCool);
    ledc_set_duty(kFlLedcMode, kFlChWarm, warm_duty);
    ledc_update_duty(kFlLedcMode, kFlChWarm);
}

void init_frontlight_pwm() {
    gpio_hold_dis(FL_COOL_PIN);
    gpio_hold_dis(FL_WARM_PIN);
    ledc_timer_config_t timer{};
    timer.speed_mode = kFlLedcMode;
    timer.duty_resolution = kFlLedcRes;
    timer.timer_num = kFlLedcTimer;
    timer.freq_hz = kFlFreqHz;
    timer.clk_cfg = LEDC_AUTO_CLK;
    if (ledc_timer_config(&timer) != ESP_OK) {
        ESP_LOGW(tag, "Frontlight LEDC timer init failed");
        return;
    }
    ledc_channel_config_t ch{};
    ch.gpio_num = FL_COOL_PIN;
    ch.speed_mode = kFlLedcMode;
    ch.channel = kFlChCool;
    ch.timer_sel = kFlLedcTimer;
    ch.duty = 0;
    if (ledc_channel_config(&ch) != ESP_OK) return;
    ch.gpio_num = FL_WARM_PIN;
    ch.channel = kFlChWarm;
    if (ledc_channel_config(&ch) != ESP_OK) return;
    frontlight_ready = true;
    apply_frontlight_pwm(false, 0, 50);
}

void force_frontlight_off(bool latch_for_sleep = false) {
    if (frontlight_ready) {
        ledc_stop(kFlLedcMode, kFlChCool, 0);
        ledc_stop(kFlLedcMode, kFlChWarm, 0);
    }
    const gpio_num_t pins[] = {FL_COOL_PIN, FL_WARM_PIN};
    for (const gpio_num_t pin : pins) {
        gpio_hold_dis(pin);
        gpio_reset_pin(pin);
        gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
        gpio_set_level(pin, 0);
        if (latch_for_sleep) {
            gpio_hold_en(pin);
        }
    }
    frontlight_ready = false;
}

void sleep_frontlight_hold() {
    if (frontlight_ready) {
        ledc_set_duty(kFlLedcMode, kFlChCool, 0);
        ledc_update_duty(kFlLedcMode, kFlChCool);
        ledc_set_duty(kFlLedcMode, kFlChWarm, 0);
        ledc_update_duty(kFlLedcMode, kFlChWarm);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_hold_en(FL_COOL_PIN);
        gpio_hold_en(FL_WARM_PIN);
    } else {
        force_frontlight_off(true);
    }
}

void wake_frontlight_restore() {
    if (!frontlight_ready) init_frontlight_pwm();
    // Program target PWM duty BEFORE releasing sleep holds so the LEDs never flash bright on wake.
    apply_frontlight_pwm(frontlight_state.enabled, frontlight_state.brightness, frontlight_state.warmth);
    gpio_hold_dis(FL_COOL_PIN);
    gpio_hold_dis(FL_WARM_PIN);
}

bool check_s31_dma_buffer(int slot, const void* buffer, std::size_t size) {
    return esp_ptr_internal(buffer) && sdmmc_host_check_buffer_alignment(slot, buffer, size);
}

bool mount_sd_card(std::string& error) {
    error.clear();
    if (mounted && sd_card) return true;
    SdmmcStorage_ReleaseHold();

    const std::uint32_t dma_caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
    std::size_t alignment = 4;
    if (esp_cache_get_alignment(dma_caps, &alignment) != ESP_OK || alignment < 4) alignment = 4;
    if (!sd_dma_buffer) {
        sd_dma_buffer_bytes = kSdDmaBytes;
        sd_dma_buffer = heap_caps_aligned_alloc(alignment, sd_dma_buffer_bytes, dma_caps);
        if (!sd_dma_buffer) {
            sd_dma_buffer_bytes = kSdDmaFallbackBytes;
            sd_dma_buffer = heap_caps_aligned_alloc(alignment, sd_dma_buffer_bytes, dma_caps);
        }
        if (!sd_dma_buffer) {
            sd_dma_buffer_bytes = 0;
            card_issue = pico_page::CardIssue::Unreadable;
            mount_error = "SD DMA buffer allocation failed";
            error = mount_error;
            return false;
        }
    }

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
#if CONFIG_IDF_TARGET_ESP32S31
    host.check_buffer_alignment = check_s31_dma_buffer;
#endif
    host.dma_aligned_buffer = sd_dma_buffer;
    host.unaligned_multi_block_rw_max_chunk_size = sd_dma_buffer_bytes / 512;

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = SDMMC_CLK_PIN;
    slot.cmd = SDMMC_CMD_PIN;
    slot.d0 = SDMMC_D0_PIN;
    slot.d1 = SDMMC_D1_PIN;
    slot.d2 = SDMMC_D2_PIN;
    slot.d3 = SDMMC_D3_PIN;
    slot.cd = GPIO_NUM_NC;
    slot.wp = GPIO_NUM_NC;
    slot.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg{};
    mount_cfg.format_if_mount_failed = false;
    mount_cfg.max_files = 16;
    mount_cfg.allocation_unit_size = 16 * 1024;

    esp_err_t result = esp_vfs_fat_sdmmc_mount(card_mount_path(), &host, &slot, &mount_cfg, &sd_card);
    if (result != ESP_OK && result != ESP_ERR_TIMEOUT && result != ESP_FAIL) {
        ESP_LOGW(tag, "SDMMC 40MHz mount failed (%s); falling back to 20MHz", esp_err_to_name(result));
        sd_card = nullptr;
        host.max_freq_khz = SDMMC_FREQ_DEFAULT;
        result = esp_vfs_fat_sdmmc_mount(card_mount_path(), &host, &slot, &mount_cfg, &sd_card);
    }
    if (result != ESP_OK) {
        sd_card = nullptr;
        mounted = false;
        card_issue = (result == ESP_ERR_TIMEOUT) ? pico_page::CardIssue::NotInserted
                   : (result == ESP_FAIL) ? pico_page::CardIssue::NoFilesystem
                   : pico_page::CardIssue::Unreadable;
        mount_error = std::string("TF card unavailable: ") + esp_err_to_name(result);
        error = mount_error;
        ESP_LOGW(tag, "%s", mount_error.c_str());
        return false;
    }

    mounted = true;
    card_issue = pico_page::CardIssue::Removed;
    mount_error.clear();
    ESP_LOGI(tag, "SD card mounted at %s (4-bit SDMMC @ %d kHz)", card_mount_path(), host.max_freq_khz);
    return true;
}

bool unmount_sd_card(std::string& error) {
    error.clear();
    if (!mounted) return true;
    const esp_err_t result = esp_vfs_fat_sdcard_unmount(card_mount_path(), sd_card);
    sd_card = nullptr;
    mounted = false;
    if (sd_dma_buffer) {
        heap_caps_free(sd_dma_buffer);
        sd_dma_buffer = nullptr;
        sd_dma_buffer_bytes = 0;
    }
    if (result != ESP_OK) return failure(error, "SD unmount", result);
    return true;
}

bool finish_panel_shutdown(std::string& error) {
    if (panel_power.off()) return true;
    epd_poweroff();
    panel_power.shutdown_attempted(true, esp_timer_get_time());
    return true;
}

void shutdown_panel_if_due(std::int64_t now_us) {
    if (!panel_power.shutdown_due(now_us)) return;
    std::string ignored;
    finish_panel_shutdown(ignored);
}

const std::uint8_t* build_transform_lut(bool dark, bool clear, PageWaveform wf) {
    static const auto kLutInvert = [] {
        std::array<std::uint8_t, 256> t{};
        for (int i = 0; i < 256; ++i) t[i] = static_cast<std::uint8_t>(i ^ 0xFFu);
        return t;
    }();
    static const auto kLutMonoDu = [] {
        std::array<std::uint8_t, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const std::uint8_t lo = (i & 0x0Fu) <= 9u ? 0x0u : 0xFu;
            const std::uint8_t hi = (i >> 4) <= 9u ? 0x0u : 0xFu;
            t[i] = static_cast<std::uint8_t>(lo | (hi << 4));
        }
        return t;
    }();
    static const auto kLutGray4 = [] {
        static constexpr std::uint8_t kQ4[16] = {0, 0, 0, 5, 5, 5, 5, 5, 10, 10, 10, 10, 10, 15, 15, 15};
        std::array<std::uint8_t, 256> t{};
        for (int i = 0; i < 256; ++i) {
            t[i] = static_cast<std::uint8_t>(kQ4[i & 0x0Fu] | (kQ4[i >> 4] << 4));
        }
        return t;
    }();
    if (dark) return kLutInvert.data();
    if (!clear && (wf == PageWaveform::MonoDu || wf == PageWaveform::MonoShortDu)) return kLutMonoDu.data();
    if (!clear && wf == PageWaveform::Gray4) return kLutGray4.data();
    return nullptr;
}

// Portrait (684x1216) -> Native Landscape (1216x684): xP = yL, yP = 683 - xL.
[[gnu::noinline]] void copy_portrait(const std::uint8_t* packed,
                                     std::optional<RefreshRegion> region = std::nullopt,
                                     const std::uint8_t* lut = nullptr) {
    constexpr int source_stride = width / 2;
    constexpr int native_stride = height / 2;
    constexpr int band = 64;
    static_assert(width % 2 == 0 && height % 2 == 0 && band % 2 == 0);
    const int x_begin = region ? (region->x & ~1) : 0;
    const int x_end = region ? std::min(width, (region->x + region->width + 1) & ~1) : width;
    const int y_begin = region ? (region->y & ~1) : 0;
    const int y_end = region ? std::min(height, (region->y + region->height + 1) & ~1) : height;
    const int ox = screen_offset_x.load(std::memory_order_relaxed);
    const int oy = screen_offset_y.load(std::memory_order_relaxed);
    auto* const output = display.front_fb;
    if (ox == 0 && oy == 0) {
        if (lut) {
            for (int first = x_begin; first < x_end; first += band) {
                const int last = std::min(first + band, x_end);
                for (int y = y_begin; y < y_end; y += 2) {
                    const auto* low_row = packed + y * source_stride;
                    const auto* high_row = low_row + source_stride;
                    for (int column = first / 2; column < last / 2; ++column) {
                        const auto low = lut[low_row[column]];
                        const auto high = lut[high_row[column]];
                        auto* target = output + (width - 1 - 2 * column) * native_stride + y / 2;
                        target[0] = static_cast<std::uint8_t>((low & 0x0f) | (high << 4));
                        target[-native_stride] = static_cast<std::uint8_t>((low >> 4) | (high & 0xf0));
                    }
                }
            }
        } else {
            for (int first = x_begin; first < x_end; first += band) {
                const int last = std::min(first + band, x_end);
                for (int y = y_begin; y < y_end; y += 2) {
                    const auto* low_row = packed + y * source_stride;
                    const auto* high_row = low_row + source_stride;
                    for (int column = first / 2; column < last / 2; ++column) {
                        const auto low = low_row[column];
                        const auto high = high_row[column];
                        auto* target = output + (width - 1 - 2 * column) * native_stride + y / 2;
                        target[0] = static_cast<std::uint8_t>((low & 0x0f) | (high << 4));
                        target[-native_stride] = static_cast<std::uint8_t>((low >> 4) | (high & 0xf0));
                    }
                }
            }
        }
        return;
    }
    const auto sample_raw = [packed, lut](int sx, int sy) -> std::uint8_t {
        const std::uint8_t raw = packed[sy * source_stride + (sx >> 1)];
        const std::uint8_t byte = lut ? lut[raw] : raw;
        return static_cast<std::uint8_t>((sx & 1) ? (byte >> 4) : (byte & 0x0f));
    };
    const std::uint8_t fill_nibble =
        (sample_raw(12, 12) <= 2 && sample_raw(width - 14, height - 14) <= 2) ? 0x0u : 0xFu;
    const auto sample = [&](int sx, int sy) -> std::uint8_t {
        if (sx < 0 || sx >= width || sy < 0 || sy >= height) return fill_nibble;
        return sample_raw(sx, sy);
    };
    for (int first = x_begin; first < x_end; first += band) {
        const int last = std::min(first + band, x_end);
        for (int y = y_begin; y < y_end; y += 2) {
            const int sy0 = y - oy;
            const int sy1 = sy0 + 1;
            for (int column = first / 2; column < last / 2; ++column) {
                const int sx0 = 2 * column - ox;
                const int sx1 = sx0 + 1;
                const std::uint8_t p00 = sample(sx0, sy0);
                const std::uint8_t p10 = sample(sx1, sy0);
                const std::uint8_t p01 = sample(sx0, sy1);
                const std::uint8_t p11 = sample(sx1, sy1);
                auto* target = output + (width - 1 - 2 * column) * native_stride + y / 2;
                target[0] = static_cast<std::uint8_t>(p00 | (p01 << 4));
                target[-native_stride] = static_cast<std::uint8_t>(p10 | (p11 << 4));
            }
        }
    }
}

bool region_unchanged(std::optional<RefreshRegion> region) {
    if (!region) return std::memcmp(display.front_fb, display.back_fb, framebuffer_bytes) == 0;
    constexpr int native_stride = height / 2;
    const int x_begin = region->x & ~1;
    const int x_end = std::min(width, (region->x + region->width + 1) & ~1);
    const int y_begin = (region->y & ~1) / 2;
    const int y_bytes = (std::min(height, (region->y + region->height + 1) & ~1) - (region->y & ~1)) / 2;
    const int row_begin = width - x_end;
    const int row_end = width - x_begin;
    for (int row = row_begin; row < row_end; ++row) {
        const std::size_t offset = static_cast<std::size_t>(row) * native_stride + y_begin;
        if (std::memcmp(display.front_fb + offset, display.back_fb + offset, y_bytes) != 0) return false;
    }
    return true;
}

esp_err_t ft6336_read(std::uint8_t reg, std::uint8_t* buf, std::size_t n) {
    if (!shared_i2c_bus_lock(kI2cTimeoutMs)) return ESP_ERR_TIMEOUT;
    const esp_err_t res = shared_i2c_bus_transmit_receive_locked(kI2cPort, TOUCH_I2C_ADDR, &reg, 1, buf, n, kI2cTimeoutMs);
    shared_i2c_bus_unlock();
    return res;
}

esp_err_t ft6336_write(std::uint8_t reg, std::uint8_t val) {
    if (!shared_i2c_bus_lock(kI2cTimeoutMs)) return ESP_ERR_TIMEOUT;
    const esp_err_t res = shared_i2c_bus_write_reg_locked(kI2cPort, TOUCH_I2C_ADDR, reg, &val, 1, kI2cTimeoutMs);
    shared_i2c_bus_unlock();
    return res;
}

bool init_ft6336_config() {
    std::uint8_t chip_id = 0;
    if (ft6336_read(kFtRegChipId, &chip_id, 1) != ESP_OK) {
        ESP_LOGW(tag, "FT6336U not detected on I2C 0x%02x", TOUCH_I2C_ADDR);
        return false;
    }
    // Interrupt polling mode (INT stays low while touched).
    ft6336_write(kFtRegIntMode, 0x00);
    ESP_LOGI(tag, "FT6336U detected (chip_id=0x%02x)", chip_id);
    return true;
}

bool init_ft6336() {
    epd_board_adapter_tp_reset();
    return init_ft6336_config();
}

EventKind classify_ft_point(int raw_x, int raw_y, int& lx, int& ly) {
    // Check Metalio cover-glass virtual keys first (Y ≈ 1600).
    if (std::abs(raw_y - TOUCH_VK_Y) <= TOUCH_VK_TOL) {
        if (std::abs(raw_x - TOUCH_VK_HOME_X) <= TOUCH_VK_TOL) return EventKind::TouchOrange;
        if (std::abs(raw_x - TOUCH_VK_PREV_X) <= TOUCH_VK_TOL) return EventKind::TouchLeft;
        if (std::abs(raw_x - TOUCH_VK_NEXT_X) <= TOUCH_VK_TOL) return EventKind::TouchRight;
        return EventKind::None;
    }
    int x = raw_x;
    int y = raw_y;
    if (raw_y >= width && raw_x < width) {
        x = raw_x;
        y = raw_y;
    } else if (raw_x >= width) {
        x = width - 1 - raw_y;
        y = raw_x;
    }
    x -= screen_offset_x.load(std::memory_order_relaxed);
    y -= screen_offset_y.load(std::memory_order_relaxed);
    lx = std::clamp(x, 0, width - 1);
    ly = std::clamp(y, 0, height - 1);
    return EventKind::Touch;
}

struct PhysicalKey {
    EventKind kind;
    int io;  // <0 for BOOT GPIO, >=0 for TCA9555 Port1 pin
    bool down = false;
    std::int64_t last_change_us = 0;
    std::uint64_t seq = 0;
};

void enqueue_event(const Event& ev, std::int64_t now) {
    if (xQueueSend(input_events, &ev, 0) == pdTRUE) return;
    xQueueReset(input_events);
    touch_moves.clear();
    const Event reset{EventKind::InputReset, EventPhase::Cancel, ev.sequence, 0, 0, now};
    xQueueSend(input_events, &reset, 0);
    ESP_LOGW(tag, "Input queue overflow: count=%lu",
             static_cast<unsigned long>(input_overflows.fetch_add(1, std::memory_order_relaxed) + 1));
}

void sample_inputs(void*) {
    Event active{};
    bool move_pending = false;
    bool suppressed = true;
    bool failing = false;
    int fast = kSettleSamples;

    PhysicalKey phys_keys[] = {
        {EventKind::K1, EPD_IO_VOL_UP},
        {EventKind::K3, EPD_IO_VOL_DOWN},
        {EventKind::K2, -1},  // BOOT button
    };

    bool power_down = false;
    std::int64_t power_change_us = 0;
    std::int64_t power_down_since = 0;
    bool power_long_sent = false;
    std::int64_t last_touch_poll_us = 0;
    std::int64_t last_ioexp_poll_us = 0;

    const auto emit_touch = [&](EventPhase phase, std::int64_t now) -> bool {
        Event event = active;
        event.phase = phase;
        event.time_us = now;
        if (phase == EventPhase::Move && !touch_moves.publish(event)) return touch_moves.pending_for(event.sequence);
        if (xQueueSend(input_events, &event, 0) == pdTRUE) return true;
        xQueueReset(input_events);
        touch_moves.clear();
        const Event reset{EventKind::InputReset, EventPhase::Cancel, event.sequence, 0, 0, now};
        xQueueSend(input_events, &reset, 0);
        active = {};
        suppressed = true;
        ESP_LOGW(tag, "Input queue overflow: count=%lu",
                 static_cast<unsigned long>(input_overflows.fetch_add(1, std::memory_order_relaxed) + 1));
        return false;
    };

    const auto cancel_touch = [&](std::int64_t now) {
        if (active.kind != EventKind::None) emit_touch(EventPhase::Cancel, now);
        active = {};
        move_pending = false;
        suppressed = true;
    };

    // Complete async FT6336U post-reset setup off the boot critical path (hides Trsi=300ms behind SD/book open).
    {
        const std::int64_t ready_at = epd_board_adapter_tp_ready_at_us();
        const std::int64_t rem = ready_at - esp_timer_get_time();
        if (rem > 0) {
            vTaskDelay(pdMS_TO_TICKS((rem + 999) / 1000));
        }
        xSemaphoreTake(input_lock, portMAX_DELAY);
        if (!sampler_paused.load(std::memory_order_acquire)) {
            touch_present.store(init_ft6336_config(), std::memory_order_relaxed);
        }
        xSemaphoreGive(input_lock);
    }

    for (;;) {
        const bool accel_active = motion_mode.load(std::memory_order_relaxed) > 0;
        const TickType_t wait_ticks = accel_active ? kMotionSamplePeriod : (fast > 0 ? kSamplePeriod : kIdleSamplePeriod);
        const bool signalled = ulTaskNotifyTake(pdTRUE, wait_ticks) != 0;
        if (signalled) {
            fast = kSettleSamples;
        } else if (fast > 0) {
            --fast;
        }

        xSemaphoreTake(input_lock, portMAX_DELAY);
        if (sampler_paused.load(std::memory_order_acquire)) {
            xSemaphoreGive(input_lock);
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        const auto now = esp_timer_get_time();
        if (suppress_touch.exchange(false)) cancel_touch(now);
        bool touched_now = false;

        // 1. Sample FT6336U touch & bezel virtual keys (throttle to 25ms when idle + motion active to keep 100kHz I2C free).
        const bool touch_due = !accel_active || fast > 0 || active.kind != EventKind::None ||
                               signalled || gpio_get_level(TOUCH_INT_PIN) == 0 ||
                               (now - last_touch_poll_us >= 25'000);
        if (touch_present.load(std::memory_order_relaxed) && touch_due) {
            last_touch_poll_us = now;
            portENTER_CRITICAL(&touch_irq_mux);
            touch_irq_pending = false;
            portEXIT_CRITICAL(&touch_irq_mux);

            std::uint8_t buf[6]{};
            const esp_err_t res = ft6336_read(kFtRegTdStatus, buf, sizeof(buf));
            if (res != ESP_OK) {
                if (!failing) ESP_LOGW(tag, "FT6336U read: %s", esp_err_to_name(res));
                failing = true;
                cancel_touch(now);
            } else {
                failing = false;
                const int count = buf[0] & 0x0F;
                const int ev_type = (buf[1] >> 6) & 0x03;
                const bool touched = (count == 1) && (ev_type == kFtEventDown || ev_type == kFtEventContact);
                touched_now = touched;
                if (touched) {
                    fast = kSettleSamples;
                    last_touch_us = now;
                    tap_state = TapState::Idle;
                    tap_first_idx = 0;
                    tap1_peak_z = 0;
                    valley_quiet_samples = 0;
                    flick_state = FlickState::Idle;
                }

                if (suppressed) {
                    if (count == 0) suppressed = false;
                } else if (count > 1) {
                    cancel_touch(now);
                } else if (touched) {
                    const int raw_x = ((buf[1] & 0x0F) << 8) | buf[2];
                    const int raw_y = ((buf[3] & 0x0F) << 8) | buf[4];
                    int lx = 0, ly = 0;
                    const EventKind kind = classify_ft_point(raw_x, raw_y, lx, ly);
                    if (active.kind == EventKind::None) {
                        if (kind == EventKind::None) {
                            suppressed = true;
                        } else {
                            active = {kind, EventPhase::Begin, ++sequence, lx, ly, now};
                            move_pending = false;
                            emit_touch(EventPhase::Begin, now);
                        }
                    } else if (kind != active.kind) {
                        cancel_touch(now);
                    } else {
                        const bool moved = active.x != lx || active.y != ly;
                        active.x = lx;
                        active.y = ly;
                        active.min_x = std::min(active.min_x, lx);
                        active.min_y = std::min(active.min_y, ly);
                        active.max_x = std::max(active.max_x, lx);
                        active.max_y = std::max(active.max_y, ly);
                        move_pending = move_pending || moved;
                        if (move_pending && active.kind == EventKind::Touch) {
                            move_pending = !emit_touch(EventPhase::Move, now);
                        }
                    }
                } else if (active.kind != EventKind::None) {
                    emit_touch(EventPhase::End, now);
                    active = {};
                }
            }
        }

        // 1b. Drain SC7A20H 32-slot hardware Stream FIFO (400Hz for Double-Tap v3, 200Hz for Wrist Flick v2).
        const int m_mode = motion_mode.load(std::memory_order_relaxed);
        const int dt_lvl = motion_sensitivity.load(std::memory_order_relaxed);
        if (m_mode > 0 && Sc7a20h::GetInstance().IsPresent()) {
            static Sc7a20h::SampleMg fifo_buf[32];  // static saves 384B of input task stack
            const int count = Sc7a20h::GetInstance().ReadFifoSamples(fifo_buf, 32);
            const bool suppress_motion = touched_now || active.kind != EventKind::None ||
                                         (now - last_touch_us < 200'000);
            if (count >= 28) {
                // FIFO overflowed (e.g. long flash write / stall): reset transient state cleanly
                tap_state = TapState::Idle;
                tap_first_idx = 0;
                tap1_peak_z = 0;
                valley_quiet_samples = 0;
                flick_state = FlickState::Idle;
            }
            for (int si = 0; si < count; ++si) {
                const int ax = fifo_buf[si].ax;
                const int ay = fifo_buf[si].ay;
                const int az = fifo_buf[si].az;
                const std::uint64_t idx = ++motion_sample_idx;

                if (m_mode == 1) {
                    // Double-Tap Back v3 @ 400Hz (1 sample = exactly 2.5ms, zero RTOS jitter)
                    if (acc_hist_count == 0) {
                        acc_bx = ax; acc_by = ay; acc_bz = az;
                        for (int i = 0; i < kAccRingSize; ++i) {
                            acc_ring_bx[i] = acc_bx;
                            acc_ring_by[i] = acc_by;
                            acc_ring_bz[i] = acc_bz;
                        }
                        acc_ring_idx = 0;
                        hz_prev1 = hz_prev2 = hz_prev3 = 0;
                        hx_prev1 = hy_prev1 = 0;
                        ++acc_hist_count;
                        continue;
                    }
                    // True high-pass signal relative to frozen-during-impulse DC gravity baseline
                    const int hx = ax - acc_bx;
                    const int hy = ay - acc_by;
                    const int hz = az - acc_bz;
                    const int total_dev = std::abs(hx) + std::abs(hy) + std::abs(hz);
                    if (total_dev < 130) {
                        // Calm posture: track gravity cleanly (~2Hz IIR)
                        acc_bx += (hx + (hx >= 0 ? 15 : -15)) / 32;
                        acc_by += (hy + (hy >= 0 ? 15 : -15)) / 32;
                        acc_bz += (hz + (hz >= 0 ? 15 : -15)) / 32;
                    } else if (total_dev >= 280) {
                        // Large sustained tilt (e.g. rotating / setting on table): allow bounded tracking
                        acc_bx += std::clamp(hx / 24, -5, 5);
                        acc_by += std::clamp(hy / 24, -5, 5);
                        acc_bz += std::clamp(hz / 24, -5, 5);
                    }
                    // 200ms gravity shift check (80 samples @ 400Hz)
                    const int old_bx = acc_ring_bx[acc_ring_idx];
                    const int old_by = acc_ring_by[acc_ring_idx];
                    const int old_bz = acc_ring_bz[acc_ring_idx];
                    acc_ring_bx[acc_ring_idx] = acc_bx;
                    acc_ring_by[acc_ring_idx] = acc_by;
                    acc_ring_bz[acc_ring_idx] = acc_bz;
                    acc_ring_idx = (acc_ring_idx + 1) % kAccRingSize;

                    if (suppress_motion) {
                        tap_state = TapState::Idle;
                        tap_first_idx = 0;
                        tap1_peak_z = 0;
                        valley_quiet_samples = 0;
                        hz_prev3 = hz_prev2; hz_prev2 = hz_prev1; hz_prev1 = hz;
                        hx_prev1 = hx; hy_prev1 = hy;
                        continue;
                    }

                    const int pre_motion = std::abs(acc_bx - old_bx) +
                                           std::abs(acc_by - old_by) +
                                           std::abs(acc_bz - old_bz);
                    if (pre_motion >= 360) {
                        motion_lockout_idx = idx + 88;  // 220ms lockout (rejects table-set / big shake)
                        tap_state = TapState::Idle;
                        tap_first_idx = 0;
                        tap1_peak_z = 0;
                        valley_quiet_samples = 0;
                    }

                    if (acc_hist_count >= 4) {
                        // Zero-echo 5ms matched boxcar filters single-sample noise while preserving 100% of 3-15ms tap energy
                        const int hx_s = (hx + hx_prev1) / 2;
                        const int hy_s = (hy + hy_prev1) / 2;
                        const int hz_s = (hz + hz_prev1) / 2;
                        const int dz = std::max(std::abs(hz), std::abs(hz_s));
                        const int lat = std::abs(hx_s) + std::abs(hy_s);
                        // Rising-edge only (zero falling-edge ghost echo): checks local 2.5ms & 7.5ms surge
                        const bool rising = std::abs(hz) >= std::abs(hz_prev1);
                        const int z_rise = rising
                            ? std::max(std::abs(hz - hz_prev1), std::abs(hz - hz_prev3))
                            : 0;
                        const int base_ths = dt_lvl == 1 ? 95 : (dt_lvl == 3 ? 280 : 170);

                        // Expire Tap #1 after 560ms (224 samples)
                        if (tap_state != TapState::Idle && (idx - tap_first_idx) > 224) {
                            tap_state = TapState::Idle;
                            tap_first_idx = 0;
                            tap1_peak_z = 0;
                            valley_quiet_samples = 0;
                        }

                        if (tap_state == TapState::Peak1) {
                            tap1_peak_z = std::max(tap1_peak_z, dz);
                            const std::uint64_t age = idx - tap_first_idx;
                            // Exit Peak1 after 25ms (10 samples), or early at 15ms (6 samples) once energy halves
                            if (age >= 10 || (age >= 6 && dz < tap1_peak_z / 2)) {
                                tap_state = TapState::Valley;
                                valley_quiet_samples = 0;
                            }
                        } else if (tap_state == TapState::Valley) {
                            const int quiet_tol = std::max(75, tap1_peak_z * 45 / 100);
                            if (dz < quiet_tol) {
                                if (++valley_quiet_samples >= 3) {  // 7.5ms quiet valley
                                    tap_state = TapState::Armed2;
                                }
                            } else {
                                valley_quiet_samples = 0;
                            }
                        }

                        if (idx >= motion_lockout_idx && idx >= tap_rearm_idx &&
                            lat < std::max(340, dz * 3 / 2) && dz < 1800) {
                            if (tap_state == TapState::Idle) {
                                if (dz >= base_ths && z_rise >= (base_ths * 2 / 5) &&
                                    dz * 2 >= lat) {
                                    tap_state = TapState::Peak1;
                                    tap_first_idx = idx;
                                    tap1_peak_z = dz;
                                    tap1_sign = hz >= 0 ? 1 : -1;
                                    tap1_bx = acc_bx; tap1_by = acc_by; tap1_bz = acc_bz;
                                    valley_quiet_samples = 0;
                                }
                            } else if (tap_state == TapState::Armed2) {
                                const int tap2_sign = hz >= 0 ? 1 : -1;
                                int tap2_ths = std::max(55, base_ths * 58 / 100);
                                // Same Z-push polarity gets full sensitivity; opposite polarity requires 1.25x
                                if (tap2_sign != tap1_sign) tap2_ths = tap2_ths * 5 / 4;
                                const int orient_shift = std::abs(acc_bx - tap1_bx) +
                                                         std::abs(acc_by - tap1_by) +
                                                         std::abs(acc_bz - tap1_bz);
                                if (orient_shift < 280 && dz >= tap2_ths &&
                                    z_rise >= (tap2_ths * 2 / 5) && dz * 2 >= lat) {
                                    tap_state = TapState::Idle;
                                    tap_first_idx = 0;
                                    tap1_peak_z = 0;
                                    valley_quiet_samples = 0;
                                    tap_rearm_idx = idx + 92;  // 230ms cooldown
                                    enqueue_event({EventKind::DoubleTap, EventPhase::End, ++sequence, 0, 0, now}, now);
                                }
                            }
                        }
                    } else {
                        ++acc_hist_count;
                    }
                    hz_prev3 = hz_prev2; hz_prev2 = hz_prev1; hz_prev1 = hz;
                    hx_prev1 = hx; hy_prev1 = hy;
                } else if (m_mode == 2) {
                    // Metalio 4 Plus PCB orientation (from CloudZao book_reader_orient.cc):
                    // Portrait horizontal (Left/Right) = -Y, vertical (Up/Down pitch) = X.
                    if (suppress_motion) {
                        flick_state = FlickState::Idle;
                        continue;
                    }
                    const std::int64_t s_now = now - static_cast<std::int64_t>(count - 1 - si) * 5000LL;
                    const int screen_x = -ay;
                    const int screen_y = ax;
                    if (!flick_init) {
                        flick_fx = flick_gx = screen_x;
                        flick_fy = flick_gy = screen_y;
                        flick_init = true;
                    } else {
                        flick_fx = (flick_fx * 3 + screen_x) / 4;
                        flick_fy = (flick_fy * 3 + screen_y) / 4;
                        if (flick_state == FlickState::Idle) {
                            flick_gx = (flick_gx * 119 + flick_fx) / 120;
                            flick_gy = (flick_gy * 119 + flick_fy) / 120;
                            const int tilt_ths = dt_lvl == 1 ? 220 : (dt_lvl == 3 ? 440 : 320);
                            const int dx = flick_fx - flick_gx;
                            const int dy = flick_fy - flick_gy;
                            if (s_now >= flick_cooldown_until && s_now - last_touch_us >= 200'000 &&
                                std::abs(dx) >= tilt_ths && std::abs(dy) < 280) {
                                flick_dir = dx < 0 ? -1 : 1;
                                flick_start_x = flick_gx;
                                flick_start_y = flick_gy;
                                flick_start_us = s_now;
                                flick_state = FlickState::Tilted;
                            }
                        } else {
                            const int return_tol = dt_lvl == 1 ? 120 : (dt_lvl == 3 ? 170 : 145);
                            const std::int64_t elapsed = s_now - flick_start_us;
                            if (elapsed > 650'000 || std::abs(flick_fy - flick_start_y) >= 340) {
                                flick_state = FlickState::Idle;
                            } else if (elapsed >= 90'000 && std::abs(flick_fx - flick_start_x) <= return_tol) {
                                flick_state = FlickState::Idle;
                                flick_cooldown_until = s_now + 420'000;
                                enqueue_event({flick_dir < 0 ? EventKind::WristFlickLeft : EventKind::WristFlickRight,
                                               EventPhase::End, ++sequence, 0, 0, s_now}, s_now);
                            }
                        }
                    }
                }
            }
        }

        // 2. Sample TCA9555 Port1 (Vol+, Vol-, Power) + BOOT GPIO (throttle to 25ms when idle + motion active).
        const bool ioexp_due = !accel_active || fast > 0 || signalled ||
                               gpio_get_level(IO_EXPANDER_INT_GPIO) == 0 ||
                               (now - last_ioexp_poll_us >= 25'000);
        std::uint8_t p1 = 0xFF;
        const bool p1_ok = ioexp_due && epd_board_adapter_ioexp_ok() && epd_board_adapter_ioexp_read_port(1, &p1);
        if (p1_ok) {
            last_ioexp_poll_us = now;
            std::uint8_t p0 = 0;
            epd_board_adapter_ioexp_read_port(0, &p0);  // Clear TCA9555 INT latch.
        }

        for (auto& key : phys_keys) {
            bool is_pressed = false;
            if (key.io < 0) {
                is_pressed = gpio_get_level(BOOT_BUTTON_GPIO) == 0;
            } else if (p1_ok) {
                is_pressed = (p1 & (1u << (key.io & 7))) == 0;
            } else {
                continue;
            }
            if (is_pressed != key.down && (now - key.last_change_us >= kDebounceUs)) {
                key.last_change_us = now;
                key.down = is_pressed;
                fast = kSettleSamples;
                if (is_pressed) {
                    key.seq = ++sequence;
                    enqueue_event({key.kind, EventPhase::Begin, key.seq, 0, 0, now}, now);
                } else {
                    enqueue_event({key.kind, EventPhase::End, key.seq, 0, 0, now}, now);
                }
            }
        }

        // 3. Power key (TCA9555 P17, active low).
        if (p1_ok) {
            const bool pwr_pressed = (p1 & (1u << (EPD_IO_POWER & 7))) == 0;
            if (pwr_pressed != power_down && (now - power_change_us >= kDebounceUs)) {
                power_change_us = now;
                power_down = pwr_pressed;
                fast = kSettleSamples;
                if (power_down) {
                    power_down_since = now;
                    power_long_sent = false;
                    power_key.accept(PowerKey::Event::Down);
                } else {
                    if (!power_long_sent && power_down_since != 0) {
                        const auto action = power_key.accept(PowerKey::Event::Short);
                        if (!suppress_power.load(std::memory_order_relaxed) && action == PowerKey::Action::Sleep) {
                            power_short_pending.store(true, std::memory_order_release);
                        }
                    }
                    power_down_since = 0;
                    power_long_sent = false;
                }
            }
            if (power_down && !power_long_sent && power_down_since != 0 &&
                (now - power_down_since >= kPowerLongPressUs)) {
                power_long_sent = true;
                const auto action = power_key.accept(PowerKey::Event::Long);
                if (!suppress_power.load(std::memory_order_relaxed) && action == PowerKey::Action::Menu) {
                    power_long_pending.store(true, std::memory_order_release);
                }
            }
            if (suppress_power.load(std::memory_order_relaxed) && !power_down &&
                now >= power_ignore_until.load(std::memory_order_relaxed)) {
                suppress_power.store(false, std::memory_order_relaxed);
            }
        }

        xSemaphoreGive(input_lock);
    }
}

void system_event(EventKind kind, Event& event) {
    suppress_touch = true;
    event = {kind, EventPhase::Begin, ++sequence};
}

constexpr std::uint8_t kCx25601nAddr = 0x6B;

bool cx25601n_read(std::uint8_t reg, std::uint8_t& val) {
    if (!shared_i2c_bus_lock(kI2cTimeoutMs)) return false;
    const esp_err_t res = shared_i2c_bus_transmit_receive_locked(kI2cPort, kCx25601nAddr, &reg, 1, &val, 1, kI2cTimeoutMs);
    shared_i2c_bus_unlock();
    return res == ESP_OK;
}

bool cx25601n_write(std::uint8_t reg, std::uint8_t val) {
    if (!shared_i2c_bus_lock(kI2cTimeoutMs)) return false;
    const esp_err_t res = shared_i2c_bus_write_reg_locked(kI2cPort, kCx25601nAddr, reg, &val, 1, kI2cTimeoutMs);
    shared_i2c_bus_unlock();
    return res == ESP_OK;
}

bool cx25601n_update(std::uint8_t reg, std::uint8_t mask, std::uint8_t value) {
    std::uint8_t prev = 0;
    if (!cx25601n_read(reg, prev)) return false;
    const std::uint8_t next = static_cast<std::uint8_t>((prev & ~mask) | (value & mask));
    if (next != prev && !cx25601n_write(reg, next)) return false;
    std::uint8_t verified = 0;
    return cx25601n_read(reg, verified) && (verified & mask) == (next & mask);
}

bool cx25601n_init() {
    std::uint8_t part = 0;
    if (!cx25601n_read(0x38, part)) {
        charger_initialized = false;
        return false;
    }
    // Exit OTG (reg 0x18 bit 6 = 0), exit HIZ, enable charging, and disable 40s charger watchdog (reg 0x16).
    const bool ok = cx25601n_update(0x18, 0x40, 0x00) && cx25601n_update(0x16, 0x33, 0x20);
    charger_initialized = ok;
    ESP_LOGI(tag, "CX25601N charger init=%s part=0x%02x", ok ? "ok" : "failed", part);
    return ok;
}

void poll_battery(std::int64_t now) {
    if (last_battery_poll != 0 && now - last_battery_poll < 3'000'000) return;
    last_battery_poll = now;

    if (!charger_initialized && now >= charger_retry_at) {
        cx25601n_init();
        charger_retry_at = now + 30'000'000;
    }

    auto& gauge = Bq27220Gauge::GetInstance();
    const bool was_charging = battery_state.charging;

    std::uint16_t mv = 0;
    const bool mv_ok = gauge.ReadVoltageMv(mv) && mv >= 2500 && mv <= 5000;
    std::uint16_t soc = 0;
    const bool soc_ok = mv_ok && gauge.ReadSocPercent(soc);
    std::int16_t current_ma = 0;
    const bool current_ok = gauge.ReadCurrentMa(current_ma);

    if (mv_ok) {
        battery_state.millivolts = static_cast<int>(mv);
    }
    if (soc_ok) {
        battery_state.valid = true;
        battery_state.percent = std::clamp<int>(static_cast<int>(soc), 0, 100);
    } else if (gauge.IsReady()) {
        int level = 0;
        bool chg = false, dis = false;
        if (gauge.GetBatteryLevel(level, chg, dis)) {
            battery_state.valid = true;
            battery_state.percent = std::clamp(level, 0, 100);
        }
    }

    std::uint8_t chg_status = 0, chg_ctrl = 0, chg_otg = 0;
    const bool status_ok = cx25601n_read(0x1E, chg_status);
    const bool ctrl_ok = cx25601n_read(0x16, chg_ctrl);
    const bool otg_ok = cx25601n_read(0x18, chg_otg);
    const bool charger_ok = status_ok && ctrl_ok && otg_ok;
    const bool disabled = (ctrl_ok && !(chg_ctrl & 0x20)) || (otg_ok && (chg_otg & 0x40));

    bool known = true;
    bool charging = false;
    if (disabled) charging = false;
    else if (charger_ok && ((chg_status >> 3) & 3) != 0) charging = true;
    else if (current_ok && current_ma > 5) charging = true;
    else if (current_ok && current_ma < -5) charging = false;
    else if (charger_ok) charging = ((chg_status >> 3) & 3) != 0;
    else if (!current_ok) known = false;

    if (known) charge_valid_at = now;
    else charging = was_charging && charge_valid_at != 0 && (now - charge_valid_at < 6'000'000);
    battery_state.charging = charging;
}

void append_sleep_diag_log(const char* event, const char* detail) {
    if (!mounted) return;
    mkdir("/sdcard/MetaPage", 0755);
    const char* path = "/sdcard/MetaPage/sleep_diag.log";
    struct stat st{};
    const char* mode = (stat(path, &st) == 0 && st.st_size > 16384) ? "w" : "a";
    std::FILE* f = std::fopen(path, mode);
    if (!f) return;
    std::time_t now_t = std::time(nullptr) + 7 * 3600;
    struct tm tm_buf{};
    gmtime_r(&now_t, &tm_buf);
    char ts[80];
    std::snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d",
                  tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday,
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
    std::fprintf(f, "[%s] %s %s\n", ts, event, detail ? detail : "");
    std::fclose(f);
}

void refresh_panel_temperature_now() {
    const int8_t raw = tps_read_thermistor(kI2cPort);
    cached_panel_temp = (raw < 0 || raw > 55) ? 25 : static_cast<int>(raw);
    cached_panel_temp_us = esp_timer_get_time();
}

int read_panel_temperature() {
    return cached_panel_temp;
}
}

void set_performance(bool high) {
    if (!performance_lock || high == performance_high) return;
    const auto result = high ? esp_pm_lock_acquire(performance_lock) : esp_pm_lock_release(performance_lock);
    if (result == ESP_OK) performance_high = high;
}

bool initialize(std::string& error) {
    error.clear();
    if (attempted) {
        if (!on_owner(error)) return false;
        if (!ready) error = "Metalio 4 Plus initialization failed; restart after correcting hardware error";
        return ready;
    }
    attempted = true;
    owner = xTaskGetCurrentTaskHandle();
    const std::int64_t t_init_start = esp_timer_get_time();

    S31SleepCaptureReset();
    const auto reset_reason = esp_reset_reason();
    if (reset_reason == ESP_RST_DEEPSLEEP || reset_reason == ESP_RST_PWR_GLITCH) {
        woke_from_deep_sleep = (reset_reason == ESP_RST_DEEPSLEEP);
        first_deep_wake_frame = woke_from_deep_sleep;
        if (deep_sleep_resume.magic == kDeepSleepResumeMagic) {
            pending_deep_sleep_resume_book = (deep_sleep_resume.resume_book != 0);
        }
    } else {
        deep_sleep_resume.magic = 0;
        deep_sleep_resume.resume_book = 0;
    }
    epd_board_adapter_boot_release_holds();
    S31SleepInit();
    force_frontlight_off();
    init_frontlight_pwm();

    // Keep CPU at low frequency while epd_init() energizes P5/P14 after Deep Sleep,
    // then boost to 320 MHz once rails have settled.
    epd_init(&epd_board_adapter, &E0470A14_AF, EPD_LUT_1K);
    boot_rail_ready_us = esp_timer_get_time();

    // ESP32-S31 supports up to 320 MHz; keep 80 MHz minimum when idle.
    esp_pm_config_t power{320, 80, false};
    if (esp_pm_configure(&power) == ESP_OK) {
        if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "pico_active", &performance_lock) == ESP_OK) {
            set_performance(true);
        } else {
            power.min_freq_mhz = power.max_freq_mhz;
            esp_pm_configure(&power);
        }
    }

    epd_set_vcom(EPD_VCOM_MV);
    epd_set_rotation(EPD_ROT_LANDSCAPE);
    if (epd_width() != height || epd_height() != width) {
        error = "Unexpected Metalio 4 Plus panel geometry";
        return false;
    }
    my_waveform_init();
    display = epd_hl_init(&MY_WAVEFORM);
    esp_log_level_set("epdiy", ESP_LOG_WARN);
    esp_log_level_set("epd_lcd", ESP_LOG_WARN);
    esp_log_level_set("epd_eink4p", ESP_LOG_WARN);

    // Start FT6336U hardware reset pulse early (10ms) so its 300ms Trsi boot overlaps with VCOM/SD/book init.
    epd_board_adapter_tp_reset_async();
    const std::int64_t t_epd_done = esp_timer_get_time();

    // Probe TPS65185 on cold boot; skip redundant power-cycle on Deep Sleep wake (~60ms saved).
    if (!woke_from_deep_sleep) {
        epd_poweron();
        const bool tps_ready = epd_board_adapter_tps_ok();
        if (tps_ready) {
            refresh_panel_temperature_now();
        }
        epd_poweroff();
        if (!tps_ready) {
            return failure(error, "TPS65185 panel PMIC not ready", ESP_ERR_INVALID_STATE);
        }
    }
    // Zero-blocking VCOM load (TreaderOS/CloudZao pattern):
    // 1) Instant RTC RAM cache on Deep Sleep wake, then NVS "meta_vcom" cache (<1ms).
    // 2) Never block boot/wake on BT UART or TPS65185 kick-back; if never probed before on cold boot,
    //    spawn one-shot background task `vcom_bg` to read BT slot 470 asynchronously.
    {
        int factory_vcom_mv = EPD_VCOM_MV;
        bool found_vcom = false;
        bool probed_done = false;
        std::string vcom_source = "default";

        bool rtc_hit = false;
        if (woke_from_deep_sleep) {
            rtc_hit = load_rtc_vcom(factory_vcom_mv, found_vcom, probed_done);
            if (rtc_hit) {
                vcom_source = found_vcom ? "Factory cache" : "default";
            }
        } else {
            rtc_vcom_cache.magic = 0;
        }

        esp_err_t nvs_err = nvs_flash_init();
        if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            (void)nvs_flash_erase();
            nvs_err = nvs_flash_init();
        }
        nvs_handle_t nvs = 0;
        if (nvs_err == ESP_OK && nvs_open("meta_vcom", NVS_READONLY, &nvs) == ESP_OK) {
            std::int32_t cached = 0;
            if (nvs_get_i32(nvs, "mv", &cached) == ESP_OK &&
                cached >= EPD_VCOM_MIN_MV && cached <= EPD_VCOM_MAX_MV) {
                factory_vcom_mv = static_cast<int>(cached);
                found_vcom = true;
                probed_done = true;
            }
            std::uint8_t done_flag = 0;
            if (nvs_get_u8(nvs, "done", &done_flag) == ESP_OK && done_flag != 0) {
                probed_done = true;
            }
            char src_buf[48]{};
            std::size_t src_len = sizeof(src_buf);
            if (nvs_get_str(nvs, "src", src_buf, &src_len) == ESP_OK && src_buf[0] != '\0') {
                vcom_source = src_buf;
            } else if (found_vcom) {
                vcom_source = "Factory cache";
            }
            nvs_close(nvs);
        }
        retain_rtc_vcom(factory_vcom_mv, found_vcom, probed_done);
        {
            std::lock_guard<std::mutex> lock(vcom_mutex);
            detected_vcom = {factory_vcom_mv, vcom_source, found_vcom};
        }
        if (factory_vcom_mv != EPD_VCOM_MV) {
            epd_set_vcom(factory_vcom_mv);
        }
#if defined(BOARD_HAS_VCOM) && BOARD_HAS_VCOM
        if (!found_vcom && !probed_done && !woke_from_deep_sleep && !vcom_bg_running.load()) {
            vcom_bg_cancel.store(false, std::memory_order_relaxed);
            vcom_bg_running.store(true, std::memory_order_release);
            if (xTaskCreate(vcom_bg_worker, "vcom_bg", 4096, nullptr, 2, nullptr) != pdPASS) {
                vcom_bg_running.store(false, std::memory_order_release);
            }
        }
#endif
        ESP_LOGW(tag, "Panel VCOM active: -%d mV (%s, rtc=%d done=%d)",
                 factory_vcom_mv, vcom_source.c_str(), rtc_hit ? 1 : 0, probed_done ? 1 : 0);
    }
    const std::int64_t t_vcom_done = esp_timer_get_time();
    display_ready = true;

    const power_i2c_t power_bus = {kI2cPort, shared_i2c_bus_lock, shared_i2c_bus_unlock,
                                   shared_i2c_bus_device_locked};
    Bq27220Gauge::GetInstance().Begin(&power_bus);
    cx25601n_init();
    if (Pcf8563::GetInstance().Begin(&power_bus, PCF8563_I2C_ADDR)) {
        rtc_clock::restore();
    } else {
        ESP_LOGW(tag, "PCF8563 RTC not detected");
    }
    if (!Sc7a20h::GetInstance().SilenceSharedInt(&power_bus, SC7A20H_I2C_ADDR_DEFAULT)) {
        Sc7a20h::GetInstance().SilenceSharedInt(&power_bus, SC7A20H_I2C_ADDR_ALT);
    }

    // Configure BOOT button (GPIO61).
    gpio_reset_pin(BOOT_BUTTON_GPIO);
    gpio_config_t boot_cfg{};
    boot_cfg.pin_bit_mask = 1ULL << static_cast<unsigned>(BOOT_BUTTON_GPIO);
    boot_cfg.mode = GPIO_MODE_INPUT;
    boot_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    boot_cfg.intr_type = GPIO_INTR_ANYEDGE;
    gpio_config(&boot_cfg);

    // FT6336U config runs asynchronously in sample_inputs once Trsi (300ms) elapses.
    gpio_config_t tp_int_cfg{};
    tp_int_cfg.pin_bit_mask = 1ULL << static_cast<unsigned>(TOUCH_INT_PIN);
    tp_int_cfg.mode = GPIO_MODE_INPUT;
    tp_int_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    tp_int_cfg.intr_type = GPIO_INTR_ANYEDGE;
    gpio_config(&tp_int_cfg);

    input_events = xQueueCreate(16, sizeof(Event));
    input_lock = xSemaphoreCreateMutex();
    if (!haptic_mutex) haptic_mutex = xSemaphoreCreateMutex();
    if (!haptic_task && haptic_mutex) {
        xTaskCreate(haptic_worker, "haptic_worker", 2048, nullptr, 2, &haptic_task);
    }
    if (!input_events || !input_lock ||
        xTaskCreate(sample_inputs, "metalio_input", 4096, nullptr, 5, &sampler) != pdPASS) {
        return failure(error, "Input sampler task", ESP_ERR_NO_MEM);
    }

    const esp_err_t isr_svc = gpio_install_isr_service(0);
    if (isr_svc == ESP_OK || isr_svc == ESP_ERR_INVALID_STATE) {
        gpio_isr_handler_add(TOUCH_INT_PIN, touch_interrupt, nullptr);
        gpio_isr_handler_add(BOOT_BUTTON_GPIO, boot_button_interrupt, nullptr);
    }

    std::string card_err;
    const std::int64_t t_sd_start = esp_timer_get_time();
    mount_sd_card(card_err);
    const std::int64_t t_sd_done = esp_timer_get_time();
    if (mounted) {
        last_battery_poll = 0;
        poll_battery(t_sd_done);
        const auto diag = S31SleepGetDiagSnapshot();
        const auto vcom_snap = panel_vcom_info();
        char line[240];
        std::snprintf(line, sizeof(line),
                      "rst=%d raw0=%d raw1=%d deep=%d resume=%d p=%lu up=%ldms epd=%ldms vcom=%ldms(%dmV:%d) sd=%ldms vbat=%dmV soc=%d%%",
                      diag.reset_reason, diag.raw_cpu0, diag.raw_cpu1,
                      woke_from_deep_sleep ? 1 : 0, pending_deep_sleep_resume_book ? 1 : 0,
                      static_cast<unsigned long>(diag.phase),
                      static_cast<long>(t_init_start / 1000),
                      static_cast<long>((t_epd_done - t_init_start) / 1000),
                      static_cast<long>((t_vcom_done - t_epd_done) / 1000),
                      vcom_snap.mv, vcom_snap.detected ? 1 : 0,
                      static_cast<long>((t_sd_done - t_sd_start) / 1000),
                      battery_state.millivolts, battery_state.percent);
        append_sleep_diag_log("BOOT", line);
    }

    ready = true;
    ESP_LOGI(tag, "Metalio E-Ink4-Plus initialized; touch=%s sd=%s gauge=%s rtc=%s",
             touch_present.load() ? "ok" : "N/A", mounted ? "mounted" : "unavailable",
             Bq27220Gauge::GetInstance().IsReady() ? "ok" : "N/A",
             Pcf8563::GetInstance().IsReady() ? "ok" : "N/A");
    return true;
}

bool panel_ready() { return display_ready; }

void set_page_waveform(PageWaveform waveform, bool reverse, PageTurnOrigin origin, bool dark_mode) {
    page_waveform = waveform;
    page_effect_reverse = reverse;
    page_effect_origin = origin;
    page_dark_mode = dark_mode;
}

PageWaveform page_effect_waveform() { return selected_effect; }

bool set_page_effect_waveform(PageWaveform waveform, std::string& error) {
    error.clear();
    if (!on_owner(error)) return false;
    switch (waveform) {
    case PageWaveform::Gray16:
    case PageWaveform::Ripple:
    case PageWaveform::Diagonal:
    case PageWaveform::TouchPosition:
        selected_effect = waveform;
        return true;
    default:
        error = "Unsupported page waveform";
        return false;
    }
}

PresentTiming present_timing() { return timing; }
bool frontlight_supported() { return BOARD_HAS_FRONTLIGHT != 0 && frontlight_ready; }
void set_frontlight(const FrontlightState& state) {
    frontlight_state.enabled = state.enabled;
    frontlight_state.brightness = std::clamp(state.brightness, 0, 100);
    frontlight_state.warmth = std::clamp(state.warmth, 0, 100);
    if (!frontlight_ready) init_frontlight_pwm();
    apply_frontlight_pwm(frontlight_state.enabled, frontlight_state.brightness, frontlight_state.warmth);
}
PanelVcomInfo panel_vcom_info() {
    if (owner && xTaskGetCurrentTaskHandle() == owner) {
        flush_vcom_nvs_if_dirty();
    }
    std::lock_guard<std::mutex> lock(vcom_mutex);
    return detected_vcom;
}
std::uint32_t panel_vcom_revision() {
    return vcom_revision.load(std::memory_order_acquire);
}
PanelVcomInfo read_panel_vcom() {
    stop_vcom_bg();
    PanelVcomInfo probed{EPD_VCOM_MV, "default", false};
#if defined(BOARD_HAS_VCOM) && BOARD_HAS_VCOM
    std::string bt_diag;
    if (!probe_bt_slot470(2, 0, nullptr, probed, bt_diag)) {
        int measured_mv = 0;
        char tps_diag[48]{};
        const bool tps_ok = epd_board_adapter_measure_panel_vcom(&measured_mv, tps_diag, sizeof(tps_diag));
        std::string ignored;
        finish_panel_shutdown(ignored);
        if (tps_ok) {
            probed = {measured_mv, "TPS65185", true};
        } else {
            probed.detected = false;
            probed.source = tps_diag[0] ? (bt_diag + " | " + tps_diag) : bt_diag;
        }
    }
#endif
    if (probed.detected) {
        {
            std::lock_guard<std::mutex> lock(vcom_mutex);
            detected_vcom = probed;
        }
        epd_set_vcom(probed.mv);
        save_vcom_nvs(probed.mv, probed.source, true, true);
        vcom_revision.fetch_add(1, std::memory_order_release);
        std::string ignored;
        finish_panel_shutdown(ignored);
        ESP_LOGW(tag, "Panel VCOM readback succeeded: -%d mV (%s)",
                 probed.mv, probed.source.c_str());
    } else {
        int cur_mv = EPD_VCOM_MV;
        {
            std::lock_guard<std::mutex> lock(vcom_mutex);
            detected_vcom.source = probed.source;
            detected_vcom.detected = false;
            cur_mv = detected_vcom.mv;
        }
        save_vcom_nvs(cur_mv, probed.source, false, true);
        vcom_revision.fetch_add(1, std::memory_order_release);
        ESP_LOGW(tag, "Panel VCOM readback failed: %s", probed.source.c_str());
    }
    return panel_vcom_info();
}
void set_panel_vcom(int mv) {
    const int clamped = std::clamp(mv, 1000, 3000);
    epd_set_vcom(clamped);
    // Drop HV rails so TPS65185 writes the new VCOM register on the very next refresh.
    std::string ignored;
    finish_panel_shutdown(ignored);
    ESP_LOGW(tag, "Panel VCOM updated: -%d mV", clamped);
}
void set_screen_offset(int x, int y) {
    screen_offset_x.store(std::clamp(x, -24, 24), std::memory_order_relaxed);
    screen_offset_y.store(std::clamp(y, -24, 24), std::memory_order_relaxed);
}
const char* card_mount_path() { return "/sdcard"; }
const char* card_root() { return mounted ? card_mount_path() : nullptr; }
pico_page::CardIssue card_start_issue() { return card_issue; }
const std::string& card_error() { return mount_error; }
Battery battery() { return battery_state; }

bool shutdown_panel(std::string& error) {
    error.clear();
    return on_owner(error) && finish_panel_shutdown(error);
}

bool finish_power(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready || usb_owns_card) return false;
    const bool panel_off = finish_panel_shutdown(error);
    if (mounted) {
        std::string sd_err;
        if (!unmount_sd_card(sd_err)) {
            if (!error.empty()) error += "; ";
            error += sd_err;
            return false;
        }
    }
    return panel_off;
}

void persist_clock() {
    if (ready && owner == xTaskGetCurrentTaskHandle()) rtc_clock::persist();
}

std::int64_t take_clock_sync() { return rtc_clock::take_synchronized_at(); }

bool power_off(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready || usb_owns_card) return false;
    stop_vcom_bg();
    flush_vcom_nvs_if_dirty();
    if (motion_mode.load(std::memory_order_relaxed) > 0) set_motion_gesture_mode(0, 2);
    if (!shutdown_panel(error)) return false;
    if (mounted) {
        char line[96];
        std::snprintf(line, sizeof(line), "vbat=%dmV soc=%d%% chg=%d",
                      battery_state.millivolts, battery_state.percent, battery_state.charging ? 1 : 0);
        append_sleep_diag_log("POWER_OFF", line);
    }

    xSemaphoreTake(input_lock, portMAX_DELAY);
    sampler_paused.store(true, std::memory_order_release);
    haptic_stop();
    force_frontlight_off();
    epd_board_adapter_tps_enter_sleep();
    epd_board_adapter_bus_hold_low();
    epd_board_adapter_sleep_cut_rails();
    ESP_LOGI(tag, "Sending hardware power-off pulse train on TCA9555 P13");
    epd_board_adapter_pwr_key_pulse_train();
    // If hardware power-off did not cut power (e.g., USB connected), restore rails.
    epd_board_adapter_sleep_restore_rails();
    epd_board_adapter_bus_restore();
    haptic_resume();
    sampler_paused.store(false, std::memory_order_release);
    xSemaphoreGive(input_lock);
    return true;
}

bool refresh_card(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready) return false;
    if (mounted) {
        std::string ignored;
        unmount_sd_card(ignored);
    }
    return mount_sd_card(error);
}

bool release_card_for_usb(std::string& error) {
    if (!on_owner(error) || !mounted || usb_owns_card) return false;
    char label[64]{};
    const auto read_label = f_getlabel("0:", label, nullptr);
    if (read_label == FR_OK && (label[0] == '\0' || std::strcmp(label, "NONAME") == 0)) {
        f_setlabel("0:PICO PAGE");
    }
    if (!unmount_sd_card(error)) return false;
    usb_owns_card = true;
    return true;
}

bool present(const std::uint8_t* packed, std::size_t size, bool full_clean,
             std::string& error, std::optional<RefreshRegion> region, bool changed_pixels_only,
             bool) {
    error.clear();
    if (!on_owner(error)) return false;
    if (!display_ready || packed == nullptr || size != framebuffer_bytes ||
        (region && !region->fits(width, height))) {
        return failure(error, "Panel frame", ESP_ERR_INVALID_ARG);
    }

    const bool clear = full_clean || !baseline_valid;
    std::optional<RefreshRegion> effective_region = region;
    const int ox = screen_offset_x.load(std::memory_order_relaxed);
    const int oy = screen_offset_y.load(std::memory_order_relaxed);
    if (effective_region && (ox != 0 || oy != 0)) {
        const int rx0 = std::clamp(effective_region->x + ox, 0, width);
        const int ry0 = std::clamp(effective_region->y + oy, 0, height);
        const int rx1 = std::clamp(effective_region->x + effective_region->width + ox, 0, width);
        const int ry1 = std::clamp(effective_region->y + effective_region->height + oy, 0, height);
        if (rx1 <= rx0 || ry1 <= ry0) return true;
        effective_region = RefreshRegion{rx0, ry0, rx1 - rx0, ry1 - ry0};
    }
    set_performance(true);
    const std::uint8_t* lut = build_transform_lut(page_dark_mode, clear, page_waveform);
    const auto px_at = [&](std::size_t idx) -> std::uint8_t {
        return lut ? lut[packed[idx]] : packed[idx];
    };
    const bool dark_frame = !clear && !region && size >= static_cast<std::size_t>(width / 2) * height &&
        px_at(0) == 0x00u && px_at(width / 2 - 1) == 0x00u &&
        px_at(size - width / 2) == 0x00u && px_at(size - 1) == 0x00u;

    const auto started = esp_timer_get_time();
    // Kick off TPS65185 HV rail ramp in parallel with portrait rotation + 4bpp diffing,
    // hiding ~15-22 ms of hardware boost sequencer delay behind CPU framebuffer work.
    panel_power.power_requested();
    epd_board_adapter_poweron_begin();
    const auto power_kicked = esp_timer_get_time();
    copy_portrait(packed, clear ? std::nullopt : effective_region, lut);
    // For non-dark updates, epd_hl_update_area() already detects empty diffs in 32-bit words;
    // only run region_unchanged() for dark_frame (where MODE_EQUALIZE_BLACK bypasses empty-diff exit).
    const bool unchanged = dark_frame && region_unchanged(effective_region);
    const auto copied = esp_timer_get_time();
    timing = {copied - power_kicked, power_kicked - started, 0};
    if (unchanged) {
        std::string ignored;
        finish_panel_shutdown(ignored);
        return true;
    }

    const auto drawing = esp_timer_get_time();
    const int temperature = read_panel_temperature();
    baseline_valid = false;

    EpdDrawError draw_result = EPD_DRAW_SUCCESS;
    // Only scan difference_fb for leading blank frames on full 16/8-gray GL tables;
    // Gray4 (22p), MonoDu (17p), and MonoShortDu (8p) are already active from frame 0.
    epd_set_leading_skip(!clear && (page_waveform == PageWaveform::Gray16 ||
                                    page_waveform == PageWaveform::Gray8));
    if (clear) {
        // On the very first Deep Sleep wake frame (Lock Screen -> Book / Library), use 32-phase
        // trimmed GC16 after epd_clear() to save ~200ms while keeping a spotless full clean.
        const bool fast_wake_gc = first_deep_wake_frame && my_waveform_fast() != nullptr;
        first_deep_wake_frame = false;
        epd_hl_waveform(&display, fast_wake_gc ? my_waveform_fast() : &MY_WAVEFORM);
        epd_clear();
        draw_result = epd_hl_update_screen_from_white(&display, MODE_GC16, temperature);
        if (fast_wake_gc) epd_hl_waveform(&display, &MY_WAVEFORM);
    } else {
        // Balanced + AA ON (Text16): 19-phase Hybrid Direct Zero-Blink 16-gray text (~223 ms,
        //   100% factory DU erasure + direct monotonic AA draw + 1W paper maintain).
        // Fast + AA ON (Gray4): 17-phase Hybrid Direct Zero-Blink 4-gray text (~200 ms,
        //   16W..7W erasure + direct monotonic 16B/5B/2B draw + 1W paper maintain).
        // Image pages / UI / Dark Mode (Gray16/Gray8): trimmed 32-phase GL16.
        // Balanced + AA OFF (MonoDu): 17-phase DU14 + 3 white-maintenance tail (keeps paper bright).
        // Fast + AA OFF (MonoShortDu): 8-phase short_du (maximum physical turn speed).
        const EpdWaveform* wf = my_waveform_fast() ? my_waveform_fast() : &MY_WAVEFORM;
        EpdDrawMode base_mode = MODE_GL16;
        bool allow_skip_unchanged = changed_pixels_only;
        if (page_waveform == PageWaveform::Text16 && my_waveform_text16() != nullptr) {
            wf = my_waveform_text16();
            base_mode = MODE_GL16;
            allow_skip_unchanged = false;  // allow 1W 15->15 white-paper maintenance tick & 0->0 reinforce
        } else if (page_waveform == PageWaveform::Gray4 && my_waveform_text4() != nullptr) {
            wf = my_waveform_text4();
            base_mode = MODE_GL16;
            allow_skip_unchanged = false;  // allow 1W 15->15 white-paper maintenance tick & 0->0 reinforce
        } else if (page_waveform == PageWaveform::MonoShortDu && my_waveform_short_du() != nullptr) {
            wf = my_waveform_short_du();
            base_mode = MODE_DU;
        } else if (page_waveform == PageWaveform::MonoDu && my_waveform_fast_du_clean() != nullptr) {
            wf = my_waveform_fast_du_clean();
            base_mode = MODE_DU;
            allow_skip_unchanged = false;  // let the 3 white-maintenance tail phases refresh white background
        }
        epd_hl_waveform(&display, wf);
        const auto mode = static_cast<EpdDrawMode>(
            base_mode |
            (dark_frame
                ? MODE_EQUALIZE_BLACK
                : (!allow_skip_unchanged && !effective_region
                    ? MODE_KEEP_WHITE
                    : (allow_skip_unchanged ? MODE_SKIP_UNCHANGED : 0))));
        if (effective_region) {
            // Portrait {x, y, w, h} -> Native Landscape {xP=y, yP=width-x-w, wP=h, hP=w}.
            const EpdRect area{
                effective_region->y,
                width - effective_region->x - effective_region->width,
                effective_region->height,
                effective_region->width,
            };
            draw_result = epd_hl_update_area(&display, mode, temperature, area);
        } else if (page_waveform == PageWaveform::Ripple ||
                   page_waveform == PageWaveform::Diagonal ||
                   page_waveform == PageWaveform::TouchPosition) {
            auto update_portrait_rect = [&](int px, int py, int pw, int ph) {
                if (draw_result != EPD_DRAW_SUCCESS || pw <= 0 || ph <= 0) return;
                const EpdRect area{py, width - px - pw, ph, pw};
                draw_result = epd_hl_update_area(&display, mode, temperature, area);
            };
            if (page_waveform == PageWaveform::Ripple) {
                // 4 vertical strips sweeping right->left (next) or left->right (prev)
                constexpr int strips = 4;
                for (int s = 0; s < strips; ++s) {
                    const int idx = page_effect_reverse ? s : (strips - 1 - s);
                    const int x0 = idx * width / strips;
                    const int x1 = (idx + 1) * width / strips;
                    update_portrait_rect(x0, 0, x1 - x0, height);
                }
            } else if (page_waveform == PageWaveform::Diagonal) {
                // 3x2 tiles ordered along diagonal waves (top-right->bottom-left or reverse)
                constexpr int cols = 2, rows = 3;
                for (int diag = 0; diag <= (cols - 1) + (rows - 1); ++diag) {
                    for (int r = 0; r < rows; ++r) {
                        for (int c = 0; c < cols; ++c) {
                            const int key = page_effect_reverse ? (c + (rows - 1 - r)) : ((cols - 1 - c) + r);
                            if (key != diag) continue;
                            const int x0 = c * width / cols, x1 = (c + 1) * width / cols;
                            const int y0 = r * height / rows, y1 = (r + 1) * height / rows;
                            update_portrait_rect(x0, y0, x1 - x0, y1 - y0);
                        }
                    }
                }
            } else {
                // TouchPosition: 4 horizontal bands expanding from Top, Bottom, or Middle
                constexpr int bands = 4;
                const int order_top[4] = {0, 1, 2, 3};
                const int order_bottom[4] = {3, 2, 1, 0};
                const int order_middle[4] = {1, 2, 0, 3};
                const int* order = page_effect_origin == PageTurnOrigin::Top ? order_top :
                                   page_effect_origin == PageTurnOrigin::Bottom ? order_bottom : order_middle;
                for (int i = 0; i < bands; ++i) {
                    const int b = order[i];
                    const int y0 = b * height / bands;
                    const int y1 = (b + 1) * height / bands;
                    update_portrait_rect(0, y0, width, y1 - y0);
                }
            }
        } else {
            draw_result = epd_hl_update_screen(&display, mode, temperature);
        }
        epd_hl_waveform(&display, &MY_WAVEFORM);
    }

    epd_set_leading_skip(false);
    if (draw_result != EPD_DRAW_SUCCESS) {
        ESP_LOGW(tag, "EPD draw error=%u; attempting full recovery", static_cast<unsigned>(draw_result));
        epd_clear();
        draw_result = epd_hl_update_screen_from_white(&display, MODE_GC16, temperature);
    }

    timing.draw_us = esp_timer_get_time() - drawing;
    if (draw_result != EPD_DRAW_SUCCESS) {
        error = "Panel waveform failed: " + std::to_string(static_cast<unsigned>(draw_result));
        std::string ignored;
        finish_panel_shutdown(ignored);
        return false;
    }

    baseline_valid = true;
    const std::int64_t now_after_draw = esp_timer_get_time();
    if (epd_board_adapter_tps_ok() &&
        (cached_panel_temp_us == 0 || now_after_draw - cached_panel_temp_us >= 60'000'000LL)) {
        refresh_panel_temperature_now();
    }
    // Keep TPS65185 HV rails powered ONLY across an already-queued consecutive input
    // (hard 80 ms fallback deadline & immediate drop on idle wait_for_input);
    // otherwise drop HV rails at 0 ms to prevent a-Si TFT sunlight photo-leakage.
    const bool keep_for_queued = !clear && epd_board_adapter_tps_ok() &&
        !epd_board_adapter_poweron_pending() &&
        input_events && uxQueueMessagesWaiting(input_events) > 0;
    if (keep_for_queued) {
        panel_power.frame_presented(now_after_draw);
    } else {
        std::string ignored;
        finish_panel_shutdown(ignored);
    }
    return true;
}

void guard_flash_io(bool begin) {
    if (begin) {
        if (input_lock) xSemaphoreTake(input_lock, portMAX_DELAY);
        FlashBusAcquire();
    } else {
        FlashBusRelease();
        if (input_lock) xSemaphoreGive(input_lock);
    }
}

InputDiagnostics input_diagnostics() {
    return {input_overflows.load(std::memory_order_relaxed),
            sampler ? static_cast<std::uint32_t>(uxTaskGetStackHighWaterMark(sampler)) : 0};
}

bool poll(Event& event, std::string& error) {
    event = {};
    error.clear();
    if (!on_owner(error) || !ready) return false;
    const auto now = esp_timer_get_time();

    poll_battery(now);

    if (power_long_pending.exchange(false, std::memory_order_acq_rel)) {
        system_event(EventKind::PowerLong, event);
        return true;
    }
    if (power_short_pending.exchange(false, std::memory_order_acq_rel)) {
        system_event(EventKind::Power, event);
        return true;
    }

    if (xQueueReceive(input_events, &event, 0) == pdTRUE) {
        if (event.kind != EventKind::DoubleTap &&
            event.kind != EventKind::WristFlickLeft &&
            event.kind != EventKind::WristFlickRight) touch_moves.receive(event);
    } else {
        shutdown_panel_if_due(now);
    }
    return true;
}

void set_motion_gesture_mode(int mode, int sensitivity) {
    const int next_mode = std::clamp(mode, 0, 2);
    const int next_sens = std::clamp(sensitivity, 1, 3);
    const int cur_mode = motion_mode.load(std::memory_order_relaxed);
    motion_sensitivity.store(next_sens, std::memory_order_relaxed);
    if (next_mode == cur_mode || !input_lock || !Sc7a20h::GetInstance().IsPresent()) return;
    xSemaphoreTake(input_lock, portMAX_DELAY);
    motion_sample_idx = 0;
    tap_state = TapState::Idle;
    tap_first_idx = 0;
    tap1_peak_z = 0;
    tap1_sign = 0;
    motion_lockout_idx = 0;
    valley_quiet_samples = 0;
    acc_hist_count = 0;
    hz_prev1 = hz_prev2 = hz_prev3 = 0;
    hx_prev1 = hy_prev1 = 0;
    flick_state = FlickState::Idle;
    flick_init = false;
    if (next_mode == 0) {
        motion_mode.store(0, std::memory_order_relaxed);
        tap_rearm_idx = 0;
        (void)Sc7a20h::GetInstance().SetPollingMode(false);
    } else {
        tap_rearm_idx = 60;  // 150ms settle at 400Hz
        flick_cooldown_until = esp_timer_get_time() + 200'000;
        if (Sc7a20h::GetInstance().SetPollingMode(true, next_mode == 1)) {
            motion_mode.store(next_mode, std::memory_order_relaxed);
            if (sampler) xTaskNotifyGive(sampler);
        } else {
            motion_mode.store(0, std::memory_order_relaxed);
        }
    }
    xSemaphoreGive(input_lock);
}

void wait_for_input(std::uint32_t timeout_ms) {
    if (!panel_power.off() && (!input_events || uxQueueMessagesWaiting(input_events) == 0)) {
        std::string ignored;
        finish_panel_shutdown(ignored);
    }
    Event next;
    if (input_events) xQueuePeek(input_events, &next, pdMS_TO_TICKS(timeout_ms));
    else vTaskDelay(pdMS_TO_TICKS(timeout_ms));
}

bool input_waiting_before(std::int64_t time_us) {
    Event next;
    return input_events && xQueuePeek(input_events, &next, 0) == pdTRUE && next.time_us < time_us;
}

bool usb_vbus_present() {
    if (usb_serial_jtag_is_connected()) return true;
    std::uint8_t chg_status = 0;
    if (cx25601n_read(0x1E, chg_status)) {
        // VBUS_STAT [7:5] != 0 or CHRG_STAT [4:3] != 0 or PG_STAT [2] != 0
        if ((chg_status & 0xFC) != 0) return true;
    }
    return false;
}

void set_auto_power_off_minutes(int minutes) {
    auto_power_off_minutes_cfg.store(std::clamp(minutes, 0, 360), std::memory_order_relaxed);
}

void set_sleep_resume_book(bool reading) {
    sleep_resume_book_cfg.store(reading, std::memory_order_relaxed);
}

bool take_deep_sleep_resume_book() {
    const bool v = pending_deep_sleep_resume_book;
    pending_deep_sleep_resume_book = false;
    deep_sleep_resume.magic = 0;
    deep_sleep_resume.resume_book = 0;
    return v;
}

void log_wake_timing(const char* detail) {
    if (detail && detail[0] != '\0') {
        append_sleep_diag_log("WAKE_TIMING", detail);
    }
}

void set_haptic_enabled(bool enabled) {
    haptic_enabled.store(enabled, std::memory_order_relaxed);
    if (!enabled && haptic_mutex) {
        xSemaphoreTake(haptic_mutex, portMAX_DELAY);
        (void)epd_board_adapter_motor_set(false);
        xSemaphoreGive(haptic_mutex);
    }
}

void haptic_click() {
    if (!haptic_enabled.load(std::memory_order_relaxed) || haptic_stopped.load(std::memory_order_relaxed) || !haptic_task) {
        return;
    }
    const std::int64_t now = esp_timer_get_time();
    bool accepted = false;
    portENTER_CRITICAL(&haptic_lock);
    if (now - last_haptic_us >= 100'000) {
        last_haptic_us = now;
        accepted = true;
    }
    portEXIT_CRITICAL(&haptic_lock);
    if (accepted) xTaskNotifyGive(haptic_task);
}

bool sleep(std::string& error, bool& entered_sleep) {
    entered_sleep = false;
    error.clear();
    if (!on_owner(error) || !ready) return false;
    if (usb_owns_card) {
        error = "USB storage must stop before sleep";
        return false;
    }
    stop_vcom_bg();
    flush_vcom_nvs_if_dirty();
    if (!shutdown_panel(error)) return false;
    if (motion_mode.load(std::memory_order_relaxed) > 0) set_motion_gesture_mode(0, 2);

    xSemaphoreTake(input_lock, portMAX_DELAY);
    sampler_paused.store(true, std::memory_order_release);
    haptic_stop();
    suppress_touch = true;
    xQueueReset(input_events);
    touch_moves.clear();
    sleep_frontlight_hold();

    // Put capacitive touch controller (FT6336U) into Hibernate (<50 uA) during sleep.
    if (touch_present.load(std::memory_order_relaxed)) {
        ft6336_write(kFtRegPmode, kFtPmodeHibernate);
    }

    // ESP32-S31 loses SDMMC controller state across light sleep; cleanly unmount and
    // park SDIO pins low before cutting P14 (VOUT) so the card cannot back-power.
    const int sleep_off_min = auto_power_off_minutes_cfg.load(std::memory_order_relaxed);
    const std::int64_t sleep_enter_us = esp_timer_get_time();
    const bool sd_was_mounted = mounted;
    if (sd_was_mounted) {
        char line[160];
        std::snprintf(line, sizeof(line), "auto_off=%dm usb=%d vbat=%dmV soc=%d%%",
                      sleep_off_min, usb_vbus_present() ? 1 : 0,
                      battery_state.millivolts, battery_state.percent);
        append_sleep_diag_log("SLEEP_ENTER", line);
        std::string sd_err;
        unmount_sd_card(sd_err);
    }
    sd_park_pins_for_sleep();

    esp_err_t res = epd_board_adapter_tps_enter_sleep();
    if (res == ESP_OK) {
        epd_board_adapter_bus_hold_low();
        epd_board_adapter_bus_latch_for_sleep();
        // Keep P14 (VOUT) and P5 (display rail) stably powered during Light Sleep:
        // TPS65185 is already in ~2 uA sleep and FT6336U in hibernate; cutting P14/P5
        // drains their bulk capacitors after ~60s and causes an inrush ESP_RST_PWR_GLITCH
        // on ESP32-S31 when re-energized on wake.
        res = epd_board_adapter_ioexp_mask_for_sleep();
    }

    bool wake_armed = false;
    if (res == ESP_OK) {
        const std::uint8_t power_mask = static_cast<std::uint8_t>(1u << (EPD_IO_POWER & 7));
        if (epd_board_adapter_ioexp_enable_key_wake_pins(power_mask)) {
            const std::uint64_t wake_io = 1ULL << static_cast<unsigned>(IO_EXPANDER_INT_GPIO);
            res = esp_sleep_enable_ext1_wakeup_io(wake_io, ESP_EXT1_WAKEUP_ANY_LOW);
            wake_armed = (res == ESP_OK);
        } else {
            error = "Power key still held; sleep cancelled";
        }
    }

    bool slept = false;
    std::uint32_t last_wake_causes = 0;
    if (wake_armed) {
        // Two-stage sleep (Mogo-style):
        // Stage 1: Light Sleep (instant 0.2s wake, P14/P5 kept on -> zero PWR_GLITCH).
        // Stage 2 (after 10 min default, or configured Auto Power Off minutes when unplugged):
        //   True ESP32-S31 Deep Sleep (esp_deep_sleep_start) with P5+P14 cut (~0.5-1% overnight)
        //   and EXT1 wake on GPIO2 (short-press Power wakes cleanly and auto-resumes the book).
        const int off_minutes = auto_power_off_minutes_cfg.load(std::memory_order_relaxed);
        const int deep_minutes = off_minutes > 0 ? off_minutes : kDefaultDeepSleepMinutes;
        const std::int64_t staged_deep_us = static_cast<std::int64_t>(deep_minutes) * 60LL * 1'000'000LL;
        std::int64_t deep_sleep_at = esp_timer_get_time() + staged_deep_us;
        for (;;) {
            const std::int64_t now = esp_timer_get_time();
            const std::int64_t remaining = std::max<std::int64_t>(1'000'000, deep_sleep_at - now);
            esp_sleep_enable_timer_wakeup(static_cast<std::uint64_t>(remaining));

            S31SleepBeginCycle();
            S31SleepCheckpoint(S31SleepPhase::WakeArmed, 0);
            res = S31SleepLightSleep(0);
            if (res != ESP_OK) break;
            entered_sleep = true;
            slept = true;

            const std::uint32_t causes = esp_sleep_get_wakeup_causes();
            last_wake_causes = causes;
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
            const bool timer_wake = (causes & (1u << ESP_SLEEP_WAKEUP_TIMER)) != 0;
            const bool key_wake = (causes & (1u << ESP_SLEEP_WAKEUP_EXT1)) != 0;
            if (key_wake || !timer_wake) {
                break;
            }
            // Allow MPLL/PSRAM/I2C clocks and both cores to settle after 10-min Light Sleep
            // before querying I2C or escalating to Deep Sleep (avoids ESP32-S31 rst=7 raw=16).
            vTaskDelay(pdMS_TO_TICKS(20));
            S31SleepCheckpoint(S31SleepPhase::DeepCheck, 0);
            // Timer fired after deep-sleep delay: escalate to Deep Sleep if not connected to USB/charger.
            if (usb_vbus_present()) {
                ESP_LOGI(tag, "Staged deep sleep deferred (USB/charger connected)");
                deep_sleep_at = esp_timer_get_time() + staged_deep_us;
                continue;
            }
            // Sample power key over I2C BEFORE cutting P5+P14 (never touch I2C while P5/P14 peripherals decay).
            std::uint8_t port1 = 0xFF;
            (void)epd_board_adapter_ioexp_read_port(1, &port1);
            const bool power_low = (port1 & (1u << (EPD_IO_POWER & 7))) == 0;
            if (power_low || gpio_get_level(IO_EXPANDER_INT_GPIO) == 0) {
                // Power key pressed right at deep-sleep transition: wake cleanly via Light Sleep path.
                break;
            }

            ESP_LOGI(tag, "Deep sleep timeout (%d min) reached; cutting P5+P14 and entering ESP32-S31 Deep Sleep", deep_minutes);
            rtc_clock::persist();
            deep_sleep_resume.magic = kDeepSleepResumeMagic;
            deep_sleep_resume.resume_book = sleep_resume_book_cfg.load(std::memory_order_relaxed) ? 1u : 0u;

            S31SleepCheckpoint(S31SleepPhase::DeepCut, 0);
            epd_board_adapter_sleep_cut_rails();
            vTaskDelay(pdMS_TO_TICKS(15));
            (void)shared_i2c_bus_deinit();

            // Pure GPIO check (no I2C after rail cut) in case Power was pressed during the 15ms rail settle.
            if (gpio_get_level(IO_EXPANDER_INT_GPIO) == 0) {
                esp_restart();
            }

            S31SleepCheckpoint(S31SleepPhase::DeepArm, 0);
            set_performance(false);
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
            const std::uint64_t wake_io = 1ULL << static_cast<unsigned>(IO_EXPANDER_INT_GPIO);
            if (esp_sleep_enable_ext1_wakeup_io(wake_io, ESP_EXT1_WAKEUP_ANY_LOW) == ESP_OK) {
                S31SleepCheckpoint(S31SleepPhase::DeepStart, 0);
                esp_deep_sleep_start();
            }
            // Only reached if deep sleep failed to start.
            esp_restart();
        }
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    }

    epd_board_adapter_ioexp_restore_keys();
    S31SleepCheckpoint(S31SleepPhase::KeysRestored, 0);
    S31SleepCheckpoint(S31SleepPhase::BeforeSdRestore, 0);
    SdmmcStorage_ReleaseHold();
    S31SleepCheckpoint(S31SleepPhase::BeforeBusRestore, 0);
    epd_board_adapter_bus_restore();
    S31SleepCheckpoint(S31SleepPhase::Restored, 0);
    if (sd_was_mounted) {
        std::string sd_err;
        if (!mount_sd_card(sd_err)) {
            ESP_LOGW(tag, "SD remount after sleep failed: %s", sd_err.c_str());
        } else {
            last_battery_poll = 0;
            poll_battery(esp_timer_get_time());
            const long long dur_s = (esp_timer_get_time() - sleep_enter_us) / 1'000'000LL;
            char line[160];
            std::snprintf(line, sizeof(line), "slept=%d causes=0x%lx dur=%llds auto_off=%dm vbat=%dmV soc=%d%%",
                          slept ? 1 : 0, static_cast<unsigned long>(last_wake_causes), dur_s,
                          sleep_off_min, battery_state.millivolts, battery_state.percent);
            append_sleep_diag_log("SLEEP_WAKE", line);
        }
    }
    wake_frontlight_restore();
    if (touch_present.load(std::memory_order_relaxed)) {
        init_ft6336();
    }

    if (entered_sleep) {
        suppress_touch = true;
        xQueueReset(input_events);
        touch_moves.clear();
        suppress_power.store(true, std::memory_order_relaxed);
        power_ignore_until.store(esp_timer_get_time() + 300'000, std::memory_order_relaxed);
    }
    haptic_resume();
    sampler_paused.store(false, std::memory_order_release);
    xSemaphoreGive(input_lock);

    if (res != ESP_OK && error.empty()) failure(error, "S31 light sleep", res);
    return slept;
}

}
