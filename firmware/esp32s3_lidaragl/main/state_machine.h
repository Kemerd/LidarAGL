/**
 * @file    state_machine.h
 * @brief   The behaviour brain: states, arming, callouts, hysteresis, polling.
 *
 * @details This is a PURE module. sm_step() is a deterministic function of its
 *          inputs (current AGL, elapsed time, active profile) and the carried
 *          context — it performs no I/O, calls no clock, and includes no
 *          ESP-IDF headers. That makes the entire callout/arming/hysteresis
 *          behaviour exhaustively unit-testable on the host, which is exactly
 *          where we want the box's most safety-relevant logic exercised.
 *
 *          Key behaviours (spec §6.3):
 *            - NO takeoff callouts: callouts stay disarmed until the aircraft
 *              has climbed through ARM_FT, guaranteeing a silent climb-out.
 *            - Each callout is an edge-trigger on the way DOWN, fired once.
 *            - Hysteresis: a callout re-arms only after climbing back above
 *              callout_height + REARM_MARGIN_FT, so hovering near a threshold
 *              doesn't machine-gun and a go-around re-enables the callouts.
 *            - CRUISE (low-power) is entered at/above the PROFILE's cruise_ft.
 *            - Climb/descent direction comes from the smoothed range trend with
 *              a dead-band, since there is no IMU or baro.
 */
#ifndef LIDARAGL_STATE_MACHINE_H
#define LIDARAGL_STATE_MACHINE_H

#include <stdint.h>
#include <stdbool.h>
#include "sensor_profile.h"

/** Power-aware behaviour states (spec §6.2). */
typedef enum {
    ST_GROUND = 0, /**< On the ground, stable low. Slow poll, no audio.        */
    ST_CLIMB,      /**< Rising from ground; callouts not yet armed.            */
    ST_ARMED,      /**< Climbed through ARM_FT; descent callouts enabled.      */
    ST_CRUISE,     /**< At/above cruise_ft; slowest poll, sleep-friendly.      */
    ST_DESCENT     /**< Descending while armed; fast poll, callouts + tone.    */
} sm_state_t;

/** Poll/power profile the sensor task should apply for the current state. */
typedef enum {
    POLL_GROUND = 0,
    POLL_CLIMB,
    POLL_ARMED,
    POLL_CRUISE,
    POLL_DESCENT
} poll_profile_t;

/** Upper bound on callouts any profile may define (SF30/D uses 11). Sizes the
 *  per-callout re-arm dwell array below; armed_mask itself allows 32.          */
#define SM_MAX_CALLOUTS 16

/**
 * @brief Carried state between sm_step() calls.
 *
 * @note  armed_mask uses one bit per callout index (LSB = callouts[0]). A set
 *        bit means "this callout is armed and will fire on the next downward
 *        crossing". This bounds us to 32 callouts, far more than either profile.
 */
