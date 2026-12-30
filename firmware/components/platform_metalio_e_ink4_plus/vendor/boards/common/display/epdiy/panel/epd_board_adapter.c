/**
 * @file epd_board_adapter.c
 * @brief 并行墨水屏的总线、电源与共享外设适配
 * @note 引脚来自板级 config.h / 原理图 V1.5；TPS 控制脚经 TCA9555
 */

#include <stdio.h>
#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <esp_rom_gpio.h>
#include <esp_rom_sys.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include <soc/gpio_sig_map.h>
#include <hal/gpio_ll.h>
#include <hal/uhci_ll.h>
#include <esp_private/periph_ctrl.h>
#include "boards/common/display/epdiy/epdiy.h"
#include "boards/common/display/epdiy/panel/epd_board.h"
#include "boards/common/display/epdiy/output_lcd/lcd_driver.h"
#include "boards/common/display/epdiy/tps65185/tps65185.h"
#include "epd_board_adapter.h"
#include "boards/common/storage/sdmmc/sdmmc_storage.h"
#include "boards/common/io/pca9555/pca9555.h"
#include "boards/common/bus/i2c/shared_i2c_bus.h"
#include "config.h"

#define TAG "epd_eink4p"

/* I2C：TPS/TCA 同总线；TCA 开漏 INT → ESP */
#define CFG_SCL I2C_SCL_PIN
#define CFG_SDA I2C_SDA_PIN
#define CFG_INTR IO_EXPANDER_INT_GPIO
#define EPDIY_I2C_PORT I2C_NUM_1

/* TCA 位/口：一律由 config.h 的 EPD_TPS_IO_* / EPD_IO_* 推出 */
#define CFG_IO_BIT(io) (1u << ((unsigned)(io) & 7u))
#define CFG_IO_PORT(io) ((int)((unsigned)(io) >> 3))

#define CFG_PIN_VCOM_CTRL CFG_IO_BIT(EPD_TPS_IO_VCOM_CTRL)
#define CFG_PIN_PWRUP CFG_IO_BIT(EPD_TPS_IO_PWRUP)
#define CFG_PIN_WAKEUP CFG_IO_BIT(EPD_TPS_IO_WAKEUP)
#define CFG_PIN_PWRGOOD CFG_IO_BIT(EPD_TPS_IO_PWR_GOOD)
#define CFG_PIN_INT CFG_IO_BIT(EPD_TPS_IO_INT)
#define CFG_PIN_MOTOR CFG_IO_BIT(EPD_IO_MOTOR)
#define CFG_PIN_PA_EN CFG_IO_BIT(EPD_IO_PA_EN)
#define CFG_PIN_CAM_SCR CFG_IO_BIT(EPD_IO_CAM_SCR_EN)
#define CFG_PIN_TP_RST CFG_IO_BIT(EPD_IO_TP_RST)
#define CFG_PIN_BT_PA_PWR CFG_IO_BIT(EPD_IO_BT_PA_PWR)
#define CFG_PIN_PWR_PULSE CFG_IO_BIT(EPD_IO_PWR_PULSE)

#define CFG_PORT_CTRL CFG_IO_PORT(EPD_TPS_IO_VCOM_CTRL)  // Port0：VCOM/PWRUP/WAKEUP/PWR_GOOD
#define CFG_PORT_INT CFG_IO_PORT(EPD_TPS_IO_INT)         // Port1：TPS_INT / TP_RST / 关机脉冲

/* Port0：TPS/Motor/PA/摄像屏电 输出；PWR_GOOD 等为输入 */
#define CFG_P0_TPS_OUT_MASK (CFG_PIN_VCOM_CTRL | CFG_PIN_PWRUP | CFG_PIN_WAKEUP)
#define CFG_P0_OUTPUT_MASK (CFG_P0_TPS_OUT_MASK | CFG_PIN_MOTOR | CFG_PIN_PA_EN | CFG_PIN_CAM_SCR)
#define CFG_P0_INPUT_MASK ((uint8_t)(~CFG_P0_OUTPUT_MASK))

/* Port1：TP_RST/P14/关机脉冲为输出；P16=RTC_INT 等为输入 */
#define CFG_P1_RAIL_MASK (CFG_PIN_TP_RST | CFG_PIN_BT_PA_PWR)
#define CFG_P1_OUTPUT_MASK (CFG_P1_RAIL_MASK | CFG_PIN_PWR_PULSE)
#define CFG_P1_INPUT_MASK ((uint8_t)(~CFG_P1_OUTPUT_MASK))

/* 并行数据 / 控制：板级 config.h */
#define D0 EPD_PIN_D0
#define D1 EPD_PIN_D1
#define D2 EPD_PIN_D2
#define D3 EPD_PIN_D3
#define D4 EPD_PIN_D4
#define D5 EPD_PIN_D5
#define D6 EPD_PIN_D6
#define D7 EPD_PIN_D7

#define CKH EPD_PIN_XCL
#define LEH EPD_PIN_XLE
#define EPD_OE EPD_PIN_XOE
#define STH EPD_PIN_XSTL
#define STV EPD_PIN_SPV
#define EPD_MODE EPD_PIN_MODE
#define EPD_BORDER EPD_PIN_BORDER
#define CKV EPD_PIN_CKV

static int vcom = EPD_VCOM_MV;
static i2c_port_t s_ioexp_port = EPDIY_I2C_PORT;
static bool interrupt_done = false;
static SemaphoreHandle_t s_ioexp_irq_sem = NULL;
static TaskHandle_t s_gpio2_irq_task = NULL;

