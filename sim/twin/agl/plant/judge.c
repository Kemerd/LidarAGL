/**
 * @file    judge.c
 * @brief   The listener of judge.h: stream separation, word finding, tone blocks.
 */
#include "judge.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_MASK ((int64_t)AGL_J_RING - 1)

/** @brief Voice sample n from the ring (0 outside what the ring holds). */
static inline double vs(const agl_judge_t *j, int64_t n)
{
    if (n < 0 || n >= j->n_end || n < j->n_end - AGL_J_RING) {
        return 0.0;
    }
    return (double)j->ring[n & RING_MASK];
}

int agl_judge_init(agl_judge_t *j, const agl_fw_api_t *fw)
{
    if (j == NULL || fw == NULL || fw->consts == NULL || fw->clip == NULL) {
        return -1;
    }
    const agl_fw_consts_t *k = fw->consts;
    j->fs    = (double)k->sample_rate;
    /* audio.c PAN_NEAR / PAN_FAR, from STEREO_PAN. */
    j->pan_a = sqrt(1.0 - 0.5 * (double)k->stereo_pan);
    j->pan_b = sqrt(0.5 * (double)k->stereo_pan);
    if (!(j->fs > 0.0) || !(j->pan_a * j->pan_a - j->pan_b * j->pan_b > 1e-6)) {
        return -1;   /* mono panning: the streams cannot be told apart */
    }

    /* ---- every clip the firmware carries, the alert chirp and the calibration
     *      voice: anything the box can say is recognisable, a rung or not --- */
    for (int id = -2; id < fw->clip_count && j->n_tpl < AGL_J_MAX_TPL; ++id) {
        if (id == -2 || id == -1 || id >= 0) {
            agl_fw_clip_t c;
            int cid = (id == -2) ? AGL_FW_CLIP_CALIB : (id == -1) ? AGL_FW_CLIP_CHIRP : id;
            if (fw->clip(cid, &c) != 0 || c.samples < 2u) {
                continue;
            }
            agl_tpl_t *t = &j->tpl[j->n_tpl];
            t->id  = cid;
            t->len = (int)c.samples;
            t->c   = (float *)malloc(c.samples * sizeof(float));
            if (t->c == NULL) {
                return -1;
            }
            double peak = 0.0;
            for (size_t i = 0; i < c.samples; ++i) {
                t->c[i] = (float)c.pcm[i];
                if (fabs((double)c.pcm[i]) > peak) {
                    peak = fabs((double)c.pcm[i]);
                }
            }
            /* The clip's own leading silence carries nothing to match on. */
            t->lead = 0;
            while (t->lead < t->len - 1 && fabs((double)t->c[t->lead]) < 0.02 * peak) {
                t->lead++;
            }
            snprintf(t->name, sizeof t->name, "%s", c.name ? c.name : "?");
            t->rung_ft = 0.0;
            for (int r = 0; r < k->n_rungs; ++r) {
                if (k->rung_clip[r] == cid) {
                    t->rung_ft = k->rungs_ft[r];
                }
            }
            if (t->len > j->max_len) {
                j->max_len = t->len;
            }
            j->n_tpl++;
        }
    }
    if (j->n_tpl == 0) {
        return -1;
    }

    j->ring    = (float *)calloc((size_t)AGL_J_RING, sizeof(float));
    j->cap_blk = 1 << 16;
    j->blk_db    = (float *)malloc((size_t)j->cap_blk * sizeof(float));
    j->blk_hz    = (float *)malloc((size_t)j->cap_blk * sizeof(float));
    j->blk_voice = (uint8_t *)malloc((size_t)j->cap_blk);
    j->blk_audio = (uint8_t *)malloc((size_t)j->cap_blk);
    if (!j->ring || !j->blk_db || !j->blk_hz || !j->blk_voice || !j->blk_audio) {
        return -1;
    }
    return 0;
}

void agl_judge_free(agl_judge_t *j)
{
    if (j == NULL) {
        return;
    }
    for (int i = 0; i < j->n_tpl; ++i) {
        free(j->tpl[i].c);
    }
    free(j->ring);
    free(j->blk_db);
    free(j->blk_hz);
    free(j->blk_voice);
    free(j->blk_audio);
    memset(j, 0, sizeof *j);
}