typedef struct {
    sm_state_t state;        /**< Current behaviour state.                     */
    float      prev_agl;     /**< Previous AGL, for the trend estimate.        */
    float      trend_fps;    /**< Smoothed vertical rate (ft/s, +up / -down).  */
    uint32_t   armed_mask;   /**< Per-callout armed bits.                      */
    bool       armed;        /**< True once climbed through ARM_FT.            */
    bool       have_prev;    /**< False until the first step seeds prev_agl.   */
    float      ground_ms;    /**< Continuous time held in GROUND (ms); disarms */
                             /**< at GROUND_RESET_MS, resets on leaving ground.*/

    /*  Arming persistence (anti-spike). A single sample above a threshold no
     *  longer latches anything: the height must HOLD. arm_ms accrues continuous
     *  time with AGL above ARM_FT toward the ARM_DWELL_MS latch; rearm_ms[i]
     *  accrues continuous time above callouts[i]+REARM_MARGIN_FT toward
     *  REARM_SUSTAIN_MS for the per-callout go-around re-arm. Both zero the
     *  instant the height condition breaks, so a one-poll glitch can never arm.
     *
     *  The accompanying observation counters are what make that guarantee hold
     *  at EVERY poll cadence. dt_s is the full wall-clock gap since the previous
     *  decision — time during which the height was NOT observed above the gate,
     *  and which a dropped poll or a stale-watchdog kick can stretch to seconds.
     *  Crediting it raw let a single above-gate sample satisfy a 1500 ms dwell
     *  outright (the 750 ms GROUND cadence needed only two, and one sufficed
     *  after a gap). Counting observations alongside the time makes the dwell
     *  mean what its name says: the FIRST in-band decision starts the window but
     *  banks no time, so a lone spike sample can never latch anything however
     *  long the gap before it was.                                              */
    float      arm_ms;                     /**< Dwell toward the ARM_FT latch.  */
    uint16_t   arm_obs;                    /**< Consecutive in-band decisions.  */
    float      rearm_ms[SM_MAX_CALLOUTS];  /**< Per-callout re-arm dwell.       */
    uint16_t   rearm_obs[SM_MAX_CALLOUTS]; /**< Per-callout in-band decisions.  */

    /*  "Positive rate" (climb) callout detector — see sm_step() and config.h.  */
    bool       posrate_armed;  /**< Armed once settled in the flare region.     */
    float      posrate_low_ms; /**< Continuous time at/below POSRATE_ARM_FT;    */
                               /**< arms when it reaches FLARE_FADE_OUT_MS.      */
    float      posrate_ms;     /**< Continuous sustained-climb time above gate. */

    /*  Pilot-chosen tone-start altitude (ft): the height at/below which the      */
    /*  presence tone is allowed to sound. sm_init() seeds it to the default      */
    /*  TONE_START_FT; app_main overrides it from NVS so the gate and the audio   */
    /*  engine's fade-in schedule share the SAME start altitude (100 or 200 ft).  */
    float      tone_start_ft;

    /*  Whether the aircraft ARRIVED in the ground band by flown, tracked motion.
     *  False after sm_reanchor() lands the altitude inside the band: the filter
     *  broke track onto a low level (lens glare, junk), which is "I lost the
     *  ground", not "we landed" — and it must never run the 30 s parked-disarm
     *  that would silence the rest of the flight. Restored the moment the
     *  altitude is seen above the band; a real landing always descends into it. */
    bool       park_ok;

    /*  Vertical rate (ft/s, + climbing) the CALLER supplies before each
     *  sm_step() — the range filter's alpha-beta velocity (rf_rate_fps). It
     *  drives the callout lead (CALLOUT_LEAD_S): a descending rung fires when
     *  AGL + rate x lead crosses it. 0 (the sm_init default) means no lead,
     *  which is exactly the historical behaviour.                              */
    float      lead_rate_fps;
    float      prev_lead_ft;   /**< The lead applied on the previous step.     */

    /*  "Low rungs win" (D-069). The low rungs are 10 ft apart, 0.3 s at a
     *  2000 fpm approach, while each word takes ~0.5 s to say, so speaking
     *  every one makes the next ones late and "ten" latest of all. When a rung
     *  is due, sm_step() looks ahead along the lower rungs at the tracker's
     *  current sink rate and SKIPS the rung's number when saying it would make
     *  the lowest rung late (or when it would itself start late). The caller
     *  describes how long the voice is busy for each rung; all zero (the
     *  sm_init default) means "unknown", and then nothing is ever skipped,
     *  which is exactly the historical behaviour.                              */
    float      voice_number_s[SM_MAX_CALLOUTS]; /**< Seconds the voice spends on
                                                     rung i's number; 0 = rung
                                                     not voiced (capped, tone-
                                                     only mode) or unknown.     */
    float      voice_tail_s[SM_MAX_CALLOUTS];   /**< Seconds of the paired call
                                                     that ALWAYS follows rung i's
                                                     crossing, number skipped or
                                                     not ("check gear").        */
    float      voice_busy_s;    /**< Seconds the voice is still committed to the
                                     calls this machine let through.            */
    float      voice_pending_s; /**< Voice time sm_reanchor() committed this tick,
                                     folded into voice_busy_s by the next
                                     sm_step() AFTER it advances the clock.     */
} sm_ctx_t;

