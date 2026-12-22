/**
 * @file    agl_fw_export.c
 * @brief   The one exported entry point of a LidarAGL firmware library.
 *
 * @details Linked into agl_fw_sleep0 and agl_fw_sleep1 together with the whole
 *          firmware host archive of the matching build (sim/twin/plant/fwhost,
 *          used through its public header only). It is host code: it is NOT
 *          compiled with the firmware's forced include, so its own statics
 *          stay out of the firmware data image the host snapshots and restores
 *          on every power-on.
 *
 *          Everything it returns is read from the firmware itself: the host
 *          calls, the embedded clips, the recorder codec and the configuration
 *          macros. The judge therefore never carries a private copy of a
 *          firmware number.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "agl_fw_api.h"
#include "callouts.h"
#include "config.h"
#include "flightlog_codec.h"
#include "sensor_profile.h"

/* The table is filled once, on the first call, from the firmware's headers. */
static agl_fw_consts_t s_consts;
static agl_fw_api_t    s_api;
static int             s_ready;

/**
 * @brief Resolve one clip id to its PCM.
 * @param id   callout_id_t value, AGL_FW_CLIP_CHIRP or AGL_FW_CLIP_CALIB
 * @param out  receives the clip (never NULL from the plant; checked anyway)
 * @return 0 with @p out filled, -1 for an unknown id or an absent clip
 */
static int fw_clip(int id, agl_fw_clip_t *out)
{
    if (out == NULL) {
        return -1;
    }
    memset(out, 0, sizeof *out);
    const clip_t *c = NULL;
    if (id == AGL_FW_CLIP_CHIRP) {
        c = callout_chirp();
    } else if (id == AGL_FW_CLIP_CALIB) {
        c = callout_calib_voice();
    } else if (id >= 0 && id < (int)CO_COUNT) {
        c = callout_clip((callout_id_t)id);
    }
    /* An absent clip is reported, never invented: the judge then cannot
     * recognise that word and says so. */
    if (c == NULL || c->pcm == NULL || c->len_bytes < 2u) {
        return -1;
    }
    out->pcm     = (const int16_t *)(const void *)c->pcm;
    out->samples = c->len_bytes / 2u;
    out->name    = c->name;
    return 0;
}

/**
 * @brief flog_sector_hdr_valid() over raw bytes (the header is packed, so it
 *        is copied into the struct rather than cast in place).
 */
static bool fw_hdr_valid(const uint8_t *hdr16)
{
    if (hdr16 == NULL) {
        return false;
    }
    flog_sector_hdr_t h;
    memcpy(&h, hdr16, sizeof h);
    return flog_sector_hdr_valid(&h);
}

/**
 * @brief Copy every configuration value the judge derives a window from.
 * @details Each assignment names its macro; a renamed macro fails to compile
 *          here instead of silently drifting from the judge.
 */
