/**
 * @file    sdkconfig.h
 * @brief   The CONFIG_ values of the FLOWN build, copied for the PC host.
 *
 * @details Every value below is copied from the git-ignored, read-only flown
 *          configuration `L:/Dev/LidarAGL/sdkconfig` (it overrides
 *          sdkconfig.defaults, which the real build never applies). The line
 *          number in that file is given beside each value so a reviewer can
 *          check it in one jump. Only the options that the firmware or the
 *          host's peripheral models actually read are present; an option that
 *          nothing reads is not copied, so nothing here is decorative.
 *
 *          The firmware's own `CONFIG_*`-named constants (CONFIG_POLL_MS,
 *          CONFIG_BTN_ACTIVE_LEVEL, ...) live in main/config.h and are not
 *          ESP-IDF options; they do not appear here.
 */
#ifndef FWHOST_SDKCONFIG_H
#define FWHOST_SDKCONFIG_H

/* ---- Target ------------------------------------------------------------ */
#define CONFIG_IDF_TARGET                         "esp32s3"   /* sdkconfig:648  */
#define CONFIG_IDF_TARGET_ESP32S3                 1           /* implied by 648 */
#define CONFIG_SOC_UART_FIFO_LEN                  128         /* sdkconfig:414  */
#define CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ           160         /* sdkconfig:1886 */

/* ---- FreeRTOS ------------------------------------------------------------ */
#define CONFIG_FREERTOS_HZ                        100         /* sdkconfig:2326 */
#define CONFIG_FREERTOS_MAX_TASK_NAME_LEN         16          /* sdkconfig:2342 */
#define CONFIG_FREERTOS_USE_TICKLESS_IDLE         1           /* sdkconfig:2373 */
#define CONFIG_FREERTOS_IDLE_TIME_BEFORE_SLEEP    3           /* sdkconfig:2375 */
#define CONFIG_FREERTOS_CHECK_MUTEX_GIVEN_BY_OWNER 1          /* sdkconfig:2390 */
#define CONFIG_FREERTOS_NUMBER_OF_CORES           2           /* sdkconfig:2425 */
/* CONFIG_FREERTOS_SMP is not set (sdkconfig:2322): the IDF dual-core kernel. */

/* ---- Main task ----------------------------------------------------------- */
#define CONFIG_ESP_MAIN_TASK_STACK_SIZE           6144        /* sdkconfig:1977 */
#define CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0        1           /* sdkconfig:1979 */
#define CONFIG_ESP_MAIN_TASK_AFFINITY             0x0         /* sdkconfig:1985 */

/* ---- Power management ---------------------------------------------------- */
#define CONFIG_PM_ENABLE                          1           /* sdkconfig:1804 */

/* ---- Watchdogs ------------------------------------------------------------ */
#define CONFIG_ESP_INT_WDT                        1           /* sdkconfig:1989 */
#define CONFIG_ESP_INT_WDT_TIMEOUT_MS             300         /* sdkconfig:1991 */
#define CONFIG_ESP_TASK_WDT_EN                    1           /* sdkconfig:1995 */
#define CONFIG_ESP_TASK_WDT_INIT                  1           /* sdkconfig:1996 */
#define CONFIG_ESP_TASK_WDT_PANIC                 1           /* sdkconfig:1997 */
#define CONFIG_ESP_TASK_WDT_TIMEOUT_S             10          /* sdkconfig:1998 */
#define CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0  1           /* sdkconfig:2000 */
#define CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1  1           /* sdkconfig:2002 */

/* ---- Panic / brown-out ---------------------------------------------------- */
#define CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT      1           /* sdkconfig:1956 */
#define CONFIG_ESP_SYSTEM_PANIC_REBOOT_DELAY_SECONDS 0        /* sdkconfig:1962 */
#define CONFIG_ESP_BROWNOUT_DET                   1           /* sdkconfig:1643 */
#define CONFIG_ESP_BROWNOUT_DET_LVL               7           /* sdkconfig:1659 */
#define CONFIG_ESP_BROWNOUT_USE_INTR              1           /* sdkconfig:1661 */

/* ---- Console / logging ---------------------------------------------------- */
#define CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG        1           /* sdkconfig:1863 */
#define CONFIG_USJ_ENABLE_USB_SERIAL_JTAG         1           /* sdkconfig:1396 */
/* CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION is not set (sdkconfig:1398): the USB
 * connection monitor holds NO power-management lock in the flown build.     */
#define CONFIG_LOG_VERSION_1                      1           /* sdkconfig:2476 */
#define CONFIG_LOG_VERSION                        1           /* sdkconfig:2480 */
#define CONFIG_LOG_DEFAULT_LEVEL                  3           /* sdkconfig:2492 */
#define CONFIG_LOG_MAXIMUM_LEVEL                  3           /* sdkconfig:2500 */
#define CONFIG_LOG_DYNAMIC_LEVEL_CONTROL          1           /* sdkconfig:2508 */
#define CONFIG_LOG_TIMESTAMP_SOURCE_RTOS          1           /* sdkconfig:2530 */

/* ---- Assertions / error names --------------------------------------------- */
#define CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_ENABLE 1      /* sdkconfig:983  */
#define CONFIG_ESP_ERR_TO_NAME_LOOKUP             1           /* sdkconfig:1180 */

/* ---- Radio (only consulted for the PM APB_MAX computation) --------------- */
#define CONFIG_ESP_WIFI_ENABLED                   1           /* sdkconfig:2078 */

#endif /* FWHOST_SDKCONFIG_H */
