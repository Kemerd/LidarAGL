/**
 * @file plant.c
 * @brief The agl plant: params, the firmware library, the world the firmware sees, stepping and the named values.
 *
 * Time
 *   The plant steps at dt (10 ms, one tone block). Each step it lets the firmware host run to the step's end. The
 *   host pulls sensor bytes ahead of its own clock (one frame, 12.8 ms at most), so the aircraft is integrated on
 *   demand up to whatever time a byte needs: an event set at a step boundary acts on the aircraft and the line from
 *   the next frame the line generates, at most one frame after the boundary.
 *
 * Seeds
 *   Every noise source draws from its own stream of the run seed. A parameter nobody has a source for is written in
 *   the params file as three numbers, low nominal high: seed 1 flies every such parameter at its low end, seed 2 at
 *   its nominal value and seed 3 at its high end (seed s uses entry (s - 1) mod 3), so seeds 1 to 3 cover the
 *   plausible range of each.
 */
#include "plant.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define AGL_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FPM 60.0

/* =====================================================================================================================
 *  The lists
 * ===================================================================================================================== */

static const tw_plant_item k_truth[] = {
    { "agl_ft", "ft", "", "true wheel height above the surface" },
    { "vs_fpm", "ft/min", "", "true vertical speed (+ up)" },
    { "on_ground", "1", "flag", "wheels on the surface" },
    { "sensor_dark", "1", "flag", "no real return on the line right now" },
    { "armed", "1", "flag", "the ladder is armed by the truth (climbed through ARM_FT, or booted airborne)" },
    { "box_on", "1", "flag", "the box has power" },
};

static const tw_plant_item k_firmware[] = {
    { "fw.tone_dbfs", "dB", "", "tone stream level of the last finished 10 ms block, dBFS (-200 silent)" },
    { "fw.tone_hz", "Hz", "", "tone fundamental of the last finished block (0 when not audible)" },
    { "fw.voice", "1", "flag", "the voice stream had sound in the last finished block" },
    { "fw.running", "1", "flag", "the current boot is past its \"running\" line" },
    { "fw.boots", "1", "count", "boots so far" },
};

static const tw_plant_item k_commands[] = {
    { "brownout", "", "", "brown-out reset of the box now (and of the sensor when brownout.sensor_restart is 1)" },
};

