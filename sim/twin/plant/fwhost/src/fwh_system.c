/**
 * @file    fwh_system.c
 * @brief   System services and the public API: console and esp_log, error
 *          names, reset reasons and chip-like resets (statics re-initialised,
 *          RTC no-init kept or lost), panics, the trace hash, and fwhost.h.
 *
 * @details Reset model (README, "Reset model"):
 *          - Every reset abandons all task fibres and frees every kernel
 *            object, re-initialises the peripheral models, copies the pristine
 *            image of the firmware's .data/.bss back (the span between the
 *            `.fwd$a` and `.fwd$z` markers), and starts IDF's main task, which
 *            calls the firmware's app_main().
 *          - NVS and the flightlog flash are kept on every reset kind.
 *          - RTC no-init data (`.fwr` span) is kept on software, panic, TWDT
 *            and brown-out resets and refilled with a pattern on power-on.
 *          - The reset reason follows esp_system/port/soc/esp32s3/reset_reason.c:
 *            power-on reports ESP_RST_POWERON; a software system/CPU reset
 *            reports the RTC-stored hint (PANIC, BROWNOUT, TASK_WDT, INT_WDT)
 *            when one was set, otherwise ESP_RST_SW. The hint is consumed at
 *            boot.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_ota_ops.h"
#include "nvs.h"

/* The firmware's entry point and the clip-bundle anchor (cmake/embed_clips.cmake). */
extern void app_main(void);
extern const unsigned int fwh_clips_anchor;

/* Section markers (fwh_sections.c). */
extern char fwh_fwd_start, fwh_fwd_end, fwh_fwr_start, fwh_fwr_end;

/* ==========================================================================
 *  Host singleton
 * ========================================================================== */

struct fwhost {
    uint32_t magic;
};
#define FWHOST_MAGIC 0x46574854u        /* 'FWHT' */

static struct fwhost       s_host;
static bool                s_exists;
static fwhost_world_t      s_world;
static fwhost_counters_t   s_cnt;
static uint64_t            s_hash;
static fwhost_reset_kind_t s_pending;
static int                 s_hint = ESP_RST_UNKNOWN;    /* RTC store register */
static esp_reset_reason_t  s_reason = ESP_RST_UNKNOWN;
static uint32_t            s_poweron_count;
/* No power (fwhost_power_off .. fwhost_power_on): nothing runs, time passes. */
static bool                s_powered_off;

/* Pristine image of the firmware's writable data (taken once per process). */
static uint8_t *s_fwd_image;
static size_t   s_fwd_len;

/* Console line assembly. */
static char   s_line[1024];
static size_t s_line_len;

/* esp_log state that lives in IDF's own .data and so resets with the chip. */
static vprintf_like_t s_vprint;
static uint32_t       s_log_base_ms;

const fwhost_world_t *fwh_world(void)    { return &s_world; }
fwhost_counters_t    *fwh_counters(void) { return &s_cnt; }

/* ==========================================================================
 *  Fatal host errors
 * ========================================================================== */

void fwh_fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "fwhost FATAL at t=%llu us: ", (unsigned long long)fwh_now_us());
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    fflush(stderr);
    fflush(stdout);
    exit(3);
}

/* ==========================================================================
 *  Trace hash (FNV-1a 64)
 * ========================================================================== */

/** @brief  Fold @p n bytes into the running hash. */
static void hash_bytes(const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < n; ++i) {
        s_hash ^= p[i];
        s_hash *= 1099511628211ull;
    }
}

void fwh_trace(uint8_t kind, const void *data, size_t n)
{
    /* Record = kind, absolute virtual time, length, payload. */
    uint64_t t   = fwh_now_us();
    uint32_t len = (uint32_t)n;
    hash_bytes(&kind, 1);
    hash_bytes(&t, sizeof t);
    hash_bytes(&len, sizeof len);
    if (data != NULL && n > 0u) {
        hash_bytes(data, n);
    }
}

