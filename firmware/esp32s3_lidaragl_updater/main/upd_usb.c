/**
 * @file    upd_usb.c
 * @brief   LidarAGL updater: the USB drive. See upd_usb.h.
 *
 * @details Built on the managed components espressif/usb 1.6.1 (USB host
 *          library) and espressif/usb_host_msc 1.3.1 (mass storage, FAT via
 *          msc_host_vfs_register(); on IDF 6.0.1 that component registers its
 *          own SCSI diskio, since its block-device path needs 6.0.4).
 *
 *          Tasks:
 *            - "usb_lib": runs usb_host_lib_handle_events() until upd_usb_stop()
 *              asks it to finish and every device is freed;
 *            - "USB MSC": the MSC driver's own client task (created by
 *              msc_host_install), which calls msc_event_cb() below;
 *            - the caller (app_main): looks, mounts, reads and writes files.
 *
 *          Attach detection: the hub driver reports a device only after its
 *          debounce and enumeration, about 0.3 s after the device pulled D+
 *          up. To end the look as soon as the USB 2.0 attach window allows,
 *          the root port's connect status is read straight from the USB-DWC
 *          host port register (HPRT.PrtConnSts, hal/usb_dwc_ll.h), read only,
 *          while the host library owns the controller.
 */
#include "upd_usb.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_intr_alloc.h"
#include "esp_task_wdt.h"
#include "esp_system.h"
#include "usb/usb_host.h"
#include "usb/msc_host.h"
#include "usb/msc_host_vfs.h"
#include "esp_private/usb_phy.h"
#include "hal/usb_dwc_ll.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

static const char *TAG = "upd";

/* ---------------------------------------------------------------------------
 *  State. Written by the caller's task except where noted.
 * ---------------------------------------------------------------------------*/
#define EV_MSC_CONNECTED  BIT0   /* set by the MSC task: a drive enumerated   */
#define EV_MSC_GONE       BIT1   /* set by the MSC task: our drive vanished   */
#define EV_LIB_DONE       BIT2   /* set by usb_lib as it exits                */

#define LIB_TASK_STACK    4096u
#define LIB_TASK_PRIO     5
#define MSC_TASK_STACK    4096u
#define MSC_TASK_PRIO     5
#define LIB_STOP_WAIT_MS  1000u  /* longest wait for the lib task to finish  */
#define POLL_FAST_MS      10u    /* look with a deadline: 10 ms resolution    */
#define POLL_SLOW_MS      100u   /* look or wait with no deadline             */

static EventGroupHandle_t       s_events;
static volatile bool            s_host_installed;
static volatile bool            s_msc_installed;
static volatile bool            s_stop_req;      /* read by usb_lib            */
static volatile uint8_t         s_msc_addr;      /* written by the MSC task    */
static msc_host_device_handle_t s_dev;
static msc_host_vfs_handle_t    s_vfs;
static bool                     s_shutdown_registered;
static char                     s_drive_text[96];

/* ===========================================================================
 *  PHY select (RTC domain)
 * ===========================================================================*/

/**
 * @brief Is the internal PHY routed to USB-Serial-JTAG?
 *
 * @details RTC_CNTL_USB_CONF_REG (soc/rtc_cntl_reg.h): with SW_HW_USB_PHY_SEL
 *          clear the eFuse decides (USB-Serial-JTAG on an unburned chip); with
 *          it set, SW_USB_PHY_SEL 0 means USB-Serial-JTAG, 1 means USB-OTG
 *          (hal/usb_serial_jtag_ll.h, usb_serial_jtag_ll_phy_enable_external).
 */
static bool phy_is_serial_jtag(void)
{
    const uint32_t conf = REG_READ(RTC_CNTL_USB_CONF_REG);
    const bool sw_ctrl  = (conf & RTC_CNTL_SW_HW_USB_PHY_SEL) != 0u;
    const bool to_otg   = (conf & RTC_CNTL_SW_USB_PHY_SEL) != 0u;
    return !(sw_ctrl && to_otg);
}

/** @brief Write the RTC select bits for USB-Serial-JTAG directly. */
static void phy_rtc_select_serial_jtag(void)
{
    /* Software control on, PHY to USB-Serial-JTAG: the state
     * usb_serial_jtag_ll_phy_enable_external(false) leaves behind.           */
    REG_SET_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);
    REG_CLR_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
}

/**
 * @brief Shutdown handler: runs inside esp_restart(), after any code path
 *        that forgot upd_usb_stop(). Register writes only (no allocation).
 */
static void phy_shutdown_handler(void)
{
    if (!phy_is_serial_jtag()) {
        phy_rtc_select_serial_jtag();
    }
}

