/**
 * @file    boot_confirm.c
 * @brief   v1.70: image confirmation and the original reset reason. See
 *          boot_confirm.h for the contract and the reasoning.
 *
 * @details Two halves:
 *            - the bc_* decision, pure C (built into the host tests with
 *              UNIT_TEST defined);
 *            - the ESP-IDF glue below the UNIT_TEST fence: the tasks' loop-pass
 *              stamps, the otadata reads and writes (app_update, ESP-IDF 6.0.1
 *              components/app_update/esp_ota_ops.c), the boot record read
 *              (shared/boot_handoff.h) and the restart wrapper.
 */
#include "boot_confirm.h"
#include "config.h"

#include <stddef.h>
#include <string.h>

/* ===========================================================================
 *  Pure decision logic
 * ===========================================================================*/

void bc_init(bc_state_t *st)
{
    /* A NULL state has nothing to clear; bc_step() refuses it too. */
    if (st == NULL) {
        return;
    }
    memset(st, 0, sizeof *st);
}

bool bc_task_alive(const bc_beats_t *b, bc_task_t task, uint32_t now_ms)
{
    /* Garbage in: no snapshot, or a task index outside the three. */
    if (b == NULL || (unsigned)task >= (unsigned)BC_TASK_COUNT) {
        return false;
    }
    /* Never looped: not alive, however young the boot is. */
    if (b->beats[task] == 0u) {
        return false;
    }
    /* Age of the latest pass. Unsigned subtraction survives the 49-day wrap;
     * a pass stamped after now (the snapshot raced it) is simply fresh.      */
    uint32_t last = b->last_ms[task];
    uint32_t age  = (now_ms - last <= UINT32_MAX / 2u) ? (now_ms - last) : 0u;
    return age <= BOOT_CONFIRM_ALIVE_MAX_MS;
}

bc_action_t bc_step(bc_state_t *st, bc_slot_t slot, const bc_beats_t *b, uint32_t now_ms,
                    bool audio_quiet)
{
    /* No memory, no decision: the caller stops. */
    if (st == NULL) {
        return BC_ACT_STOP;
    }
    /* Done already, or nothing that a write could change: an image that is
     * confirmed (or carries no rollback state) writes nothing, and an otadata
     * that cannot be read cannot be written either.                          */
    if (st->finished || slot != BC_SLOT_UNCONFIRMED) {
        st->finished = true;
        return BC_ACT_STOP;
    }
    /* Out of tries: leave it to the updater, which re-selects an unconfirmed
     * image at the next power-on instead of stranding it (DESIGN.md).        */
    if (st->tries >= BOOT_CONFIRM_MAX_TRIES) {
        st->finished = true;
        return BC_ACT_STOP;
    }

    /* Evidence of life: every one of the three flight tasks looped recently. */
    bool all_alive = true;
    for (unsigned t = 0; t < (unsigned)BC_TASK_COUNT; ++t) {
        if (!bc_task_alive(b, (bc_task_t)t, now_ms)) {
            all_alive = false;
            break;
        }
    }
    /* The window runs only while all three are alive together; any task that
     * goes quiet closes it, and the full run time starts again from scratch. */
    if (!all_alive) {
        st->window_open = false;
        return BC_ACT_WAIT;
    }
    if (!st->window_open) {
        st->window_open     = true;
        st->window_start_ms = now_ms;
    }

    /* Not yet run long enough with all three alive. */
    if ((uint32_t)(now_ms - st->window_start_ms) < BOOT_CONFIRM_RUN_MS) {
        return BC_ACT_WAIT;
    }
    /* A failed write waits out the retry delay (signed compare: wrap-safe). */
    if (st->tries > 0u && (int32_t)(now_ms - st->next_try_ms) < 0) {
        return BC_ACT_WAIT;
    }
    /* The write erases a flash sector and stalls the cache: only in silence. */
    if (!audio_quiet) {
        return BC_ACT_WAIT;
    }
    return BC_ACT_CONFIRM;
}

void bc_record_result(bc_state_t *st, bool ok, uint32_t now_ms)
{
    if (st == NULL) {
        return;
    }
    /* Confirmed: nothing more to do this boot. */
    if (ok) {
        st->finished = true;
        return;
    }
    /* One more failed try; the next no sooner than the retry delay. */
    st->tries++;
    st->next_try_ms = now_ms + BOOT_CONFIRM_RETRY_MS;
}