static void IRAM_ATTR interrupt_handler(void* arg) {
    (void)arg;
    interrupt_done = true;
    BaseType_t hp = pdFALSE;
    if (s_ioexp_irq_sem != NULL) {
        xSemaphoreGiveFromISR(s_ioexp_irq_sem, &hp);
    }
    if (s_gpio2_irq_task != NULL) {
        vTaskNotifyGiveFromISR(s_gpio2_irq_task, &hp);
    }
    if (hp == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

static lcd_bus_config_t lcd_config = {
    .clock = CKH,
    .ckv = CKV,
    .leh = LEH,
    .start_pulse = STH,
    .stv = STV,
    .data[0] = D0,
    .data[1] = D1,
    .data[2] = D2,
    .data[3] = D3,
    .data[4] = D4,
    .data[5] = D5,
    .data[6] = D6,
    .data[7] = D7,
    .data[8] = D7,
    .data[9] = D7,
    .data[10] = D7,
    .data[11] = D7,
    .data[12] = D7,
    .data[13] = D7,
    .data[14] = D7,
    .data[15] = D7,
};

static bool s_ioexp_ok = false;
static StaticSemaphore_t s_shared_reset_storage;
static SemaphoreHandle_t s_shared_reset_mu;
static portMUX_TYPE s_shared_reset_init = portMUX_INITIALIZER_UNLOCKED;

static SemaphoreHandle_t shared_reset_mutex(void) {
    portENTER_CRITICAL(&s_shared_reset_init);
    if (s_shared_reset_mu == NULL) {
        s_shared_reset_mu = xSemaphoreCreateMutexStatic(&s_shared_reset_storage);
    }
    portEXIT_CRITICAL(&s_shared_reset_init);
    return s_shared_reset_mu;
}

esp_err_t epd_board_adapter_camera_acquire(uint32_t timeout_ms) {
    SemaphoreHandle_t mu = shared_reset_mutex();
    if (xSemaphoreTake(mu, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        ESP_LOGE("DvpCameraPower", "camera power: shared P12 reset lock timeout (%u ms)", (unsigned)timeout_ms);
        return ESP_ERR_TIMEOUT;
    }
    uint8_t p0 = 0, p1 = 0;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (s_ioexp_ok) {
        err = pca9555_read_input_ex(I2C_NUM_1, 0, &p0);
        if (err != ESP_OK) {
            ESP_LOGE("DvpCameraPower", "camera power: TCA @0x%02x Port0 read failed: %s (0x%x)", pca9555_get_addr(),
                     esp_err_to_name(err), (unsigned)err);
        } else {
            ESP_LOGI("DvpCameraPower", "camera power: TCA @0x%02x P0=0x%02x P5(CAM/SCR_EN)=%u", pca9555_get_addr(), p0,
                     (unsigned)((p0 & CFG_PIN_CAM_SCR) != 0));
            err = pca9555_read_input_ex(I2C_NUM_1, 1, &p1);
            if (err != ESP_OK) {
                ESP_LOGE("DvpCameraPower", "camera reset: TCA Port1 read failed: %s (0x%x)", esp_err_to_name(err),
                         (unsigned)err);
            } else {
                ESP_LOGI("DvpCameraPower", "camera reset: P1=0x%02x P12(shared RST)=%u; no reset pulse", p1,
                         (unsigned)((p1 & CFG_PIN_TP_RST) != 0));
            }
        }
        if (err == ESP_OK && (!(p0 & CFG_PIN_CAM_SCR) || !(p1 & CFG_PIN_TP_RST))) {
            ESP_LOGE("DvpCameraPower", "camera power/reset: P5 or P12 is LOW; shared outputs left unchanged");
            err = ESP_ERR_INVALID_STATE;
        }
    } else {
        ESP_LOGE("DvpCameraPower", "camera power: TCA expander is not ready");
    }
    if (err != ESP_OK) {
        xSemaphoreGive(mu);
    }
    return err;
}

void epd_board_adapter_camera_release(void) {
    xSemaphoreGive(shared_reset_mutex());
}
static bool s_tps_ok = false;
static bool s_tps_verified = false;
static bool s_poweron_pending = false;
static int64_t s_poweron_deadline_us = 0;
static bool s_lcd_bus_held = false;  // 入睡已拆 LCD 并置低总线脚
typedef struct {
    uint8_t desired;    // 各功能请求合并后的输出锁存值
    uint8_t confirmed;  // 最近一次成功写入的输出锁存值
    bool valid;         // 失败或重新配置后，硬件输出状态不再视为已确认
} ioexp_output_t;

static ioexp_output_t s_outputs[2] = {
    [CFG_PORT_CTRL] = {.desired = CFG_PIN_CAM_SCR},
    [CFG_PORT_INT] = {.desired = CFG_PIN_TP_RST | CFG_PIN_BT_PA_PWR},
};
static bool s_bt_reset_active;               // 复位期间强制 PA 与 P14 低，不阻塞其他输出更新
static bool s_bt_reset_motor_on;             // 复位放电期间强制马达持续置高，屏蔽普通震动 PWM
static StaticSemaphore_t s_output_mu_storage;
static SemaphoreHandle_t s_output_mu;
static portMUX_TYPE s_output_mu_init = portMUX_INITIALIZER_UNLOCKED;

static void output_lock(void) {
    portENTER_CRITICAL(&s_output_mu_init);
    if (s_output_mu == NULL) {
        s_output_mu = xSemaphoreCreateMutexStatic(&s_output_mu_storage);
    }
    portEXIT_CRITICAL(&s_output_mu_init);
    // 锁次序固定为 shared_reset（需要时）→ output → I2C；不跨硬件等待持有 output。
    xSemaphoreTake(s_output_mu, portMAX_DELAY);
}

static void output_unlock(void) {
    xSemaphoreGive(s_output_mu);
}

static esp_err_t output_write_locked(int port) {
    ioexp_output_t* output = &s_outputs[port];
    uint8_t value = output->desired;
    if (s_bt_reset_active) {
        value &= (uint8_t)~(port == CFG_PORT_CTRL ? CFG_PIN_PA_EN : CFG_PIN_BT_PA_PWR);
        if (port == CFG_PORT_CTRL) {
            value &= (uint8_t)~CFG_PIN_MOTOR;
            if (s_bt_reset_motor_on) {
                value |= CFG_PIN_MOTOR;
            }
        }
    }
    if (output->valid && output->confirmed == value) {
        return ESP_OK;
    }
    const esp_err_t err = pca9555_set_value(s_ioexp_port, value, port);
    output->valid = err == ESP_OK;
    if (err == ESP_OK) {
        output->confirmed = value;
    }
    return err;
}

static esp_err_t output_update(int port, uint8_t mask, uint8_t value) {
    output_lock();
    s_outputs[port].desired = (s_outputs[port].desired & (uint8_t)~mask) | (value & mask);
    esp_err_t err = s_ioexp_ok ? output_write_locked(port) : ESP_ERR_INVALID_STATE;
    if (err == ESP_OK && s_bt_reset_active && port == CFG_PORT_CTRL && (mask & value & CFG_PIN_PA_EN)) {
        err = ESP_ERR_INVALID_STATE;
    }
    output_unlock();
    return err;
}

bool epd_board_adapter_tps_ok(void) {
    return s_tps_ok;
}

bool epd_board_adapter_ioexp_ok(void) {
    return s_ioexp_ok;
}

esp_err_t epd_board_adapter_motor_set(bool on) {
    return output_update(CFG_PORT_CTRL, CFG_PIN_MOTOR, on ? CFG_PIN_MOTOR : 0);
}

esp_err_t epd_board_adapter_pa_set(bool on) {
    return output_update(CFG_PORT_CTRL, CFG_PIN_PA_EN, on ? CFG_PIN_PA_EN : 0);
}

esp_err_t epd_board_adapter_bt_power_reset(void) {
    output_lock();
    if (!s_ioexp_ok || s_bt_reset_active) {
        output_unlock();
        return ESP_ERR_INVALID_STATE;
    }
    s_bt_reset_active = true;
    s_bt_reset_motor_on = false;
    s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~(CFG_PIN_PA_EN | CFG_PIN_MOTOR);
    const esp_err_t pa_err = output_write_locked(CFG_PORT_CTRL);
    if (pa_err != ESP_OK) {
        s_bt_reset_active = false;
        output_unlock();
        return pa_err;
    }
    const esp_err_t low_err = output_write_locked(CFG_PORT_INT);
    esp_err_t motor_on_err = ESP_OK;
    esp_err_t motor_off_err = ESP_OK;
    if (low_err == ESP_OK) {
        s_bt_reset_motor_on = true;
        motor_on_err = output_write_locked(CFG_PORT_CTRL);
    }
    output_unlock();
    if (low_err == ESP_OK) {
        ESP_LOGI(TAG, "BT reset: P14 low, motor pulse %u ms, power wait %lu ms",
                 (unsigned)POWER_DISCHARGE_MOTOR_PULSE_MS, (unsigned long)POWER_BT_RESET_LOW_MS);
        if (motor_on_err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(POWER_DISCHARGE_MOTOR_PULSE_MS));
        }
        output_lock();
        s_bt_reset_motor_on = false;
        s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~CFG_PIN_MOTOR;
        motor_off_err = output_write_locked(CFG_PORT_CTRL);
        output_unlock();
        const uint32_t pulse_ms = motor_on_err == ESP_OK ? POWER_DISCHARGE_MOTOR_PULSE_MS : 0;
        if (POWER_BT_RESET_LOW_MS > pulse_ms) {
            vTaskDelay(pdMS_TO_TICKS(POWER_BT_RESET_LOW_MS - pulse_ms));
        }
    }
    // 即使拉低失败也尝试恢复电源，并保持共享端口其他位。
    output_lock();
    s_bt_reset_motor_on = false;
    s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~(CFG_PIN_PA_EN | CFG_PIN_MOTOR);
    const esp_err_t off_err = output_write_locked(CFG_PORT_CTRL);
    s_bt_reset_active = false;
    const esp_err_t high_err = output_write_locked(CFG_PORT_INT);
    const bool rail_on = (s_outputs[CFG_PORT_INT].desired & CFG_PIN_BT_PA_PWR) != 0;
    output_unlock();
    if (high_err != ESP_OK) {
        return high_err;
    }
    if (off_err != ESP_OK) {
        return off_err;
    }
    if (!rail_on) {
        return ESP_ERR_INVALID_STATE;
    }
    if (low_err != ESP_OK) {
        return low_err;
    }
    if (motor_on_err != ESP_OK) {
        return motor_on_err;
    }
    if (motor_off_err != ESP_OK) {
        return motor_off_err;
    }
    ESP_LOGI(TAG, "BT reset: P14 high");
    return ESP_OK;
}

void epd_board_adapter_ana_sw_set(bool high) {
    static bool s_gpio_ready = false;
    if (!s_gpio_ready) {
        gpio_reset_pin(ANA_SW_GPIO);
        gpio_set_direction(ANA_SW_GPIO, GPIO_MODE_OUTPUT);
        s_gpio_ready = true;
    }
    gpio_set_level(ANA_SW_GPIO, high ? 1 : 0);
}

esp_err_t epd_board_adapter_sleep_cut_rails(void) {
    output_lock();
    s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~CFG_PIN_CAM_SCR;
    s_outputs[CFG_PORT_INT].desired &= (uint8_t)~CFG_PIN_BT_PA_PWR;
    esp_err_t err = s_ioexp_ok ? output_write_locked(CFG_PORT_CTRL) : ESP_ERR_INVALID_STATE;
    if (err == ESP_OK) {
        err = output_write_locked(CFG_PORT_INT);
    }
    output_unlock();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "sleep cut P5 + P14");
    }
    return err;
}

