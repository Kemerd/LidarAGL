/**
 * @file    esp_err.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_common/include/esp_err.h`.
 *
 * @details Error type, the codes the firmware and the modelled drivers use (values
 *          copied from the IDF header), `esp_err_to_name()` (CONFIG_ESP_ERR_TO_NAME_LOOKUP
 *          is set in the flown sdkconfig, line 1180) and `ESP_ERROR_CHECK` in its
 *          CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_ENABLE form. The NDEBUG variant is
 *          deliberately absent: the flown image keeps assertions on.
 */
#ifndef FWHOST_ESP_ERR_H
#define FWHOST_ESP_ERR_H

#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int esp_err_t;

/* ---- Generic codes (esp_err.h) ------------------------------------------- */
#define ESP_OK          0       /*!< esp_err_t value indicating success (no error) */
#define ESP_FAIL        -1      /*!< Generic esp_err_t code indicating failure */

#define ESP_ERR_NO_MEM              0x101   /*!< Out of memory */
#define ESP_ERR_INVALID_ARG         0x102   /*!< Invalid argument */
#define ESP_ERR_INVALID_STATE       0x103   /*!< Invalid state */
#define ESP_ERR_INVALID_SIZE        0x104   /*!< Invalid size */
#define ESP_ERR_NOT_FOUND           0x105   /*!< Requested resource not found */
#define ESP_ERR_NOT_SUPPORTED       0x106   /*!< Operation or feature not supported */
#define ESP_ERR_TIMEOUT             0x107   /*!< Operation timed out */
#define ESP_ERR_INVALID_RESPONSE    0x108   /*!< Received response was invalid */
#define ESP_ERR_INVALID_CRC         0x109   /*!< CRC or checksum was invalid */
#define ESP_ERR_INVALID_VERSION     0x10A   /*!< Version was invalid */
#define ESP_ERR_INVALID_MAC         0x10B   /*!< MAC address was invalid */
#define ESP_ERR_NOT_FINISHED        0x10C   /*!< Operation has not fully completed */
#define ESP_ERR_NOT_ALLOWED         0x10D   /*!< Operation is not allowed */

#define ESP_ERR_WIFI_BASE           0x3000  /*!< Starting number of WiFi error codes */
#define ESP_ERR_MESH_BASE           0x4000  /*!< Starting number of MESH error codes */
#define ESP_ERR_FLASH_BASE          0x6000  /*!< Starting number of flash error codes */
#define ESP_ERR_HW_CRYPTO_BASE      0xc000  /*!< Starting number of HW cryptography module error codes */
#define ESP_ERR_MEMPROT_BASE        0xd000  /*!< Starting number of Memory Protection API error codes */

/**
 * @brief  Name of an error code, as the IDF lookup table returns it.
 * @param  code  Any esp_err_t.
 * @return Static string; "UNKNOWN ERROR" for codes outside the table (IDF text).
 */
const char *esp_err_to_name(esp_err_t code);

/**
 * @brief  The failure path of ESP_ERROR_CHECK. Prints the IDF text and calls
 *         abort(), which on the chip is a panic and a reset (ESP_RST_PANIC).
 */
void _esp_error_check_failed(esp_err_t rc, const char *file, int line,
                             const char *function, const char *expression)
    __attribute__((__noreturn__));

/*  ESP_ERROR_CHECK exactly as esp_err.h defines it with assertions enabled.
 *  __ASSERT_FUNC is newlib's spelling of the enclosing function name.        */
#ifndef __ASSERT_FUNC
#define __ASSERT_FUNC __func__
#endif
#define ESP_ERROR_CHECK(x) do {                                         \
        esp_err_t err_rc_ = (x);                                        \
        if (__builtin_expect(err_rc_ != ESP_OK, 0)) {                   \
            _esp_error_check_failed(err_rc_, __FILE__, __LINE__,        \
                                    __ASSERT_FUNC, #x);                 \
        }                                                               \
    } while(0)

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_ERR_H */
