/**
 * @file    fwt_cases.c
 * @brief   T1.a-T1.f: hosted runs of the unmodified LidarAGL firmware, judged
 *          only through its own telemetry (flight recorder decoded with the
 *          firmware's codec, the console, and the I2S output it produced).
 *
 * @details Usage: fwt_<variant> <case>, case one of T1a T1b T1c T1d T1e T1f
 *          T1g, T1i, T1j (v1.70: the updater in front of the program, the
 *          image's confirmation and a full power loss), or T1h<fpm>[f] (the
 *          ladder at <fpm> ft/min, 'f' with a flare).
 *          Exit status 0 when every check passed, 1 otherwise. Each run prints
 *          its virtual and wall seconds.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "fwt.h"
#include "config.h"
#include "callouts.h"
#include "sensor_profile.h"
#include "lwnx.h"

/* ==========================================================================
 *  Scenario constants (sources: README.md, "Test world")
 * ========================================================================== */

/* Approach profile. 2000 ft/min is the Glasair III normal approach sink rate
 * the card names; the climb rate and the level leg are open items (unsourced,
 * they only carry the aircraft above the sensor's range).                     */
#define APP_PARK_S        20.0
#define APP_CLIMB_FPM     1500.0
#define APP_TOP_FT        400.0       /* range 403 ft > 328 ft (100 m): no return */
#define APP_LEVEL_S       10.0
#define APP_DESCENT_FPM   2000.0
/* Rollout: past the GROUND_RESET_MS disarm dwell so the tone envelope rests and
 * the recorder's writer may open sectors again (audio_is_quiet()).            */
#define APP_ROLL_S        (GROUND_RESET_MS / 1000.0 + 15.0)

/* esp_reset_reason_t values (esp_system.h, ESP-IDF 6.0.3). */
#define RR_POWERON   1
#define RR_SW        3
#define RR_PANIC     4
#define RR_TASK_WDT  6
#define RR_BROWNOUT  9

/* Logic-task decision tick while awake (app_main.c logic_task: 20 ms). */
#define LOGIC_TICK_MS     20.0
/* One I2S DMA buffer: I2S_CHANNEL_DEFAULT_CONFIG dma_frame_num 240 frames. */
#define I2S_BUF_MS        (240.0 * 1000.0 / SAMPLE_RATE)

/* ==========================================================================
 *  Shared helpers
 * ========================================================================== */

static double s_wall0;

/** @brief  Create the host on @p w and apply power. */
static fwhost_t *host_up(fwt_world_t *w, fwhost_world_t *hw)
{
    *hw = fwt_world_bind(w);
    fwhost_t *h = fwhost_create(hw);
    if (h == NULL || fwhost_power_on(h) != 0) {
        fprintf(stderr, "fwhost_create / power_on failed\n");
        exit(2);
    }
    return h;
}

/** @brief  Run to absolute virtual second @p t_s. */
static void run_to(fwhost_t *h, double t_s)
{
    if (fwhost_run_until(h, (uint64_t)llround(t_s * 1e6)) != 0) {
        fprintf(stderr, "fwhost_run_until(%.6f) failed\n", t_s);
        exit(2);
    }
}

static bool run_until_line(fwhost_t *h, fwt_world_t *w, const char *needle, double max_s);

/** @brief  Build and send one bench-control frame from the USB host. */
static int bench_send(fwhost_t *h, uint8_t op)
{
    uint8_t frame[LWNX_MAX_FRAME];
    size_t n = lwnx_build(frame, sizeof frame, (uint8_t)LWNX_CMD_BENCH_CTRL, &op, 1u, true);
    if (n == 0u) {
        return -10;
    }
    return fwhost_usj_host_send(h, frame, n);
}

/** @brief  The approach profile: parked, climb above range, level, 2000 fpm down. */
static double approach_profile(fwt_world_t *w)
{
    double t = 0.0;
    fwt_profile_add(w, t, 0.0);
    t += APP_PARK_S;
    fwt_profile_add(w, t, 0.0);
    t += APP_TOP_FT / (APP_CLIMB_FPM / 60.0);
    fwt_profile_add(w, t, APP_TOP_FT);
    t += APP_LEVEL_S;
    fwt_profile_add(w, t, APP_TOP_FT);
    double t_desc = t;
    t += APP_TOP_FT / (APP_DESCENT_FPM / 60.0);
    fwt_profile_add(w, t, 0.0);
    t += APP_ROLL_S;
    fwt_profile_add(w, t, 0.0);
    return t_desc;
}

/** @brief  Parse the boot verdict line of the boot starting at @p from_us. */
static bool parse_ground_line(const fwt_world_t *w, uint64_t from_us, double *ref, double *agl,
                              int *airborne, int *calib, uint64_t *t_us)
{
    long i = fwt_find_line(w, "ground_ref=", from_us);
    if (i < 0) {
        return false;
    }
    const char *s = strstr(fwt_line_text(w, (size_t)i), "ground_ref=");
    float r = 0.0f, a = 0.0f;
    if (s == NULL || sscanf(s, "ground_ref=%f ft  boot_agl=%f ft  airborne=%d calib_err=%d",
                            &r, &a, airborne, calib) != 4) {
        return false;
    }
    *ref  = r;
    *agl  = a;
    *t_us = w->lines[i].t_us;
    return true;
}

/** @brief  Altitude callout id -> rung height in feet (callouts.h order). */
static double id_to_ft(int id)
{
    static const double FT[] = { 10, 20, 30, 40, 50, 100, 200, 300, 400, 500, 600 };
    return (id >= 0 && id < (int)(sizeof FT / sizeof FT[0])) ? FT[id] : -1.0;
}

/** @brief  Absolute time of a flight-recorder event. */
static double ev_abs_s(const fwt_world_t *w, const fwt_ev_t *e)
{
    uint64_t b = fwt_boot_start_us(w, e->boot_id);
    return (b == UINT64_MAX) ? -1.0 : (double)b / 1e6 + (double)e->t_ms / 1000.0;
}

/** @brief  Seconds of audio in callout clip @p id (its samples at SAMPLE_RATE). */
static double clip_s(int id)
{
    if (id < 0 || id >= (int)CO_COUNT) {
        return 0.0;
    }
    const clip_t *c = callout_clip((callout_id_t)id);
    return (c != NULL && c->pcm != NULL) ? (double)(c->len_bytes / 2u) / SAMPLE_RATE : 0.0;
}

static void rung_window(double v, double *early, double *late);

/**
 * @brief  Fastest sink rate (ft/s) of the profile over [t0_s, t1_s) on any
 *         segment that passes through altitudes [lo_ft, hi_ft]; 0 if none.
 */
static double profile_sink_env(const fwt_world_t *w, double t0_s, double t1_s, double lo_ft,
                               double hi_ft)
{
    double v = 0.0;
    for (size_t i = 0; i + 1u < w->n_prof; ++i) {
        const fwt_point_t *a = &w->prof[i], *b = &w->prof[i + 1u];
        double dt = b->t_s - a->t_s;
        if (!(dt > 0.0) || b->t_s <= t0_s || a->t_s >= t1_s) {
            continue;
        }
        double top = fmax(a->agl_ft, b->agl_ft), bot = fmin(a->agl_ft, b->agl_ft);
        if (top < lo_ft || bot > hi_ft) {
            continue;
        }
        double sink = (a->agl_ft - b->agl_ft) / dt;
        if (sink > v) v = sink;
    }
    return v;
}

/**
 * @brief  The sink rate a rung's window is sized with, from the profile: start
 *         at the descent's fastest rate and settle on the fastest rate inside
 *         the band the window itself spans (above the rung for the early edge,
 *         where the rung fires; below it for the late edge, where the word
 *         starts). On a constant-rate descent this is that rate.
 */
static double rung_rate(const fwt_world_t *w, double t0_s, double t1_s, double rung, bool above)
{
    double v = profile_sink_env(w, t0_s, t1_s, -1e9, 1e9);
    for (int it = 0; it < 16 && v > 0.0; ++it) {
        double early, late;
        rung_window(v, &early, &late);
        double vn = above ? profile_sink_env(w, t0_s, t1_s, rung, rung + early)
                          : profile_sink_env(w, t0_s, t1_s, rung - late, rung);
        if (!(vn < v)) break;
        v = vn;
    }
    return v;
}

/** @brief  Window of one rung at sink rate @p v (README "Callout tolerance"). */
static void rung_window(double v, double *early, double *late)
{
    double lead   = fmin(v * CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT);
    double t_late = (2.0 * POLL_MS_ARMED + LOGIC_TICK_MS + I2S_BUF_MS) / 1000.0;
    *early = lead + v / 78.0 + 0.0328 + v * 0.001;
    *late  = v * t_late + v * 0.001;
}

/**
 * @brief  Judge descent callouts in [t0_s, t1_s) of boot @p boot_id against the
 *         rungs strictly below @p below_ft, at sink rate @p v_fps.
 *
 * @details Tolerance (README "T1.b tolerance"): a rung r is due when the
 *          predicted AGL (agl + lead) reaches r, lead L = min(v x CALLOUT_LEAD_S,
 *          CALLOUT_LEAD_MAX_FT). Earliest start: r + L + one sample of descent
 *          (v / 78 Hz) + 1 cm. Latest start: r - v x T_late with T_late = 2 x
 *          POLL_MS_ARMED (sample age + poll) + the 20 ms logic tick + one I2S
 *          buffer (the audio loop's longest blocking write). Both widened by
 *          the recorder's 1 ms timestamp resolution.
 *
 *          @p v_fps <= 0 takes v per rung from the profile instead
 *          (rung_rate): the early edge with the rate while the rung fires
 *          above it, the late edge with the rate below it. On a constant-rate
 *          descent both are exactly v_fps.
 *
 *          Low rungs win (D-069): a rung's number may be SKIPPED when saying it
 *          would make a lower rung late, or when it would itself start late.
 *          So each due rung is accounted for exactly once: spoken, skipped (a
 *          FLOG_EV_CALLOUT_SKIPPED record), or passed blind (the firmware's
 *          "range RE-ENTRY" line lists it as passed and did not announce it,
 *          EGPWS "bypassed thresholds"). The lowest rung (10 ft) must be
 *          spoken. A skip must happen when the rung came due (inside its
 *          window) and only when the voice could not take it: still busy with
 *          an earlier word, or the word would run into the next one.
 */
