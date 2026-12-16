/**
 * @file    usb_serial_jtag.h
 * @brief   Host shim of ESP-IDF 6.0.3
 *          `esp_driver_usb_serial_jtag/include/driver/usb_serial_jtag.h`.
 *
 * @details The USB-Serial-JTAG "side door" the bench HIL uses. Present on every
 *          run; whether a USB host is attached, and what it sends, is the world's
 *          decision. Connection status follows usb_serial_jtag_connection_monitor.c:
 *          assumed connected at boot, re-evaluated on every tick from the SOF bit,
 *          with ALLOWED_NO_SOF_TICKS = pdMS_TO_TICKS(3) = 0 at 100 Hz.
 */
#ifndef FWHOST_DRIVER_USB_SERIAL_JTAG_H
#define FWHOST_DRIVER_USB_SERIAL_JTAG_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Driver configuration (usb_serial_jtag.h). */
typedef struct {
    uint32_t tx_buffer_size;  /* Size of the buffer (in bytes) for the TX direction */
    uint32_t rx_buffer_size;  /* Size of the buffer (in bytes) for the RX direction */
} usb_serial_jtag_driver_config_t;

esp_err_t usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *usb_serial_jtag_config);
int usb_serial_jtag_read_bytes(void* buf, uint32_t length, uint32_t ticks_to_wait);
esp_err_t usb_serial_jtag_driver_uninstall(void);
bool usb_serial_jtag_is_connected(void);
bool usb_serial_jtag_is_driver_installed(void);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_DRIVER_USB_SERIAL_JTAG_H */
