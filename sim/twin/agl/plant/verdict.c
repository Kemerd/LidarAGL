/**
 * @file verdict.c
 * @brief The run judged: every word against the true height, the owed rungs, the tone, the alert, the recorder.
 *
 * Windows (T1's derivation, sim/twin/plant/fwhost/tests/fwt_cases.c judge_rungs, with the firmware's own numbers):
 *   at sink v (ft/s) a rung r is on time when the word starts while the true height h is in
 *       [ r - v.T_late - v.0.001 ,  r + L + v / rate + 0.0328 + v.0.001 ]
 *   L      = min(v.CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT)                      the firmware's lead (config.h)
 *   T_late = 2.POLL_MS_ARMED + logic tick + one I2S buffer                   latest start after the crossing
 *   v/rate one reading of descent, 0.0328 ft one cm of quantisation, v.0.001 one ms of time resolution.
 *   A rung crossed while the sensor was not giving clean returns (re-entry from blindness, the ragged edge of
 *   the reach) may also be spoken late by the owner's late-rung window (config.h CALLOUT_LATE_TOL_*): it is on
 *   time when the word starts no more than that far below the rung.
 *
 * D-069 (low rungs win): a rung that would make a lower rung late is skipped; every spoken rung is on time; "ten" is
 * always on time. An owed rung that is not heard is a miss UNLESS the voice could not have started it on time (a word
 * already playing when its window opened held the voice past the rung's latest start), or starting it as soon as the
 * voice was free would have made the next lower rung late. A callout never interrupts another, so only a word that
 * began BEFORE the window holds the voice; a higher rung begun inside the window is the one D-069 says to skip, and
 * excuses nothing. Deadlines are the earlier of the true one and the one a constant sink from the window's opening
 * predicts: the box decides then, and cannot see a round-out coming. A word decided at the window's opening reaches
 * the DAC no sooner than the box's own decide-to-DAC latency, measured on the same run from its console ("callout N
 * ft" lines) and the words heard, smallest value seen.
 *
 * D-082 (Q-062): "late" for the next lower rung is the firmware's own rule, the owner's late-rung tolerance
 * (CALLOUT_LATE_TOL_*, 5 ft for the low rungs): the box makes a rung due when its lead-compensated height reaches it
 * and calls the word late once it would start more than that tolerance past due, i.e. heard more than 5 ft below the
 * rung (state_machine.c, voice plan). The rung's own latest start stays the T_late line above.
 */
#include "plant.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/** @brief Outcome of a crossing or a word. */
enum { AGL_OUT_NONE = 0, AGL_OUT_ON_TIME, AGL_OUT_LATE, AGL_OUT_MISSED, AGL_OUT_SKIPPED, AGL_OUT_NOT_OWED };

/** @brief Word classes. */
enum { W_RUNG_ON_TIME = 1, W_RUNG_LATE, W_RUNG_PHANTOM, W_ALERT, W_OTHER, W_UNKNOWN };

const tw_plant_item agl_metric_items[] = {
    { "callouts_heard", "1", "count", "rung words heard" },
    { "rungs_on_time", "1", "count", "rung words heard inside their window" },
    { "rungs_late", "1", "count", "rung words heard after their window (D-069: every spoken rung on time)" },
    { "rungs_phantom", "1", "count", "rung words with no matching downward crossing, or early" },
    { "callouts_on_ground", "1", "count", "words started with the wheels on the surface" },
    { "rungs_owed", "1", "count", "crossings the box had to speak (armed, running, sensor clean)" },
    { "rungs_missed", "1", "count", "owed crossings not heard and not excused by D-069" },
    { "rungs_skipped_d069", "1", "count", "owed crossings not heard because speaking them could not be on time" },
    { "ten_owed", "1", "count", "owed crossings of the lowest rung (ten)" },
    { "ten_not_on_time", "1", "count", "owed tens not heard on time" },
    { "other_words", "1", "count", "words that are neither a rung nor the alert (gear, positive rate, prompts)" },
    { "unidentified_sounds", "1", "count", "voice-stream sounds no firmware clip matches" },
    { "alerts_heard", "1", "count", "sensor-failure chirps heard" },
    { "alerts_expected", "1", "count", "injected sensor outages that need the chirp" },
    { "alerts_missed", "1", "count", "of those, no chirp inside its window" },
    { "alert_delay_max_s", "s", "max", "longest outage-to-chirp time of an expected alert (-1 none heard)" },
    { "alerts_false", "1", "count", "chirps with no outage of at least LOST_SIGNAL_MUTE_MS before them" },
    { "alerts_mistimed", "1", "count", "chirps during or just after an injected outage that start outside its window" },
    { "tone_band_blocks", "1", "count", "10 ms word-free blocks in which the tone is due (armed descent, 2 x FLARE_FADE_FT to TONE_START_FT, clean data, box running for RF_BREAK_S)" },
    { "tone_band_silent", "1", "count", "of those, blocks with the tone below audible" },
    { "tone_parked_audible", "1", "count", "blocks with a tone after FLARE_FADE_OUT_MS on the ground" },
    { "tone_blind_audible", "1", "count", "blocks with a tone after LOST_SIGNAL_MUTE_MS without returns" },
    { "tone_pitch_out", "1", "count", "audible blocks whose fundamental is outside F_AT_TONE_START..F_AT_GROUND" },
    { "boots", "1", "count", "power-ups and resets of the box" },
    { "resets_injected", "1", "count", "brown-outs commanded" },
    { "ready_after_reset_max_s", "s", "max", "longest reset-to-\"running\" time" },
    { "first_callout_after_reset_s", "s", "final", "last reset to the first rung word after it (-1 none)" },
    { "flog_boots", "1", "count", "boots the flight recorder holds a BOOT event for" },
    { "flog_boots_missing", "1", "count", "boots minus recorded boots" },
    { "flog_callouts", "1", "count", "rung callouts the recorder shows started" },
    { "flog_callouts_missing", "1", "count", "rung words heard minus rung callouts recorded (0 when not fewer)" },
    { "detector_mismatch", "1", "count", "heard vs recorded rung sequence differences (-1: recorder incomplete)" },
    { "wdt_trips", "1", "count", "task-watchdog timeouts" },
    { "panics", "1", "count", "panic resets" },
    { "frame_errors_received", "1", "count", "bytes the UART received with a framing error" },
    { "frame_err_events", "1", "count", "UART_FRAME_ERR events the driver posted to the firmware" },
    { "frame_errors_unseen", "1", "count", "framing errors on the line while the firmware got no UART_FRAME_ERR at all" },
    { "light_sleeps", "1", "count", "light-sleep entries" },
    { "time_asleep_s", "s", "final", "time in light sleep" },
    { "uart_unrouted", "1", "count", "line bytes the driver did not take (filler of a silent line included)" },
    { "touchdowns", "1", "count", "landings" },
    { "td_sink_fpm", "ft/min", "final", "sink at the last touchdown" },
    { "garbage_pairs", "1", "count", "garbage distance pairs put on the line" },
    { "i2s_underruns", "1", "count", "I2S buffers played without being refilled" },
    { "log_overflow", "1", "count", "truth or word log entries that did not fit (must be 0 for a valid verdict)" },
    { "decide_to_dac_ms", "ms", "final", "the box's decide-to-DAC latency, smallest measured (console callout line to the word's first DAC sample, voice idle)" },
    { "decide_to_dac_n", "1", "count", "words that latency was measured on (0: not measured, the skip test adds none)" },
    /* v1.70 (USB-drive updater, D-089): the boot chain in front of the flight program and the full power loss. */
    { "power_cuts", "1", "count", "full power losses of the box (fault.power_cut_at_ft)" },
    { "updater_runs", "1", "count", "boots that went through the updater before the flight program (-1: this image has no updater)" },
    { "updater_s", "s", "final", "total time spent in the updater (-1: no updater)" },
    { "ota_confirms", "1", "count", "otadata confirm writes the flight program made (-1: no updater)" },
    { "ota_state_end", "code", "final", "ota_0's otadata state at the end: 0 NEW, 1 PENDING_VERIFY, 2 VALID, 3 INVALID, 4 ABORTED, 254 no entry, 255 UNDEFINED (-1: no updater)" },
    { "flog_boot_reason_wrong", "1", "count", "recorded BOOT events whose reset reason is not the reset that started that boot (-1: the recorder does not hold every boot)" },
};
const int agl_metric_count = (int)(sizeof agl_metric_items / sizeof agl_metric_items[0]);

