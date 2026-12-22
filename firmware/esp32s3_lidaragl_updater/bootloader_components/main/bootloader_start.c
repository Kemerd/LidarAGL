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
 *          learn the reset that really started the chain. When the choice is
 *          not the updater, the updater's "USB was running" mark is dropped
 *          (forget_updater_usb_mark()). Every boot also routes the internal
 *          USB PHY back to USB-Serial-JTAG if a crash left it on USB-OTG
 *          (phy_back_to_serial_jtag()).
 *
 *          The IDF features the stock file also handles (factory-reset GPIO,
 *          test-app GPIO, fast wake from deep sleep, the ESP-TEE image) are not
 *          used by this product; the #error lines below stop a build that turns
 *          one on, so nothing is dropped without notice. The weak before/after
 *          init hooks are not called either: their header lives in the IDF's own
 *          main component, which this one replaces, and no hook component
 *          exists in this project (the IDF example bootloader_override does
 *          the same).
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
#include "soc/reset_reasons.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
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
/* The stock file loads a TEE image between choosing and loading the app. */
#if defined(CONFIG_SECURE_ENABLE_TEE)
#error "the ESP-TEE image load is not handled by the LidarAGL bootloader override"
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

/**
 * @brief Give the internal USB PHY back to USB-Serial-JTAG if a reset left it
 *        on USB-OTG.
 *
 * @details The PHY select bits live in RTC_CNTL_USB_CONF_REG, in the RTC domain,
 *          so they outlive every reset but a chip power-on. The updater returns
 *          the PHY before each of its own restarts, but a panic or a watchdog
 *          while its USB host runs restarts the chip without that step, and the
 *          PC would then lose the box's serial port until a power cycle. The
 *          meaning of the bits is the one usb_serial_jtag_ll_phy_enable_external()
 *          and usb_wrap_ll_phy_enable_external() (esp_hal_usb, esp32s3) write:
 *          with SW_HW_USB_PHY_SEL set, SW_USB_PHY_SEL 1 maps the internal PHY to
 *          USB-OTG and 0 maps it to USB-Serial-JTAG. Only the OTG state is
 *          changed, so a chip whose eFuse choice is in force is left alone.
 */
static void phy_back_to_serial_jtag(void)
{
    const uint32_t conf = REG_READ(RTC_CNTL_USB_CONF_REG);
    /* Software selection on and pointing at USB-OTG: point it back. */
    if ((conf & RTC_CNTL_SW_HW_USB_PHY_SEL) != 0u && (conf & RTC_CNTL_SW_USB_PHY_SEL) != 0u) {
        REG_CLR_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
    }
}

/**
 * @brief Forget the updater's "USB was running" mark when this boot does not
 *        start the updater.
 *
 * @details BOOT_HANDOFF_F_USB_ACTIVE tells the updater that a panic or watchdog
 *          was its own (the next updater run then hands over at once instead of
 *          looking for a drive again). If the bootloader sends such a reset to
 *          the flight program instead, the mark would outlive the updater and
 *          make a later crash of an unconfirmed flight program look like the
 *          updater's own, cutting its 10 s look for a drive. So it is cleared
 *          here whenever the chosen partition is not the factory one. Reason,
 *          detail and every other flag (VIA_UPDATER, INSTALLED) are kept as
 *          record_boot() wrote them.
 */
static void forget_updater_usb_mark(void)
{
    boot_handoff_t cur;
    /* Only a valid record that carries the mark needs a rewrite. */
    if (!boot_handoff_read(&cur)) {
        return;
    }
    const uint8_t flags = boot_handoff_flags(cur.value);
    if ((flags & BOOT_HANDOFF_F_USB_ACTIVE) == 0u) {
        return;
    }
    /* Reseal with the one bit cleared; the check word covers the change. */
    boot_handoff_seal(&cur, boot_handoff_rom_reason(cur.value),
                      (uint8_t)(flags & (uint8_t)~BOOT_HANDOFF_F_USB_ACTIVE), cur.detail);
    if (!boot_handoff_write(&cur)) {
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
    /* 1. Hardware initialization. */
    if (bootloader_init() != ESP_OK) {
        bootloader_reset();
    }

    /* 2. Why this boot happened, recorded before anything else can change it. */
    const soc_reset_reason_t rom_reason = esp_rom_get_reset_reason(0);
    record_boot((uint8_t)rom_reason);

    /* 2.1 A crash of the updater's USB host leaves the PHY on USB-OTG. */
    phy_back_to_serial_jtag();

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
    } else {
        boot_index = bootloader_utility_get_selected_boot_partition(&bs);
        if (boot_index == INVALID_INDEX) {
            /* Unrecoverable (otadata unreadable): the IDF resets too. */
            bootloader_reset();
        }
    }
    /* The flight program (or anything but the updater) is next: the updater's
     * USB mark of an earlier run no longer describes the coming program.     */
    if (boot_index != FACTORY_INDEX) {
        forget_updater_usb_mark();
    }
    /* Silent at the shipped WARN level: this runs before every flight boot. */
    ESP_LOGI(TAG, "LidarAGL boot: reset 0x%02x, index %d", (unsigned)rom_reason, boot_index);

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
