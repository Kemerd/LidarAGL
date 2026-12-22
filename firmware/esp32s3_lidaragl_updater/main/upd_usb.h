/**
 * @file    upd_usb.h
 * @brief   LidarAGL updater: the USB drive (host stack, MSC, FAT mount, PHY).
 *
 * @details One drive at a time on the internal full-speed PHY. The host stack
 *          is started once per updater run and torn down before every
 *          restart (upd_usb_stop()), which also gives the internal PHY back to
 *          USB-Serial-JTAG: its select bits sit in RTC_CNTL_USB_CONF_REG, in
 *          the RTC domain, and outlive a software reset.
 */
#ifndef LIDARAGL_UPD_USB_H
#define LIDARAGL_UPD_USB_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Where the drive's FAT volume appears in the VFS. */
#define UPD_MOUNT_POINT "/usb"

/*  Once a device has signalled attach, how long it may take to enumerate and
 *  show itself as a mass-storage device (debounce 250 ms + reset 30 + 30 ms +
 *  descriptors, CONFIG_USB_HOST_* defaults, plus a slow drive's margin).
 *  This wait happens only when something is physically attached.            */
#define UPD_ENUM_TIMEOUT_MS  4000u

/** Outcome of a look for a drive. */
typedef enum {
    UPD_LOOK_NO_DRIVE = 0,  /**< nothing signalled attach before the deadline */
    UPD_LOOK_MOUNTED,       /**< a mass-storage drive is mounted at UPD_MOUNT_POINT */
    UPD_LOOK_NOT_USABLE,    /**< something attached but is no FAT drive we can use */
} upd_look_t;

/**
 * @brief Install the USB host library, its event task and the MSC driver.
 * @return ESP_OK, or the first failing call's error (everything undone).
 */
esp_err_t upd_usb_start(void);

/**
 * @brief Look for a drive until @p deadline_us (esp_timer time), then, if one
 *        attached, wait for it to enumerate and mount it.
 * @param deadline_us  esp_timer_get_time() value to stop at; INT64_MAX = never.
 * @param feed_wdt     reset the calling task's watchdog while waiting.
 * @return what was found.
 */
upd_look_t upd_usb_look(int64_t deadline_us, bool feed_wdt);

/**
 * @brief Wait until the attached device is gone (unplugged), at most
 *        @p timeout_ms (UINT32_MAX = no limit). Used after a session so the
 *        same drive is not worked again and again while the updater waits.
 * @return true if it is gone.
 */
bool upd_usb_wait_removed(uint32_t timeout_ms, bool feed_wdt);

/** @brief Drive description for result.txt ("" before a mount). */
const char *upd_usb_drive_text(void);

/**
 * @brief Unmount the FAT volume and release the MSC device (if any).
 *        Safe to call more than once.
 */
void upd_usb_unmount(void);

/**
 * @brief Tear the whole host stack down and give the PHY back to
 *        USB-Serial-JTAG. Safe to call more than once, and without a start.
 */
void upd_usb_stop(void);

/**
 * @brief Route the internal PHY to USB-Serial-JTAG and check the RTC select
 *        bits; writes them directly if the driver path did not.
 * @return true if RTC_CNTL_USB_CONF_REG reads back as USB-Serial-JTAG.
 */
bool upd_usb_phy_to_serial_jtag(void);

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_UPD_USB_H */
