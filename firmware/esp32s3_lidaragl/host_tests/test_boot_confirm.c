/**
 * @file    test_boot_confirm.c
 * @brief   Host unit tests for the flight program's self-confirmation and its
 *          report of the original reset (firmware/esp32s3_lidaragl/main/
 *          boot_confirm.c, the pure bc_* part, built with UNIT_TEST).
 *
 * @details The contract is firmware/esp32s3_lidaragl_updater/DESIGN.md, "What
 *          the flight program does":
 *
 *            - it confirms itself once it has run 15 s with its three flight
 *              tasks alive (a task that stops looping does not count);
 *            - confirming erases a flash sector, so it happens only while the
 *              audio is quiet;
 *            - an already confirmed program writes nothing;
 *            - and, from "What the updater does", the original reset reason is
 *              handed to the flight program, which otherwise sees only the
 *              updater's software restart.
 *
 *          The numbers come from config.h (BOOT_CONFIRM_*), the reset codes
 *          from ESP-IDF 6.0.1 components/esp_system/include/esp_system.h and
 *          components/soc/esp32s3/include/soc/reset_reasons.h. Expectations
 *          are written from the contract and the comments of boot_confirm.h,
 *          not from the code: a disagreement fails here.
 */

#include "test_util.h"
#include "boot_confirm.h"
#include "config.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

TEST_GLOBALS

/* esp_reset_reason_t (esp_system.h, IDF 6.0.1): the enum counts from 0. */
#define RST_UNKNOWN     0
#define RST_POWERON     1
#define RST_SW          3
#define RST_PANIC       4
#define RST_TASK_WDT    6
#define RST_BROWNOUT    9
#define RST_CPU_LOCKUP 15   /* the enum's last member                         */

/* ESP32-S3 ROM reset reasons (soc/esp32s3/include/soc/reset_reasons.h). */
#define ROM_POWER_ON   0x01u
#define ROM_CORE_SW    0x03u
#define ROM_MWDT0      0x07u
#define ROM_SYS_BROWN  0x0Fu

static char g_msg[256];

/* ===========================================================================
 *  Helpers
 * ===========================================================================*/

/** @brief Every task looped at @p ms (beats counted from @p count). */
static void beat_all(bc_beats_t *b, uint32_t ms, uint32_t count)
{
    for (unsigned t = 0; t < (unsigned)BC_TASK_COUNT; ++t) {
        b->beats[t]   = count;
        b->last_ms[t] = ms;
    }
}

/**
 * @brief Step the decision every BOOT_CONFIRM_PERIOD_MS from @p start to
 *        @p end with every task looping each step and the audio as given.
 * @return the time of the first BC_ACT_CONFIRM, or UINT32_MAX when none came
 *         (STOP also ends the run and returns UINT32_MAX).
 */
static uint32_t run_until_confirm(bc_state_t *st, uint32_t start, uint32_t end, bool quiet)
{
    bc_beats_t b;
    memset(&b, 0, sizeof b);
    uint32_t count = 0;
    for (uint32_t t = start; (uint32_t)(t - start) <= (uint32_t)(end - start); t += BOOT_CONFIRM_PERIOD_MS) {
        beat_all(&b, t, ++count);
        bc_action_t a = bc_step(st, BC_SLOT_UNCONFIRMED, &b, t, quiet);
        if (a == BC_ACT_CONFIRM) {
            return t;
        }
        if (a == BC_ACT_STOP) {
            return UINT32_MAX;
        }
    }
    return UINT32_MAX;
}

/* ===========================================================================
 *  1. The numbers the contract fixes
 * ===========================================================================*/