static void judge_rungs(const fwt_world_t *w, const fwt_flog_t *f, uint32_t boot_id,
                        double t0_s, double t1_s, double below_ft, double v_fps,
                        const char *label)
{
    const sensor_profile_t *p = &SF30C_PROFILE;
    double t_late = (2.0 * POLL_MS_ARMED + LOGIC_TICK_MS + I2S_BUF_MS) / 1000.0;
    if (v_fps > 0.0) {
        double early, late;
        rung_window(v_fps, &early, &late);
        printf("%s: lead L=%.2f ft, window per rung [r-%.2f, r+%.2f] ft (T_late=%.0f ms)\n",
               label, fmin(v_fps * CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT), late, early,
               t_late * 1000.0);
    } else {
        printf("%s: window per rung from the profile's sink rate at that rung "
               "(T_late=%.0f ms)\n", label, t_late * 1000.0);
    }

    /* Started altitude callouts of this boot, in recorder (= time) order. */
    int    seq_id[64];
    double seq_t[64];
    size_t n_seq = 0;
    /* Rungs whose number the voice plan skipped (D-069). */
    int    skip_id[64];
    double skip_t[64];
    size_t n_skip = 0;
    /*  Rungs the firmware reports passed blind and unannounced: its
     *  "range RE-ENTRY -> ... (late rung: L, passed mask 0xM)" line.        */
    uint32_t blind_mask = 0u;
    for (size_t i = 0; i < w->n_lines; ++i) {
        double tl = (double)w->lines[i].t_us / 1e6;
        if (tl < t0_s || tl >= t1_s) {
            continue;
        }
        const char *ln = fwt_line_text(w, i);
        const char *re = strstr(ln, "range RE-ENTRY");
        const char *lr = (re != NULL) ? strstr(re, "late rung: ") : NULL;
        const char *pm = (re != NULL) ? strstr(re, "passed mask 0x") : NULL;
        int late_rung = -1;
        unsigned mask = 0u;
        if (lr != NULL && pm != NULL && sscanf(lr, "late rung: %d", &late_rung) == 1 &&
            sscanf(pm, "passed mask 0x%x", &mask) == 1) {
            if (late_rung >= 0 && late_rung < 32) {
                mask &= ~(1u << late_rung);      /* that one was announced */
            }
            blind_mask |= (uint32_t)mask;
            printf("  log t=%8.3f s  %s\n", tl, re);
        }
    }
    for (size_t i = 0; i < f->n_ev; ++i) {
        const fwt_ev_t *e = &f->ev[i];
        double t = ev_abs_s(w, e);
        if (e->boot_id != boot_id || t < t0_s || t >= t1_s) {
            continue;
        }
        if (e->code == FLOG_EV_CALLOUT_DEQUEUED) {
            printf("  rec t=%8.3f s  DEQUEUED id=%d (%s) started=%d  agl=%.1f ft\n", t, e->a,
                   id_to_ft(e->a) > 0 ? "altitude" : "other", e->b, fwt_agl_at(w, t));
            if (e->b == 1 && n_seq < 64u && id_to_ft(e->a) > 0.0) {
                seq_id[n_seq] = e->a;
                seq_t[n_seq]  = t;
                n_seq++;
            }
        } else if (e->code == FLOG_EV_CALLOUT_STALE) {
            printf("  rec t=%8.3f s  STALE skipped id=%d (%.0f ft) for id=%d  agl=%.1f ft\n", t,
                   e->a, id_to_ft(e->a), e->b, fwt_agl_at(w, t));
        } else if (e->code == FLOG_EV_CALLOUT_DISCARDED) {
            printf("  rec t=%8.3f s  DISCARDED id=%d (%.0f ft)  agl=%.1f ft\n", t, e->a,
                   id_to_ft(e->a), fwt_agl_at(w, t));
        } else if (e->code == FLOG_EV_ALERT_START) {
            printf("  rec t=%8.3f s  ALERT_START  agl=%.1f ft\n", t, fwt_agl_at(w, t));
        } else if (e->code == FLOG_EV_CALLOUT_SKIPPED) {
            printf("  rec t=%8.3f s  SKIPPED id=%d (%.0f ft) for id=%d (%.0f ft)  agl=%.1f ft\n",
                   t, e->a, id_to_ft(e->a), e->b, id_to_ft(e->b), fwt_agl_at(w, t));
            if (n_skip < 64u) {
                skip_id[n_skip] = e->a;
                skip_t[n_skip]  = t;
                n_skip++;
            }
        }
    }

    /* Each due rung: exactly one start, in ladder order, inside its window. */
    size_t expect_pos = 0;
    for (size_t r = 0; r < p->n_callouts; ++r) {
        double rung = p->callouts[r];
        if (!(rung < below_ft)) {
            continue;
        }
        int id = (int)callout_id_for_ft((float)rung);
        size_t hits = 0, at = 0;
        for (size_t k = 0; k < n_seq; ++k) {
            if (seq_id[k] == id) {
                if (hits == 0u) at = k;
                hits++;
            }
        }
        size_t skips = 0, sat = 0;
        for (size_t k = 0; k < n_skip; ++k) {
            if (skip_id[k] == id) {
                if (skips == 0u) sat = k;
                skips++;
            }
        }

        size_t blind = ((blind_mask & (1u << r)) != 0u) ? 1u : 0u;

        /* This rung's window: the run's rate, or the profile's around it. */
        double early = 0.0, late = 0.0;
        if (v_fps > 0.0) {
            rung_window(v_fps, &early, &late);
        } else {
            double e_tmp, l_tmp;
            rung_window(rung_rate(w, t0_s, t1_s, rung, true), &early, &l_tmp);
            rung_window(rung_rate(w, t0_s, t1_s, rung, false), &e_tmp, &late);
        }

        char what[96];
        bool lowest = (r + 1u == p->n_callouts);
        if (lowest) {
            snprintf(what, sizeof what, "%s rung %.0f ft spoken once", label, rung);
            fwt_check(hits == 1u && skips == 0u && blind == 0u, what,
                      "%zu start(s), %zu skip(s), %zu passed blind", hits, skips, blind);
        } else {
            snprintf(what, sizeof what, "%s rung %.0f ft spoken, skipped or passed blind, once",
                     label, rung);
            fwt_check(hits + skips + blind == 1u, what, "%zu start(s), %zu skip(s), %zu passed blind",
                      hits, skips, blind);
        }
        if (skips == 1u && hits == 0u) {
            /*  Skipped when it came due: the AGL at the decision inside the
             *  rung's window, like a start would be.                          */
            double ts  = skip_t[sat];
            double ats = fwt_agl_at(w, ts);
            snprintf(what, sizeof what, "%s rung %.0f ft skipped when due", label, rung);
            fwt_check(ats >= rung - late && ats <= rung + early, what,
                      "skipped at t=%.3f s, AGL %.2f ft, window [%.2f, %.2f]", ts, ats,
                      rung - late, rung + early);
            /*  ...and only when the voice could not take it: still saying an
             *  earlier word, or this word would run into the next one.        */
            double free_t = ts, next_t = 1e300;
            for (size_t k = 0; k < n_seq; ++k) {
                double end = seq_t[k] + clip_s(seq_id[k]);
                if (seq_t[k] <= ts && end > free_t) free_t = end;
                if (seq_t[k] > ts && seq_t[k] < next_t) next_t = seq_t[k];
            }
            bool busy     = free_t > ts;
            bool overruns = ts + clip_s(id) > next_t;
            snprintf(what, sizeof what, "%s rung %.0f ft skipped only for want of voice", label,
                     rung);
            fwt_check(busy || overruns, what,
                      "skipped at t=%.3f s; voice busy until %.3f s; said at once it would "
                      "end %.3f s, next word starts %.3f s", ts, free_t, ts + clip_s(id),
                      next_t < 1e299 ? next_t : -1.0);
        }
        if (hits == 0u) {
            continue;
        }
        double alt = fwt_agl_at(w, seq_t[at]);
        snprintf(what, sizeof what, "%s rung %.0f ft on time", label, rung);
        fwt_check(alt >= rung - late && alt <= rung + early, what,
                  "started at t=%.3f s, AGL %.2f ft, window [%.2f, %.2f]", seq_t[at], alt,
                  rung - late, rung + early);
        snprintf(what, sizeof what, "%s rung %.0f ft in ladder order", label, rung);
        fwt_check(at >= expect_pos, what, "position %zu among %zu starts", at, n_seq);
        expect_pos = at + 1u;
    }
    /* Nothing spoken that is not a due rung. */
    size_t extra = 0;
    for (size_t k = 0; k < n_seq; ++k) {
        if (!(id_to_ft(seq_id[k]) < below_ft)) {
            extra++;
            printf("  extra start: %.0f ft at t=%.3f s (AGL %.2f ft)\n", id_to_ft(seq_id[k]),
                   seq_t[k], fwt_agl_at(w, seq_t[k]));
        }
    }
    fwt_check(extra == 0u, "no callout outside the due rungs", "%zu extra", extra);
}

/**
 * @brief  Judge the presence tone over [t0_s, t1_s) of boot @p boot_id:
 *         audible (L channel RMS above TONE_FLOOR_DB) and with its fundamental
 *         in the firmware's 0-100 ft band [F_AT_TONE_START, F_AT_GROUND],
 *         rising as the aircraft descends. Windows overlapping a voice clip are
 *         skipped: the recorder stamps a clip's start and end when the audio
 *         task RENDERS it, and the DMA plays it up to one full queue later
 *         (dma_desc_num x dma_frame_num + one AUDIO_FRAME_LEN block), so a
 *         clip occupies the output over [start, CLIP_END + that depth]. The
 *         tone's duck does not move its pitch and only lowers it by at most
 *         VOICE_DUCK_DB, so no duck-release margin is needed for these checks.
 */