/* Phase program entries: ac.p<N>.kind / .a / .b / .c (aircraft.h has the table). */
#define PH4(n)                                                                                                       \
    { "ac.p" #n ".kind", "code", "env", "phase " #n ": 1 HOLD, 2 CLIMB, 3 DESCEND, 4 ROLL" },                      \
    { "ac.p" #n ".a", "", "env", "phase " #n ": seconds (HOLD, ROLL) or rate ft/min (CLIMB, DESCEND)" },             \
    { "ac.p" #n ".b", "ft", "env", "phase " #n ": level-off (CLIMB) or end height (DESCEND, 0 lands)" },             \
    { "ac.p" #n ".c", "ft", "env", "phase " #n ": flare height of a landing (0: constant-deceleration round-out)" }

static const tw_plant_item k_settable[] = {
    PH4(0), PH4(1), PH4(2), PH4(3), PH4(4), PH4(5), PH4(6), PH4(7),
    PH4(8), PH4(9), PH4(10), PH4(11), PH4(12), PH4(13), PH4(14), PH4(15),
    PH4(16), PH4(17), PH4(18), PH4(19), PH4(20), PH4(21), PH4(22), PH4(23),
    PH4(24), PH4(25), PH4(26), PH4(27), PH4(28), PH4(29), PH4(30), PH4(31),
    { "ac.h0_ft", "ft", "env", "initial wheel height (before the first step only)" },
    { "ac.v0_fpm", "ft/min", "env", "initial vertical speed (before the first step only)" },
    { "surface.reach_ft", "ft", "env", "range beyond which the surface returns nothing" },
    { "sensor.lost_cm", "cm", "env", "the value the sensor sends once it reports lost signal (B-LID-02)" },
    { "sensor.pre_mode", "code", "env", "readings before the lost value: 1 erroneous distances, 0 the last good one" },
    { "box.power_at_ft", "ft", "env", "> 0: the box (and sensor) get power when the aircraft descends through this" },
    { "recorder.dump", "1", "env", "1: write the flight recorder image beside the trace at the end (<stem>.flightlog.bin)" },
    { "recorder.wav", "1", "env", "1: write the box's audio output as heard (16-bit stereo, silence where nothing played) to <stem>.wav" },
    { "fault.blind", "1", "fault", "1: the surface returns nothing (lost signal)" },
    { "fault.blind_at_ft", "ft", "fault", "> 0: go blind when descending through this" },
    { "fault.blind_for_s", "s", "fault", "how long a height-triggered blindness lasts (0: for good)" },
    { "fault.garbage", "1", "fault", "1: garbage bursts on the line" },
    { "fault.stuck_cm", "cm", "fault", "> 0: the line repeats this distance whatever the sensor sees" },
    { "fault.byte_loss", "1", "fault", "chance each byte is lost" },
    { "fault.unplug", "1", "fault", "1: sensor connector open (no power, no data); 0: plugged back" },
    { "fault.unplug_at_ft", "ft", "fault", "> 0: unplug when descending through this" },
    { "fault.brownout_at_ft", "ft", "fault", "> 0: brown-out reset when descending through this" },
    { "fault.brownouts_n", "1", "fault", "brown-outs in the height-triggered series (default 1)" },
    { "fault.brownout_every_s", "s", "fault", "spacing of the series" },
};

int tw_plant_list(int kind, int i, const tw_plant_item **item)
{
    const tw_plant_item *tab = NULL;
    int n = 0;
    switch (kind) {
    case TW_PLANT_LIST_TRUTH: tab = k_truth; n = AGL_COUNT(k_truth); break;
    case TW_PLANT_LIST_FIRMWARE: tab = k_firmware; n = AGL_COUNT(k_firmware); break;
    case TW_PLANT_LIST_TELEMETRY: n = 0; break;
    case TW_PLANT_LIST_COMMANDS: tab = k_commands; n = AGL_COUNT(k_commands); break;
    case TW_PLANT_LIST_SETTABLE: tab = k_settable; n = AGL_COUNT(k_settable); break;
    case TW_PLANT_LIST_METRICS: tab = agl_metric_items; n = agl_metric_count; break;
    case TW_PLANT_LIST_PORTS: n = 0; break;
    default: return -1;
    }
    if (item && tab && i >= 0 && i < n) {
        *item = &tab[i];
    }
    return n;
}

const char *tw_plant_name(void) { return "agl"; }

/* =====================================================================================================================
 *  Params
 * ===================================================================================================================== */

/** @brief One number; -1 and a message naming the key when missing or bad. */
static int rd(tw_params *p, const char *key, double *out, char *err, size_t errlen)
{
    if (tw_params_num(p, key, out) != 0 || !isfinite(*out)) {
        snprintf(err, errlen, "params: %s is missing or not one finite number", key);
        return -1;
    }
    return 0;
}

/** @brief A corner-ranged number (low nominal high) picked by the seed, or one fixed number. */
static int rd_corner(tw_params *p, const char *key, uint64_t seed, double *out, char *err, size_t errlen)
{
    double v[3];
    int rc = tw_params_vec(p, key, v, 3);
    if (rc == 0) {
        if (!(v[0] <= v[1] && v[1] <= v[2])) {
            snprintf(err, errlen, "params: %s must read low nominal high in that order", key);
            return -1;
        }
        *out = v[(seed == 0 ? 0 : (seed - 1)) % 3];
        return 0;
    }
    return rd(p, key, out, err, errlen);
}

/* =====================================================================================================================
 *  Truth
 * ===================================================================================================================== */

double agl_h_at(const tw_plant *pl, double t)
{
    if (pl == NULL || pl->n_hist == 0) {
        return 0.0;
    }
    double x = t / pl->ac.step_s;
    if (x <= 0.0) {
        return pl->hist_h[0];
    }
    int64_t i = (int64_t)floor(x);
    if (i >= pl->n_hist - 1) {
        return pl->hist_h[pl->n_hist - 1];
    }
    double f = x - (double)i;
    return pl->hist_h[i] + f * (pl->hist_h[i + 1] - pl->hist_h[i]);
}

double agl_v_at(const tw_plant *pl, double t)
{
    if (pl == NULL || pl->n_hist == 0) {
        return 0.0;
    }
    int64_t i = (int64_t)llround(t / pl->ac.step_s);
    if (i < 0) i = 0;
    if (i >= pl->n_hist) i = pl->n_hist - 1;
    return pl->hist_v[i];
}

/** @brief The line is clean and the box running long enough to owe a callout. */
static int sensor_live(const tw_plant *pl, double t)
{
    return (t - pl->wire.t_last_unclean) >= pl->t_acq_s;
}

/** @brief Arm every rung (the firmware's sm_init does so for an armed ladder). */
static void arm_ladder(tw_plant *pl)
{
    pl->armed = 1;
    for (int r = 0; r < pl->k->n_rungs; ++r) {
        pl->rung_armed[r]  = 1;
        pl->rearm_since[r] = -1.0;
    }
}

/** @brief Aircraft observer: log the truth, find rung crossings, track the ladder the box should hold. */
static void on_ac_step(void *ctx, const agl_ac_t *ac, double h_prev)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || pl->k == NULL) {
        return;
    }
    /* ---- the truth log, one entry per aircraft step --------------------------- */
    if (pl->n_hist >= pl->cap_hist) {
        int64_t cap = pl->cap_hist ? pl->cap_hist * 2 : (1 << 20);
        float *a = (float *)realloc(pl->hist_h, (size_t)cap * sizeof(float));
        if (a) pl->hist_h = a;
        float *b = (float *)realloc(pl->hist_v, (size_t)cap * sizeof(float));
        if (b) pl->hist_v = b;
        if (!a || !b) {
            pl->n_overflow++;
            return;
        }
        pl->cap_hist = cap;
    }
    pl->hist_h[pl->n_hist] = (float)ac->h;
    pl->hist_v[pl->n_hist] = (float)ac->v;
    pl->n_hist++;

    const agl_fw_consts_t *k = pl->k;
    double t = ac->t, h = ac->h;
    int ready = pl->box_on && pl->box_ready && pl->n_boots > 0 &&
                (t - pl->boots[pl->n_boots - 1].t_running) >= pl->t_acq_s;
    int live = sensor_live(pl, t);

    /* ---- downward rung crossings ------------------------------------------------- */
    for (int r = 0; r < k->n_rungs; ++r) {
        double R = k->rungs_ft[r];
        if (h_prev > R && h <= R) {
            if (pl->n_cross < AGL_MAX_CROSS) {
                agl_cross_t *c = &pl->cross[pl->n_cross++];
                memset(c, 0, sizeof *c);
                double frac = (h_prev - R) / (h_prev - h);
                c->rung      = r;
                c->t         = t - ac->step_s + frac * ac->step_s;
                c->sink_fps  = -ac->v;
                c->live      = live;
                c->ready     = ready;
                c->owed      = pl->armed && pl->rung_armed[r] && live && ready;
                c->heard_idx = -1;
            } else {
                pl->n_overflow++;
            }
            /* One-shot per rung, as the firmware's ladder. */
            pl->rung_armed[r]  = 0;
            pl->rearm_since[r] = -1.0;
        }
        /* Re-armed by a sustained climb above rung + REARM_MARGIN_FT. */
        if (pl->armed && !pl->rung_armed[r]) {
            if (h > R + k->rearm_margin_ft) {
                if (pl->rearm_since[r] < 0.0) {
                    pl->rearm_since[r] = t;
                }
                if (t - pl->rearm_since[r] >= k->rearm_sustain_ms / 1000.0 + pl->t_late_s) {
                    pl->rung_armed[r] = 1;
                }
            } else {
                pl->rearm_since[r] = -1.0;
            }
        }
    }

    /* ---- the ladder arms after ARM_DWELL_MS above ARM_FT, seen by a running box --- */
    if (!pl->armed) {
        if (h > k->arm_ft && ready && live) {
            if (pl->above_arm_since < 0.0) {
                pl->above_arm_since = t;
            }
            if (t - pl->above_arm_since >= k->arm_dwell_ms / 1000.0 + pl->t_late_s) {
                arm_ladder(pl);
            }
        } else {
            pl->above_arm_since = -1.0;
        }
    }
    /* ---- and disarms after GROUND_RESET_MS parked --------------------------------- */
    if (ac->on_ground && pl->box_on && pl->box_ready) {
        if (pl->ground_since < 0.0) {
            pl->ground_since = t;
        }
        if (pl->armed && t - pl->ground_since >= k->ground_reset_ms / 1000.0 + pl->t_late_s) {
            pl->armed = 0;
        }
    } else {
        pl->ground_since = -1.0;
    }
}

/** @brief Height for the line generator: integrate the aircraft up to t first. */
static double wire_height(void *ctx, double t_s)
{
    tw_plant *pl = (tw_plant *)ctx;
    agl_ac_advance(&pl->ac, t_s);
    return agl_h_at(pl, t_s);
}

/** @brief The ramp boot's surface: parked, wheels on the ground. */
static double ground_height(void *ctx, double t_s)
{
    (void)ctx; (void)t_s;
    return 0.0;
}

/** @brief Line observer: dark runs and the last frame that was not a clean return. */
static void on_frame(void *ctx, double t_s, int has_return, int clean, int injected)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (!clean) {
        pl->wire.t_last_unclean = t_s;
    }
    if (!has_return) {
        if (pl->dark_since < 0.0) {
            pl->dark_since = t_s;
            if (pl->n_dark < AGL_MAX_DARK) {
                agl_dark_t *d = &pl->dark[pl->n_dark++];
                d->t0       = t_s;
                d->t1       = -1.0;
                d->injected = injected;
                d->injected_start = injected;
                d->h0       = agl_h_at(pl, t_s);
                d->ready    = pl->box_ready;
                d->tone_due = pl->armed && d->h0 < pl->k->tone_start_ft;
            } else {
                pl->n_overflow++;
            }
        } else if (injected && pl->n_dark > 0 && pl->dark[pl->n_dark - 1].t1 < 0.0) {
            pl->dark[pl->n_dark - 1].injected = 1;
        }
    } else if (pl->dark_since >= 0.0) {
        if (pl->n_dark > 0 && pl->dark[pl->n_dark - 1].t1 < 0.0) {
            pl->dark[pl->n_dark - 1].t1 = t_s;
        }
        pl->dark_since = -1.0;
    }
}

/* =====================================================================================================================
 *  The world the firmware sees
 * ===================================================================================================================== */

static bool cb_uart_rx_next(void *ctx, int port, uint64_t after_ns, fwhost_uart_byte_t *out)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || out == NULL || port != 1) {
        return false;                          /* only UART1 has the sensor */
    }
    agl_wire_t *w = pl->in_prior ? &pl->wire_prior : &pl->wire;
    uint64_t off = pl->in_prior ? 0u : (uint64_t)llround(pl->fw_t0 * 1e9);
    fwhost_uart_byte_t b;
    if (!agl_wire_next(w, after_ns + off, &b)) {
        return false;
    }
    *out = b;
    out->start_ns = b.start_ns - off;
    return true;
}

