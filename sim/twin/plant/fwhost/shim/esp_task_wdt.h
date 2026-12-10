/**
 * @file    esp_task_wdt.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_system/include/esp_task_wdt.h`.
 *
 * @details The TWDT is initialised at startup by the flown config
 *          (CONFIG_ESP_TASK_WDT_INIT, 10 s, panic, both idle tasks subscribed).
 *          Semantics follow task_wdt.c: the timer is fed only when every
 *          subscribed entry has reset since the last feed; on timeout the ISR
 *          prints the culprits, sets the ESP_RST_TASK_WDT hint and aborts.
 */
#ifndef FWHOST_ESP_TASK_WDT_H
#define FWHOST_ESP_TASK_WDT_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief  Subscribe a task (NULL = the calling task) to the TWDT. */
esp_err_t esp_task_wdt_add(TaskHandle_t task_handle);

/** @brief  Reset the TWDT on behalf of the calling task. */
esp_err_t esp_task_wdt_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_TASK_WDT_H */
