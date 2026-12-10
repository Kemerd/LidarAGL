/**
 * @file    esp_log.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/log/include/esp_log.h`, LOG v1.
 *
 * @details The flown sdkconfig selects LOG_VERSION_1 (line 2476), maximum level
 *          INFO (2500), dynamic level control (2508) and the RTOS timestamp
 *          source (2530); colours are off (no CONFIG_LOG_COLORS). The macros
 *          below therefore expand the same way the v1/RTOS branch of esp_log.h
 *          does:
 *
 *              esp_log(cfg, tag, LOG_FORMAT(I, fmt), esp_log_timestamp(), tag, ...)
 *
 *          with LOG_FORMAT from esp_log_format.h:
 *
 *              #letter " (%" PRIu32 ") %s: " format "\n"
 *
 *          and the call reaching the hook installed with esp_log_set_vprintf()
 *          (os/log_write.c). A DEBUG/VERBOSE statement is compiled out exactly
 *          as on the target (LOG_LOCAL_LEVEL = CONFIG_LOG_MAXIMUM_LEVEL = 3), so
 *          its arguments are never evaluated.
 *
 *          ESP_EARLY_LOGx and ESP_DRAM_LOGx bypass the vprintf hook (they call
 *          esp_rom_printf on the chip); the shim routes them straight to the
 *          console sink for the same reason.
 */
#ifndef FWHOST_ESP_LOG_H
#define FWHOST_ESP_LOG_H

#include <stdint.h>
#include <stdarg.h>
#include <inttypes.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Log levels (esp_log_level.h). */
typedef enum {
    ESP_LOG_NONE    = 0,
    ESP_LOG_ERROR   = 1,
    ESP_LOG_WARN    = 2,
    ESP_LOG_INFO    = 3,
    ESP_LOG_DEBUG   = 4,
    ESP_LOG_VERBOSE = 5,
    ESP_LOG_MAX     = 6,
} esp_log_level_t;

/** The vprintf-compatible hook type (esp_log_write.h). */
typedef int (*vprintf_like_t)(const char *, va_list);

/**
 * @brief  Install a new log writer; returns the previous one (atomic exchange
 *         in os/log_write.c). The initial writer is the console.
 */
vprintf_like_t esp_log_set_vprintf(vprintf_like_t func);

/**
 * @brief  Millisecond timestamp, CONFIG_LOG_TIMESTAMP_SOURCE_RTOS algorithm of
 *         log_timestamp.c (base captured on the first core-0 call, plus ticks).
 */
uint32_t esp_log_timestamp(void);

/** @brief  v1 entry point: filters by the dynamic level, then calls the hook. */
void esp_log_write(esp_log_level_t level, const char *tag, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

/** @brief  esp_rom_printf equivalent: straight to the console, no hook. */
int esp_rom_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* ---- Format and level plumbing (esp_log_format.h / esp_log_level.h) ------- */
#define LOG_COLOR_E       ""
#define LOG_COLOR_W       ""
#define LOG_COLOR_I       ""
#define LOG_COLOR_D       ""
#define LOG_COLOR_V       ""
#define LOG_RESET_COLOR   ""
#define LOG_FORMAT(letter, format)  LOG_COLOR_ ## letter #letter " (%" PRIu32 ") %s: " format LOG_RESET_COLOR "\n"
#define _ESP_LOG_DRAM_LOG_FORMAT(letter, format)  #letter " %s: " format "\n"

#ifndef LOG_LOCAL_LEVEL
#define LOG_LOCAL_LEVEL  CONFIG_LOG_MAXIMUM_LEVEL
#endif
#define ESP_LOG_ENABLED(level) (LOG_LOCAL_LEVEL >= (level))

/* ---- The task-context macros ---------------------------------------------- */
#define ESP_LOG_LEVEL(level, tag, format, ...) do {                                         \
        if      ((level) == ESP_LOG_ERROR)   { esp_log_write(ESP_LOG_ERROR,   tag, LOG_FORMAT(E, format), esp_log_timestamp(), tag, ##__VA_ARGS__); } \
        else if ((level) == ESP_LOG_WARN)    { esp_log_write(ESP_LOG_WARN,    tag, LOG_FORMAT(W, format), esp_log_timestamp(), tag, ##__VA_ARGS__); } \
        else if ((level) == ESP_LOG_DEBUG)   { esp_log_write(ESP_LOG_DEBUG,   tag, LOG_FORMAT(D, format), esp_log_timestamp(), tag, ##__VA_ARGS__); } \
        else if ((level) == ESP_LOG_VERBOSE) { esp_log_write(ESP_LOG_VERBOSE, tag, LOG_FORMAT(V, format), esp_log_timestamp(), tag, ##__VA_ARGS__); } \
        else                                 { esp_log_write(ESP_LOG_INFO,    tag, LOG_FORMAT(I, format), esp_log_timestamp(), tag, ##__VA_ARGS__); } \
    } while (0)

#define ESP_LOG_LEVEL_LOCAL(level, tag, format, ...) do {                     \
        if (ESP_LOG_ENABLED(level)) { ESP_LOG_LEVEL(level, tag, format, ##__VA_ARGS__); } \
    } while (0)

#define ESP_LOGE(tag, format, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_ERROR,   tag, format, ##__VA_ARGS__)
#define ESP_LOGW(tag, format, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_WARN,    tag, format, ##__VA_ARGS__)
#define ESP_LOGI(tag, format, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_INFO,    tag, format, ##__VA_ARGS__)
#define ESP_LOGD(tag, format, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_DEBUG,   tag, format, ##__VA_ARGS__)
#define ESP_LOGV(tag, format, ...) ESP_LOG_LEVEL_LOCAL(ESP_LOG_VERBOSE, tag, format, ##__VA_ARGS__)

/* ---- Early / DRAM logging: esp_rom_printf, never the vprintf hook --------- */
#define ESP_LOG_EARLY_IMPL(tag, format, level, letter, ...) do {                         \
        if (ESP_LOG_ENABLED(level)) {                                                   \
            esp_rom_printf(LOG_FORMAT(letter, format), esp_log_timestamp(), tag, ##__VA_ARGS__); \
        }                                                                               \
    } while (0)
#define ESP_EARLY_LOGE(tag, format, ...) ESP_LOG_EARLY_IMPL(tag, format, ESP_LOG_ERROR, E, ##__VA_ARGS__)
#define ESP_EARLY_LOGW(tag, format, ...) ESP_LOG_EARLY_IMPL(tag, format, ESP_LOG_WARN,  W, ##__VA_ARGS__)
#define ESP_EARLY_LOGI(tag, format, ...) ESP_LOG_EARLY_IMPL(tag, format, ESP_LOG_INFO,  I, ##__VA_ARGS__)

#define ESP_DRAM_LOGE(tag, format, ...) do {                                            \
        if (ESP_LOG_ENABLED(ESP_LOG_ERROR)) {                                           \
            esp_rom_printf(_ESP_LOG_DRAM_LOG_FORMAT(E, format), tag, ##__VA_ARGS__);    \
        }                                                                               \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_ESP_LOG_H */