/* ==========================================================================
 *  Console and esp_log (LOG v1)
 * ========================================================================== */

/** @brief  Hand one finished console line to the world and the trace. */
static void emit_line(void)
{
    s_line[s_line_len] = '\0';
    fwh_trace('L', s_line, s_line_len);
    if (s_world.log_line != NULL) {
        s_world.log_line(s_world.ctx, fwh_now_us(), s_line);
    }
    s_line_len = 0;
}

void fwh_console_write(const char *s, size_t n)
{
    if (s == NULL) {
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        if (c == '\n') {
            emit_line();
        } else if (c != '\r') {
            if (s_line_len >= sizeof s_line - 1u) {
                emit_line();             /* overlong: split, never drop */
            }
            s_line[s_line_len++] = c;
        }
    }
}

void fwh_console_printf(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) {
        fwh_console_write(buf, ((size_t)n < sizeof buf) ? (size_t)n : sizeof buf - 1u);
    }
}

/** @brief  The default log writer: newlib vprintf to the console (USJ). */
static int console_vprintf(const char *fmt, va_list ap)
{
    char buf[1024];
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n > 0) {
        fwh_console_write(buf, ((size_t)n < sizeof buf) ? (size_t)n : sizeof buf - 1u);
    }
    return n;
}

void fwh_log_boot_reset(void)
{
    s_vprint      = console_vprintf;
    s_log_base_ms = 0;
}

vprintf_like_t esp_log_set_vprintf(vprintf_like_t func)
{
    /* os/log_write.c: atomic exchange, returns the previous writer. */
    vprintf_like_t old = s_vprint;
    s_vprint = func;
    return old;
}

uint32_t esp_log_timestamp(void)
{
    /* log_timestamp.c, RTOS source: base captured on core 0 while still 0
     * (the early timestamp is ms since CPU reset), then base + ticks * 10. */
    if (s_log_base_ms == 0u && xPortGetCoreID() == 0) {
        s_log_base_ms = (uint32_t)((fwh_now_us() - fwh_boot_us()) / 1000u);
    }
    return s_log_base_ms + (uint32_t)fwh_tick() * (1000u / (uint32_t)configTICK_RATE_HZ);
}

void esp_log_write(esp_log_level_t level, const char *tag, const char *format, ...)
{
    (void)tag;
    /* Dynamic level: every tag at CONFIG_LOG_DEFAULT_LEVEL (3). */
    if (level == ESP_LOG_NONE || (int)level > CONFIG_LOG_DEFAULT_LEVEL || format == NULL) {
        return;
    }
    va_list ap;
    va_start(ap, format);
    if (s_vprint != NULL) {
        (void)s_vprint(format, ap);
    }
    va_end(ap);
}

int esp_rom_printf(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) {
        fwh_console_write(buf, ((size_t)n < sizeof buf) ? (size_t)n : sizeof buf - 1u);
    }
    return n;
}

/* ==========================================================================
 *  Error names (CONFIG_ESP_ERR_TO_NAME_LOOKUP)
 * ========================================================================== */