int agl_judge_tpl_of(const agl_judge_t *j, int id)
{
    for (int i = 0; j != NULL && i < j->n_tpl; ++i) {
        if (j->tpl[i].id == id) {
            return i;
        }
    }
    return -1;
}

/* =========================================================================
 *  Tone blocks
 * ========================================================================= */

/** @brief Fundamental of the last 30 ms of tone, Hz (0 when nothing periodic). */
static double pitch_of(const agl_judge_t *j)
{
    const int N = AGL_J_PITCH_N;
    double x[AGL_J_PITCH_N];
    for (int i = 0; i < N; ++i) {
        x[i] = j->pitch_buf[(j->pitch_pos + i) % N];
    }
    /* Lags spanning the tone's band with 15 % room on each side, so a tone
     * outside the band is still measured (and then judged out of band). */
    int tmin = (int)floor(j->fs / (j->f_hi * 1.15));
    int tmax = (int)ceil(j->fs / (j->f_lo / 1.15));
    if (tmin < 2) tmin = 2;
    if (tmax > N / 2) tmax = N / 2;
    double r[AGL_J_PITCH_N / 2 + 2];
    int best = -1;
    for (int tau = tmin; tau <= tmax; ++tau) {
        double num = 0.0, e0 = 0.0, e1 = 0.0;
        for (int i = 0; i + tau < N; ++i) {
            num += x[i] * x[i + tau];
            e0  += x[i] * x[i];
            e1  += x[i + tau] * x[i + tau];
        }
        r[tau] = (e0 > 0.0 && e1 > 0.0) ? num / sqrt(e0 * e1) : 0.0;
        if (best < 0 || r[tau] > r[best]) {
            best = tau;
        }
    }
    if (best < 0 || r[best] < 0.5) {
        return 0.0;
    }
    /* A periodic signal correlates as well at two or three periods as at one, and the tone carries a 2nd harmonic,
     * so the plain maximum can land an octave low. The fundamental is the SHORTEST lag that is a local peak within
     * 10 % of the best correlation. */
    for (int tau = tmin + 1; tau < best; ++tau) {
        if (r[tau] >= 0.9 * r[best] && r[tau] >= r[tau - 1] && r[tau] >= r[tau + 1]) {
            best = tau;
            break;
        }
    }
    /* Parabolic peak refinement between the neighbouring lags. */
    double tau = (double)best;
    if (best > tmin && best < tmax) {
        double ym = r[best - 1], y0 = r[best], yp = r[best + 1];
        double den = ym - 2.0 * y0 + yp;
        if (den < 0.0) {
            tau += 0.5 * (ym - yp) / den;
        }
    }
    return j->fs / tau;
}

/** @brief Finish the open block (index n_end / BLOCK - 1). */
static void finish_block(agl_judge_t *j)
{
    if (j->n_blk >= j->cap_blk) {
        int64_t cap = j->cap_blk * 2;
        float   *a = (float *)realloc(j->blk_db, (size_t)cap * sizeof(float));
        if (a) j->blk_db = a;
        float   *b = (float *)realloc(j->blk_hz, (size_t)cap * sizeof(float));
        if (b) j->blk_hz = b;
        uint8_t *c = (uint8_t *)realloc(j->blk_voice, (size_t)cap);
        if (c) j->blk_voice = c;
        uint8_t *d = (uint8_t *)realloc(j->blk_audio, (size_t)cap);
        if (d) j->blk_audio = d;
        if (!a || !b || !c || !d) {
            return;                      /* out of memory: the block is lost */
        }
        j->cap_blk = cap;
    }
    double db = -200.0, hz = 0.0;
    if (j->acc_audio && j->acc_n > 0 && j->acc_t2 > 0.0) {
        db = 20.0 * log10(sqrt(j->acc_t2 / (double)j->acc_n) / 32768.0);
        if (db >= j->tone_audible_dbfs) {
            hz = pitch_of(j);
        }
    }
    j->blk_db[j->n_blk]    = (float)db;
    j->blk_hz[j->n_blk]    = (float)hz;
    j->blk_voice[j->n_blk] = (uint8_t)j->acc_voice;
    j->blk_audio[j->n_blk] = (uint8_t)j->acc_audio;
    j->n_blk++;
    j->acc_t2 = 0.0;
    j->acc_n = j->acc_voice = j->acc_audio = 0;
}