bool upd_usb_phy_to_serial_jtag(void)
{
    /* With the host stack still up the PHY is in use: only the direct write
     * below can help, and only right before a restart.                       */
    if (!s_host_installed) {
        usb_phy_handle_t   phy = NULL;
        usb_phy_config_t   cfg = {
            .controller  = USB_PHY_CTRL_SERIAL_JTAG,
            .target      = USB_PHY_TARGET_INT,
            .otg_mode    = USB_PHY_MODE_DEFAULT,
            .otg_speed   = USB_PHY_SPEED_UNDEFINED,
            .ext_io_conf = NULL,
            .otg_io_conf = NULL,
        };
        /* The IDF's own route: usb_new_phy() calls
         * usb_serial_jtag_hal_phy_set_external(false) and enables the pads.   */
        esp_err_t err = usb_new_phy(&cfg, &phy);
        if (err == ESP_OK && phy != NULL) {
            /* Deleting only drops the pull override and the OTG bus clock;
             * the select bits stay where usb_new_phy() put them.             */
            err = usb_del_phy(phy);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "usb_del_phy: %s", esp_err_to_name(err));
            }
        } else {
            ESP_LOGW(TAG, "usb_new_phy(serial-jtag): %s", esp_err_to_name(err));
        }
    }
    /* Check the register itself, and set it by hand if it is still wrong. */
    if (!phy_is_serial_jtag()) {
        phy_rtc_select_serial_jtag();
    }
    return phy_is_serial_jtag();
}

/* ===========================================================================
 *  Tasks and callbacks
 * ===========================================================================*/

/**
 * @brief USB host library event loop.
 * @details Ends when upd_usb_stop() has asked for it and every device is freed
 *          (usb_host_device_free_all() returns ESP_OK, or ALL_FREE arrives
 *          after ESP_ERR_NOT_FINISHED), or when the library is gone.
 */
static void usb_lib_task(void *arg)
{
    (void)arg;
    bool all_free = false;
    for (;;) {
        uint32_t  flags = 0;
        esp_err_t err   = usb_host_lib_handle_events(portMAX_DELAY, &flags);
        /* Not installed any more: nothing left to serve. */
        if (err == ESP_ERR_INVALID_STATE) {
            break;
        }
        if ((flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) != 0u) {
            all_free = true;
        }
        if (!s_stop_req) {
            continue;
        }
        /* Stop requested: free what is left, then leave once it is freed. */
        if (all_free) {
            break;
        }
        err = usb_host_device_free_all();
        if (err == ESP_OK) {
            break;
        }
        if (err != ESP_ERR_NOT_FINISHED) {
            /* A client is still registered: nothing more this task can do. */
            ESP_LOGW(TAG, "usb_host_device_free_all: %s", esp_err_to_name(err));
            break;
        }
    }
    if (s_events != NULL) {
        xEventGroupSetBits(s_events, EV_LIB_DONE);
    }
    vTaskDelete(NULL);
}

/**
 * @brief MSC driver callback (runs in the MSC driver's task).
 * @details Only records the event; the caller's task does the work, as the
 *          component README asks (install the device after the event).
 */
static void msc_event_cb(const msc_host_event_t *event, void *arg)
{
    (void)arg;
    if (event == NULL || s_events == NULL) {
        return;
    }
    if (event->event == MSC_DEVICE_CONNECTED) {
        s_msc_addr = event->device.address;
        xEventGroupSetBits(s_events, EV_MSC_CONNECTED);
    } else if (event->event == MSC_DEVICE_DISCONNECTED) {
        xEventGroupSetBits(s_events, EV_MSC_GONE);
    }
}

/* ===========================================================================
 *  Start / stop
 * ===========================================================================*/

