/**
 * @file    sf30_wire.c
 * @brief   The SF30/C reading model and its serial line (sf30_wire.h).
 */
#include "sf30_wire.h"

#include <math.h>
#include <string.h>

/** @brief Feet to centimetres. */
#define FT_TO_CM 30.48

/** @brief Largest value the 14-bit "Distance over Serial" field can carry. */
#define WIRE_MAX_CODE 16383

/** @brief Nearest separation at which the sensor tells two targets apart, ft: "objects must be separated by
 *         approximately five meters or more for separate return signals to be recognized" ([REF-001] p22, 8.1);
 *         5 m = 16.4 ft. A window echo and a ground nearer than this merge into one return (the ground's). */
#define PULSE_SEP_FT (5.0 / 0.3048)

/* Stream ids: one independent noise stream per source (CODING_RULES). */
enum {
    STREAM_NOISE  = 101,
    STREAM_LOST   = 102,
    STREAM_GARB   = 103,
    STREAM_LOSS   = 104,
    STREAM_RAGGED = 105,
    STREAM_SLEEP  = 106,
    STREAM_ECHO   = 107    /* the window echo (card WHY1): its own stream, so the others draw as before */
};

/** @brief One 8N1 symbol at @p baud, rounded up to whole ns as the host does. */
static uint64_t symbol_ns(uint32_t baud)
{
    uint64_t bit = (1000000000ull + baud - 1u) / baud;
    return 10u * bit;
}

void agl_wire_reset(agl_wire_t *w, uint64_t seed)
{
    if (w == NULL) {
        return;
    }
    tw_rng_seed(&w->rng_noise, seed, STREAM_NOISE);
    tw_rng_seed(&w->rng_lost, seed, STREAM_LOST);
    tw_rng_seed(&w->rng_garb, seed, STREAM_GARB);
    tw_rng_seed(&w->rng_loss, seed, STREAM_LOSS);
    tw_rng_seed(&w->rng_ragged, seed, STREAM_RAGGED);
    tw_rng_seed(&w->rng_sleep, seed, STREAM_SLEEP);
    tw_rng_seed(&w->rng_echo, seed, STREAM_ECHO);
    w->t_origin_ns   = 0.0;
    w->k_next        = 0;
    w->fail_run      = 0;
    w->have_good     = 0;
    w->q_head        = 0;
    w->q_len         = 0;
    w->last_out_ns   = 0;
    w->t_last_return = -1.0;
    w->t_last_unclean = 0.0;
    w->t_dark_since  = 0.0;
    w->dark_injected = 0;
}

/** @brief Plant ns of frame k from the current origin. */
static uint64_t frame_ns(const agl_wire_t *w, int64_t k)
{
    return (uint64_t)llround(w->t_origin_ns + (double)k * 1e9 / w->rate_hz);
}

/** @brief Append one byte (times arrive in order; a full queue drops it). */
static void push(agl_wire_t *w, uint64_t t_ns, uint8_t value, uint8_t flags, uint32_t baud)
{
    if (w->q_len >= AGL_WIRE_Q) {
        return;                            /* cannot happen at <= 2 frames ahead */
    }
    fwhost_uart_byte_t *b = &w->q[(w->q_head + w->q_len) % AGL_WIRE_Q];
    b->start_ns = t_ns;
    b->baud     = baud;
    b->value    = value;
    b->flags    = flags;
    w->q_len++;
}

void agl_wire_set_power(agl_wire_t *w, int on, double t_s)
{
    if (w == NULL) {
        return;
    }
    int was = w->powered && !w->unplugged;
    w->powered = on ? 1 : 0;
    int now = w->powered && !w->unplugged;
    if (now && !was) {
        /* Power came back: the sensor starts its frames after its start-up
         * delay. The line already holds at most one frame slot of filler
         * ahead of now; the new frames start after it, so the line stays in
         * time order (a shift of at most one symbol past that filler). */
        w->power_t = t_s;
        double origin = (t_s + w->startup_s) * 1e9;
        uint64_t last = w->last_out_ns;
        if (w->q_len > 0) {
            uint64_t tail = w->q[(w->q_head + w->q_len - 1) % AGL_WIRE_Q].start_ns;
            if (tail > last) {
                last = tail;
            }
        }
        double floor_ns = (double)last + (double)symbol_ns(w->baud);
        w->t_origin_ns = (origin > floor_ns) ? origin : floor_ns;
        w->k_next      = 0;
        w->fail_run    = 0;
        w->have_good   = 0;
        /* The start-up delay has no frame slots (the first frame is at its end), so the observer is told here that
         * the line is dark from now: the box that boots into it hears nothing until the first frame. */
        if (w->on_frame != NULL) {
            w->on_frame(w->height_ctx, t_s, 0, 0, 0);
        }
    }
}

