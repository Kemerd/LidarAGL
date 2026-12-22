/**
 * @file    bootloader_common.h
 * @brief   Host shim of ESP-IDF 6.0.1
 *          `components/bootloader_support/include/bootloader_common.h`: the one
 *          call the v1.70 boot record needs.
 *
 * @details bootloader_common_get_rtc_retain_mem() returns the reserved RTC FAST
 *          area (in an app build, IDF's `s_bootloader_retain_mem` linked into
 *          .rtc_reserved; bootloader_common_loader.c). The host serves its own
 *          copy from src/fwh_boot.c, kept across every reset but a power-on.
 */
#ifndef FWHOST_BOOTLOADER_COMMON_H
#define FWHOST_BOOTLOADER_COMMON_H

#include "esp_image_format.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The reserved RTC FAST area (rtc_retain_mem_t). */
rtc_retain_mem_t* bootloader_common_get_rtc_retain_mem(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_BOOTLOADER_COMMON_H */
