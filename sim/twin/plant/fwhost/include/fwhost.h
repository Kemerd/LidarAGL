/**
 * @file    fwhost.h
 * @brief   Public API of the LidarAGL firmware host: the UNMODIFIED flight
 *          application, all of its FreeRTOS tasks, run in deterministic virtual
 *          time against modelled ESP32-S3 peripherals.
 *
 * @details One host instance per process (the firmware's statics are global).
 *          Everything the firmware sees comes from the world (fwhost_world_t):
 *          the host never invents a sensor byte, a button press or a USB host.
 *
 *          Time is virtual and advances only inside fwhost_run_until(). All
 *          times in this API are ABSOLUTE virtual time since fwhost_create(),
 *          in microseconds (UART wire times in nanoseconds). The firmware's own
 *          clock (esp_timer_get_time) restarts from zero at every chip reset.
 *
 *          Typical use:
 *          @code
 *          fwhost_t *h = fwhost_create(&world);
 *          fwhost_power_on(h);
 *          fwhost_run_until(h, 120ull * 1000000ull);
 *          fwhost_get_counters(h, &c);
 *          fwhost_destroy(h);
 *          @endcode
 */
#ifndef FWHOST_H
#define FWHOST_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque host instance. */
typedef struct fwhost fwhost_t;

/** Reset kinds the world can inject. Values are stable. */
typedef enum {
    FWHOST_RESET_POWERON  = 1,  /**< Power cycle: RTC no-init data is lost.            */
    FWHOST_RESET_SW       = 2,  /**< Software reset (as esp_restart()).                */
    FWHOST_RESET_TASK_WDT = 3,  /**< Task-watchdog abort (hint ESP_RST_TASK_WDT).      */
    FWHOST_RESET_BROWNOUT = 4,  /**< Brown-out detector ISR path (hint ESP_RST_BROWNOUT). */
    FWHOST_RESET_PANIC    = 5,  /**< abort()/exception panic (hint ESP_RST_PANIC).     */
} fwhost_reset_kind_t;

/** Flags of a byte on the UART wire. A byte with FWHOST_UART_FRAME_ERR is how the
 *  world injects a framing error: the receiver raises FRM_ERR status for it, and
 *  the driver posts UART_FRAME_ERR only if the firmware enabled that interrupt. */
#define FWHOST_UART_FRAME_ERR   0x01u   /**< Stop bit sampled low (framing error).    */

/** One byte the world puts on a UART RX wire. */
typedef struct {
    uint64_t start_ns;  /**< Absolute virtual time of the start bit, ns.               */
    uint32_t baud;      /**< Bit rate the byte was sent at (8N1 framing assumed).       */
    uint8_t  value;     /**< Data bits as the receiver samples them.                    */
    uint8_t  flags;     /**< FWHOST_UART_* flags.                                       */
} fwhost_uart_byte_t;

/**
 * @brief  The world: every input and output of the modelled chip.
 *
 * @details Callbacks may be NULL; a NULL input means "nothing connected" (no
 *          byte, button released, no USB host). Callbacks are invoked from
 *          inside fwhost_run_until() and must not call back into the host.
 */
typedef struct {
    void *ctx;  /**< Passed to every callback. */

    /** Next byte on UART @p port's RX wire starting at or after @p after_ns.
     *  Return false when the wire stays idle forever. Must be monotonic. */
    bool (*uart_rx_next)(void *ctx, int port, uint64_t after_ns, fwhost_uart_byte_t *out);

    /** A byte the firmware transmitted, with its wire start time. */
    void (*uart_tx)(void *ctx, int port, uint64_t start_ns, uint8_t byte);

    /** Light-sleep hook: called for every RX byte that arrives while the chip is
     *  in light sleep. Return false to lose the byte; may edit it. NULL = the
     *  byte is delivered unchanged (no source says otherwise; README). */
    bool (*sleep_rx_filter)(void *ctx, int port, fwhost_uart_byte_t *byte);

    /** One finished I2S DMA buffer as it starts to play: @p frames interleaved
     *  L/R 16-bit samples at @p sample_rate, first sample at @p t_us. */
    void (*i2s_out)(void *ctx, uint64_t t_us, const int16_t *lr, size_t frames,
                    uint32_t sample_rate);

    /** Level the world drives on a GPIO: return true when the pin is pulled to
     *  ground (the config button on GPIO4 shorts it). */
    bool (*gpio_grounded)(void *ctx, int gpio, uint64_t t_us);

    /** Is a USB host attached to the USB-Serial-JTAG port at @p t_us? */
    bool (*usj_host_present)(void *ctx, uint64_t t_us);

    /** One complete console line (no newline), with its virtual time. */
    void (*log_line)(void *ctx, uint64_t t_us, const char *line);

    /** A chip reset happened. @p reason is the esp_reset_reason_t the next boot reports. */
    void (*on_reset)(void *ctx, uint64_t t_us, fwhost_reset_kind_t kind, int reason);
} fwhost_world_t;

