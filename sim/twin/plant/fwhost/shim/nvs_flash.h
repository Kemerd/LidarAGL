/**
 * @file    nvs_flash.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/nvs_flash/include/nvs_flash.h`.
 */
#ifndef FWHOST_NVS_FLASH_H
#define FWHOST_NVS_FLASH_H

#include "nvs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief  Initialise the default NVS partition ("nvs"). */
esp_err_t nvs_flash_init(void);

/** @brief  Erase the default NVS partition (de-initialises it first). */
esp_err_t nvs_flash_erase(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_NVS_FLASH_H */