/** @brief Append one separated sample. */
static void put(agl_judge_t *j, double tone, double voice, int audio)
{
    j->ring[j->n_end & RING_MASK] = (float)voice;
    j->acc_t2 += tone * tone;
    j->acc_n++;
    if (fabs(voice) > j->voice_thr) {
        j->acc_voice = 1;
    }
    j->acc_audio |= audio;
    j->pitch_buf[j->pitch_pos] = (float)tone;
    j->pitch_pos = (j->pitch_pos + 1) % AGL_J_PITCH_N;
    j->n_end++;
    if ((j->n_end % AGL_J_BLOCK) == 0) {
        finish_block(j);
    }
}

/* =========================================================================
 *  Word finder
 * ========================================================================= */

/**
 * @brief Best start of template @p t around the rise at @p cand.
 * @return the prefix match (NCC), with *S_out its clip start and *g_out its gain
 */
static double search_tpl(const agl_judge_t *j, const agl_tpl_t *t, int64_t cand, int64_t n_avail,
                         int64_t *S_out, double *g_out)
{
    int L0 = t->lead;
    int M  = t->len - L0;
    int Mw = (int)lround(j->id_window_s * j->fs);
    if (M > Mw) {
        M = Mw;
    }
    if (M < AGL_J_BLOCK) {
        return -1.0;
    }
    double cc = 0.0;
    for (int i = 0; i < M; ++i) {
        cc += (double)t->c[L0 + i] * t->c[L0 + i];
    }
    int64_t a0 = cand - (int64_t)lround(j->lag_back_s * j->fs);
    int64_t a1 = cand + (int64_t)lround(j->lag_ahead_s * j->fs);
    /* Two words never overlap: this clip cannot start before the last word heard ended. */
    if (a0 < j->last_end + L0) {
        a0 = j->last_end + L0;
    }
    if (a0 < j->n_end - AGL_J_RING + 1) {
        a0 = j->n_end - AGL_J_RING + 1;
    }
    if (a1 + M > n_avail) {
        a1 = n_avail - M;
    }
    double best = -1.0;
    /* Sliding energy of the stream under the clip's first part. */
    double ee = 0.0;
    for (int i = 0; i < M; ++i) {
        double x = vs(j, a0 + i);
        ee += x * x;
    }
    for (int64_t a = a0; a <= a1; ++a) {
        if (a > a0) {
            double xo = vs(j, a - 1), xn = vs(j, a + M - 1);
            ee += xn * xn - xo * xo;
        }
        if (ee <= 0.0 || cc <= 0.0) {
            continue;
        }
        double dot = 0.0;
        for (int i = 0; i < M; ++i) {
            dot += vs(j, a + i) * t->c[L0 + i];
        }
        double ncc = dot / sqrt(ee * cc);
        if (ncc > best) {
            best   = ncc;
            *S_out = a - L0;
            *g_out = dot / cc;
        }
    }
    return best;
}

/** @brief Match of template @p t over its whole length at start @p S. */
static double full_ncc(const agl_judge_t *j, const agl_tpl_t *t, int64_t S, int64_t n_avail)
{
    double dot = 0.0, ee = 0.0, cc = 0.0;
    for (int i = t->lead; i < t->len && S + i < n_avail; ++i) {
        double x = vs(j, S + i), c = t->c[i];
        dot += x * c;
        ee  += x * x;
        cc  += c * c;
    }
    return (ee > 0.0 && cc > 0.0) ? dot / sqrt(ee * cc) : -1.0;
}