const char *esp_err_to_name(esp_err_t code)
{
    switch (code) {
    case ESP_OK:                        return "ESP_OK";
    case ESP_FAIL:                      return "ESP_FAIL";
    case ESP_ERR_NO_MEM:                return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG:           return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE:         return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_INVALID_SIZE:          return "ESP_ERR_INVALID_SIZE";
    case ESP_ERR_NOT_FOUND:             return "ESP_ERR_NOT_FOUND";
    case ESP_ERR_NOT_SUPPORTED:         return "ESP_ERR_NOT_SUPPORTED";
    case ESP_ERR_TIMEOUT:               return "ESP_ERR_TIMEOUT";
    case ESP_ERR_INVALID_RESPONSE:      return "ESP_ERR_INVALID_RESPONSE";
    case ESP_ERR_INVALID_CRC:           return "ESP_ERR_INVALID_CRC";
    case ESP_ERR_INVALID_VERSION:       return "ESP_ERR_INVALID_VERSION";
    case ESP_ERR_INVALID_MAC:           return "ESP_ERR_INVALID_MAC";
    case ESP_ERR_NOT_FINISHED:          return "ESP_ERR_NOT_FINISHED";
    case ESP_ERR_NOT_ALLOWED:           return "ESP_ERR_NOT_ALLOWED";
    case ESP_ERR_NVS_NOT_INITIALIZED:   return "ESP_ERR_NVS_NOT_INITIALIZED";
    case ESP_ERR_NVS_NOT_FOUND:         return "ESP_ERR_NVS_NOT_FOUND";
    case ESP_ERR_NVS_TYPE_MISMATCH:     return "ESP_ERR_NVS_TYPE_MISMATCH";
    case ESP_ERR_NVS_READ_ONLY:         return "ESP_ERR_NVS_READ_ONLY";
    case ESP_ERR_NVS_NOT_ENOUGH_SPACE:  return "ESP_ERR_NVS_NOT_ENOUGH_SPACE";
    case ESP_ERR_NVS_INVALID_NAME:      return "ESP_ERR_NVS_INVALID_NAME";
    case ESP_ERR_NVS_INVALID_HANDLE:    return "ESP_ERR_NVS_INVALID_HANDLE";
    case ESP_ERR_NVS_REMOVE_FAILED:     return "ESP_ERR_NVS_REMOVE_FAILED";
    case ESP_ERR_NVS_KEY_TOO_LONG:      return "ESP_ERR_NVS_KEY_TOO_LONG";
    case ESP_ERR_NVS_PAGE_FULL:         return "ESP_ERR_NVS_PAGE_FULL";
    case ESP_ERR_NVS_INVALID_STATE:     return "ESP_ERR_NVS_INVALID_STATE";
    case ESP_ERR_NVS_INVALID_LENGTH:    return "ESP_ERR_NVS_INVALID_LENGTH";
    case ESP_ERR_NVS_NO_FREE_PAGES:     return "ESP_ERR_NVS_NO_FREE_PAGES";
    case ESP_ERR_NVS_VALUE_TOO_LONG:    return "ESP_ERR_NVS_VALUE_TOO_LONG";
    case ESP_ERR_NVS_PART_NOT_FOUND:    return "ESP_ERR_NVS_PART_NOT_FOUND";
    case ESP_ERR_NVS_NEW_VERSION_FOUND: return "ESP_ERR_NVS_NEW_VERSION_FOUND";
    case FWH_ERR_FLASH_OP_FAIL:         return "ESP_ERR_FLASH_OP_FAIL";
    case ESP_ERR_OTA_PARTITION_CONFLICT:     return "ESP_ERR_OTA_PARTITION_CONFLICT";
    case ESP_ERR_OTA_SELECT_INFO_INVALID:    return "ESP_ERR_OTA_SELECT_INFO_INVALID";
    case ESP_ERR_OTA_VALIDATE_FAILED:        return "ESP_ERR_OTA_VALIDATE_FAILED";
    case ESP_ERR_OTA_SMALL_SEC_VER:          return "ESP_ERR_OTA_SMALL_SEC_VER";
    case ESP_ERR_OTA_ROLLBACK_FAILED:        return "ESP_ERR_OTA_ROLLBACK_FAILED";
    case ESP_ERR_OTA_ROLLBACK_INVALID_STATE: return "ESP_ERR_OTA_ROLLBACK_INVALID_STATE";
    default:                            return "UNKNOWN ERROR";
    }
}

/* ==========================================================================
 *  Panics, asserts, restarts
 * ========================================================================== */

void fwh_set_reset_hint(int reason)
{
    s_hint = reason;
}