/** @brief A byte value 0..255 from the garbage stream. */
static uint8_t garb_byte(agl_wire_t *w)
{
    return (uint8_t)(tw_rng_next(&w->rng_garb) & 0xFFu);
}

/** @brief Generate frame slot k_next and everything on the line until the next. */
static void gen_frame(agl_wire_t *w)
{
    uint64_t sym  = symbol_ns(w->baud);
    int64_t  k    = w->k_next++;
    uint64_t t0   = frame_ns(w, k);
    uint64_t t1   = frame_ns(w, k + 1);
    double   t_s  = (double)t0 / 1e9;
    w->frames++;

    /* ---- a silent sensor: unpowered, unplugged, or still starting up ------ */
    int live = w->powered && !w->unplugged && t_s >= w->power_t + w->startup_s - 1e-12;
    if (!live) {
        /* Filler at a baud the driver is not set to: counted as unrouted by
         * the host, never delivered (see sf30_wire.h). */
        push(w, t0, 0x00u, 0u, w->baud + 1u);
        w->frames_silent++;
        w->filler++;
        if (w->on_frame != NULL) {
            w->on_frame(w->height_ctx, t_s, 0, 0, w->unplugged);
        }
        return;
    }

    /* ---- the reading ------------------------------------------------------- */
    double range_ft = 0.0, reach_ft = 0.0;
    int surface = 1;
    if (w->range != NULL) {
        /* The 3-D flight (card SIM2): the slant range along the beam to the terrain, and the reach there. */
        surface = w->range(w->height_ctx, t_s, &range_ft, &reach_ft);
    } else {
        /* The vertical beam over one flat surface (the original plant, unchanged). */
        double h = w->height(w->height_ctx, t_s);
        range_ft = h + w->mount_ft;
        reach_ft = w->reach_ft;
    }
    int has_return  = surface && !w->blind && range_ft * FT_TO_CM <= (double)w->max_cm && range_ft <= reach_ft;
    if (has_return && w->ragged_ft > 0.0 && range_ft > reach_ft - w->ragged_ft) {
        /* Returns thin out toward the surface's reach: the chance of a miss
         * rises linearly across the band. */
        double p_fail = (range_ft - (reach_ft - w->ragged_ft)) / w->ragged_ft;
        if (tw_rng_uniform(&w->rng_ragged) < p_fail) {
            has_return = 0;
        }
    }

    /* ---- the window's own reflection (card WHY1) ----------------------------
     * Last-return mode reports the farthest target, so the window shows only when the ground gives nothing; in
     * first-return mode the window also wins over a ground farther than the pulse separation (a nearer ground merges
     * with it into one return). Drawn only when the echo is switched on and could show, so runs without it draw
     * exactly the numbers they always drew. */
    int echo = 0;
    if (w->echo_p > 0.0) {
        int could_show = !has_return || (w->echo_first && range_ft > PULSE_SEP_FT);
        if (could_show && tw_rng_uniform(&w->rng_echo) < w->echo_p) {
            echo = 1;
        }
    }
    int cm;
    if (echo) {
        /* The sensor measured something (its window): a reading, not a failure, so the lost-signal count restarts. */
        cm = w->echo_cm;
        w->fail_run = 0;
        w->frames_echo++;
        has_return = 0;            /* not the ground: the box sees no real return in this frame */
    } else if (has_return) {
        double e = (2.0 * tw_rng_uniform(&w->rng_noise) - 1.0) * w->accuracy_cm;
        cm = (int)lround(range_ft * FT_TO_CM + e);
        w->fail_run     = 0;
        w->last_good_cm = cm;
        w->have_good    = 1;
        w->frames_return++;
    } else {
        w->fail_run++;
        if (w->fail_run <= w->lost_confirm_n) {
            if (w->pre_mode == 1) {
                cm = (int)lround(w->err_lo_cm + tw_rng_uniform(&w->rng_lost) * (w->err_hi_cm - w->err_lo_cm));
            } else {
                cm = w->have_good ? w->last_good_cm : w->lost_cm;
            }
            w->frames_err++;
        } else {
            cm = w->lost_cm;
            w->frames_lost++;
        }
    }
    /* A stuck line repeats one pattern whatever the sensor says. */
    int real_return = has_return;
    if (w->stuck_cm > 0) {
        cm = w->stuck_cm;
        real_return = 0;
    }
    if (cm < 0) {
        cm = 0;
    } else if (cm > WIRE_MAX_CODE) {
        cm = WIRE_MAX_CODE;
    }
    int clean = real_return && !w->garbage && !(w->byte_loss_p > 0.0);

    /* ---- the two bytes, each subject to corruption and loss ----------------- */
    uint8_t v[2] = { (uint8_t)(0x80u | ((unsigned)cm >> 7)), (uint8_t)((unsigned)cm & 0x7Fu) };
    for (int j = 0; j < 2; ++j) {
        uint8_t val = v[j], flags = 0u;
        if (w->garbage && tw_rng_uniform(&w->rng_garb) < w->garb_corrupt_p) {
            val = garb_byte(w);
            if (tw_rng_uniform(&w->rng_garb) < w->garb_frame_err_p) {
                flags |= FWHOST_UART_FRAME_ERR;
            }
            w->corrupted++;
        }
        if (w->byte_loss_p > 0.0 && tw_rng_uniform(&w->rng_loss) < w->byte_loss_p) {
            w->dropped++;
            continue;
        }
        push(w, t0 + (uint64_t)j * sym, val, flags, w->baud);
    }

    /* ---- garbage pairs in the idle gap before the next frame ----------------- */
    if (w->garbage && w->garb_pairs_hz > 0.0) {
        double lam = w->garb_pairs_hz / w->rate_hz;
        int    n   = (int)floor(lam);
        if (tw_rng_uniform(&w->rng_garb) < lam - floor(lam)) {
            n++;
        }
        uint64_t g0 = t0 + 3u * sym, g1 = (t1 > 3u * sym) ? t1 - 3u * sym : t1;
        if (n > 0 && g1 > g0 + (uint64_t)n * 3u * sym) {
            double slot = (double)(g1 - g0) / (double)n;
            for (int i = 0; i < n; ++i) {
                /* Each pair sits at a random place inside its own slot, so
                 * pairs never overlap and stay in time order. */
                double off = (double)i * slot + tw_rng_uniform(&w->rng_garb) * (slot - 3.0 * (double)sym);
                uint64_t tg = g0 + (uint64_t)off;
                int gcm = (int)lround(w->garb_lo_cm + tw_rng_uniform(&w->rng_garb) * (w->garb_hi_cm - w->garb_lo_cm));
                if (gcm < 0) gcm = 0;
                if (gcm > WIRE_MAX_CODE) gcm = WIRE_MAX_CODE;
                push(w, tg, (uint8_t)(0x80u | ((unsigned)gcm >> 7)), 0u, w->baud);
                push(w, tg + sym, (uint8_t)((unsigned)gcm & 0x7Fu), 0u, w->baud);
                w->garb_pairs++;
            }
        }
    }

    if (w->on_frame != NULL) {
        int injected = w->blind || w->stuck_cm > 0;
        w->on_frame(w->height_ctx, t_s, real_return, clean, injected);
    }
}