int bc_original_reset_reason(const boot_handoff_t *rec, int esp_reason)
{
    /* No record, or one this layout did not write: the program's own view. */
    if (rec == NULL || !boot_handoff_valid(rec)) {
        return esp_reason;
    }
    /* Only the updater's handover restart carries an older reset forward. A
     * direct boot's record describes this very reset, which esp_reset_reason()
     * already reports with more detail (the panic/brownout/watchdog hints).  */
    if ((boot_handoff_flags(rec->value) & BOOT_HANDOFF_F_VIA_UPDATER) == 0u) {
        return esp_reason;
    }
    /* The updater's own esp_reset_reason(), when it is a known value. */
    if (rec->detail >= (uint32_t)BC_RESET_REASON_POWERON &&
        rec->detail <= (uint32_t)BC_RESET_REASON_MAX) {
        return (int)rec->detail;
    }
    /* No usable detail: the ROM reason still tells a chip power-on apart. */
    if (boot_handoff_rom_reason(rec->value) == BOOT_HANDOFF_ROM_POWER_ON) {
        return BC_RESET_REASON_POWERON;
    }
    return esp_reason;
}

const char *bc_slot_text(bc_slot_t s)
{
    switch (s) {
    case BC_SLOT_NOT_OTA:     return "not an OTA slot";
    case BC_SLOT_CONFIRMED:   return "confirmed";
    case BC_SLOT_UNCONFIRMED: return "not confirmed";
    case BC_SLOT_UNREADABLE:  return "otadata unreadable";
    }
    return "?";
}

/* ===========================================================================
 *  Firmware glue (ESP-IDF build only)
 * ===========================================================================*/
#ifndef UNIT_TEST

#include "audio.h"               /* audio_is_quiet(): write only in silence     */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"          /* esp_restart(), esp_reset_reason()           */
#include "esp_ota_ops.h"         /* app_update: running partition, its state    */

static const char *TAG = "bconf";

/*  Loop-pass stamps, one writer each (its own task), read by the main task.
 *  Aligned 32-bit stores are single instructions on the Xtensa LX7, so a
 *  reader sees either the old or the new word, never a torn one.             */
static volatile uint32_t s_beats[BC_TASK_COUNT];
static volatile uint32_t s_last_ms[BC_TASK_COUNT];

/*  Set once the running image is known to be confirmed (by this boot's write,
 *  or found so), so the restart wrapper does not read otadata again.         */
static volatile bool s_confirmed = false;

/*  One writer of otadata at a time: the main task's loop and a restart asked
 *  for by the bench (sensor task) could otherwise interleave two
 *  read-erase-write sequences on the same sector.                            */
static bool s_write_claim = false;   /* touched only through __atomic_* */

/** @brief Milliseconds since this boot (esp_timer counts from the reset). */
static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void boot_confirm_alive(bc_task_t task)
{
    /* An out-of-range index from a future caller is ignored, not trusted. */
    if ((unsigned)task >= (unsigned)BC_TASK_COUNT) {
        return;
    }
    /* Stamp first, count second: a reader that sees the new count also sees a
     * stamp at least as new (the stores are in program order on one core).   */
    s_last_ms[task] = now_ms();
    s_beats[task]   = s_beats[task] + 1u;
}

/** @brief Copy the tasks' stamps for one decision. */
static void snapshot(bc_beats_t *b)
{
    for (unsigned t = 0; t < (unsigned)BC_TASK_COUNT; ++t) {
        b->beats[t]   = s_beats[t];
        b->last_ms[t] = s_last_ms[t];
    }
}

/**
 * @brief What otadata says about the running image.
 * @param raw  out: the raw esp_ota_img_states_t when it was read (else untouched)
 * @return the reduced verdict
 */
static bc_slot_t read_slot(esp_ota_img_states_t *raw)
{
    /* The partition this code runs from (cached by the IDF after first use). */
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (run == NULL) {
        return BC_SLOT_UNREADABLE;
    }
    /* factory (a cable-flashed pre-v1.70 table) has no rollback state.       */
    if (run->type != ESP_PARTITION_TYPE_APP ||
        run->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        run->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX) {
        return BC_SLOT_NOT_OTA;
    }
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    esp_err_t err = esp_ota_get_state_partition(run, &st);
    if (err == ESP_ERR_NOT_SUPPORTED) {
        return BC_SLOT_NOT_OTA;
    }
    if (err != ESP_OK) {
        /* ESP_ERR_NOT_FOUND: no otadata, or no entry for this slot. The
         * bootloader never starts ota_0 like that, and the confirm call would
         * fail the same way, so there is nothing to write.                   */
        ESP_LOGW(TAG, "otadata state of %s unreadable (%s)", run->label, esp_err_to_name(err));
        return BC_SLOT_UNREADABLE;
    }
    if (raw != NULL) {
        *raw = st;
    }
    /* VALID never rolls back; UNDEFINED (written without rollback) neither.  */
    if (st == ESP_OTA_IMG_VALID || st == ESP_OTA_IMG_UNDEFINED) {
        return BC_SLOT_CONFIRMED;
    }
    return BC_SLOT_UNCONFIRMED;
}

/**
 * @brief Write the confirmation and check it took.
 * @return true when otadata now reads confirmed
 */