esp_err_t epd_board_adapter_sleep_restore_rails(void) {
    // Allow ESP32-S31 LDO/PMU to stabilize after light-sleep wake before switching external loads,
    // and stagger P14 (VOUT: SD/peripherals) and P5 (display rail) so simultaneous capacitor inrush
    // after long sleep cannot trigger ESP_RST_PWR_GLITCH.
    vTaskDelay(pdMS_TO_TICKS(15));
    output_lock();
    if (s_bt_reset_active) {
        output_unlock();
        return ESP_ERR_INVALID_STATE;
    }
    s_outputs[CFG_PORT_INT].desired |= CFG_PIN_BT_PA_PWR;
    esp_err_t err_p14 = s_ioexp_ok ? output_write_locked(CFG_PORT_INT) : ESP_ERR_INVALID_STATE;
    output_unlock();

    if (err_p14 == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(35));
    }

    output_lock();
    if (s_bt_reset_active) {
        output_unlock();
        return ESP_ERR_INVALID_STATE;
    }
    s_outputs[CFG_PORT_CTRL].desired |= CFG_PIN_CAM_SCR;
    esp_err_t err_p5 = s_ioexp_ok ? output_write_locked(CFG_PORT_CTRL) : ESP_ERR_INVALID_STATE;
    output_unlock();

    esp_err_t err = err_p14 != ESP_OK ? err_p14 : err_p5;
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(POWER_RAIL_SETTLE_MS));
        ESP_LOGI(TAG, "sleep restore P14 -> 35ms -> P5");
    }
    return err;
}

bool epd_board_adapter_ioexp_get_level(int io) {
    static uint8_t s_last[2] = {0xFF, 0xFF};  // 读失败保持；默认当高
    if (!s_ioexp_ok || io < 0 || io > 15) {
        return true;
    }
    const int port = CFG_IO_PORT(io);
    uint8_t v = s_last[port];
    if (pca9555_read_input_ex(s_ioexp_port, port, &v) == ESP_OK) {
        s_last[port] = v;
    }
    return (s_last[port] & CFG_IO_BIT(io)) != 0;
}

bool epd_board_adapter_ioexp_read_port(int port, uint8_t* out) {
    if (!s_ioexp_ok || out == NULL || port < 0 || port > 1) {
        return false;
    }
    return pca9555_read_input_ex(s_ioexp_port, port, out) == ESP_OK;
}