static void test_constants(void)
{
    printf("\n-- the contract's numbers --\n");
    ASSERT_TRUE(BOOT_CONFIRM_RUN_MS == 15000u, "confirm after 15 s with the three tasks alive (DESIGN.md)");
    ASSERT_TRUE(BC_TASK_COUNT == 3, "three flight tasks: sensor, logic, audio");
    /* A task counts as stopped well before the 10 s task watchdog would act,
     * and the decision samples often enough to see a gap that long.          */
    ASSERT_TRUE(BOOT_CONFIRM_ALIVE_MAX_MS < 10000u && BOOT_CONFIRM_PERIOD_MS < BOOT_CONFIRM_ALIVE_MAX_MS,
                "a stopped task is seen inside the task-watchdog time, sampled more often than that");
    ASSERT_TRUE(BOOT_CONFIRM_MAX_TRIES >= 1u, "at least one confirm write is tried");
    ASSERT_TRUE(BC_RESET_REASON_POWERON == RST_POWERON && BC_RESET_REASON_MAX == RST_CPU_LOCKUP,
                "esp_reset_reason_t bounds: ESP_RST_POWERON 1 .. ESP_RST_CPU_LOCKUP 15 (IDF 6.0.1)");
}

/* ===========================================================================
 *  2. Is a task alive?
 * ===========================================================================*/
static void test_task_alive(void)
{
    printf("\n-- bc_task_alive --\n");
    bc_beats_t b;
    memset(&b, 0, sizeof b);

    /* Never looped: not alive, even at time 0. */
    ASSERT_TRUE(!bc_task_alive(&b, BC_TASK_SENSOR, 0u), "a task that never looped is not alive");

    /* Fresh, at the limit, one past it. */
    b.beats[BC_TASK_LOGIC]   = 1u;
    b.last_ms[BC_TASK_LOGIC] = 1000u;
    ASSERT_TRUE(bc_task_alive(&b, BC_TASK_LOGIC, 1000u), "a pass this very millisecond: alive");
    ASSERT_TRUE(bc_task_alive(&b, BC_TASK_LOGIC, 1000u + BOOT_CONFIRM_ALIVE_MAX_MS),
                "a pass exactly ALIVE_MAX_MS old: alive");
    ASSERT_TRUE(!bc_task_alive(&b, BC_TASK_LOGIC, 1001u + BOOT_CONFIRM_ALIVE_MAX_MS),
                "a pass one millisecond older than ALIVE_MAX_MS: stopped");

    /* A pass stamped after the snapshot's "now" (it raced a fresh pass). */
    ASSERT_TRUE(bc_task_alive(&b, BC_TASK_LOGIC, 990u), "a pass stamped after now counts as fresh");

    /* Across the 49.7-day wrap of a 32-bit millisecond clock. */
    b.last_ms[BC_TASK_LOGIC] = 0xFFFFFF00u;
    ASSERT_TRUE(bc_task_alive(&b, BC_TASK_LOGIC, 0x00000100u), "512 ms old across the wrap: alive");
    ASSERT_TRUE(!bc_task_alive(&b, BC_TASK_LOGIC, 0xFFFFFF00u + BOOT_CONFIRM_ALIVE_MAX_MS + 1u),
                "ALIVE_MAX_MS + 1 old across the wrap: stopped");

    /* Garbage in. */
    ASSERT_TRUE(!bc_task_alive(NULL, BC_TASK_LOGIC, 1000u), "NULL snapshot: not alive");
    ASSERT_TRUE(!bc_task_alive(&b, BC_TASK_COUNT, 1000u) && !bc_task_alive(&b, (bc_task_t)-1, 1000u),
                "out-of-range task: not alive");
}

/* ===========================================================================
 *  3. When the confirmation is written
 * ===========================================================================*/