/** @brief Metric index by name (the table above is the one source of the order). */
static int mi(const char *name)
{
    for (int i = 0; i < agl_metric_count; ++i) {
        if (strcmp(agl_metric_items[i].name, name) == 0) {
            return i;
        }
    }
    return 63;
}
#define SETM(pl, name, val) ((pl)->metric_v[mi(name)] = (double)(val))

/** @brief Little-endian int32 from bytes. */
static int32_t le32(const uint8_t *b)
{
    return (int32_t)((uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24));
}

/** @brief Rung index of a clip id, -1 when it is not a rung. */
static int rung_of_clip(const agl_fw_consts_t *k, int id)
{
    for (int r = 0; r < k->n_rungs; ++r) {
        if (k->rung_clip[r] == id) {
            return r;
        }
    }
    return -1;
}

/** @brief The firmware's callout lead at sink v (config.h CALLOUT_LEAD_S, capped at CALLOUT_LEAD_MAX_FT), ft. */
static double lead_ft(const tw_plant *pl, double v)
{
    return fmin(v * pl->k->callout_lead_s, pl->k->callout_lead_max_ft);
}

/** @brief Upper edge of rung r's window at sink v, ft. */
static double win_hi(const tw_plant *pl, double r, double v)
{
    return r + lead_ft(pl, v) + v / pl->wire.rate_hz + 0.0328 + v * 0.001;
}

/** @brief Lower edge of rung r's window at sink v, ft. */
static double win_lo(const tw_plant *pl, double r, double v)
{
    return r - v * pl->t_late_s - v * 0.001;
}

/** @brief The owner's late-rung tolerance for rung r (config.h CALLOUT_LATE_TOL_*). */
static double late_tol(const tw_plant *pl, double r)
{
    return (r >= pl->k->late_tol_split_ft) ? pl->k->late_tol_hi_ft : pl->k->late_tol_lo_ft;
}

/* ---- the recorder ------------------------------------------------------------------------------------------------ */

typedef struct {
    int n_boot_ids;
    uint32_t boot_ids[AGL_MAX_BOOTS * 2];
    int32_t  boot_reason[AGL_MAX_BOOTS * 2];  /**< FLOG_EV_BOOT a (the reset reason recorded), per boot_ids entry */
    int n_started;
    int started_ids[AGL_J_MAX_HEARD];
    int alerts;
} flog_sum_t;

/** @brief Read the recorder image with the firmware's own decoder. */
static void read_flog(const tw_plant *pl, flog_sum_t *s)
{
    memset(s, 0, sizeof *s);
    if (pl->host == NULL || pl->fw == NULL) {
        return;
    }
    size_t n = pl->fw->flightlog_size(pl->host);
    uint8_t *img = n ? (uint8_t *)malloc(n) : NULL;
    if (img == NULL) {
        return;
    }
    n = pl->fw->flightlog_export(pl->host, img, n);
    const size_t SEC = 4096;
    size_t n_sec = n / SEC;
    /* Sectors in their recorded order (header seq). */
    uint32_t *seq = (uint32_t *)malloc((n_sec + 1) * sizeof(uint32_t));
    size_t   *idx = (size_t *)malloc((n_sec + 1) * sizeof(size_t));
    size_t    m = 0;
    for (size_t i = 0; seq && idx && i < n_sec; ++i) {
        const uint8_t *h = img + i * SEC;
        if (pl->fw->flog_hdr_valid(h)) {
            seq[m] = (uint32_t)le32(h + 4);
            idx[m] = i;
            m++;
        }
    }
    for (size_t a = 1; seq && idx && a < m; ++a) {
        for (size_t b = a; b > 0 && seq[b - 1] > seq[b]; --b) {
            uint32_t ts = seq[b]; seq[b] = seq[b - 1]; seq[b - 1] = ts;
            size_t ti = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = ti;
        }
    }
    for (size_t q = 0; seq && idx && q < m; ++q) {
        const uint8_t *base = img + idx[q] * SEC;
        size_t off = 16;
        while (off < SEC) {
            uint8_t type = 0;
            uint32_t t_ms = 0;
            const uint8_t *payload = NULL;
            size_t len = 0;
            int r = pl->fw->flog_decode(base + off, SEC - off, &type, &t_ms, &payload, &len);
            if (r <= 0) {
                break;
            }
            off += (size_t)r;
            if (type != 4 || payload == NULL || len < 9) {
                continue;                         /* FLOG_REC_EVENT only */
            }
            int code = payload[0];
            int32_t a = le32(payload + 1), b = le32(payload + 5);
            if (code == 1) {                      /* FLOG_EV_BOOT: b = boot_id */
                int seen = 0;
                for (int i = 0; i < s->n_boot_ids; ++i) {
                    seen |= s->boot_ids[i] == (uint32_t)b;
                }
                if (!seen && s->n_boot_ids < AGL_MAX_BOOTS * 2) {
                    s->boot_reason[s->n_boot_ids] = a;    /* a = the reset reason the boot recorded */
                    s->boot_ids[s->n_boot_ids++] = (uint32_t)b;
                }
            } else if (code == 2 && b == 1 && rung_of_clip(pl->k, a) >= 0) {
                if (s->n_started < AGL_J_MAX_HEARD) {   /* FLOG_EV_CALLOUT_DEQUEUED, started */
                    s->started_ids[s->n_started++] = a;
                }
            } else if (code == 7) {               /* FLOG_EV_ALERT_START */
                s->alerts++;
            }
        }
    }
    free(seq);
    free(idx);
    free(img);
}