/** Result of one sm_step() evaluation. */
typedef struct {
    sm_state_t     state;          /**< New (or unchanged) state.             */
    int            fired_callout;  /**< Index into profile->callouts, or -1.  */
    uint32_t       crossed_mask;   /**< One bit per callout index the aircraft */
                                   /**< crossed DOWNWARD this tick — including */
                                   /**< the rungs a multi-threshold step (a    */
                                   /**< terrain drop, a re-acquire snap)       */
                                   /**< skipped over. Only the LOWEST speaks   */
                                   /**< (fired_callout), but consumers pairing */
                                   /**< side-effects to a specific height —    */
                                   /**< the "check gear" reminder — must see   */
                                   /**< EVERY crossed rung, because a skipped  */
                                   /**< rung is already disarmed and can never */
                                   /**< recover during the same approach.      */
    poll_profile_t poll;           /**< Poll profile to apply.                */
    float          tone_agl;       /**< AGL to hand the audio engine.         */
    bool           tone_active;    /**< Whether the presence tone should play. */
    bool           fired_positive_rate; /**< True the one tick a confirmed     */
                                        /**< climb fires the "positive rate" call.*/
    float          vert_fps;       /**< Smoothed vertical rate handed to the   */
                                   /**< audio engine for the vario blip (+up). */
    int            skipped_callout; /**< Rung whose NUMBER was skipped this tick
                                         so a lower rung stays on time (D-069),
                                         or -1. It is still in crossed_mask, so
                                         its paired "check gear" still plays.   */
    int            skipped_for;     /**< The lower rung index that skip protects,
                                         or the skipped rung itself when it was
                                         skipped for starting late; -1 if none. */
} sm_out_t;

/**
 * @brief Initialise a context into a given starting state.
 * @param c        Context to initialise.
 * @param initial  Starting state (typically from sm_initial_state()).
 */
void sm_init(sm_ctx_t *c, sm_state_t initial);

/**
 * @brief Decide the boot-time starting state from the reconstructed AGL.
 *
 * @details After an in-flight reboot the box must NOT wake up in GROUND and do
 *          something dumb. If the boot estimate says we are clearly up (above
 *          ARM_FT) we boot into a flying state; if it says we are near the
 *          ground and the estimate is trustworthy we boot into GROUND.
 *
 * @param boot_agl  Reconstructed AGL from the boot sanity filter.
 * @param ok        Whether @p boot_agl is trustworthy (from robust_estimate).
 * @param p         Active sensor profile (for cruise_ft).
 * @return          The state to seed the machine with.
 */
sm_state_t sm_initial_state(float boot_agl, bool ok, const sensor_profile_t *p);

/**
 * @brief Whether the box takes the aircraft to be ON THE GROUND (D-075).
 *
 * @details The sensor-failure chirp is for the air only (D-075): data lost on
 *          the ramp or the taxiway (line noise, a sensor that blinks while the
 *          engine starts) is recorded, never chirped. On the ground means
 *          either the machine's own GROUND state (disarmed, low, not climbing)
 *          or a last measured height inside GROUND_BAND_FT (a roll-out still
 *          armed, before the parked disarm). When the data goes stale the last
 *          measured height is all the box has, and it is exactly the height the
 *          state machine is holding.
 *
 * @param state   The machine's state after the step.
 * @param agl_ft  The AGL handed to the step. Non-finite reads as NOT on the
 *                ground: when in doubt, the box keeps its air alert.
 * @return        True when on the ground.
 */
bool sm_on_ground(sm_state_t state, float agl_ft);

/**
 * @brief Advance the state machine by one decision tick.
 *
 * @param c    Carried context (updated in place).
 * @param agl_ft  Current AGL in feet (already ground-referenced & EMA'd).
 * @param dt_s    Seconds since the previous step (for the trend estimate).
 * @param p       Active sensor profile (callout list + cruise_ft).
 * @param[out] out  Decision outputs for this tick.
 */
void sm_step(sm_ctx_t *c, float agl_ft, float dt_s,
             const sensor_profile_t *p, sm_out_t *out);