bool epd_board_adapter_ioexp_irq_wait(uint32_t timeout_ms) {
    if (s_ioexp_irq_sem == NULL) {
        vTaskDelay(pdMS_TO_TICKS(timeout_ms == 0 ? 1 : timeout_ms));
        return false;
    }
    return xSemaphoreTake(s_ioexp_irq_sem, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void epd_board_adapter_gpio2_irq_subscribe(TaskHandle_t task) {
    s_gpio2_irq_task = task;
}

esp_err_t epd_board_adapter_tps_enter_sleep(void) {
    s_tps_ok = false;
    s_poweron_pending = false;
    s_tps_verified = false;
    if (!s_ioexp_ok) {
        return ESP_ERR_INVALID_STATE;
    }
    // tip 的 poweroff 往往已把三脚拉低；SLEEP 过渡期勿再打 I2C，只补等待
    output_lock();
    const ioexp_output_t* p0 = &s_outputs[CFG_PORT_CTRL];
    const bool already = p0->valid && ((p0->confirmed | p0->desired) & CFG_P0_TPS_OUT_MASK) == 0;
    output_unlock();
    if (!already) {
        // 手册 8.4：PWRUP/VCOM↓ → WAKEUP↓ → 等 ≥100ms
        esp_err_t err = output_update(CFG_PORT_CTRL, CFG_PIN_VCOM_CTRL | CFG_PIN_PWRUP, 0);
        if (err != ESP_OK) {
            return err;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
        err = output_update(CFG_PORT_CTRL, CFG_PIN_WAKEUP, 0);
        if (err != ESP_OK) {
            return err;
        }
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_LOGI(TAG, "TPS SLEEP ready (already=%d)", already ? 1 : 0);
    return ESP_OK;
}

static const gpio_num_t k_epd_bus_pins[] = {
    D0, D1, D2, D3, D4, D5, D6, D7, CKH, LEH, EPD_OE, STH, STV, CKV, EPD_MODE, EPD_BORDER,
};

static void epd_ctrl_gpios_out_low(void) {
    gpio_reset_pin(EPD_OE);
    gpio_set_direction(EPD_OE, GPIO_MODE_OUTPUT);
    gpio_set_level(EPD_OE, 0);
    gpio_reset_pin(EPD_MODE);
    gpio_set_direction(EPD_MODE, GPIO_MODE_OUTPUT);
    gpio_set_level(EPD_MODE, 0);
    gpio_reset_pin(EPD_BORDER);
    gpio_set_direction(EPD_BORDER, GPIO_MODE_OUTPUT);
    gpio_set_level(EPD_BORDER, 0);
}

static void epd_lcd_reinit(void) {
    const EpdDisplay_t* display = epd_get_display();
    LcdEpdConfig_t config = {
        .pixel_clock = display->bus_speed * 1000 * 1000,
        .ckv_high_time = 60,
        .line_front_porch = 4,
        .le_high_time = 9,
        .bus_width = display->bus_width,
        .bus = lcd_config,
        .dummy_clocks_after_data = 10,  // E0470A14-AF section 6.3.1.
        .white_border_pixels = DISPLAY_WHITE_BORDER_PIXELS,
    };
    epd_lcd_init(&config, display->width, display->height);
}

void epd_board_adapter_bus_hold_low(void) {
    for (size_t i = 0; i < sizeof(k_epd_bus_pins) / sizeof(k_epd_bus_pins[0]); ++i) {
        gpio_hold_dis(k_epd_bus_pins[i]);
    }
    if (!s_lcd_bus_held) {
        epd_lcd_deinit();
        s_lcd_bus_held = true;
    }
    for (size_t i = 0; i < sizeof(k_epd_bus_pins) / sizeof(k_epd_bus_pins[0]); ++i) {
        const gpio_num_t pin = k_epd_bus_pins[i];
        gpio_reset_pin(pin);
        gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        gpio_set_pull_mode(pin, GPIO_FLOATING);
        gpio_set_level(pin, 0);
    }
    ESP_LOGI(TAG, "EPD bus pins held low D0..D7/XCL/XLE/XOE/XSTL/SPV/CKV/MODE/BORDER");
}

void epd_board_adapter_bus_latch_for_sleep(void) {
    for (size_t i = 0; i < sizeof(k_epd_bus_pins) / sizeof(k_epd_bus_pins[0]); ++i) {
        esp_err_t err = gpio_hold_en(k_epd_bus_pins[i]);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "gpio_hold_en(%d): %s", (int)k_epd_bus_pins[i], esp_err_to_name(err));
        }
    }
    ESP_LOGI(TAG, "EPD bus pins latched for sleep");
}

void epd_board_adapter_bus_restore(void) {
    if (!s_lcd_bus_held) {
        return;
    }
    for (size_t i = 0; i < sizeof(k_epd_bus_pins) / sizeof(k_epd_bus_pins[0]); ++i) {
        gpio_hold_dis(k_epd_bus_pins[i]);
    }
    epd_ctrl_gpios_out_low();
    epd_lcd_reinit();
    s_lcd_bus_held = false;
    ESP_LOGI(TAG, "EPD bus restored after sleep");
}

void epd_board_adapter_boot_release_holds(void) {
    static bool peripherals_cleared = false;  // app_main 与显示初始化均可调用，外设残留只清理一次
    if (!peripherals_cleared) {
        // S31 软件复位不复位外设；注册 GPIO 服务前先清除上次运行的中断与握手 DMA。
        const gpio_num_t irq_pins[] = {NT26_SRDY_PIN, CFG_INTR, TOUCH_INT_PIN, BOOT_BUTTON_GPIO};
        uint64_t retained = 0;
        for (size_t i = 0; i < sizeof(irq_pins) / sizeof(irq_pins[0]); ++i) {
            const gpio_num_t pin = irq_pins[i];
            if (GPIO.pin[pin].int_ena != 0) {
                retained |= 1ULL << pin;
            }
            ESP_ERROR_CHECK(gpio_intr_disable(pin));
            ESP_ERROR_CHECK(gpio_wakeup_disable(pin));
            ESP_ERROR_CHECK(gpio_set_intr_type(pin, GPIO_INTR_DISABLE));
            if (pin < 32) {
                gpio_ll_clear_intr_status(&GPIO, 1U << pin);
            } else
                gpio_ll_clear_intr_status_high(&GPIO, 1U << (pin - 32));
        }
        PERIPH_RCC_ATOMIC() {
            for (int i = 0; i < UHCI_LL_NUM; ++i) {
                uhci_ll_enable_bus_clock(i, true);
                uhci_ll_reset_register(i);
                uhci_ll_enable_bus_clock(i, false);
            }
        }
        if (retained != 0) {
            ESP_LOGW(TAG, "boot: cleared retained GPIO interrupt mask=0x%llx", (unsigned long long)retained);
        }
        peripherals_cleared = true;
    }
    // 深睡 gpio_hold 跨 CPU 复位仍有效；不解则并行脚锁死为低，TPS 升压易失败
    for (size_t i = 0; i < sizeof(k_epd_bus_pins) / sizeof(k_epd_bus_pins[0]); ++i) {
        gpio_hold_dis(k_epd_bus_pins[i]);
    }
    SdmmcStorage_ReleaseHold();
    gpio_hold_dis(CFG_SDA);
    gpio_hold_dis(CFG_SCL);
    gpio_hold_dis(FL_COOL_PIN);
    gpio_hold_dis(FL_WARM_PIN);
    s_lcd_bus_held = false;
    ESP_LOGI(TAG, "boot: released EPD/SD/I2C/FL gpio holds");
}

esp_err_t epd_board_adapter_ioexp_mask_for_sleep(void) {
    if (!s_ioexp_ok) {
        return ESP_ERR_INVALID_STATE;
    }
    // Port0：TPS 三位与 PWR_GOOD 输出低；Motor/PA/P5 保持当前锁存
    output_lock();
    s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~CFG_P0_TPS_OUT_MASK;
    esp_err_t err = output_write_locked(CFG_PORT_CTRL);
    if (err == ESP_OK) {
        err = pca9555_set_config(s_ioexp_port, 0x00, CFG_PORT_CTRL);
    }

    // Port1：P12/P14 锁存保留；音量/电源脚驱空闲高（勿驱低，醒后改输入会假出按下→松开）；P13 低
    const uint8_t rail = (uint8_t)(s_outputs[CFG_PORT_INT].desired & CFG_P1_RAIL_MASK);
    const uint8_t keys_idle =
        (uint8_t)(CFG_IO_BIT(EPD_IO_VOL_UP) | CFG_IO_BIT(EPD_IO_VOL_DOWN) | CFG_IO_BIT(EPD_IO_POWER));
    if (err == ESP_OK) {
        s_outputs[CFG_PORT_INT].desired = (uint8_t)((rail | keys_idle) & (uint8_t)~CFG_PIN_PWR_PULSE);
        err = output_write_locked(CFG_PORT_INT);
        if (err == ESP_OK) {
            err = pca9555_set_config(s_ioexp_port, 0x00, CFG_PORT_INT);
        }
    }
    output_unlock();
    if (err != ESP_OK) {
        return err;
    }

    uint8_t p0 = 0;
    uint8_t p1 = 0;
    err = pca9555_read_input_ex(s_ioexp_port, CFG_PORT_CTRL, &p0);
    if (err == ESP_OK) {
        err = pca9555_read_input_ex(s_ioexp_port, CFG_PORT_INT, &p1);
    }
    if (err != ESP_OK) {
        return err;
    }
    ESP_LOGI(TAG, "sleep mask all-out TPS=low keys=idle-high INT_GPIO=%d P0=0x%02X P1=0x%02X", gpio_get_level(CFG_INTR),
             p0, p1);
    return ESP_OK;
}

bool epd_board_adapter_ioexp_enable_key_wake_pins(uint8_t input_mask) {
    if (!s_ioexp_ok) {
        return false;
    }
    // 切换输入后重新采样，清除方向切换留下的 INT，再由调用方检查共享线。
    if (pca9555_set_config(s_ioexp_port, input_mask, CFG_PORT_INT) != ESP_OK) {
        ESP_LOGW(TAG, "enable wake inputs failed");
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t p1 = 0xFF;
    if (pca9555_read_input_ex(s_ioexp_port, CFG_PORT_INT, &p1) != ESP_OK) {
        return false;
    }
    return (p1 & input_mask) == input_mask;
}

esp_err_t epd_board_adapter_ioexp_restore_keys(void) {
    if (!s_ioexp_ok) {
        return ESP_ERR_INVALID_STATE;
    }
    output_lock();
    esp_err_t err = output_write_locked(CFG_PORT_CTRL);
    if (err == ESP_OK) {
        err = pca9555_set_config(s_ioexp_port, CFG_P0_INPUT_MASK, CFG_PORT_CTRL);
    }

    // 保留 P12/P14 锁存；清关机脉冲；按键脚改回输入（P16 仍为 RTC_INT 输入）
    if (err == ESP_OK) {
        s_outputs[CFG_PORT_INT].desired &= CFG_P1_RAIL_MASK;
        err = output_write_locked(CFG_PORT_INT);
        if (err == ESP_OK) {
            err = pca9555_set_config(s_ioexp_port, CFG_P1_INPUT_MASK, CFG_PORT_INT);
        }
    }
    output_unlock();
    if (err != ESP_OK) {
        return err;
    }

    uint8_t p0 = 0;
    uint8_t p1 = 0;
    err = pca9555_read_input_ex(s_ioexp_port, CFG_PORT_CTRL, &p0);
    if (err == ESP_OK) {
        err = pca9555_read_input_ex(s_ioexp_port, CFG_PORT_INT, &p1);
    }
    if (err != ESP_OK) {
        return err;
    }
    ESP_LOGI(TAG, "keys restore P0=0x%02X P1=0x%02X INT_GPIO=%d", p0, p1, gpio_get_level(CFG_INTR));
    return ESP_OK;
}

static void p1_pwr_pulse_set(bool high) {
    output_update(CFG_PORT_INT, CFG_PIN_PWR_PULSE, high ? CFG_PIN_PWR_PULSE : 0);
}

void epd_board_adapter_pwr_key_pulse_train(void) {
    if (!s_ioexp_ok) {
        ESP_LOGW(TAG, "pwr pulse skipped (no TCA)");
        return;
    }
    ESP_LOGI(TAG, "pwr pulse train P1%d(io=%d) x%d interval=%dms", EPD_IO_PWR_PULSE & 7, EPD_IO_PWR_PULSE,
             PWR_PULSE_COUNT, PWR_PULSE_INTERVAL_MS);
    for (int i = 0; i < PWR_PULSE_COUNT; ++i) {
        p1_pwr_pulse_set(true);
        vTaskDelay(pdMS_TO_TICKS(PWR_PULSE_INTERVAL_MS));
        p1_pwr_pulse_set(false);
        vTaskDelay(pdMS_TO_TICKS(PWR_PULSE_INTERVAL_MS));
    }
}

static int64_t s_tp_ready_at_us = 0;

void epd_board_adapter_tp_reset_async(void) {
    if (!s_ioexp_ok) {
        ESP_LOGW(TAG, "TP RST skipped (no TCA)");
        s_tp_ready_at_us = esp_timer_get_time() + 300000;
        return;
    }
    SemaphoreHandle_t mu = shared_reset_mutex();
    xSemaphoreTake(mu, portMAX_DELAY);
    const esp_err_t low_err = output_update(CFG_PORT_INT, CFG_PIN_TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));  // Trst >= 5ms
    const esp_err_t high_err = output_update(CFG_PORT_INT, CFG_PIN_TP_RST, CFG_PIN_TP_RST);
    s_tp_ready_at_us = esp_timer_get_time() + 300000;  // Trsi >= 300ms overlapped with SD/book boot
    xSemaphoreGive(mu);
    if (low_err == ESP_OK && high_err == ESP_OK) {
        ESP_LOGI(TAG, "TP RST async pulse on TCA P1%d (io=%d)", EPD_IO_TP_RST & 7, EPD_IO_TP_RST);
    }
}

int64_t epd_board_adapter_tp_ready_at_us(void) {
    return s_tp_ready_at_us;
}

void epd_board_adapter_tp_reset(void) {
    epd_board_adapter_tp_reset_async();
    const int64_t rem = s_tp_ready_at_us - esp_timer_get_time();
    if (rem > 0) {
        vTaskDelay(pdMS_TO_TICKS((rem + 999) / 1000));
    }
}

static esp_err_t i2c_probe_addr(i2c_port_t port, uint8_t addr_7bit) {
    if (!shared_i2c_bus_lock(50)) {
        return ESP_ERR_TIMEOUT;
    }
    const esp_err_t ret = shared_i2c_bus_probe_locked(port, addr_7bit, 50);
    shared_i2c_bus_unlock();
    return ret;
}

static void i2c_scan_log(i2c_port_t port) {
    // 只 probe：对每个 ACK 地址盲读 0x08/0x0F 会拖死 BQ27220 并触发 clear bus error
    ESP_LOGI(TAG, "I2C scan SDA=%d SCL=%d (probe only):", (int)CFG_SDA, (int)CFG_SCL);
    for (uint8_t addr = 0x08; addr < 0x78; ++addr) {
        if (i2c_probe_addr(port, addr) != ESP_OK) {
            continue;
        }
        ESP_LOGI(TAG, "  found 0x%02X", addr);
    }
}

/** @return true 找到并配置好扩展器 */
static bool probe_and_init_ioexp(i2c_port_t port) {
    static const uint8_t k_candidates[] = {0x20, 0x24, 0x21, 0x22, 0x23, 0x25, 0x26, 0x27};
    for (size_t i = 0; i < sizeof(k_candidates); ++i) {
        uint8_t addr = k_candidates[i];
        if (i2c_probe_addr(port, addr) != ESP_OK) {
            continue;
        }
        pca9555_set_addr(addr);
        ESP_LOGI(TAG, "TCA/PCA9555 ACK at 0x%02X", addr);

        /* Port0：VCOM/PWRUP/WAKEUP/Motor/PA/P05 输出，其余输入（含 PWR_GOOD） */
        if (pca9555_set_config(port, CFG_P0_INPUT_MASK, CFG_PORT_CTRL) != ESP_OK) {
            ESP_LOGW(TAG, "set_config port0 fail at 0x%02X", addr);
            continue;
        }
        output_lock();
        s_outputs[CFG_PORT_CTRL].desired = CFG_PIN_CAM_SCR;
        s_outputs[CFG_PORT_CTRL].valid = false;
        if (output_write_locked(CFG_PORT_CTRL) != ESP_OK) {
            output_unlock();
            continue;
        }
        output_unlock();
        vTaskDelay(pdMS_TO_TICKS(30));
        output_lock();
        /* Port1：P12/P14 输出拉高、关机脉冲默认低；P16=RTC_INT 输入 */
        s_outputs[CFG_PORT_INT].desired = CFG_PIN_TP_RST | CFG_PIN_BT_PA_PWR;
        s_outputs[CFG_PORT_INT].valid = false;
        if (output_write_locked(CFG_PORT_INT) != ESP_OK) {
            output_unlock();
            continue;
        }
        if (pca9555_set_config(port, CFG_P1_INPUT_MASK, CFG_PORT_INT) != ESP_OK) {
            output_unlock();
            continue;
        }
        output_unlock();
        ESP_LOGI(TAG, "TPS↔TCA: VCOM=P%d PWRUP=P%d WAKE=P%d PG=P%d | P5/P12/P14 out P16=RTC_IN | P0=0x%02X",
                 EPD_TPS_IO_VCOM_CTRL, EPD_TPS_IO_PWRUP, EPD_TPS_IO_WAKEUP, EPD_TPS_IO_PWR_GOOD, CFG_P0_OUTPUT_MASK);
        return true;
    }
    return false;
}

static void epd_board_init(uint32_t epd_row_width) {
    (void)epd_row_width;
    epd_board_adapter_boot_release_holds();

    esp_err_t err = shared_i2c_bus_init(CFG_SDA, CFG_SCL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "new I2C1 init: %s", esp_err_to_name(err));
        return;
    }

    s_ioexp_ok = probe_and_init_ioexp(s_ioexp_port);
    // 深睡曾关 P14(VOUT)：TCA 锁存仍低，上面已拉高；等轨稳定再启 TPS
    if (s_ioexp_ok) {
        vTaskDelay(pdMS_TO_TICKS(POWER_RAIL_SETTLE_MS));
    }
    epd_board_adapter_ana_sw_set(true);  // GPIO36 默认高（非虚拟 U 盘）
    (void)i2c_scan_log;                  // Skip 112-addr 100kHz boot scan (~200-250ms faster wake)
    if (!s_ioexp_ok) {
        ESP_LOGE(TAG, "TCA9555 not found; continue (panel power unavailable)");
    }

    gpio_reset_pin(CFG_INTR);
    gpio_set_direction(CFG_INTR, GPIO_MODE_INPUT);
    gpio_pullup_en(CFG_INTR);
    gpio_pulldown_dis(CFG_INTR);
    gpio_set_intr_type(CFG_INTR, GPIO_INTR_NEGEDGE);
    if (s_ioexp_irq_sem == NULL) {
        s_ioexp_irq_sem = xSemaphoreCreateBinary();
    }
    esp_err_t isr = gpio_install_isr_service(ESP_INTR_FLAG_EDGE);
    if (isr != ESP_OK && isr != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "gpio_install_isr_service: %s", esp_err_to_name(isr));
    } else {
        err = gpio_isr_handler_add(CFG_INTR, interrupt_handler, (void*)CFG_INTR);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "gpio_isr_handler_add: %s", esp_err_to_name(err));
        }
    }
    // 读口清 TCA INT，避免上电残留一直拉低
    if (s_ioexp_ok) {
        pca9555_read_input(s_ioexp_port, CFG_PORT_CTRL);
        pca9555_read_input(s_ioexp_port, CFG_PORT_INT);
    }

    epd_ctrl_gpios_out_low();
    epd_lcd_reinit();
    s_lcd_bus_held = false;
    ESP_LOGI(TAG, "init ok %dx%d bus=%d pclk=%dMHz I2C SDA=%d SCL=%d ioexp=%s addr=0x%02X", epd_get_display()->width,
             epd_get_display()->height, epd_get_display()->bus_width, epd_get_display()->bus_speed, CFG_SDA, CFG_SCL,
             s_ioexp_ok ? "ok" : "FAIL", pca9555_get_addr());
}

