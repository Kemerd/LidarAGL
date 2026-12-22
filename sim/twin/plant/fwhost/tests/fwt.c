/**
 * @file    fwt.c
 * @brief   Test world implementation: SF30/C wire model, captures, flight
 *          recorder decoding with the firmware's own codec, signal measurements.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>

#include "fwt.h"
#include "config.h"

/* ==========================================================================
 *  SF30/C wire model (sources: README.md, "Test world")
 * ========================================================================== */

/** Range the SF30/C reports at most: 100 m (sensor_profile.c max_range_ft). */
#define FWT_SF30_MAX_CM       10000

/** One 8N1 symbol at SF30C_BAUD, rounded up to whole ns like the host UART. */
#define FWT_BIT_NS            ((1000000000ull + SF30C_BAUD - 1u) / SF30C_BAUD)
#define FWT_SYMBOL_NS         (10u * FWT_BIT_NS)

/** @brief  Wire start time of frame @p k (frame 0 at power-on). */
static uint64_t frame_start_ns(uint64_t k)
{
    return (k * 1000000000ull) / FWT_SF30_RATE_HZ;
}

/** @brief  The distance the sensor reports for frame @p k, in cm. */
static int frame_cm(const fwt_world_t *w, uint64_t k)
{
    double t_s     = (double)frame_start_ns(k) / 1e9;
    /* A scripted blind stretch: no return, so the lost-signal value. */
    if (w->blind_t1_s > w->blind_t0_s && w->blind_t0_s >= 0.0 &&
        t_s >= w->blind_t0_s && t_s < w->blind_t1_s) {
        return SF30_LOST_SIGNAL_CM;
    }
    double range_m = (fwt_agl_at(w, t_s) + w->mount_ft) * 0.3048;
    /* Centimetre resolution; beyond the rated range the lost-signal value. */
    long cm = lround(range_m * 100.0);
    if (cm < 0) {
        cm = 0;
    }
    if (cm > FWT_SF30_MAX_CM) {
        cm = SF30_LOST_SIGNAL_CM;
    }
    return (int)cm;
}

/** @brief  Whether frame @p k is the first frame at or after an injected
 *          framing-error time of the scenario. */
static bool frame_has_frame_err(const fwt_world_t *w, uint64_t k)
{
    for (size_t i = 0; i < w->n_frame_err && i < FWT_MAX_FRAME_ERRS; ++i) {
        double t = w->frame_err_t_s[i];
        if (!(t >= 0.0)) {
            continue;                      /* NaN or negative: not a time      */
        }
        /* First frame whose start is >= t: ceil(t * rate). */
        uint64_t k_err = (uint64_t)ceil(t * (double)FWT_SF30_RATE_HZ);
        if (k_err == k) {
            return true;
        }
    }
    return false;
}

/** @brief  fwhost_world_t.uart_rx_next: the next SF30 byte at or after @p after_ns. */
static bool cb_uart_rx_next(void *ctx, int port, uint64_t after_ns, fwhost_uart_byte_t *out)
{
    fwt_world_t *w = (fwt_world_t *)ctx;
    if (w == NULL || out == NULL || port != 1 || w->sensor_dead) {
        return false;                      /* only UART1 has a sensor wired */
    }
    /* Start one frame early so a frame straddling after_ns is not skipped. */
    uint64_t k = (after_ns * FWT_SF30_RATE_HZ) / 1000000000ull;
    if (k > 0u) {
        --k;
    }
    for (;; ++k) {
        uint64_t t0 = frame_start_ns(k);
        for (unsigned j = 0; j < 2u; ++j) {
            uint64_t t = t0 + (uint64_t)j * FWT_SYMBOL_NS;
            if (t < after_ns) {
                continue;
            }
            /* "Distance over Serial": high byte (bit 7 set) then low byte. */
            int cm = frame_cm(w, k);
            out->start_ns = t;
            out->baud     = SF30C_BAUD;
            out->value    = (j == 0u) ? (uint8_t)(0x80u | ((unsigned)cm >> 7))
                                      : (uint8_t)((unsigned)cm & 0x7Fu);
            /* An injected framing error lands on the frame's high byte. */
            out->flags    = (j == 0u && frame_has_frame_err(w, k)) ? FWHOST_UART_FRAME_ERR : 0u;
            return true;
        }
    }
}

