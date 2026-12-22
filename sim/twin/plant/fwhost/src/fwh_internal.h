/**
 * @file    fwh_internal.h
 * @brief   Contract between the host modules: kernel, peripheral models,
 *          storage, system services and the public API.
 *
 * @details Execution model (README, "Scheduler"):
 *            - Every FreeRTOS task is a Windows fibre. The scheduler runs on the
 *              thread's original fibre and is also the "interrupt context".
 *            - Code takes zero virtual time. Time moves only when every task is
 *              blocked; it then jumps to the earliest pending event.
 *            - The tick is floor((now - boot) / 10 ms). Timed waits end on tick
 *              boundaries, as FreeRTOS's delayed list does.
 *          One instance per process; all state is in the singleton `fwh_g`.
 */
#ifndef FWHOST_FWH_INTERNAL_H
#define FWHOST_FWH_INTERNAL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#include "fwhost.h"
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_partition.h"

/* ---- Constants ------------------------------------------------------------ */
#define FWH_NEVER          UINT64_MAX                              /**< no event     */
#define FWH_TICK_US        (1000000ull / (uint64_t)configTICK_RATE_HZ) /**< 10 000 us */
#define FWH_MAX_TASKS      16                                      /**< per boot     */
#define FWH_TASK_MAGIC     0x5441534Bu                             /**< 'TASK'       */
#define FWH_QUEUE_MAGIC    0x51554555u                             /**< 'QUEU'       */

/* ---- Fatal host error ------------------------------------------------------ */
/**
 * @brief  The host itself cannot continue (model misuse, a firmware call the
 *         model does not support, a zero-time busy loop). Prints and exits the
 *         process with status 3. Never used for chip behaviour: that resets.
 */
void fwh_fatal(const char *fmt, ...) __attribute__((__noreturn__, format(printf, 1, 2)));

/* ---- Tasks and wait lists --------------------------------------------------- */
typedef struct fwh_task fwh_task_t;

/** A list of blocked tasks, kept highest priority first, FIFO among equals. */
typedef struct {
    fwh_task_t *head;
} fwh_waitlist_t;

/* ---- Kernel (fwh_kernel.c) -------------------------------------------------- */
uint64_t    fwh_now_us(void);              /**< absolute virtual time             */
uint64_t    fwh_boot_us(void);             /**< absolute time of the last reset   */
TickType_t  fwh_tick(void);                /**< ticks since the last reset        */
uint64_t    fwh_tick_deadline_us(TickType_t ticks);  /**< abs. us of tick+ticks   */
bool        fwh_in_isr(void);              /**< scheduler / ISR context?          */
bool        fwh_asleep(void);              /**< chip in automatic light sleep?    */
fwh_task_t *fwh_current(void);             /**< running task, NULL in ISR context */
const char *fwh_task_name(const fwh_task_t *t);
int         fwh_task_core(const fwh_task_t *t);
BaseType_t  fwh_task_affinity(const fwh_task_t *t);

/**
 * @brief  Block the running task on @p wl (may be NULL) until it is woken or
 *         until absolute time @p wake_us (FWH_NEVER = no timeout).
 * @return true when woken by fwh_wake_one(), false on timeout.
 */
bool        fwh_block(fwh_waitlist_t *wl, uint64_t wake_us);

/** @brief  Wake the highest-priority waiter of @p wl; returns it or NULL. */
fwh_task_t *fwh_wake_one(fwh_waitlist_t *wl);

/** @brief  Count a non-blocking kernel call; a zero-time busy loop is fatal. */
void        fwh_spin_check(void);

/** @brief  Run an interrupt handler synchronously from task context (e.g. an
 *          interrupt that fires the moment a driver unmasks it). Returns the
 *          previous context; fwh_isr_exit() yields to a higher-priority task
 *          the handler woke, as portYIELD_FROM_ISR does.                    */
bool        fwh_isr_enter(void);
void        fwh_isr_exit(bool prev);

/** @brief  Per-boot zeroed allocation, freed at the next reset. */
void       *fwh_boot_alloc(size_t n);

/* Kernel-object helpers for the driver models (ISR-safe where named so). */
bool        fwh_queue_send_from_isr(QueueHandle_t q, const void *item);
bool        fwh_queue_receive_from_isr(QueueHandle_t q, void *out);
bool        fwh_queue_is_full(QueueHandle_t q);
UBaseType_t fwh_queue_spaces(QueueHandle_t q);
void        fwh_queue_reset(QueueHandle_t q);
QueueHandle_t fwh_binary_create(void);

/* Scheduler hooks (fwh_kernel.c) used by the system module. */
void        fwh_kernel_boot(void (*entry)(void));    /**< create the main task   */
void        fwh_kernel_teardown(void);               /**< drop every task/object */
void        fwh_kernel_run_until(uint64_t t_us);     /**< the event loop         */
void        fwh_kernel_init(void);
void        fwh_kernel_fini(void);
bool        fwh_kernel_task_was_running(void);       /**< called from a fibre?   */
void        fwh_kernel_leave_task(void) __attribute__((__noreturn__));
const char *fwh_kernel_running_name(int core);       /**< for the TWDT print     */

