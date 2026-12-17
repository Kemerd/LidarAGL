/**
 * @file    test_state_machine.c
 * @brief   Host unit tests for the behaviour state machine.
 *
 * @details Drives sm_step() with synthetic AGL sequences and asserts the
 *          safety-critical behaviours: silent climb-out, edge-triggered descent
 *          callouts, hysteresis / go-around re-arm, CRUISE gating, and trend
 *          dead-band. Every test runs against BOTH sensor profiles so we prove
 *          the SF30/D fires its high 600/500/400/300 numbers while the SF30/C tops
 *          out at 300 and never fires the longer-range ones.
 */

#include "test_util.h"
#include "state_machine.h"
#include "sensor_profile.h"
#include "config.h"

#include <math.h>
#include <string.h>

TEST_GLOBALS

/* Fixed tick used throughout: 25 ms (the DESCENT poll period). */
#define DT 0.025f

/* Feed one AGL sample and return the fired callout HEIGHT (ft), or -1. */
static float step_height(sm_ctx_t *c, float agl, const sensor_profile_t *p)
{
    sm_out_t out;
    sm_step(c, agl, DT, p, &out);
    if (out.fired_callout >= 0) {
        return p->callouts[out.fired_callout];
    }
    return -1.0f;
}

/* Ramp AGL from 'from' to 'to' in 'step' increments, collecting every fired
 * callout height into 'hits' (capacity 'cap'); returns the number of hits.
 * A small negative step descends; positive climbs. */
static int ramp(sm_ctx_t *c, const sensor_profile_t *p,
                float from, float to, float step,
                float *hits, int cap)
{
    int n = 0;
    float agl = from;
    /* Iterate until we pass 'to' in the direction of 'step'. */
    while ((step < 0 && agl >= to) || (step > 0 && agl <= to)) {
        float h = step_height(c, agl, p);
        if (h >= 0 && n < cap) {
            hits[n++] = h;
        }
        agl += step;
    }
    return n;
}

/* Convenience: does 'hits[0..n)' contain 'v'? */
static bool has_hit(const float *hits, int n, float v)
{
    for (int i = 0; i < n; ++i) {
        if (fabsf(hits[i] - v) < 0.01f) {
            return true;
        }
    }
    return false;
}

/* Hold AGL steady for 'ticks' steps (dwell accrual for arm/re-arm timers). */
static void hold_agl(sm_ctx_t *c, const sensor_profile_t *p, float agl, int ticks)
{
    sm_out_t out;
    for (int i = 0; i < ticks; ++i) {
        sm_step(c, agl, DT, p, &out);
    }
}

/* Ticks needed to satisfy a millisecond dwell at DT, plus margin. */
#define DWELL_TICKS(ms) ((int)((float)(ms) / (DT * 1000.0f)) + 10)

/* ------------------------------------------------------------------------- */
/*  Test bodies, parametrised by profile.                                    */
/* ------------------------------------------------------------------------- */

static void test_silent_climbout(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Climb 0 -> 150 ft. Crossing callout heights on the way UP must be silent
     * (no takeoff callouts) — arming only happens AT ARM_FT and only enables
     * future DOWNWARD crossings.                                              */
    float hits[16];
    int n = ramp(&c, p, 0.0f, 150.0f, +1.0f, hits, 16);

    snprintf(msg, sizeof msg, "[%s] silent climb-out: no callouts going up", p->name);
    ASSERT_TRUE(n == 0, msg);
}

static void test_descent_sequence(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* First climb above the highest callout + margin so everything arms. */
    float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
    float scratch[16];
    ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);

    /* Now descend all the way to the ground, collecting fired callouts. */
    float hits[16];
    int n = ramp(&c, p, top, 0.0f, -1.0f, hits, 16);

    /* Every callout in the profile must have fired exactly once, in order. */
    snprintf(msg, sizeof msg, "[%s] descent fires all %d callouts",
             p->name, (int)p->n_callouts);
    ASSERT_TRUE(n == (int)p->n_callouts, msg);

    for (size_t i = 0; i < p->n_callouts; ++i) {
        snprintf(msg, sizeof msg, "[%s] fired %g ft", p->name, p->callouts[i]);
        ASSERT_TRUE(has_hit(hits, n, p->callouts[i]), msg);
    }

    /* Descending order check: hits should be monotonically decreasing. */
    bool ordered = true;
    for (int i = 1; i < n; ++i) {
        if (hits[i] >= hits[i - 1]) {
            ordered = false;
        }
    }
    snprintf(msg, sizeof msg, "[%s] callouts fire high-to-low", p->name);
    ASSERT_TRUE(ordered, msg);
}

static void test_high_callouts_profile_specific(void)
{
    /* SF30/D tops out at 600 ft and must fire 600/500/400/300; SF30/C tops out at
     * 300 ft (its new default top), firing 300 but never the longer-range numbers. */
    float scratch[16], hits[16];

    /* SF30/D: climb above 600 + REARM_MARGIN so the top number arms, then descend. */
    sm_ctx_t cd;
    sm_init(&cd, ST_GROUND);
    ramp(&cd, &SF30D_PROFILE, 0.0f, 640.0f, +4.0f, scratch, 16);
    int nd = ramp(&cd, &SF30D_PROFILE, 640.0f, 0.0f, -2.0f, hits, 16);
    ASSERT_TRUE(has_hit(hits, nd, 600.0f), "[SF30/D] fires 600 ft (top)");
    ASSERT_TRUE(has_hit(hits, nd, 500.0f), "[SF30/D] fires 500 ft");
    ASSERT_TRUE(has_hit(hits, nd, 400.0f), "[SF30/D] fires 400 ft");
    ASSERT_TRUE(has_hit(hits, nd, 300.0f), "[SF30/D] fires 300 ft");

    /* SF30/C: climb above 300 + REARM_MARGIN so the new top number arms, then
     * descend. It must fire 300 (top) and 200, but never 400/500/600 — those are
     * SF30/D-only and not in the SF30/C ladder. 380 ft gives the climb enough
     * time above ARM_FT to satisfy ARM_DWELL_MS with margin at this ramp rate. */
    sm_ctx_t cc;
    sm_init(&cc, ST_GROUND);
    ramp(&cc, &SF30C_PROFILE, 0.0f, 380.0f, +4.0f, scratch, 16);
    int nc = ramp(&cc, &SF30C_PROFILE, 380.0f, 0.0f, -2.0f, hits, 16);
    ASSERT_TRUE(has_hit(hits, nc, 300.0f),  "[SF30/C] top callout is 300 ft");
    ASSERT_TRUE(has_hit(hits, nc, 200.0f),  "[SF30/C] fires 200 ft");
    ASSERT_TRUE(!has_hit(hits, nc, 400.0f), "[SF30/C] never fires 400 ft");
    ASSERT_TRUE(!has_hit(hits, nc, 600.0f), "[SF30/C] never fires 600 ft");
}

static void test_hysteresis_no_machinegun(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Arm, then descend to just below the 50 ft callout to fire it once. */
    float scratch[16];
    ramp(&c, p, 0.0f, p->callouts[0] + 40.0f, +2.0f, scratch, 16);
    ramp(&c, p, p->callouts[0] + 40.0f, 49.0f, -2.0f, scratch, 16);

    /* Now hover/jitter around 50 ft (48..52) for many ticks. The 50 ft callout
     * has already fired and we have NOT climbed REARM_MARGIN_FT above it, so it
     * must NOT fire again — no machine-gunning.                                */
    int refires = 0;
    for (int i = 0; i < 40; ++i) {
        float agl = (i & 1) ? 51.5f : 48.5f;
        float h = step_height(&c, agl, p);
        if (fabsf(h - 50.0f) < 0.01f) {
            ++refires;
        }
    }
    snprintf(msg, sizeof msg, "[%s] no machine-gun hovering at 50 ft", p->name);
    ASSERT_TRUE(refires == 0, msg);
}

static void test_goaround_rearm(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Arm and descend through 50 ft (fires once). */
    float scratch[16];
    ramp(&c, p, 0.0f, p->callouts[0] + 40.0f, +2.0f, scratch, 16);
    ramp(&c, p, p->callouts[0] + 40.0f, 45.0f, -2.0f, scratch, 16);

    /* Go around: climb well above 50 + REARM_MARGIN and HOLD there (a real
     * go-around spends seconds above the band; re-arming now requires the
     * sustained REARM_SUSTAIN_MS dwell, not a single grazing sample), then
     * descend again.                                                          */
    float hits[16];
    ramp(&c, p, 45.0f, 50.0f + REARM_MARGIN_FT + 15.0f, +2.0f, scratch, 16);
    hold_agl(&c, p, 50.0f + REARM_MARGIN_FT + 15.0f, DWELL_TICKS(REARM_SUSTAIN_MS));
    int n = ramp(&c, p, 50.0f + REARM_MARGIN_FT + 15.0f, 5.0f, -2.0f, hits, 16);

    snprintf(msg, sizeof msg, "[%s] go-around re-fires 50 ft", p->name);
    ASSERT_TRUE(has_hit(hits, n, 50.0f), msg);
}

