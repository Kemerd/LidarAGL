/**
 * @file    boot_confirm.h
 * @brief   v1.70: the flight program confirms its own image, and reports the
 *          reset that really started it (USB-drive updater, D-089).
 *
 * @details Since v1.70 the flight program runs from `ota_0` behind the USB-drive
 *          updater (`factory`), with ESP-IDF app rollback enabled. Two duties
 *          follow from firmware/esp32s3_lidaragl_updater/DESIGN.md, "What the
 *          flight program does":
 *
 *          1. CONFIRM. A freshly selected image boots PENDING_VERIFY. It must
 *             call esp_ota_mark_app_valid_cancel_rollback() once it has run
 *             BOOT_CONFIRM_RUN_MS with its three flight tasks (sensor, logic,
 *             audio) alive, and before any restart it asks for itself. If it
 *             resets unconfirmed, the bootloader marks it ABORTED and the box
 *             goes through the updater, which selects it again: a restart lost.
 *             The evidence of life is each task's own loop pass (it calls
 *             boot_confirm_alive() where it feeds the task watchdog), never a
 *             timer alone. A silent sensor does not block it: the sensor task
 *             loops whether or not bytes arrive.
 *             The write erases an otadata sector, which stalls the flash cache,
 *             so it is made only while audio_is_quiet() (the flight recorder's
 *             own rule for its erases), from the main task, which runs below
 *             every flight task: no flight task ever waits for it. An image that
 *             is already confirmed writes nothing.
 *
 *          2. REPORT THE ORIGINAL RESET. After a power-on the updater runs first
 *             and restarts into the flight program, which on its own would only
 *             see ESP_RST_SW. The bootloader and the updater keep the original
 *             reason in the boot record of
 *             firmware/esp32s3_lidaragl_updater/shared/boot_handoff.h;
 *             boot_reset_reason() reads it for the flight recorder's boot event
 *             and falls back to esp_reset_reason() when the record is missing,
 *             corrupt or says this boot did not come through the updater.
 *
 *          The decision part (bc_*) is pure C with no ESP-IDF header, so the host
 *          test suite can prove it on a desktop compiler (build with UNIT_TEST
 *          defined and the shared/ folder on the include path). The rest is the
 *          thin ESP-IDF glue and is compiled only in the firmware build.
 */
#ifndef LIDARAGL_BOOT_CONFIRM_H
#define LIDARAGL_BOOT_CONFIRM_H

#include <stdbool.h>
#include <stdint.h>

#include "boot_handoff.h"   /* boot_handoff_t: the record shared with the updater */