/* ==========================================================================
 *  Capture callbacks
 * ========================================================================== */

static void cb_uart_tx(void *ctx, int port, uint64_t start_ns, uint8_t byte)
{
    (void)start_ns;
    fwt_world_t *w = (fwt_world_t *)ctx;
    if (w == NULL || port != 1) {
        return;
    }
    w->uart_tx_bytes++;
    if (w->uart_tx_text_len + 1u < sizeof w->uart_tx_text) {
        w->uart_tx_text[w->uart_tx_text_len++] = (byte >= 32u && byte < 127u) ? (char)byte : '.';
        w->uart_tx_text[w->uart_tx_text_len]   = '\0';
    }
}

static void cb_i2s_out(void *ctx, uint64_t t_us, const int16_t *lr, size_t frames,
                       uint32_t sample_rate)
{
    fwt_world_t *w = (fwt_world_t *)ctx;
    if (w == NULL || lr == NULL) {
        return;
    }
    if (w->n_frames + frames > w->cap_frames || w->n_bufs >= w->cap_bufs) {
        fprintf(stderr, "fwt: I2S capture full (%zu frames); raise the run length\n", w->n_frames);
        exit(4);
    }
    fwt_abuf_t *b = &w->bufs[w->n_bufs++];
    b->t_us   = t_us;
    b->first  = (uint32_t)w->n_frames;
    b->frames = (uint32_t)frames;
    b->rate   = sample_rate;
    memcpy(&w->lr[2u * w->n_frames], lr, frames * 2u * sizeof(int16_t));
    w->n_frames += frames;
}

static bool cb_usj_host_present(void *ctx, uint64_t t_us)
{
    (void)t_us;
    fwt_world_t *w = (fwt_world_t *)ctx;
    return w != NULL && w->usj_host;
}

static void cb_log_line(void *ctx, uint64_t t_us, const char *line)
{
    fwt_world_t *w = (fwt_world_t *)ctx;
    if (w == NULL || line == NULL) {
        return;
    }
    size_t n = strlen(line);
    if (w->n_lines >= w->cap_lines || w->pool_len + n + 1u > w->pool_cap) {
        fprintf(stderr, "fwt: console capture full\n");
        exit(4);
    }
    /* v1.70: the updater's hand-over (src/fwh_ota.c prints it as it restarts
     * into the flight program) is where that boot's program, and its clock,
     * start; the reset that began the chain stays in t_us.                 */
    if (w->n_resets > 0u && strstr(line, "[fwhost] updater (model): ") != NULL &&
        strstr(line, "esp_restart") != NULL) {
        w->resets[w->n_resets - 1u].t_prog_us = t_us;
    }
    w->lines[w->n_lines].t_us = t_us;
    w->lines[w->n_lines].off  = (uint32_t)w->pool_len;
    memcpy(&w->pool[w->pool_len], line, n + 1u);
    w->pool_len += n + 1u;
    w->n_lines++;
    if (w->echo) {
        printf("  %10.3f | %s\n", (double)t_us / 1e6, line);
    }
    if (w->watch != NULL && !w->watch_hit && strstr(line, w->watch) != NULL) {
        w->watch_hit  = true;
        w->watch_t_us = t_us;
    }
}

static void cb_on_reset(void *ctx, uint64_t t_us, fwhost_reset_kind_t kind, int reason)
{
    fwt_world_t *w = (fwt_world_t *)ctx;
    if (w == NULL || w->n_resets >= FWT_MAX_RESETS) {
        fprintf(stderr, "fwt: too many resets\n");
        exit(4);
    }
    w->resets[w->n_resets].t_us      = t_us;
    w->resets[w->n_resets].kind      = kind;
    w->resets[w->n_resets].reason    = reason;
    /* The program starts at the reset unless an updater runs first (below). */
    w->resets[w->n_resets].t_prog_us = t_us;
    w->n_resets++;
}

/* ==========================================================================
 *  World lifetime
 * ========================================================================== */