static void epd_board_deinit(void) {
    gpio_set_level(EPD_OE, 0);
    gpio_set_level(EPD_MODE, 0);
    gpio_set_direction(EPD_OE, GPIO_MODE_INPUT);
    gpio_set_direction(EPD_MODE, GPIO_MODE_INPUT);

    epd_lcd_deinit();

    if (s_ioexp_ok) {
        output_lock();
        s_outputs[CFG_PORT_CTRL].desired &= (uint8_t)~CFG_PIN_MOTOR;
        pca9555_set_config(s_ioexp_port, 0xFF, CFG_PORT_CTRL);
        pca9555_set_config(s_ioexp_port, 0xFF, CFG_PORT_INT);
        s_outputs[CFG_PORT_CTRL].valid = false;
        s_outputs[CFG_PORT_INT].valid = false;
        s_ioexp_ok = false;
        output_unlock();

        int tries = 0;
        while ((pca9555_read_input(s_ioexp_port, CFG_PORT_CTRL) & CFG_PIN_PWRGOOD) != 0) {
            if (tries >= 50) {
                ESP_LOGE(TAG, "TPS65185 shutdown timeout");
                break;
            }
            tries++;
            vTaskDelay(1);
        }

        vTaskDelay(50);
        pca9555_read_input(s_ioexp_port, CFG_PORT_CTRL);
        pca9555_read_input(s_ioexp_port, CFG_PORT_INT);
    }
    const esp_err_t i2c_err = shared_i2c_bus_deinit();
    if (i2c_err != ESP_OK) {
        ESP_LOGW(TAG, "new I2C1 deinit: %s", esp_err_to_name(i2c_err));
    }
    gpio_isr_handler_remove(CFG_INTR);
}