static void judge_tone(const fwt_world_t *w, const fwt_flog_t *f, uint32_t boot_id,
                       double t0_s, double t1_s)
{
    /* Render-to-output depth: I2S_CHANNEL_DEFAULT_CONFIG 6 x 240 frames plus
     * one render block, at SAMPLE_RATE.                                       */
    const double DMA_DEPTH_S = (6.0 * 240.0 + AUDIO_FRAME_LEN) / SAMPLE_RATE;

    /* Voice-busy intervals from the recorder. */
    double busy0[64], busy1[64];
    size_t n_busy = 0;
    double open_t = -1.0;
    for (size_t i = 0; i < f->n_ev && n_busy < 64u; ++i) {
        const fwt_ev_t *e = &f->ev[i];
        if (e->boot_id != boot_id) {
            continue;
        }
        double t = ev_abs_s(w, e);
        if ((e->code == FLOG_EV_CALLOUT_DEQUEUED && e->b == 1) || e->code == FLOG_EV_ALERT_START) {
            open_t = t;
        } else if (e->code == FLOG_EV_CLIP_END && open_t >= 0.0) {
            busy0[n_busy] = open_t;
            busy1[n_busy] = t + DMA_DEPTH_S;
            n_busy++;
            open_t = -1.0;
        }
    }
    const double WIN = 0.100, STEP = 0.050;
    size_t n_win = 0, n_audible = 0, n_band = 0;
    double f_first = 0.0, f_last = 0.0, agl_first = 0.0, agl_last = 0.0;
    for (double t = t0_s; t + WIN <= t1_s; t += STEP) {
        double agl = fwt_agl_at(w, t + WIN / 2.0);
        /* Inside the tone band, clear of the flare fade. */
        if (!(agl < TONE_START_FT - 10.0 && agl > FLARE_FADE_FT + 5.0)) {
            continue;
        }
        bool busy = false;
        for (size_t b = 0; b < n_busy; ++b) {
            if (t < busy1[b] && t + WIN > busy0[b]) busy = true;
        }
        if (busy) {
            continue;
        }
        uint64_t a = (uint64_t)llround(t * 1e6), z = (uint64_t)llround((t + WIN) * 1e6);
        size_t n = 0;
        double db = fwt_rms_dbfs(w, a, z, 0, &n);
        double hz = fwt_peak_hz(w, a, z, 0, F_CLAMP_LO, F_CLAMP_HI, 5.0);
        n_win++;
        if (db >= TONE_FLOOR_DB) n_audible++;
        if (hz >= F_AT_TONE_START - 5.0 && hz <= F_AT_GROUND + 5.0) n_band++;
        if (n_win == 1u) { f_first = hz; agl_first = agl; }
        f_last = hz;
        agl_last = agl;
        printf("  tone window t=%.3f s AGL %.1f ft: L %.1f dBFS, fundamental %.0f Hz (%zu samples)\n",
               t, agl, db, hz, n);
    }
    fwt_check(n_win >= 2u, "tone: voice-free windows in the 15-90 ft band", "%zu windows", n_win);
    fwt_check(n_win > 0u && n_audible == n_win, "tone audible (L RMS >= TONE_FLOOR_DB)",
              "%zu of %zu windows at or above %.0f dBFS", n_audible, n_win, (double)TONE_FLOOR_DB);
    fwt_check(n_win > 0u && n_band == n_win, "tone fundamental in the firmware band",
              "%zu of %zu windows in [%.0f, %.0f] Hz", n_band, n_win, (double)F_AT_TONE_START,
              (double)F_AT_GROUND);
    fwt_check(n_win >= 2u && f_last > f_first, "tone pitch rises as AGL falls",
              "%.0f Hz at %.1f ft -> %.0f Hz at %.1f ft", f_first, agl_first, f_last, agl_last);
}

/** @brief  Common health checks: no unexpected reset, no WDT, no RX loss. */
static void judge_health(const fwhost_counters_t *c, uint32_t boots_expected)
{
    fwt_check(c->boots == boots_expected, "boots", "%u (expected %u)", c->boots, boots_expected);
    fwt_check(c->wdt_trips == 0u, "no task-watchdog trip", "%u", c->wdt_trips);
    fwt_check(c->panics == 0u, "no panic", "%u", c->panics);
    fwt_check(c->uart_fifo_overflows == 0u && c->uart_bytes_lost == 0u, "no UART RX overflow",
              "fifo_ovf=%llu lost=%llu", (unsigned long long)c->uart_fifo_overflows,
              (unsigned long long)c->uart_bytes_lost);
    fwt_check(c->uart_buffer_full == 0u, "no UART ring-full", "%llu",
              (unsigned long long)c->uart_buffer_full);
    fwt_check(c->uart_events_dropped == 0u, "no UART event dropped", "%llu",
              (unsigned long long)c->uart_events_dropped);
}

/** @brief  End-of-case report line. */
static void finish(const fwhost_t *h, const char *name)
{
    printf("%s [%s]: virtual %.3f s, wall %.3f s, %d failure(s)\n", name, FWT_VARIANT,
           (double)fwhost_now_us(h) / 1e6, fwt_wall_s() - s_wall0, fwt_failures());
}

/* ==========================================================================
 *  T1.a  parked 120 s
 * ========================================================================== */

static void case_parked(void)
{
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 125.0);
    fwt_profile_add(&w, 0.0, 0.0);
    fwhost_t *h = host_up(&w, &hw);
    run_to(h, 120.0);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    fwt_print_sleep(h);
    judge_health(&c, 1u);

    /* Power: config.h SLEEP_MODE_ENABLE "1 = allow light-sleep in GROUND/
     * CRUISE"; with 0 esp_pm_configure() runs with light sleep disabled.     */
#if FWT_SLEEP_MODE
    double up_s = (double)fwhost_now_us(h) / 1e6;
    fwt_check(c.light_sleeps > 0u && c.time_asleep_us > 0u, "light sleep while parked",
              "%llu entries, %.3f s asleep of %.3f s; awake idle %.3f s, of it %.3f s with "
              "the next task unblock under configEXPECTED_IDLE_TIME_BEFORE_SLEEP",
              (unsigned long long)c.light_sleeps, (double)c.time_asleep_us / 1e6, up_s,
              (double)fwt_sleep_veto_us(h, NULL) / 1e6,
              (double)fwt_sleep_veto_us(h, "short idle") / 1e6);
#else
    fwt_check(c.light_sleeps == 0u, "no light sleep (SLEEP_MODE_ENABLE=0)", "%llu entries",
              (unsigned long long)c.light_sleeps);
#endif

    /* Ground learned on this first boot (empty NVS) and persisted. */
    double ref = 0, agl = 0;
    int air = -1, cal = -1;
    uint64_t t_g = 0;
    bool ok = parse_ground_line(&w, 0, &ref, &agl, &air, &cal, &t_g);
    fwt_check(ok, "boot verdict line", "%s", ok ? fwt_line_text(&w, (size_t)fwt_find_line(&w, "ground_ref=", 0)) : "missing");
    fwt_check(ok && fabs(ref - w.mount_ft) <= 0.0328 / 2.0 + 0.005, "ground reference learned",
              "ground_ref %.2f ft vs mount %.2f ft (1 cm quantum, %%.2f print)", ref, w.mount_ft);
    fwt_check(ok && air == 0 && cal == 0, "on-ground boot, no calibration error",
              "airborne=%d calib_err=%d", air, cal);
    long rf = fwt_find_line(&w, "ground ref refreshed from this boot's fill", 0);
    fwt_check(rf >= 0, "fresh fill adopted", "%s", rf >= 0 ? fwt_line_text(&w, (size_t)rf) : "missing");
    size_t nv = fwhost_nvs_export(h, NULL, 0);
    uint8_t *img = (uint8_t *)malloc(nv);
    bool has_key = false;
    if (img != NULL && fwhost_nvs_export(h, img, nv) == nv) {
        for (size_t i = 0; i + sizeof NVS_KEY_GROUNDBUF <= nv; ++i) {
            if (memcmp(img + i, NVS_KEY_GROUNDBUF, sizeof NVS_KEY_GROUNDBUF) == 0) has_key = true;
        }
    }
    free(img);
    fwt_check(has_key, "ground buffer persisted to NVS", "key \"%s\" %s", NVS_KEY_GROUNDBUF,
              has_key ? "present" : "absent");

    /* Quiet: digital silence on both channels the whole run. */
    int peak = fwt_peak_abs(&w, 0, fwhost_now_us(h));
    fwt_check(peak <= 1, "unit quiet (I2S peak <= 1 LSB)", "peak %d LSB over %zu buffers", peak, w.n_bufs);
    fwt_check(fwt_find_line(&w, "SENSOR SILENT", 0) < 0 && fwt_find_line(&w, "no sensor data yet", 0) < 0,
              "sensor seen", "no silent-sensor warnings");

    fwt_flog_t f;
    int dec_rc = fwt_flog_decode(h, &f);
    fwt_check(dec_rc == 0, "flight recorder decodes", "%zu sectors, %zu events, "
              "%zu decisions, %zu text, %zu raw, %zu bad", f.n_sectors, f.n_ev, f.n_dec, f.n_text,
              f.n_raw, f.n_bad);
    size_t n_co = 0, n_alert = 0;
    for (size_t i = 0; i < f.n_ev; ++i) {
        if (f.ev[i].code == FLOG_EV_CALLOUT_DEQUEUED) n_co++;
        if (f.ev[i].code == FLOG_EV_ALERT_START) n_alert++;
    }
    fwt_check(n_co == 0u && n_alert == 0u, "no callout or alert recorded", "callouts %zu, alerts %zu",
              n_co, n_alert);
    fwt_check(f.n_bad == 0u, "no corrupt recorder record", "%zu", f.n_bad);
    printf("info: UART TX to sensor: %llu bytes \"%s\"\n", (unsigned long long)w.uart_tx_bytes,
           w.uart_tx_text);
    fwt_flog_free(&f);
    finish(h, "T1a_parked");
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.g  framing errors on the sensor wire while parked
 * ========================================================================== */

/*  The firmware's only defence against bytes the receiver itself flagged as
 *  corrupt is uart_errors_pending() in sf30c.c: it throws the whole drain away
 *  on UART_FRAME_ERR / PARITY_ERR / FIFO_OVF / BUFFER_FULL. The driver posts
 *  UART_FRAME_ERR only while UART_INTR_FRAM_ERR is unmasked, and
 *  uart_driver_install's UART_INTR_CONFIG_FLAG leaves it masked (uart.c 6.0.3
 *  lines 83-94). Each injection is spaced past the discard log's ~5 s
 *  throttle so every one must produce its own line.                          */
#define FE_FIRST_S    20.0     /* well after boot settles                      */
#define FE_SPACING_S  10.0     /* > the 5 s discard-log throttle in sf30c.c     */
#define FE_COUNT      6u