void fwt_world_init(fwt_world_t *w, double max_s)
{
    if (w == NULL || !(max_s > 0.0)) {
        fprintf(stderr, "fwt_world_init: bad arguments\n");
        exit(4);
    }
    memset(w, 0, sizeof *w);
    w->mount_ft   = MOUNT_OFFSET_FALLBACK_FT;
    w->blind_t0_s = -1.0;          /* no blind stretch unless a case scripts one */
    w->blind_t1_s = -1.0;
    /* FWT_ECHO in the environment prints the chip's console as it runs. */
    w->echo       = getenv("FWT_ECHO") != NULL;
    /* Captures sized for the run: audio at SAMPLE_RATE, console generously. */
    w->cap_frames = (size_t)(max_s * SAMPLE_RATE) + 16000u;
    w->cap_bufs   = (size_t)(max_s * 200.0) + 1000u;
    w->cap_lines  = 200000u;
    w->pool_cap   = 16u * 1024u * 1024u;
    w->lr    = (int16_t *)malloc(w->cap_frames * 2u * sizeof(int16_t));
    w->bufs  = (fwt_abuf_t *)malloc(w->cap_bufs * sizeof(fwt_abuf_t));
    w->lines = (fwt_line_t *)malloc(w->cap_lines * sizeof(fwt_line_t));
    w->pool  = (char *)malloc(w->pool_cap);
    if (w->lr == NULL || w->bufs == NULL || w->lines == NULL || w->pool == NULL) {
        fprintf(stderr, "fwt_world_init: out of memory\n");
        exit(4);
    }
}

void fwt_world_free(fwt_world_t *w)
{
    if (w == NULL) {
        return;
    }
    free(w->lr);
    free(w->bufs);
    free(w->lines);
    free(w->pool);
    memset(w, 0, sizeof *w);
}

void fwt_profile_add(fwt_world_t *w, double t_s, double agl_ft)
{
    if (w == NULL || w->n_prof >= FWT_MAX_PROFILE ||
        (w->n_prof > 0u && t_s < w->prof[w->n_prof - 1u].t_s)) {
        fprintf(stderr, "fwt_profile_add: bad knot (%.3f s, %.1f ft)\n", t_s, agl_ft);
        exit(4);
    }
    w->prof[w->n_prof].t_s    = t_s;
    w->prof[w->n_prof].agl_ft = agl_ft;
    w->n_prof++;
}

double fwt_agl_at(const fwt_world_t *w, double t_s)
{
    if (w == NULL || w->n_prof == 0u) {
        return 0.0;
    }
    if (t_s <= w->prof[0].t_s) {
        return w->prof[0].agl_ft;
    }
    for (size_t i = 1; i < w->n_prof; ++i) {
        const fwt_point_t *a = &w->prof[i - 1u], *b = &w->prof[i];
        if (t_s <= b->t_s) {
            double span = b->t_s - a->t_s;
            double f = (span > 0.0) ? (t_s - a->t_s) / span : 1.0;
            return a->agl_ft + f * (b->agl_ft - a->agl_ft);
        }
    }
    return w->prof[w->n_prof - 1u].agl_ft;
}

fwhost_world_t fwt_world_bind(fwt_world_t *w)
{
    fwhost_world_t hw;
    memset(&hw, 0, sizeof hw);
    hw.ctx              = w;
    hw.uart_rx_next     = cb_uart_rx_next;
    hw.uart_tx          = cb_uart_tx;
    hw.sleep_rx_filter  = NULL;            /* no cited effect of sleep on RX bytes */
    hw.i2s_out          = cb_i2s_out;
    hw.gpio_grounded    = NULL;            /* config button never pressed        */
    hw.usj_host_present = cb_usj_host_present;
    hw.log_line         = cb_log_line;
    hw.on_reset         = cb_on_reset;
    return hw;
}

/* ==========================================================================
 *  Console helpers
 * ========================================================================== */

const char *fwt_line_text(const fwt_world_t *w, size_t i)
{
    return (w != NULL && i < w->n_lines) ? &w->pool[w->lines[i].off] : "";
}

long fwt_find_line(const fwt_world_t *w, const char *needle, uint64_t from_us)
{
    if (w == NULL || needle == NULL) {
        return -1;
    }
    for (size_t i = 0; i < w->n_lines; ++i) {
        if (w->lines[i].t_us >= from_us && strstr(fwt_line_text(w, i), needle) != NULL) {
            return (long)i;
        }
    }
    return -1;
}