/* ---- System (fwh_system.c) ------------------------------------------------- */
/** Pending reset request; performed by the event loop. */
void        fwh_request_reset(fwhost_reset_kind_t kind);
bool        fwh_reset_pending(void);
void        fwh_perform_reset(void);                 /**< event loop only        */
/** abort() as the chip does it: print, set the panic hint unless one is set, reset. */
void        fwh_abort(const char *why) __attribute__((__noreturn__));
void        fwh_set_reset_hint(int reason);

/* Console sink: every byte the chip prints. */
void        fwh_console_write(const char *s, size_t n);
void        fwh_console_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void        fwh_log_boot_reset(void);                /**< per-boot log state     */

/* Trace hash (FNV-1a 64). */
void        fwh_trace(uint8_t kind, const void *data, size_t n);

/* The world and the counters. */
const fwhost_world_t *fwh_world(void);
fwhost_counters_t    *fwh_counters(void);

/* ---- Peripheral models: per-boot reset + scheduler services ------------------ */
void        fwh_uart_world_reset(void);              /**< forget the wire too    */
void        fwh_uart_boot_reset(void);
uint64_t    fwh_uart_next_event_us(void);
void        fwh_uart_service(uint64_t now_us);
void        fwh_uart_on_wake(void);

void        fwh_i2s_boot_reset(void);
uint64_t    fwh_i2s_next_event_us(void);
void        fwh_i2s_service(uint64_t now_us);

void        fwh_twdt_boot_reset(void);
uint64_t    fwh_twdt_next_event_us(void);
void        fwh_twdt_service(uint64_t now_us);
void        fwh_twdt_idle_feed(void);
void        fwh_twdt_pause(uint64_t slept_us);
void        fwh_twdt_main_task_init(void);           /**< esp_task_wdt_init()    */

void        fwh_pm_boot_reset(void);
bool        fwh_pm_light_sleep_mode(void);           /**< PM_MODE_LIGHT_SLEEP?   */
const char *fwh_pm_sleep_veto(void);                 /**< why not, or NULL       */

/* ---- Light-sleep veto report (fwh_kernel.c), cumulative per host ------------ */
size_t      fwh_sleep_vetoes(fwhost_sleep_veto_t *out, size_t cap);
void        fwh_sleep_vetoes_clear(void);

void        fwh_gpio_boot_reset(void);
void        fwh_usj_boot_reset(void);

/* ---- Storage (fwh_storage.c): survives resets -------------------------------- */
void        fwh_storage_init(void);
void        fwh_storage_fini(void);
void        fwh_storage_boot_reset(void);            /**< handles / init flag    */
size_t      fwh_flash_flightlog_size(void);
uint8_t    *fwh_flash_flightlog_bytes(void);
size_t      fwh_nvs_export(uint8_t *out, size_t cap);
int         fwh_nvs_import(const uint8_t *in, size_t len);

/* ---- USJ host side (fwh_periph.c) ------------------------------------------- */
int         fwh_usj_host_send(const uint8_t *data, size_t len);

/* ---- Partitions beyond the recorder (fwh_storage.c), v1.70 ------------------- */
/** esp_flash's code for a failed chip operation (spi_flash_mmap.h, IDF 6.0.1). */
#define FWH_ERR_FLASH_OP_FAIL  (ESP_ERR_FLASH_BASE + 1)
const esp_partition_t *fwh_part_by_label(const char *label);  /**< NULL if absent */
uint8_t    *fwh_part_bytes(const esp_partition_t *p);         /**< NULL: not backed */
int         fwh_part_count(void);
const esp_partition_t *fwh_part_at(int i);
/** The next @p n_ops program/erase calls on @p label fail. 0, or -1 if no
 *  backed partition has that label. */
int         fwh_flash_fail(const char *label, uint32_t n_ops);

/* ---- OTA calls and the boot chain (fwh_ota.c), v1.70 ------------------------- */
void        fwh_ota_init(void);                      /**< at create: defaults, field otadata */
bool        fwh_updater_layout(void);                /**< the table has otadata  */
int         fwh_ota_set_state(uint32_t state);       /**< ESP_OTA_IMG_* or FWHOST_OTA_NO_ENTRY */
int         fwh_ota_get_state(uint32_t *state);
int         fwh_set_boot_chain(const fwhost_boot_chain_t *c);
void        fwh_get_boot_chain(fwhost_boot_chain_t *c);
void        fwh_get_boot_stats(fwhost_boot_stats_t *s);
void        fwh_ota_power_on_fill(uint32_t poweron_count);   /**< RTC FAST garbage */
/**
 * @brief  The bootloader (and the updater) after a reset of @p kind whose
 *         esp_reset_reason is @p reason. false: the flight program starts now.
 *         true: the updater runs first; the event loop waits until
 *         fwh_boot_next_event_us() and calls fwh_system_service(), which hands
 *         over (fwh_boot_handover) and starts the flight program.
 */
bool        fwh_boot_route(fwhost_reset_kind_t kind, int reason);
uint64_t    fwh_boot_next_event_us(void);            /**< handover time or FWH_NEVER */
bool        fwh_boot_in_updater(void);               /**< the updater is running */
void        fwh_boot_handover(void);                 /**< updater -> flight program */
void        fwh_boot_power_off(void);                /**< power lost: no app, no handover */
bool        fwh_powered_off(void);                   /**< fwh_system.c: the chip has no power */
void        fwh_system_service(uint64_t now_us);     /**< event loop: due handover */

#endif /* FWHOST_FWH_INTERNAL_H */
