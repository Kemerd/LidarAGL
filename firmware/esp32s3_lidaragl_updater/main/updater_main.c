/**
 * @file    updater_main.c
 * @brief   LidarAGL USB-drive updater (factory partition, D-089, v1.70).
 *
 * @details The bootloader starts this program on every chip power-on, and on
 *          other resets only when the flight program in ota_0 could not or may
 *          not boot (DESIGN.md, "Who boots"). Its jobs, chosen by the pure
 *          upd_boot_mode():
 *
 *            power-on               look for a drive until about 1.1 s after
 *                                   power-on, run a session if one attached,
 *                                   then hand over;
 *            first install          select ota_0, restart at once;
 *            restart, no crash      hand over at once (no USB at all);
 *            crash of the flight    look for a drive for 10 s, then hand over;
 *            program
 *            no flight program      wait for a drive for as long as it takes.
 *
 *          THE NO-DRIVE POWER-ON PATH IS FLIGHT-CRITICAL: the box may be
 *          restarting in the air. It does nothing but start the USB host, check
 *          ota_0 while the attach window runs, tear USB down and restart. It
 *          logs three lines. Expected reset-to-handover time, about 1.15 s:
 *            - the attach window ends 1.1 s after power-on by the RTC counter
 *              (esp_rtc_get_time_us(), which counts from chip power-up). It
 *              rests on USB 2.0 section 7.1.7.3 (a device signals attach within
 *              1 s of VBUS) and on VBUS coming up with the box: the Super Mini's
 *              5V pad IS the USB-C VBUS, with no diode (docs/datasheets/
 *              SOURCES.md E1, a secondary source). The ota_0 check (one SHA-256
 *              pass over a ~1.1 MB image) runs inside that window;
 *            - the USB teardown: milliseconds with no device, bounded at 1 s
 *              (LIB_STOP_WAIT_MS, upd_usb.c);
 *            - console lines while the PHY is on USB-OTG cannot drain: the
 *              USB-Serial-JTAG console waits at most 50 ms once, then drops
 *              (TX_FLUSH_TIMEOUT_US, esp_driver_usb_serial_jtag);
 *            - when ota_0 is not VALID, one otadata sector erase and write
 *              (esp_ota_set_boot_partition(), after its own image check).
 *          Then the bootloader starts the flight program after checking its
 *          image once more. None of these times has been measured on hardware.
 */
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_rtc_time.h"
#include "upd_logic.h"
#include "upd_usb.h"
#include "upd_handoff.h"
#include "upd_session.h"

static const char *TAG = "upd";

/*  A drive already attached is seen at once, but the root port needs a moment
 *  after power-up to report it: the shortest look, even if boot was slow.    */
#define MIN_LOOK_MS        50u
/*  An RTC counter reading above this is not a fresh power-on's (RTC memory
 *  kept an old calibration state through a short dip): fall back.           */
#define RTC_PLAUSIBLE_MS   3000u
/*  When the USB host will not start and the updater must stay, retry this often. */
#define USB_RETRY_MS       1000u

/**
 * @brief esp_timer time at which the power-on look ends: UPD_ATTACH_WINDOW_MS
 *        after power-on, measured by the RTC counter (which starts at chip
 *        power-on), never less than MIN_LOOK_MS from now.
 */
static int64_t power_on_deadline_us(void)
{
    const int64_t now = esp_timer_get_time();
    int64_t       since_power_on = (int64_t)esp_rtc_get_time_us();
    /* Implausible readings fall back to "power-on was at app start", which
     * can only make the look longer by the boot time, never shorter.         */
    if (since_power_on < now || since_power_on > (int64_t)RTC_PLAUSIBLE_MS * 1000) {
        since_power_on = now;
    }
    int64_t remaining = (int64_t)UPD_ATTACH_WINDOW_MS * 1000 - since_power_on;
    if (remaining < (int64_t)MIN_LOOK_MS * 1000) {
        remaining = (int64_t)MIN_LOOK_MS * 1000;
    }
    return now + remaining;
}

/**
 * @brief Start the USB host, marking the boot record first so a crash while
 *        USB runs is known to be the updater's own.
 * @return true if the host stack is up.
 */