/** @brief Identify the rise at j->cand with the data up to @p n_avail. */
static void identify(agl_judge_t *j, int64_t n_avail)
{
    /* ---- best start of every clip on its first part ------------------------ */
    double  pre[AGL_J_MAX_TPL];
    int64_t S[AGL_J_MAX_TPL];
    double  g[AGL_J_MAX_TPL];
    for (int i = 0; i < j->n_tpl; ++i) {
        S[i] = j->cand;
        g[i] = 0.0;
        pre[i] = search_tpl(j, &j->tpl[i], j->cand, n_avail, &S[i], &g[i]);
    }
    /* ---- the three best decide on their whole length ------------------------ */
    int top[3] = { -1, -1, -1 };
    for (int i = 0; i < j->n_tpl; ++i) {
        for (int k = 0; k < 3; ++k) {
            if (top[k] < 0 || pre[i] > pre[top[k]]) {
                for (int m = 2; m > k; --m) {
                    top[m] = top[m - 1];
                }
                top[k] = i;
                break;
            }
        }
    }
    int win = -1;
    double win_full = -2.0;
    for (int k = 0; k < 3; ++k) {
        if (top[k] < 0 || pre[top[k]] < j->ncc_min) {
            continue;
        }
        double f = full_ncc(j, &j->tpl[top[k]], S[top[k]], n_avail);
        if (f > win_full) {
            win_full = f;
            win = top[k];
        }
    }

    agl_heard_t h;
    memset(&h, 0, sizeof h);
    if (win < 0) {
        /* A sound no clip explains: recorded as such, never forced onto one. */
        h.tpl = -1;
        h.id = -99;
        h.s_start = j->cand;
        h.s_end = j->cand + AGL_J_BLOCK;
        h.ncc = (top[0] >= 0) ? pre[top[0]] : -1.0;
    } else {
        const agl_tpl_t *t = &j->tpl[win];
        h.tpl = win;
        h.id = t->id;
        h.s_start = S[win];
        h.ncc = pre[win];
        h.ncc_full = win_full;
        /* ---- where the stream stops following the clip ---------------------- */
        int64_t end = S[win] + t->len;
        for (int64_t w0 = S[win] + t->lead; w0 + AGL_J_BLOCK <= S[win] + t->len && w0 + AGL_J_BLOCK <= n_avail;
             w0 += AGL_J_BLOCK) {
            double rr = 0.0, ss = 0.0;
            for (int i = 0; i < AGL_J_BLOCK; ++i) {
                double model = g[win] * t->c[w0 - S[win] + i];
                double d = vs(j, w0 + i) - model;
                rr += d * d;
                ss += model * model;
            }
            double rres = sqrt(rr / AGL_J_BLOCK), rsig = sqrt(ss / AGL_J_BLOCK);
            if (rres > j->voice_thr && rres > j->trunc_frac * rsig) {
                end = w0;
                h.truncated = 1;
                break;
            }
        }
        if (end > n_avail) {
            end = n_avail;
        }
        /* A clip cut short must still be the clip over what did play: at least one block of it, matching as well as
         * a whole word must. A fragment that only resembles a clip's opening is a sound no clip explains. */
        if (h.truncated) {
            double dot = 0.0, ee = 0.0, cc = 0.0;
            for (int64_t n = S[win] + t->lead; n < end; ++n) {
                double x = vs(j, n), c = t->c[n - S[win]];
                dot += x * c;
                ee += x * x;
                cc += c * c;
            }
            double part = (ee > 0.0 && cc > 0.0) ? dot / sqrt(ee * cc) : -1.0;
            if (end - (S[win] + t->lead) < AGL_J_BLOCK || part < j->ncc_min) {
                h.tpl = -1;
                h.id = -99;
                h.s_start = j->cand;
                h.ncc_full = part;
                if (end < j->cand + AGL_J_BLOCK) {
                    end = j->cand + AGL_J_BLOCK;
                }
            } else {
                h.ncc_full = part;
            }
        }
        h.s_end = end;
        if (h.tpl >= 0) {
            /* The scan resumes after the word, and never at or before the rise it just explained: a clip cut at its
             * first window can end before the rise (its start may lie lag_back earlier), and going back would find
             * the same rise again, forever. */
            j->p = (end > j->cand) ? end : j->cand + 1;
            if (end > j->last_end) {
                j->last_end = end;
            }
            /* Clips play back to back: a rise right at the end of a whole clip is a new word. A clip cut short gives
             * no such allowance: what follows the cut is the rest of the same sound until the stream falls quiet. */
            j->quiet_len = h.truncated ? 0 : (int64_t)lround(j->quiet_s * j->fs);
        }
    }
    if (h.tpl < 0) {
        /* ---- a sound no clip explains ----------------------------------------------------------------------------
         * A clip can begin inside it with no silence between (the alert pre-empts whatever plays, and a resumed
         * channel replays old buffers straight into the next clip), so the search goes on one block later without
         * waiting for quiet. The pieces of one continuous unexplained sound are one sound, recorded once. */
        j->p = j->cand + AGL_J_BLOCK;
        j->quiet_len = (int64_t)lround(j->quiet_s * j->fs);
        j->quiet_run = 0;
        if (j->in_unknown && j->n_heard > 0 && j->heard[j->n_heard - 1].tpl < 0) {
            if (h.s_end > j->heard[j->n_heard - 1].s_end) {
                j->heard[j->n_heard - 1].s_end = h.s_end;
            }
            j->mode = 0;
            return;
        }
        j->in_unknown = 1;
    } else {
        j->in_unknown = 0;
    }
    if (j->n_heard < AGL_J_MAX_HEARD) {
        j->heard[j->n_heard++] = h;
    } else {
        j->heard_overflow++;
    }
    j->mode = 0;
}