static void test_cruise_gating(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Climb to just above cruise_ft; state must be CRUISE. The +2 ft/tick rate
     * keeps the climb above ARM_FT long enough to satisfy the ARM_DWELL_MS
     * arming persistence (CRUISE is an armed-life state).                     */
    sm_out_t out;
    float scratch[16];
    ramp(&c, p, 0.0f, p->cruise_ft + 10.0f, +2.0f, scratch, 16);
    sm_step(&c, p->cruise_ft + 5.0f, DT, p, &out);
    snprintf(msg, sizeof msg, "[%s] >= cruise_ft -> CRUISE", p->name);
    ASSERT_TRUE(out.state == ST_CRUISE, msg);

    /* Descend just below cruise while sinking -> DESCENT (spins polling up). */
    for (int i = 0; i < 5; ++i) {
        sm_step(&c, p->cruise_ft - 5.0f - (float)i * 3.0f, DT, p, &out);
    }
    snprintf(msg, sizeof msg, "[%s] sink below cruise -> DESCENT", p->name);
    ASSERT_TRUE(out.state == ST_DESCENT, msg);
    snprintf(msg, sizeof msg, "[%s] DESCENT uses fast poll", p->name);
    ASSERT_TRUE(out.poll == POLL_DESCENT, msg);
}

static void test_initial_state(const sensor_profile_t *p)
{
    char msg[96];

    snprintf(msg, sizeof msg, "[%s] high boot estimate -> CRUISE", p->name);
    ASSERT_TRUE(sm_initial_state(p->cruise_ft + 50.0f, true, p) == ST_CRUISE, msg);

    snprintf(msg, sizeof msg, "[%s] mid boot estimate -> ARMED", p->name);
    ASSERT_TRUE(sm_initial_state(ARM_FT + 30.0f, true, p) == ST_ARMED, msg);

    snprintf(msg, sizeof msg, "[%s] low boot estimate -> GROUND", p->name);
    ASSERT_TRUE(sm_initial_state(3.0f, true, p) == ST_GROUND, msg);

    snprintf(msg, sizeof msg, "[%s] untrusted estimate -> GROUND", p->name);
    ASSERT_TRUE(sm_initial_state(400.0f, false, p) == ST_GROUND, msg);
}

