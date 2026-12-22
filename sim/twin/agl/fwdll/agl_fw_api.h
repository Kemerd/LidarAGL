/**
 * @file    agl_fw_api.h
 * @brief   The table the LidarAGL firmware library hands the agl plant.
 *
 * @details The firmware runs inside one of two shared libraries built from the
 *          same sources: agl_fw_sleep0 (SLEEP_MODE_ENABLE=0, the build that
 *          flew and the default since D-070) and agl_fw_sleep1 (light sleep
 *          allowed). Both export exactly one symbol, agl_fw_get_api(), which
 *          returns this table. The plant picks the library at run time from
 *          its params, so one plant judges both builds with the same code.
 *
 *          Why a table and not a direct link: the two builds define the same
 *          firmware symbols, so one plant cannot link both statically. Loading
 *          one library per run keeps each build's statics in its own image.
 *
 *          Besides the host's public calls (fwhost.h, unchanged) the table
 *          carries:
 *            - the firmware's own clip PCM, so the judge can recognise every
 *              word in the audio it plays;
 *            - the recorder codec (flightlog_codec.h), so the judge reads the
 *              flight recorder with the firmware's own decoder;
 *            - the firmware's configuration constants (config.h and the SF30/C
 *              profile), so every timing window the judge derives cites the
 *              firmware line it comes from instead of a copied number.
 */
#ifndef AGL_FW_API_H
#define AGL_FW_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fwhost.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Layout version of agl_fw_api_t; the plant refuses any other.
 *  4: the v1.70 boot-chain calls and the power loss appended at the end of the table. */
#define AGL_FW_API_VERSION 4u

#ifndef FWHOST_HAS_BOOT_CHAIN
/*  Built against a host older than v1.70 (the staged v1.65 tree's host until it
 *  is restaged from a commit that has the boot chain): the two types exist only
 *  as names, used through pointers that the export leaves NULL.              */
typedef struct agl_fw_no_boot_chain fwhost_boot_chain_t;
typedef struct agl_fw_no_boot_stats fwhost_boot_stats_t;
#endif

/** @brief Most callout rungs a profile can carry (the SF30/C has 8). */
#define AGL_FW_MAX_RUNGS 16

/** @brief Clip ids beyond callout_id_t: the sensor-failure chirp. */
#define AGL_FW_CLIP_CHIRP (-1)
/** @brief Clip ids beyond callout_id_t: the spoken calibration instruction. */
#define AGL_FW_CLIP_CALIB (-2)

/**
 * @brief The firmware's configuration, copied from its headers at build time.
 * @details Every field is the macro or profile entry of the same name; the
 *          comment names where it lives. Nothing here is a judge choice.
 */
typedef struct {
    /* ---- sensor wire (config.h) -------------------------------------------- */
    uint32_t sf30c_baud;                /**< SF30C_BAUD                        */
    int      sf30_lost_signal_cm;       /**< SF30_LOST_SIGNAL_CM               */
    float    mount_offset_fallback_ft;  /**< MOUNT_OFFSET_FALLBACK_FT          */

    /* ---- ladder (sensor_profile.c SF30C_PROFILE) ---------------------------- */
    float    rungs_ft[AGL_FW_MAX_RUNGS];/**< SF30C_PROFILE.callouts, highest first */
    int      rung_clip[AGL_FW_MAX_RUNGS];/**< callout_id_for_ft() of each rung */
    int      n_rungs;                   /**< SF30C_PROFILE.n_callouts          */
    float    max_range_ft;              /**< SF30C_PROFILE.max_range_ft        */
    float    cruise_ft;                 /**< SF30C_PROFILE.cruise_ft           */

    /* ---- arming and callout timing (config.h) ------------------------------ */
    float    arm_ft;                    /**< ARM_FT                            */
    uint32_t arm_dwell_ms;              /**< ARM_DWELL_MS                      */
    float    rearm_margin_ft;           /**< REARM_MARGIN_FT                   */
    uint32_t rearm_sustain_ms;          /**< REARM_SUSTAIN_MS                  */
    float    callout_lead_s;            /**< CALLOUT_LEAD_S                    */
    float    callout_lead_max_ft;       /**< CALLOUT_LEAD_MAX_FT               */
    float    late_tol_hi_ft;            /**< CALLOUT_LATE_TOL_HI_FT            */
    float    late_tol_lo_ft;            /**< CALLOUT_LATE_TOL_LO_FT            */
    float    late_tol_split_ft;         /**< CALLOUT_LATE_TOL_SPLIT_FT         */
    uint32_t ground_reset_ms;           /**< GROUND_RESET_MS                   */
    float    ground_band_ft;            /**< GROUND_BAND_FT                    */
    float    ground_dev_ft;             /**< GROUND_DEV_FT                     */
    float    rf_break_s;                /**< RF_BREAK_S                        */

    /* ---- cadence and the fail-safe mute (config.h) ------------------------- */
    int      poll_ms_ground;            /**< POLL_MS_GROUND                    */
    int      poll_ms_climb;             /**< POLL_MS_CLIMB                     */
    int      poll_ms_armed;             /**< POLL_MS_ARMED                     */
    int      poll_ms_cruise;            /**< POLL_MS_CRUISE                    */
    int      poll_ms_descent;           /**< POLL_MS_DESCENT                   */
    uint32_t sample_stale_ms;           /**< SAMPLE_STALE_MS                   */
    uint32_t lost_signal_mute_ms;       /**< LOST_SIGNAL_MUTE_MS               */

    /* ---- audio (config.h) --------------------------------------------------- */
    int      sample_rate;               /**< SAMPLE_RATE                       */
    int      audio_frame_len;           /**< AUDIO_FRAME_LEN                   */
    float    stereo_pan;                /**< STEREO_PAN                        */
    int      default_audio_mode;        /**< DEFAULT_AUDIO_MODE                */
    int      audio_mode_stereo_both;    /**< AUDIO_MODE_STEREO_BOTH            */
    float    tone_start_ft;             /**< TONE_START_FT                     */
    float    tone_full_ft;              /**< TONE_FULL_FT                      */
    float    tone_floor_db;             /**< TONE_FLOOR_DB                     */
    float    tone_full_db;              /**< TONE_FULL_DB                      */
    float    f_at_tone_start;           /**< F_AT_TONE_START                   */
    float    f_at_ground;               /**< F_AT_GROUND                       */
    float    flare_fade_ft;             /**< FLARE_FADE_FT                     */
    uint32_t flare_fade_out_ms;         /**< FLARE_FADE_OUT_MS                 */

    /* ---- build switch (config.h, set per library) --------------------------- */
    int      sleep_mode_enable;         /**< SLEEP_MODE_ENABLE of this build   */
    const char *fw_version;             /**< FIRMWARE_VERSION (config.h)       */
} agl_fw_consts_t;