static void test_confirm_timing(void)
{
    printf("\n-- bc_step: 15 s with all three tasks alive, audio quiet --\n");
    bc_state_t st;

    /* All three loop from boot: the first CONFIRM comes exactly 15 s after
     * they were first seen together, never earlier.                          */
    bc_init(&st);
    uint32_t t = run_until_confirm(&st, 1000u, 40000u, true);
    snprintf(g_msg, sizeof g_msg, "first CONFIRM 15 s after all three were first alive (at %lu ms, want %lu)",
             (unsigned long)t, (unsigned long)(1000u + BOOT_CONFIRM_RUN_MS));
    ASSERT_TRUE(t == 1000u + BOOT_CONFIRM_RUN_MS, g_msg);

    /* The audio busy at 15 s: wait until it is quiet, then confirm. */
    bc_init(&st);
    ASSERT_TRUE(run_until_confirm(&st, 0u, 30000u, false) == UINT32_MAX,
                "never CONFIRM while the audio plays (the erase stalls the cache)");
    {
        bc_beats_t b;
        beat_all(&b, 30250u, 999u);
        ASSERT_TRUE(bc_step(&st, BC_SLOT_UNCONFIRMED, &b, 30250u, true) == BC_ACT_CONFIRM,
                    "the moment the audio is quiet after 15 s: CONFIRM");
    }

    /* One task never loops (the sensor task, say): no confirm, ever. A
     * silent SENSOR is fine (its task loops whether or not bytes arrive);
     * a task that does not loop is a firmware fault.                         */
    {
        bc_beats_t b;
        memset(&b, 0, sizeof b);
        bool any = false;
        bc_init(&st);
        for (uint32_t ms = 0; ms <= 60000u; ms += BOOT_CONFIRM_PERIOD_MS) {
            b.beats[BC_TASK_LOGIC] = b.beats[BC_TASK_AUDIO] = ms / BOOT_CONFIRM_PERIOD_MS + 1u;
            b.last_ms[BC_TASK_LOGIC] = b.last_ms[BC_TASK_AUDIO] = ms;
            any = any || bc_step(&st, BC_SLOT_UNCONFIRMED, &b, ms, true) == BC_ACT_CONFIRM;
        }
        ASSERT_TRUE(!any, "a task that never loops blocks the confirmation (60 s)");
    }

    /* A task that stops part way closes the window; 15 s start again from the
     * moment all three are seen alive together again.                        */
    {
        bc_beats_t b;
        memset(&b, 0, sizeof b);
        uint32_t confirm_at = UINT32_MAX;
        bc_init(&st);
        for (uint32_t ms = 0; ms <= 60000u && confirm_at == UINT32_MAX; ms += BOOT_CONFIRM_PERIOD_MS) {
            uint32_t n = ms / BOOT_CONFIRM_PERIOD_MS + 1u;
            b.beats[BC_TASK_SENSOR] = b.beats[BC_TASK_LOGIC] = n;
            b.last_ms[BC_TASK_SENSOR] = b.last_ms[BC_TASK_LOGIC] = ms;
            /* The audio task loops until 10 s, stops, and is back at 20 s. */
            if (ms <= 10000u || ms >= 20000u) {
                b.beats[BC_TASK_AUDIO] = n;
                b.last_ms[BC_TASK_AUDIO] = ms;
            }
            if (bc_step(&st, BC_SLOT_UNCONFIRMED, &b, ms, true) == BC_ACT_CONFIRM) {
                confirm_at = ms;
            }
        }
        snprintf(g_msg, sizeof g_msg, "a 10 s stop of one task restarts the 15 s (CONFIRM at %lu ms, want 35000)",
                 (unsigned long)confirm_at);
        ASSERT_TRUE(confirm_at == 20000u + BOOT_CONFIRM_RUN_MS, g_msg);
    }

    /* A gap shorter than ALIVE_MAX_MS is not a stop: the window stays open. */
    {
        bc_beats_t b;
        memset(&b, 0, sizeof b);
        uint32_t confirm_at = UINT32_MAX;
        bc_init(&st);
        for (uint32_t ms = 0; ms <= 40000u && confirm_at == UINT32_MAX; ms += BOOT_CONFIRM_PERIOD_MS) {
            uint32_t n = ms / BOOT_CONFIRM_PERIOD_MS + 1u;
            beat_all(&b, ms, n);
            /* The sensor task's longest healthy pass (750 ms at POLL_MS_GROUND)
             * is far below ALIVE_MAX_MS: here it misses passes for 2 s.       */
            if (ms > 5000u && ms < 5000u + BOOT_CONFIRM_ALIVE_MAX_MS - 1000u) {
                b.beats[BC_TASK_SENSOR] = 5000u / BOOT_CONFIRM_PERIOD_MS + 1u;
                b.last_ms[BC_TASK_SENSOR] = 5000u;
            }
            if (bc_step(&st, BC_SLOT_UNCONFIRMED, &b, ms, true) == BC_ACT_CONFIRM) {
                confirm_at = ms;
            }
        }
        ASSERT_TRUE(confirm_at == BOOT_CONFIRM_RUN_MS, "a slow pass inside ALIVE_MAX_MS keeps the window open");
    }

    /* The window may straddle the 32-bit millisecond wrap. */
    bc_init(&st);
    t = run_until_confirm(&st, 0xFFFFF000u, 0x00010000u, true);
    ASSERT_TRUE(t == (uint32_t)(0xFFFFF000u + BOOT_CONFIRM_RUN_MS), "15 s across the millisecond wrap: CONFIRM");

    /* No snapshot at all: no task can be shown alive, so no confirm. */
    {
        bool any = false;
        bc_init(&st);
        for (uint32_t ms = 0; ms <= 30000u; ms += BOOT_CONFIRM_PERIOD_MS) {
            any = any || bc_step(&st, BC_SLOT_UNCONFIRMED, NULL, ms, true) == BC_ACT_CONFIRM;
        }
        ASSERT_TRUE(!any, "a NULL snapshot never confirms");
    }
}