static void case_frame_error(void)
{
    fwt_world_t w;
    fwhost_world_t hw;
    double t_end = FE_FIRST_S + FE_SPACING_S * (double)FE_COUNT;
    fwt_world_init(&w, t_end + 5.0);
    fwt_profile_add(&w, 0.0, 0.0);
    for (unsigned i = 0; i < FE_COUNT; ++i) {
        w.frame_err_t_s[w.n_frame_err++] = FE_FIRST_S + FE_SPACING_S * (double)i;
    }
    fwhost_t *h = host_up(&w, &hw);
    run_to(h, t_end);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    judge_health(&c, 1u);

    /* The bytes reached a configured receiver with their error flag. */
    fwt_check(c.uart_rx_frame_errors == FE_COUNT, "framing errors on the wire",
              "%llu received (injected %u)", (unsigned long long)c.uart_rx_frame_errors,
              FE_COUNT);
    /* The driver told the firmware about each one. */
    fwt_check(c.uart_frame_err_events == FE_COUNT, "UART_FRAME_ERR posted per framing error",
              "%llu event(s) for %u framing error(s)", (unsigned long long)c.uart_frame_err_events,
              FE_COUNT);

    /*  Each flagged byte must cost its drain: the discard line inside one
     *  GROUND poll period plus the two frame times it takes the flagged byte
     *  and its partner to arrive and be timed out of the FIFO.              */
    const double win_s = (double)POLL_MS_GROUND / 1000.0 + 2.0 / (double)FWT_SF30_RATE_HZ;
    unsigned discarded = 0;
    for (unsigned i = 0; i < FE_COUNT; ++i) {
        double t0 = w.frame_err_t_s[i];
        size_t n = fwt_count_lines(&w, "UART errors flagged; discarding drain",
                                   (uint64_t)llround(t0 * 1e6),
                                   (uint64_t)llround((t0 + win_s) * 1e6));
        if (n > 0u) discarded++;
    }
    fwt_check(discarded == FE_COUNT, "drain discarded after each framing error",
              "%u of %u within %.3f s", discarded, FE_COUNT, win_s);

    /* Nothing spoken, nothing sounded: the unit is parked. */
    int peak = fwt_peak_abs(&w, 0, fwhost_now_us(h));
    fwt_check(peak <= 1, "unit quiet (I2S peak <= 1 LSB)", "peak %d LSB", peak);
    finish(h, "T1g_frame_error");
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.b  approach from above range at 2000 ft/min
 * ========================================================================== */

/** @brief  Run the approach scenario; returns the trace hash. Judges when asked. */
static uint64_t approach_run(bool judge, const char *name)
{
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 130.0);
    double t_desc = approach_profile(&w);
    double t_end  = w.prof[w.n_prof - 1u].t_s;
    fwhost_t *h = host_up(&w, &hw);
    run_to(h, t_end);
    uint64_t hash = fwhost_trace_hash(h);

    if (judge) {
        fwhost_counters_t c;
        fwhost_get_counters(h, &c);
        fwt_print_counters(&c);
        fwt_print_sleep(h);
        judge_health(&c, 1u);
        double v = APP_DESCENT_FPM / 60.0;
        fwt_flog_t f;
        int dec_rc = fwt_flog_decode(h, &f);
        fwt_check(dec_rc == 0 && f.n_bad == 0u, "flight recorder decodes",
                  "%zu events, %zu decisions, %zu bad", f.n_ev, f.n_dec, f.n_bad);
        /* Range comes back at 100 m: every rung of the ladder is due. */
        judge_rungs(&w, &f, 1u, t_desc, t_end, 1e9, v, "approach");
        judge_tone(&w, &f, 1u, t_desc, t_end);
        /* Nothing spoken on the ground or in the climb. */
        size_t early = 0;
        for (size_t i = 0; i < f.n_ev; ++i) {
            if (f.ev[i].code == FLOG_EV_CALLOUT_DEQUEUED && ev_abs_s(&w, &f.ev[i]) < t_desc) early++;
        }
        fwt_check(early == 0u, "silent before the descent", "%zu callout(s)", early);
        fwt_flog_free(&f);
        finish(h, name);
    }
    fwhost_destroy(h);
    fwt_world_free(&w);
    return hash;
}

static void case_approach(void)
{
    uint64_t hash = approach_run(true, "T1b_approach");
    printf("trace hash %016llx\n", (unsigned long long)hash);
}

/* ==========================================================================
 *  T1.h  the callout ladder at 1000-6000 ft/min, with and without a flare
 * ========================================================================== */

/*  D-069 "low rungs win" across the Glasair III's envelope (memory note
 *  "Glasair approach physics": 2000 ft/min normal, 3500-4000 gear-down idle,
 *  everything tested to 6000). The flare is the host sortie suite's Glasair
 *  shape (host_tests/test_flight.c, test_sortie_glasair_2000fpm): round-out
 *  from 50 ft at 12 ft/s, flare from 15 ft at 3 ft/s.                        */
#define RATE_ROUNDOUT_FT   50.0
#define RATE_ROUNDOUT_FPS  12.0
#define RATE_FLARE_FT      15.0
#define RATE_FLARE_FPS      3.0

