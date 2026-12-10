/**
 * @file    esp_system.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_system/include/esp_system.h`.
 *
 * @details Reset reasons (enum values copied from the IDF header) and the two
 *          calls the firmware makes: esp_restart() and esp_reset_reason().
 *          esp_restart() never returns: the host abandons the calling task's
 *          fibre and performs a chip-like software reset (README).
 */
#ifndef FWHOST_ESP_SYSTEM_H
#define FWHOST_ESP_SYSTEM_H

#include "esp_err.h"
#include "esp_attr.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Reset reasons (esp_system.h, IDF 6.0.3). */
typedef enum {
    ESP_RST_UNKNOWN,    //!< Reset reason can not be determined
    ESP_RST_POWERON,    //!< Reset due to power-on event
    ESP_RST_EXT,        //!< Reset by external pin (not applicable for ESP32)
    ESP_RST_SW,         //!< Software reset via esp_restart
    ESP_RST_PANIC,      //!< Software reset due to exception/panic
    ESP_RST_INT_WDT,    //!< Reset (software or hardware) due to interrupt watchdog
    ESP_RST_TASK_WDT,   //!< Reset due to task watchdog
    ESP_RST_WDT,        //!< Reset due to other watchdogs
    ESP_RST_DEEPSLEEP,  //!< Reset after exiting deep sleep mode
    ESP_RST_BROWNOUT,   //!< Brownout reset (software or hardware)
    ESP_RST_SDIO,       //!< Reset over SDIO
    ESP_RST_USB,        //!< Reset by USB peripheral
    ESP_RST_JTAG,       //!< Reset by JTAG
    ESP_RST_EFUSE,      //!< Reset due to efuse error
    ESP_RST_PWR_GLITCH, //!< Reset due to power glitch detected
    ESP_RST_CPU_LOCKUP, //!< Reset due to CPU lock up (double exception)
} esp_reset_reason_t;

/** @brief  Restart the chip (software reset). Never returns. */
void esp_restart(void) __attribute__((__noreturn__));

/** @brief  Reason of the last reset, per the S3 reset_reason.c mapping. */
esp_reset_reason_t esp_reset_reason(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_SYSTEM_H */