static bool write_confirm(void)
{
    /* Another task is writing right now: let it finish, report not done.     */
    if (__atomic_test_and_set(&s_write_claim, __ATOMIC_ACQUIRE)) {
        return false;
    }
    int64_t t0 = esp_timer_get_time();
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    int64_t t1 = esp_timer_get_time();
    /* Trust the flash, not the return code alone: read the state back.       */
    esp_ota_img_states_t raw = ESP_OTA_IMG_UNDEFINED;
    bc_slot_t after = (err == ESP_OK) ? read_slot(&raw) : BC_SLOT_UNREADABLE;
    bool ok = (err == ESP_OK) && (after == BC_SLOT_CONFIRMED);
    __atomic_clear(&s_write_claim, __ATOMIC_RELEASE);

    if (ok) {
        s_confirmed = true;
        ESP_LOGI(TAG, "image confirmed (otadata VALID, write took %lld us)", (long long)(t1 - t0));
    } else {
        ESP_LOGE(TAG, "image confirm FAILED (%s, state after: %s)", esp_err_to_name(err),
                 bc_slot_text(after));
    }
    return ok;
}

int boot_reset_reason(void)
{
    /*  Read once: the record is the bootloader's statement about THIS boot and
     *  the recorder, the banner and any later caller must agree on it.       */
    static bool s_have   = false;
    static int  s_reason = 0;
    if (!s_have) {
        boot_handoff_t rec;
        memset(&rec, 0, sizeof rec);
        bool rec_ok = boot_handoff_read(&rec);
        int  own    = (int)esp_reset_reason();
        s_reason = bc_original_reset_reason(rec_ok ? &rec : NULL, own);
        s_have   = true;
    }
    return s_reason;
}

void boot_confirm_run(void)
{
    /* What otadata says now decides whether there is anything to do at all. */
    esp_ota_img_states_t raw = ESP_OTA_IMG_UNDEFINED;
    bc_slot_t slot = read_slot(&raw);
    if (slot != BC_SLOT_UNCONFIRMED) {
        if (slot == BC_SLOT_CONFIRMED) {
            s_confirmed = true;
        }
        ESP_LOGI(TAG, "image %s (state 0x%lx): nothing to write", bc_slot_text(slot),
                 (unsigned long)raw);
        return;
    }
    ESP_LOGW(TAG, "image not confirmed (state 0x%lx): confirming after %u s with the three "
                  "flight tasks alive", (unsigned long)raw,
             (unsigned)(BOOT_CONFIRM_RUN_MS / 1000u));

    /* Step until confirmed or out of tries. The main task runs at priority 1,
     * below every flight task, so this loop never delays one of them.        */
    bc_state_t st;
    bc_init(&st);
    for (;;) {
        /* A restart wrapper may have confirmed meanwhile: then stop.         */
        if (s_confirmed) {
            return;
        }
        bc_beats_t b;
        snapshot(&b);
        bc_action_t act = bc_step(&st, slot, &b, now_ms(), audio_is_quiet());
        if (act == BC_ACT_STOP) {
            if (!s_confirmed) {
                ESP_LOGE(TAG, "image left unconfirmed after %u failed tries: the updater "
                              "selects it again at the next power-on", st.tries);
            }
            return;
        }
        if (act == BC_ACT_CONFIRM) {
            bc_record_result(&st, write_confirm(), now_ms());
        }
        vTaskDelay(pdMS_TO_TICKS(BOOT_CONFIRM_PERIOD_MS));
    }
}

void boot_confirm_restart(void)
{
    /* Only an image still unconfirmed needs the write; read otadata to know. */
    if (!s_confirmed) {
        esp_ota_img_states_t raw = ESP_OTA_IMG_UNDEFINED;
        bc_slot_t slot = read_slot(&raw);
        if (slot == BC_SLOT_UNCONFIRMED) {
            /* Give the audio a bounded chance to fall quiet (a prompt's tail
             * in the DMA queue); the restart ends it anyway, so do not wait
             * longer than that for a cue nobody needs any more.             */
            for (uint32_t waited = 0; waited < BOOT_CONFIRM_RESTART_QUIET_MS && !audio_is_quiet();
                 waited += 10u) {
                vTaskDelay((pdMS_TO_TICKS(10) > 0) ? pdMS_TO_TICKS(10) : 1);
            }
            /* The main task's loop may hold the claim: wait it out (bounded).
             * write_confirm() says false both for "busy" and for "failed";
             * the claim flag tells them apart (released after a failure).   */
            bool ok = false;
            for (int i = 0; i < 100; ++i) {
                if (s_confirmed || write_confirm()) {
                    ok = true;
                    break;
                }
                if (!__atomic_load_n(&s_write_claim, __ATOMIC_ACQUIRE)) {
                    break;                     /* a real failure, not a busy claim */
                }
                vTaskDelay(1);                 /* one tick, then look again        */
            }
            if (!ok) {
                ESP_LOGE(TAG, "restarting unconfirmed: the updater selects the image again");
            }
        }
    }
    esp_restart();
}

#endif /* !UNIT_TEST */