static void cb_uart_tx(void *ctx, int port, uint64_t start_ns, uint8_t byte)
{
    /* The sensor's command parser is not modelled: the box's commands are counted by the host and dropped here. */
    (void)ctx; (void)port; (void)start_ns; (void)byte;
}

static bool cb_sleep_rx_filter(void *ctx, int port, fwhost_uart_byte_t *byte)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || port != 1) {
        return true;
    }
    agl_wire_t *w = pl->in_prior ? &pl->wire_prior : &pl->wire;
    return agl_wire_sleep_filter(w, byte) != 0;
}

/* ---- the audio recording ------------------------------------------------------------------------------------------
 * A plain RIFF/WAVE file, 16-bit stereo at the firmware's sample rate, written as the buffers play. Its sizes are
 * filled in when the plant is destroyed; a run that dies leaves a file whose header says 0 bytes, never a wrong size.
 */
static void wav_u32(FILE *f, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, f); }
static void wav_u16(FILE *f, uint16_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; fwrite(b, 1, 2, f); }

/** @brief Open <stem>.wav and write its header (sizes 0 until the end). */
static void wav_open(tw_plant *pl)
{
    if (pl->wav != NULL || !pl->want_wav || !pl->trace_path[0]) {
        return;
    }
    char path[1100];
    size_t L = strlen(pl->trace_path);
    snprintf(path, sizeof path, "%.*s.wav", (int)(L > 4 ? L - 4 : L), pl->trace_path);
    pl->wav = fopen(path, "wb");
    if (pl->wav == NULL) {
        return;
    }
    uint32_t rate = (uint32_t)pl->judge.fs;
    fwrite("RIFF", 1, 4, pl->wav); wav_u32(pl->wav, 0); fwrite("WAVE", 1, 4, pl->wav);
    fwrite("fmt ", 1, 4, pl->wav); wav_u32(pl->wav, 16); wav_u16(pl->wav, 1); wav_u16(pl->wav, 2);
    wav_u32(pl->wav, rate); wav_u32(pl->wav, rate * 4u); wav_u16(pl->wav, 4); wav_u16(pl->wav, 16);
    fwrite("data", 1, 4, pl->wav); wav_u32(pl->wav, 0);
    pl->wav_n = 0;
}

/** @brief Silence up to stereo frame @p n (exclusive): time no buffer covered. */
static void wav_silence_to(tw_plant *pl, int64_t n)
{
    static const int16_t zero[2 * 256] = { 0 };
    while (pl->wav != NULL && pl->wav_n < n) {
        int64_t k = n - pl->wav_n;
        if (k > 256) k = 256;
        fwrite(zero, sizeof(int16_t) * 2u, (size_t)k, pl->wav);
        pl->wav_n += k;
    }
}

/** @brief Patch the RIFF and data sizes and close the file. */
static void wav_close(tw_plant *pl)
{
    if (pl->wav == NULL) {
        return;
    }
    uint64_t bytes = (uint64_t)pl->wav_n * 4u;
    if (bytes > 0xFFFFFFF0ull - 36u) bytes = 0xFFFFFFF0ull - 36u;   /* a RIFF size is 32-bit */
    fseek(pl->wav, 4, SEEK_SET);  wav_u32(pl->wav, (uint32_t)(36u + bytes));
    fseek(pl->wav, 40, SEEK_SET); wav_u32(pl->wav, (uint32_t)bytes);
    fclose(pl->wav);
    pl->wav = NULL;
}

static void cb_i2s_out(void *ctx, uint64_t t_us, const int16_t *lr, size_t frames, uint32_t sample_rate)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || pl->in_prior || lr == NULL || (double)sample_rate != pl->judge.fs) {
        return;
    }
    double t = pl->fw_t0 + (double)t_us / 1e6;
    int64_t s0 = (int64_t)llround(t * pl->judge.fs);
    agl_judge_audio(&pl->judge, s0, lr, frames);
    /* The recording takes the same samples at the same places: silence before, overlap skipped. */
    if (pl->want_wav) {
        wav_open(pl);
        wav_silence_to(pl, s0);
        int64_t skip = pl->wav_n - s0;
        if (pl->wav != NULL && skip < (int64_t)frames) {
            if (skip < 0) skip = 0;
            fwrite(lr + 2 * skip, sizeof(int16_t) * 2u, frames - (size_t)skip, pl->wav);
            pl->wav_n = s0 + (int64_t)frames;
        }
    }
}

static void cb_log_line(void *ctx, uint64_t t_us, const char *line)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || line == NULL || pl->in_prior) {
        return;
    }
    double t = pl->fw_t0 + (double)t_us / 1e6;
    if (pl->console) {
        fprintf(pl->console, "%10.4f  %s\n", t, line);
        /* Flushed per line: a run that never returns (a firmware or host hang) must still leave its last words. */
        fflush(pl->console);
    }
    /* A rung the box decided to speak: "app: callout 40 ft (state=4)" (app_main.c, logged right after the word is
     * queued). Skips ("... skipped: ...") and the start-altitude cap ("... suppressed ...") queue nothing and are
     * left out; the time is the line's own virtual time, so it is the box's decision instant to the host's tick. */
    {
        const char *c = strstr(line, "app: callout ");
        int ft = 0;
        if (c != NULL && strstr(c, "skipped") == NULL && strstr(c, "suppressed") == NULL &&
            sscanf(c, "app: callout %d ft", &ft) == 1 && ft > 0 && pl->n_fire < AGL_J_MAX_HEARD) {
            pl->fire_t[pl->n_fire]  = t;
            pl->fire_ft[pl->n_fire] = ft;
            pl->n_fire++;
        }
    }
    /* The boot's last line (app_main.c: ESP_LOGI(TAG, "running")): the flight tasks are up. */
    if (strstr(line, "app: running") != NULL && pl->n_boots > 0 && !pl->box_ready) {
        agl_boot_t *b = &pl->boots[pl->n_boots - 1];
        b->t_running = t;
        b->h_at_boot = agl_h_at(pl, t);
        pl->box_ready = 1;
        /* A boot in the air must come back armed (LidarAGL_SPEC section 5, app_main.c airborne seeding):
         * the truth arms the ladder when the wheels are more than GROUND_DEV_FT up, disarms it otherwise. */
        if (b->h_at_boot > pl->k->ground_dev_ft) {
            arm_ladder(pl);
        } else {
            pl->armed = 0;
            for (int r = 0; r < pl->k->n_rungs; ++r) {
                pl->rung_armed[r] = 0;
            }
        }
        pl->above_arm_since = -1.0;
        pl->ground_since = -1.0;
        tw_plant_emit(&pl->sink, t, "fault", "box_running", b->h_at_boot);
    }
}

