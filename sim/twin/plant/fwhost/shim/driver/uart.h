/**
 * @file    uart.h
 * @brief   Host shim of ESP-IDF 6.0.3 `esp_driver_uart/include/driver/uart.h`
 *          and the types from `esp_hal_uart/include/hal/uart_types.h`.
 *
 * @details The driver model (src/fwh_uart.c) follows uart.c line for line where
 *          it matters to the firmware: a 128-byte RX FIFO (SOC_UART_FIFO_LEN,
 *          sdkconfig:414), the FULL (120 bytes) and TOUT (10 symbols) interrupts,
 *          a byte ring of the requested size fed all-or-nothing from the ISR, the
 *          buffer-full stash, FIFO overflow reset, event-queue posting that drops
 *          silently when full, and the interrupt mask UART_INTR_CONFIG_FLAG, which
 *          does NOT include the frame-error interrupt: UART_FRAME_ERR is posted
 *          only after the firmware enables UART_INTR_FRAM_ERR itself with
 *          uart_enable_intr_mask().
 */
#ifndef FWHOST_DRIVER_UART_H
#define FWHOST_DRIVER_UART_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UART_PIN_NO_CHANGE      (-1)

/** UART port number (uart_types.h; the S3 has three HP UARTs). */
typedef enum {
    UART_NUM_0,                 /*!< UART port 0 */
    UART_NUM_1,                 /*!< UART port 1 */
    UART_NUM_2,                 /*!< UART port 2 */
    UART_NUM_MAX,               /*!< UART port max */
} uart_port_t;

/** Word length (uart_types.h). */
typedef enum {
    UART_DATA_5_BITS   = 0x0,
    UART_DATA_6_BITS   = 0x1,
    UART_DATA_7_BITS   = 0x2,
    UART_DATA_8_BITS   = 0x3,
    UART_DATA_BITS_MAX = 0x4,
} uart_word_length_t;

/** Stop bits (uart_types.h). */
typedef enum {
    UART_STOP_BITS_1   = 0x1,
    UART_STOP_BITS_1_5 = 0x2,
    UART_STOP_BITS_2   = 0x3,
    UART_STOP_BITS_MAX = 0x4,
} uart_stop_bits_t;

/** Parity (uart_types.h). */
typedef enum {
    UART_PARITY_DISABLE  = 0x0,
    UART_PARITY_EVEN     = 0x2,
    UART_PARITY_ODD      = 0x3
} uart_parity_t;

/** Hardware flow control (uart_types.h). */
typedef enum {
    UART_HW_FLOWCTRL_DISABLE = 0x0,
    UART_HW_FLOWCTRL_RTS     = 0x1,
    UART_HW_FLOWCTRL_CTS     = 0x2,
    UART_HW_FLOWCTRL_CTS_RTS = 0x3,
    UART_HW_FLOWCTRL_MAX     = 0x4,
} uart_hw_flowcontrol_t;

/** UART source clock (S3 clk_tree_defs.h: soc_module_clk_t values). */
typedef enum {
    UART_SCLK_APB = 4,          /*!< SOC_MOD_CLK_APB     */
    UART_SCLK_RTC = 9,          /*!< SOC_MOD_CLK_RC_FAST */
    UART_SCLK_XTAL = 11,        /*!< SOC_MOD_CLK_XTAL    */
    UART_SCLK_DEFAULT = 4,      /*!< UART_SCLK_APB       */
} uart_sclk_t;

/** Configuration (uart_types.h field order; the S3 has no LP UART). */
typedef struct {
    int baud_rate;                      /*!< UART baud rate*/
    uart_word_length_t data_bits;       /*!< UART byte size*/
    uart_parity_t parity;               /*!< UART parity mode*/
    uart_stop_bits_t stop_bits;         /*!< UART stop bits*/
    uart_hw_flowcontrol_t flow_ctrl;    /*!< UART HW flow control mode (cts/rts)*/
    uint8_t rx_flow_ctrl_thresh;        /*!< UART HW RTS threshold*/
    union {
        uart_sclk_t source_clk;         /*!< UART source clock selection */
    };
    struct {
        uint32_t allow_pd: 1;
        uint32_t backup_before_sleep: 1;
    } flags;
} uart_config_t;