static void case_rate(int fpm, bool flare)
{
    char name[64];
    snprintf(name, sizeof name, "T1h_rate_%dfpm%s", fpm, flare ? "_flare" : "");
    double v = (double)fpm / 60.0;

    /* Parked, climb above range, level, then the descent under test. */
    fwt_world_t w;
    fwhost_world_t hw;
    double t = 0.0;
    fwt_world_init(&w, 140.0);
    fwt_profile_add(&w, t, 0.0);
    t += APP_PARK_S;
    fwt_profile_add(&w, t, 0.0);
    t += APP_TOP_FT / (APP_CLIMB_FPM / 60.0);
    fwt_profile_add(&w, t, APP_TOP_FT);
    t += APP_LEVEL_S;
    fwt_profile_add(&w, t, APP_TOP_FT);
    double t_desc = t;
    if (flare) {
        t += (APP_TOP_FT - RATE_ROUNDOUT_FT) / v;
        fwt_profile_add(&w, t, RATE_ROUNDOUT_FT);
        t += (RATE_ROUNDOUT_FT - RATE_FLARE_FT) / RATE_ROUNDOUT_FPS;
        fwt_profile_add(&w, t, RATE_FLARE_FT);
        t += RATE_FLARE_FT / RATE_FLARE_FPS;
    } else {
        t += APP_TOP_FT / v;
    }
    fwt_profile_add(&w, t, 0.0);
    t += APP_ROLL_S;
    fwt_profile_add(&w, t, 0.0);
    double t_end = t;

    fwhost_t *h = host_up(&w, &hw);
    run_to(h, t_end);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    judge_health(&c, 1u);
    fwt_flog_t f;
    int dec_rc = fwt_flog_decode(h, &f);
    fwt_check(dec_rc == 0 && f.n_bad == 0u, "flight recorder decodes",
              "%zu events, %zu decisions, %zu bad", f.n_ev, f.n_dec, f.n_bad);

    /*  Every rung is due (range comes back at 100 m). Constant rate: the
     *  window at that rate; flared: the profile's rate around each rung.   */
    judge_rungs(&w, &f, 1u, t_desc, t_end, 1e9, flare ? 0.0 : v, name);

    /*  At a slow approach with a flare the voice has time for every word:
     *  low rungs win must cost nothing there.                              */
    if (fpm <= 1000 && flare) {
        size_t n_skip = 0;
        for (size_t i = 0; i < f.n_ev; ++i) {
            if (f.ev[i].code == FLOG_EV_CALLOUT_SKIPPED) n_skip++;
        }
        fwt_check(n_skip == 0u, "every rung 300..10 spoken (none skipped)", "%zu skipped",
                  n_skip);
    }
    fwt_flog_free(&f);
    finish(h, name);
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.i  blind approach: no return from the top of the descent until after
 *        the landing, then the ground comes back while parked
 * ========================================================================== */

/*  The twin's lost_whole_approach (2026-12-16 catalogue, finding 4): the
 *  sensor sends only its lost-signal value through the whole 2000 ft/min
 *  approach and the landing, and the returns come back on the ground. The
 *  track then re-anchors at 0 ft, the stale-data mute lifts, and v1.66 sounded
 *  the presence tone for about 3 s while parked: the flare fade-out had never
 *  run (the tone was silent all approach), so it started from full and eased
 *  out over FLARE_FADE_OUT_MS. The tone must not sound on the ground.       */
#define BLIND_AFTER_TD_S   5.0    /* returns come back this long after touchdown */

static void case_blind_approach(void)
{
    const char *name = "T1i_blind_approach";
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 140.0);
    double t_desc = approach_profile(&w);
    double t_td   = t_desc + APP_TOP_FT / (APP_DESCENT_FPM / 60.0);   /* touchdown */
    double t_end  = w.prof[w.n_prof - 1u].t_s;

    /*  Blind from the top of the descent (already above the reach there, so
     *  nothing changes before it) until BLIND_AFTER_TD_S after touchdown.  */
    w.blind_t0_s = t_desc;
    w.blind_t1_s = t_td + BLIND_AFTER_TD_S;

    fwhost_t *h = host_up(&w, &hw);
    run_to(h, t_end);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    judge_health(&c, 1u);

    /*  The path under test was taken: the track re-anchored on the ground
     *  and the stale-data mute lifted once the returns came back.          */
    uint64_t back_us = (uint64_t)llround(w.blind_t1_s * 1e6);
    long ra = fwt_find_line(&w, "re-anchored at", back_us);
    fwt_check(ra >= 0, "track re-anchored on the ground after the returns came back", "%s",
              ra >= 0 ? fwt_line_text(&w, (size_t)ra) : "no re-anchor line");
    long lv = fwt_find_line(&w, "sensor data live again", back_us);
    fwt_check(lv >= 0, "stale-data mute lifted on the ground", "%s",
              lv >= 0 ? fwt_line_text(&w, (size_t)lv) : "no live-again line");

    /*  Nothing spoken in the blind: no number without a measured crossing.  */
    fwt_flog_t f;
    int dec_rc = fwt_flog_decode(h, &f);
    fwt_check(dec_rc == 0 && f.n_bad == 0u, "flight recorder decodes",
              "%zu events, %zu decisions, %zu bad", f.n_ev, f.n_dec, f.n_bad);
    size_t n_co = 0;
    for (size_t i = 0; i < f.n_ev; ++i) {
        if (f.ev[i].code == FLOG_EV_CALLOUT_DEQUEUED && ev_abs_s(&w, &f.ev[i]) >= t_desc) n_co++;
    }
    fwt_check(n_co == 0u, "no callout in the blind approach or on the ground", "%zu", n_co);
    fwt_flog_free(&f);

    /*  The point of the case: parked, with live returns, the box is silent.
     *  Digital silence from the moment the returns come back to the end.   */
    int peak = fwt_peak_abs(&w, back_us, fwhost_now_us(h));
    size_t n_rms = 0;
    double db = fwt_rms_dbfs(&w, back_us, fwhost_now_us(h), 0, &n_rms);
    fwt_check(peak <= 1, "no tone on the ground once the returns are back (I2S peak <= 1 LSB)",
              "peak %d LSB, L %.1f dBFS over %zu samples from t=%.3f s", peak, db, n_rms,
              w.blind_t1_s);
    finish(h, name);
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.c  dead sensor from power-on
 * ========================================================================== */

static void case_dead_sensor(void)
{
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 35.0);
    w.sensor_dead = true;
    fwhost_t *h = host_up(&w, &hw);
    run_to(h, 30.0);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    fwt_print_sleep(h);
    fwt_check(c.boots == 1u && c.wdt_trips == 0u && c.panics == 0u, "no reset, no WDT trip",
              "boots %u, wdt %u, panics %u", c.boots, c.wdt_trips, c.panics);
    fwt_check(c.uart_rx_bytes == 0u, "no sensor byte received", "%llu", (unsigned long long)c.uart_rx_bytes);

    /* Boot annunciation: by the end of the attach grace + ground fill. Bound:
     * SIM_ATTACH_GRACE_MS + one 20 ms attach read + GROUND_FILL_MS + 2 ticks.  */
    double bound_ms = SIM_ATTACH_GRACE_MS + 20.0 + GROUND_FILL_MS + 20.0;
    long is = fwt_find_line(&w, "SENSOR SILENT at boot", 0);
    /* Measured from the program's start: the reset, or on v1.70 the updater's
     * hand-over after the power-on (fwt_boot_start_us).                     */
    uint64_t t0_us = fwt_boot_start_us(&w, 1u);
    double t_s = (is >= 0 && t0_us != UINT64_MAX) ? (double)(w.lines[is].t_us - t0_us) / 1e6 : -1.0;
    fwt_check(is >= 0 && t_s * 1000.0 <= bound_ms, "silent-sensor warning in time",
              "at %.3f s (bound %.0f ms)", t_s, bound_ms);
    /*  D-076: "please reset unit on the ground" is for readings that disagree
     *  with the stored ground. A dead sensor gave none: the chirp above is its
     *  alert, the box runs on the fallback reference, and nothing is spoken.
     *  (Before D-076 this case required the calibration chirp and voice.)    */
    long ic = fwt_find_line(&w, "calibration error; using", 0);
    long in = fwt_find_line(&w, "no stored ground and no reading", 0);
    fwt_check(ic < 0 && in >= 0, "no reading: fallback reference, no calibration voice (D-076)",
              "%s", in >= 0 ? fwt_line_text(&w, (size_t)in) : (ic >= 0 ? fwt_line_text(&w, (size_t)ic) : "missing"));
    long ia = fwt_find_line(&w, "silent sensor at boot, height unknown -> seeding ARMED", 0);
    fwt_check(ia >= 0, "height unknown: seeded armed, ladder hot (D-076)", "%s",
              ia >= 0 ? fwt_line_text(&w, (size_t)ia) : "missing");
    /* Clip lengths from the firmware's own manifest (mono s16 at SAMPLE_RATE). */
    const clip_t *chirp = callout_chirp();
    const clip_t *voice = callout_calib_voice();
    double chirp_s = (chirp != NULL) ? (double)chirp->len_bytes / 2.0 / SAMPLE_RATE : 0.0;
    double voice_s = (voice != NULL) ? (double)voice->len_bytes / 2.0 / SAMPLE_RATE : 0.0;
    printf("clips: chirp \"%s\" %.3f s, calibration voice \"%s\" %.3f s\n",
           chirp ? chirp->name : "?", chirp_s, voice ? voice->name : "?", voice_s);
    if (is >= 0) {
        /* The silent-sensor chirp starts with the warning line. */
        uint64_t t0 = w.lines[is].t_us, d = (uint64_t)(chirp_s * 1e6);
        double l = fwt_rms_dbfs(&w, t0, t0 + d, 0, NULL);
        double r = fwt_rms_dbfs(&w, t0, t0 + d, 1, NULL);
        fwt_check(chirp_s > 0.0 && fmax(l, r) >= TONE_FLOOR_DB, "silent-sensor chirp audible",
                  "L %.1f / R %.1f dBFS over %.3f s", l, r, chirp_s);
    }
    if (is >= 0) {
        /* Where the calibration chirp and voice used to play (straight after the
         * silent-sensor chirp, back to back): digital silence now.             */
        uint64_t a = w.lines[is].t_us + (uint64_t)((chirp_s + 0.1) * 1e6);
        uint64_t z = a + (uint64_t)((chirp_s + voice_s) * 1e6);
        int pk = fwt_peak_abs(&w, a, z);
        fwt_check(voice_s > 0.0 && pk <= 1, "no calibration chirp or voice after the silent-sensor chirp",
                  "peak %d LSB over %.3f s", pk, (double)(z - a) / 1e6);
    }
    long ir = fwt_find_line(&w, "app: running", 0);
    fwt_check(ir >= 0, "boot completes", "%s", ir >= 0 ? "running" : "never reached \"running\"");
    if (ir >= 0) {
        /* logic_task: "no sensor data yet" throttled to ~1 s, each pass a
         * 100 ms peek: consecutive gaps in [1.0, 1.0 + 0.1 + 1 tick] s.       */
        uint64_t prev = 0;
        size_t n = 0, bad = 0;
        double gmin = 1e9, gmax = 0;
        for (size_t i = (size_t)ir; i < w.n_lines; ++i) {
            if (strstr(fwt_line_text(&w, i), "no sensor data yet") == NULL) continue;
            if (n > 0u) {
                double g = (double)(w.lines[i].t_us - prev) / 1e6;
                gmin = fmin(gmin, g);
                gmax = fmax(gmax, g);
                if (g < 1.0 || g > 1.11) bad++;
            }
            prev = w.lines[i].t_us;
            n++;
        }
        double first = (n > 0u) ? (double)(w.lines[fwt_find_line(&w, "no sensor data yet", 0)].t_us -
                                           w.lines[ir].t_us) / 1e6 : -1.0;
        fwt_check(n >= 20u && bad == 0u, "no-data warning every ~1 s",
                  "%zu lines, gaps %.3f..%.3f s, first %.3f s after running", n, gmin, gmax, first);
    }
    finish(h, "T1c_dead_sensor");
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.d  in-flight restart at ~150 ft
 * ========================================================================== */

/** @brief  Copy of the "groundbuf" item in an NVS export (NULL when absent). */
static uint8_t *nvs_groundbuf(fwhost_t *h, size_t *len)
{
    size_t nv = fwhost_nvs_export(h, NULL, 0);
    uint8_t *img = (uint8_t *)malloc(nv);
    if (img == NULL || fwhost_nvs_export(h, img, nv) != nv) {
        free(img);
        return NULL;
    }
    /* Entry layout (fwhost.h): ns[16] key[16] type u8 len u32 data. */
    size_t p = 12u;
    uint32_t count;
    memcpy(&count, img + 8, 4);
    for (uint32_t i = 0; i < count && p + 37u <= nv; ++i) {
        uint32_t l;
        memcpy(&l, img + p + 33u, 4);
        if (strncmp((const char *)img + p + 16u, NVS_KEY_GROUNDBUF, 16) == 0) {
            uint8_t *out = (uint8_t *)malloc(l + 1u);
            if (out != NULL) memcpy(out, img + p + 37u, l);
            *len = l;
            free(img);
            return out;
        }
        p += 37u + l;
    }
    free(img);
    return NULL;
}

static void case_restart_in_flight(void)
{
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 130.0);
    double t_desc = approach_profile(&w);
    double t_end  = w.prof[w.n_prof - 1u].t_s;
    double v      = APP_DESCENT_FPM / 60.0;
    double t_rst  = t_desc + (APP_TOP_FT - 150.0) / v;
    fwhost_t *h = host_up(&w, &hw);
    run_to(h, t_rst);

    /* State before the brown-out. */
    double ref1 = 0, agl1 = 0;
    int air1 = -1, cal1 = -1;
    uint64_t tg1 = 0;
    bool ok1 = parse_ground_line(&w, 0, &ref1, &agl1, &air1, &cal1, &tg1);
    size_t gb1_len = 0, gb2_len = 0;
    uint8_t *gb1 = nvs_groundbuf(h, &gb1_len);
    printf("reset: brown-out at t=%.3f s, AGL %.1f ft\n", t_rst, fwt_agl_at(&w, t_rst));
    fwhost_inject_reset(h, FWHOST_RESET_BROWNOUT);

    /* Recorder contract (config.h FLOG_FLUSH_MS: "at most ~1 s is lost when the
     * master goes off"): once the restarted boot's writer runs, its records
     * must reach flash within FLOG_FLUSH_MS plus two writer periods.          */
    bool up2 = run_until_line(h, &w, "app: running", 5.0);
    double t_up2 = (double)fwhost_now_us(h) / 1e6;
    double t_chk = t_up2 + (FLOG_FLUSH_MS + 2.0 * FLOG_WRITER_PERIOD_MS) / 1000.0;
    run_to(h, t_chk);
    {
        fwt_flog_t f0;
        int rc0 = fwt_flog_decode(h, &f0);
        fwt_check(up2 && rc0 == 0 && f0.boot_sectors[2] > 0u,
                  "restarted boot reaches the recorder within FLOG_FLUSH_MS",
                  "writer up at t=%.3f s (AGL %.1f ft); at t=%.3f s (AGL %.1f ft) boot 2 has %u "
                  "sector(s) on flash", t_up2, fwt_agl_at(&w, t_up2), t_chk, fwt_agl_at(&w, t_chk),
                  (unsigned)f0.boot_sectors[2]);
        fwt_flog_free(&f0);
    }
    run_to(h, t_end);

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    fwt_print_sleep(h);
    judge_health(&c, 2u);
    fwt_check(c.resets_by_reason[RR_BROWNOUT] == 1u, "one brown-out reset", "%u",
              c.resets_by_reason[RR_BROWNOUT]);

    /* boot_buffer.h: keep the stored ground, do not overwrite, AGL = current - ground. */
    uint64_t b2 = fwt_boot_start_us(&w, 2u);
    double ref2 = 0, agl2 = 0;
    int air2 = -1, cal2 = -1;
    uint64_t tg2 = 0;
    bool ok2 = parse_ground_line(&w, b2, &ref2, &agl2, &air2, &cal2, &tg2);
    fwt_check(ok1 && ok2 && fabs(ref2 - ref1) < 0.006, "stored ground reference kept",
              "boot 1 %.2f ft, boot 2 %.2f ft", ref1, ref2);
    fwt_check(ok2 && air2 == 1 && cal2 == 0, "in-flight boot recognised",
              "airborne=%d calib_err=%d", air2, cal2);
    double hi = fwt_agl_at(&w, (double)tg2 / 1e6 - GROUND_FILL_MS / 1000.0);
    double lo = fwt_agl_at(&w, (double)tg2 / 1e6);
    fwt_check(ok2 && agl2 >= lo - 0.5 && agl2 <= hi + 0.5, "boot AGL = current - ground",
              "boot_agl %.1f ft; true AGL over the fill %.1f..%.1f ft", agl2, hi, lo);
    gb2_len = 0;
    uint8_t *gb2 = nvs_groundbuf(h, &gb2_len);
    fwt_check(gb1 != NULL && gb2 != NULL && gb1_len == gb2_len && memcmp(gb1, gb2, gb1_len) == 0,
              "stored ground not overwritten", "groundbuf %zu bytes before, %zu after, %s",
              gb1_len, gb2_len, (gb1 && gb2 && gb1_len == gb2_len && !memcmp(gb1, gb2, gb1_len)) ? "identical" : "DIFFERENT");
    free(gb1);
    free(gb2);
    fwt_check(fwt_find_line(&w, "airborne at boot", b2) >= 0, "ladder seeded hot",
              "\"airborne at boot ... seeding ARMED\" %s", fwt_find_line(&w, "airborne at boot", b2) >= 0 ? "logged" : "missing");

    fwt_flog_t f;
    int dec_rc = fwt_flog_decode(h, &f);
    fwt_check(dec_rc == 0 && f.n_bad == 0u, "flight recorder decodes",
              "%zu events, %zu bad", f.n_ev, f.n_bad);
    int boot2_reason = -1;
    for (size_t i = 0; i < f.n_ev; ++i) {
        if (f.ev[i].code == FLOG_EV_BOOT && f.ev[i].boot_id == 2u) boot2_reason = f.ev[i].a;
    }
    fwt_check(boot2_reason == RR_BROWNOUT, "recorded reset reason", "boot 2 reason %d (expected %d)",
              boot2_reason, RR_BROWNOUT);
    /* Anything the RAM ring had to drop is reported by the writer itself. */
    long dropped = 0;
    uint32_t first2_ms = UINT32_MAX;
    for (size_t i = 0; i < f.n_ev; ++i) {
        if (f.ev[i].code == FLOG_EV_LOG_DROPPED) dropped += f.ev[i].a;
    }
    for (size_t i = 0; i < f.n_dec; ++i) {
        if (f.dec[i].boot_id == 2u && f.dec[i].t_ms < first2_ms) first2_ms = f.dec[i].t_ms;
    }
    fwt_check(dropped == 0, "no recorder data dropped", "%ld byte(s) reported dropped; boot 2: %u "
              "sector(s), first opened at boot+%u ms (t=%.3f s), first decision at boot+%u ms",
              dropped, (unsigned)f.boot_sectors[2], (unsigned)f.boot_first_ms[2],
              (double)b2 / 1e6 + (double)f.boot_first_ms[2] / 1000.0, (unsigned)first2_ms);
    /* Remaining rungs: those still below the aircraft when the tasks run. */
    long ir = fwt_find_line(&w, "app: running", b2);
    double t_run = (ir >= 0) ? (double)w.lines[ir].t_us / 1e6 : t_end;
    double agl_run = fwt_agl_at(&w, t_run);
    printf("boot 2 tasks running at t=%.3f s, AGL %.1f ft: rungs below that are due\n", t_run, agl_run);
    judge_rungs(&w, &f, 2u, (double)b2 / 1e6, t_end, agl_run, v, "after restart");
    fwt_flog_free(&f);
    finish(h, "T1d_restart_in_flight");
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.e  reset kinds: statics, reset reason, RTC no-init data
 * ========================================================================== */

/** @brief  Line text with the "(ms)" log timestamp removed. */
static void strip_ts(const char *in, char *out, size_t cap)
{
    const char *p = strchr(in, '(');
    const char *q = (p != NULL) ? strchr(p, ')') : NULL;
    if (p != NULL && q != NULL && (size_t)(p - in) < 4u) {
        snprintf(out, cap, "%.*s%s", (int)(p - in), in, q + 1);
    } else {
        snprintf(out, cap, "%s", in);
    }
}

/** @brief  Lines of [t0, t1) without timestamps, flight-recorder banner excluded. */
static size_t boot_lines(const fwt_world_t *w, uint64_t t0, uint64_t t1, char (*out)[256], size_t cap)
{
    size_t n = 0;
    for (size_t i = 0; i < w->n_lines && n < cap; ++i) {
        if (w->lines[i].t_us < t0 || w->lines[i].t_us >= t1) continue;
        const char *s = fwt_line_text(w, i);
        /* Session/sector numbers differ per boot by design; host lines and the
         * brown-out ISR text belong to the reset itself, not to the new boot.
         * v1.70's boot banner names the reset reason, which differs per boot by
         * design too (case_reset_kinds checks it against the recorder).       */
        if (strstr(s, "flight recorder:") != NULL || strstr(s, "[fwhost]") != NULL ||
            strstr(s, "BOD: ") != NULL || strstr(s, "app: reset reason ") != NULL ||
            s[strspn(s, "\r")] == '\0') {
            continue;                    /* (the BOD text ends in blank lines) */
        }
        strip_ts(s, out[n], sizeof out[n]);
        n++;
    }
    return n;
}

/** @brief  Run in 1 ms steps until the watched line appears or @p max_s elapses. */
static bool run_until_line(fwhost_t *h, fwt_world_t *w, const char *needle, double max_s)
{
    w->watch     = needle;
    w->watch_hit = false;
    double t = (double)fwhost_now_us(h) / 1e6, end = t + max_s;
    while (!w->watch_hit && t < end) {
        t += 0.001;
        run_to(h, t);
    }
    w->watch = NULL;
    return w->watch_hit;
}

/** @brief  Boot attached to the bench: HELLO 100 ms after the reset. */
static bool bench_attach(fwhost_t *h, fwt_world_t *w)
{
    double t = (double)fwhost_now_us(h) / 1e6;
    run_to(h, t + 0.100);
    int rc = bench_send(h, OP_HELLO);
    if (rc != 0) {
        printf("  bench HELLO not delivered (%d)\n", rc);
        return false;
    }
    return true;
}

/**
 * @brief  Where boot @p b's own output starts: the reset, or on v1.70 after a
 *         chip power-on the updater's hand-over (fwt_boot_start_us).
 */
static uint64_t program_start_us(const fwt_world_t *w, uint32_t b)
{
    return fwt_boot_start_us(w, b);
}

static void case_reset_kinds(void)
{
    fwt_world_t w;
    fwhost_world_t hw;
    fwt_world_init(&w, 260.0);
    fwt_profile_add(&w, 0.0, 0.0);
    fwhost_t *h = host_up(&w, &hw);

    /* ---- Part 1: one parked boot per reset kind --------------------------- */
    static const fwhost_reset_kind_t KINDS[] = {
        FWHOST_RESET_SW, FWHOST_RESET_TASK_WDT, FWHOST_RESET_BROWNOUT, FWHOST_RESET_PANIC,
        FWHOST_RESET_POWERON,
    };
    static const int REASON[] = { RR_POWERON, RR_SW, RR_TASK_WDT, RR_BROWNOUT, RR_PANIC, RR_POWERON };
    static const char *NAME[] = { "power-on", "software", "task-watchdog", "brown-out", "panic", "power-on" };
    double t = 10.0;
    run_to(h, t);
    for (size_t k = 0; k < sizeof KINDS / sizeof KINDS[0]; ++k) {
        fwhost_inject_reset(h, KINDS[k]);
        t += 10.0;
        run_to(h, t);
    }
    fwt_flog_t f;
    int dec_rc = fwt_flog_decode(h, &f);
    fwt_check(dec_rc == 0 && f.n_bad == 0u, "flight recorder decodes",
              "%zu sectors, %zu events, %zu bad", f.n_sectors, f.n_ev, f.n_bad);
    static char ref_lines[400][256], cur_lines[400][256];
    size_t n_ref = boot_lines(&w, program_start_us(&w, 2u), program_start_us(&w, 2u) + 9000000u,
                              ref_lines, 400u);
    uint32_t first_seq_ref = 0;
    for (uint32_t b = 1; b <= 6u; ++b) {
        /* Reason: host view and the firmware's own FLOG_EV_BOOT record. */
        int rec = -1;
        uint32_t first_seq = 0;
        bool have_seq = false;
        for (size_t i = 0; i < f.n_ev; ++i) {
            if (f.ev[i].code == FLOG_EV_BOOT && f.ev[i].boot_id == b) rec = f.ev[i].a;
        }
        for (size_t i = 0; i < f.n_dec && !have_seq; ++i) {
            if (f.dec[i].boot_id == b) { first_seq = f.dec[i].d.seq; have_seq = true; }
        }
        char what[96];
        snprintf(what, sizeof what, "boot %u (%s) reset reason", b, NAME[b - 1u]);
        fwt_check(rec == REASON[b - 1u] && w.resets[b - 1u].reason == REASON[b - 1u], what,
                  "recorded %d, host %d, expected %d", rec, w.resets[b - 1u].reason, REASON[b - 1u]);
        /* Statics: sf30c.c s_seq restarts, so the first decision's seq repeats. */
        if (b == 2u) first_seq_ref = first_seq;
        if (b >= 2u) {
            snprintf(what, sizeof what, "boot %u (%s) sample counter restarted", b, NAME[b - 1u]);
            fwt_check(have_seq && first_seq == first_seq_ref, what, "first decision seq %u (boot 2: %u)",
                      first_seq, first_seq_ref);
        }
        if (b >= 3u) {
            size_t n_cur = boot_lines(&w, program_start_us(&w, b), program_start_us(&w, b) + 9000000u,
                                      cur_lines, 400u);
            size_t diff = (n_cur == n_ref) ? 0u : 1u, at = 0;
            for (size_t i = 0; i < n_cur && i < n_ref && diff == 0u; ++i) {
                if (strcmp(ref_lines[i], cur_lines[i]) != 0) { diff = 1u; at = i; }
            }
            snprintf(what, sizeof what, "boot %u (%s) console matches boot 2", b, NAME[b - 1u]);
            fwt_check(diff == 0u, what, "%zu vs %zu lines%s%s", n_cur, n_ref,
                      diff ? ", first difference: " : "", diff ? (at < n_cur ? cur_lines[at] : "(length)") : "");
        }
    }
    fwt_flog_free(&f);

    /* ---- Part 2: RTC_NOINIT s_sim_cfg_boot_flag (app_main.c) -------------- */
    /* The bench's OP_ENTER_CONFIG stores the flag and restarts 50 ms later; the
     * next attached boot opens the config menu only if the flag survived.     */
    w.usj_host = true;
    static const struct { int kind; const char *name; bool kept; } RTC[] = {
        { 0,                       "firmware esp_restart", true  },
        { FWHOST_RESET_SW,         "software",             true  },
        { FWHOST_RESET_TASK_WDT,   "task-watchdog",        true  },
        { FWHOST_RESET_BROWNOUT,   "brown-out",            true  },
        { FWHOST_RESET_PANIC,      "panic",                true  },
        { FWHOST_RESET_POWERON,    "power-on",             false },
    };
    for (size_t k = 0; k < sizeof RTC / sizeof RTC[0]; ++k) {
        /* A fresh attached boot to send the request from. */
        fwhost_inject_reset(h, FWHOST_RESET_SW);
        bool att = bench_attach(h, &w);
        bool up  = run_until_line(h, &w, "app: running", 10.0);
        int rc = bench_send(h, OP_ENTER_CONFIG);
        bool req = (rc == 0) && run_until_line(h, &w, "sim: reboot-to-config requested by bench", 2.0);
        size_t resets_before = w.n_resets;
        if (RTC[k].kind != 0) {
            fwhost_inject_reset(h, (fwhost_reset_kind_t)RTC[k].kind);
        } else {
            (void)run_until_line(h, &w, "chip reset: software", 1.0);
        }
        bool reset_seen = w.n_resets == resets_before + 1u;
        /* v1.70: after a chip power-on the updater runs first; the bench can
         * only talk to the flight program, so wait for its start.           */
        if (RTC[k].kind == FWHOST_RESET_POWERON && fwhost_has_updater(h)) {
            fwhost_boot_chain_t bc;
            if (fwhost_get_boot_chain(h, &bc) == 0) {
                run_to(h, (double)(fwhost_now_us(h) + bc.poweron_us) / 1e6);
            }
        }
        uint64_t b = (w.n_resets > 0u) ? w.resets[w.n_resets - 1u].t_prog_us : 0u;
        bool att2 = bench_attach(h, &w);
        run_to(h, (double)b / 1e6 + 6.0);
        bool menu = fwt_count_lines(&w, "config mode: chirp + wipe", b, b + 6000000u) > 0u;
        char what[96];
        snprintf(what, sizeof what, "RTC no-init flag across %s reset", RTC[k].name);
        fwt_check(att && up && req && reset_seen && att2 && menu == RTC[k].kept, what,
                  "attach=%d running=%d request=%d reset=%d reattach=%d -> config menu %s (expected %s)",
                  att, up, req, reset_seen, att2, menu ? "opened" : "not opened",
                  RTC[k].kept ? "opened" : "not opened");
    }

    fwhost_counters_t c;
    fwhost_get_counters(h, &c);
    fwt_print_counters(&c);
    fwt_print_sleep(h);
    fwt_check(c.wdt_trips == 0u && c.panics == 0u, "no unexpected WDT trip or panic",
              "wdt %u, panics %u", c.wdt_trips, c.panics);
    finish(h, "T1e_reset_kinds");
    fwhost_destroy(h);
    fwt_world_free(&w);
}

/* ==========================================================================
 *  T1.j  v1.70: the updater in front of the flight program (boot chain)
 * ========================================================================== */

/* esp_ota_img_states_t values (esp_flash_partitions.h, ESP-IDF 6.0.1). */
#define OTA_NEW       0u
#define OTA_PENDING   1u
#define OTA_VALID     2u

/** @brief  A fresh host, parked, with ota_0 in otadata state @p st, then power. */
static fwhost_t *chain_host_up(fwt_world_t *w, fwhost_world_t *hw, uint32_t st, uint32_t fail_ops)
{
    fwt_world_init(w, 70.0);
    fwt_profile_add(w, 0.0, 0.0);
    *hw = fwt_world_bind(w);
    fwhost_t *h = fwhost_create(hw);
    if (h == NULL) {
        fprintf(stderr, "fwhost_create failed\n");
        exit(2);
    }
    /* The state and the fault go in before the first power-on, as a unit is found. */
    if (fwhost_ota_set_state(h, st) != 0 ||
        (fail_ops > 0u && fwhost_flash_fail(h, "otadata", fail_ops) != 0) || fwhost_power_on(h) != 0) {
        fprintf(stderr, "boot chain setup failed\n");
        exit(2);
    }
    return h;
}

/**
 * @brief  When a flight program started at or after @p from_us: its IDF main
 *         task's first line (the brown-out ISR's text and the host's own lines
 *         come at the reset itself, before it). UINT64_MAX if none.
 */
static uint64_t first_fw_line_us(const fwt_world_t *w, uint64_t from_us)
{
    long i = fwt_find_line(w, "main_task: Started on CPU", from_us);
    return (i >= 0) ? w->lines[i].t_us : UINT64_MAX;
}

/** @brief  The reset reason boot @p boot_id recorded (FLOG_EV_BOOT a), -1 if none. */
static int recorded_reason(fwhost_t *h, uint32_t boot_id)
{
    fwt_flog_t f;
    int rec = -1;
    if (fwt_flog_decode(h, &f) == 0) {
        for (size_t i = 0; i < f.n_ev; ++i) {
            if (f.ev[i].code == FLOG_EV_BOOT && f.ev[i].boot_id == boot_id) rec = f.ev[i].a;
        }
    }
    fwt_flog_free(&f);
    return rec;
}

static void case_boot_chain(void)
{
#if !defined(BOOT_CONFIRM_RUN_MS)
    /* A firmware tree older than v1.70 (no boot_confirm.c, no updater layout). */
    printf("T1j_boot_chain [%s]: firmware without the v1.70 image confirmation: no boot chain to test\n",
           FWT_VARIANT);
#else
    fwt_world_t w;
    fwhost_world_t hw;
    fwhost_boot_stats_t bs;
    fwhost_boot_chain_t bc;
    uint32_t st = 0;

    /* ---- the v1.65 table has no updater: nothing to check, say so ---------- */
    {
        fwt_world_init(&w, 2.0);
        fwt_profile_add(&w, 0.0, 0.0);
        hw = fwt_world_bind(&w);
        fwhost_t *h = fwhost_create(&hw);
        bool has = (h != NULL) && fwhost_has_updater(h);
        if (h != NULL) fwhost_destroy(h);
        fwt_world_free(&w);
        if (!has) {
            printf("T1j_boot_chain [%s]: partition table without otadata (v1.65 layout): no boot chain to test\n",
                   FWT_VARIANT);
            return;
        }
    }

    /* ---- Part A: a field unit (VALID) powered on: the updater, then the program ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_VALID, 0u);
        (void)fwhost_get_boot_chain(h, &bc);
        run_to(h, 12.0);
        uint64_t t_fw = first_fw_line_us(&w, 0u);
        /* Code costs zero virtual time, so the first line comes at the hand-over or within one tick of it. */
        fwt_check(t_fw != UINT64_MAX && t_fw >= bc.poweron_us && t_fw - bc.poweron_us <= 20000u,
                  "A: power-on: the program's first line at the updater's hand-over",
                  "first line %.6f s, hand-over %.6f s", (double)t_fw / 1e6, (double)bc.poweron_us / 1e6);
        fwt_check(fwt_find_line(&w, "reset reason 1 (this program saw 3)", 0u) >= 0,
                  "A: the program sees its software restart and reports the power-on",
                  "boot banner line %s", fwt_find_line(&w, "reset reason ", 0u) >= 0 ? "differs" : "missing");
        int rec = recorded_reason(h, 1u);
        fwt_check(rec == RR_POWERON && w.n_resets == 1u && w.resets[0].reason == RR_POWERON,
                  "A: recorder BOOT event holds the power-on", "recorded %d, host %d", rec,
                  w.n_resets ? w.resets[0].reason : -1);
        fwhost_boot_stats(h, &bs);
        fwt_check(bs.updater_runs == 1u && bs.selects == 0u && bs.confirms == 0u && bs.otadata_writes == 0u &&
                  bs.ota_state == OTA_VALID, "A: a confirmed image writes nothing",
                  "updater runs %u, selects %u, confirms %u, otadata writes %u, state %u", bs.updater_runs,
                  bs.selects, bs.confirms, bs.otadata_writes, bs.ota_state);
        /* A brown-out (the detector's software system reset) is not a power-on: straight into ota_0. */
        uint64_t t_bo = fwhost_now_us(h);
        fwhost_inject_reset(h, FWHOST_RESET_BROWNOUT);
        run_to(h, 24.0);   /* 12 s: the recorder has written boot 2 by then */
        fwhost_boot_stats(h, &bs);
        uint64_t t_fw2 = first_fw_line_us(&w, t_bo);
        fwt_check(bs.updater_runs == 1u && bs.direct_boots == 1u && t_fw2 != UINT64_MAX && t_fw2 - t_bo < 100000u &&
                  recorded_reason(h, 2u) == RR_BROWNOUT, "A: brown-out boots the confirmed image directly",
                  "updater runs %u, direct %u, program after %.3f s, recorded %d", bs.updater_runs,
                  bs.direct_boots, t_fw2 == UINT64_MAX ? -1.0 : (double)(t_fw2 - t_bo) / 1e6,
                  recorded_reason(h, 2u));
        finish(h, "T1j_A_field_unit");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part B: first flight after an install (NEW): PENDING, then confirmed once ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_NEW, 0u);
        run_to(h, 6.0);
        (void)fwhost_ota_get_state(h, &st);
        fwt_check(st == OTA_PENDING, "B: the bootloader starts the new image PENDING_VERIFY", "state %u", st);
        run_to(h, 40.0);
        long i_ok = fwt_find_line(&w, "bconf: image confirmed", 0u);
        double t_ok = (i_ok >= 0) ? (double)w.lines[i_ok].t_us / 1e6 : -1.0;
        fwhost_boot_stats(h, &bs);
        fwt_check(i_ok >= 0 && t_ok >= 1.1 + BOOT_CONFIRM_RUN_MS / 1000.0 && t_ok < 1.1 + BOOT_CONFIRM_RUN_MS / 1000.0 + 6.0,
                  "B: confirmed once the three tasks ran BOOT_CONFIRM_RUN_MS", "confirmed at %.3f s", t_ok);
        fwt_check(bs.confirms == 1u && bs.ota_state == OTA_VALID && bs.selects == 1u && bs.updater_runs == 1u,
                  "B: one confirm write, VALID", "confirms %u, state %u, selects %u, updater runs %u", bs.confirms,
                  bs.ota_state, bs.selects, bs.updater_runs);
        finish(h, "T1j_B_fresh_install");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part C: a brown-out before the confirm: rolled back, re-selected at once ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_NEW, 0u);
        run_to(h, 6.0);
        uint64_t t_bo = fwhost_now_us(h);
        fwhost_inject_reset(h, FWHOST_RESET_BROWNOUT);
        run_to(h, 8.0);
        fwhost_boot_stats(h, &bs);
        uint64_t t_fw = first_fw_line_us(&w, t_bo);
        fwt_check(bs.aborted_marks == 1u && bs.updater_runs == 2u && bs.selects == 2u && t_fw != UINT64_MAX &&
                  t_fw - t_bo <= bc.select_us + 1000u, "C: PENDING image after a brown-out: ABORTED, updater, again at once",
                  "aborted %u, updater runs %u, selects %u, program after %.3f s", bs.aborted_marks, bs.updater_runs,
                  bs.selects, t_fw == UINT64_MAX ? -1.0 : (double)(t_fw - t_bo) / 1e6);
        run_to(h, 45.0);
        int rec = recorded_reason(h, 2u);
        fwhost_boot_stats(h, &bs);
        fwt_check(rec == RR_BROWNOUT, "C: the recorder holds the brown-out, carried through the updater",
                  "recorded %d", rec);
        fwt_check(bs.confirms == 1u && bs.ota_state == OTA_VALID, "C: confirmed after the restart",
                  "confirms %u, state %u", bs.confirms, bs.ota_state);
        finish(h, "T1j_C_brownout_before_confirm");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part D: a panic before the confirm: the updater looks for a drive first ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_NEW, 0u);
        run_to(h, 6.0);
        uint64_t t_p = fwhost_now_us(h);
        fwhost_inject_reset(h, FWHOST_RESET_PANIC);
        run_to(h, 30.0);
        uint64_t t_fw = first_fw_line_us(&w, t_p);
        int rec = recorded_reason(h, 2u);
        uint64_t want = bc.crash_look_us + bc.select_us;
        fwt_check(t_fw != UINT64_MAX && t_fw - t_p >= want && t_fw - t_p - want <= 20000u && rec == RR_PANIC,
                  "D: panic before confirm: the updater's look, then the program; recorder holds the panic",
                  "program after %.3f s (want %.3f), recorded %d", t_fw == UINT64_MAX ? -1.0 : (double)(t_fw - t_p) / 1e6,
                  (double)want / 1e6, rec);
        finish(h, "T1j_D_panic_before_confirm");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part E: the first two otadata writes fail: retried, then confirmed ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_NEW, 2u);
        run_to(h, 50.0);
        size_t n_fail = fwt_count_lines(&w, "bconf: image confirm FAILED", 0u, UINT64_MAX);
        long i_f = fwt_find_line(&w, "bconf: image confirm FAILED", 0u);
        long i_ok = fwt_find_line(&w, "bconf: image confirmed", 0u);
        double gap = (i_f >= 0 && i_ok >= 0) ? (double)(w.lines[i_ok].t_us - w.lines[i_f].t_us) / 1e6 : -1.0;
        fwhost_boot_stats(h, &bs);
        fwt_check(n_fail == 2u && i_ok >= 0 && gap >= 2.0 * BOOT_CONFIRM_RETRY_MS / 1000.0 - 0.001 &&
                  bs.confirms == 1u && bs.ota_state == OTA_VALID,
                  "E: two failed writes, retried after BOOT_CONFIRM_RETRY_MS, then VALID",
                  "%zu failures, first failure to confirm %.3f s, confirms %u, state %u", n_fail, gap, bs.confirms,
                  bs.ota_state);
        finish(h, "T1j_E_write_failure");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part F: a restart the program asks for confirms first (bench reboot) ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_NEW, 0u);
        run_to(h, 3.0);
        w.usj_host = true;                    /* a bench attached: the next boot runs the sim stream */
        fwhost_inject_reset(h, FWHOST_RESET_SW);
        bool att = bench_attach(h, &w);
        bool up  = run_until_line(h, &w, "app: running", 10.0);
        (void)fwhost_ota_get_state(h, &st);
        uint32_t st_before = st;
        int rc = bench_send(h, OP_REBOOT);
        bool rst = (rc == 0) && run_until_line(h, &w, "chip reset: software", 3.0);
        run_to(h, (double)fwhost_now_us(h) / 1e6 + 3.0);
        fwhost_boot_stats(h, &bs);
        fwt_check(att && up && st_before == OTA_PENDING && rst && bs.confirms == 1u && bs.ota_state == OTA_VALID,
                  "F: bench reboot of a PENDING image confirms it before esp_restart",
                  "attach %d, running %d, state before %u, reset %d, confirms %u, state %u", att, up, st_before, rst,
                  bs.confirms, bs.ota_state);
        finish(h, "T1j_F_restart_confirms");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }

    /* ---- Part G: a full power loss: nothing runs, then a power-on through the updater ---- */
    {
        fwhost_t *h = chain_host_up(&w, &hw, OTA_VALID, 0u);
        run_to(h, 5.0);
        uint64_t veto0 = fwt_sleep_veto_us(h, "power:");
        int off = fwhost_power_off(h);
        bool refused = fwhost_inject_reset(h, FWHOST_RESET_BROWNOUT) != 0;
        run_to(h, 8.0);
        /* Any line the firmware wrote while it had no power (host lines aside). */
        uint64_t t_any = UINT64_MAX;
        for (size_t i = 0; i < w.n_lines && t_any == UINT64_MAX; ++i) {
            if (w.lines[i].t_us > 5000000u && w.lines[i].t_us < 8000000u &&
                strstr(fwt_line_text(&w, i), "[fwhost]") == NULL) {
                t_any = w.lines[i].t_us;
            }
        }
        bool dark = t_any == UINT64_MAX;
        uint64_t veto = fwt_sleep_veto_us(h, "power:") - veto0;
        fwt_check(off == 0 && fwhost_powered_off(h) && refused && dark && veto >= 2900000u,
                  "G: power off: no program, no reset, the idle time charged to the loss",
                  "off %d, refused reset %d, first line %.3f s, power veto %.3f s", off, refused,
                  t_any == UINT64_MAX ? -1.0 : (double)t_any / 1e6, (double)veto / 1e6);
        fwhost_power_on(h);
        run_to(h, 20.0);
        uint64_t t_fw = first_fw_line_us(&w, 8000000u);
        int rec = recorded_reason(h, 2u);
        fwhost_boot_stats(h, &bs);
        fwt_check(!fwhost_powered_off(h) && t_fw != UINT64_MAX && t_fw >= 8000000u + bc.poweron_us &&
                  t_fw - (8000000u + bc.poweron_us) <= 20000u && rec == RR_POWERON &&
                  bs.updater_runs == 2u, "G: power back: updater, then the program; recorder holds the power-on",
                  "program at %.3f s, recorded %d, updater runs %u", t_fw == UINT64_MAX ? -1.0 : (double)t_fw / 1e6,
                  rec, bs.updater_runs);
        fwhost_counters_t c;
        fwhost_get_counters(h, &c);
        fwt_check(c.wdt_trips == 0u && c.panics == 0u, "G: no WDT trip or panic", "wdt %u, panics %u",
                  c.wdt_trips, c.panics);
        finish(h, "T1j_G_power_loss");
        fwhost_destroy(h);
        fwt_world_free(&w);
    }
