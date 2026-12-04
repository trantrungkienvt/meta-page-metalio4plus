#pragma once

#include <stdint.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline BaseType_t FirmwareCreateTask(TaskFunction_t entry, const char* name, uint32_t stack_bytes,
                                            void* argument, UBaseType_t priority, TaskHandle_t* handle,
                                            BaseType_t core, uint32_t stack_caps) {
    if (stack_caps != 0) {
        return xTaskCreatePinnedToCoreWithCaps(entry, name, stack_bytes, argument, priority, handle, core, stack_caps);
    }
    return xTaskCreatePinnedToCore(entry, name, stack_bytes, argument, priority, handle, core);
}

#ifdef __cplusplus
}
#endif
