/**
 * @file    judge.h
 * @brief   What the pilot hears: the box's I2S output taken apart into the
 *          spoken words and the presence tone.
 *
 * @details The firmware's default audio mode (DEFAULT_AUDIO_MODE =
 *          AUDIO_MODE_STEREO_BOTH) pans the tone toward the left and the voice
 *          toward the right with equal-power gains a = PAN_NEAR and
 *          b = PAN_FAR (audio.c, from STEREO_PAN):
 *              L = a.tone + b.voice,   R = b.tone + a.voice
 *          followed by the same one-pole low-pass on both channels. Both steps
 *          are linear, so the two streams come back exactly:
 *              tone  = (a.L - b.R) / (a^2 - b^2)
 *              voice = (a.R - b.L) / (a^2 - b^2)
 *          (the soft clip only engages while a word is playing, and then only
 *          on peaks; tone measurements skip those blocks).
 *
 *          Words: a word starts where the voice stream rises out of silence.
 *          The judge then finds, among the firmware's own clips, the one whose
 *          waveform matches best (normalised cross-correlation of the clip
 *          against the stream over a range of start positions) and records
 *          its start, its end and how well it matched. A word cut short (the
 *          sensor alert pre-empts a clip; a suspend tears the channel down) is
 *          found where the stream stops following the clip.
 *
 *          Tone: per 10 ms block (one plant step) the RMS level of the tone
 *          stream in dBFS and, when audible, its fundamental by normalised
 *          autocorrelation over the last 30 ms.
 */
#ifndef AGL_JUDGE_H
#define AGL_JUDGE_H

#include <stddef.h>
#include <stdint.h>

#include "agl_fw_api.h"

/** @brief Most clips the judge knows. */
#define AGL_J_MAX_TPL 24
/** @brief Most words one run may hold. */
#define AGL_J_MAX_HEARD 1024
/** @brief Ring of the voice stream: 2^18 samples, 16 s at 16 kHz. */
#define AGL_J_RING (1 << 18)
/** @brief Samples per tone block (10 ms at 16 kHz). */
#define AGL_J_BLOCK 160
/** @brief Tone history kept for the pitch estimate (30 ms). */
#define AGL_J_PITCH_N 480

/** @brief A clip the judge listens for. */
typedef struct {
    int     id;        /**< callout_id_t value or AGL_FW_CLIP_*               */
    char    name[32];  /**< the firmware's label                              */
    float  *c;         /**< samples                                           */
    int     len;       /**< sample count                                      */
    int     lead;      /**< first sample at or above 2 % of the clip's peak   */
    double  rung_ft;   /**< the rung it announces, 0 when not a rung          */
} agl_tpl_t;

/** @brief One word heard. */
typedef struct {
    int     tpl;       /**< template index, -1 for a sound no clip matches    */
    int     id;        /**< clip id (as agl_tpl_t.id), or -99 unidentified    */
    int64_t s_start;   /**< sample (plant time x 16 kHz) of the clip's first sample */
    int64_t s_end;     /**< sample after its last one played                  */
    int     truncated; /**< 1: cut short                                      */
    double  ncc;       /**< match of the clip's first part                    */
    double  ncc_full;  /**< match over all of it                              */
} agl_heard_t;

/** @brief The listener. */
typedef struct {
    /* ---- parameters ------------------------------------------------------- */
    double  fs;             /**< sample rate (SAMPLE_RATE)                    */
    double  pan_a, pan_b;   /**< PAN_NEAR, PAN_FAR                            */
    double  voice_thr;      /**< voice stream level that is sound, counts     */
    double  quiet_s;        /**< silence before a new word, s                 */
    double  ncc_min;        /**< least match that names a clip                */
    double  lag_back_s;     /**< search before the rise, s                    */
    double  lag_ahead_s;    /**< search after the rise, s                     */
    double  id_window_s;    /**< first part of the clip used to find it, s    */
    double  trunc_frac;     /**< residual / clip level that ends a clip       */
    double  tone_audible_dbfs; /**< tone level that counts as audible          */
    double  f_lo, f_hi;     /**< pitch search band, Hz                        */

    /* ---- clips ---------------------------------------------------------------- */
    agl_tpl_t tpl[AGL_J_MAX_TPL];
    int       n_tpl;
    int       max_len;      /**< longest clip, samples                        */

    /* ---- voice stream and the word finder -------------------------------------- */
    float   *ring;          /**< voice stream, AGL_J_RING samples             */
    int64_t  n_end;         /**< next sample index to be written              */
    int      mode;          /**< 0 scanning, 1 a rise is waiting for data     */
    int64_t  p;             /**< scan cursor                                  */
    int64_t  quiet_len;     /**< silent samples before the cursor             */
    int64_t  cand;          /**< the rise being identified                    */
    int64_t  last_end;      /**< end of the last word heard (no new word starts before it) */
    int      in_unknown;    /**< the last sound heard is unexplained and still sounding */
    int64_t  quiet_run;     /**< silent samples in a row at the cursor (what ends an unexplained sound) */
    agl_heard_t heard[AGL_J_MAX_HEARD];
    int      n_heard;
    int      heard_overflow;

    /* ---- tone blocks ------------------------------------------------------------ */
    float   *blk_db;        /**< tone level per block, dBFS (-200: no audio)  */
    float   *blk_hz;        /**< tone fundamental per block, Hz (0: not audible) */
    uint8_t *blk_voice;     /**< 1: the voice stream had sound in the block    */
    uint8_t *blk_audio;     /**< 1: the box played audio in the block          */
    int64_t  n_blk;         /**< blocks finished                              */
    int64_t  cap_blk;
    double   acc_t2;        /**< sum of tone^2 in the open block              */
    int      acc_n;         /**< samples in the open block                    */
    int      acc_voice, acc_audio;
    float    pitch_buf[AGL_J_PITCH_N];
    int      pitch_pos;
} agl_judge_t;

/**
 * @brief Load the clips from the firmware and set the listener up.
 * @return 0 ok, -1 out of memory or no clip at all
 */
int agl_judge_init(agl_judge_t *j, const agl_fw_api_t *fw);

/** @brief Free what init allocated. */
void agl_judge_free(agl_judge_t *j);

/**
 * @brief Take one I2S buffer: interleaved L/R at plant sample @p s0.
 */
void agl_judge_audio(agl_judge_t *j, int64_t s0, const int16_t *lr, size_t frames);

/** @brief Close every block up to sample @p s_end (silence where nothing played). */
void agl_judge_advance_to(agl_judge_t *j, int64_t s_end);

/** @brief Identify every word still waiting (end of the run). */
void agl_judge_flush(agl_judge_t *j);

/** @brief Template index of clip id @p id, -1 if the judge has no such clip. */
int agl_judge_tpl_of(const agl_judge_t *j, int id);

#endif /* AGL_JUDGE_H */
