/**
 * @file    esp_timer.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_timer/include/esp_timer.h`.
 *
 * @details The firmware only reads the clock. esp_timer_get_time() returns the
 *          virtual microseconds since the last chip reset (the systimer restarts
 *          from zero on every reset). The modelled startup time from reset to
 *          app_main is zero; that is an open item in the README.
 */
#ifndef FWHOST_ESP_TIMER_H
#define FWHOST_ESP_TIMER_H

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief  Microseconds since the last chip reset (virtual time). */
int64_t esp_timer_get_time(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_TIMER_H */