/* ===========================================================================
 *  4. What is never written, and retries
 * ===========================================================================*/
static void test_nothing_to_write(void)
{
    printf("\n-- bc_step: an image with nothing to confirm writes nothing --\n");
    const bc_slot_t done[] = { BC_SLOT_CONFIRMED, BC_SLOT_NOT_OTA, BC_SLOT_UNREADABLE };
    for (size_t i = 0; i < 3; ++i) {
        bc_state_t st;
        bc_beats_t b;
        bool ok = true;
        bc_init(&st);
        /* Every step over a minute, audio quiet, tasks alive: STOP each time. */
        for (uint32_t ms = 0; ms <= 60000u; ms += BOOT_CONFIRM_PERIOD_MS) {
            beat_all(&b, ms, ms / BOOT_CONFIRM_PERIOD_MS + 1u);
            ok = ok && bc_step(&st, done[i], &b, ms, true) == BC_ACT_STOP;
        }
        snprintf(g_msg, sizeof g_msg, "%s: STOP at once and on every later step, never CONFIRM",
                 bc_slot_text(done[i]));
        ASSERT_TRUE(ok && st.finished, g_msg);
    }
    /* Out-of-range slot values are not "unconfirmed": nothing is written. */
    {
        bc_state_t st;
        bc_beats_t b;
        bc_init(&st);
        beat_all(&b, 20000u, 80u);
        ASSERT_TRUE(bc_step(&st, (bc_slot_t)99, &b, 20000u, true) != BC_ACT_CONFIRM,
                    "an unknown slot verdict never confirms");
    }
    ASSERT_TRUE(bc_step(NULL, BC_SLOT_UNCONFIRMED, NULL, 0u, true) == BC_ACT_STOP, "NULL state: STOP");
    bc_init(NULL);
    bc_record_result(NULL, true, 0u);
    ASSERT_TRUE(bc_slot_text((bc_slot_t)99) != NULL, "an unknown slot verdict still has a text");
}

static void test_results_and_retries(void)
{
    printf("\n-- bc_record_result: success stops, failures retry then give up --\n");
    bc_state_t st;
    bc_beats_t b;

    /* Success: finished, every later step is STOP. */
    bc_init(&st);
    uint32_t t = run_until_confirm(&st, 0u, 20000u, true);
    bc_record_result(&st, true, t);
    beat_all(&b, t + 250u, 1000u);
    ASSERT_TRUE(bc_step(&st, BC_SLOT_UNCONFIRMED, &b, t + 250u, true) == BC_ACT_STOP && st.finished,
                "after a good write: STOP (one confirmation per boot)");

    /* Failure: the next try no sooner than RETRY_MS, and only MAX_TRIES in all. */
    bc_init(&st);
    t = run_until_confirm(&st, 0u, 20000u, true);
    unsigned writes = 0;
    bool spacing_ok = true;
    uint32_t last_write = t;
    for (uint32_t ms = t; ms <= t + 10u * 60000u; ms += BOOT_CONFIRM_PERIOD_MS) {
        beat_all(&b, ms, ms / BOOT_CONFIRM_PERIOD_MS + 1u);
        bc_action_t a = bc_step(&st, BC_SLOT_UNCONFIRMED, &b, ms, true);
        if (a == BC_ACT_STOP) {
            break;
        }
        if (a == BC_ACT_CONFIRM) {
            /* Every write after the first waits out the retry delay. */
            if (writes > 0u && ms - last_write < BOOT_CONFIRM_RETRY_MS) {
                spacing_ok = false;
            }
            ++writes;
            last_write = ms;
            bc_record_result(&st, false, ms);
        }
    }
    snprintf(g_msg, sizeof g_msg, "failed writes: %u tried (want %u), then STOP", writes,
             (unsigned)BOOT_CONFIRM_MAX_TRIES);
    ASSERT_TRUE(writes == BOOT_CONFIRM_MAX_TRIES && st.finished, g_msg);
    ASSERT_TRUE(spacing_ok, "each retry waits at least BOOT_CONFIRM_RETRY_MS after the failed write");
}

