/**
 * @file    uart_ll.h
 * @brief   Host shim of ESP-IDF 6.0.3
 *          `components/esp_hal_uart/esp32s3/include/hal/uart_ll.h`: the UART
 *          interrupt bits only.
 *
 * @details The real header is the register-level layer of the S3 UART; the
 *          firmware needs nothing from it but the interrupt enum, whose values
 *          are the bit positions of the UART_INT_ENA register. The driver API
 *          that takes them (uart_enable_intr_mask(), driver/uart.h) is modelled
 *          in src/fwh_uart.c. Values copied from lines 42-63 of the 6.0.3 file;
 *          the 6.0.1 file the flown image was built with has the same values
 *          (`C:/esp/v6.0.1/esp-idf`, same lines).
 */
#ifndef FWHOST_HAL_UART_LL_H
#define FWHOST_HAL_UART_LL_H

#ifdef __cplusplus
extern "C" {
#endif

/** UART interrupt bits (uart_ll.h `uart_intr_t`, ESP32-S3). */
typedef enum {
    UART_INTR_RXFIFO_FULL      = (0x1 << 0),
    UART_INTR_TXFIFO_EMPTY     = (0x1 << 1),
    UART_INTR_PARITY_ERR       = (0x1 << 2),
    UART_INTR_FRAM_ERR         = (0x1 << 3),
    UART_INTR_RXFIFO_OVF       = (0x1 << 4),
    UART_INTR_DSR_CHG          = (0x1 << 5),
    UART_INTR_CTS_CHG          = (0x1 << 6),
    UART_INTR_BRK_DET          = (0x1 << 7),
    UART_INTR_RXFIFO_TOUT      = (0x1 << 8),
    UART_INTR_SW_XON           = (0x1 << 9),
    UART_INTR_SW_XOFF          = (0x1 << 10),
    UART_INTR_GLITCH_DET       = (0x1 << 11),
    UART_INTR_TX_BRK_DONE      = (0x1 << 12),
    UART_INTR_TX_BRK_IDLE      = (0x1 << 13),
    UART_INTR_TX_DONE          = (0x1 << 14),
    UART_INTR_RS485_PARITY_ERR = (0x1 << 15),
    UART_INTR_RS485_FRM_ERR    = (0x1 << 16),
    UART_INTR_RS485_CLASH      = (0x1 << 17),
    UART_INTR_CMD_CHAR_DET     = (0x1 << 18),
    UART_INTR_WAKEUP           = (0x1 << 19),
} uart_intr_t;

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_HAL_UART_LL_H */
