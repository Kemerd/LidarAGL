/**
 * @file    esp_partition.h
 * @brief   Host shim of ESP-IDF `components/esp_partition/include/esp_partition.h`
 *          (6.0.3; the values added for v1.70 checked against 6.0.1).
 *
 * @details The table is generated at configure time from the partitions.csv of
 *          the firmware being built (cmake/partitions.cmake): v1.70's updater
 *          layout in this tree, v1.65's single-app layout at tag pre-nihil.
 *          Every DATA partition except `nvs` is backed by bytes with NOR
 *          semantics (erase sets 0xFF per 4 KiB sector, program can only clear
 *          bits): `flightlog`, and on v1.70 `otadata`. The NVS partition is
 *          modelled at the nvs.h API level instead (src/fwh_storage.c); raw
 *          access to an app partition or to `nvs` fails loudly.
 */
#ifndef FWHOST_ESP_PARTITION_H
#define FWHOST_ESP_PARTITION_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Partition type (esp_partition.h). */
typedef enum {
    ESP_PARTITION_TYPE_APP = 0x00,       //!< Application partition type
    ESP_PARTITION_TYPE_DATA = 0x01,      //!< Data partition type
    ESP_PARTITION_TYPE_BOOTLOADER = 0x02, //!< Bootloader partition type
    ESP_PARTITION_TYPE_PARTITION_TABLE = 0x03, //!< Partition table type
    ESP_PARTITION_TYPE_ANY = 0xff,       //!< Used to search for partitions with any type
} esp_partition_type_t;

/** Partition subtype: the values the two tables and the firmware use
 *  (ESP-IDF 6.0.1 esp_partition.h; app and data subtypes share one enum there
 *  too, so DATA_OTA and APP_FACTORY are both 0x00).                          */
typedef enum {
    ESP_PARTITION_SUBTYPE_APP_FACTORY = 0x00,   //!< Factory application partition
    ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 0x10,   //!< Base for OTA partition subtypes
    ESP_PARTITION_SUBTYPE_APP_OTA_0 = ESP_PARTITION_SUBTYPE_APP_OTA_MIN + 0,  //!< OTA partition 0
    ESP_PARTITION_SUBTYPE_APP_OTA_MAX = ESP_PARTITION_SUBTYPE_APP_OTA_MIN + 16,//!< Max subtype of OTA partition
    ESP_PARTITION_SUBTYPE_APP_TEST = 0x20,      //!< Test application partition
    ESP_PARTITION_SUBTYPE_DATA_OTA = 0x00,      //!< OTA selection partition
    ESP_PARTITION_SUBTYPE_DATA_PHY = 0x01,      //!< PHY init data partition
    ESP_PARTITION_SUBTYPE_DATA_NVS = 0x02,      //!< NVS partition
    ESP_PARTITION_SUBTYPE_DATA_UNDEFINED = 0x06,//!< Undefined (or unspecified) data partition
    ESP_PARTITION_SUBTYPE_ANY = 0xff,           //!< Used to search for partitions with any subtype
} esp_partition_subtype_t;

/** Flash chip handle (opaque here; no SPI flash driver is modelled). */
typedef struct esp_flash_t esp_flash_t;

/** Partition descriptor (esp_partition.h field order). */
typedef struct {
    esp_flash_t* flash_chip;            /*!< SPI flash chip on which the partition resides */
    esp_partition_type_t type;          /*!< partition type (app/data) */
    esp_partition_subtype_t subtype;    /*!< partition subtype */
    uint32_t address;                   /*!< starting address of the partition in flash */
    uint32_t size;                      /*!< size of the partition, in bytes */
    uint32_t erase_size;                /*!< size the erase operation should be aligned to */
    char label[17];                     /*!< partition label, zero-terminated ASCII string */
    bool encrypted;                     /*!< flag is set to true if partition is encrypted */
    bool readonly;                      /*!< partition is read-only */
} esp_partition_t;

const esp_partition_t* esp_partition_find_first(esp_partition_type_t type,
                                                esp_partition_subtype_t subtype,
                                                const char* label);
esp_err_t esp_partition_read(const esp_partition_t* partition,
                             size_t src_offset, void* dst, size_t size);
esp_err_t esp_partition_write(const esp_partition_t* partition,
                              size_t dst_offset, const void* src, size_t size);
esp_err_t esp_partition_erase_range(const esp_partition_t* partition,
                                    size_t offset, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_PARTITION_H */
