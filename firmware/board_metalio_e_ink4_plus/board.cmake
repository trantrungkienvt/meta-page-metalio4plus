include("${CMAKE_CURRENT_LIST_DIR}/profile.cmake")
set(COMPONENTS main platform_metalio_e_ink4_plus)
set(IDF_TARGET esp32s31)
if(NOT SDKCONFIG_DEFAULTS AND "$ENV{SDKCONFIG_DEFAULTS}" STREQUAL "")
    set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
endif()

function(pico_page_board_configure_components)
    # ESP-IDF component selection alone does not order static archives after their consumers.
    idf_component_add_link_dependency(FROM reader_runtime TO platform_metalio_e_ink4_plus)
    idf_component_add_link_dependency(FROM reader_console TO platform_metalio_e_ink4_plus)

    # Use TinyUSB's MSC class with synchronous project callbacks (same pattern as Read Pico).
    idf_component_get_property(usb_component espressif__esp_tinyusb COMPONENT_LIB)
    idf_component_get_property(usb_source espressif__esp_tinyusb COMPONENT_DIR)
    set(usb_patch "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../board/patches/esp-tinyusb-task-ownership.patch")
    set(usb_adapted "${CMAKE_CURRENT_BINARY_DIR}/pico_tinyusb")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${usb_patch}" "${usb_source}/tinyusb.c" "${usb_source}/tinyusb_task.c")
    file(MAKE_DIRECTORY "${usb_adapted}")
    foreach(source tinyusb.c tinyusb_task.c)
        file(COPY_FILE "${usb_source}/${source}" "${usb_adapted}/${source}")
    endforeach()
    execute_process(COMMAND git apply --unsafe-paths "${usb_patch}"
        WORKING_DIRECTORY "${usb_adapted}" RESULT_VARIABLE usb_patch_result)
    if(NOT usb_patch_result EQUAL 0)
        message(FATAL_ERROR "Cannot apply TinyUSB task ownership patch")
    endif()
    get_target_property(usb_sources ${usb_component} SOURCES)
    list(FILTER usb_sources EXCLUDE REGEX "(^|/)(tinyusb|tinyusb_task|tinyusb_msc|storage_sdmmc|storage_spiflash|storage_blockdev)\\.c$")
    list(APPEND usb_sources "${usb_adapted}/tinyusb.c" "${usb_adapted}/tinyusb_task.c")
    set_property(TARGET ${usb_component} PROPERTY SOURCES "${usb_sources}")
endfunction()