/**
 * @brief Re-anchor the machine onto a DISCONTINUOUS new altitude.
 *
 * @details Called when the range filter reports a broken track
 *          (rf_track_broken()): the published altitude is trustworthy again,
 *          but the aircraft did NOT fly through the heights between the old
 *          value and the new one. Walking the callout ladder across that gap
 *          would speak numbers the aircraft never passed — a phantom low
 *          callout, the most dangerous thing this box can say.
 *
 *          So we move the trend's anchor to the new altitude WITHOUT producing
 *          a crossing, and zero the smoothed rate (the discontinuity carries no
 *          velocity information). Armed state and the per-rung one-shot mask are
 *          deliberately preserved: the rungs the aircraft genuinely passed
 *          earlier stay spent, and the rungs still ahead of it stay available.
 *
 *          LATE-RUNG WINDOW (@p reentry). When the break is a genuine re-entry
 *          (rf_break_reentry(): a DESCENDING track re-established after the
 *          laser was blind, at a level the aircraft could physically have
 *          flown to), the armed rungs between the old anchor and the new level
 *          WERE passed while blind. They are all disarmed (spent, exactly like
 *          a multi-rung crossing), and the LOWEST of them is returned for
 *          announcement if the word would be heard no more than the window
 *          below it: lateness = rung - (agl - lead) <= CALLOUT_LATE_TOL_HI_FT
 *          for rungs at/above CALLOUT_LATE_TOL_SPLIT_FT, CALLOUT_LATE_TOL_LO_FT
 *          below. Farther than that it is skipped — "bypassed thresholds are
 *          not announced" (EGPWS). Without @p reentry nothing is disarmed and
 *          nothing is returned: a stuck pattern or a teleport must never
 *          spend a rung the aircraft may still be above.
 *
 * @param c       Carried context (updated in place).
 * @param agl_ft  The new, trustworthy AGL to anchor on.
 * @param p       Active sensor profile (the callout ladder); NULL disables the
 *                late-rung window.
 * @param reentry True for a flyable descending re-entry (rf_break_reentry()).
 * @param[out] crossed_mask  Optional: the rungs disarmed as passed (bit i =
 *                profile callout i), so a consumer pairing a side-effect to a
 *                height (the gear-check reminder) sees a skipped rung too.
 * @return The profile callout index to announce, or -1 for none.
 */
int sm_reanchor(sm_ctx_t *c, float agl_ft, const sensor_profile_t *p,
                bool reentry, uint32_t *crossed_mask);

/**
 * @brief Map a poll profile to a concrete period in milliseconds (config.h).
 * @param pp  Poll profile.
 * @return    Milliseconds between sensor reads for that profile.
 */
uint32_t poll_profile_to_ms(poll_profile_t pp);

/**
 * @brief The poll period the sensor task should actually use this tick.
 *
 * @details The state's profile (poll_profile_to_ms) is only the STARTING point:
 *            - A DARK sensor outside the armed tone band relaxes to the CRUISE
 *              rate: polling a sensor that returns nothing buys nothing. Inside
 *              the band a dark sensor keeps the fast rate — there it is a
 *              failure to annunciate, not an idle period.
 *            - A REACQUIRING filter (track lost, yet returns are arriving) while
 *              armed polls at the ARMED rate: that is the ground coming back
 *              into view on the approach, and at 4000 fpm a 500 ms poll lets
 *              the aircraft fall ~33 ft between looks — the new track must be
 *              confirmed in a fraction of a second, not seconds.
 *            - A CONDEMNING line (the UART condemned a drain while the line
 *              was still suspect from an earlier one, rf_line_condemning())
 *              is never polled slower than POLL_MS_LINE_CONDEMNING, armed or
 *              not, over the dark relax: a drain survives only if all its
 *              bytes are clean, so a slow poll under steady line errors
 *              condemns every drain and the box stays "dark" for the flight
 *              (v1.69, config.h).
 *
 *          PURE and shared by the firmware (logic_task) and the host sortie
 *          tests, so the tests fly exactly the cadence the aircraft does. The
 *          rig used the bare state profile before, which is how the v1.62
 *          frozen-approach failure could hide from every sortie test.
 *
 * @param pp             Poll profile chosen by sm_step (out.poll).
 * @param armed          Whether the callout ladder is armed (sm.armed).
 * @param tracking       Whether the sensor currently sees the ground
 *                       (rf_tracking(), carried in range_sample_t).
 * @param reacquiring    Whether the filter's track is lost and awaiting
 *                       confirmation (rf_reacquiring()).
 * @param line_condemning Whether the UART keeps condemning drains
 *                       (rf_line_condemning(), carried in range_sample_t).
 * @param agl_ft         AGL handed to sm_step this tick.
 * @param tone_start_ft  Top of the live tone band (sm.tone_start_ft).
 * @return               Milliseconds between sensor reads.
 */
uint32_t sm_poll_period_ms(poll_profile_t pp, bool armed, bool tracking,
                           bool reacquiring, bool line_condemning, float agl_ft,
                           float tone_start_ft);

#endif /* LIDARAGL_STATE_MACHINE_H */