/* ---- the summary beside the trace -------------------------------------------------------------------------------- */

static const char *word_class_name(int c)
{
    switch (c) {
    case W_RUNG_ON_TIME: return "on_time";
    case W_RUNG_LATE: return "late";
    case W_RUNG_PHANTOM: return "phantom";
    case W_ALERT: return "alert";
    case W_OTHER: return "other";
    default: return "unidentified";
    }
}

static const char *out_name(int o)
{
    switch (o) {
    case AGL_OUT_ON_TIME: return "on_time";
    case AGL_OUT_LATE: return "late";
    case AGL_OUT_MISSED: return "missed";
    case AGL_OUT_SKIPPED: return "skipped_d069";
    case AGL_OUT_NOT_OWED: return "not_owed";
    default: return "none";
    }
}

/* ===================================================================================================================== */

void agl_verdict(tw_plant *pl)
{
    if (pl == NULL || pl->k == NULL) {
        return;
    }
    const agl_fw_consts_t *k = pl->k;
    agl_judge_t *j = &pl->judge;
    memset(pl->metric_v, 0, sizeof pl->metric_v);

    /* ---- every word up to the end of the run ---------------------------------------------------------------------- */
    agl_judge_advance_to(j, (int64_t)llround(pl->t * j->fs));
    agl_judge_flush(j);
    double fs = j->fs;

    int cls[AGL_J_MAX_HEARD];
    double h_on[AGL_J_MAX_HEARD], v_on[AGL_J_MAX_HEARD];
    for (int i = 0; i < pl->n_cross; ++i) {
        pl->cross[i].matched = 0;
        pl->cross[i].heard_idx = -1;
        pl->cross[i].outcome = AGL_OUT_NONE;
    }

    int heard_rungs = 0, on_time = 0, late = 0, phantom = 0, on_ground = 0, other = 0, unknown = 0, alerts = 0;
    for (int w = 0; w < j->n_heard; ++w) {
        const agl_heard_t *hw = &j->heard[w];
        double t_o = (double)hw->s_start / fs;
        h_on[w] = agl_h_at(pl, t_o);
        double sink = -agl_v_at(pl, t_o);
        if (sink < 0.0) sink = 0.0;
        v_on[w] = sink;
        if (hw->tpl < 0) {
            cls[w] = W_UNKNOWN;
            unknown++;
            continue;
        }
        int id = hw->id;
        if (id == AGL_FW_CLIP_CHIRP) {
            cls[w] = W_ALERT;
            alerts++;
            continue;
        }
        int r = rung_of_clip(k, id);
        if (r < 0) {
            cls[w] = W_OTHER;
            other++;
            continue;
        }
        heard_rungs++;
        double R = k->rungs_ft[r];
        /* On the surface no number is right. */
        if (h_on[w] <= 0.0) {
            on_ground++;
        }
        /* Early (the aircraft is still above the window): a phantom, whatever follows. */
        if (h_on[w] > win_hi(pl, R, sink)) {
            cls[w] = W_RUNG_PHANTOM;
            phantom++;
            continue;
        }
        /* Match the crossing this word announces: the next one when the word leads it, else the last one before. */
        int c_best = -1;
        if (h_on[w] >= R) {
            for (int c = 0; c < pl->n_cross; ++c) {
                if (pl->cross[c].rung == r && !pl->cross[c].matched && pl->cross[c].t >= t_o) {
                    c_best = c;
                    break;
                }
            }
        } else {
            for (int c = 0; c < pl->n_cross; ++c) {
                if (pl->cross[c].rung == r && !pl->cross[c].matched && pl->cross[c].t <= t_o) {
                    c_best = c;
                }
            }
        }
        if (c_best < 0) {
            cls[w] = W_RUNG_PHANTOM;
            phantom++;
            continue;
        }
        agl_cross_t *cr = &pl->cross[c_best];
        cr->matched = 1;
        cr->heard_idx = w;
        /* The owner's late-rung window (config.h CALLOUT_LATE_TOL_*) covers a rung the box could not see as it was
         * crossed: the sensor was not giving clean returns, or the box was (re)starting. The tolerance is the box's
         * decision; the word is then heard up to T_late later, as for every other window. */
        int ok = h_on[w] >= win_lo(pl, R, sink) ||
                 ((!cr->live || !cr->ready) && h_on[w] >= R - late_tol(pl, R) - sink * pl->t_late_s - sink * 0.001);
        if (ok) {
            cls[w] = W_RUNG_ON_TIME;
            on_time++;
            cr->outcome = AGL_OUT_ON_TIME;
        } else {
            cls[w] = W_RUNG_LATE;
            late++;
            cr->outcome = AGL_OUT_LATE;
        }
    }

    /* ---- the box's decide-to-DAC latency, measured on this run ------------------------------------------------------
     *
     * The box decides a rung on a logic tick and queues the word (app_main.c logs "callout N ft" right after
     * audio_request_callout); the audio task then starts the clip and the I2S DMA carries it to the DAC. A word the
     * box decides cannot reach the DAC before that pipeline has run, so the skip test below must not assume it could.
     * The figure is taken from the box's own output, never assumed: for every fired-callout line where the voice was
     * idle and no other decision followed before the word started, the time from the line to the word's first DAC
     * sample. The smallest such time is used: it is the fastest the box ever was, so it excuses the least.          */
    pl->dac_lat_s = -1.0;
    pl->dac_lat_max_s = -1.0;
    pl->dac_lat_n = 0;
    for (int i = 0; i < pl->n_fire; ++i) {
        double tf = pl->fire_t[i];
        /* the rung and its clip */
        int r = -1;
        for (int q = 0; q < k->n_rungs; ++q) {
            if (fabs(k->rungs_ft[q] - (double)pl->fire_ft[i]) < 0.5) {
                r = q;
                break;
            }
        }
        if (r < 0) {
            continue;
        }
        /* the first word that starts at or after the decision, and whether the voice was idle when it was made */
        int w_next = -1, busy = 0;
        for (int w = 0; w < j->n_heard; ++w) {
            double s0 = (double)j->heard[w].s_start / fs, s1 = (double)j->heard[w].s_end / fs;
            if (s0 < tf && s1 > tf) {
                busy = 1;
            }
            if (s0 >= tf && (w_next < 0 || j->heard[w].s_start < j->heard[w_next].s_start)) {
                w_next = w;
            }
        }
        if (busy || w_next < 0 || j->heard[w_next].id != k->rung_clip[r]) {
            continue;
        }
        double s0 = (double)j->heard[w_next].s_start / fs;
        /* a later decision before that start makes the pairing ambiguous: not measured on this one */
        if (i + 1 < pl->n_fire && pl->fire_t[i + 1] < s0) {
            continue;
        }
        double lat = s0 - tf;
        if (pl->dac_lat_n == 0 || lat < pl->dac_lat_s) {
            pl->dac_lat_s = lat;
        }
        if (pl->dac_lat_n == 0 || lat > pl->dac_lat_max_s) {
            pl->dac_lat_max_s = lat;
        }
        pl->dac_lat_n++;
    }
    /* Not measured (no word ever started on an idle voice): the skip test adds nothing, as before. */
    double lat_skip = pl->dac_lat_n > 0 ? pl->dac_lat_s : 0.0;

    /* ---- owed crossings not heard: a miss, or a D-069 skip ------------------------------------------------------- */
    int owed = 0, missed = 0, skipped = 0, ten_owed = 0, ten_bad = 0;
    int r_ten = k->n_rungs - 1;                       /* the lowest rung */
    for (int c = 0; c < pl->n_cross; ++c) {
        agl_cross_t *cr = &pl->cross[c];
        if (!cr->owed) {
            if (cr->outcome == AGL_OUT_NONE) {
                cr->outcome = AGL_OUT_NOT_OWED;
            }
            continue;
        }
        owed++;
        if (!cr->matched) {
            double R = k->rungs_ft[cr->rung];
            double v = cr->sink_fps > 0.05 ? cr->sink_fps : 0.05;
            double t_first = cr->t - (win_hi(pl, R, v) - R) / v;    /* earliest on-time start */
            double t_last  = cr->t + pl->t_late_s + 0.001;           /* latest on-time start   */
            /*
             * A callout never interrupts another (audio.c: a clip starts only while the voice is idle), so a word
             * already playing when this rung's window opened holds the voice until it ends: that time is lost to
             * this rung whatever the firmware decides. A word of a HIGHER rung that started inside the window is
             * different: D-069 says that word should have been skipped for this lower one, so it excuses nothing.
             */
            /* Decided at t_first, the word reaches the DAC one measured pipeline later at the earliest. */
            double free_at = t_first + lat_skip;
            for (int w = 0; w < j->n_heard; ++w) {
                double s0 = (double)j->heard[w].s_start / fs, s1 = (double)j->heard[w].s_end / fs;
                if (s0 < t_first && s1 > free_at) {
                    free_at = s1;
                }
            }
            /* The next lower rung this descent owes, if any: starting this word must not make that one late. */
            int c_low = -1;
            for (int c2 = c + 1; c2 < pl->n_cross; ++c2) {
                if (pl->cross[c2].rung > cr->rung && pl->cross[c2].owed) {
                    c_low = c2;
                    break;
                }
                if (pl->cross[c2].rung <= cr->rung) {
                    break;                                   /* a climb and a new descent: not this approach */
                }
            }
            int tpl = agl_judge_tpl_of(j, k->rung_clip[cr->rung]);
            double dur = tpl >= 0 ? (double)j->tpl[tpl].len / fs : 0.0;
            /*
             * The box decides when this rung's window opens, and it cannot know how the descent will change after
             * that (a round-out slows it, a push-over speeds it). So a deadline counts as the EARLIER of the true one
             * and the one a constant sink from that moment predicts: a skip is excused when either says it was needed.
             */
            double v0 = -agl_v_at(pl, t_first);
            if (v0 < 0.05) v0 = 0.05;
            double h0 = agl_h_at(pl, t_first);
            double t_last_pred = t_first + fmax(0.0, h0 - R) / v0 + pl->t_late_s + 0.001;
            double t_last_eff = fmin(t_last, t_last_pred);
            /*
             * D-082: the next lower rung's deadline is the firmware's own (state_machine.c voice plan). That rung is
             * due when the true height less the lead L reaches it, and its word is late once it starts more than
             * tol / v past due (tol = CALLOUT_LATE_TOL_*). The box's "start" is its decision; the word's first DAC
             * sample comes one measured decide-to-DAC latency later, so the DAC-side deadline is
             *     due + tol / v + latency.
             * As for the rung's own deadline, it is taken on the true descent (from the lower crossing, at the sink
             * there) and on a constant sink from this window's opening, and the earlier governs. A due time already
             * past at the window's opening counts from the opening, as the firmware's plan clamps it to "now".
             * With the latency unmeasured (0), a word started on an idle voice still compares like with like: the
             * same latency would delay its start, so it cancels.
             */
            double t_last_lower = -1.0;
            if (c_low >= 0) {
                const agl_cross_t *cl = &pl->cross[c_low];
                double Rl  = k->rungs_ft[cl->rung];
                double tol = late_tol(pl, Rl);
                double vl  = cl->sink_fps > 0.05 ? cl->sink_fps : 0.05;
                double due_true = fmax(t_first, cl->t - lead_ft(pl, vl) / vl);
                double due_pred = t_first + fmax(0.0, h0 - lead_ft(pl, v0) - Rl) / v0;
                double tl_true  = due_true + tol / vl + lat_skip;
                double tl_pred  = due_pred + tol / v0 + lat_skip;
                t_last_lower = fmin(tl_true, tl_pred);
            }
            /* Excused when the word could not start on time, or, started as early as the voice allowed, it would make
             * the next lower rung late. The earliest start is the best one for the lower rung, so one test decides. */
            int excused = free_at > t_last_eff || (t_last_lower >= 0.0 && free_at + dur > t_last_lower);
            /* The figures that decided it go into the record, so a miss can be checked by hand. */
            cr->ex_t_first = t_first;
            cr->ex_free_at = free_at;
            cr->ex_t_last  = t_last_eff;
            cr->ex_t_low   = t_last_lower;
            cr->ex_dur     = dur;
            if (excused) {
                skipped++;
                cr->outcome = AGL_OUT_SKIPPED;
            } else {
                missed++;
                cr->outcome = AGL_OUT_MISSED;
            }
        }
        if (cr->rung == r_ten) {
            ten_owed++;
            if (cr->outcome != AGL_OUT_ON_TIME) {
                ten_bad++;
            }
        }
    }

    /* ---- the alert ------------------------------------------------------------------------------------------------ */
    double mute = k->lost_signal_mute_ms / 1000.0, frame = 1.0 / pl->wire.rate_hz;
    int a_exp = 0, a_miss = 0, a_false = 0;
    double a_delay = -1.0;
    for (int d = 0; d < pl->n_dark; ++d) {
        const agl_dark_t *dk = &pl->dark[d];
        double t1 = dk->t1 >= 0.0 ? dk->t1 : pl->t;
        if (!dk->injected_start || !dk->ready || dk->tone_due || t1 - dk->t0 < mute + pl->alert_slack_s) {
            continue;
        }
        a_exp++;
        int found = 0;
        for (int w = 0; w < j->n_heard; ++w) {
            if (cls[w] != W_ALERT) continue;
            double t_o = (double)j->heard[w].s_start / fs;
            if (t_o >= dk->t0 + mute - frame && t_o <= dk->t0 + mute + pl->alert_slack_s) {
                found = 1;
                if (t_o - dk->t0 > a_delay) a_delay = t_o - dk->t0;
                break;
            }
        }
        if (!found) {
            a_miss++;
        }
    }
    /* A chirp that belongs to an injected outage (it starts while it lasts or within the slack after it) must start
     * inside that outage's window, whether or not the outage was long enough to require it. */
    int a_mistimed = 0;
    for (int w = 0; w < j->n_heard; ++w) {
        if (cls[w] != W_ALERT) continue;
        double t_o = (double)j->heard[w].s_start / fs;
        for (int d = 0; d < pl->n_dark; ++d) {
            const agl_dark_t *dk = &pl->dark[d];
            double t1 = dk->t1 >= 0.0 ? dk->t1 : pl->t;
            if (!dk->injected_start || t_o < dk->t0 || t_o > t1 + pl->alert_slack_s) continue;
            if (t_o < dk->t0 + mute - frame || t_o > dk->t0 + mute + pl->alert_slack_s) a_mistimed++;
            break;
        }
    }
    for (int w = 0; w < j->n_heard; ++w) {
        if (cls[w] != W_ALERT) continue;
        double t_o = (double)j->heard[w].s_start / fs;
        int justified = 0;
        for (int d = 0; d < pl->n_dark && !justified; ++d) {
            const agl_dark_t *dk = &pl->dark[d];
            double t1 = dk->t1 >= 0.0 ? dk->t1 : pl->t;
            /* An outage at least LOST_SIGNAL_MUTE_MS long that had not ended long before the chirp. */
            justified = dk->t0 + mute - frame <= t_o && t1 - dk->t0 >= mute - frame && t1 + pl->alert_slack_s >= t_o;
        }
        if (!justified) {
            a_false++;
        }
    }

    /* ---- the tone, block by block (blocks with a word in them are skipped) ---------------------------------------- */
    int64_t nb = j->n_blk < pl->steps ? j->n_blk : pl->steps;
    uint8_t *word_blk = (uint8_t *)calloc((size_t)(nb > 0 ? nb : 1), 1);
    for (int w = 0; word_blk && w < j->n_heard; ++w) {
        int64_t b0 = j->heard[w].s_start / AGL_J_BLOCK - 1, b1 = j->heard[w].s_end / AGL_J_BLOCK + 1;
        for (int64_t b = b0 < 0 ? 0 : b0; b <= b1 && b < nb; ++b) {
            word_blk[b] = 1;
        }
    }
    int band_blocks = 0, band_silent = 0, parked_aud = 0, blind_aud = 0, pitch_out = 0;
    /* The first blocks of every kind of tone failure, with their truth, for the run summary (a count says that it
     * failed; these say where). */
    enum { TONE_EV_MAX = 96 };
    struct { double t, h, db, hz; const char *kind; } tev[TONE_EV_MAX];
    int n_tev = 0, n_tev_kind[3] = { 0, 0, 0 };
#define TONE_EV(kind_i, kind_s)                                                                   \
    do {                                                                                          \
        if (n_tev < TONE_EV_MAX && n_tev_kind[kind_i] < TONE_EV_MAX / 3) {                        \
            tev[n_tev].t = t_b; tev[n_tev].h = s->h; tev[n_tev].db = j->blk_db[b];                \
            tev[n_tev].hz = j->blk_hz[b]; tev[n_tev].kind = (kind_s); n_tev++; n_tev_kind[kind_i]++; \
        }                                                                                         \
    } while (0)
    double f_lo = k->f_at_tone_start * (1.0 - pl->pitch_tol), f_hi = k->f_at_ground * (1.0 + pl->pitch_tol);
    for (int64_t b = 0; word_blk && b < nb; ++b) {
        if (j->blk_voice[b] || word_blk[b]) {
            continue;
        }
        const agl_step_t *s = &pl->step_log[b];
        int audible = j->blk_db[b] >= j->tone_audible_dbfs;
        /* Due from TONE_START_FT down (after one T_late below it) to twice FLARE_FADE_FT, where the flare fade
         * may begin; the level there is TONE_FLOOR_DB or more, far over the audible line. */
        double t_b = (double)b * pl->dt;
        if (s->acq_ready && s->armed && s->v < 0.0f && s->live && s->dark_s == 0.0f &&
            s->h >= 2.0 * k->flare_fade_ft && s->h <= k->tone_start_ft &&
            agl_h_at(pl, t_b - pl->t_late_s) <= k->tone_start_ft) {
            band_blocks++;
            if (!audible) { band_silent++; TONE_EV(0, "band_silent"); }
        }
        if (audible && s->ground_s >= k->flare_fade_out_ms / 1000.0 + pl->t_late_s) { parked_aud++; TONE_EV(1, "parked_audible"); }
        if (audible && s->dark_s >= mute + pl->t_late_s) { blind_aud++; TONE_EV(1, "blind_audible"); }
        /* The pitch looks back 30 ms: it is judged only when all of that window was audible tone. */
        int window_audible = b >= 2 && j->blk_db[b - 1] >= j->tone_audible_dbfs && j->blk_db[b - 2] >= j->tone_audible_dbfs &&
                             !j->blk_voice[b - 1] && !j->blk_voice[b - 2];
        if (audible && window_audible && (j->blk_hz[b] <= 0.0f || j->blk_hz[b] < f_lo || j->blk_hz[b] > f_hi)) {
            pitch_out++;
            TONE_EV(2, "pitch_out");
        }
    }
    free(word_blk);
#undef TONE_EV

    /* ---- boots and the recorder --------------------------------------------------------------------------------- */
    double ready_max = 0.0, first_after = -1.0;
    for (int b = 0; b < pl->n_boots; ++b) {
        if (pl->boots[b].t_running >= 0.0 && pl->boots[b].t_running - pl->boots[b].t > ready_max) {
            ready_max = pl->boots[b].t_running - pl->boots[b].t;
        }
    }
    if (pl->n_boots > 0) {
        double t_last_boot = pl->boots[pl->n_boots - 1].t;
        for (int w = 0; w < j->n_heard; ++w) {
            if (j->heard[w].tpl >= 0 && rung_of_clip(k, j->heard[w].id) >= 0 &&
                (double)j->heard[w].s_start / fs >= t_last_boot) {
                first_after = (double)j->heard[w].s_start / fs - t_last_boot;
                break;
            }
        }
    }
    flog_sum_t fl;
    read_flog(pl, &fl);
    int mismatch = -1;
    if (fl.n_boot_ids >= pl->n_boots) {
        /* The recorder holds every boot: its started callouts must be the words heard, in order. */
        int hs[AGL_J_MAX_HEARD], nh = 0;
        for (int w = 0; w < j->n_heard; ++w) {
            if (j->heard[w].tpl >= 0 && rung_of_clip(k, j->heard[w].id) >= 0) hs[nh++] = j->heard[w].id;
        }
        int nmin = nh < fl.n_started ? nh : fl.n_started;
        mismatch = abs(nh - fl.n_started);
        for (int i = 0; i < nmin; ++i) mismatch += hs[i] != fl.started_ids[i];
    }
    fwhost_counters_t cnt;
    memset(&cnt, 0, sizeof cnt);
    if (pl->host) pl->fw->get_counters(pl->host, &cnt);

    /* ---- the metrics ------------------------------------------------------------------------------------------- */
    SETM(pl, "callouts_heard", heard_rungs);
    SETM(pl, "rungs_on_time", on_time);
    SETM(pl, "rungs_late", late);
    SETM(pl, "rungs_phantom", phantom);
    SETM(pl, "callouts_on_ground", on_ground);
    SETM(pl, "rungs_owed", owed);
    SETM(pl, "rungs_missed", missed);
    SETM(pl, "rungs_skipped_d069", skipped);
    SETM(pl, "decide_to_dac_ms", pl->dac_lat_n > 0 ? pl->dac_lat_s * 1000.0 : -1.0);
    SETM(pl, "decide_to_dac_n", pl->dac_lat_n);
    SETM(pl, "ten_owed", ten_owed);
    SETM(pl, "ten_not_on_time", ten_bad);
    SETM(pl, "other_words", other);
    SETM(pl, "unidentified_sounds", unknown);
    SETM(pl, "alerts_heard", alerts);
    SETM(pl, "alerts_expected", a_exp);
    SETM(pl, "alerts_missed", a_miss);
    SETM(pl, "alert_delay_max_s", a_delay);
    SETM(pl, "alerts_false", a_false);
    SETM(pl, "alerts_mistimed", a_mistimed);
    SETM(pl, "tone_band_blocks", band_blocks);
    SETM(pl, "tone_band_silent", band_silent);
    SETM(pl, "tone_parked_audible", parked_aud);
    SETM(pl, "tone_blind_audible", blind_aud);
    SETM(pl, "tone_pitch_out", pitch_out);
    SETM(pl, "boots", pl->n_boots);
    SETM(pl, "resets_injected", pl->resets_injected);
    SETM(pl, "ready_after_reset_max_s", ready_max);
    SETM(pl, "first_callout_after_reset_s", first_after);
    SETM(pl, "flog_boots", fl.n_boot_ids);
    SETM(pl, "flog_boots_missing", pl->n_boots - fl.n_boot_ids > 0 ? pl->n_boots - fl.n_boot_ids : 0);
    SETM(pl, "flog_callouts", fl.n_started);
    SETM(pl, "flog_callouts_missing", heard_rungs - fl.n_started > 0 ? heard_rungs - fl.n_started : 0);
    SETM(pl, "detector_mismatch", mismatch);
    SETM(pl, "wdt_trips", cnt.wdt_trips);
    SETM(pl, "panics", cnt.panics);
    SETM(pl, "frame_errors_received", (double)cnt.uart_rx_frame_errors);
    SETM(pl, "frame_err_events", (double)cnt.uart_frame_err_events);
    /* The receiver's status bit coalesces errors that arrive before the interrupt runs, so events are never more than
     * errors; what matters is that a line with framing errors is not invisible to the read path. */
    SETM(pl, "frame_errors_unseen", cnt.uart_frame_err_events == 0 ? (double)cnt.uart_rx_frame_errors : 0.0);
    SETM(pl, "light_sleeps", (double)cnt.light_sleeps);
    SETM(pl, "time_asleep_s", (double)cnt.time_asleep_us / 1e6);
    SETM(pl, "uart_unrouted", (double)cnt.uart_rx_bytes_unrouted);
    SETM(pl, "touchdowns", pl->ac.touchdowns);
    SETM(pl, "td_sink_fpm", pl->ac.td_sink_fps * 60.0);
    SETM(pl, "garbage_pairs", (double)pl->wire.garb_pairs);
    /* ---- v1.70: the boot chain and the power cuts ------------------------------------------------------------------- */
    SETM(pl, "power_cuts", pl->power_cuts);
    {
        double runs = -1.0, upd_s = -1.0, confirms = -1.0, st_end = -1.0;
        if (pl->host != NULL && pl->fw->has_updater != NULL && pl->fw->boot_stats != NULL &&
            pl->fw->has_updater(pl->host)) {
            fwhost_boot_stats_t bs;
            memset(&bs, 0, sizeof bs);
            pl->fw->boot_stats(pl->host, &bs);
            runs     = (double)bs.updater_runs;
            upd_s    = (double)bs.updater_us / 1e6;
            confirms = (double)bs.confirms;
            /* esp_ota_img_states_t 0..4 as they are; the two all-ones codes as small numbers a scenario can name. */
            st_end = (bs.ota_state == FWHOST_OTA_NO_ENTRY) ? 254.0
                   : (bs.ota_state == 0xFFFFFFFFu)         ? 255.0 : (double)bs.ota_state;
        }
        SETM(pl, "updater_runs", runs);
        SETM(pl, "updater_s", upd_s);
        SETM(pl, "ota_confirms", confirms);
        SETM(pl, "ota_state_end", st_end);
    }
    {
        /* Every boot's recorded reason against the reset that started it (on_reset: on v1.70 the reset that started
         * the chain, which the boot record carries through the updater; esp_reset_reason() before v1.70). Checked
         * only when the recorder holds exactly the boots the host made, so the two lists pair up in order. */
        double wrong = -1.0;
        if (fl.n_boot_ids == pl->n_boots && pl->n_boots > 0) {
            wrong = 0.0;
            for (int i = 0; i < pl->n_boots; ++i) {
                wrong += (fl.boot_reason[i] != (int32_t)pl->boots[i].reason) ? 1.0 : 0.0;
            }
        }
        SETM(pl, "flog_boot_reason_wrong", wrong);
    }
    SETM(pl, "i2s_underruns", (double)cnt.i2s_underruns);
    SETM(pl, "log_overflow", pl->n_overflow + j->heard_overflow);
    pl->judged_at = pl->steps;

    /* ---- the summary beside the trace: every word, crossing, boot and outage with its truth ---------------------- */
    if (!pl->trace_path[0]) {
        return;
    }
    char path[1100];
    size_t L = strlen(pl->trace_path);
    snprintf(path, sizeof path, "%.*s.agl.json", (int)(L > 4 ? L - 4 : L), pl->trace_path);
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "{\n  \"schema\": \"lidaragl-twin-run/1\",\n  \"variant\": %d,\n  \"image\": %d,\n  \"fw_version\": \"%s\",\n"
               "  \"seed\": %llu,\n  \"t_end_s\": %.3f,\n",
            pl->variant, pl->image, k->fw_version ? k->fw_version : "?", (unsigned long long)pl->seed, pl->t);
    fprintf(f, "  \"windows\": {\"t_late_s\": %.4f, \"t_acq_s\": %.3f, \"alert_slack_s\": %.4f, \"lead_s\": %.3f, "
               "\"lead_max_ft\": %.1f},\n",
            pl->t_late_s, pl->t_acq_s, pl->alert_slack_s, k->callout_lead_s, k->callout_lead_max_ft);
    /* The decide-to-DAC latency the skip test used, and the spread it was measured over. */
    fprintf(f, "  \"decide_to_dac\": {\"min_s\": %.4f, \"max_s\": %.4f, \"n\": %d},\n",
            pl->dac_lat_s, pl->dac_lat_max_s, pl->dac_lat_n);
    fprintf(f, "  \"metrics\": {");
    for (int i = 0; i < agl_metric_count; ++i) {
        fprintf(f, "%s\n    \"%s\": %.6g", i ? "," : "", agl_metric_items[i].name, pl->metric_v[i]);
    }
    fprintf(f, "\n  },\n  \"words\": [");
    for (int w = 0; w < j->n_heard; ++w) {
        const agl_heard_t *hw = &j->heard[w];
        const char *nm = hw->tpl >= 0 ? j->tpl[hw->tpl].name : "?";
        fprintf(f, "%s\n    {\"t_s\": %.4f, \"end_s\": %.4f, \"clip\": \"%s\", \"id\": %d, \"class\": \"%s\", "
                   "\"true_agl_ft\": %.2f, \"sink_fpm\": %.0f, \"ncc\": %.3f, \"ncc_full\": %.3f, \"truncated\": %d}",
                w ? "," : "", (double)hw->s_start / fs, (double)hw->s_end / fs, nm, hw->id, word_class_name(cls[w]),
                h_on[w], v_on[w] * 60.0, hw->ncc, hw->ncc_full, hw->truncated);
    }
    fprintf(f, "\n  ],\n  \"crossings\": [");
    for (int c = 0; c < pl->n_cross; ++c) {
        const agl_cross_t *cr = &pl->cross[c];
        fprintf(f, "%s\n    {\"rung_ft\": %.0f, \"t_s\": %.4f, \"sink_fpm\": %.0f, \"owed\": %d, \"live\": %d, "
                   "\"outcome\": \"%s\", \"word_t_s\": %.4f, \"word_true_agl_ft\": %.2f",
                c ? "," : "", k->rungs_ft[cr->rung], cr->t, cr->sink_fps * 60.0, cr->owed, cr->live, out_name(cr->outcome),
                cr->heard_idx >= 0 ? (double)j->heard[cr->heard_idx].s_start / fs : -1.0,
                cr->heard_idx >= 0 ? h_on[cr->heard_idx] : -1.0);
        if (cr->outcome == AGL_OUT_MISSED || cr->outcome == AGL_OUT_SKIPPED) {
            fprintf(f, ", \"earliest_start_s\": %.4f, \"voice_free_s\": %.4f, \"deadline_s\": %.4f, "
                       "\"lower_deadline_s\": %.4f, \"clip_s\": %.4f",
                    cr->ex_t_first, cr->ex_free_at, cr->ex_t_last, cr->ex_t_low, cr->ex_dur);
        }
        fputc('}', f);
    }
    fprintf(f, "\n  ],\n  \"boots\": [");
    for (int b = 0; b < pl->n_boots; ++b) {
        fprintf(f, "%s\n    {\"t_s\": %.4f, \"kind\": %d, \"reason\": %d, \"true_agl_ft\": %.2f, \"running_s\": %.4f, "
                   "\"true_agl_at_running_ft\": %.2f}",
                b ? "," : "", pl->boots[b].t, pl->boots[b].kind, pl->boots[b].reason, pl->boots[b].h_at_reset,
                pl->boots[b].t_running, pl->boots[b].h_at_boot);
    }
    fprintf(f, "\n  ],\n  \"outages\": [");
    for (int d = 0; d < pl->n_dark; ++d) {
        fprintf(f, "%s\n    {\"t0_s\": %.4f, \"t1_s\": %.4f, \"injected\": %d, \"injected_start\": %d, \"true_agl_ft\": %.2f, \"tone_due\": %d, "
                   "\"box_running\": %d}",
                d ? "," : "", pl->dark[d].t0, pl->dark[d].t1, pl->dark[d].injected, pl->dark[d].injected_start, pl->dark[d].h0, pl->dark[d].tone_due,
                pl->dark[d].ready);
    }
    fprintf(f, "\n  ],\n  \"tone_failures\": [");
    for (int e = 0; e < n_tev; ++e) {
        fprintf(f, "%s\n    {\"t_s\": %.2f, \"kind\": \"%s\", \"true_agl_ft\": %.2f, \"dbfs\": %.1f, \"hz\": %.1f}",
                e ? "," : "", tev[e].t, tev[e].kind, tev[e].h, tev[e].db, tev[e].hz);
    }
    fprintf(f, "\n  ],\n  \"recorder\": {\"boot_ids\": %d, \"started_rungs\": %d, \"alert_starts\": %d},\n", fl.n_boot_ids,
            fl.n_started, fl.alerts);
    fprintf(f, "  \"host\": {\"boots\": %u, \"uart_rx_bytes\": %llu, \"frame_errors\": %llu, \"fifo_overflows\": %llu, "
               "\"bytes_lost\": %llu, \"frame_err_events\": %llu, \"unrouted\": %llu, \"light_sleeps\": %llu, \"i2s_underruns\": %llu},\n",
            cnt.boots, (unsigned long long)cnt.uart_rx_bytes, (unsigned long long)cnt.uart_rx_frame_errors,
            (unsigned long long)cnt.uart_fifo_overflows, (unsigned long long)cnt.uart_bytes_lost,
            (unsigned long long)cnt.uart_frame_err_events,
            (unsigned long long)cnt.uart_rx_bytes_unrouted, (unsigned long long)cnt.light_sleeps,
            (unsigned long long)cnt.i2s_underruns);
    /* Why the idle CPU stayed awake: the host charges every awake idle microsecond to a PM lock, a disabled light
     * sleep, or the task whose timeout came too soon. This is what explains a sleep-on build that never sleeps. */
    fprintf(f, "  \"sleep_vetoes\": [");
    if (pl->fw->sleep_vetoes != NULL && pl->host != NULL) {
        fwhost_sleep_veto_t vt[FWHOST_MAX_SLEEP_VETOES];
        size_t nv = pl->fw->sleep_vetoes(pl->host, vt, FWHOST_MAX_SLEEP_VETOES);
        for (size_t i = 0; i < nv && i < FWHOST_MAX_SLEEP_VETOES; ++i) {
            vt[i].reason[sizeof vt[i].reason - 1] = '\0';
            fprintf(f, "%s{\"reason\": \"", i ? ", " : "");
            for (const char *q = vt[i].reason; *q; ++q) {
                if (*q == '"' || *q == '\\') fputc('\\', f);
                fputc(*q, f);
            }
            fprintf(f, "\", \"idle_s\": %.3f}", (double)vt[i].idle_us / 1e6);
        }
    }
    fprintf(f, "],\n");
    fprintf(f, "  \"wire\": {\"frames\": %llu, \"returns\": %llu, \"erroneous\": %llu, \"lost\": %llu, \"silent\": %llu, "
               "\"garbage_pairs\": %llu, \"corrupted\": %llu, \"dropped\": %llu, \"sleep_corrupted\": %llu, "
               "\"window_echo\": %llu, \"audio_fault_buffers\": %lld}\n}\n",
            (unsigned long long)pl->wire.frames, (unsigned long long)pl->wire.frames_return,
            (unsigned long long)pl->wire.frames_err, (unsigned long long)pl->wire.frames_lost,
            (unsigned long long)pl->wire.frames_silent, (unsigned long long)pl->wire.garb_pairs,
            (unsigned long long)pl->wire.corrupted, (unsigned long long)pl->wire.dropped,
            (unsigned long long)pl->wire.sleep_corrupted,
            (unsigned long long)pl->wire.frames_echo,    /* card WHY1: readings that carried the window's reflection */
            (long long)pl->afault.buffers_hit);          /* card SIM2: I2S buffers the audio path's fault muted or garbled */
    fclose(f);

    /* ---- the recorder image itself, for tools/flightlog/flightlog.py decode (asked by recorder.dump) -------------- */
    if (pl->dump_flog && pl->host != NULL) {
        size_t n = pl->fw->flightlog_size(pl->host);
        uint8_t *img = n ? (uint8_t *)malloc(n) : NULL;
        if (img != NULL) {
            n = pl->fw->flightlog_export(pl->host, img, n);
            snprintf(path, sizeof path, "%.*s.flightlog.bin", (int)(L > 4 ? L - 4 : L), pl->trace_path);
            FILE *fb = fopen(path, "wb");
            if (fb != NULL) {
                fwrite(img, 1, n, fb);
                fclose(fb);
            }
            free(img);
        }
    }
}