static bool start_usb(void)
{
    if (!upd_record_flags(BOOT_HANDOFF_F_USB_ACTIVE, 0u)) {
        ESP_LOGW(TAG, "boot record: USB flag not stored");
    }
    const esp_err_t err = upd_usb_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "USB host did not start: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

void app_main(void)
{
    /* The IDF stays at WARN; this program's own lines are INFO. */
    esp_log_level_set(TAG, ESP_LOG_INFO);

    /* A hung drive or stack must never hold the box: the task watchdog
     * (CONFIG_ESP_TASK_WDT_PANIC) resets it, and the bootloader then takes
     * the normal path to the flight program.                                 */
    const esp_err_t wdt_err = esp_task_wdt_add(NULL);
    const bool      feed    = (wdt_err == ESP_OK);
    if (!feed) {
        ESP_LOGW(TAG, "task watchdog: %s", esp_err_to_name(wdt_err));
    }

    /* Why we are here. */
    boot_handoff_t rec;
    (void)boot_handoff_read(&rec);
    const upd_reset_kind_t reset = upd_reset_kind(&rec);

    /* On a power-on the look starts first and ota_0 is checked while the
     * attach window runs; otherwise the check decides whether to look.       */
    bool    usb_up   = false;
    int64_t deadline = INT64_MAX;
    if (reset == UPD_RESET_POWER_ON) {
        deadline = power_on_deadline_us();
        usb_up   = start_usb();
    }
    upd_slot_state_t state    = upd_slot_state();
    bool             image_ok = upd_slot_verify(NULL);
    const upd_mode_t mode     = upd_boot_mode(reset, state, image_ok);
    ESP_LOGI(TAG, "%s; %s; ota_0 %s, %s", upd_reset_kind_text(reset), upd_mode_text(mode),
             upd_slot_state_text(state), image_ok ? "verifies" : "does not verify");

    /* The jobs that never touch USB. */
    if (mode == UPD_MODE_FIRST_INSTALL || mode == UPD_MODE_HANDOFF_NOW) {
        (void)upd_handover(upd_handoff_action(state, image_ok), false);
        /* Returned: selection failed. Stay and wait for a drive. */
        deadline = INT64_MAX;
    } else if (mode == UPD_MODE_LOOK_THEN_HANDOFF) {
        deadline = esp_timer_get_time() + (int64_t)UPD_CRASH_LOOK_MS * 1000;
    } else if (mode == UPD_MODE_NO_FLIGHT_PROGRAM) {
        deadline = INT64_MAX;
    }
    /* Every job that reaches this point looks for a drive; the power-on job
     * started USB already and does not try twice inside its short window.    */
    if (!usb_up && mode != UPD_MODE_SESSION_THEN_HANDOFF) {
        usb_up = start_usb();
    }

    bool installed = false;
    for (;;) {
        /* Only a job that stays retries a USB host that would not start. */
        if (!usb_up && deadline == INT64_MAX) {
            usb_up = start_usb();
        }

        /* Look until the deadline (or for ever), then work any drive found. */
        upd_look_t look = UPD_LOOK_NO_DRIVE;
        if (usb_up) {
            look = upd_usb_look(deadline, feed);
        } else if (deadline == INT64_MAX) {
            vTaskDelay(pdMS_TO_TICKS(USB_RETRY_MS));
            if (feed) {
                (void)esp_task_wdt_reset();
            }
        }
        if (look == UPD_LOOK_MOUNTED) {
            const upd_session_in_t in = {
                .reset           = reset,
                .mode            = mode,
                .state_before    = state,
                .image_ok_before = image_ok,
                .feed_wdt        = feed,
            };
            upd_session_out_t out = { .installed = false };
            upd_session_run(&in, &out);
            upd_usb_unmount();
            installed = installed || out.installed;
            /* The session may have changed ota_0: look again before deciding. */
            state    = upd_slot_state();
            image_ok = upd_slot_verify(NULL);
        }

        /* Hand over whenever ota_0 verifies (rule 3). With no drive on a
         * power-on this is the only work after the look.                     */
        const upd_handoff_t action = upd_handoff_action(state, image_ok);
        if (action != UPD_HANDOFF_WAIT_FOR_DRIVE) {
            ESP_LOGI(TAG, "handover at %lld ms", (long long)(esp_timer_get_time() / 1000));
            (void)upd_handover(action, installed);
            /* Returned: selection failed; treat the slot as unbootable. */
            image_ok = false;
        }

        /* Staying: wait for a drive for as long as it takes. A drive that was
         * just worked (or could not be used) must be unplugged first, so the
         * same drive is not worked again and again.                          */
        deadline = INT64_MAX;
        if (look != UPD_LOOK_NO_DRIVE && usb_up) {
            ESP_LOGI(TAG, "waiting for the drive to be removed");
            (void)upd_usb_wait_removed(UINT32_MAX, feed);
        }
    }
}