/** Counters since fwhost_create(). */
typedef struct {
    uint32_t resets_by_reason[16];      /**< Indexed by esp_reset_reason_t.               */
    uint32_t boots;                     /**< app_main entries.                            */
    uint32_t wdt_trips;                 /**< Task-watchdog timeouts.                      */
    uint32_t panics;                    /**< Panic resets (abort, assert, ESP_ERROR_CHECK). */
    uint64_t uart_rx_bytes;             /**< Bytes that entered an RX FIFO.               */
    uint64_t uart_rx_bytes_unrouted;    /**< Bytes on a wire with no driver/pin/baud match. */
    uint64_t uart_rx_frame_errors;      /**< Bytes received with a framing error.         */
    uint64_t uart_fifo_overflows;       /**< RX FIFO overflow interrupts (FIFO reset).    */
    uint64_t uart_bytes_lost;           /**< Bytes destroyed by overflow / FIFO reset.    */
    uint64_t uart_buffer_full;          /**< Ring-full events (driver stashes and masks). */
    uint64_t uart_events_dropped;       /**< Driver events lost to a full event queue.    */
    uint64_t uart_tx_bytes;             /**< Bytes transmitted.                           */
    uint64_t i2s_buffers;               /**< DMA buffers played.                          */
    uint64_t i2s_underruns;             /**< Buffers played without being fully refilled. */
    uint64_t i2s_queue_overflows;       /**< EOF with a full message queue (oldest dropped). */
    uint64_t light_sleeps;              /**< Light-sleep entries.                         */
    uint64_t time_asleep_us;            /**< Total time in light sleep.                   */
    uint64_t uart_frame_err_events;     /**< UART_FRAME_ERR events the driver posted. The
                                             driver posts one only while the firmware has
                                             UART_INTR_FRAM_ERR enabled (uart_enable_intr_mask);
                                             uart_driver_install alone leaves it masked.    */
} fwhost_counters_t;

/** Most distinct reasons the light-sleep veto report keeps. */
#define FWHOST_MAX_SLEEP_VETOES 16

/**
 * One line of the light-sleep veto report: idle time (every task blocked, CPU
 * awake) charged to the reason the idle task did not enter light sleep.
 */
typedef struct {
    char     reason[64];   /**< "pm: lock \"<name>\"", "pm: light sleep not enabled",
                                or "short idle: next unblock is task <name>" */
    uint64_t idle_us;      /**< Awake idle time charged to it since create.  */
} fwhost_sleep_veto_t;

/** @brief  Create the (single) host. NULL on bad arguments or if one exists. */
fwhost_t *fwhost_create(const fwhost_world_t *world);

/** @brief  Apply power: power-on reset and boot. 0 on success. */
int fwhost_power_on(fwhost_t *h);

/** This host has fwhost_power_off() (v1.70 twin: a full power loss in flight). */
#define FWHOST_HAS_POWER_OFF 1

/**
 * @brief  Take power away now: a full power loss, not a reset.
 *
 * @details Everything in RAM and every peripheral stops, the updater (if one
 *          is running) is cut off, and the RTC domain loses its contents (the
 *          reset-hint register and RTC memory are refilled at the next power-on,
 *          as a chip that lost power finds them). Flash (NVS, the recorder,
 *          otadata) keeps what it holds. Virtual time goes on through
 *          fwhost_run_until() with nothing running: no console line, no I2S
 *          buffer, no UART byte taken, no light sleep. fwhost_power_on() applies
 *          power again (ROM reason chip power-on, the reset the world's on_reset
 *          sees). A second power_off while off does nothing.
 * @return 0; -1 for a bad handle.
 */
int fwhost_power_off(fwhost_t *h);

/** @brief  true while the chip has no power (between power_off and power_on). */
bool fwhost_powered_off(const fwhost_t *h);

/** @brief  Run until absolute virtual time @p t_us (inclusive of events at it). */
int fwhost_run_until(fwhost_t *h, uint64_t t_us);

/** @brief  Inject a reset of @p kind now; the new boot starts at the same instant. */
int fwhost_inject_reset(fwhost_t *h, fwhost_reset_kind_t kind);

/** @brief  Current absolute virtual time, us. */
uint64_t fwhost_now_us(const fwhost_t *h);

/** @brief  Copy the counters. */
void fwhost_get_counters(const fwhost_t *h, fwhost_counters_t *out);

/** @brief  FNV-1a 64 over every console line, I2S buffer, UART TX byte and reset. */
uint64_t fwhost_trace_hash(const fwhost_t *h);

/**
 * @brief  Copy up to @p cap lines of the light-sleep veto report into @p out
 *         (may be NULL). Returns the number of lines the report holds.
 */
size_t fwhost_sleep_vetoes(const fwhost_t *h, fwhost_sleep_veto_t *out, size_t cap);

/** @brief  Size of the `flightlog` partition, bytes. */
size_t fwhost_flightlog_size(const fwhost_t *h);

/** @brief  Copy the `flightlog` partition bytes. Returns bytes copied. */
size_t fwhost_flightlog_export(const fwhost_t *h, uint8_t *out, size_t cap);

/** @brief  Replace the `flightlog` partition bytes (exact size). 0 on success. */
int fwhost_flightlog_import(fwhost_t *h, const uint8_t *in, size_t len);