static void test_trend_deadband(const sensor_profile_t *p)
{
    char msg[96];

    /* Part A — jitter sitting exactly on a callout height must not re-fire it.
     * We descend cleanly through the 50 ft callout once, then jitter ±0.4 ft
     * around 50 ft. Each tiny dip is a downward crossing, but the callout is a
     * one-shot and only re-arms after climbing REARM_MARGIN_FT above it, so it
     * must stay silent. This is the practical "noise at a threshold" case.     */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);
        float scratch[16];
        ramp(&c, p, 0.0f, p->callouts[0] + 40.0f, +2.0f, scratch, 16);
        ramp(&c, p, p->callouts[0] + 40.0f, 49.5f, -2.0f, scratch, 16);

        sm_out_t out;
        int fires = 0;
        for (int i = 0; i < 40; ++i) {
            float agl = 50.0f + ((i % 2) ? 0.4f : -0.4f);
            sm_step(&c, agl, DT, p, &out);
            if (out.fired_callout >= 0) {
                ++fires;
            }
        }
        snprintf(msg, sizeof msg, "[%s] dead-band: jitter at a fired callout stays silent", p->name);
        ASSERT_TRUE(fires == 0, msg);
    }

    /* Part B — sub-dead-band drift while armed and level (no callout nearby)
     * neither fires a callout nor flips the machine into DESCENT. We sit at
     * 80 ft with ±0.005 ft jitter (~0.4 fps < TREND_DEADBAND_FPS).             */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        int fires = 0, descents = 0;
        for (int i = 0; i < 30; ++i) {
            float agl = 80.0f + ((i % 2) ? 0.005f : -0.005f);
            sm_step(&c, agl, DT, p, &out);
            if (out.fired_callout >= 0) ++fires;
            if (out.state == ST_DESCENT) ++descents;
        }
        snprintf(msg, sizeof msg, "[%s] dead-band: level jitter fires nothing", p->name);
        ASSERT_TRUE(fires == 0, msg);
        snprintf(msg, sizeof msg, "[%s] dead-band: level jitter doesn't trip DESCENT", p->name);
        ASSERT_TRUE(descents == 0, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  Ground-dwell disarm: after GROUND_RESET_MS continuously parked we must DISARM
 *  (as if rebooted onto the ground) so the next takeoff is silent until we climb
 *  back through ARM_FT; but a quick touch-and-go inside the window keeps the arm.
 * ------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 *  Callout lead: a rung fires when the altitude PREDICTED one lead time ahead
 *  crosses it, so the word is heard at the rung at any sink rate.
 * ------------------------------------------------------------------------- */
static float fire_height_with_lead(const sensor_profile_t *p, float sink_fps,
                                   float lead_rate_fps, float rung_ft)
{
    /* Descend at sink_fps (> 0) while the caller-supplied lead rate is
     * lead_rate_fps; return the measured AGL at which rung_ft fired.         */
    sm_ctx_t c;
    sm_init(&c, ST_ARMED);
    sm_out_t out;
    float agl = rung_ft + 60.0f;
    for (int i = 0; i < 20000 && agl >= 0.0f; ++i) {
        c.lead_rate_fps = lead_rate_fps;
        sm_step(&c, agl, DT, p, &out);
        if (out.fired_callout >= 0 &&
            fabsf(p->callouts[out.fired_callout] - rung_ft) < 0.5f) {
            return agl;
        }
        agl -= sink_fps * DT;
    }
    return -1.0f;
}

static void test_callout_lead(const sensor_profile_t *p)
{
    char msg[128];

    /* No rate supplied: fires at the rung, exactly as before. */
    float h0 = fire_height_with_lead(p, 10.0f, 0.0f, 50.0f);
    snprintf(msg, sizeof msg, "[%s] no lead: 50 fires at ~50 ft (%.1f)", p->name, h0);
    ASSERT_TRUE(h0 > 49.0f && h0 <= 50.5f, msg);

    /* 2000 fpm: fires lead = 33.3 x CALLOUT_LEAD_S (~6.7 ft) early. */
    float h2 = fire_height_with_lead(p, 33.3f, -33.3f, 50.0f);
    float want2 = 50.0f + 33.3f * CALLOUT_LEAD_S;
    snprintf(msg, sizeof msg, "[%s] 2000 fpm: 50 fires ~%.1f ft (%.1f)", p->name, want2, h2);
    ASSERT_TRUE(fabsf(h2 - want2) < 1.5f, msg);

    /* 6000 fpm: the lead is capped at CALLOUT_LEAD_MAX_FT. */
    float h6 = fire_height_with_lead(p, 100.0f, -100.0f, 50.0f);
    snprintf(msg, sizeof msg, "[%s] lead capped at %.0f ft (%.1f)",
             p->name, (double)CALLOUT_LEAD_MAX_FT, h6);
    ASSERT_TRUE(h6 > 0.0f && h6 <= 50.0f + CALLOUT_LEAD_MAX_FT + 3.0f, msg);

    /* A climb never leads and never fires, even passing up through a rung. */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        int fired = 0;
        for (int i = 0; i < 200; ++i) {
            c.lead_rate_fps = +30.0f;
            sm_step(&c, 45.0f + (float)i * 0.75f, DT, p, &out);
            fired += (out.fired_callout >= 0);
        }
        snprintf(msg, sizeof msg, "[%s] climbing through a rung never fires", p->name);
        ASSERT_TRUE(fired == 0, msg);
    }

    /* A re-anchor 8 ft above the 50 rung while sinking at 60 ft/s (lead ~12 ft):
     * the aircraft will pass 50 within the lead time, so 50 is announced NOW,
     * and nothing lower (40) is announced early with it.                     */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        for (int i = 0; i < 10; ++i) {
            c.lead_rate_fps = 0.0f;
            sm_step(&c, 300.0f, DT, p, &out);
        }
        (void)sm_reanchor(&c, 58.0f, p, false, NULL);
        c.lead_rate_fps = -60.0f;
        sm_step(&c, 58.0f, DT, p, &out);
        bool said50 = out.fired_callout >= 0 &&
                      fabsf(p->callouts[out.fired_callout] - 50.0f) < 0.5f;
        snprintf(msg, sizeof msg, "[%s] re-anchor 8 ft above 50 at 60 ft/s: 50 announced now",
                 p->name);
        ASSERT_TRUE(said50, msg);
        snprintf(msg, sizeof msg, "[%s] re-anchor: 40 not crossed with it", p->name);
        ASSERT_TRUE((out.crossed_mask & ~(1u << (unsigned)out.fired_callout)) == 0u, msg);
    }

    /* A re-anchor far below the old level must still leave the rungs beneath
     * it available: after a 250 -> 70 ft re-anchor at a steady 60 ft/s sink,
     * 50/40/30/20/10 all still speak.                                         */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        for (int i = 0; i < 40; ++i) {
            c.lead_rate_fps = -60.0f;
            sm_step(&c, 250.0f - 60.0f * DT * (float)i, DT, p, &out);
        }
        (void)sm_reanchor(&c, 70.0f, p, false, NULL);
        int spoke = 0;
        float agl = 70.0f;
        for (int i = 0; i < 400 && agl > 0.0f; ++i) {
            c.lead_rate_fps = -60.0f;
            sm_step(&c, agl, DT, p, &out);
            if (out.fired_callout >= 0 && p->callouts[out.fired_callout] <= 50.0f) {
                ++spoke;
            }
            agl -= 60.0f * DT;
        }
        snprintf(msg, sizeof msg, "[%s] after a deep re-anchor all 5 low rungs speak (%d)",
                 p->name, spoke);
        ASSERT_TRUE(spoke == 5, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  A broken track re-anchored INTO the ground band is not a landing.
 *
 *  Out of range, a lens-dominated or junk stream can make the filter break
 *  track onto a ~0 ft level while the aircraft is at pattern altitude. The
 *  parked detector used to count that as "on the ground" and, after 30 s,
 *  DISARM the whole ladder in flight — a silent approach. Only an altitude the
 *  aircraft actually descended into may start the parked dwell.
 * ------------------------------------------------------------------------- */
static void test_reanchor_to_ground_does_not_disarm(const sensor_profile_t *p)
{
    char msg[112];
    sm_ctx_t c;
    sm_init(&c, ST_ARMED);                      /* flying, ladder hot          */

    sm_out_t out;
    for (int i = 0; i < 20; ++i) {
        sm_step(&c, 500.0f, DT, p, &out);       /* established at altitude     */
    }

    /* Filter breaks track onto a "0 ft" level and sits there for 60 s. */
    (void)sm_reanchor(&c, 0.0f, p, false, NULL);
    int ticks = (int)(2.0f * GROUND_RESET_MS / (DT * 1000.0f));
    for (int i = 0; i < ticks; ++i) {
        sm_step(&c, 0.0f, DT, p, &out);
    }
    snprintf(msg, sizeof msg, "[%s] re-anchored to 0 ft for 60 s: still armed", p->name);
    ASSERT_TRUE(c.armed, msg);

    /* A real descent INTO the band afterwards does still park and disarm. */
    for (int i = 0; i < 20; ++i) {
        sm_step(&c, 40.0f, DT, p, &out);        /* track re-established above  */
    }
    float scratch[16];
    ramp(&c, p, 40.0f, 0.0f, -1.0f, scratch, 16);
    for (int i = 0; i < ticks; ++i) {
        sm_step(&c, 0.0f, DT, p, &out);
    }
    snprintf(msg, sizeof msg, "[%s] flown descent into the band still parks + disarms", p->name);
    ASSERT_TRUE(!c.armed && out.state == ST_GROUND, msg);
}

/* ---------------------------------------------------------------------------
 *  The late-rung window (Everett's rule, 2026-09-22).
 *
 *  When the laser comes back into range on a DESCENDING approach (the range
 *  filter's rf_break_reentry()), the rungs between the held altitude and the
 *  new level were genuinely passed while blind. The LOWEST of them is spoken
 *  if the word would be heard at most 25 ft below it (100 ft and up) or 5 ft
 *  below it (the 10-50 rungs); farther below it is skipped. Every passed rung
 *  is spent either way. A break that is NOT a re-entry (a stuck byte pattern,
 *  a teleport out of a live track) must leave the ladder exactly as it was.
 * ------------------------------------------------------------------------- */

/*  Index of the profile rung at @p ft, or -1. */
static int rung_index(const sensor_profile_t *p, float ft)
{
    for (size_t i = 0; i < p->n_callouts; ++i) {
        if (fabsf(p->callouts[i] - ft) < 0.5f) {
            return (int)i;
        }
    }
    return -1;
}

/*  An armed machine that has been established at @p from_ft, then re-anchored
 *  onto @p to_ft with the given re-entry verdict and sink rate. Returns the
 *  announced rung index; @p crossed receives the passed mask.                  */
static int reanchor_from(const sensor_profile_t *p, sm_ctx_t *c, float from_ft,
                         float to_ft, bool reentry, float rate_fps,
                         uint32_t *crossed)
{
    sm_init(c, ST_ARMED);
    sm_out_t out;
    for (int i = 0; i < 10; ++i) {
        c->lead_rate_fps = 0.0f;
        sm_step(c, from_ft, DT, p, &out);
    }
    c->lead_rate_fps = rate_fps;
    return sm_reanchor(c, to_ft, p, reentry, crossed);
}

static void test_late_rung_window(const sensor_profile_t *p)
{
    char msg[128];
    sm_ctx_t c;
    uint32_t crossed = 0u;
    int i300 = rung_index(p, 300.0f);
    int i200 = rung_index(p, 200.0f);
    int i50  = rung_index(p, 50.0f);
    int i40  = rung_index(p, 40.0f);
    ASSERT_TRUE(i300 >= 0 && i200 >= 0 && i50 >= 0 && i40 >= 0,
                "late-rung fixture: the ladder has 300/200/50/40");

    /* --- A top rung passed blind, heard 15 ft late: spoken ----------------- */
    int got = reanchor_from(p, &c, 350.0f, 285.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] re-entry at 285: 300 (15 ft late) is spoken", p->name);
    ASSERT_TRUE(got == i300, msg);
    snprintf(msg, sizeof msg, "[%s] re-entry at 285: 300 reported passed + spent", p->name);
    ASSERT_TRUE(crossed == (1u << i300) && (c.armed_mask & (1u << i300)) == 0u, msg);

    /* --- ...40 ft late: skipped, but still spent (never spoken later) ------ */
    got = reanchor_from(p, &c, 350.0f, 260.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] re-entry at 260: 300 (40 ft late) is skipped", p->name);
    ASSERT_TRUE(got == -1, msg);
    snprintf(msg, sizeof msg, "[%s] re-entry at 260: the skipped 300 is spent", p->name);
    ASSERT_TRUE(crossed == (1u << i300) && (c.armed_mask & (1u << i300)) == 0u, msg);
    {
        /* Jitter back up across the rung and down again: silence (a spent
         * rung re-arms only through the sustained go-around climb).          */
        sm_out_t out;
        int fired = 0;
        for (int k = 0; k < 6; ++k) {
            c.lead_rate_fps = 0.0f;
            sm_step(&c, (k % 2) ? 299.0f : 301.0f, DT, p, &out);
            fired += (out.fired_callout == i300);
        }
        snprintf(msg, sizeof msg, "[%s] a skipped rung never speaks late on jitter", p->name);
        ASSERT_TRUE(fired == 0, msg);
    }

    /* --- The lead counts: where the word is HEARD ---------------------------- *
     *  Sinking 60 ft/s the lead is 12 ft: 10 ft below 300 is heard 22 ft late
     *  (spoken), 15 ft below is heard 27 ft late (skipped).                     */
    got = reanchor_from(p, &c, 350.0f, 290.0f, true, -60.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 60 ft/s re-entry at 290: heard 22 ft late -> spoken", p->name);
    ASSERT_TRUE(got == i300, msg);
    got = reanchor_from(p, &c, 350.0f, 285.0f, true, -60.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 60 ft/s re-entry at 285: heard 27 ft late -> skipped", p->name);
    ASSERT_TRUE(got == -1, msg);

    /* --- Several passed: only the LOWEST may speak, all are spent ----------- */
    got = reanchor_from(p, &c, 350.0f, 185.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 350 -> 185: 200 spoken (the lowest passed)", p->name);
    ASSERT_TRUE(got == i200, msg);
    snprintf(msg, sizeof msg, "[%s] 350 -> 185: 300 and 200 both spent", p->name);
    ASSERT_TRUE(crossed == ((1u << i300) | (1u << i200)), msg);

    /* --- The low rungs use the tight 5 ft window ----------------------------- */
    got = reanchor_from(p, &c, 60.0f, 47.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 60 -> 47: 50 (3 ft late) is spoken", p->name);
    ASSERT_TRUE(got == i50, msg);
    got = reanchor_from(p, &c, 60.0f, 43.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 60 -> 43: 50 (7 ft late) is skipped", p->name);
    ASSERT_TRUE(got == -1, msg);
    got = reanchor_from(p, &c, 60.0f, 40.0f, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] 60 -> 40: 40 (on the rung) is spoken, not 50", p->name);
    ASSERT_TRUE(got == i40, msg);

    /* --- NOT a re-entry: nothing spoken, nothing spent ----------------------- *
     *  The stuck-pattern teleport: 186 ft -> "76 ft". The 100 rung must stay
     *  armed for the real descent that follows.                                 */
    got = reanchor_from(p, &c, 186.0f, 76.0f, false, 0.0f, &crossed);
    int i100 = rung_index(p, 100.0f);
    snprintf(msg, sizeof msg, "[%s] non-re-entry break: nothing spoken", p->name);
    ASSERT_TRUE(got == -1 && crossed == 0u, msg);
    snprintf(msg, sizeof msg, "[%s] non-re-entry break: 100 still armed", p->name);
    ASSERT_TRUE(i100 >= 0 && (c.armed_mask & (1u << i100)) != 0u, msg);

    /* --- Never before the ladder is armed ------------------------------------ */
    {
        sm_init(&c, ST_GROUND);
        sm_out_t out;
        for (int k = 0; k < 10; ++k) {
            sm_step(&c, 60.0f, DT, p, &out);
        }
        got = sm_reanchor(&c, 47.0f, p, true, &crossed);
        snprintf(msg, sizeof msg, "[%s] unarmed: the window never speaks", p->name);
        ASSERT_TRUE(got == -1 && crossed == 0u, msg);
    }

    /* --- Defensive inputs ------------------------------------------------------ */
    got = reanchor_from(p, &c, 350.0f, 285.0f, true, 0.0f, NULL);
    snprintf(msg, sizeof msg, "[%s] NULL crossed_mask is fine", p->name);
    ASSERT_TRUE(got == i300, msg);
    got = reanchor_from(p, &c, 350.0f, NAN, true, 0.0f, &crossed);
    snprintf(msg, sizeof msg, "[%s] NaN altitude clamps to 0: nothing within 5 ft", p->name);
    ASSERT_TRUE(got == -1 || p->callouts[got] <= CALLOUT_LATE_TOL_LO_FT, msg);
    ASSERT_TRUE(sm_reanchor(NULL, 10.0f, p, true, &crossed) == -1 && crossed == 0u,
                "NULL context: -1 and an empty mask");
}

static void test_ground_dwell_disarm(const sensor_profile_t *p)
{
    char msg[96];

    /* --- Part A: park past the timeout -> next descent is silent until re-arm. */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);

        /* Fly a full circuit so everything is armed and fired once. */
        float scratch[16];
        float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
        ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
        ramp(&c, p, top, 0.0f, -2.0f, scratch, 16);

        /* Sit on the ground (0 ft, level) for well past GROUND_RESET_MS. With
         * DT = 25 ms that is GROUND_RESET_MS/25 ticks; add margin.               */
        int park_ticks = (int)(GROUND_RESET_MS / (DT * 1000.0f)) + 20;
        sm_out_t out;
        for (int i = 0; i < park_ticks; ++i) {
            sm_step(&c, 0.0f, DT, p, &out);
        }
        snprintf(msg, sizeof msg, "[%s] parked past timeout -> disarmed", p->name);
        ASSERT_TRUE(out.state == ST_GROUND, msg);

        /* Now take off and descend again WITHOUT first climbing through ARM_FT:
         * a low hop to just above a mid callout then back down must stay silent,
         * because the disarm means callouts only re-arm after ARM_FT.            */
        float hits[16];
        float hop = ARM_FT - 10.0f;     /* below ARM_FT: must not re-arm */
        ramp(&c, p, 0.0f, hop, +2.0f, scratch, 16);
        int n = ramp(&c, p, hop, 0.0f, -2.0f, hits, 16);
        snprintf(msg, sizeof msg, "[%s] post-park low hop stays silent", p->name);
        ASSERT_TRUE(n == 0, msg);

        /* And a proper climb back through ARM_FT re-arms it the normal way. */
        ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
        int n2 = ramp(&c, p, top, 0.0f, -2.0f, hits, 16);
        snprintf(msg, sizeof msg, "[%s] climb past ARM_FT re-arms after park", p->name);
        ASSERT_TRUE(n2 == (int)p->n_callouts, msg);
    }

    /* --- Part B: a quick touch-and-go inside the window keeps the arm. -------- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);

        float scratch[16];
        float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
        ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
        ramp(&c, p, top, 0.0f, -2.0f, scratch, 16);

        /* Touch down only briefly — a handful of ground ticks, far under the
         * timeout — then go around. The arm must survive, so the 50 ft callout
         * re-fires on the next descent without needing a full re-climb logic
         * beyond the normal go-around re-arm. We HOLD at the circuit top so the
         * TOP callout's re-arm band (only 20 ft of headroom) accrues its
         * REARM_SUSTAIN_MS dwell — the test's 80 ft/s climb rate blasts through
         * that band in ~250 ms, which no real aircraft does.                    */
        sm_out_t out;
        for (int i = 0; i < 5; ++i) {       /* ~125 ms on the ground */
            sm_step(&c, 0.0f, DT, p, &out);
        }
        float hits[16];
        ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
        hold_agl(&c, p, top, DWELL_TICKS(REARM_SUSTAIN_MS));
        int n = ramp(&c, p, top, 0.0f, -2.0f, hits, 16);
        snprintf(msg, sizeof msg, "[%s] brief touch-and-go keeps callouts armed", p->name);
        ASSERT_TRUE(n == (int)p->n_callouts, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  Arming persistence: a single sample above ARM_FT must NOT arm; a sustained
 *  hold must. This is the state-machine half of the taxi-incident fix.
 * ------------------------------------------------------------------------- */
static void test_arm_requires_dwell(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Settle on the ground, then ONE tick at 150 ft (a spike the range filter
     * hypothetically missed) followed by ground again: must stay disarmed.     */
    hold_agl(&c, p, 0.0f, 10);
    hold_agl(&c, p, 150.0f, 1);
    hold_agl(&c, p, 0.0f, 10);
    snprintf(msg, sizeof msg, "[%s] one sample above ARM_FT does not arm", p->name);
    ASSERT_TRUE(!c.armed, msg);

    /* A sustained hold above ARM_FT (a real climb-out) arms normally. */
    hold_agl(&c, p, 150.0f, DWELL_TICKS(ARM_DWELL_MS));
    snprintf(msg, sizeof msg, "[%s] sustained hold above ARM_FT arms", p->name);
    ASSERT_TRUE(c.armed, msg);
}

/* ---------------------------------------------------------------------------
 *  The dwell must hold at the SLOW poll cadences too — the case the 25 ms tick
 *  above cannot see. dt handed to sm_step is the gap since the PREVIOUS
 *  decision, i.e. time spent BELOW the gate, so crediting it to the first
 *  above-gate sample let one spike carry a whole poll period of dwell. On the
 *  ground the box polls at 750 ms (light sleep): two such samples reached
 *  ARM_DWELL_MS exactly, and after a dropped poll (or a 2 s stale-watchdog
 *  kick) a SINGLE sample did it alone — arming the entire ladder from one
 *  observation, which is precisely the taxi-phantom failure the dwell exists to
 *  prevent. Same story for the per-callout re-arm at the 500 ms cruise rate.
 * ------------------------------------------------------------------------- */
static void test_arm_dwell_slow_cadence(const sensor_profile_t *p)
{
    char msg[96];
    sm_out_t out;

    /* --- Two GROUND-cadence spike samples (750 ms each) must NOT arm. ------ */
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);
    sm_step(&c, 0.0f,   0.75f, p, &out);      /* parked, establishes prev      */
    sm_step(&c, 150.0f, 0.75f, p, &out);      /* spike sample 1               */
    sm_step(&c, 150.0f, 0.75f, p, &out);      /* spike sample 2 (1500 ms raw) */
    snprintf(msg, sizeof msg,
             "[%s] two 750 ms samples do not arm (gap time is not dwell)", p->name);
    ASSERT_TRUE(!c.armed, msg);

    /* --- One sample after a long gap (dropped poll / stale kick) must NOT arm. */
    sm_init(&c, ST_GROUND);
    sm_step(&c, 0.0f,   0.75f, p, &out);
    sm_step(&c, 150.0f, 2.00f, p, &out);      /* SAMPLE_STALE_MS-sized gap    */
    snprintf(msg, sizeof msg,
             "[%s] one sample after a 2 s gap does not arm", p->name);
    ASSERT_TRUE(!c.armed, msg);

    /* --- A genuine climb-out still arms: sustained samples at the same slow
     *     cadence accrue normally once the height is actually being observed. */
    sm_init(&c, ST_GROUND);
    sm_step(&c, 0.0f, 0.75f, p, &out);
    for (int i = 0; i < 6; ++i) {             /* 6 x 750 ms held above gate   */
        sm_step(&c, 150.0f, 0.75f, p, &out);
    }
    snprintf(msg, sizeof msg,
             "[%s] a sustained slow-cadence climb still arms", p->name);
    ASSERT_TRUE(c.armed, msg);

    /* --- Per-callout re-arm: one CRUISE-cadence sample above height+margin
     *     must not re-arm a fired rung (500 ms alone once exceeded the 400 ms
     *     sustain). Arm the ladder, fire the top rung, then graze the band.   */
    sm_init(&c, ST_GROUND);
    hold_agl(&c, p, 300.0f, DWELL_TICKS(ARM_DWELL_MS));   /* armed, ladder hot */
    float top = p->callouts[p->n_callouts - 1];           /* lowest rung: 10 ft*/
    (void)top;

    /* Descend through the 50 ft rung to fire and disarm it. */
    float fired = -1.0f;
    for (float a = 60.0f; a >= 45.0f; a -= 1.0f) {
        float h = step_height(&c, a, p);
        if (h >= 0.0f) {
            fired = h;
        }
    }
    snprintf(msg, sizeof msg, "[%s] precondition: a rung fired on the way down",
             p->name);
    ASSERT_TRUE(fired > 0.0f, msg);

    /* One 500 ms sample well above that rung + margin must NOT re-arm it: the
     * elapsed 500 ms was spent below the band, not in it.                     */
    uint32_t mask_before = c.armed_mask;
    sm_step(&c, fired + REARM_MARGIN_FT + 15.0f, 0.5f, p, &out);
    snprintf(msg, sizeof msg,
             "[%s] one 500 ms sample above the re-arm band does not re-arm",
             p->name);
    ASSERT_TRUE(c.armed_mask == mask_before, msg);

    /* Held there, it re-arms as intended (a real go-around climb). */
    for (int i = 0; i < 4; ++i) {
        sm_step(&c, fired + REARM_MARGIN_FT + 15.0f, 0.5f, p, &out);
    }
    snprintf(msg, sizeof msg,
             "[%s] a sustained climb above the band does re-arm", p->name);
    ASSERT_TRUE(c.armed_mask != mask_before, msg);
}

/* ---------------------------------------------------------------------------
 *  THE TAXI INCIDENT, state-machine layer: a spike-then-decay AGL trajectory
 *  (the shape one accepted garbage sample used to give the smoothed range)
 *  must produce ZERO callouts — in both the disarmed taxi-out configuration
 *  and the still-armed taxi-in configuration that actually spoke
 *  "50 40 30 20 10" on the flight line.
 * ------------------------------------------------------------------------- */
static void test_spike_decay_regression(const sensor_profile_t *p)
{
    char msg[96];

    /* The old EMA's x0.7-per-poll decay shapes, as flown by the incident. */
    static const float DECAY_TAXI_OUT[] = {   /* one 400 ft raw spike        */
        119.0f, 83.0f, 58.0f, 41.0f, 29.0f, 20.0f, 14.0f, 10.0f,
        7.0f, 5.0f, 3.0f, 2.0f, 1.0f, 0.0f
    };
    static const float DECAY_TAXI_IN[] = {    /* one ~300 ft raw spike       */
        89.0f, 62.0f, 43.0f, 30.0f, 21.0f, 15.0f, 10.5f, 7.4f,
        5.2f, 3.6f, 2.5f, 1.8f, 1.2f, 0.0f
    };

    /* --- Variant 1: taxi-out, DISARMED. The spike must not arm anything. --- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);
        hold_agl(&c, p, 0.0f, 10);

        sm_out_t out;
        int fires = 0;
        for (size_t i = 0; i < sizeof DECAY_TAXI_OUT / sizeof DECAY_TAXI_OUT[0]; ++i) {
            sm_step(&c, DECAY_TAXI_OUT[i], DT, p, &out);
            if (out.fired_callout >= 0) {
                ++fires;
            }
        }
        snprintf(msg, sizeof msg, "[%s] taxi-out spike decay: silent", p->name);
        ASSERT_TRUE(fires == 0, msg);
        snprintf(msg, sizeof msg, "[%s] taxi-out spike decay: never arms", p->name);
        ASSERT_TRUE(!c.armed, msg);
    }

    /* --- Variant 2: taxi-in, STILL ARMED post-landing (empty one-shot mask —
     *     every callout fired during the real landing). The spike's own peak
     *     used to instantly re-arm {50,40,30,20,10} via rearm_above and the
     *     decay spoke them all; the sustain dwell must now block that.         */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);
        c.armed      = true;   /* the arm latch survives the landing           */
        c.armed_mask = 0u;     /* ...but every one-shot has already fired      */
        hold_agl(&c, p, 0.0f, 10);

        sm_out_t out;
        int fires = 0;
        for (size_t i = 0; i < sizeof DECAY_TAXI_IN / sizeof DECAY_TAXI_IN[0]; ++i) {
            sm_step(&c, DECAY_TAXI_IN[i], DT, p, &out);
            if (out.fired_callout >= 0) {
                ++fires;
            }
        }
        snprintf(msg, sizeof msg,
                 "[%s] taxi-in spike decay: the incident's 50..10 stays silent", p->name);
        ASSERT_TRUE(fires == 0, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  Parked disarm under realistic taxi jitter: the old parked test required a
 *  level trend, and centimetre-level jitter reset the 30 s timer forever — a
 *  landed box stayed armed from touchdown to shutdown. Being at/below the
 *  ground band IS parked now, jitter or not.
 * ------------------------------------------------------------------------- */
static void test_parked_jitter_disarm(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Fly a circuit so the box lands armed. */
    float scratch[16];
    float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
    ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
    ramp(&c, p, top, 0.0f, -2.0f, scratch, 16);
    ASSERT_TRUE(c.armed, "landed still armed (precondition)");

    /* Taxi back with bumpy sub-2 ft jitter for the full timeout window. */
    sm_out_t out;
    int park_ticks = (int)(GROUND_RESET_MS / (DT * 1000.0f)) + 40;
    for (int i = 0; i < park_ticks; ++i) {
        float agl = 0.3f + 0.5f * (float)(i % 3);   /* 0.3 / 0.8 / 1.3 ft bumps */
        sm_step(&c, agl, DT, p, &out);
    }
    snprintf(msg, sizeof msg, "[%s] bumpy taxi still reaches the 30 s disarm", p->name);
    ASSERT_TRUE(!c.armed && out.state == ST_GROUND, msg);
}

/* ---------------------------------------------------------------------------
 *  Multi-threshold crossings: when one step descends through several callout
 *  heights (terrain drop / filter re-acquire), the LOWEST — the number nearest
 *  the aircraft's actual height — is spoken, and every crossed one-shot is
 *  spent. The old code spoke the highest (stalest) number and silently skipped
 *  the rest.
 * ------------------------------------------------------------------------- */
static void test_multi_threshold_lowest(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Arm and descend normally to 60 ft. */
    float scratch[16];
    float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
    ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
    ramp(&c, p, top, 60.0f, -2.0f, scratch, 16);

    /* One step 60 -> 22 crosses 50/40/30: speak 30 (nearest), spend all three. */
    float h = step_height(&c, 22.0f, p);
    snprintf(msg, sizeof msg, "[%s] step across 50/40/30 speaks 30", p->name);
    ASSERT_NEAR(h, 30.0f, 0.01f, msg);

    /* Next step 22 -> 8 crosses 20/10: speak 10. */
    h = step_height(&c, 8.0f, p);
    snprintf(msg, sizeof msg, "[%s] step across 20/10 speaks 10", p->name);
    ASSERT_NEAR(h, 10.0f, 0.01f, msg);
}

/* ---------------------------------------------------------------------------
 *  crossed_mask: a multi-threshold step must REPORT every crossed rung, not
 *  just the one (lowest) it speaks. Consumers pairing side-effects to a
 *  specific height — the "check gear" reminder in app_main — need the full
 *  set, because a skipped rung's one-shot is already spent and cannot recover
 *  during the same approach.
 * ------------------------------------------------------------------------- */
static void test_crossed_mask_reports_all(const sensor_profile_t *p)
{
    char msg[96];
    sm_ctx_t c;
    sm_init(&c, ST_GROUND);

    /* Arm and descend normally to 60 ft (higher rungs fire en route). */
    float scratch[16];
    float top = p->callouts[0] + REARM_MARGIN_FT + 20.0f;
    ramp(&c, p, 0.0f, top, +2.0f, scratch, 16);
    ramp(&c, p, top, 60.0f, -2.0f, scratch, 16);

    /* One step 60 -> 22: every rung in [22, 60) is crossed at once. */
    sm_out_t out;
    sm_step(&c, 22.0f, DT, p, &out);

    uint32_t expect_mask = 0u;
    int      expect_low  = -1;
    for (size_t i = 0; i < p->n_callouts; ++i) {
        if (60.0f > p->callouts[i] && 22.0f <= p->callouts[i]) {
            expect_mask |= (1u << i);
            expect_low = (int)i;   /* ladders descend: the last hit is lowest */
        }
    }
    snprintf(msg, sizeof msg, "[%s] crossed_mask reports EVERY crossed rung", p->name);
    ASSERT_TRUE(out.crossed_mask == expect_mask, msg);
    snprintf(msg, sizeof msg, "[%s] fired callout is the lowest crossed rung", p->name);
    ASSERT_TRUE(out.fired_callout == expect_low, msg);

    /* A quiet tick right after must report an EMPTY crossed set. */
    sm_step(&c, 21.5f, DT, p, &out);
    snprintf(msg, sizeof msg, "[%s] no crossing -> crossed_mask == 0", p->name);
    ASSERT_TRUE(out.crossed_mask == 0u && out.fired_callout < 0, msg);
}

/* ---------------------------------------------------------------------------
 *  "Positive rate" climb callout. A confirmed-climb detector: armed only once
 *  settled in the flare region (held at/below POSRATE_ARM_FT for the flare
 *  fade-out time), then fires one-shot after a sustained >= POSRATE_MIN_FPS climb
 *  above the gate for POSRATE_SUSTAIN_MS. Re-arms on every settled touch, so it
 *  fires on every takeoff — not just the first.
 * ------------------------------------------------------------------------- */

/* Step once and report whether the positive-rate callout fired this tick. */
static bool step_posrate(sm_ctx_t *c, float agl, const sensor_profile_t *p)
{
    sm_out_t out;
    sm_step(c, agl, DT, p, &out);
    return out.fired_positive_rate;
}

/* Ramp AGL from 'from' to 'to' in 'step' increments; return the number of ticks
 * on which the positive-rate callout fired. */
static int ramp_posrate(sm_ctx_t *c, const sensor_profile_t *p,
                        float from, float to, float step)
{
    int fires = 0;
    float agl = from;
    while ((step < 0 && agl >= to) || (step > 0 && agl <= to)) {
        if (step_posrate(c, agl, p)) {
            ++fires;
        }
        agl += step;
    }
    return fires;
}

/* Hold AGL steady for 'ticks' and return the number of positive-rate fires. */
static int hold_posrate(sm_ctx_t *c, const sensor_profile_t *p, float agl, int ticks)
{
    int fires = 0;
    for (int i = 0; i < ticks; ++i) {
        if (step_posrate(c, agl, p)) {
            ++fires;
        }
    }
    return fires;
}

static void test_positive_rate(const sensor_profile_t *p)
{
    char msg[96];

    /* A brisk but realistic climb: 0.4 ft/tick = 16 ft/s (~960 fpm), well above
     * the 100 fpm floor. Settled-low arming needs FLARE_FADE_OUT_MS continuously
     * at/below the gate; with DT this is that many ticks plus a margin.          */
    const float CLIMB_STEP   = 0.4f;
    const int   SETTLE_TICKS = (int)(FLARE_FADE_OUT_MS / (DT * 1000.0f)) + 10;

    /* --- Part A: a confirmed climb from the ground fires exactly once. -------- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);                 /* seeded on the ground -> armed */
        hold_posrate(&c, p, 0.0f, 5);           /* settle a moment on the ground */
        int fires = ramp_posrate(&c, p, 0.0f, 150.0f, CLIMB_STEP);
        snprintf(msg, sizeof msg, "[%s] positive rate fires once on a real climb", p->name);
        ASSERT_TRUE(fires == 1, msg);
    }

    /* --- Part B: it re-arms on the ground and fires again on the NEXT takeoff. */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);
        ramp_posrate(&c, p, 0.0f, 150.0f, CLIMB_STEP);   /* first takeoff (fires) */
        ramp_posrate(&c, p, 150.0f, 0.0f, -CLIMB_STEP);  /* land back down        */
        hold_posrate(&c, p, 0.0f, SETTLE_TICKS);         /* settle -> re-arm      */
        int fires = ramp_posrate(&c, p, 0.0f, 150.0f, CLIMB_STEP);
        snprintf(msg, sizeof msg, "[%s] positive rate re-fires on a second takeoff", p->name);
        ASSERT_TRUE(fires == 1, msg);
    }

    /* --- Part C: a bounce (brief dip below the gate) must NOT arm it. --------- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);                  /* flying seed -> NOT armed      */
        /* Dip to 5 ft only briefly — far less than the fade-out settle time —
         * then climb away. The settle never completes, so nothing arms or fires. */
        hold_posrate(&c, p, 5.0f, SETTLE_TICKS / 4);
        int fires = ramp_posrate(&c, p, 5.0f, 150.0f, CLIMB_STEP);
        snprintf(msg, sizeof msg, "[%s] a bounce below the gate never arms positive rate", p->name);
        ASSERT_TRUE(fires == 0, msg);
    }

    /* --- Part D: a brief, non-sustained climb (window never fills) is silent. - */
    {
        sm_ctx_t c;
        sm_init(&c, ST_GROUND);                 /* armed */
        /* Hop to ~20 ft then hold level: the climb is above the gate only briefly
         * and the rate then collapses, so the 2 s sustain window never fills.    */
        ramp_posrate(&c, p, 0.0f, 20.0f, CLIMB_STEP);
        int fires = hold_posrate(&c, p, 20.0f, 200);   /* 5 s level at 20 ft */
        snprintf(msg, sizeof msg, "[%s] an unsustained hop does not fire positive rate", p->name);
        ASSERT_TRUE(fires == 0, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  Vertical rate output. This feeds the audio engine's vario "blip": vert_fps must
 *  track the smoothed descent rate in both sign and magnitude. Profile-independent.
 * ------------------------------------------------------------------------- */
static void test_vertical_rate(const sensor_profile_t *p)
{
    char msg[96];

    /* A steady descent converges vert_fps to the true rate. ------------------- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        memset(&out, 0, sizeof out);

        /* Descend 0.25 ft per 25 ms tick = -10 ft/s (~600 fpm). Run long enough for
         * the one-pole rate EMA to settle, then check the reported rate + sign.    */
        float agl = 90.0f;
        for (int i = 0; i < 80; ++i) {
            sm_step(&c, agl, DT, p, &out);
            agl -= 0.25f;
        }
        snprintf(msg, sizeof msg, "[%s] steady descent -> vert_fps negative", p->name);
        ASSERT_TRUE(out.vert_fps < 0.0f, msg);
        snprintf(msg, sizeof msg, "[%s] steady descent -> vert_fps ~= -10 ft/s", p->name);
        ASSERT_TRUE(fabsf(out.vert_fps - (-10.0f)) < 1.5f, msg);
    }

    /* A steady CLIMB reports a positive vert_fps of the right size. ----------- */
    {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        sm_out_t out;
        memset(&out, 0, sizeof out);

        /* Climb 0.20 ft per 25 ms tick = +8 ft/s (~480 fpm). */
        float agl = 60.0f;
        for (int i = 0; i < 80; ++i) {
            sm_step(&c, agl, DT, p, &out);
            agl += 0.20f;
        }
        snprintf(msg, sizeof msg, "[%s] steady climb -> vert_fps ~= +8 ft/s", p->name);
        ASSERT_TRUE(fabsf(out.vert_fps - 8.0f) < 1.5f, msg);
    }
}

/* ===========================================================================
 *  LOW RUNGS WIN (D-069): the voice plan, with the real clip lengths.
 *
 *  The clips are the build's own: assets/clips/<name>.pcm, 16-bit mono at
 *  SAMPLE_RATE, read from beside this file. Each rung's voice time is what
 *  app_main hands the machine: samples plus one AUDIO_FRAME_LEN render block.
 *  The flight below steps sm_step() every DT at a constant sink, feeds the
 *  tracker rate the lead uses, and plays the words through a model voice that
 *  says one word at a time, in order, for exactly those durations.
 * ========================================================================= */

/*  Clip file of a ladder height (callouts.c names), or NULL. */
static const char *clip_file_for_ft(float ft)
{
    static const struct { float ft; const char *name; } MAP[] = {
        {  10.0f, "ten" },          {  20.0f, "twenty" },      {  30.0f, "thirty" },
        {  40.0f, "forty" },        {  50.0f, "fifty" },       { 100.0f, "one_hundred" },
        { 200.0f, "two_hundred" },  { 300.0f, "three_hundred" },
        { 400.0f, "four_hundred" }, { 500.0f, "five_hundred" }, { 600.0f, "six_hundred" },
    };
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; ++i) {
        if (fabsf(MAP[i].ft - ft) < 0.5f) {
            return MAP[i].name;
        }
    }
    return NULL;
}

/*  Voice seconds of assets/clips/<name>.pcm (samples + one render block), or
 *  -1 when the file cannot be read: a missing clip fails the test, it is
 *  never replaced by an invented length.                                    */
static float clip_voice_seconds(const char *name)
{
    if (name == NULL) {
        return -1.0f;
    }
    /* This file's folder, from __FILE__ (absolute under CMake, relative to the
     * Makefile's working folder otherwise).                                 */
    char path[1024];
    const char *me = __FILE__;
    const char *slash = NULL;
    for (const char *q = me; *q != '\0'; ++q) {
        if (*q == '/' || *q == '\\') slash = q;
    }
    int dir_len = (slash != NULL) ? (int)(slash - me) : 0;
    int n = snprintf(path, sizeof path, "%.*s%s../assets/clips/%s.pcm", dir_len, me,
                     (slash != NULL) ? "/" : "", name);
    if (n <= 0 || (size_t)n >= sizeof path) {
        return -1.0f;
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        printf("  (cannot open %s)\n", path);
        return -1.0f;
    }
    long bytes = -1;
    if (fseek(f, 0, SEEK_END) == 0) {
        bytes = ftell(f);
    }
    fclose(f);
    if (bytes < 2) {
        return -1.0f;
    }
    return ((float)(bytes / 2) + (float)AUDIO_FRAME_LEN) / (float)SAMPLE_RATE;
}

/*  Fill @p c's voice plan like app_main's build_voice_plan(): every rung
 *  voiced (uncapped), "check gear" after the rung at @p gear_ft (0 = off).
 *  Returns false when a clip is missing.                                   */
static bool load_voice_plan(sm_ctx_t *c, const sensor_profile_t *p, float gear_ft)
{
    for (size_t i = 0; i < p->n_callouts && i < SM_MAX_CALLOUTS; ++i) {
        float s = clip_voice_seconds(clip_file_for_ft(p->callouts[i]));
        if (s <= 0.0f) {
            return false;
        }
        c->voice_number_s[i] = s;
        c->voice_tail_s[i]   = 0.0f;
        if (gear_ft > 0.0f && fabsf(p->callouts[i] - gear_ft) < 0.5f) {
            float g = clip_voice_seconds("check_gear");
            if (g <= 0.0f) {
                return false;
            }
            c->voice_tail_s[i] = g;
        }
    }
    return true;
}

/*  What one descent through the ladder said. */
typedef struct {
    bool  spoken[SM_MAX_CALLOUTS];   /* number queued                          */
    bool  skipped[SM_MAX_CALLOUTS];  /* number skipped by the plan             */
    bool  crossed[SM_MAX_CALLOUTS];  /* rung crossed (spoken or skipped)       */
    float late_ft[SM_MAX_CALLOUTS];  /* sink x (word start - moment it fired)  */
    int   n_spoken, n_skipped;
} voice_run_t;

/*  Descend from above the top rung to the ground at @p fpm, with the voice
 *  plan loaded (or not) and the tracker rate supplied (or coasting: 0).     */
static bool fly_voice(const sensor_profile_t *p, float fpm, bool plan, float gear_ft,
                      bool coasting, voice_run_t *r)
{
    memset(r, 0, sizeof *r);
    sm_ctx_t c;
    sm_init(&c, ST_ARMED);
    if (plan && !load_voice_plan(&c, p, gear_ft)) {
        return false;
    }
    float v    = fpm / 60.0f;
    float agl  = p->callouts[0] + 60.0f;
    float t    = 0.0f;
    float free_t = 0.0f;                     /* model voice: free from here    */
    sm_out_t out;
    for (int i = 0; i < 4; ++i) {            /* seed the anchor, no rate yet   */
        c.lead_rate_fps = 0.0f;
        sm_step(&c, agl, DT, p, &out);
    }
    while (agl >= 0.0f) {
        c.lead_rate_fps = coasting ? 0.0f : -v;
        sm_step(&c, agl, DT, p, &out);
        size_t n = p->n_callouts;
        float  tail = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            if ((out.crossed_mask & (1u << i)) != 0u) {
                r->crossed[i] = true;
                tail += c.voice_tail_s[i];
            }
        }
        if (out.fired_callout >= 0) {
            int   k     = out.fired_callout;
            float start = (free_t > t) ? free_t : t;
            r->spoken[k]  = true;
            r->late_ft[k] = v * (start - t);
            r->n_spoken++;
            free_t = start + c.voice_number_s[k] + tail;
        } else if (out.skipped_callout >= 0) {
            r->skipped[out.skipped_callout] = true;
            r->n_skipped++;
            float start = (free_t > t) ? free_t : t;
            free_t = start + tail;           /* "check gear" still plays       */
        }
        agl -= v * DT;
        t   += DT;
    }
    return true;
}

static void test_low_rungs_win(const sensor_profile_t *p)
{
    char msg[160];
    size_t n = p->n_callouts;
    int lowest = (int)n - 1;

    /* The plan's default is inert: no clip lengths, nothing ever skipped. */
    {
        voice_run_t r;
        fly_voice(p, 6000.0f, false, 0.0f, false, &r);
        snprintf(msg, sizeof msg, "[%s] no voice plan: 6000 fpm speaks all %u rungs, skips 0",
                 p->name, (unsigned)n);
        ASSERT_TRUE(r.n_spoken == (int)n && r.n_skipped == 0, msg);
    }

    /* Every tested rate: each spoken word starts within its late tolerance,
     * "ten" is always spoken and on time, and every rung is accounted for. */
    const float RATES[] = { 1000.0f, 2000.0f, 3500.0f, 4000.0f, 6000.0f };
    for (size_t k = 0; k < sizeof RATES / sizeof RATES[0]; ++k) {
        voice_run_t r;
        bool ok = fly_voice(p, RATES[k], true, 0.0f, false, &r);
        snprintf(msg, sizeof msg, "[%s] %.0f fpm: real clip lengths loaded", p->name,
                 (double)RATES[k]);
        ASSERT_TRUE(ok, msg);
        if (!ok) {
            continue;
        }
        bool all_on_time = true, all_once = true;
        for (size_t i = 0; i < n; ++i) {
            float tol = (p->callouts[i] >= CALLOUT_LATE_TOL_SPLIT_FT) ? CALLOUT_LATE_TOL_HI_FT
                                                                      : CALLOUT_LATE_TOL_LO_FT;
            if (r.spoken[i] && r.late_ft[i] > tol + 1e-3f) {
                all_on_time = false;
                printf("  %.0f ft started %.2f ft late (tol %.0f)\n", (double)p->callouts[i],
                       (double)r.late_ft[i], (double)tol);
            }
            if (r.spoken[i] == r.skipped[i] || !r.crossed[i]) {
                all_once = false;
            }
        }
        snprintf(msg, sizeof msg, "[%s] %.0f fpm: every spoken rung starts within its late "
                 "tolerance", p->name, (double)RATES[k]);
        ASSERT_TRUE(all_on_time, msg);
        snprintf(msg, sizeof msg, "[%s] %.0f fpm: every rung crossed, spoken or skipped once",
                 p->name, (double)RATES[k]);
        ASSERT_TRUE(all_once, msg);
        snprintf(msg, sizeof msg, "[%s] %.0f fpm: ten spoken (%d spoken, %d skipped)", p->name,
                 (double)RATES[k], r.n_spoken, r.n_skipped);
        ASSERT_TRUE(r.spoken[lowest] && !r.skipped[lowest], msg);
        if (RATES[k] <= 1000.0f) {
            snprintf(msg, sizeof msg, "[%s] 1000 fpm: nothing skipped", p->name);
            ASSERT_TRUE(r.n_skipped == 0, msg);
        }
    }

    /* 2000 fpm on the SF30/C ladder: "fifty, thirty, ten" below 100 ft. Each
     * low word (0.43-0.56 s) outlasts the 0.3 s between rungs, so every second
     * one gives way to the next.                                              */
    if (p == &SF30C_PROFILE) {
        voice_run_t r;
        if (fly_voice(p, 2000.0f, true, 0.0f, false, &r)) {
            bool pattern = r.spoken[0] && r.spoken[1] && r.spoken[2] &&   /* 300 200 100 */
                           r.spoken[3] && r.skipped[4] && r.spoken[5] &&  /* 50 -40 30   */
                           r.skipped[6] && r.spoken[7];                   /* -20 10      */
            snprintf(msg, sizeof msg, "[%s] 2000 fpm: 300 200 100 50 30 10 (40, 20 skipped)",
                     p->name);
            ASSERT_TRUE(pattern, msg);
        }
    }

    /* A coasting tracker reports rate 0: no skip decision is made on it. */
    {
        voice_run_t r;
        if (fly_voice(p, 6000.0f, true, 0.0f, true, &r)) {
            snprintf(msg, sizeof msg, "[%s] coasting (rate 0): nothing skipped at 6000 fpm",
                     p->name);
            ASSERT_TRUE(r.n_skipped == 0 && r.n_spoken == (int)n, msg);
        }
    }

    /* Gear check at 100 ft at 6000 fpm: "check gear" always plays, so the
     * number gives way and the reminder alone still leaves "ten" on time.   */
    if (p == &SF30C_PROFILE) {
        voice_run_t r;
        if (fly_voice(p, 6000.0f, true, 100.0f, false, &r)) {
            int i100 = rung_index(p, 100.0f);
            snprintf(msg, sizeof msg, "[%s] gear check at 100, 6000 fpm: number skipped, "
                     "ten on time (%.2f ft late)", p->name, (double)r.late_ft[lowest]);
            ASSERT_TRUE(i100 >= 0 && r.skipped[i100] && r.spoken[lowest] &&
                        r.late_ft[lowest] <= CALLOUT_LATE_TOL_LO_FT, msg);
        }
    }
}

/* ===========================================================================
 *  LOW RUNGS WIN (D-069): the plan's bookkeeping, at its exact boundary.
 *
 *  The twin (2026-12-16 catalogue, finding 2) saw "twenty" skipped with the
 *  voice idle in five steep or flared descents. These checks pin what the plan
 *  itself charges, so any hidden extra cost (a render block or a tail counted
 *  twice, a voice clock that runs slow, a stale busy time) shows up as a moved
 *  boundary:
 *
 *    with the voice idle when "twenty" comes due (x = 20 exactly) and nothing
 *    voiced between it and "ten", "ten" comes due 10 / v later and may start
 *    CALLOUT_LATE_TOL_LO_FT / v after that, so "twenty" (say20 seconds, its
 *    samples plus one render block) is spoken exactly when
 *
 *        say20 <= (10 + CALLOUT_LATE_TOL_LO_FT) / v
 *
 *  Flown 2 % either side of that rate it must flip from spoken to skipped,
 *  "ten" must be spoken both times, and the voice clock must hold exactly the
 *  words queued, run down by the real dt.
 * ========================================================================= */
static void test_voice_plan_boundary(const sensor_profile_t *p)
{
    if (p != &SF30C_PROFILE) {
        return;                          /* the clip set is the SF30/C ladder's */
    }
    char msg[200];
    int i50 = rung_index(p, 50.0f), i40 = rung_index(p, 40.0f), i30 = rung_index(p, 30.0f);
    int i20 = rung_index(p, 20.0f), i10 = rung_index(p, 10.0f);
    ASSERT_TRUE(i50 >= 0 && i40 >= 0 && i30 >= 0 && i20 >= 0 && i10 >= 0,
                "[SF30/C] ladder has 50 40 30 20 10");
    if (i50 < 0 || i40 < 0 || i30 < 0 || i20 < 0 || i10 < 0) {
        return;
    }

    const float FACTORS[2] = { 0.98f, 1.02f };   /* just slower, just faster  */
    for (int f = 0; f < 2; ++f) {
        sm_ctx_t c;
        sm_init(&c, ST_ARMED);
        bool loaded = load_voice_plan(&c, p, 0.0f);
        ASSERT_TRUE(loaded, "[SF30/C] boundary: real clip lengths loaded");
        if (!loaded) {
            return;
        }
        /*  Nothing voiced from 50 to 30: their crossings commit no voice time,
         *  so the voice is idle when "twenty" comes due.                     */
        c.voice_number_s[i50] = 0.0f;
        c.voice_number_s[i40] = 0.0f;
        c.voice_number_s[i30] = 0.0f;
        float say20 = c.voice_number_s[i20];
        float v     = FACTORS[f] * (10.0f + CALLOUT_LATE_TOL_LO_FT) / say20;   /* ft/s */
        float lead  = v * CALLOUT_LEAD_S;                  /* < CALLOUT_LEAD_MAX_FT */

        /*  Start so the lead-compensated height reaches 20 ft (a hair below)
         *  on a step: the rung then fires with nothing of its budget spent. */
        const int K = 120;
        float agl = 20.0f + lead + (float)K * v * DT - 0.01f;
        sm_out_t out;
        for (int i = 0; i < 4; ++i) {                      /* seed the anchor  */
            c.lead_rate_fps = -v;
            sm_step(&c, agl, DT, p, &out);
        }
        int   twenty = 0;                 /* 1 spoken, -1 skipped, 0 not yet   */
        bool  ten_spoken = false, clock_ok = true;
        float busy_after20 = -1.0f;
        float t = 0.0f, t20 = -1.0f;
        for (int i = 0; i < 400 && agl > 0.0f; ++i) {
            agl -= v * DT;
            t   += DT;
            float busy_before = c.voice_busy_s;
            c.lead_rate_fps = -v;
            sm_step(&c, agl, DT, p, &out);
            /*  The clock runs down by exactly dt and grows only by what was
             *  queued this step (the fired number; no tails on this ladder). */
            float queued = (out.fired_callout >= 0) ? c.voice_number_s[out.fired_callout] : 0.0f;
            float expect = fmaxf(busy_before - DT, 0.0f) + queued;
            if (fabsf(c.voice_busy_s - expect) > 1e-5f) {
                clock_ok = false;
                printf("  t=%.3f s: voice clock %.6f s, expected %.6f s\n", (double)t,
                       (double)c.voice_busy_s, (double)expect);
            }
            if (out.fired_callout == i20) {
                twenty = 1;
                t20 = t;
                busy_after20 = c.voice_busy_s;
            } else if (out.skipped_callout == i20) {
                twenty = -1;
                t20 = t;
                busy_after20 = c.voice_busy_s;
            }
            if (out.fired_callout == i10) {
                ten_spoken = true;
            }
        }
        bool want_spoken = (f == 0);
        snprintf(msg, sizeof msg, "[SF30/C] voice idle, %.0f fpm (%.0f%% of the boundary "
                 "%.2f ft/s): twenty %s", (double)(v * 60.0f), (double)(FACTORS[f] * 100.0f),
                 (double)((10.0f + CALLOUT_LATE_TOL_LO_FT) / say20),
                 want_spoken ? "spoken (it fits before ten's deadline)" : "skipped (ten would be late)");
        ASSERT_TRUE(twenty == (want_spoken ? 1 : -1), msg);
        snprintf(msg, sizeof msg, "[SF30/C] %.0f fpm: twenty decided with the voice idle "
                 "(clock after it %.3f s, its word %.3f s)", (double)(v * 60.0f),
                 (double)busy_after20, (double)say20);
        ASSERT_TRUE(t20 >= 0.0f &&
                    fabsf(busy_after20 - (want_spoken ? say20 : 0.0f)) < 1e-5f, msg);
        snprintf(msg, sizeof msg, "[SF30/C] %.0f fpm: ten spoken", (double)(v * 60.0f));
        ASSERT_TRUE(ten_spoken, msg);
        snprintf(msg, sizeof msg, "[SF30/C] %.0f fpm: voice clock = words queued, run down "
                 "by dt (no block or tail counted twice)", (double)(v * 60.0f));
        ASSERT_TRUE(clock_ok, msg);
    }
}

/* ---------------------------------------------------------------------------
 *  D-075: the sensor-failure chirp is for the air only. sm_on_ground() is the
 *  box's answer to "are we on the ground", from what it holds when the data
 *  goes stale: its state and the last measured height.
 * ------------------------------------------------------------------------- */
static void test_on_ground(void)
{
    ASSERT_TRUE(sm_on_ground(ST_GROUND, 0.0f), "GROUND at 0 ft: on the ground");
    ASSERT_TRUE(sm_on_ground(ST_GROUND, 40.0f),
                "GROUND (disarmed, not climbing) at 40 ft: on the ground");
    ASSERT_TRUE(sm_on_ground(ST_ARMED, 1.0f), "armed roll-out at 1 ft: on the ground");
    ASSERT_TRUE(sm_on_ground(ST_DESCENT, GROUND_BAND_FT),
                "DESCENT at the band edge: on the ground");
    ASSERT_TRUE(!sm_on_ground(ST_DESCENT, GROUND_BAND_FT + 0.1f),
                "DESCENT just above the band: in the air");
    ASSERT_TRUE(!sm_on_ground(ST_CLIMB, 5.0f), "CLIMB at 5 ft: in the air");
    ASSERT_TRUE(!sm_on_ground(ST_CRUISE, 328.0f), "CRUISE: in the air");
    ASSERT_TRUE(!sm_on_ground(ST_ARMED, NAN), "NaN height while armed: in the air (keeps the alert)");
    ASSERT_TRUE(sm_on_ground(ST_GROUND, NAN), "GROUND state with a NaN height: on the ground");
}

int main(void)
{
    const sensor_profile_t *profiles[2] = { &SF30C_PROFILE, &SF30D_PROFILE };

    printf("== state_machine ==\n");
    for (int i = 0; i < 2; ++i) {
        const sensor_profile_t *p = profiles[i];
        printf("-- profile %s --\n", p->name);
        test_silent_climbout(p);
        test_descent_sequence(p);
        test_hysteresis_no_machinegun(p);
        test_goaround_rearm(p);
        test_cruise_gating(p);
        test_initial_state(p);
        test_trend_deadband(p);
        test_ground_dwell_disarm(p);
        test_reanchor_to_ground_does_not_disarm(p);
        test_callout_lead(p);
        test_late_rung_window(p);
        test_arm_requires_dwell(p);
        test_arm_dwell_slow_cadence(p);
        test_spike_decay_regression(p);
        test_parked_jitter_disarm(p);
        test_multi_threshold_lowest(p);
        test_crossed_mask_reports_all(p);
        test_positive_rate(p);
        test_vertical_rate(p);
        test_low_rungs_win(p);
        test_voice_plan_boundary(p);
    }
    test_on_ground();
    printf("-- profile-specific high callouts --\n");
    test_high_callouts_profile_specific();

    TEST_SUMMARY();
    return TEST_EXIT_CODE();
}