static void cb_on_reset(void *ctx, uint64_t t_us, fwhost_reset_kind_t kind, int reason)
{
    tw_plant *pl = (tw_plant *)ctx;
    if (pl == NULL || pl->in_prior) {
        return;
    }
    double t = pl->fw_t0 + (double)t_us / 1e6;
    if (pl->n_boots < AGL_MAX_BOOTS) {
        agl_boot_t *b = &pl->boots[pl->n_boots++];
        b->t = t;
        b->kind = (int)kind;
        b->reason = reason;
        b->t_running = -1.0;
        b->h_at_boot = agl_h_at(pl, t);
        b->h_at_reset = b->h_at_boot;
    } else {
        pl->n_overflow++;
    }
    pl->box_ready = 0;
    if (pl->console) {
        fprintf(pl->console, "%10.4f  [plant] reset kind %d, reason %d, true height %.1f ft\n", t, (int)kind, reason,
                agl_h_at(pl, t));
    }
}

/** @brief The world table (the same for the ramp boot; in_prior routes it). */
static fwhost_world_t world_of(tw_plant *pl)
{
    fwhost_world_t w;
    memset(&w, 0, sizeof w);
    w.ctx             = pl;
    w.uart_rx_next    = cb_uart_rx_next;
    w.uart_tx         = cb_uart_tx;
    w.sleep_rx_filter = cb_sleep_rx_filter;
    w.i2s_out         = cb_i2s_out;
    w.log_line        = cb_log_line;
    w.on_reset        = cb_on_reset;
    return w;     /* no button pressed, no USB host attached: a box in flight */
}

/* =====================================================================================================================
 *  The firmware library
 * ===================================================================================================================== */

/** @brief Load agl_fw_sleep<variant>.dll from the folder this plant library sits in. */
static int load_fw(tw_plant *pl, char *err, size_t errlen)
{
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)&load_fw, &self)) {
        snprintf(err, errlen, "cannot find the plant library's own folder (error %lu)", (unsigned long)GetLastError());
        return -1;
    }
    wchar_t path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(self, path, (DWORD)(sizeof path / sizeof path[0]));
    if (n == 0 || n >= (DWORD)(sizeof path / sizeof path[0]) - 32) {
        snprintf(err, errlen, "the plant library's path is too long");
        return -1;
    }
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash == NULL) {
        slash = wcsrchr(path, L'/');
    }
    if (slash == NULL) {
        snprintf(err, errlen, "the plant library's path has no folder");
        return -1;
    }
    /* fw.image 0: this tree's firmware, one library per sleep switch; 1: tag pre-nihil, v1.65 as flown (plant.cmake). */
    const wchar_t *wname = (pl->image == 1) ? L"agl_fw_v165_sleep0.dll"
                         : (pl->variant ? L"agl_fw_sleep1.dll" : L"agl_fw_sleep0.dll");
    const char *name = (pl->image == 1) ? "agl_fw_v165_sleep0.dll"
                     : (pl->variant ? "agl_fw_sleep1.dll" : "agl_fw_sleep0.dll");
    swprintf(slash + 1, (size_t)(path + sizeof path / sizeof path[0] - (slash + 1)), L"%ls", wname);
    HMODULE lib = LoadLibraryW(path);
    if (lib == NULL) {
        snprintf(err, errlen, "cannot load %s beside the plant library (error %lu); build the module", name,
                 (unsigned long)GetLastError());
        return -1;
    }
    agl_fw_get_api_fn get = (agl_fw_get_api_fn)(void *)GetProcAddress(lib, "agl_fw_get_api");
    const agl_fw_api_t *api = get ? get() : NULL;
    if (api == NULL || api->version != AGL_FW_API_VERSION || api->consts == NULL) {
        snprintf(err, errlen, "%s has no agl_fw_get_api of version %u", name, AGL_FW_API_VERSION);
        FreeLibrary(lib);
        return -1;
    }
    if (api->consts->sleep_mode_enable != (pl->variant ? 1 : 0)) {
        snprintf(err, errlen, "%s was built with SLEEP_MODE_ENABLE=%d", name, api->consts->sleep_mode_enable);
        FreeLibrary(lib);
        return -1;
    }
    pl->lib = (void *)lib;
    pl->fw  = api;
    pl->k   = api->consts;
    return 0;
}

/**
 * @brief A unit that has flown before: boot it parked on the ramp for prior_boot_s, keep its NVS, drop the rest.
 * @return the NVS image (malloc'd, *len set), or NULL when there is no ramp boot
 */
static uint8_t *ramp_boot(tw_plant *pl, size_t *len, char *err, size_t errlen)
{
    *len = 0;
    if (!(pl->prior_boot_s > 0.0)) {
        return NULL;
    }
    pl->in_prior = 1;
    fwhost_world_t w = world_of(pl);
    fwhost_t *h = pl->fw->create(&w);
    if (h == NULL) {
        snprintf(err, errlen, "the firmware host refused the ramp boot");
        pl->in_prior = 0;
        return NULL;
    }
    agl_wire_set_power(&pl->wire_prior, 1, 0.0);
    pl->fw->power_on(h);
    pl->fw->run_until(h, (uint64_t)llround(pl->prior_boot_s * 1e6));
    size_t n = pl->fw->nvs_export(h, NULL, 0);
    uint8_t *img = n ? (uint8_t *)malloc(n) : NULL;
    if (img) {
        *len = pl->fw->nvs_export(h, img, n);
    }
    pl->fw->destroy(h);
    pl->in_prior = 0;
    return img;
}

/** @brief Power the box (and the sensor on the same rail) at plant time t. */
static int box_power_on(tw_plant *pl, double t)
{
    char err[256] = { 0 };
    size_t nvs_len = 0;
    uint8_t *nvs = ramp_boot(pl, &nvs_len, err, sizeof err);
    fwhost_world_t w = world_of(pl);
    pl->fw_t0 = t;
    pl->host  = pl->fw->create(&w);
    if (pl->host == NULL) {
        free(nvs);
        return -1;
    }
    if (nvs && nvs_len) {
        pl->fw->nvs_import(pl->host, nvs, nvs_len);
    }
    free(nvs);
    pl->box_on = 1;
    agl_wire_set_power(&pl->wire, 1, t);
    pl->fw->power_on(pl->host);
    tw_plant_emit(&pl->sink, t, "inject", "box_power_on", agl_h_at(pl, t));
    return 0;
}