/**
 * @brief  Serialise NVS. With @p out NULL returns the size needed.
 * @details Format "FWNVS1\0\0", u32 count, then per entry: ns[16], key[16],
 *          u8 type, u32 len, len bytes (little endian). Documented in README.
 */
size_t fwhost_nvs_export(const fwhost_t *h, uint8_t *out, size_t cap);

/** @brief  Replace NVS from an fwhost_nvs_export() image. 0 on success. */
int fwhost_nvs_import(fwhost_t *h, const uint8_t *in, size_t len);

/** @brief  Bytes a present USB host sends now (needs usj_host_present). 0 on success. */
int fwhost_usj_host_send(fwhost_t *h, const uint8_t *data, size_t len);

/* ==========================================================================
 *  v1.70: the USB-drive updater in front of the flight program
 * ==========================================================================
 *  On a partition table with an `otadata` partition (this tree's v1.70) every
 *  reset goes through a model of the bootloader and of the updater
 *  (src/fwh_ota.c): a chip power-on runs the updater first, which hands over
 *  to the flight program after poweron_us; a reset of an image that never
 *  confirmed itself is rolled back to the updater, which selects it again
 *  after select_us (crash_look_us more after a panic or a watchdog). The
 *  world's on_reset callback reports the reset that started the chain; the
 *  flight program itself starts when the updater hands over and sees
 *  ESP_RST_SW, with the original reason in the boot record. On a table
 *  without otadata (v1.65 as flown) none of this applies.
 */
#define FWHOST_HAS_BOOT_CHAIN 1

/** fwhost_ota_set_state(): otadata holds no entry for ota_0 (as a cable flash
 *  of ota_data_initial.bin leaves it). The other values are esp_ota_img_states_t:
 *  0 NEW, 1 PENDING_VERIFY, 2 VALID, 3 INVALID, 4 ABORTED, 0xFFFFFFFF UNDEFINED. */
#define FWHOST_OTA_NO_ENTRY 0xFFFFFFFEu

/** Times the updater takes before it restarts into the flight program. */
typedef struct {
    uint64_t poweron_us;     /**< chip power-on, no drive: reset -> handover
                                  (default UPD_ATTACH_WINDOW_MS, DESIGN.md 1.1 s) */
    uint64_t select_us;      /**< a non-power-on reset routed to the updater
                                  (first install, restart before confirmation):
                                  reset -> handover (default 0, DESIGN "at once") */
    uint64_t crash_look_us;  /**< added after a panic or a watchdog
                                  (default UPD_CRASH_LOOK_MS, DESIGN 10 s)        */
} fwhost_boot_chain_t;

/** What the boot chain did since fwhost_create(). */
typedef struct {
    uint32_t updater_runs;        /**< boots that went through the updater            */
    uint32_t direct_boots;        /**< boots straight into the flight program         */
    uint32_t selects;             /**< updater re-selections of ota_0 (state NEW)     */
    uint32_t aborted_marks;       /**< PENDING_VERIFY entries the bootloader aborted  */
    uint32_t confirms;            /**< confirm writes the flight program made         */
    uint32_t otadata_writes;      /**< otadata sector rewrites by anyone              */
    uint32_t ota_state;           /**< ota_0's otadata state now (or NO_ENTRY)        */
    uint64_t updater_us;          /**< total time spent in the updater                */
    uint64_t last_boot_delay_us;  /**< reset -> flight program start, the last boot   */
} fwhost_boot_stats_t;

/** @brief  true when the partition table has the v1.70 updater layout. */
bool fwhost_has_updater(const fwhost_t *h);

/** @brief  Set the updater's times. 0, or -1 for NULL or a time above 10 min. */
int fwhost_set_boot_chain(fwhost_t *h, const fwhost_boot_chain_t *c);

/** @brief  Read the updater's times. */
int fwhost_get_boot_chain(const fwhost_t *h, fwhost_boot_chain_t *out);

/**
 * @brief  Give ota_0 an otadata state (a fresh host starts VALID: a unit in the
 *         field). @p state: an esp_ota_img_states_t value or FWHOST_OTA_NO_ENTRY.
 * @return 0; -1 without the updater layout; -2 for an unknown state.
 */
int fwhost_ota_set_state(fwhost_t *h, uint32_t state);

/** @brief  ota_0's otadata state now. 0, or -1 without the updater layout. */
int fwhost_ota_get_state(const fwhost_t *h, uint32_t *state);

/**
 * @brief  Make the next @p n_ops program/erase calls the FIRMWARE makes on the
 *         partition labelled @p label fail with ESP_ERR_FLASH_OP_FAIL, writing
 *         nothing (0 clears it). 0, or -1 if no data partition has that label.
 */
int fwhost_flash_fail(fwhost_t *h, const char *label, uint32_t n_ops);

/** @brief  Copy the boot-chain statistics. */
void fwhost_boot_stats(const fwhost_t *h, fwhost_boot_stats_t *out);

/** @brief  Destroy the host and every fibre. */
void fwhost_destroy(fwhost_t *h);

#ifdef __cplusplus
}
#endif

#endif /* FWHOST_H */