size_t fwt_count_lines(const fwt_world_t *w, const char *needle, uint64_t t0_us, uint64_t t1_us)
{
    size_t n = 0;
    if (w == NULL || needle == NULL) {
        return 0;
    }
    for (size_t i = 0; i < w->n_lines; ++i) {
        if (w->lines[i].t_us >= t0_us && w->lines[i].t_us < t1_us &&
            strstr(fwt_line_text(w, i), needle) != NULL) {
            n++;
        }
    }
    return n;
}

/* ==========================================================================
 *  Flight recorder decoding (firmware flightlog_codec.c)
 * ========================================================================== */

int fwt_flog_decode(fwhost_t *h, fwt_flog_t *out)
{
    if (h == NULL || out == NULL) {
        return -1;
    }
    memset(out, 0, sizeof *out);
    for (size_t b = 0; b <= FWT_MAX_RESETS; ++b) {
        out->boot_first_ms[b] = UINT32_MAX;          /* no sector seen yet */
    }
    size_t sz = fwhost_flightlog_size(h);
    uint8_t *img = (uint8_t *)malloc(sz);
    if (img == NULL || fwhost_flightlog_export(h, img, sz) != sz) {
        free(img);
        return -2;
    }
    size_t n_sec = sz / FLOG_SECTOR_SIZE;
    uint32_t *idx = (uint32_t *)malloc(n_sec * sizeof(uint32_t));
    uint32_t *seq = (uint32_t *)malloc(n_sec * sizeof(uint32_t));
    size_t cap_ev = 65536u, cap_dec = 262144u;
    out->ev  = (fwt_ev_t *)malloc(cap_ev * sizeof(fwt_ev_t));
    out->dec = (fwt_dec_t *)malloc(cap_dec * sizeof(fwt_dec_t));
    if (idx == NULL || seq == NULL || out->ev == NULL || out->dec == NULL) {
        free(img); free(idx); free(seq);
        return -3;
    }
    /* Every sector with a recorder header, in sequence order. */
    size_t n = 0;
    for (size_t i = 0; i < n_sec; ++i) {
        flog_sector_hdr_t hd;
        memcpy(&hd, img + i * FLOG_SECTOR_SIZE, sizeof hd);
        if (!flog_sector_hdr_valid(&hd)) {
            continue;
        }
        size_t j = n++;
        while (j > 0u && seq[j - 1u] > hd.seq) {
            seq[j] = seq[j - 1u];
            idx[j] = idx[j - 1u];
            --j;
        }
        seq[j] = hd.seq;
        idx[j] = (uint32_t)i;
    }
    out->n_sectors = n;
    /* Walk each sector's records until its erased tail. */
    for (size_t s = 0; s < n; ++s) {
        const uint8_t *base = img + (size_t)idx[s] * FLOG_SECTOR_SIZE;
        flog_sector_hdr_t hd;
        memcpy(&hd, base, sizeof hd);
        if (hd.boot_id <= FWT_MAX_RESETS) {
            out->boot_sectors[hd.boot_id]++;
            if (hd.t_ms < out->boot_first_ms[hd.boot_id]) {
                out->boot_first_ms[hd.boot_id] = hd.t_ms;
            }
        }
        size_t off = sizeof hd;
        while (off < FLOG_SECTOR_SIZE) {
            uint8_t type;
            uint32_t t_ms;
            const uint8_t *pl;
            size_t len;
            int r = flog_decode_record(base + off, FLOG_SECTOR_SIZE - off, &type, &t_ms, &pl, &len);
            if (r == 0) {
                break;
            }
            if (r < 0) {
                out->n_bad++;
                break;
            }
            off += (size_t)r;
            if (type == FLOG_REC_EVENT && len == sizeof(flog_event_t) && out->n_ev < cap_ev) {
                flog_event_t e;
                memcpy(&e, pl, sizeof e);
                fwt_ev_t *o = &out->ev[out->n_ev++];
                o->boot_id = hd.boot_id;
                o->t_ms    = t_ms;
                o->code    = e.code;
                o->a       = e.a;
                o->b       = e.b;
            } else if (type == FLOG_REC_DECISION && len == sizeof(flog_decision_t) &&
                       out->n_dec < cap_dec) {
                fwt_dec_t *o = &out->dec[out->n_dec++];
                o->boot_id = hd.boot_id;
                o->t_ms    = t_ms;
                memcpy(&o->d, pl, sizeof o->d);
            } else if (type == FLOG_REC_TEXT) {
                out->n_text++;
            } else if (type == FLOG_REC_RAW) {
                out->n_raw++;
            } else if (type == FLOG_REC_AUDIO) {
                out->n_audio++;
            }
        }
    }
    free(img);
    free(idx);
    free(seq);
    return 0;
}