/** @brief One clip as 16 kHz mono signed 16-bit samples. */
typedef struct {
    const int16_t *pcm;      /**< First sample, NULL when the clip is absent. */
    size_t         samples;  /**< Sample count, 0 when absent.                */
    const char    *name;     /**< The firmware's label ("fifty").            */
} agl_fw_clip_t;

/** @brief The table agl_fw_get_api() returns. */
typedef struct {
    uint32_t version;                   /**< AGL_FW_API_VERSION               */

    /* ---- the host (fwhost.h, called unchanged) ------------------------------ */
    fwhost_t *(*create)(const fwhost_world_t *world);
    int       (*power_on)(fwhost_t *h);
    int       (*run_until)(fwhost_t *h, uint64_t t_us);
    int       (*inject_reset)(fwhost_t *h, fwhost_reset_kind_t kind);
    uint64_t  (*now_us)(const fwhost_t *h);
    void      (*get_counters)(const fwhost_t *h, fwhost_counters_t *out);
    uint64_t  (*trace_hash)(const fwhost_t *h);
    size_t    (*flightlog_size)(const fwhost_t *h);
    size_t    (*flightlog_export)(const fwhost_t *h, uint8_t *out, size_t cap);
    size_t    (*nvs_export)(const fwhost_t *h, uint8_t *out, size_t cap);
    int       (*nvs_import)(fwhost_t *h, const uint8_t *in, size_t len);
    void      (*destroy)(fwhost_t *h);

    /* ---- the firmware's own data -------------------------------------------- */
    /** Clip by callout_id_t value, or AGL_FW_CLIP_CHIRP / AGL_FW_CLIP_CALIB.
     *  Returns 0 and fills @p out, or -1 for an id with no clip. */
    int       (*clip)(int id, agl_fw_clip_t *out);
    /** Number of callout_id_t values (CO_COUNT). */
    int       clip_count;
    /** flightlog_codec.h flog_decode_record(). */
    int       (*flog_decode)(const uint8_t *in, size_t avail, uint8_t *type, uint32_t *t_ms,
                             const uint8_t **payload, size_t *len);
    /** flightlog_codec.h flog_sector_hdr_valid() over a raw 16-byte header. */
    bool      (*flog_hdr_valid)(const uint8_t *hdr16);
    /** The firmware's configuration. */
    const agl_fw_consts_t *consts;
    /** fwhost_sleep_vetoes(): awake idle time charged to the reason light sleep did not happen. */
    size_t    (*sleep_vetoes)(const fwhost_t *h, fwhost_sleep_veto_t *out, size_t cap);

    /* ---- v1.70: the updater in front of the flight program (fwhost.h) --------
     *  NULL when the host the library was built against has no boot chain (a
     *  host older than v1.70, as the staged v1.65 tree uses until it is
     *  restaged). The plant then cannot set the times and says so if asked.  */
    bool      (*has_updater)(const fwhost_t *h);
    int       (*set_boot_chain)(fwhost_t *h, const fwhost_boot_chain_t *c);
    int       (*ota_set_state)(fwhost_t *h, uint32_t state);
    int       (*ota_get_state)(const fwhost_t *h, uint32_t *state);
    int       (*flash_fail)(fwhost_t *h, const char *label, uint32_t n_ops);
    void      (*boot_stats)(const fwhost_t *h, fwhost_boot_stats_t *out);
    /** fwhost_power_off(): a full power loss (both images; NULL from a host without it). */
    int       (*power_off)(fwhost_t *h);
} agl_fw_api_t;

/** @brief The one symbol each firmware library exports. */
typedef const agl_fw_api_t *(*agl_fw_get_api_fn)(void);

#ifdef __cplusplus
}
#endif

#endif /* AGL_FW_API_H */