static esp_err_t set_ctrl_with_tps(epd_ctrl_state_t* state, const epd_ctrl_state_t* mask, uint8_t tps_mask,
                                   uint8_t tps_value) {
    if (mask->ep_output_enable) {
        gpio_set_level(EPD_OE, state->ep_output_enable ? 1 : 0);
    }
    if (mask->ep_mode) {
        gpio_set_level(EPD_MODE, state->ep_mode ? 1 : 0);
    }
    if (mask->ep_stv) {
        gpio_set_level(STV, state->ep_stv ? 1 : 0);
    }

    if (!s_ioexp_ok) {
        return ESP_ERR_INVALID_STATE;
    }
    if (tps_mask || mask->ep_output_enable || mask->ep_mode || mask->ep_stv) {
        return output_update(CFG_PORT_CTRL, tps_mask, tps_value);
    }
    return ESP_OK;
}

static void epd_board_set_ctrl(epd_ctrl_state_t* state, const epd_ctrl_state_t* const mask) {
    set_ctrl_with_tps(state, mask, 0, 0);
}

/**
 * @brief 上电阶段 1：PWRUP 低 + WAKEUP 高进 STANDBY → 写 UPSEQ0/UPSEQ1 → 拉高 PWRUP/VCOM_CTRL 启动硬件升压。
 *        verify_probe=false 且已通过开机校验时跳过重复 probe/REVID I2C，节省 ~2-4ms。
 */
static bool epd_board_poweron_phase1(epd_ctrl_state_t* state, bool verify_probe) {
    s_tps_ok = false;
    s_poweron_pending = false;
    if (!s_ioexp_ok) {
        ESP_LOGE(TAG, "poweron skipped: no IO expander");
        return false;
    }
    epd_board_adapter_bus_restore();
    // Restore the schematic's original VBORDER bias. GPIO37 HIGH in 2.0.67
    // did not resolve the reported flashing of addressable edge pixels.
    gpio_set_level(EPD_BORDER, 0);
    epd_ctrl_state_t mask = {
        .ep_output_enable = true,
        .ep_mode = true,
        .ep_stv = true,
    };

    state->ep_output_enable = false;
    state->ep_stv = true;
    state->ep_mode = false;

    // 1) PWRUP 低 + WAKEUP 高 → STANDBY，I2C 可用
    if (set_ctrl_with_tps(state, &mask, CFG_P0_TPS_OUT_MASK, CFG_PIN_WAKEUP) != ESP_OK) {
        return false;
    }
    // 等待板级配置指定的 TPS 唤醒时间，再访问寄存器。
    esp_rom_delay_us(EPD_TPS_WAKEUP_DELAY_US);

    if (verify_probe || !s_tps_verified) {
        esp_err_t probe = tps_probe(s_ioexp_port);
        if (probe != ESP_OK) {
            ESP_LOGE(TAG, "TPS probe failed: %s", esp_err_to_name(probe));
            return false;
        }
        uint8_t revid = 0;
        esp_err_t revid_err = tps_read_register_ex(s_ioexp_port, TPS_REG_REVID, &revid);
        ESP_LOGD(TAG, "STANDBY REVID(%s)=0x%02X probe=%s", esp_err_to_name(revid_err), revid, esp_err_to_name(probe));
        if (revid_err != ESP_OK) {
            ESP_LOGE(TAG, "TPS REVID read failed");
            return false;
        }
    }

    // 2) 配置升压时序；写失败交给完整上电重试。
    esp_err_t up0 = tps_write_register(s_ioexp_port, TPS_REG_UPSEQ0, 0xE4);
    esp_err_t up1 = tps_write_register(s_ioexp_port, TPS_REG_UPSEQ1, 0x55);
    if (up0 != ESP_OK || up1 != ESP_OK) {
        ESP_LOGE(TAG, "TPS standby configuration failed (up0=%s up1=%s)", esp_err_to_name(up0), esp_err_to_name(up1));
        return false;
    }

    // 3) 配置成功后拉高 PWRUP/VCOM_CTRL（上升沿启动硬件升压序列）
    if (set_ctrl_with_tps(state, &mask, CFG_PIN_PWRUP | CFG_PIN_VCOM_CTRL, CFG_PIN_PWRUP | CFG_PIN_VCOM_CTRL) != ESP_OK) {
        return false;
    }
    return true;
}

