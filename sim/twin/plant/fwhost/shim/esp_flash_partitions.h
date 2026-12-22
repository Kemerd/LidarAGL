/**
 * @file    esp_flash_partitions.h
 * @brief   Host shim of ESP-IDF 6.0.1
 *          `components/bootloader_support/include/esp_flash_partitions.h`:
 *          the otadata entry and its rollback states (v1.70).
 *
 * @details Values and layout copied from the IDF header. The two copies of
 *          esp_ota_select_entry_t sit at the start of otadata's two 4 KiB
 *          sectors (esp_ota_ops.c read_otadata: offsets 0 and erase_size).
 */
#ifndef FWHOST_ESP_FLASH_PARTITIONS_H
#define FWHOST_ESP_FLASH_PARTITIONS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** OTA_DATA states for checking operability of the app (esp_flash_partitions.h). */
typedef enum {
    ESP_OTA_IMG_NEW             = 0x0U,         /*!< Monitor the first boot. In bootloader this state is changed to ESP_OTA_IMG_PENDING_VERIFY. */
    ESP_OTA_IMG_PENDING_VERIFY  = 0x1U,         /*!< First boot for this app was. If while the second boot this state is then it will be changed to ABORTED. */
    ESP_OTA_IMG_VALID           = 0x2U,         /*!< App was confirmed as workable. App can boot and work without limits. */
    ESP_OTA_IMG_INVALID         = 0x3U,         /*!< App was confirmed as non-workable. This app will not selected to boot at all. */
    ESP_OTA_IMG_ABORTED         = 0x4U,         /*!< App could not confirm the workable or non-workable. In bootloader IMG_PENDING_VERIFY state will be changed to IMG_ABORTED. This app will not selected to boot at all. */
    ESP_OTA_IMG_UNDEFINED       = 0xFFFFFFFFU,  /*!< Undefined. App can boot and work without limits. */
} esp_ota_img_states_t;

/* OTA selection structure (two copies in the OTA data partition.)
   Size of 32 bytes is friendly to flash encryption */
typedef struct {
    uint32_t ota_seq;
    uint8_t  seq_label[20];
    uint32_t ota_state;
    uint32_t crc; /* CRC32 of ota_seq field only */
} esp_ota_select_entry_t;

_Static_assert(sizeof(esp_ota_select_entry_t) == 32, "esp_ota_select_entry_t is 32 bytes on the chip");

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_FLASH_PARTITIONS_H */