/** @brief Brown-out: reset the box now, and the sensor too when it is set to restart. */
static void brownout(tw_plant *pl)
{
    if (!pl->box_on || pl->host == NULL) {
        return;
    }
    pl->resets_injected++;
    pl->fw->inject_reset(pl->host, FWHOST_RESET_BROWNOUT);
    if (pl->sensor_restarts) {
        /* The sensor shares the dipping rail: it restarts and is silent for its start-up time. */
        agl_wire_set_power(&pl->wire, 0, pl->t);
        agl_wire_set_power(&pl->wire, 1, pl->t);
    }
    tw_plant_emit(&pl->sink, pl->t, "inject", "brownout", agl_h_at(pl, pl->t));
}

/* =====================================================================================================================
 *  Lifetime
 * ===================================================================================================================== */

int tw_plant_create(tw_plant *pl, tw_params *p, uint64_t seed, const char *trace, char *err, size_t errlen)
{
    if (pl == NULL || p == NULL || err == NULL) {
        return -1;
    }
    memset(pl, 0, sizeof *pl);
    pl->seed = seed;
    pl->judged_at = -1;
    pl->dark_since = -1.0;
    pl->above_arm_since = -1.0;
    pl->ground_since = -1.0;

    /* ---- run and firmware ------------------------------------------------------------ */
    double v, dec;
    if (rd(p, "dt_s", &pl->dt, err, errlen) || rd(p, "trace.decimate", &dec, err, errlen)) return -1;
    if (fabs(pl->dt - 0.01) > 1e-12) {
        snprintf(err, errlen, "params: dt_s must be 0.01 (one 10 ms tone block per step)");
        return -1;
    }
    if (rd(p, "fw.variant", &v, err, errlen)) return -1;
    if (v != 0.0 && v != 1.0) {
        snprintf(err, errlen, "params: fw.variant must be 0 (sleep off) or 1 (sleep on)");
        return -1;
    }
    pl->variant = (int)v;
    if (rd(p, "fw.image", &v, err, errlen)) return -1;
    if ((v != 0.0 && v != 1.0) || (v == 1.0 && pl->variant != 0)) {
        snprintf(err, errlen, "params: fw.image must be 0 (this tree's firmware) or 1 (tag pre-nihil, v1.65 as flown, "
                              "which flew with light sleep off: fw.variant 0)");
        return -1;
    }
    pl->image = (int)v;
    if (rd(p, "fw.prior_ground_boot_s", &pl->prior_boot_s, err, errlen)) return -1;
    if (load_fw(pl, err, errlen)) return -1;

    /* ---- aircraft ------------------------------------------------------------------------ */
    double step, accel, td_fpm;
    if (rd(p, "ac.step_s", &step, err, errlen) || rd_corner(p, "ac.accel_fps2", seed, &accel, err, errlen) ||
        rd_corner(p, "ac.td_fpm", seed, &td_fpm, err, errlen)) {
        return -1;
    }
    if (agl_ac_init(&pl->ac, 0.0, 0.0, accel, td_fpm / FPM, step) != 0) {
        snprintf(err, errlen, "params: ac.step_s, ac.accel_fps2 and ac.td_fpm must be > 0");
        return -1;
    }
    pl->ac.on_step = on_ac_step;
    pl->ac.ctx = pl;
    double climb_fpm;
    if (rd_corner(p, "ac.climb_fpm", seed, &climb_fpm, err, errlen)) return -1;
    if (!(climb_fpm > 0.0)) {
        snprintf(err, errlen, "params: ac.climb_fpm must be > 0");
        return -1;
    }
    pl->ac.climb_fps = climb_fpm / FPM;

    /* ---- sensor and line ------------------------------------------------------------------- */
    agl_wire_t *w = &pl->wire;
    double baud, maxcm, lostcm, confirm, pre, restart;
    if (rd(p, "sensor.rate_hz", &w->rate_hz, err, errlen) || rd(p, "sensor.baud", &baud, err, errlen) ||
        rd(p, "sensor.mount_ft", &w->mount_ft, err, errlen) || rd(p, "sensor.accuracy_cm", &w->accuracy_cm, err, errlen) ||
        rd(p, "sensor.max_cm", &maxcm, err, errlen) || rd(p, "sensor.lost_cm", &lostcm, err, errlen) ||
        rd_corner(p, "sensor.lost_confirm_n", seed, &confirm, err, errlen) || rd(p, "sensor.pre_mode", &pre, err, errlen) ||
        rd(p, "sensor.err_lo_cm", &w->err_lo_cm, err, errlen) || rd(p, "sensor.err_hi_cm", &w->err_hi_cm, err, errlen) ||
        rd_corner(p, "sensor.ragged_ft", seed, &w->ragged_ft, err, errlen) ||
        rd_corner(p, "sensor.startup_s", seed, &w->startup_s, err, errlen) ||
        rd(p, "surface.reach_ft", &w->reach_ft, err, errlen) ||
        rd_corner(p, "garbage.pairs_hz", seed, &w->garb_pairs_hz, err, errlen) ||
        rd_corner(p, "garbage.corrupt_p", seed, &w->garb_corrupt_p, err, errlen) ||
        rd_corner(p, "garbage.frame_err_p", seed, &w->garb_frame_err_p, err, errlen) ||
        rd(p, "garbage.lo_cm", &w->garb_lo_cm, err, errlen) || rd(p, "garbage.hi_cm", &w->garb_hi_cm, err, errlen) ||
        rd_corner(p, "sleep.corrupt_p", seed, &w->sleep_corrupt_p, err, errlen) ||
        rd_corner(p, "brownout.sensor_restart", seed, &restart, err, errlen)) {
        return -1;
    }
    if (!(w->rate_hz > 0.0) || !(baud >= 1200.0) || w->mount_ft < 0.0 || maxcm < 1.0 || confirm < 0.0 ||
        (pre != 0.0 && pre != 1.0) || w->startup_s < 0.0) {
        snprintf(err, errlen, "params: a sensor.* value is out of range");
        return -1;
    }
    w->baud           = (uint32_t)baud;
    w->max_cm         = (int)maxcm;
    w->lost_cm        = (int)lostcm;
    w->lost_confirm_n = (int)confirm;
    w->pre_mode       = (int)pre;
    w->height         = wire_height;
    w->height_ctx     = pl;
    w->on_frame       = on_frame;
    agl_wire_reset(w, seed);
    if (restart != 0.0 && restart != 1.0) {
        snprintf(err, errlen, "params: brownout.sensor_restart must be 0 or 1");
        return -1;
    }
    pl->sensor_restarts = (int)restart;

    /* The ramp boot's sensor: the same unit, parked (height 0), its own noise streams. */
    pl->wire_prior = *w;
    pl->wire_prior.on_frame = NULL;
    pl->wire_prior.height = ground_height;
    agl_wire_reset(&pl->wire_prior, seed ^ 0x52414D50ull);

    /* ---- the verdict's timing, every term from the firmware or a cited params line ----------- */
    if (rd(p, "judge.logic_tick_ms", &pl->logic_tick_ms, err, errlen) ||
        rd(p, "judge.i2s_buf_frames", &pl->i2s_buf_frames, err, errlen) ||
        rd(p, "judge.i2s_dma_bufs", &pl->i2s_dma_bufs, err, errlen) || rd(p, "judge.pitch_tol", &pl->pitch_tol, err, errlen)) {
        return -1;
    }
    const agl_fw_consts_t *k = pl->k;
    /* T_late (T1's derivation): sample age + poll at the armed rate, the logic tick, one I2S buffer. */
    pl->t_late_s = (2.0 * k->poll_ms_armed + pl->logic_tick_ms + pl->i2s_buf_frames * 1000.0 / k->sample_rate) / 1000.0;
    /* A rung is owed once the line has been clean for the firmware's longest track-confirmation time. */
    pl->t_acq_s = k->rf_break_s;
    /* The alert's latest start: the slowest poll while dark outside the band (CRUISE) twice, the tick, the DMA queue. */
    pl->alert_slack_s = (2.0 * k->poll_ms_cruise + pl->logic_tick_ms +
                         (pl->i2s_dma_bufs * pl->i2s_buf_frames + k->audio_frame_len) * 1000.0 / k->sample_rate) / 1000.0;

    /* ---- the listener ----------------------------------------------------------------------- */
    agl_judge_t *j = &pl->judge;
    if (agl_judge_init(j, pl->fw) != 0) {
        snprintf(err, errlen, "the listener could not load the firmware's clips");
        return -1;
    }
    if (rd(p, "judge.voice_thr", &j->voice_thr, err, errlen) || rd(p, "judge.quiet_s", &j->quiet_s, err, errlen) ||
        rd(p, "judge.ncc_min", &j->ncc_min, err, errlen) || rd(p, "judge.lag_back_s", &j->lag_back_s, err, errlen) ||
        rd(p, "judge.lag_ahead_s", &j->lag_ahead_s, err, errlen) ||
        rd(p, "judge.id_window_s", &j->id_window_s, err, errlen) || rd(p, "judge.trunc_frac", &j->trunc_frac, err, errlen) ||
        rd(p, "judge.tone_audible_dbfs", &j->tone_audible_dbfs, err, errlen)) {
        return -1;
    }
    j->f_lo = k->f_at_tone_start;
    j->f_hi = k->f_at_ground;

    /* ---- trace ------------------------------------------------------------------------------- */
    if (trace && trace[0]) {
        snprintf(pl->trace_path, sizeof pl->trace_path, "%s", trace);
        char cpath[1100];
        snprintf(cpath, sizeof cpath, "%.*s.console.txt", (int)(strlen(trace) > 4 ? strlen(trace) - 4 : strlen(trace)), trace);
        pl->console = fopen(cpath, "w");
    }
    if (tw_trace_open(&pl->trace, (trace && trace[0]) ? trace : NULL, (int)dec) != 0) {
        snprintf(err, errlen, "cannot open the trace %s", trace ? trace : "");
        return -1;
    }
    tw_trace_header(&pl->trace, "t_s,agl_ft,vs_fpm,on_ground,box_on,running,armed,sensor_dark,tone_dbfs,tone_hz,voice,"
                                "words,boots,fw_hash_hi,fw_hash_lo");

    /* ---- every key read ---------------------------------------------------------------------- */
    char unused[512];
    if (tw_params_report_unused(p, unused, sizeof unused) > 0) {
        snprintf(err, errlen, "params: keys nobody reads:\n%s", unused);
        return -1;
    }
    pl->box_on = 0;
    return 0;
}