/* ===========================================================================
 *  5. The exhaustive safety sweep
 * ===========================================================================*/
static void test_sweep(void)
{
    printf("\n-- bc_step: never CONFIRM unless every condition holds --\n");
    /* Random-ish schedules of task passes and audio: CONFIRM only when the
     * slot is unconfirmed, the audio quiet, every task alive now, and all
     * three have been alive at every step for at least RUN_MS.               */
    uint32_t lcg = 0xBEEFu;
    unsigned bad = 0, confirms = 0;
    for (unsigned run = 0; run < 400u; ++run) {
        bc_state_t st;
        bc_beats_t b;
        memset(&b, 0, sizeof b);
        bc_init(&st);
        uint32_t together_since = UINT32_MAX;   /* the test's own window       */
        for (uint32_t ms = 0; ms <= 40000u; ms += BOOT_CONFIRM_PERIOD_MS) {
            /* Each task loops this step with probability 15/16. */
            for (unsigned k = 0; k < (unsigned)BC_TASK_COUNT; ++k) {
                lcg = lcg * 1664525u + 1013904223u;
                if (((lcg >> 24) & 15u) != 0u) {
                    b.beats[k]++;
                    b.last_ms[k] = ms;
                }
            }
            lcg = lcg * 1664525u + 1013904223u;
            bool quiet = ((lcg >> 20) & 3u) != 0u;
            bool all = true;
            for (unsigned k = 0; k < (unsigned)BC_TASK_COUNT; ++k) {
                all = all && b.beats[k] > 0u && ms - b.last_ms[k] <= BOOT_CONFIRM_ALIVE_MAX_MS;
            }
            if (!all) {
                together_since = UINT32_MAX;
            } else if (together_since == UINT32_MAX) {
                together_since = ms;
            }
            if (bc_step(&st, BC_SLOT_UNCONFIRMED, &b, ms, quiet) == BC_ACT_CONFIRM) {
                ++confirms;
                if (!quiet || !all || together_since == UINT32_MAX || ms - together_since < BOOT_CONFIRM_RUN_MS) {
                    ++bad;
                }
                bc_record_result(&st, true, ms);
            }
        }
    }
    snprintf(g_msg, sizeof g_msg, "400 random schedules: %u confirms, %u against the rules", confirms, bad);
    ASSERT_TRUE(bad == 0u && confirms > 0u, g_msg);
}

/* ===========================================================================
 *  6. The original reset reason
 * ===========================================================================*/