/**
 * @brief 上电阶段 2：等待硬件 PWR_GOOD 就绪后写 ENABLE/VCOM，再使能 STH 与 XOE。
 */
static bool epd_board_poweron_phase2(epd_ctrl_state_t* state, int64_t power_good_deadline) {
    bool success = false;
    // TPS65185 8.3.1/8.3.9：保留硬件轨间延迟，所有电源轨就绪后再启用面板。
    while (esp_timer_get_time() < power_good_deadline) {
        uint8_t p0 = 0;
        const esp_err_t read_err = pca9555_read_input_ex(s_ioexp_port, CFG_PORT_CTRL, &p0);
        if (read_err != ESP_OK) {
            ESP_LOGE(TAG, "TPS power-on stage=read_power_good err=%s", esp_err_to_name(read_err));
            return false;
        }
        if (p0 & CFG_PIN_PWRGOOD) {
            success = true;
            break;
        }
        vTaskDelay(1);
    }

    if (!success) {
        uint8_t p0 = pca9555_read_input(s_ioexp_port, CFG_PORT_CTRL);
        uint8_t en = tps_read_register(s_ioexp_port, TPS_REG_ENABLE);
        uint8_t pg = tps_read_register(s_ioexp_port, TPS_REG_PG);
        uint8_t int1 = tps_read_register(s_ioexp_port, TPS_REG_INT1);
        uint8_t int2 = tps_read_register(s_ioexp_port, TPS_REG_INT2);
        ESP_LOGE(TAG,
                 "TPS PowerOn failed; p0=0x%02X ENABLE=0x%02X INT1=0x%02X INT2=0x%02X "
                 "PG=0x%02X (check VDD4.2V / L6 L7)",
                 p0, en, int1, int2, pg);
        s_tps_ok = false;
        return false;
    }

    // GPIO PWR_GOOD 就绪后再配置 ENABLE 与 VCOM。
    esp_err_t err = tps_write_register(s_ioexp_port, TPS_REG_ENABLE, 0x3F);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tps ENABLE write: %s", esp_err_to_name(err));
        s_tps_ok = false;
        return false;
    }
    const unsigned value = vcom / 10;
    err = tps_write_register(s_ioexp_port, 4, (value & 0x100) >> 8);
    if (err == ESP_OK) {
        err = tps_write_register(s_ioexp_port, 3, value & 0xff);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "TPS VCOM write: %s", esp_err_to_name(err));
        return false;
    }

    state->ep_sth = true;
    epd_ctrl_state_t sth_mask = {.ep_sth = true};
    epd_board_set_ctrl(state, &sth_mask);

    int tries = 0;
    while (!((tps_read_register(s_ioexp_port, TPS_REG_PG) & 0xFA) == 0xFA)) {
        if (tries >= 200) {
            ESP_LOGE(TAG, "TPS PG register timeout");
            s_tps_ok = false;
            return false;
        }
        tries++;
        vTaskDelay(1);
    }

    state->ep_output_enable = true;
    epd_ctrl_state_t out_mask = {.ep_output_enable = true};
    if (set_ctrl_with_tps(state, &out_mask, 0, 0) != ESP_OK) {
        return false;
    }
    s_tps_ok = true;
    s_tps_verified = true;
    ESP_LOGI(TAG, "TPS PowerOn ok vcom=%d mV", vcom);
    return true;
}

static void epd_board_poweron_once(epd_ctrl_state_t* state, bool verify_probe) {
    if (!epd_board_poweron_phase1(state, verify_probe)) {
        return;
    }
    (void)epd_board_poweron_phase2(state, esp_timer_get_time() + 200000);
}

static void epd_board_poweroff(epd_ctrl_state_t* state);

static void epd_board_poweron(epd_ctrl_state_t* state) {
    if (!s_ioexp_ok) {
        s_tps_ok = false;
        s_poweron_pending = false;
        ESP_LOGE(TAG, "poweron skipped: no IO expander");
        return;
    }
    if (s_tps_ok) {
        return;
    }
    // Initial attempt plus at most three complete power-cycle retries.
    for (int attempt = 0; attempt <= 3; ++attempt) {
        epd_board_poweron_once(state, attempt > 0 || !s_tps_verified);
        if (s_tps_ok) {
            return;
        }
        s_tps_verified = false;
        epd_board_poweroff(state);
        if (attempt < 3) {
            ESP_LOGW(TAG, "TPS power-on retry %d/3", attempt + 1);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    ESP_LOGE(TAG, "TPS power-on failed after 3 retries; restarting");
    esp_restart();
}

void epd_board_adapter_poweron_begin(void) {
    if (s_tps_ok || s_poweron_pending || !s_ioexp_ok) {
        return;
    }
    if (epd_board_poweron_phase1(epd_ctrl_state(), false)) {
        s_poweron_pending = true;
        s_poweron_deadline_us = esp_timer_get_time() + 200000;
    } else {
        s_tps_verified = false;
        epd_board_poweroff(epd_ctrl_state());
    }
}

bool epd_board_adapter_poweron_finish(void) {
    if (s_tps_ok) {
        return true;
    }
    if (s_poweron_pending) {
        s_poweron_pending = false;
        if (epd_board_poweron_phase2(epd_ctrl_state(), s_poweron_deadline_us)) {
            return true;
        }
        s_tps_verified = false;
        epd_board_poweroff(epd_ctrl_state());
    }
    epd_poweron();
    return s_tps_ok;
}

bool epd_board_adapter_poweron_pending(void) {
    return s_poweron_pending;
}

static bool tps_kickback_probe(const EpdRect full, int precharge_mv, uint8_t hiz_avg_bits,
                               int warmup_frames, int* out_measured_mv, char* diag, size_t diag_size) {
    // 1) Pre-charge C_VCOM to exact -precharge_mv via TPS65185 VCOM buffer (HiZ=0).
    //    Write VCOM1 first, then VCOM2 (HiZ=0) so the amplifier reconnects cleanly at target voltage.
    const unsigned code = (unsigned)precharge_mv / 10;
    if (tps_write_register(s_ioexp_port, TPS_REG_VCOM1, (uint8_t)(code & 0xFF)) != ESP_OK ||
        tps_write_register(s_ioexp_port, TPS_REG_VCOM2, (uint8_t)((code >> 8) & 0x01)) != ESP_OK) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS prechg wr err");
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(20));

    // 2) Float VCOM pin (HiZ=1) and drive identical warm-up Null frames so gate kick-back
    //    drifts C_VCOM consistently toward the panel's true equilibrium voltage.
    if (tps_write_register(s_ioexp_port, TPS_REG_VCOM2, hiz_avg_bits) != ESP_OK) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS VCOM2 wr err");
        return false;
    }
    vTaskDelay(1);
    for (int w = 0; w < warmup_frames; ++w) {
        epd_push_pixels(full, 10, 2);
    }

    // 3) Clear stale INT1 flags and start hardware Kick-Back ADC acquisition (ACQ=1).
    (void)tps_read_register(s_ioexp_port, TPS_REG_INT1);
    if (tps_write_register(s_ioexp_port, TPS_REG_VCOM2, (uint8_t)(hiz_avg_bits | 0x80u)) != ESP_OK) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS ACQ wr err");
        return false;
    }

    bool ready = false;
    uint8_t last_int1 = 0;
    uint8_t last_vcom2 = (uint8_t)(hiz_avg_bits | 0x80u);
    for (int tries = 0; tries < 96; ++tries) {
        epd_push_pixels(full, 10, 2);
        if (tps_read_register_ex(s_ioexp_port, TPS_REG_INT1, &last_int1) == ESP_OK && (last_int1 & 0x02)) {
            ready = true;
            break;
        }
        if (tries >= 4 &&
            tps_read_register_ex(s_ioexp_port, TPS_REG_VCOM2, &last_vcom2) == ESP_OK &&
            !(last_vcom2 & 0x80)) {
            ready = true;
            break;
        }
    }
    if (!ready) {
        for (int tries = 0; tries < 40; ++tries) {
            if (tps_read_register_ex(s_ioexp_port, TPS_REG_INT1, &last_int1) == ESP_OK && (last_int1 & 0x02)) {
                ready = true;
                break;
            }
            if (tps_read_register_ex(s_ioexp_port, TPS_REG_VCOM2, &last_vcom2) == ESP_OK &&
                !(last_vcom2 & 0x80)) {
                ready = true;
                break;
            }
            vTaskDelay(1);
        }
    }
    if (!ready) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS ACQ tmo(%02X/%02X)", last_int1, last_vcom2);
        ESP_LOGW(TAG, "TPS65185 kick-back ACQC timeout at -%dmV (INT1=0x%02X VCOM2=0x%02X)",
                 precharge_mv, last_int1, last_vcom2);
        return false;
    }

    uint8_t lsb = 0, msb = 0;
    if (tps_read_register_ex(s_ioexp_port, TPS_REG_VCOM1, &lsb) != ESP_OK ||
        tps_read_register_ex(s_ioexp_port, TPS_REG_VCOM2, &msb) != ESP_OK) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS VCOM rd err");
        return false;
    }
    const uint16_t raw = (uint16_t)lsb | ((uint16_t)(msb & 0x01u) << 8);
    *out_measured_mv = (int)raw * 10;
    return true;
}

