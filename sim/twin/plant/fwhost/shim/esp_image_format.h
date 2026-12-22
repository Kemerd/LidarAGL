/**
 * @file    esp_image_format.h
 * @brief   Host shim of ESP-IDF 6.0.1
 *          `components/bootloader_support/include/esp_image_format.h`: only
 *          rtc_retain_mem_t, the reserved RTC FAST area that holds the v1.70
 *          boot record (firmware/esp32s3_lidaragl_updater/shared/boot_handoff.h).
 *
 * @details Field order and types copied from the IDF header; `custom` exists
 *          when CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC is set (shim/sdkconfig.h,
 *          v1.70 builds only). On the chip the area is 32 bytes at
 *          0x600fffe0 (the v1.70 map file: .bootloader_data_rtc_mem). On the
 *          host it is owned by src/fwh_boot.c and survives every reset but a
 *          power-on, like the RTC FAST memory it stands for.
 */
#ifndef FWHOST_ESP_IMAGE_FORMAT_H
#define FWHOST_ESP_IMAGE_FORMAT_H

#include <stdint.h>
#include <stddef.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Flash position of a partition (esp_flash_partitions.h esp_partition_pos_t). */
typedef struct {
    uint32_t offset;
    uint32_t size;
} esp_partition_pos_t;

typedef struct {
    esp_partition_pos_t partition;  /*!< Partition of application which worked before goes to the deep sleep. */
    uint16_t reboot_counter;        /*!< Reboot counter. Reset only when power is off. */
    union {
        struct {
            uint8_t factory_reset_state         : 1;  /* True when Factory reset has occurred */
            uint8_t reserve                     : 7;  /* Reserve */
        };
        uint8_t val;
    } flags;
    uint8_t reserve;                /*!< Reserve */
#ifdef CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC
    uint8_t custom[CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE]; /*!< Reserve for custom propose */
#endif
    uint32_t crc;                   /*!< Check sum crc32 */
} rtc_retain_mem_t;

_Static_assert(offsetof(rtc_retain_mem_t, crc) == sizeof(rtc_retain_mem_t) - sizeof(uint32_t),
               "CRC field must be the last field of rtc_retain_mem_t structure");

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_IMAGE_FORMAT_H */