/** Driver events (uart.h). */
typedef enum {
    UART_DATA,              /*!< UART data event*/
    UART_BREAK,             /*!< UART break event*/
    UART_BUFFER_FULL,       /*!< UART RX buffer full event*/
    UART_FIFO_OVF,          /*!< UART FIFO overflow event*/
    UART_FRAME_ERR,         /*!< UART RX frame error event*/
    UART_PARITY_ERR,        /*!< UART RX parity event*/
    UART_DATA_BREAK,        /*!< UART TX data and break event*/
    UART_PATTERN_DET,       /*!< UART pattern detected */
    UART_WAKEUP,            /*!< UART wakeup event */
    UART_EVENT_MAX,         /*!< UART event max index*/
} uart_event_type_t;

/** Event queue item (uart.h). */
typedef struct {
    uart_event_type_t type; /*!< UART event type */
    size_t size;            /*!< UART data size for UART_DATA event*/
    bool timeout_flag;      /*!< UART data read timeout flag for UART_DATA event */
} uart_event_t;

esp_err_t uart_driver_install(uart_port_t uart_num, int rx_buffer_size, int tx_buffer_size,
                              int queue_size, QueueHandle_t* uart_queue, int intr_alloc_flags);
esp_err_t uart_param_config(uart_port_t uart_num, const uart_config_t *uart_config);
esp_err_t _uart_set_pin6(uart_port_t uart_num, int tx_io_num, int rx_io_num, int rts_io_num,
                         int cts_io_num, int dtr_io_num, int dsr_io_num);
int uart_write_bytes(uart_port_t uart_num, const void* src, size_t size);
int uart_read_bytes(uart_port_t uart_num, void* buf, uint32_t length, uint32_t ticks_to_wait);
esp_err_t uart_flush_input(uart_port_t uart_num);

/**
 * @brief Set UART interrupt enable (uart.h; bits from hal/uart_ll.h uart_intr_t).
 *
 * @details uart.c (6.0.3 line 472, 6.0.1 line 473): records the bits in the
 *          driver's rx_int_usr_mask, clears their pending status, then unmasks
 *          them. The model supports the RX bits it simulates (RXFIFO_FULL,
 *          RXFIFO_TOUT, RXFIFO_OVF, FRAM_ERR) plus PARITY_ERR and BRK_DET, which
 *          the driver already enables and the wire model never raises.
 */
esp_err_t uart_enable_intr_mask(uart_port_t uart_num, uint32_t enable_mask);

/*  uart_set_pin() is variadic in IDF 6 (4 pins or 6 pins); the dispatch below is
 *  the header's own.                                                          */
static inline esp_err_t _uart_set_pin4(uart_port_t uart_num, int tx_io_num, int rx_io_num,
                                       int rts_io_num, int cts_io_num)
{
    return _uart_set_pin6(uart_num, tx_io_num, rx_io_num, rts_io_num, cts_io_num, -1, -1);
}
static inline esp_err_t __uart_set_pin_invalid_args__(int dummy, ...)
{
    (void)dummy;
    ESP_LOGE("uart", "Invalid number of arguments to uart_set_pin(). Expected 5 or 7 arguments.");
    return ESP_FAIL;
}
#define _GET_UART_SET_PIN_FUNC_NAME(_1, _2, _3, _4, _5, _6, _7, _FUNC_NAME, ...) _FUNC_NAME
#define uart_set_pin(...) \
    _GET_UART_SET_PIN_FUNC_NAME(__VA_ARGS__, \
            _uart_set_pin6, __uart_set_pin_invalid_args__, _uart_set_pin4, \
            __uart_set_pin_invalid_args__, __uart_set_pin_invalid_args__, __uart_set_pin_invalid_args__)(__VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_DRIVER_UART_H */