void fwh_request_reset(fwhost_reset_kind_t kind)
{
    if (s_pending == 0) {
        s_pending = kind;
    }
}

bool fwh_reset_pending(void)
{
    return s_pending != 0;
}

void fwh_abort(const char *why)
{
    /* esp_libc abort() -> esp_system_abort() -> panic handler -> reboot. The
     * chip prints a PC and a backtrace the host cannot produce; the line
     * below is the host's own and is marked as such.                     */
    fwh_console_printf("[fwhost] panic: abort() (%s) in task \"%s\" on core %d; rebooting\n",
                       (why != NULL) ? why : "?", fwh_task_name(fwh_current()),
                       (int)xPortGetCoreID());
    s_cnt.panics++;
    if (s_hint == ESP_RST_UNKNOWN) {
        s_hint = ESP_RST_PANIC;          /* panic.c: only if no hint yet */
    }
    fwh_request_reset(FWHOST_RESET_PANIC);
    if (fwh_kernel_task_was_running()) {
        fwh_kernel_leave_task();
    }
    fwh_fatal("abort() outside task context: %s", (why != NULL) ? why : "?");
}

void fwh_assert_failed(const char *file, int line, const char *func, const char *expr)
{
    /* esp_libc assert.c text, then abort(). */
    esp_rom_printf("assert failed: %s %s:%d (%s)\n", (func != NULL) ? func : "?",
                   (file != NULL) ? file : "?", line, (expr != NULL) ? expr : "?");
    fwh_abort("assert");
}

void _esp_error_check_failed(esp_err_t rc, const char *file, int line, const char *function,
                             const char *expression)
{
    /* esp_err.c esp_error_check_failed_print(); the host has no PC to print. */
    esp_rom_printf("ESP_ERROR_CHECK failed: esp_err_t 0x%x (%s) at 0x????????\n", rc,
                   esp_err_to_name(rc));
    esp_rom_printf("file: \"%s\" line %d\nfunc: %s\nexpression: %s\n",
                   (file != NULL) ? file : "?", line, (function != NULL) ? function : "?",
                   (expression != NULL) ? expression : "?");
    fwh_abort("ESP_ERROR_CHECK");
}

void esp_restart(void)
{
    /* esp_restart() -> esp_restart_noos(): a software reset, no hint. */
    fwh_request_reset(FWHOST_RESET_SW);
    if (fwh_kernel_task_was_running()) {
        fwh_kernel_leave_task();
    }
    fwh_fatal("esp_restart() outside task context");
}

esp_reset_reason_t esp_reset_reason(void)
{
    return s_reason;
}

/* ==========================================================================
 *  Chip reset
 * ========================================================================== */

/** @brief  Name of a reset kind, for the host's own console marker. */
static const char *kind_name(fwhost_reset_kind_t k)
{
    switch (k) {
    case FWHOST_RESET_POWERON:  return "power-on";
    case FWHOST_RESET_SW:       return "software";
    case FWHOST_RESET_TASK_WDT: return "task-watchdog";
    case FWHOST_RESET_BROWNOUT: return "brown-out";
    case FWHOST_RESET_PANIC:    return "panic";
    default:                    return "?";
    }
}

/** @brief  Fill the RTC no-init span as power-up leaves it: undefined bytes. */
static void rtc_power_on_fill(void)
{
    /* Deterministic xorshift32, a different stream on every power-on. */
    uint32_t x = 0x5EED0001u ^ (s_poweron_count * 0x9E3779B9u);
    for (char *p = &fwh_fwr_start; p <= &fwh_fwr_end; ++p) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        *p = (char)(x & 0xFFu);
    }
}

/**
 * @brief  Stop everything that lives in RAM or in a peripheral: the tasks and
 *         kernel objects, the drivers' state, the log state. Flash and the
 *         host-owned models of the RTC domain are left to the caller.
 * @details Shared by a reset (do_reset) and a power loss (fwhost_power_off), so
 *          the two can never disagree on what a chip loses.
 */