#ifdef __cplusplus
extern "C" {
#endif

/* ===========================================================================
 *  Pure decision logic (host-testable)
 * ===========================================================================*/

/** The three flight tasks whose loop passes are the evidence of life. */
typedef enum {
    BC_TASK_SENSOR = 0,   /**< sf30c.c sensor_task                              */
    BC_TASK_LOGIC,        /**< app_main.c logic_task                            */
    BC_TASK_AUDIO,        /**< audio.c audio_task                               */
    BC_TASK_COUNT
} bc_task_t;

/** What otadata says about the running image, reduced to what decides. */
typedef enum {
    BC_SLOT_NOT_OTA = 0,  /**< not running from an OTA slot (no rollback state) */
    BC_SLOT_CONFIRMED,    /**< VALID, or UNDEFINED (never rolled back): no write */
    BC_SLOT_UNCONFIRMED,  /**< PENDING_VERIFY or any other state: confirm it    */
    BC_SLOT_UNREADABLE,   /**< otadata could not be read: nothing can be written */
} bc_slot_t;

/** A snapshot of the tasks' loop passes. */
typedef struct {
    uint32_t beats[BC_TASK_COUNT];    /**< passes counted since boot (0 = never) */
    uint32_t last_ms[BC_TASK_COUNT];  /**< ms since boot of the latest pass      */
} bc_beats_t;

/** The decision's memory between steps. */
typedef struct {
    bool     window_open;      /**< all three tasks alive since window_start_ms */
    uint32_t window_start_ms;  /**< when they were first seen alive together    */
    unsigned tries;            /**< confirm writes that failed                  */
    uint32_t next_try_ms;      /**< earliest time of the next write             */
    bool     finished;         /**< confirmed, or nothing (more) to do          */
} bc_state_t;

/** What the caller does after a step. */
typedef enum {
    BC_ACT_WAIT = 0,      /**< keep looking, step again after BOOT_CONFIRM_PERIOD_MS */
    BC_ACT_CONFIRM,       /**< write the confirmation now (audio is quiet)          */
    BC_ACT_STOP,          /**< nothing left to do: stop stepping                    */
} bc_action_t;

/** @brief Start a fresh decision (all fields cleared). NULL is ignored. */
void bc_init(bc_state_t *st);

/**
 * @brief Is one task alive at @p now_ms?
 * @details Alive = it has looped at least once and its latest pass is no older
 *          than BOOT_CONFIRM_ALIVE_MAX_MS. A latest pass stamped AFTER @p now_ms
 *          (the snapshot raced a fresh pass) counts as age 0.
 * @return false for a NULL snapshot or an out-of-range task
 */
bool bc_task_alive(const bc_beats_t *b, bc_task_t task, uint32_t now_ms);

/**
 * @brief One decision step.
 *
 * @param st          decision memory (NULL: BC_ACT_STOP)
 * @param slot        the running image's otadata verdict
 * @param b           the tasks' loop passes (NULL: no task counts as alive)
 * @param now_ms      ms since boot
 * @param audio_quiet audio_is_quiet() right now
 * @return BC_ACT_CONFIRM only when the image is unconfirmed, all three tasks
 *         have been alive together for BOOT_CONFIRM_RUN_MS, the audio is quiet,
 *         the retry delay has passed and the tries are not used up.
 */
bc_action_t bc_step(bc_state_t *st, bc_slot_t slot, const bc_beats_t *b, uint32_t now_ms,
                    bool audio_quiet);

/**
 * @brief Tell the decision how the write went.
 * @param ok  true: confirmed, the decision is finished; false: one more failed
 *            try, the next one no sooner than BOOT_CONFIRM_RETRY_MS from now
 */
void bc_record_result(bc_state_t *st, bool ok, uint32_t now_ms);

/**
 * @brief The reset reason the flight recorder should record.
 *
 * @details The boot record says, when it is valid and carries
 *          BOOT_HANDOFF_F_VIA_UPDATER, that this boot is the updater's handover
 *          restart; its `detail` is the esp_reset_reason_t the updater saw at its
 *          own start (power-on, brownout, panic, ...). That is returned when it
 *          is a known reason (1..BC_RESET_REASON_MAX). A handover record whose
 *          detail is not usable but whose ROM reason is the chip power-on gives
 *          ESP_RST_POWERON. Anything else (no record, a corrupt one, a direct
 *          boot) gives @p esp_reason, the program's own esp_reset_reason().
 *
 * @param rec        the record read at boot (NULL = none)
 * @param esp_reason esp_reset_reason() of this boot
 */
int bc_original_reset_reason(const boot_handoff_t *rec, int esp_reason);

/*  esp_reset_reason_t values this file needs, from ESP-IDF 6.0.1
 *  components/esp_system/include/esp_system.h (the enum counts from
 *  ESP_RST_UNKNOWN = 0; ESP_RST_CPU_LOCKUP = 15 is its last member).          */
#define BC_RESET_REASON_POWERON  1
#define BC_RESET_REASON_MAX      15

/** @brief Short text of a slot verdict, for the console. */
const char *bc_slot_text(bc_slot_t s);

/* ===========================================================================
 *  Firmware glue (ESP-IDF build only)
 * ===========================================================================*/
#ifndef UNIT_TEST

/**
 * @brief A flight task's loop pass. Call it where the task feeds the task
 *        watchdog. Two word stores, no lock, no wait: safe on every pass.
 */
void boot_confirm_alive(bc_task_t task);

/**
 * @brief The original reset reason of this boot (see bc_original_reset_reason).
 * @details Read once and cached, so every caller sees the same answer even if
 *          the record is rewritten later. Safe to call before anything else.
 */
int boot_reset_reason(void);

/**
 * @brief The confirmation loop. Call it from app_main once the flight tasks are
 *        created. Returns at once when there is nothing to confirm; otherwise it
 *        steps every BOOT_CONFIRM_PERIOD_MS until the image is confirmed or the
 *        tries are used up, then returns. Runs in the main task (priority 1).
 */
void boot_confirm_run(void);

/**
 * @brief Confirm the running image if it is not yet confirmed, then restart.
 * @details For every restart the program asks for itself (config menu, bench
 *          reboot requests). Waits up to BOOT_CONFIRM_RESTART_QUIET_MS for the
 *          audio to fall quiet before writing. A failed write is logged; the
 *          restart happens regardless (the updater re-selects the image).
 */
void boot_confirm_restart(void) __attribute__((__noreturn__));

#endif /* !UNIT_TEST */

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_BOOT_CONFIRM_H */
