/**
 * @file    esp_ota_ops.h
 * @brief   Host shim of ESP-IDF 6.0.1 `components/app_update/include/esp_ota_ops.h`
 *          (v1.70): the three calls the flight program makes.
 *
 * @details Modelled in src/fwh_ota.c on the otadata bytes of the modelled
 *          flash, line by line after components/app_update/esp_ota_ops.c
 *          (read_otadata, esp_ota_get_state_partition,
 *          esp_ota_current_ota_is_workable, rewrite_ota_seq) and
 *          bootloader_common_loader.c (the CRC and the active-entry choice).
 *          Error codes copied from the IDF header.
 */
#ifndef FWHOST_ESP_OTA_OPS_H
#define FWHOST_ESP_OTA_OPS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_partition.h"
#include "esp_flash_partitions.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP_ERR_OTA_BASE                         0x1500                     /*!< Base error code for ota_ops api */
#define ESP_ERR_OTA_PARTITION_CONFLICT           (ESP_ERR_OTA_BASE + 0x01)  /*!< Error if request was to write or erase the current running partition */
#define ESP_ERR_OTA_SELECT_INFO_INVALID          (ESP_ERR_OTA_BASE + 0x02)  /*!< Error if OTA data partition contains invalid content */
#define ESP_ERR_OTA_VALIDATE_FAILED              (ESP_ERR_OTA_BASE + 0x03)  /*!< Error if OTA app image is invalid */
#define ESP_ERR_OTA_SMALL_SEC_VER                (ESP_ERR_OTA_BASE + 0x04)  /*!< Error if the firmware has a secure version less than the running firmware. */
#define ESP_ERR_OTA_ROLLBACK_FAILED              (ESP_ERR_OTA_BASE + 0x05)  /*!< Error if flash does not have valid firmware in passive partition and hence rollback is not possible */
#define ESP_ERR_OTA_ROLLBACK_INVALID_STATE       (ESP_ERR_OTA_BASE + 0x06)  /*!< Error if current active firmware is still marked in pending validation state */

/** @brief The app partition this code runs from (esp_ota_ops.h). */
const esp_partition_t* esp_ota_get_running_partition(void);

/** @brief Confirm the running app: its otadata entry becomes ESP_OTA_IMG_VALID. */
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);

/** @brief The otadata state of an OTA app partition. */
esp_err_t esp_ota_get_state_partition(const esp_partition_t *partition, esp_ota_img_states_t *ota_state);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_OTA_OPS_H */