esp_err_t upd_usb_start(void)
{
    if (s_host_installed) {
        return ESP_OK;
    }
    /* One event group for the whole run; created once, never deleted. */
    if (s_events == NULL) {
        s_events = xEventGroupCreate();
        if (s_events == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    xEventGroupClearBits(s_events, EV_MSC_CONNECTED | EV_MSC_GONE | EV_LIB_DONE);
    s_stop_req = false;
    s_drive_text[0] = '\0';

    /* Any esp_restart() from here on puts the PHY back first. */
    if (!s_shutdown_registered) {
        esp_err_t herr = esp_register_shutdown_handler(phy_shutdown_handler);
        s_shutdown_registered = (herr == ESP_OK);
        if (herr != ESP_OK) {
            ESP_LOGW(TAG, "shutdown handler: %s", esp_err_to_name(herr));
        }
    }

    /* Host library on the internal PHY; the root port powers up at once, so
     * an attached drive is seen as soon as it pulls D+ up.                   */
    const usb_host_config_t host_cfg = {
        .skip_phy_setup      = false,
        .root_port_unpowered = false,
        .intr_flags          = ESP_INTR_FLAG_LEVEL1,
        .enum_filter_cb      = NULL,
        .peripheral_map      = 0,
        .fsls_only           = false,
    };
    esp_err_t err = usb_host_install(&host_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install: %s", esp_err_to_name(err));
        return err;
    }
    s_host_installed = true;

    /* Library event loop. */
    if (xTaskCreatePinnedToCore(usb_lib_task, "usb_lib", LIB_TASK_STACK, NULL, LIB_TASK_PRIO,
                                NULL, tskNO_AFFINITY) != pdPASS) {
        ESP_LOGE(TAG, "usb_lib task: no memory");
        (void)usb_host_uninstall();
        s_host_installed = false;
        return ESP_ERR_NO_MEM;
    }

    /* Mass-storage client with its own event task. */
    const msc_host_driver_config_t msc_cfg = {
        .create_backround_task = true,
        .task_priority         = MSC_TASK_PRIO,
        .stack_size            = MSC_TASK_STACK,
        .core_id               = tskNO_AFFINITY,
        .callback              = msc_event_cb,
        .callback_arg          = NULL,
    };
    err = msc_host_install(&msc_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "msc_host_install: %s", esp_err_to_name(err));
        upd_usb_stop();
        return err;
    }
    s_msc_installed = true;
    return ESP_OK;
}

void upd_usb_unmount(void)
{
    /* FAT first, then the device, as the component README orders it. */
    if (s_vfs != NULL) {
        esp_err_t err = msc_host_vfs_unregister(s_vfs);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "msc_host_vfs_unregister: %s", esp_err_to_name(err));
        }
        s_vfs = NULL;
    }
    if (s_dev != NULL) {
        esp_err_t err = msc_host_uninstall_device(s_dev);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "msc_host_uninstall_device: %s", esp_err_to_name(err));
        }
        s_dev = NULL;
    }
}

void upd_usb_stop(void)
{
    upd_usb_unmount();

    /* The MSC client goes first: its deregistration is what lets the library
     * free its devices.                                                       */
    if (s_msc_installed) {
        esp_err_t err = msc_host_uninstall();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "msc_host_uninstall: %s", esp_err_to_name(err));
        } else {
            s_msc_installed = false;
        }
    }

    /* Ask the library task to finish, wait a bounded time, then uninstall. */
    if (s_host_installed) {
        s_stop_req = true;
        (void)usb_host_lib_unblock();
        if (s_events != NULL) {
            (void)xEventGroupWaitBits(s_events, EV_LIB_DONE, pdFALSE, pdTRUE,
                                      pdMS_TO_TICKS(LIB_STOP_WAIT_MS));
        }
        esp_err_t err = usb_host_uninstall();
        if (err == ESP_OK) {
            s_host_installed = false;
        } else {
            ESP_LOGW(TAG, "usb_host_uninstall: %s", esp_err_to_name(err));
        }
    }

    /* Always: the PC must find its serial port again after the restart. */
    if (!upd_usb_phy_to_serial_jtag()) {
        ESP_LOGE(TAG, "PHY select still on USB-OTG");
    }
}

/* ===========================================================================
 *  Looking and mounting
 * ===========================================================================*/

/** @brief Root port connect status (only while the host library is installed). */
static bool port_connected(void)
{
    if (!s_host_installed) {
        return false;
    }
    return usb_dwc_ll_hprt_get_conn_status(USB_DWC_LL_GET_HW(0));
}

/** @brief Reset the task watchdog if asked to (no-op when not subscribed). */
static void feed(bool feed_wdt)
{
    if (feed_wdt) {
        (void)esp_task_wdt_reset();
    }
}

/**
 * @brief Copy a wide string descriptor to ASCII ('?' for anything else).
 */
