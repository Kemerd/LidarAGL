/**
 * @file    esp_partition.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_partition/include/esp_partition.h`.
 *
 * @details The table is the flown one (firmware/esp32s3_lidaragl/partitions.csv).
 *          Only the `flightlog` partition is backed by bytes with NOR semantics
 *          (erase sets 0xFF per 4 KiB sector, program can only clear bits). The
 *          NVS partition is modelled at the nvs.h API level instead (src/fwh_storage.c);
 *          raw access to any partition but `flightlog` fails loudly.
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

/** Partition subtype: the values the table and the firmware use (esp_partition.h). */
typedef enum {
    ESP_PARTITION_SUBTYPE_APP_FACTORY = 0x00,   //!< Factory application partition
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