static void teardown_chip(void)
{
    fwh_kernel_teardown();
    fwh_uart_boot_reset();
    fwh_i2s_boot_reset();
    fwh_twdt_boot_reset();
    fwh_pm_boot_reset();
    fwh_gpio_boot_reset();
    fwh_usj_boot_reset();
    fwh_storage_boot_reset();
    fwh_log_boot_reset();
}

/** @brief  Perform a reset of @p kind right now and start the next boot. */
static void do_reset(fwhost_reset_kind_t kind)
{
    bool power_on = (kind == FWHOST_RESET_POWERON);
    /* Hints the chip writes before resetting. */
    if (kind == FWHOST_RESET_PANIC && s_hint == ESP_RST_UNKNOWN) s_hint = ESP_RST_PANIC;
    if (kind == FWHOST_RESET_TASK_WDT) s_hint = ESP_RST_TASK_WDT;
    if (kind == FWHOST_RESET_BROWNOUT) s_hint = ESP_RST_BROWNOUT;
    /* reset_reason.c: power-on wins; a software reset reports the hint. */
    if (power_on) {
        s_reason = ESP_RST_POWERON;
    } else if (s_hint == ESP_RST_PANIC || s_hint == ESP_RST_BROWNOUT ||
               s_hint == ESP_RST_TASK_WDT || s_hint == ESP_RST_INT_WDT) {
        s_reason = (esp_reset_reason_t)s_hint;
    } else {
        s_reason = ESP_RST_SW;
    }
    s_hint = ESP_RST_UNKNOWN;           /* esp_reset_reason_init() clears it */
    s_cnt.resets_by_reason[s_reason]++;

    /* Flush a half-written console line, then mark the reset. */
    if (s_line_len > 0u) {
        emit_line();
    }
    uint8_t rec[2] = { (uint8_t)kind, (uint8_t)s_reason };
    fwh_trace('R', rec, sizeof rec);
    fwh_console_printf("[fwhost] chip reset: %s (esp_reset_reason()=%d)\n",
                       kind_name(kind), (int)s_reason);
    if (s_world.on_reset != NULL) {
        s_world.on_reset(s_world.ctx, fwh_now_us(), kind, (int)s_reason);
    }

    /* Everything in RAM goes: tasks, kernel objects, driver state. */
    teardown_chip();
    s_powered_off = false;              /* a power-on ends a power loss */

    /* The bootloader reloads .data and zeroes .bss: restore the image. */
    memcpy(&fwh_fwd_start, s_fwd_image, s_fwd_len);
    if (power_on) {
        s_poweron_count++;
        rtc_power_on_fill();
        fwh_ota_power_on_fill(s_poweron_count);   /* RTC FAST: the boot record's area */
    }
    s_pending = 0;
    /* v1.70: the bootloader may start the updater first (fwh_ota.c). Then the
     * flight program starts at the handover, from fwh_system_service().     */
    if (fwh_boot_route(kind, (int)s_reason)) {
        return;
    }
    s_cnt.boots++;
    fwh_kernel_boot(app_main);
}

void fwh_system_service(uint64_t now_us)
{
    /* The updater's handover is due: it restarts into the flight program with
     * esp_restart(), so the program itself reports ESP_RST_SW (no hint).    */
    uint64_t at = fwh_boot_next_event_us();
    if (at == FWH_NEVER || at > now_us || fwh_reset_pending()) {
        return;
    }
    fwh_boot_handover();
    s_reason = ESP_RST_SW;
    s_cnt.boots++;
    fwh_kernel_boot(app_main);
}

void fwh_perform_reset(void)
{
    if (s_pending != 0) {
        do_reset(s_pending);
    }
}

/* ==========================================================================
 *  Public API
 * ========================================================================== */

