/**
 * @file    esp_pm.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_pm/include/esp_pm.h`.
 *
 * @details Lock types, the configuration struct and the five calls the firmware
 *          and the modelled drivers make. Behaviour follows pm_locks.c (counted
 *          locks, release below zero is ESP_ERR_INVALID_STATE) and pm_impl.c
 *          (mode selection, the light-sleep entry rule, the configure log line).
 */
#ifndef FWHOST_ESP_PM_H
#define FWHOST_ESP_PM_H

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Power management lock types (esp_pm.h). */
typedef enum {
    ESP_PM_CPU_FREQ_MAX,    /*!< Require CPU frequency to be at the maximum */
    ESP_PM_APB_FREQ_MAX,    /*!< Require APB frequency to be at the maximum */
    ESP_PM_NO_LIGHT_SLEEP,  /*!< Prevent the system from going into light sleep */
} esp_pm_lock_type_t;

/** Power management config (esp_pm.h; S3 uses the generic struct). */
typedef struct {
    int max_freq_mhz;           /*!< Maximum CPU frequency, in MHz */
    int min_freq_mhz;           /*!< Minimum CPU frequency to use when no locks are taken, in MHz */
    bool light_sleep_enable;    /*!< Enter light sleep when no locks are taken */
} esp_pm_config_t;

/** Opaque lock handle. */
typedef struct esp_pm_lock* esp_pm_lock_handle_t;

esp_err_t esp_pm_configure(const void* config);
esp_err_t esp_pm_lock_create(esp_pm_lock_type_t lock_type, int arg,
                             const char* name, esp_pm_lock_handle_t* out_handle);
esp_err_t esp_pm_lock_acquire(esp_pm_lock_handle_t handle);
esp_err_t esp_pm_lock_release(esp_pm_lock_handle_t handle);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_PM_H */