static void test_original_reason(void)
{
    printf("\n-- bc_original_reset_reason --\n");
    boot_handoff_t rec;

    /* No record, or noise: the program's own esp_reset_reason(). */
    ASSERT_TRUE(bc_original_reset_reason(NULL, RST_SW) == RST_SW, "no record: own reason");
    memset(&rec, 0x5A, sizeof rec);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_PANIC) == RST_PANIC, "a garbage record: own reason");

    /* A valid record of a direct boot (no VIA_UPDATER): own reason, which has
     * the panic / watchdog / brownout hints the ROM code lacks.              */
    boot_handoff_seal(&rec, ROM_CORE_SW, 0u, 0u);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_PANIC) == RST_PANIC, "a direct boot's record: own reason");
    boot_handoff_seal(&rec, ROM_POWER_ON, BOOT_HANDOFF_F_INSTALLED, RST_BROWNOUT);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_SW) == RST_SW,
                "a detail without VIA_UPDATER is not believed: own reason");

    /* Through the updater: its esp_reset_reason(), every known value. */
    {
        bool ok = true;
        for (int r = RST_POWERON; r <= RST_CPU_LOCKUP; ++r) {
            boot_handoff_seal(&rec, ROM_CORE_SW, BOOT_HANDOFF_F_VIA_UPDATER, (uint32_t)r);
            ok = ok && bc_original_reset_reason(&rec, RST_SW) == r;
        }
        ASSERT_TRUE(ok, "via the updater: the updater's reason, for every value 1..15");
    }

    /* Through the updater with no usable detail: the ROM code still tells a
     * chip power-on apart; anything else falls back to the own reason.       */
    boot_handoff_seal(&rec, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER, RST_UNKNOWN);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_SW) == RST_POWERON, "via the updater, detail 0, ROM power-on: POWERON");
    boot_handoff_seal(&rec, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER, 16u);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_SW) == RST_POWERON,
                "via the updater, detail out of range, ROM power-on: POWERON");
    boot_handoff_seal(&rec, ROM_MWDT0, BOOT_HANDOFF_F_VIA_UPDATER, 0xFFFFFFFFu);
    ASSERT_TRUE(bc_original_reset_reason(&rec, RST_SW) == RST_SW,
                "via the updater, unusable detail, not a power-on: own reason");
}

/**
 * @brief The whole chain, step by step, with the shared record's own
 *        transitions: what the flight recorder ends up writing as the reset.
 */
static void test_chains(void)
{
    printf("\n-- chains: bootloader -> updater -> restart -> flight program --\n");
    boot_handoff_t rtc, next;

    /* Power-on, no drive: the flight program must record a POWER-ON, though
     * it only saw the updater's software restart.                            */
    memset(&rtc, 0x3C, sizeof rtc);                              /* noise      */
    boot_handoff_next(&rtc, ROM_POWER_ON, &next);                /* bootloader */
    rtc = next;
    boot_handoff_handover(&rtc, ROM_POWER_ON, RST_POWERON, false, &next);   /* updater */
    rtc = next;
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);                 /* bootloader */
    ASSERT_TRUE(bc_original_reset_reason(&next, RST_SW) == RST_POWERON,
                "power-on chain: the flight program records POWERON, not SW");
    rtc = next;

    /* The flight program crashes before confirming; the bootloader rolls back
     * to the updater, which looks for 10 s and hands over: the recorder must
     * say PANIC, not SW.                                                     */
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);                 /* panic restart */
    ASSERT_TRUE(bc_original_reset_reason(&next, RST_PANIC) == RST_PANIC,
                "a direct boot after the panic (if the bootloader boots ota_0) records PANIC");
    rtc = next;
    boot_handoff_handover(&rtc, ROM_CORE_SW, RST_PANIC, false, &next);      /* updater */
    rtc = next;
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(bc_original_reset_reason(&next, RST_SW) == RST_PANIC,
                "panic chain through the updater: the flight program records PANIC");
    rtc = next;

    /* A system brownout before confirming: BROWNOUT through the updater. */
    boot_handoff_next(&rtc, ROM_SYS_BROWN, &next);
    rtc = next;
    boot_handoff_handover(&rtc, ROM_SYS_BROWN, RST_BROWNOUT, false, &next);
    rtc = next;
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(bc_original_reset_reason(&next, RST_SW) == RST_BROWNOUT,
                "brownout chain through the updater: the flight program records BROWNOUT");
    rtc = next;

    /* The flight program's own restart (config menu) is a real software
     * restart: nothing older is carried into it.                             */
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(bc_original_reset_reason(&next, RST_SW) == RST_SW,
                "the program's own restart records SW, not the older brownout");
}

int main(void)
{
    printf("== flight program self-confirmation (boot_confirm.c, bc_*) ==\n");
    test_constants();
    test_task_alive();
    test_confirm_timing();
    test_nothing_to_write();
    test_results_and_retries();
    test_sweep();
    test_original_reason();
    test_chains();
    TEST_SUMMARY();
    return TEST_EXIT_CODE();
}
