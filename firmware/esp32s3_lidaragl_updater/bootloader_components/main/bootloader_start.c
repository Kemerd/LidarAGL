/**
 * @file    bootloader_start.c
 * @brief   LidarAGL second-stage bootloader (D-089, v1.70): who boots.
 *
 * @details An override of ESP-IDF 6.0.1's
 *          components/bootloader/subproject/main/bootloader_start.c. The one
 *          change is the choice of partition (DESIGN.md, "Who boots"):
 *
 *            ROM reset reason 0x01 (chip power-on or the EN pin)
 *              -> the factory partition (the USB-drive updater), WITHOUT reading
 *                 or writing otadata. bootloader_utility_load_boot_image() is
 *                 started at FACTORY_INDEX; if the updater image does not
 *                 verify, that function's own forward search goes on to ota_0
 *                 (it writes otadata only when ota_has_initial_contents is set,
 *                 and only bootloader_utility_get_selected_boot_partition() can
 *                 set it, which this path never calls).
 *            any other reset
 *              -> the IDF's normal choice: bootloader_utility_get_selected_
 *                 boot_partition() (otadata, with app rollback: PENDING_VERIFY
 *                 becomes ABORTED, NEW becomes PENDING_VERIFY), then
 *                 bootloader_utility_load_boot_image(), which falls back to the
 *                 factory partition when ota_0 does not verify.
 *
 *          Before choosing, the bootloader writes the boot record of
 *          shared/boot_handoff.h into the RTC FAST memory that the IDF reserves
 *          with CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC, so the flight program can
 *          learn the reset that really started the chain.
 *
 *          The IDF features the stock file also handles (factory-reset GPIO,
 *          test-app GPIO, fast wake from deep sleep) are not used by this
 *          product; the #error lines below stop a build that turns one on, so
 *          nothing is dropped without notice.
 */
#include <stdbool.h>
#include <stdint.h>
#include <sys/reent.h>
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "bootloader_hooks.h"
#include "soc/reset_reasons.h"
#include "boot_handoff.h"

/* ---------------------------------------------------------------------------
 *  Configuration guards: what this override relies on.
 * ---------------------------------------------------------------------------*/
#if !defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE)
#error "DESIGN.md requires CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE"
#endif
#if defined(CONFIG_BOOTLOADER_FACTORY_RESET) || defined(CONFIG_BOOTLOADER_APP_TEST)
#error "factory-reset / test-app GPIO are not handled by the LidarAGL bootloader override"
#endif
#if defined(CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP)
#error "fast deep-sleep wake is not handled by the LidarAGL bootloader override"
#endif

ESP_LOG_ATTR_TAG(TAG, "boot");

/**
 * @brief Rewrite the boot record for this boot (shared/boot_handoff.h).
 *
 * @details Order matters. The IDF keeps its own fields of rtc_retain_mem_t under
 *          a CRC and wipes the WHOLE struct, custom bytes included, when that CRC
 *          is wrong (bootloader_common_update_rtc_retain_mem() during
 *          bootloader_utility_load_boot_image()). After a power-on the CRC is
 *          random, so:
 *            1. copy the previous record out first (it is judged by its own
 *               magic and check word, not by the IDF CRC);
 *            2. if the IDF part is not valid, clear it and seal its CRC now, so
 *               the later IDF call increments the counter instead of wiping;
 *            3. compute and write this boot's record.
 *
 * @param rom_reason esp_rom_get_reset_reason(0) of this boot
 */
static void record_boot(uint8_t rom_reason)
{
    boot_handoff_t prev;
    boot_handoff_t next;

    /* 1. The previous record, whatever it holds (validity is checked later). */
    (void)boot_handoff_read(&prev);

    /* 2. A NULL partition pointer is how the IDF reports an invalid CRC. */
    if (bootloader_common_get_rtc_retain_mem_partition() == NULL) {
        bootloader_common_reset_rtc_retain_mem();
        bootloader_common_update_rtc_retain_mem(NULL, false);
    }

    /* 3. This boot's record: the chain's original reset on a handover. */
    boot_handoff_next(&prev, rom_reason, &next);
    if (!boot_handoff_write(&next)) {
        ESP_LOGW(TAG, "boot record write did not read back");
    }
}

/*
 * We arrive here after the ROM bootloader finished loading this second stage bootloader from flash.
 * The hardware is mostly uninitialized, flash cache is down and the app CPU is in reset.
 * We do have a stack, so we can do the initialization in C.
 */
void __attribute__((noreturn)) call_start_cpu0(void)
{
    /* (0. The before-init hook, if one is linked; as in the IDF.) */
    if (bootloader_before_init) {
        bootloader_before_init();
    }

    /* 1. Hardware initialization. */
    if (bootloader_init() != ESP_OK) {
        bootloader_reset();
    }

    /* (1.1 The after-init hook, if one is linked; as in the IDF.) */
    if (bootloader_after_init) {
        bootloader_after_init();
    }

    /* 2. Why this boot happened, recorded before anything else can change it. */
    const soc_reset_reason_t rom_reason = esp_rom_get_reset_reason(0);
    record_boot((uint8_t)rom_reason);

    /* 3. The partition table, needed by both paths. */
    bootloader_state_t bs = {0};
    if (!bootloader_utility_load_partition_table(&bs)) {
        ESP_LOGE(TAG, "load partition table error!");
        bootloader_reset();
    }

    /* 4. Who boots. A power-on goes to the updater and leaves otadata alone;
     *    without a factory partition there is no updater, so the normal path. */
    int boot_index;
    if (rom_reason == RESET_REASON_CHIP_POWER_ON && bs.factory.offset != 0) {
        boot_index = FACTORY_INDEX;
        esp_rom_printf("LidarAGL boot: reset 0x%02x, updater first\n", (unsigned)rom_reason);
    } else {
        boot_index = bootloader_utility_get_selected_boot_partition(&bs);
        if (boot_index == INVALID_INDEX) {
            /* Unrecoverable (otadata unreadable): the IDF resets too. */
            bootloader_reset();
        }
        esp_rom_printf("LidarAGL boot: reset 0x%02x, index %d\n", (unsigned)rom_reason, boot_index);
    }

    /* 5. Load and start it; on failure this walks the other partitions. */
    bootloader_utility_load_boot_image(&bs, boot_index);
}

#if CONFIG_LIBC_NEWLIB
// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}
#endif