bool epd_board_adapter_measure_panel_vcom(int* out_mv, char* diag, size_t diag_size) {
    if (diag && diag_size > 0) {
        diag[0] = '\0';
    }
    if (!s_ioexp_ok || out_mv == NULL) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS no IOexp");
        return false;
    }
    *out_mv = 0;
    bool ok = false;

    // 1) Power on all TPS65185 rails cleanly (PWR_GOOD + PG=0xFA + XOE up).
    if (!epd_board_adapter_poweron_finish() || !s_tps_ok) {
        if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS pwr fail");
        return false;
    }

    // 2) Two-Point Zero-Drift Equilibrium Search (independent of previous VCOM):
    //    Because Metalio 4 Plus has bulk decoupling capacitance on C_VCOM, a single floating
    //    measurement only drifts partially from whatever VCOM was previously driven.
    //    Probing two fixed reference points (V1=-800mV, V2=-2800mV) with identical floating
    //    windows gives d(V) = alpha * (V_eq - V), solving V_eq directly in ~1.2s with zero creep.
    const EpdRect full = epd_full_screen();
    const int v1 = 800;
    const int v2 = 2800;
    const uint8_t hiz_avg4 = 0x30; // HiZ=1 | AVG=10b (4x hardware averaging, identical window for all 3 probes)
    const int warmup = 20;
    int m1 = 0, m2 = 0, m3 = 0;

    if (!tps_kickback_probe(full, v1, hiz_avg4, warmup, &m1, diag, diag_size) ||
        !tps_kickback_probe(full, v2, hiz_avg4, warmup, &m2, diag, diag_size)) {
        goto cleanup;
    }

    {
        const int d1 = m1 - v1;
        const int d2 = m2 - v2;
        const int slope_span = d1 - d2;
        ESP_LOGW(TAG, "TPS65185 kick-back 2pt: V1=%d->%d(d=%+d) V2=%d->%d(d=%+d) span=%d",
                 v1, m1, d1, v2, m2, d2, slope_span);

        if (slope_span < 20) {
            if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS eq(%+d/%+d)", d1, d2);
            goto cleanup;
        }

        const int v_est_raw = v1 + (int)(((int64_t)d1 * (v2 - v1)) / slope_span);
        const int v_est = ((v_est_raw + (v_est_raw >= 0 ? 5 : -5)) / 10) * 10;
        const int v3 = v_est < 500 ? 500 : (v_est > 3500 ? 3500 : v_est);

        // 3) Verification & single refinement pass right at the predicted equilibrium V3.
        if (!tps_kickback_probe(full, v3, hiz_avg4, warmup, &m3, diag, diag_size)) {
            goto cleanup;
        }
        const int d3 = m3 - v3;
        int v_final = v3;
        if (d3 != 0) {
            int refine = (int)(((int64_t)d3 * (v2 - v1)) / slope_span);
            if (refine > 200) refine = 200;
            if (refine < -200) refine = -200;
            const int refined_raw = v3 + refine;
            v_final = ((refined_raw + (refined_raw >= 0 ? 5 : -5)) / 10) * 10;
        }
        *out_mv = v_final;
        ESP_LOGW(TAG, "TPS65185 kick-back verify: V3=%d->%d(d=%+d) => V_eq=-%d mV", v3, m3, d3, v_final);

        if (v_final >= EPD_VCOM_MIN_MV && v_final <= EPD_VCOM_MAX_MV) {
            ok = true;
            if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS65185");
        } else {
            if (diag && diag_size > 0) snprintf(diag, diag_size, "TPS -%dmV", v_final);
            ESP_LOGW(TAG, "TPS65185 equilibrium VCOM out of range: %d mV (valid %d..%d)",
                     v_final, EPD_VCOM_MIN_MV, EPD_VCOM_MAX_MV);
        }
    }

cleanup:
    {
        // Restore active VCOM register (clears HiZ/ACQ) and drop HV rails cleanly.
        const unsigned code = (unsigned)vcom / 10;
        (void)tps_write_register(s_ioexp_port, TPS_REG_VCOM1, (uint8_t)(code & 0xFF));
        (void)tps_write_register(s_ioexp_port, TPS_REG_VCOM2, (uint8_t)((code >> 8) & 0x01));
        epd_board_poweroff(epd_ctrl_state());
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return ok;
}

static void epd_board_measure_vcom(epd_ctrl_state_t* state) {
    (void)state;
    int mv = 0;
    if (epd_board_adapter_measure_panel_vcom(&mv, NULL, 0)) {
        vcom = mv;
    }
}

static void epd_board_poweroff(epd_ctrl_state_t* state) {
    s_tps_ok = false;
    s_poweron_pending = false;
    epd_ctrl_state_t mask = {
        .ep_stv = true,
        .ep_output_enable = true,
        .ep_mode = true,
    };
    state->ep_stv = false;
    state->ep_output_enable = false;
    state->ep_mode = false;
    epd_board_set_ctrl(state, &mask);
    // E0470A14-AF 6.1: XOE LOW must precede VPOS/VNEG OFF by >=12us.
    esp_rom_delay_us(12);
    // XSTL 由 LCD DE 驱动；预置低电平后切回 GPIO，避免关屏后信号线保持高电平。
    gpio_set_level(STH, 0);
    esp_rom_gpio_connect_out_signal(STH, SIG_GPIO_OUT_IDX, false, false);
    if (set_ctrl_with_tps(state, &mask, CFG_PIN_VCOM_CTRL | CFG_PIN_PWRUP, 0) != ESP_OK) {
        return;
    }
    vTaskDelay(1);
    set_ctrl_with_tps(state, &mask, CFG_PIN_WAKEUP, 0);
}

static float epd_board_ambient_temperature(void) {
    return 25.0f;
}

static void set_vcom(int value) {
    vcom = value;
}

const EpdBoardDefinition epd_board_adapter = {
    .init = epd_board_init,
    .deinit = epd_board_deinit,
    .set_ctrl = epd_board_set_ctrl,
    .poweron = epd_board_poweron,
    .poweroff = epd_board_poweroff,
    .measure_vcom = epd_board_measure_vcom,
    .get_temperature = epd_board_ambient_temperature,
    .set_vcom = set_vcom,
    .gpio_set_direction = NULL,
    .gpio_read = NULL,
    .gpio_write = NULL,
};