void tw_plant_destroy(tw_plant *pl)
{
    if (pl == NULL) {
        return;
    }
    if (pl->host && pl->fw) {
        pl->fw->destroy(pl->host);
        pl->host = NULL;
    }
    tw_trace_close(&pl->trace);
    wav_close(pl);
    if (pl->console) {
        fclose(pl->console);
        pl->console = NULL;
    }
    agl_judge_free(&pl->judge);
    free(pl->hist_h);
    free(pl->hist_v);
    free(pl->step_log);
    /* The firmware library stays loaded: its fibres and statics belong to this process until it ends. */
}

double tw_plant_dt(const tw_plant *pl) { return pl ? pl->dt : 0.0; }
double tw_plant_time(const tw_plant *pl) { return pl ? pl->t : 0.0; }

uint64_t tw_plant_trace_hash(const tw_plant *pl)
{
    if (pl == NULL) {
        return 0;
    }
    /* The plant's rows, then everything the firmware put out (console, I2S, UART TX, resets). */
    uint64_t fwh = (pl->host && pl->fw) ? pl->fw->trace_hash(pl->host) : 0u;
    return tw_fnv1a64(pl->trace.hash, &fwh, sizeof fwh);
}

int tw_plant_done(const tw_plant *pl) { (void)pl; return 0; }

/* =====================================================================================================================
 *  Stepping
 * ===================================================================================================================== */

/** @brief Height triggers, checked at the start of each step against the truth there. */
static void triggers(tw_plant *pl)
{
    double t = pl->t, h = agl_h_at(pl, t), vz = agl_v_at(pl, t);
    int descending = vz < 0.0 && !pl->ac.on_ground;
    if (pl->power_at_ft > 0.0 && !pl->power_done && descending && h <= pl->power_at_ft) {
        pl->power_done = 1;
        box_power_on(pl, t);
    }
    if (pl->blind_at_ft > 0.0 && !pl->blind_done && descending && h <= pl->blind_at_ft) {
        pl->blind_done = 1;
        pl->wire.blind = 1;
        pl->blind_until = (pl->blind_for_s > 0.0) ? t + pl->blind_for_s : -1.0;
        tw_plant_emit(&pl->sink, t, "inject", "blind", h);
    }
    if (pl->blind_done && pl->blind_until > 0.0 && t >= pl->blind_until) {
        pl->wire.blind = 0;
        pl->blind_until = -1.0;
        tw_plant_emit(&pl->sink, t, "inject", "blind_end", h);
    }
    if (pl->unplug_at_ft > 0.0 && !pl->unplug_done && descending && h <= pl->unplug_at_ft) {
        pl->unplug_done = 1;
        pl->wire.unplugged = 1;
        tw_plant_emit(&pl->sink, t, "inject", "unplug", h);
    }
    if (pl->brownout_at_ft > 0.0 && pl->brownouts_done == 0 && descending && h <= pl->brownout_at_ft) {
        pl->brownouts_done = 1;
        brownout(pl);
        pl->next_brownout = t + pl->brownout_every_s;
    } else if (pl->brownouts_done > 0 && pl->brownouts_done < pl->brownout_n && t >= pl->next_brownout) {
        pl->brownouts_done++;
        brownout(pl);
        pl->next_brownout = t + pl->brownout_every_s;
    }
}

