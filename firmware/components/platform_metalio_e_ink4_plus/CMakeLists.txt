set(VENDOR_DIR "vendor/boards/common")

idf_component_register(
    SRCS
        "display_geometry.cpp"
        "presentation_gate.cpp"
        "rtc_clock.cpp"
        "changed_pixels_waveform.cpp"
        "platform.cpp"
        "network.cpp"
        "portal_server.cpp"
        "usb_storage.cpp"
        "${VENDOR_DIR}/bus/i2c/shared_i2c_bus.c"
        "${VENDOR_DIR}/bus/i2c/power_i2c.c"
        "${VENDOR_DIR}/io/pca9555/pca9555.c"
        "${VENDOR_DIR}/display/epdiy/builtin_waveforms.c"
        "${VENDOR_DIR}/display/epdiy/displays.c"
        "${VENDOR_DIR}/display/epdiy/epdiy.c"
        "${VENDOR_DIR}/display/epdiy/epdiy_riscv_ve_stub.c"
        "${VENDOR_DIR}/display/epdiy/highlevel.c"
        "${VENDOR_DIR}/display/epdiy/render.c"
        "${VENDOR_DIR}/display/epdiy/output_common/line_queue.c"
        "${VENDOR_DIR}/display/epdiy/output_common/lut.c"
        "${VENDOR_DIR}/display/epdiy/output_common/render_context.c"
        "${VENDOR_DIR}/display/epdiy/output_common/render_method.c"
        "${VENDOR_DIR}/display/epdiy/output_lcd/lcd_driver.c"
        "${VENDOR_DIR}/display/epdiy/output_lcd/render_lcd.c"
        "${VENDOR_DIR}/display/epdiy/panel/board_specific.c"
        "${VENDOR_DIR}/display/epdiy/panel/epd_board.c"
        "${VENDOR_DIR}/display/epdiy/panel/epd_board_common.c"
        "${VENDOR_DIR}/display/epdiy/panel/epd_board_adapter.c"
        "${VENDOR_DIR}/display/epdiy/tps65185/tps65185.c"
        "${VENDOR_DIR}/display/epdiy/waveforms/my_waveform.c"
        "${VENDOR_DIR}/display/epdiy/waveforms/my_waveform_trim.c"
        "${VENDOR_DIR}/power/bq27220/bq27220_gauge.cc"
        "${VENDOR_DIR}/rtc/pcf8563/pcf8563.cc"
        "${VENDOR_DIR}/sensor/sc7a20h/sc7a20h.cc"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS
        "."
        "vendor"
        "${CMAKE_CURRENT_LIST_DIR}/../../board_metalio_e_ink4_plus"
        "${VENDOR_DIR}/display/epdiy"
        "${VENDOR_DIR}/display/epdiy/output_common"
        "${VENDOR_DIR}/display/epdiy/output_lcd"
        "${VENDOR_DIR}/display/epdiy/panel"
        "${VENDOR_DIR}/display/epdiy/tps65185"
        "${VENDOR_DIR}/display/epdiy/waveforms"
    REQUIRES platform_contract
    PRIV_REQUIRES
        reader_sync
        reader_store
        espressif__esp_tinyusb
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_driver_sdmmc
        esp_driver_parlio
        esp_driver_rmt
        esp_driver_uart
        esp_driver_usb_serial_jtag
        nvs_flash
        esp_adc
        esp_lcd
        esp_hal_i2s
        esp_mm
        fatfs
        sdmmc
        esp_timer
        esp_pm
        esp_hw_support
        freertos
        esp_wifi
        esp_event
        esp_netif
        esp_http_client
        esp_http_server
        lwip
        mbedtls
        app_update
        esp_app_format
        bootloader_support
)

string(TIMESTAMP PICO_PAGE_BUILD_EPOCH "%s" UTC)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PICO_PAGE_BUILD_EPOCH=${PICO_PAGE_BUILD_EPOCH}LL)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)

# ESP32-S31 sleep PMU PSRAM clock handoff backport & linker wrappers.
if(CONFIG_IDF_TARGET_ESP32S31)
    include("${CMAKE_CURRENT_LIST_DIR}/${VENDOR_DIR}/power/s31_sleep/s31_sleep_sdk.cmake")
endif()
