/**
 * @file    reset_reasons.h
 * @brief   Host shim of ESP-IDF 6.0.1
 *          `components/soc/esp32s3/include/soc/reset_reasons.h`: the ESP32-S3
 *          ROM reset reasons (soc_reset_reason_t), values copied from the IDF.
 *
 * @details boot_handoff.h checks its own copies of three of them against this
 *          enum at compile time; src/fwh_boot.c uses them for the ROM reason
 *          the bootloader sees at each modelled reset.
 */
#ifndef FWHOST_SOC_RESET_REASONS_H
#define FWHOST_SOC_RESET_REASONS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RESET_REASON_CHIP_POWER_ON   = 0x01, // Power on reset
    RESET_REASON_CHIP_BROWN_OUT  = 0x01, // VDD voltage is not stable and resets the chip
    RESET_REASON_CHIP_SUPER_WDT  = 0x01, // Super watch dog resets the chip
    RESET_REASON_CORE_SW         = 0x03, // Software resets the digital core by RTC_CNTL_SW_SYS_RST
    RESET_REASON_CORE_DEEP_SLEEP = 0x05, // Deep sleep reset the digital core
    RESET_REASON_CORE_MWDT0      = 0x07, // Main watch dog 0 resets digital core
    RESET_REASON_CORE_MWDT1      = 0x08, // Main watch dog 1 resets digital core
    RESET_REASON_CORE_RTC_WDT    = 0x09, // RTC watch dog resets digital core
    RESET_REASON_CPU0_MWDT0      = 0x0B, // Main watch dog 0 resets CPU 0
    RESET_REASON_CPU1_MWDT0      = 0x0B, // Main watch dog 0 resets CPU 1
    RESET_REASON_CPU0_SW         = 0x0C, // Software resets CPU 0 by RTC_CNTL_SW_PROCPU_RST
    RESET_REASON_CPU1_SW         = 0x0C, // Software resets CPU 1 by RTC_CNTL_SW_APPCPU_RST
    RESET_REASON_CPU0_RTC_WDT    = 0x0D, // RTC watch dog resets CPU 0
    RESET_REASON_CPU1_RTC_WDT    = 0x0D, // RTC watch dog resets CPU 1
    RESET_REASON_SYS_BROWN_OUT   = 0x0F, // VDD voltage is not stable and resets the digital core
    RESET_REASON_SYS_RTC_WDT     = 0x10, // RTC watch dog resets digital core and rtc module
    RESET_REASON_CPU0_MWDT1      = 0x11, // Main watch dog 1 resets CPU 0
    RESET_REASON_CPU1_MWDT1      = 0x11, // Main watch dog 1 resets CPU 1
    RESET_REASON_SYS_SUPER_WDT   = 0x12, // Super watch dog resets the digital core and rtc module
    RESET_REASON_SYS_CLK_GLITCH  = 0x13, // Glitch on clock resets the digital core and rtc module
    RESET_REASON_CORE_EFUSE_CRC  = 0x14, // eFuse CRC error resets the digital core
    RESET_REASON_CORE_USB_UART   = 0x15, // USB UART resets the digital core
    RESET_REASON_CORE_USB_JTAG   = 0x16, // USB JTAG resets the digital core
    RESET_REASON_CORE_PWR_GLITCH = 0x17, // Glitch on power resets the digital core
} soc_reset_reason_t;

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_SOC_RESET_REASONS_H */