static void wide_to_ascii(const wchar_t *in, size_t in_len, char *out, size_t n)
{
    if (out == NULL || n == 0u) {
        return;
    }
    size_t k = 0;
    for (size_t i = 0; in != NULL && i < in_len && in[i] != 0 && k + 1u < n; ++i) {
        const wchar_t c = in[i];
        out[k++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    out[k] = '\0';
}

/**
 * @brief Install the enumerated MSC device and mount its FAT volume.
 * @return ESP_OK with the volume at UPD_MOUNT_POINT, or an error (undone).
 */
static esp_err_t mount_device(uint8_t addr)
{
    /* SCSI INQUIRY, ready wait and capacity happen inside the install. */
    esp_err_t err = msc_host_install_device(addr, &s_dev);
    if (err != ESP_OK || s_dev == NULL) {
        ESP_LOGW(TAG, "msc_host_install_device: %s", esp_err_to_name(err));
        s_dev = NULL;
        return (err != ESP_OK) ? err : ESP_FAIL;
    }

    /* What the drive says it is, for result.txt. */
    msc_host_device_info_t info;
    memset(&info, 0, sizeof info);
    if (msc_host_get_device_info(s_dev, &info) == ESP_OK) {
        char product[MSC_STR_DESC_SIZE + 1];
        wide_to_ascii(info.iProduct, MSC_STR_DESC_SIZE, product, sizeof product);
        const unsigned long long bytes = (unsigned long long)info.sector_count * info.sector_size;
        (void)snprintf(s_drive_text, sizeof s_drive_text, "%04X:%04X \"%s\" %llu MB",
                       (unsigned)info.idVendor, (unsigned)info.idProduct, product,
                       bytes / (1024ull * 1024ull));
    }

    /* Never format: the drive belongs to the owner. */
    const esp_vfs_fat_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 3,
        .allocation_unit_size   = 0,
    };
    err = msc_host_vfs_register(s_dev, UPD_MOUNT_POINT, &mount_cfg, &s_vfs);
    if (err != ESP_OK || s_vfs == NULL) {
        ESP_LOGW(TAG, "mount (FAT16/FAT32 needed): %s", esp_err_to_name(err));
        s_vfs = NULL;
        upd_usb_unmount();
        return (err != ESP_OK) ? err : ESP_FAIL;
    }
    return ESP_OK;
}

upd_look_t upd_usb_look(int64_t deadline_us, bool feed_wdt)
{
    if (!s_host_installed || !s_msc_installed || s_events == NULL) {
        return UPD_LOOK_NO_DRIVE;
    }
    if (s_vfs != NULL) {
        return UPD_LOOK_MOUNTED;
    }

    /* Phase 1: until the deadline, watch for the attach signal (or for an
     * enumerated drive, which means it attached earlier).                    */
    const uint32_t step_ms  = (deadline_us == INT64_MAX) ? POLL_SLOW_MS : POLL_FAST_MS;
    bool           attached = false;
    for (;;) {
        const EventBits_t bits = xEventGroupGetBits(s_events);
        if ((bits & EV_MSC_CONNECTED) != 0u || port_connected()) {
            attached = true;
            break;
        }
        const int64_t now = esp_timer_get_time();
        if (now >= deadline_us) {
            break;
        }
        /* Sleep until the next poll, or less if the deadline is nearer. */
        int64_t wait_us = (int64_t)step_ms * 1000;
        if (deadline_us - now < wait_us) {
            wait_us = deadline_us - now;
        }
        TickType_t ticks = pdMS_TO_TICKS((uint32_t)((wait_us + 999) / 1000));
        if (ticks == 0) {
            ticks = 1;
        }
        (void)xEventGroupWaitBits(s_events, EV_MSC_CONNECTED, pdFALSE, pdFALSE, ticks);
        feed(feed_wdt);
    }
    if (!attached) {
        return UPD_LOOK_NO_DRIVE;
    }

    /* Phase 2: something is there. Give it time to enumerate as a drive. */
    ESP_LOGI(TAG, "device attached");
    const int64_t enum_deadline = esp_timer_get_time() + (int64_t)UPD_ENUM_TIMEOUT_MS * 1000;
    bool          is_msc        = false;
    while (esp_timer_get_time() < enum_deadline) {
        const EventBits_t bits = xEventGroupWaitBits(s_events, EV_MSC_CONNECTED, pdTRUE, pdFALSE,
                                                     pdMS_TO_TICKS(POLL_SLOW_MS));
        feed(feed_wdt);
        if ((bits & EV_MSC_CONNECTED) != 0u) {
            is_msc = true;
            break;
        }
    }
    if (!is_msc) {
        ESP_LOGW(TAG, "attached device is not a mass-storage drive");
        return UPD_LOOK_NOT_USABLE;
    }

    /* Phase 3: mount it. A GONE from an earlier drive no longer applies. */
    xEventGroupClearBits(s_events, EV_MSC_GONE);
    if (mount_device(s_msc_addr) != ESP_OK) {
        return UPD_LOOK_NOT_USABLE;
    }
    ESP_LOGI(TAG, "drive mounted: %s", s_drive_text);
    return UPD_LOOK_MOUNTED;
}

bool upd_usb_wait_removed(uint32_t timeout_ms, bool feed_wdt)
{
    if (!s_host_installed) {
        return true;
    }
    /* The root port's connect bit is the one signal that covers every kind of
     * device, mounted or not.                                                */
    const int64_t start = esp_timer_get_time();
    while (port_connected()) {
        if (timeout_ms != UINT32_MAX &&
            esp_timer_get_time() - start >= (int64_t)timeout_ms * 1000) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_SLOW_MS));
        feed(feed_wdt);
    }
    /* Any connect event of the old device is stale now. */
    if (s_events != NULL) {
        xEventGroupClearBits(s_events, EV_MSC_CONNECTED | EV_MSC_GONE);
    }
    return true;
}

const char *upd_usb_drive_text(void)
{
    return s_drive_text;
}