/** @brief  Validate a host handle. */
static bool host_ok(const fwhost_t *h)
{
    return h != NULL && h == &s_host && s_exists && h->magic == FWHOST_MAGIC;
}

fwhost_t *fwhost_create(const fwhost_world_t *world)
{
    if (world == NULL || s_exists) {
        return NULL;
    }
    /* Take the pristine data image once per process, before any boot. */
    if (s_fwd_image == NULL) {
        s_fwd_len   = (size_t)(&fwh_fwd_end - &fwh_fwd_start) + 1u;
        s_fwd_image = (uint8_t *)malloc(s_fwd_len);
        if (s_fwd_image == NULL) {
            fwh_fatal("out of host memory for the firmware data image");
        }
        memcpy(s_fwd_image, &fwh_fwd_start, s_fwd_len);
    }
    /* Pull the embedded clip bundle into the link (weak refs alone do not). */
    volatile unsigned int anchor = fwh_clips_anchor;
    (void)anchor;

    memset(&s_cnt, 0, sizeof s_cnt);
    s_world         = *world;
    s_hash          = 14695981039346656037ull;
    s_pending       = 0;
    s_hint          = ESP_RST_UNKNOWN;
    s_reason        = ESP_RST_UNKNOWN;
    s_poweron_count = 0;
    s_powered_off   = false;
    s_line_len      = 0;
    fwh_sleep_vetoes_clear();           /* report is per host, like s_cnt */
    fwh_kernel_init();
    fwh_storage_init();
    fwh_ota_init();                     /* after storage: otadata gets its field state */
    fwh_uart_world_reset();
    fwh_i2s_boot_reset();
    fwh_twdt_boot_reset();
    fwh_pm_boot_reset();
    fwh_gpio_boot_reset();
    fwh_usj_boot_reset();
    fwh_log_boot_reset();
    s_host.magic = FWHOST_MAGIC;
    s_exists     = true;
    return &s_host;
}

int fwhost_power_on(fwhost_t *h)
{
    if (!host_ok(h)) {
        return -1;
    }
    do_reset(FWHOST_RESET_POWERON);
    return 0;
}

int fwhost_power_off(fwhost_t *h)
{
    if (!host_ok(h)) {
        return -1;
    }
    /* Already without power: nothing more can be lost. */
    if (s_powered_off) {
        return 0;
    }
    /* Flush a half-written console line (the USB FIFO's last bytes are
     * already on the wire), then mark the loss in the trace and the console. */
    if (s_line_len > 0u) {
        emit_line();
    }
    uint8_t rec[1] = { 0u };
    fwh_trace('P', rec, sizeof rec);
    fwh_console_printf("[fwhost] power off\n");

    /* RAM and every peripheral stop; an updater run is cut off mid-way. */
    teardown_chip();
    fwh_boot_power_off();
    /* The RTC domain loses power too: the reset-hint register (RTC_CNTL_STORE6)
     * reads as no hint at the next power-on; RTC memory is refilled then
     * (do_reset's power-on branch). A pending software reset never happens. */
    s_hint        = ESP_RST_UNKNOWN;
    s_pending     = 0;
    s_powered_off = true;
    return 0;
}

bool fwhost_powered_off(const fwhost_t *h)
{
    return host_ok(h) && s_powered_off;
}

bool fwh_powered_off(void)
{
    return s_powered_off;
}

int fwhost_run_until(fwhost_t *h, uint64_t t_us)
{
    if (!host_ok(h) || t_us < fwh_now_us()) {
        return -1;
    }
    fwh_kernel_run_until(t_us);
    return 0;
}

int fwhost_inject_reset(fwhost_t *h, fwhost_reset_kind_t kind)
{
    if (!host_ok(h) || kind < FWHOST_RESET_POWERON || kind > FWHOST_RESET_PANIC) {
        return -1;
    }
    /* A chip without power has nothing to reset: power it with fwhost_power_on. */
    if (s_powered_off) {
        return -1;
    }
    if (kind == FWHOST_RESET_BROWNOUT) {
        /* brownout.c ISR text (ESP_DRAM_LOGE, tag "BOD"). */
        ESP_DRAM_LOGE("BOD", "Brownout detector was triggered\r\n\r\n");
    }
    do_reset(kind);
    return 0;
}

