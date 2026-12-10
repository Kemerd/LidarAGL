/**
 * @file    fwh_periph.c
 * @brief   Small peripheral and system-service models: GPIO input, the
 *          USB-Serial-JTAG side door, power management locks and modes, the
 *          task watchdog, and esp_timer_get_time().
 *
 * @details Sources (ESP-IDF 6.0.3):
 *          - GPIO: esp_driver_gpio/src/gpio.c (mask check, input enable/pulls).
 *          - USJ: esp_driver_usb_serial_jtag/src/usb_serial_jtag.c and
 *            usb_serial_jtag_connection_monitor.c.
 *          - PM: esp_pm/pm_locks.c, esp_pm/pm_impl.c (esp_pm_configure, mode).
 *          - TWDT: esp_system/task_wdt/task_wdt.c, freertos/app_startup.c.
 */
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"

/* ==========================================================================
 *  esp_timer
 * ========================================================================== */

int64_t esp_timer_get_time(void)
{
    /* The systimer restarts at every chip reset (startup time modelled as 0). */
    fwh_spin_check();
    return (int64_t)(fwh_now_us() - fwh_boot_us());
}

/* ==========================================================================
 *  GPIO
 * ========================================================================== */

#define S3_GPIO_VALID_MASK (0x1FFFFFFFFFFFFULL & ~((1ULL << 22) | (1ULL << 23) | (1ULL << 24) | (1ULL << 25)))

static const char *GPIO_TAG = "gpio";

/** Per-pin input configuration after gpio_config(). */
static struct {
    bool input[GPIO_NUM_MAX];
    bool pullup[GPIO_NUM_MAX];
    bool pulldown[GPIO_NUM_MAX];
} G;

void fwh_gpio_boot_reset(void)
{
    /* Reset state: input buffers off, no pulls (README: strapping pins aside). */
    memset(&G, 0, sizeof G);
}

esp_err_t gpio_config(const gpio_config_t *pGPIOConfig)
{
    if (pGPIOConfig == NULL) {
        fwh_fatal("gpio_config(NULL)");
    }
    uint64_t mask = pGPIOConfig->pin_bit_mask;
    /* gpio.c: "GPIO_PIN mask error" for an empty or invalid mask. */
    if (mask == 0u || (mask & ~S3_GPIO_VALID_MASK) != 0u) {
        ESP_LOGE(GPIO_TAG, "GPIO_PIN mask error ");
        return ESP_ERR_INVALID_ARG;
    }
    for (int io = 0; io < (int)GPIO_NUM_MAX; ++io) {
        if (((mask >> io) & 1u) == 0u) {
            continue;
        }
        G.input[io]    = (pGPIOConfig->mode & GPIO_MODE_INPUT) != 0;
        G.pullup[io]   = pGPIOConfig->pull_up_en == GPIO_PULLUP_ENABLE;
        G.pulldown[io] = pGPIOConfig->pull_down_en == GPIO_PULLDOWN_ENABLE;
    }
    return ESP_OK;
}

int gpio_get_level(gpio_num_t gpio_num)
{
    int io = (int)gpio_num;
    if (io < 0 || io >= (int)GPIO_NUM_MAX || ((S3_GPIO_VALID_MASK >> io) & 1u) == 0u) {
        fwh_fatal("gpio_get_level(%d): not a GPIO of the ESP32-S3", io);
    }
    /* With the input buffer off the register reads 0. */
    if (!G.input[io]) {
        return 0;
    }
    const fwhost_world_t *w = fwh_world();
    bool grounded = (w->gpio_grounded != NULL) && w->gpio_grounded(w->ctx, io, fwh_now_us());
    if (grounded) {
        return 0;
    }
    if (G.pullup[io]) {
        return 1;
    }
    if (G.pulldown[io]) {
        return 0;
    }
    /* No pull and nothing driving it: the level is not defined. */
    fwh_fatal("gpio_get_level(%d): floating input (no pull, not driven)", io);
}

/* ==========================================================================
 *  USB-Serial-JTAG side door
 * ========================================================================== */

static const char *USB_SERIAL_JTAG_TAG = "usb_serial_jtag";
#define USB_SER_JTAG_RX_MAX_SIZE 64u          /* usb_serial_jtag.c */

/** Driver state. The host bytes persist only while the driver exists. */
static struct {
    bool           installed;
    uint8_t       *ring;
    uint32_t       ring_size;
    uint32_t       head;
    uint32_t       len;
    fwh_waitlist_t waiters;
} J;

void fwh_usj_boot_reset(void)
{
    memset(&J, 0, sizeof J);
}