int agl_wire_next(agl_wire_t *w, uint64_t after_ns, fwhost_uart_byte_t *out)
{
    if (w == NULL || out == NULL || !(w->rate_hz > 0.0) || w->baud == 0u) {
        return 0;
    }
    for (int guard = 0; guard < 100000; ++guard) {
        /* Bytes the host has moved past were missed (no driver yet, a reset). */
        while (w->q_len > 0 && w->q[w->q_head].start_ns < after_ns) {
            w->q_head = (w->q_head + 1) % AGL_WIRE_Q;
            w->q_len--;
        }
        if (w->q_len > 0) {
            *out = w->q[w->q_head];
            if (out->start_ns > w->last_out_ns) {
                w->last_out_ns = out->start_ns;
            }
            return 1;
        }
        gen_frame(w);
    }
    return 0;   /* unreachable: every frame slot puts at least one byte or filler */
}

int agl_wire_sleep_filter(agl_wire_t *w, fwhost_uart_byte_t *b)
{
    if (w == NULL || b == NULL) {
        return 1;
    }
    /* A byte landing while the chip sleeps may be mangled by the wake edge. */
    if (w->sleep_corrupt_p > 0.0 && tw_rng_uniform(&w->rng_sleep) < w->sleep_corrupt_p) {
        b->value  = (uint8_t)(tw_rng_next(&w->rng_sleep) & 0xFFu);
        b->flags |= FWHOST_UART_FRAME_ERR;
        w->sleep_corrupted++;
    }
    return 1;
}