uint64_t fwhost_now_us(const fwhost_t *h)
{
    return host_ok(h) ? fwh_now_us() : 0u;
}

void fwhost_get_counters(const fwhost_t *h, fwhost_counters_t *out)
{
    if (!host_ok(h) || out == NULL) {
        return;
    }
    *out = s_cnt;
}

uint64_t fwhost_trace_hash(const fwhost_t *h)
{
    return host_ok(h) ? s_hash : 0u;
}

size_t fwhost_sleep_vetoes(const fwhost_t *h, fwhost_sleep_veto_t *out, size_t cap)
{
    if (!host_ok(h)) {
        return 0;
    }
    return fwh_sleep_vetoes(out, cap);
}

size_t fwhost_flightlog_size(const fwhost_t *h)
{
    return host_ok(h) ? fwh_flash_flightlog_size() : 0u;
}

size_t fwhost_flightlog_export(const fwhost_t *h, uint8_t *out, size_t cap)
{
    if (!host_ok(h) || out == NULL) {
        return 0u;
    }
    size_t n = fwh_flash_flightlog_size();
    if (cap < n) {
        n = cap;
    }
    memcpy(out, fwh_flash_flightlog_bytes(), n);
    return n;
}

int fwhost_flightlog_import(fwhost_t *h, const uint8_t *in, size_t len)
{
    if (!host_ok(h) || in == NULL || len != fwh_flash_flightlog_size()) {
        return -1;
    }
    memcpy(fwh_flash_flightlog_bytes(), in, len);
    return 0;
}

size_t fwhost_nvs_export(const fwhost_t *h, uint8_t *out, size_t cap)
{
    return host_ok(h) ? fwh_nvs_export(out, cap) : 0u;
}

int fwhost_nvs_import(fwhost_t *h, const uint8_t *in, size_t len)
{
    return host_ok(h) ? fwh_nvs_import(in, len) : -1;
}

int fwhost_usj_host_send(fwhost_t *h, const uint8_t *data, size_t len)
{
    return host_ok(h) ? fwh_usj_host_send(data, len) : -1;
}

bool fwhost_has_updater(const fwhost_t *h)
{
    return host_ok(h) && fwh_updater_layout();
}

int fwhost_set_boot_chain(fwhost_t *h, const fwhost_boot_chain_t *c)
{
    return host_ok(h) ? fwh_set_boot_chain(c) : -1;
}

int fwhost_get_boot_chain(const fwhost_t *h, fwhost_boot_chain_t *out)
{
    if (!host_ok(h) || out == NULL) {
        return -1;
    }
    fwh_get_boot_chain(out);
    return 0;
}

int fwhost_ota_set_state(fwhost_t *h, uint32_t state)
{
    return host_ok(h) ? fwh_ota_set_state(state) : -1;
}

int fwhost_ota_get_state(const fwhost_t *h, uint32_t *state)
{
    return host_ok(h) ? fwh_ota_get_state(state) : -1;
}

int fwhost_flash_fail(fwhost_t *h, const char *label, uint32_t n_ops)
{
    return host_ok(h) ? fwh_flash_fail(label, n_ops) : -1;
}

void fwhost_boot_stats(const fwhost_t *h, fwhost_boot_stats_t *out)
{
    if (!host_ok(h) || out == NULL) {
        return;
    }
    fwh_get_boot_stats(out);
}

void fwhost_destroy(fwhost_t *h)
{
    if (!host_ok(h)) {
        return;
    }
    fwh_kernel_fini();
    fwh_storage_fini();
    s_host.magic = 0;
    s_exists     = false;
}