/** @brief Run the word finder over the samples available. */
static void det_run(agl_judge_t *j, int flushing)
{
    int64_t n_avail = j->n_end;
    int64_t quiet_need = (int64_t)lround(j->quiet_s * j->fs);
    for (int guard = 0; guard < 1000000; ++guard) {
        if (j->mode == 0) {
            if (j->p < j->n_end - AGL_J_RING + 1) {
                j->p = j->n_end - AGL_J_RING + 1;   /* never reached in practice */
            }
            while (j->p < n_avail) {
                double x = fabs(vs(j, j->p));
                if (x > j->voice_thr) {
                    j->quiet_run = 0;
                    if (j->quiet_len >= quiet_need) {
                        j->cand = j->p;
                        j->mode = 1;
                        j->quiet_len = 0;
                        j->p++;
                        break;
                    }
                    j->quiet_len = 0;
                } else {
                    j->quiet_len++;
                    /* quiet_len may have been granted (to look for a clip at once); only a real run of silence
                     * ends an unexplained sound, so the next one is counted as new. */
                    if (++j->quiet_run >= quiet_need) {
                        j->in_unknown = 0;
                    }
                }
                j->p++;
            }
            if (j->mode == 0) {
                return;                       /* scanned everything */
            }
        }
        /* A rise waits until the longest clip could have played out. */
        int64_t need = j->cand + (int64_t)lround(j->lag_ahead_s * j->fs) + j->max_len + AGL_J_BLOCK;
        if (n_avail < need && !flushing) {
            return;
        }
        identify(j, n_avail);
    }
}

void agl_judge_audio(agl_judge_t *j, int64_t s0, const int16_t *lr, size_t frames)
{
    if (j == NULL || lr == NULL || j->ring == NULL) {
        return;
    }
    if (s0 > j->n_end) {
        agl_judge_advance_to(j, s0);           /* silence before this buffer */
    }
    double den = j->pan_a * j->pan_a - j->pan_b * j->pan_b;
    for (size_t i = 0; i < frames; ++i) {
        int64_t n = s0 + (int64_t)i;
        if (n < j->n_end) {
            continue;                          /* overlap with what was taken */
        }
        double L = (double)lr[2 * i], R = (double)lr[2 * i + 1];
        double tone  = (j->pan_a * L - j->pan_b * R) / den;
        double voice = (j->pan_a * R - j->pan_b * L) / den;
        put(j, tone, voice, 1);
    }
    det_run(j, 0);
}

void agl_judge_advance_to(agl_judge_t *j, int64_t s_end)
{
    if (j == NULL || j->ring == NULL) {
        return;
    }
    while (j->n_end < s_end) {
        /* In chunks, so the word finder keeps up with a long silence. */
        int64_t stop = j->n_end + 4096;
        if (stop > s_end) {
            stop = s_end;
        }
        while (j->n_end < stop) {
            put(j, 0.0, 0.0, 0);
        }
        det_run(j, 0);
    }
}

void agl_judge_flush(agl_judge_t *j)
{
    if (j == NULL || j->ring == NULL) {
        return;
    }
    det_run(j, 1);
}