esp_err_t usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *cfg)
{
    if (cfg == NULL) {
        fwh_fatal("usb_serial_jtag_driver_install(NULL)");
    }
    /* usb_serial_jtag.c lines 165-168. */
    if (J.installed) {
        ESP_LOGE(USB_SERIAL_JTAG_TAG, "%s(%d): Driver already installed", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    if (cfg->rx_buffer_size == 0u) {
        ESP_LOGE(USB_SERIAL_JTAG_TAG, "%s(%d): RX buffer is not prepared", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->rx_buffer_size <= USB_SER_JTAG_RX_MAX_SIZE) {
        ESP_LOGE(USB_SERIAL_JTAG_TAG, "%s(%d): RX buffer prepared is so small, should larger than 64",
                 __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->tx_buffer_size == 0u) {
        ESP_LOGE(USB_SERIAL_JTAG_TAG, "%s(%d): TX buffer is not prepared", __func__, __LINE__);
        return ESP_ERR_INVALID_ARG;
    }
    J.ring_size = cfg->rx_buffer_size;
    J.ring      = (uint8_t *)fwh_boot_alloc(J.ring_size);
    J.head      = 0;
    J.len       = 0;
    J.installed = true;
    return ESP_OK;
}

int usb_serial_jtag_read_bytes(void *buf, uint32_t length, uint32_t ticks_to_wait)
{
    if (length == 0u) {
        return 0;
    }
    /* The IDF function dereferences the driver object unchecked. */
    if (!J.installed) {
        fwh_fatal("usb_serial_jtag_read_bytes without an installed driver (NULL deref on the chip)");
    }
    if (buf == NULL) {
        fwh_fatal("usb_serial_jtag_read_bytes(NULL, %u, ...)", (unsigned)length);
    }
    if (fwh_current() == NULL) {
        fwh_fatal("usb_serial_jtag_read_bytes from interrupt context");
    }
    /* xRingbufferReceiveUpTo with its tick timeout. */
    uint64_t deadline = fwh_tick_deadline_us((TickType_t)ticks_to_wait);
    for (;;) {
        if (J.len > 0u) {
            uint32_t contig = J.ring_size - J.head;
            uint32_t n = (J.len < contig) ? J.len : contig;
            if (n > length) n = length;
            memcpy(buf, J.ring + J.head, n);
            J.head = (J.head + n) % J.ring_size;
            J.len -= n;
            return (int)n;
        }
        if (ticks_to_wait == 0u || fwh_now_us() >= deadline) {
            fwh_spin_check();
            return 0;
        }
        (void)fwh_block(&J.waiters, deadline);
    }
}

esp_err_t usb_serial_jtag_driver_uninstall(void)
{
    if (!J.installed) {
        ESP_LOGE(USB_SERIAL_JTAG_TAG, "uninstall without install called");
        return ESP_OK;
    }
    J.installed = false;
    J.len       = 0;
    return ESP_OK;
}

bool usb_serial_jtag_is_driver_installed(void)
{
    return J.installed;
}

bool usb_serial_jtag_is_connected(void)
{
    /* Connected at boot; then the SOF state sampled by the last tick hook
     * (ALLOWED_NO_SOF_TICKS = pdMS_TO_TICKS(3) = 0 at 100 Hz).            */
    TickType_t tick = fwh_tick();
    if (tick == 0u) {
        return true;
    }
    const fwhost_world_t *w = fwh_world();
    uint64_t t_hook = fwh_boot_us() + (uint64_t)tick * FWH_TICK_US;
    return (w->usj_host_present != NULL) && w->usj_host_present(w->ctx, t_hook);
}

int fwh_usj_host_send(const uint8_t *data, size_t len)
{
    const fwhost_world_t *w = fwh_world();
    if (data == NULL && len > 0u) {
        return -1;
    }
    /* Only an attached host can send, and only an installed driver buffers. */
    if (w->usj_host_present == NULL || !w->usj_host_present(w->ctx, fwh_now_us())) {
        return -2;
    }
    if (!J.installed) {
        return -3;                       /* bytes go nowhere: no driver ring */
    }
    for (size_t i = 0; i < len; ++i) {
        if (J.len >= J.ring_size) {
            return -4;                   /* ring full: the host would stall */
        }
        J.ring[(J.head + J.len) % J.ring_size] = data[i];
        J.len++;
    }
    bool prev = fwh_isr_enter();
    (void)fwh_wake_one(&J.waiters);
    fwh_isr_exit(prev);
    return 0;
}

/* ==========================================================================
 *  Power management
 * ========================================================================== */

static const char *PM_TAG = "pm";
#define PM_LOCK_MAGIC 0x504D4C4Bu      /* 'PMLK' */

struct esp_pm_lock {
    uint32_t           magic;
    esp_pm_lock_type_t type;
    int                count;
    char               name[24];
};

/** Locks remembered per boot, only to name a holder in the sleep report. */
#define PM_MAX_LOCKS 16

/** PM state: lock-type counts and the configuration. */
static struct {
    int  type_count[3];                 /**< locks of each type with count > 0 */
    bool light_sleep_en;                /**< s_light_sleep_en                  */
    struct esp_pm_lock *locks[PM_MAX_LOCKS];  /**< every lock created this boot */
    int  n_locks;
} P;

void fwh_pm_boot_reset(void)
{
    /* CONFIG_PM_DFS_INIT_AUTO (sdkconfig:1805) configures DFS at startup
     * with light sleep disabled; the firmware may enable it later.      */
    memset(&P, 0, sizeof P);
}

bool fwh_pm_light_sleep_mode(void)
{
    /* pm_impl.c mode selection: any lock keeps the chip out of LIGHT_SLEEP. */
    return P.light_sleep_en && P.type_count[ESP_PM_CPU_FREQ_MAX] == 0 &&
           P.type_count[ESP_PM_APB_FREQ_MAX] == 0 && P.type_count[ESP_PM_NO_LIGHT_SLEEP] == 0;
}

const char *fwh_pm_sleep_veto(void)
{
    /* Diagnostics only: why the PM mode is not LIGHT_SLEEP right now. */
    static char why[48];
    if (!P.light_sleep_en) {
        return "light sleep not enabled";
    }
    for (int i = 0; i < P.n_locks; ++i) {
        if (P.locks[i] != NULL && P.locks[i]->count > 0) {
            /* First holder in creation order names the veto. */
            snprintf(why, sizeof why, "lock \"%s\"", P.locks[i]->name);
            return why;
        }
    }
    return NULL;
}

/** @brief  rtc_clk_cpu_freq_mhz_to_config() validity on the S3 (40 MHz XTAL). */
static bool s3_freq_valid(int mhz)
{
    if (mhz == 240 || mhz == 160 || mhz == 80) {
        return true;                    /* PLL frequencies */
    }
    return mhz > 0 && mhz <= 40 && (40 % mhz) == 0;   /* XTAL dividers */
}

esp_err_t esp_pm_configure(const void *vconfig)
{
    const esp_pm_config_t *config = (const esp_pm_config_t *)vconfig;
    if (config == NULL) {
        fwh_fatal("esp_pm_configure(NULL)");
    }
    int min_freq_mhz = config->min_freq_mhz;
    int max_freq_mhz = config->max_freq_mhz;
    /* pm_impl.c lines 445-464. */
    if (min_freq_mhz > max_freq_mhz) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s3_freq_valid(min_freq_mhz)) {
        ESP_LOGW(PM_TAG, "invalid min_freq_mhz value (%d)", min_freq_mhz);
        return ESP_ERR_INVALID_ARG;
    }
    if (min_freq_mhz < 40 && min_freq_mhz < 10) {
        ESP_LOGW(PM_TAG, "min_freq_mhz should be >= %d", 10);
        return ESP_ERR_INVALID_ARG;
    }
    if (!s3_freq_valid(max_freq_mhz)) {
        ESP_LOGW(PM_TAG, "invalid max_freq_mhz value (%d)", max_freq_mhz);
        return ESP_ERR_INVALID_ARG;
    }
    /* APB 80 MHz; Wi-Fi is enabled (sdkconfig:2078) so the modem minimum,
     * also 80 MHz, applies; then never below min (lines 482-489).        */
    int apb_clk_freq = 80;
    int apb_max_freq = (max_freq_mhz < apb_clk_freq) ? max_freq_mhz : apb_clk_freq;
    if (apb_max_freq < min_freq_mhz) {
        apb_max_freq = min_freq_mhz;
    }
    ESP_LOGI(PM_TAG, "Frequency switching config: "
                     "CPU_MAX: %d, APB_MAX: %d, APB_MIN: %d, Light sleep: %s",
             max_freq_mhz, apb_max_freq, min_freq_mhz,
             config->light_sleep_enable ? "ENABLED" : "DISABLED");
    P.light_sleep_en = config->light_sleep_enable;
    return ESP_OK;
}

esp_err_t esp_pm_lock_create(esp_pm_lock_type_t lock_type, int arg, const char *name,
                             esp_pm_lock_handle_t *out_handle)
{
    (void)arg;
    if (out_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((int)lock_type < 0 || (int)lock_type > (int)ESP_PM_NO_LIGHT_SLEEP) {
        fwh_fatal("esp_pm_lock_create: bad lock type %d", (int)lock_type);
    }
    struct esp_pm_lock *l = (struct esp_pm_lock *)fwh_boot_alloc(sizeof *l);
    l->magic = PM_LOCK_MAGIC;
    l->type  = lock_type;
    l->count = 0;
    if (name != NULL) {
        strncpy(l->name, name, sizeof l->name - 1u);
    }
    /* Remember it for the sleep report; the model itself never needs the list. */
    if (P.n_locks < PM_MAX_LOCKS) {
        P.locks[P.n_locks++] = l;
    }
    *out_handle = l;
    return ESP_OK;
}

esp_err_t esp_pm_lock_acquire(esp_pm_lock_handle_t handle)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (handle->magic != PM_LOCK_MAGIC) {
        fwh_fatal("esp_pm_lock_acquire: invalid handle %p", (void *)handle);
    }
    /* pm_locks.c: the first holder switches the mode. */
    if (handle->count++ == 0) {
        P.type_count[handle->type]++;
    }
    return ESP_OK;
}

esp_err_t esp_pm_lock_release(esp_pm_lock_handle_t handle)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (handle->magic != PM_LOCK_MAGIC) {
        fwh_fatal("esp_pm_lock_release: invalid handle %p", (void *)handle);
    }
    if (handle->count == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    if (--handle->count == 0) {
        P.type_count[handle->type]--;
    }
    return ESP_OK;
}

/* ==========================================================================
 *  Task watchdog
 * ========================================================================== */

static const char *TWDT_TAG = "task_wdt";

/** One TWDT entry (twdt_entry_t). */
typedef struct {
    const fwh_task_t *task;             /**< NULL for an idle entry        */
    int               idle_core;        /**< core of an idle entry         */
    bool              has_reset;
} twdt_entry_t;

/** TWDT object; entries[0] is the list head (SLIST_INSERT_HEAD order). */
static struct {
    bool         inited;
    twdt_entry_t entries[FWH_MAX_TASKS + 2];
    int          n;
    uint64_t     timeout_us;
    uint64_t     last_feed_us;
} W;

void fwh_twdt_boot_reset(void)
{
    memset(&W, 0, sizeof W);
}

/** @brief  task_wdt_timer_feed(): restart the timer, clear every flag. */
static void twdt_feed(void)
{
    W.last_feed_us = fwh_now_us();
    for (int i = 0; i < W.n; ++i) {
        W.entries[i].has_reset = false;
    }
}

/** @brief  Insert at the head, as SLIST_INSERT_HEAD does. */
static twdt_entry_t *twdt_insert_head(void)
{
    if (W.n >= (int)(sizeof W.entries / sizeof W.entries[0])) {
        fwh_fatal("too many TWDT entries");
    }
    memmove(&W.entries[1], &W.entries[0], (size_t)W.n * sizeof W.entries[0]);
    W.n++;
    memset(&W.entries[0], 0, sizeof W.entries[0]);
    return &W.entries[0];
}

/** @brief  Mark @p e reset; feed when every other entry has reset too. */
static void twdt_reset_entry(twdt_entry_t *e)
{
    bool all_reset = true;
    for (int i = 0; i < W.n; ++i) {
        if (&W.entries[i] != e && !W.entries[i].has_reset) {
            all_reset = false;
        }
    }
    e->has_reset = true;
    if (all_reset) {
        twdt_feed();
    }
}

void fwh_twdt_main_task_init(void)
{
    /* app_startup.c main_task(): CONFIG_ESP_TASK_WDT_INIT with a 10 s,
     * panicking timer and both idle tasks subscribed (sdkconfig:1995-2002). */
    W.inited     = true;
    W.timeout_us = (uint64_t)CONFIG_ESP_TASK_WDT_TIMEOUT_S * 1000000ull;
    W.n          = 0;
    for (int core = 0; core < configNUMBER_OF_CORES; ++core) {
        twdt_entry_t *e = twdt_insert_head();
        e->task      = NULL;
        e->idle_core = core;
    }
    twdt_feed();
}

void fwh_twdt_idle_feed(void)
{
    if (!W.inited) {
        return;
    }
    /* idle_hook_cb on each core: esp_task_wdt_reset() for the idle task. */
    for (int core = 0; core < configNUMBER_OF_CORES; ++core) {
        for (int i = 0; i < W.n; ++i) {
            if (W.entries[i].task == NULL && W.entries[i].idle_core == core) {
                twdt_reset_entry(&W.entries[i]);
                break;
            }
        }
    }
}

void fwh_twdt_pause(uint64_t slept_us)
{
    if (W.inited) {
        W.last_feed_us += slept_us;
    }
}

uint64_t fwh_twdt_next_event_us(void)
{
    /* The counter is held while the chip sleeps (fwh_twdt_pause on wake). */
    if (!W.inited || W.n == 0 || fwh_asleep()) {
        return FWH_NEVER;
    }
    return W.last_feed_us + W.timeout_us;
}

void fwh_twdt_service(uint64_t now_us)
{
    if (!W.inited || W.n == 0 || fwh_asleep() || now_us < W.last_feed_us + W.timeout_us) {
        return;
    }
    /* task_wdt_isr(): print the culprits and the running tasks, then abort. */
    fwh_counters()->wdt_trips++;
    ESP_EARLY_LOGE(TWDT_TAG, "%s", "Task watchdog got triggered. "
                   "The following tasks/users did not reset the watchdog in time:");
    for (int i = 0; i < W.n; ++i) {
        const twdt_entry_t *e = &W.entries[i];
        if (e->has_reset) {
            continue;
        }
        char idle_name[8];
        const char *name;
        BaseType_t aff;
        if (e->task == NULL) {
            idle_name[0] = 'I'; idle_name[1] = 'D'; idle_name[2] = 'L'; idle_name[3] = 'E';
            idle_name[4] = (char)('0' + e->idle_core); idle_name[5] = '\0';
            name = idle_name;
            aff  = (BaseType_t)e->idle_core;
        } else {
            name = fwh_task_name(e->task);
            aff  = fwh_task_affinity(e->task);
        }
        const char *cpu = (aff == 0) ? " (CPU 0)" : (aff == 1) ? " (CPU 1)" : " (CPU 0/1)";
        ESP_EARLY_LOGE(TWDT_TAG, " - %s%s", name, cpu);
    }
    ESP_EARLY_LOGE(TWDT_TAG, "%s", "Tasks currently running:");
    for (int x = 0; x < configNUMBER_OF_CORES; ++x) {
        ESP_EARLY_LOGE(TWDT_TAG, "CPU %d: %s", x, fwh_kernel_running_name(x));
    }
    ESP_EARLY_LOGE(TWDT_TAG, "Aborting.");
    fwh_set_reset_hint(ESP_RST_TASK_WDT);
    fwh_console_printf("[fwhost] panic: abort() from the task watchdog ISR; rebooting\n");
    W.inited = false;                   /* nothing fires again before the reset */
    fwh_request_reset(FWHOST_RESET_PANIC);
}

esp_err_t esp_task_wdt_add(TaskHandle_t task_handle)
{
    if (!W.inited) {
        ESP_LOGE(TWDT_TAG, "%s(%d): TWDT was never initialized", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    const fwh_task_t *t = (task_handle != NULL) ? (const fwh_task_t *)(void *)task_handle
                                                : fwh_current();
    if (t == NULL) {
        fwh_fatal("esp_task_wdt_add(NULL) from interrupt context");
    }
    bool all_reset = true;
    for (int i = 0; i < W.n; ++i) {
        if (W.entries[i].task == t) {
            ESP_EARLY_LOGE(TWDT_TAG, "%s(%d): task is already subscribed", __func__, __LINE__);
            return ESP_ERR_INVALID_ARG;
        }
        if (!W.entries[i].has_reset) {
            all_reset = false;
        }
    }
    twdt_entry_t *e = twdt_insert_head();
    e->task = t;
    /* add_entry(): feed if every other entry has already reset. */
    if (all_reset) {
        twdt_feed();
    }
    return ESP_OK;
}

esp_err_t esp_task_wdt_reset(void)
{
    if (!W.inited) {
        ESP_LOGE(TWDT_TAG, "%s(%d): TWDT was never initialized", __func__, __LINE__);
        return ESP_ERR_INVALID_STATE;
    }
    const fwh_task_t *t = fwh_current();
    for (int i = 0; i < W.n; ++i) {
        if (t != NULL && W.entries[i].task == t) {
            twdt_reset_entry(&W.entries[i]);
            return ESP_OK;
        }
    }
    ESP_EARLY_LOGE(TWDT_TAG, "%s(%d): task not found", __func__, __LINE__);
    return ESP_ERR_NOT_FOUND;
}