void fwt_flog_free(fwt_flog_t *f)
{
    if (f != NULL) {
        free(f->ev);
        free(f->dec);
        memset(f, 0, sizeof *f);
    }
}

uint64_t fwt_boot_start_us(const fwt_world_t *w, uint32_t boot_id)
{
    if (w == NULL || boot_id == 0u || boot_id > w->n_resets) {
        return UINT64_MAX;
    }
    /* The firmware's own clock (recorder t_ms, log stamps) counts from here. */
    return w->resets[boot_id - 1u].t_prog_us;
}

/* ==========================================================================
 *  Signal measurements
 * ========================================================================== */

/** @brief  Visit every captured sample of channel @p ch in [t0, t1). */
static size_t collect(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us, int ch,
                      double *out, size_t cap, uint32_t *rate_out)
{
    size_t n = 0;
    for (size_t i = 0; i < w->n_bufs; ++i) {
        const fwt_abuf_t *b = &w->bufs[i];
        uint64_t end = b->t_us + ((uint64_t)b->frames * 1000000ull) / b->rate;
        if (end <= t0_us || b->t_us >= t1_us) {
            continue;
        }
        for (uint32_t f = 0; f < b->frames; ++f) {
            uint64_t t = b->t_us + ((uint64_t)f * 1000000ull) / b->rate;
            if (t < t0_us || t >= t1_us) {
                continue;
            }
            if (out != NULL && n < cap) {
                out[n] = (double)w->lr[2u * ((size_t)b->first + f) + (size_t)ch] / 32768.0;
            }
            n++;
            if (rate_out != NULL) {
                *rate_out = b->rate;
            }
        }
    }
    return n;
}

double fwt_rms_dbfs(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us, int ch, size_t *n_out)
{
    size_t n = collect(w, t0_us, t1_us, ch, NULL, 0, NULL);
    if (n_out != NULL) {
        *n_out = n;
    }
    if (n == 0u) {
        return -INFINITY;
    }
    double *x = (double *)malloc(n * sizeof(double));
    if (x == NULL) {
        return -INFINITY;
    }
    (void)collect(w, t0_us, t1_us, ch, x, n, NULL);
    double acc = 0.0;
    for (size_t i = 0; i < n; ++i) {
        acc += x[i] * x[i];
    }
    free(x);
    double rms = sqrt(acc / (double)n);
    return (rms > 0.0) ? 20.0 * log10(rms) : -INFINITY;
}

int fwt_peak_abs(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us)
{
    int peak = 0;
    for (size_t i = 0; i < w->n_bufs; ++i) {
        const fwt_abuf_t *b = &w->bufs[i];
        for (uint32_t f = 0; f < b->frames; ++f) {
            uint64_t t = b->t_us + ((uint64_t)f * 1000000ull) / b->rate;
            if (t < t0_us || t >= t1_us) {
                continue;
            }
            for (int c = 0; c < 2; ++c) {
                int v = abs((int)w->lr[2u * ((size_t)b->first + f) + (size_t)c]);
                if (v > peak) {
                    peak = v;
                }
            }
        }
    }
    return peak;
}