/** @brief Log the truth of this step (one tone block). */
static void log_step(tw_plant *pl)
{
    if (pl->steps >= pl->cap_step) {
        int64_t cap = pl->cap_step ? pl->cap_step * 2 : (1 << 16);
        agl_step_t *a = (agl_step_t *)realloc(pl->step_log, (size_t)cap * sizeof(agl_step_t));
        if (a == NULL) {
            pl->n_overflow++;
            return;
        }
        pl->step_log = a;
        pl->cap_step = cap;
    }
    agl_step_t *s = &pl->step_log[pl->steps];
    double t = pl->t;
    s->h = (float)agl_h_at(pl, t);
    s->v = (float)agl_v_at(pl, t);
    s->ground_s  = pl->ac.on_ground ? (float)(t - pl->ac.t_ground) : 0.0f;
    if (pl->ac.on_ground && pl->ac.t_ground > t) s->ground_s = 0.0f;
    s->dark_s    = (pl->dark_since >= 0.0 && pl->box_on) ? (float)(t - pl->dark_since) : 0.0f;
    if (s->dark_s < 0.0f) s->dark_s = 0.0f;
    s->box_ready = (uint8_t)(pl->box_on && pl->box_ready);
    s->acq_ready = (uint8_t)(s->box_ready && pl->n_boots > 0 &&
                             (t - pl->boots[pl->n_boots - 1].t_running) >= pl->t_acq_s);
    s->armed     = (uint8_t)pl->armed;
    s->live      = (uint8_t)sensor_live(pl, t);
}

int tw_plant_step(tw_plant *pl)
{
    if (pl == NULL || pl->fw == NULL) {
        return -1;
    }
    /* ---- the truth log starts with the state at t = 0 ----------------------------------------- */
    if (pl->steps == 0 && pl->n_hist == 0) {
        pl->hist_h = (float *)malloc((size_t)(1 << 20) * sizeof(float));
        pl->hist_v = (float *)malloc((size_t)(1 << 20) * sizeof(float));
        if (pl->hist_h == NULL || pl->hist_v == NULL) {
            return -1;
        }
        pl->cap_hist  = 1 << 20;
        pl->hist_h[0] = (float)pl->ac.h;
        pl->hist_v[0] = (float)pl->ac.v;
        pl->n_hist    = 1;
    }
    /* ---- the box starts with power unless a height powers it ------------------------------ */
    if (pl->steps == 0 && !(pl->power_at_ft > 0.0)) {
        if (box_power_on(pl, 0.0) != 0) {
            return -1;
        }
    }
    double t1 = pl->t + pl->dt;
    agl_ac_advance(&pl->ac, pl->t);
    triggers(pl);
    log_step(pl);

    /* ---- the firmware to the end of the step ------------------------------------------------ */
    agl_ac_advance(&pl->ac, t1);
    if (pl->box_on && pl->host) {
        uint64_t fw_us = (uint64_t)llround((t1 - pl->fw_t0) * 1e6);
        if (pl->fw->run_until(pl->host, fw_us) != 0) {
            return -1;
        }
    }
    /* Every DMA buffer that started playing before t1 has been handed over by now (the host hands each one over at
     * its play start). Time before t1 that no buffer covers is time the channel was not playing: disabled by the
     * firmware, or the box unpowered. The DAC is silent then, and the listener hears silence, not the last buffer. */
    agl_judge_advance_to(&pl->judge, (int64_t)llround(t1 * pl->judge.fs));
    if (pl->want_wav) {
        wav_open(pl);
        wav_silence_to(pl, (int64_t)llround(t1 * pl->judge.fs));
    }
    pl->steps++;
    pl->t = (double)pl->steps * pl->dt;

    /* ---- the trace row ----------------------------------------------------------------------- */
    const agl_judge_t *j = &pl->judge;
    int64_t b = j->n_blk - 1;
    uint64_t fwh = (pl->host && pl->fw) ? pl->fw->trace_hash(pl->host) : 0u;
    double row[15] = {
        pl->t, agl_h_at(pl, pl->t), agl_v_at(pl, pl->t) * FPM, (double)pl->ac.on_ground, (double)pl->box_on,
        (double)pl->box_ready, (double)pl->armed, (double)(pl->dark_since >= 0.0),
        b >= 0 ? j->blk_db[b] : -200.0, b >= 0 ? j->blk_hz[b] : 0.0, b >= 0 ? j->blk_voice[b] : 0.0,
        (double)j->n_heard, (double)pl->n_boots, (double)(fwh >> 32), (double)(fwh & 0xFFFFFFFFu)
    };
    tw_trace_row(&pl->trace, row, 15);
    for (int i = 0; i < 15; ++i) {
        if (!isfinite(row[i])) {
            return -2;
        }
    }
    return 0;
}

/* ---- no joints, no link: the box talks to nothing but its sensor and its DAC ------------------------------------- */
int tw_plant_joint_count(const tw_plant *pl) { (void)pl; return 0; }
int tw_plant_step_joints(tw_plant *pl, const double *q, const double *qd, double *tau_out, int n)
{
    (void)pl; (void)q; (void)qd; (void)tau_out; (void)n;
    return -1;
}
int tw_plant_get_joint(const tw_plant *pl, int i, double *q, double *qd, double *tau)
{
    (void)pl; (void)i; (void)q; (void)qd; (void)tau;
    return -1;
}
int tw_plant_joint_props(const tw_plant *pl, int i, double *out) { (void)pl; (void)i; (void)out; return -1; }
int tw_plant_link_tx(tw_plant *pl, const uint8_t *bytes, int n) { (void)pl; (void)bytes; (void)n; return -1; }
int tw_plant_link_rx(tw_plant *pl, uint8_t *out, int cap) { (void)pl; (void)out; (void)cap; return 0; }

void tw_plant_set_event_sink(tw_plant *pl, tw_plant_event_fn fn, void *user)
{
    if (pl == NULL) {
        return;
    }
    pl->sink.fn = fn;
    pl->sink.user = user;
}

int tw_plant_info(const tw_plant *pl, const char *key, char *out, size_t cap)
{
    (void)pl;
    if (key == NULL || out == NULL) {
        return -1;
    }
    /* One firmware host per process: its statics and its fibres belong to the process. */
    if (strcmp(key, HIL_TWIN_INFO_OWN_PROCESS) == 0) {
        return tw_plant_info_put(out, cap, "1");
    }
    return -1;
}

/* =====================================================================================================================
 *  Commands and named values
 * ===================================================================================================================== */

int tw_plant_command(tw_plant *pl, const char *name, double value)
{
    (void)value;
    if (pl == NULL || name == NULL) {
        return TW_PLANT_CMD_UNKNOWN;
    }
    if (strcmp(name, "brownout") == 0) {
        brownout(pl);
        return TW_PLANT_CMD_OK;
    }
    return TW_PLANT_CMD_UNKNOWN;
}