#endif /* BOOT_CONFIRM_RUN_MS */
}

/* ==========================================================================
 *  T1.f  determinism
 * ========================================================================== */

static void case_determinism(void)
{
    uint64_t a = approach_run(false, "T1f_run1");
    double wall_a = fwt_wall_s() - s_wall0;
    uint64_t b = approach_run(false, "T1f_run2");
    fwt_check(a == b && a != 0u, "same inputs, same trace hash", "run 1 %016llx, run 2 %016llx",
              (unsigned long long)a, (unsigned long long)b);
    double t_end = 0.0;
    {
        fwt_world_t w;
        fwt_world_init(&w, 1.0);
        (void)approach_profile(&w);
        t_end = w.prof[w.n_prof - 1u].t_s;
        fwt_world_free(&w);
    }
    printf("T1f_determinism [%s]: virtual 2 x %.3f s, wall %.3f s (first run %.3f s), %d failure(s)\n",
           FWT_VARIANT, t_end, fwt_wall_s() - s_wall0, wall_a, fwt_failures());
}

/* ==========================================================================
 *  main
 * ========================================================================== */

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) {
        fprintf(stderr, "usage: %s T1a|T1b|T1c|T1d|T1e|T1f|T1g|T1i|T1j|T1h<fpm>[f]\n", argv[0]);
        return 2;
    }
    s_wall0 = fwt_wall_s();
    printf("== %s [%s] ==\n", argv[1], FWT_VARIANT);
    if      (strcmp(argv[1], "T1a") == 0) case_parked();
    else if (strcmp(argv[1], "T1b") == 0) case_approach();
    else if (strcmp(argv[1], "T1c") == 0) case_dead_sensor();
    else if (strcmp(argv[1], "T1d") == 0) case_restart_in_flight();
    else if (strcmp(argv[1], "T1e") == 0) case_reset_kinds();
    else if (strcmp(argv[1], "T1f") == 0) case_determinism();
    else if (strcmp(argv[1], "T1g") == 0) case_frame_error();
    else if (strcmp(argv[1], "T1i") == 0) case_blind_approach();
    else if (strcmp(argv[1], "T1j") == 0) case_boot_chain();
    else if (strncmp(argv[1], "T1h", 3) == 0) {
        /* T1h<fpm>[f]: the ladder at <fpm> ft/min, 'f' with a flare. */
        char *end = NULL;
        long fpm = strtol(argv[1] + 3, &end, 10);
        if (end == argv[1] + 3 || fpm < 100 || fpm > 10000 ||
            !(end[0] == '\0' || (end[0] == 'f' && end[1] == '\0'))) {
            fprintf(stderr, "bad rate case %s (T1h<fpm>[f])\n", argv[1]);
            return 2;
        }
        case_rate((int)fpm, end[0] == 'f');
    }
    else {
        fprintf(stderr, "unknown case %s\n", argv[1]);
        return 2;
    }
    return (fwt_failures() == 0) ? 0 : 1;
}