double fwt_peak_hz(const fwt_world_t *w, uint64_t t0_us, uint64_t t1_us, int ch,
                   double fmin, double fmax, double step)
{
    uint32_t rate = 0;
    size_t n = collect(w, t0_us, t1_us, ch, NULL, 0, &rate);
    if (n < 16u || rate == 0u || !(step > 0.0)) {
        return 0.0;
    }
    double *x = (double *)malloc(n * sizeof(double));
    if (x == NULL) {
        return 0.0;
    }
    (void)collect(w, t0_us, t1_us, ch, x, n, NULL);
    /* Hann window, then a Goertzel scan. */
    for (size_t i = 0; i < n; ++i) {
        x[i] *= 0.5 - 0.5 * cos(2.0 * 3.14159265358979323846 * (double)i / (double)(n - 1u));
    }
    double best_f = 0.0, best_p = -1.0;
    for (double f = fmin; f <= fmax + 1e-9; f += step) {
        double coeff = 2.0 * cos(2.0 * 3.14159265358979323846 * f / (double)rate);
        double s1 = 0.0, s2 = 0.0;
        for (size_t i = 0; i < n; ++i) {
            double s0 = x[i] + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        double p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
        if (p > best_p) {
            best_p = p;
            best_f = f;
        }
    }
    free(x);
    return best_f;
}

/* ==========================================================================
 *  Results
 * ========================================================================== */

static int s_failures;

void fwt_check(bool ok, const char *what, const char *fmt, ...)
{
    char detail[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, sizeof detail, fmt, ap);
    va_end(ap);
    printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", what, detail);
    if (!ok) {
        s_failures++;
    }
}

int fwt_failures(void)
{
    return s_failures;
}

double fwt_wall_s(void)
{
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) {
        return 0.0;
    }
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

void fwt_print_sleep(const fwhost_t *h)
{
    fwhost_sleep_veto_t v[FWHOST_MAX_SLEEP_VETOES];
    size_t n = fwhost_sleep_vetoes(h, v, FWHOST_MAX_SLEEP_VETOES);
    if (n > FWHOST_MAX_SLEEP_VETOES) {
        n = FWHOST_MAX_SLEEP_VETOES;
    }
    /* One line per reason the awake idle time was charged to. */
    for (size_t i = 0; i < n; ++i) {
        printf("sleep veto: %9.3f s idle awake  %s\n", (double)v[i].idle_us / 1e6, v[i].reason);
    }
}

uint64_t fwt_sleep_veto_us(const fwhost_t *h, const char *needle)
{
    fwhost_sleep_veto_t v[FWHOST_MAX_SLEEP_VETOES];
    size_t n = fwhost_sleep_vetoes(h, v, FWHOST_MAX_SLEEP_VETOES);
    uint64_t sum = 0;
    for (size_t i = 0; i < n && i < FWHOST_MAX_SLEEP_VETOES; ++i) {
        if (needle == NULL || strstr(v[i].reason, needle) != NULL) {
            sum += v[i].idle_us;
        }
    }
    return sum;
}

void fwt_print_counters(const fwhost_counters_t *c)
{
    if (c == NULL) {
        return;
    }
    printf("counters: boots=%u wdt_trips=%u panics=%u resets[POWERON]=%u [SW]=%u [PANIC]=%u "
           "[TASK_WDT]=%u [BROWNOUT]=%u\n",
           c->boots, c->wdt_trips, c->panics, c->resets_by_reason[1], c->resets_by_reason[3],
           c->resets_by_reason[4], c->resets_by_reason[6], c->resets_by_reason[9]);
    printf("counters: uart rx=%llu unrouted=%llu frame_err=%llu fifo_ovf=%llu lost=%llu "
           "buf_full=%llu ev_dropped=%llu tx=%llu\n",
           (unsigned long long)c->uart_rx_bytes, (unsigned long long)c->uart_rx_bytes_unrouted,
           (unsigned long long)c->uart_rx_frame_errors, (unsigned long long)c->uart_fifo_overflows,
           (unsigned long long)c->uart_bytes_lost, (unsigned long long)c->uart_buffer_full,
           (unsigned long long)c->uart_events_dropped, (unsigned long long)c->uart_tx_bytes);
    printf("counters: i2s buffers=%llu underruns=%llu q_ovf=%llu | light_sleeps=%llu "
           "asleep=%.3f s\n",
           (unsigned long long)c->i2s_buffers, (unsigned long long)c->i2s_underruns,
           (unsigned long long)c->i2s_queue_overflows, (unsigned long long)c->light_sleeps,
           (double)c->time_asleep_us / 1e6);
}