static void fill_consts(void)
{
    agl_fw_consts_t *k = &s_consts;
    memset(k, 0, sizeof *k);

    /* Sensor wire. */
    k->sf30c_baud               = (uint32_t)SF30C_BAUD;
    k->sf30_lost_signal_cm      = (int)SF30_LOST_SIGNAL_CM;
    k->mount_offset_fallback_ft = (float)MOUNT_OFFSET_FALLBACK_FT;

    /* Ladder: the SF30/C profile, highest rung first, with each rung's clip. */
    const sensor_profile_t *p = &SF30C_PROFILE;
    size_t n = p->n_callouts;
    if (n > AGL_FW_MAX_RUNGS) {
        n = AGL_FW_MAX_RUNGS;
    }
    for (size_t i = 0; i < n; ++i) {
        k->rungs_ft[i]  = p->callouts[i];
        k->rung_clip[i] = (int)callout_id_for_ft(p->callouts[i]);
    }
    k->n_rungs      = (int)n;
    k->max_range_ft = p->max_range_ft;
    k->cruise_ft    = p->cruise_ft;

    /* Arming and callout timing. */
    k->arm_ft              = (float)ARM_FT;
    k->arm_dwell_ms        = (uint32_t)ARM_DWELL_MS;
    k->rearm_margin_ft     = (float)REARM_MARGIN_FT;
    k->rearm_sustain_ms    = (uint32_t)REARM_SUSTAIN_MS;
    k->callout_lead_s      = (float)CALLOUT_LEAD_S;
    k->callout_lead_max_ft = (float)CALLOUT_LEAD_MAX_FT;
    k->late_tol_hi_ft      = (float)CALLOUT_LATE_TOL_HI_FT;
    k->late_tol_lo_ft      = (float)CALLOUT_LATE_TOL_LO_FT;
    k->late_tol_split_ft   = (float)CALLOUT_LATE_TOL_SPLIT_FT;
    k->ground_reset_ms     = (uint32_t)GROUND_RESET_MS;
    k->ground_band_ft      = (float)GROUND_BAND_FT;
    k->ground_dev_ft       = (float)GROUND_DEV_FT;
    k->rf_break_s          = (float)RF_BREAK_S;

    /* Cadence and the fail-safe mute. */
    k->poll_ms_ground      = (int)POLL_MS_GROUND;
    k->poll_ms_climb       = (int)POLL_MS_CLIMB;
    k->poll_ms_armed       = (int)POLL_MS_ARMED;
    k->poll_ms_cruise      = (int)POLL_MS_CRUISE;
    k->poll_ms_descent     = (int)POLL_MS_DESCENT;
    k->sample_stale_ms     = (uint32_t)SAMPLE_STALE_MS;
    k->lost_signal_mute_ms = (uint32_t)LOST_SIGNAL_MUTE_MS;

    /* Audio. */
    k->sample_rate            = (int)SAMPLE_RATE;
    k->audio_frame_len        = (int)AUDIO_FRAME_LEN;
    k->stereo_pan             = (float)STEREO_PAN;
    k->default_audio_mode     = (int)DEFAULT_AUDIO_MODE;
    k->audio_mode_stereo_both = (int)AUDIO_MODE_STEREO_BOTH;
    k->tone_start_ft          = (float)TONE_START_FT;
    k->tone_full_ft           = (float)TONE_FULL_FT;
    k->tone_floor_db          = (float)TONE_FLOOR_DB;
    k->tone_full_db           = (float)TONE_FULL_DB;
    k->f_at_tone_start        = (float)F_AT_TONE_START;
    k->f_at_ground            = (float)F_AT_GROUND;
    k->flare_fade_ft          = (float)FLARE_FADE_FT;
    k->flare_fade_out_ms      = (uint32_t)FLARE_FADE_OUT_MS;

    /* The build switch this library was compiled with. */
    k->sleep_mode_enable = (int)SLEEP_MODE_ENABLE;
    /* The version the image announces at boot, so a run can say which firmware it flew. */
    k->fw_version = FIRMWARE_VERSION;
}

/**
 * @brief The exported entry point: the firmware library's whole interface.
 * @return the table, filled on first use (the runner is single threaded)
 */
__declspec(dllexport) const agl_fw_api_t *agl_fw_get_api(void)
{
    if (!s_ready) {
        fill_consts();
        s_api.version          = AGL_FW_API_VERSION;
        s_api.create           = fwhost_create;
        s_api.power_on         = fwhost_power_on;
        s_api.run_until        = fwhost_run_until;
        s_api.inject_reset     = fwhost_inject_reset;
        s_api.now_us           = fwhost_now_us;
        s_api.get_counters     = fwhost_get_counters;
        s_api.trace_hash       = fwhost_trace_hash;
        s_api.flightlog_size   = fwhost_flightlog_size;
        s_api.flightlog_export = fwhost_flightlog_export;
        s_api.nvs_export       = fwhost_nvs_export;
        s_api.nvs_import       = fwhost_nvs_import;
        s_api.destroy          = fwhost_destroy;
        s_api.clip             = fw_clip;
        s_api.clip_count       = (int)CO_COUNT;
        s_api.flog_decode      = flog_decode_record;
        s_api.flog_hdr_valid   = fw_hdr_valid;
        s_api.consts           = &s_consts;
        s_api.sleep_vetoes     = fwhost_sleep_vetoes;
#ifdef FWHOST_HAS_BOOT_CHAIN
        /* v1.70 boot chain: present in every host from v1.70 on. */
        s_api.has_updater      = fwhost_has_updater;
        s_api.set_boot_chain   = fwhost_set_boot_chain;
        s_api.ota_set_state    = fwhost_ota_set_state;
        s_api.ota_get_state    = fwhost_ota_get_state;
        s_api.flash_fail       = fwhost_flash_fail;
        s_api.boot_stats       = fwhost_boot_stats;
#endif
#ifdef FWHOST_HAS_POWER_OFF
        /* A full power loss: in every host from v1.70 on, for both images. */
        s_api.power_off        = fwhost_power_off;
#endif
        s_ready                = 1;
    }
    return &s_api;
}