int tw_plant_set_scalar(tw_plant *pl, const char *name, double value)
{
    if (pl == NULL || name == NULL || !isfinite(value)) {
        return -1;
    }
    /* ---- the phase program ----------------------------------------------------------------- */
    int n = -1, consumed = 0;
    char field[8] = { 0 };
    if (sscanf(name, "ac.p%d.%7[a-z]%n", &n, field, &consumed) == 2 && name[consumed] == '\0' && n >= 0 && n < AGL_AC_MAX_PHASES) {
        int f = strcmp(field, "kind") == 0 ? 0 : strcmp(field, "a") == 0 ? 1 : strcmp(field, "b") == 0 ? 2
              : strcmp(field, "c") == 0 ? 3 : -1;
        return agl_ac_set_phase(&pl->ac, n, f, value);
    }
    /* ---- the start of the flight: only before the first step ----------------------------------- */
    if (strcmp(name, "ac.h0_ft") == 0 || strcmp(name, "ac.v0_fpm") == 0) {
        if (pl->steps != 0 || pl->n_hist != 0 || value < (strcmp(name, "ac.h0_ft") == 0 ? 0.0 : -1e5)) {
            return -1;
        }
        double h0 = strcmp(name, "ac.h0_ft") == 0 ? value : pl->ac.h;
        double v0 = strcmp(name, "ac.v0_fpm") == 0 ? value / FPM : pl->ac.v;
        agl_ac_t keep = pl->ac;
        if (agl_ac_init(&pl->ac, h0, v0, keep.accel_fps2, keep.td_fps, keep.step_s) != 0) {
            pl->ac = keep;
            return -1;
        }
        memcpy(pl->ac.ph, keep.ph, sizeof keep.ph);
        pl->ac.n_ph = keep.n_ph;
        pl->ac.on_step = keep.on_step;
        pl->ac.ctx = keep.ctx;
        pl->ac.climb_fps = keep.climb_fps;
        return 0;
    }
    agl_wire_t *w = &pl->wire;
    if (strcmp(name, "surface.reach_ft") == 0 && value > 0.0) { w->reach_ft = value; return 0; }
    if (strcmp(name, "sensor.lost_cm") == 0 && value >= 0.0 && value <= 16383.0) { w->lost_cm = (int)value; return 0; }
    if (strcmp(name, "sensor.pre_mode") == 0 && (value == 0.0 || value == 1.0)) { w->pre_mode = (int)value; return 0; }
    if (strcmp(name, "box.power_at_ft") == 0 && value >= 0.0 && pl->steps == 0) { pl->power_at_ft = value; return 0; }
    if (strcmp(name, "recorder.dump") == 0 && (value == 0.0 || value == 1.0)) { pl->dump_flog = (int)value; return 0; }
    if (strcmp(name, "recorder.wav") == 0 && (value == 0.0 || value == 1.0) && pl->steps == 0) { pl->want_wav = (int)value; return 0; }
    if (strcmp(name, "fault.blind") == 0) { w->blind = value != 0.0; tw_plant_emit(&pl->sink, pl->t, "inject", name, value); return 0; }
    if (strcmp(name, "fault.blind_at_ft") == 0 && value >= 0.0) { pl->blind_at_ft = value; return 0; }
    if (strcmp(name, "fault.blind_for_s") == 0 && value >= 0.0) { pl->blind_for_s = value; return 0; }
    if (strcmp(name, "fault.garbage") == 0) { w->garbage = value != 0.0; tw_plant_emit(&pl->sink, pl->t, "inject", name, value); return 0; }
    if (strcmp(name, "fault.stuck_cm") == 0 && value >= 0.0 && value <= 16383.0) {
        w->stuck_cm = (int)value;
        tw_plant_emit(&pl->sink, pl->t, "inject", name, value);
        return 0;
    }
    if (strcmp(name, "fault.byte_loss") == 0 && value >= 0.0 && value <= 1.0) { w->byte_loss_p = value; return 0; }
    if (strcmp(name, "fault.unplug") == 0) {
        if (value != 0.0) {
            w->unplugged = 1;
        } else if (w->unplugged) {
            /* Plugged back: the sensor gets power again and starts up. */
            w->unplugged = 0;
            int on = w->powered;
            w->powered = 0;
            agl_wire_set_power(w, on, pl->t);
        }
        tw_plant_emit(&pl->sink, pl->t, "inject", name, value);
        return 0;
    }
    if (strcmp(name, "fault.unplug_at_ft") == 0 && value >= 0.0) { pl->unplug_at_ft = value; return 0; }
    if (strcmp(name, "fault.brownout_at_ft") == 0 && value >= 0.0) {
        pl->brownout_at_ft = value;
        if (pl->brownout_n == 0) pl->brownout_n = 1;
        return 0;
    }
    if (strcmp(name, "fault.brownouts_n") == 0 && value >= 1.0 && value == floor(value)) { pl->brownout_n = (int)value; return 0; }
    if (strcmp(name, "fault.brownout_every_s") == 0 && value >= 0.0) { pl->brownout_every_s = value; return 0; }
    return -1;
}

int tw_plant_get_scalar(const tw_plant *pl, const char *name, double *out)
{
    if (pl == NULL || name == NULL || out == NULL) {
        return -1;
    }
    double t = pl->t;
    const agl_judge_t *j = &pl->judge;
    int64_t b = j->n_blk - 1;
    if (strcmp(name, "agl_ft") == 0) { *out = agl_h_at(pl, t); return 0; }
    if (strcmp(name, "vs_fpm") == 0) { *out = agl_v_at(pl, t) * FPM; return 0; }
    if (strcmp(name, "on_ground") == 0) { *out = pl->ac.on_ground; return 0; }
    if (strcmp(name, "sensor_dark") == 0) { *out = pl->dark_since >= 0.0; return 0; }
    if (strcmp(name, "armed") == 0) { *out = pl->armed; return 0; }
    if (strcmp(name, "box_on") == 0) { *out = pl->box_on; return 0; }
    if (strcmp(name, "fw.tone_dbfs") == 0) { *out = b >= 0 ? j->blk_db[b] : -200.0; return 0; }
    if (strcmp(name, "fw.tone_hz") == 0) { *out = b >= 0 ? j->blk_hz[b] : 0.0; return 0; }
    if (strcmp(name, "fw.voice") == 0) { *out = b >= 0 ? j->blk_voice[b] : 0.0; return 0; }
    if (strcmp(name, "fw.running") == 0) { *out = pl->box_ready; return 0; }
    if (strcmp(name, "fw.boots") == 0) { *out = pl->n_boots; return 0; }
    return -1;
}

int tw_plant_metric(const tw_plant *pl, int i, const char **name, double *value)
{
    if (pl == NULL) {
        return agl_metric_count;
    }
    /* The verdict is taken over the run as it stands, once per step count. */
    if (pl->judged_at != pl->steps) {
        agl_verdict((tw_plant *)pl);
    }
    if (i >= 0 && i < agl_metric_count) {
        if (name) *name = agl_metric_items[i].name;
        if (value) *value = pl->metric_v[i];
    }
    return agl_metric_count;
}
