/**
 * @file plant.h
 * @brief LidarAGL on the twin: the unmodified firmware flown through a modelled flight.
 *
 * What the plant is
 *   The box (ESP32-S3, firmware/esp32s3_lidaragl) runs on the deterministic firmware host of sim/twin/plant/fwhost,
 *   loaded from one of two libraries (agl_fw_sleep0 or agl_fw_sleep1, chosen by fw.variant). Around it:
 *     aircraft   the wheel height of a Glasair III flying a phase program (aircraft.h)
 *     sensor     the SF30/C on UART1: readings, lost-signal behaviour, the surface's reach, line faults (sf30_wire.h)
 *     supply     the box and the sensor share the planned filtered USB 5 V rail (D-065, D-001): power is applied
 *                at a time or a height, and a brown-out is a reset commanded at a time or a height. No rail
 *                waveform is modelled here (that needs the circuit engine).
 *     listener   the I2S output taken apart into words and tone (judge.h)
 *     verdict    every word, the tone, the alert and the flight recorder judged against the truth (verdict.c)
 *
 * What it does not model (stated, never filled in): the aircraft's pitch and the slant it adds to the range, terrain
 * other than one flat surface with a reach, the sensor's commands from the box (bytes the box sends are counted and
 * dropped), the supply's own waveform, the audio panel and headset after the DAC.
 */
#ifndef AGL_PLANT_H
#define AGL_PLANT_H

#include <stdint.h>
#include <stdio.h>

#include "agl_fw_api.h"
#include "aircraft.h"
#include "hil_twin/params.h"
#include "hil_twin/plant_if.h"
#include "hil_twin/rng.h"
#include "hil_twin/trace.h"
#include "judge.h"
#include "sf30_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief This plant pushes events: resets, triggers, touchdowns and every word heard. */
#define TW_PLANT_EVENTS 1

/** @brief This plant states facts about itself (one firmware host per process). */
#define TW_PLANT_INFO 1

/** @brief Most rungs, crossings, resets and dark runs one run may log. */
#define AGL_MAX_CROSS 2048
#define AGL_MAX_BOOTS 64
#define AGL_MAX_DARK 512

/** @brief A downward crossing of a rung by the true wheel height. */
typedef struct {
    int    rung;       /**< index into the ladder                                 */
    double t;          /**< time of the crossing, s                               */
    double sink_fps;   /**< sink rate there, ft/s                                 */
    int    owed;       /**< the box had to speak it (armed, ready, sensor live)   */
    int    live;       /**< the sensor gave clean returns for the acquisition time */
    int    ready;      /**< the box had been running for the acquisition time      */
    double ex_t_first; /**< unheard and owed: earliest on-time start, s              */
    double ex_free_at; /**< ... earliest the voice was free for it, s                */
    double ex_t_last;  /**< ... its own deadline (earlier of true and predicted), s  */
    double ex_t_low;   /**< ... the next lower owed rung's deadline, s (-1 none)     */
    double ex_dur;     /**< ... its clip's length, s                                 */
    int    matched;    /**< a heard word was matched to it                        */
    int    heard_idx;  /**< that word                                             */
    int    outcome;    /**< verdict.c AGL_OUT_*                                   */
} agl_cross_t;

/** @brief A power-up or reset of the box. */
typedef struct {
    double t;          /**< when, s                                               */
    int    kind;       /**< fwhost_reset_kind_t                                   */
    int    reason;     /**< esp_reset_reason_t of the boot that follows           */
    double t_running;  /**< "running" line of that boot, s (-1 none yet)          */
    double h_at_boot;  /**< true wheel height at the "running" line, ft           */
    double h_at_reset; /**< true wheel height at the reset itself, ft              */
} agl_boot_t;

/** @brief A run of frames without a real return on the line. */
typedef struct {
    double t0, t1;     /**< first dark frame, first frame with a return (-1 open) */
    int    injected;   /**< a fault caused it, or joined it (blind, unplug, stuck) */
    int    injected_start; /**< a fault turned returns into darkness: the wire changed */
    double h0;         /**< wheel height where it began, ft                       */
    int    tone_due;   /**< the tone was due when it began (armed, in the band)   */
    int    ready;      /**< the box was running when it began                     */
} agl_dark_t;

/** @brief The truth of one 10 ms step (one tone block). */
typedef struct {
    float   h, v;          /**< wheel height ft, vertical speed ft/s              */
    float   ground_s;      /**< time on the ground so far, s (0 in the air)       */
    float   dark_s;        /**< time without a return so far, s (0 with returns)  */
    uint8_t box_ready;     /**< the box is past its "running" line                */
    uint8_t acq_ready;     /**< ... and has been for the acquisition time (RF_BREAK_S) */
    uint8_t armed;         /**< the ladder is armed by the truth                  */
    uint8_t live;          /**< clean returns for the acquisition time            */
} agl_step_t;

/** @brief Corner-ranged parameter: the seed picks low, nominal or high. */
typedef struct { double lo, nom, hi; } agl_corner_t;

/** @brief The plant. */
typedef struct tw_plant {
    double   t, dt;
    uint64_t seed;
    int64_t  steps;
    tw_trace trace;
    char     trace_path[1024];
    tw_plant_event_sink sink;

    /* ---- the firmware ------------------------------------------------------- */
    void                *lib;        /**< HMODULE of the firmware library          */
    const agl_fw_api_t  *fw;
    const agl_fw_consts_t *k;
    fwhost_t            *host;
    int                  variant;    /**< 0 sleep off, 1 sleep on                   */
    int                  image;      /**< 0 this tree's firmware, 1 tag pre-nihil (v1.65 as flown) */
    int                  box_on;     /**< the box has power                         */
    double               fw_t0;      /**< plant time of the box's power-on, s       */
    double               prior_boot_s;/**< a ramp boot before the run, for NVS     */
    int                  in_prior;   /**< 1 while that ramp boot runs               */
    int                  box_ready;  /**< current boot is past "running"            */
    agl_boot_t           boots[AGL_MAX_BOOTS];
    int                  n_boots;
    int                  resets_injected;
    int                  sensor_restarts; /**< brownout.sensor_restart: the sensor restarts with the box */
    int                  dump_flog;       /**< recorder.dump: write the recorder image at the end           */
    int                  want_wav;        /**< recorder.wav: write what the pilot hears to <stem>.wav       */
    FILE                *wav;             /**< that file while it is being written                          */
    int64_t              wav_n;           /**< stereo frames written to it                                  */
    FILE                *console;    /**< console log beside the trace, or NULL      */

    /* ---- the world -------------------------------------------------------------- */
    agl_ac_t     ac;
    agl_wire_t   wire;
    agl_wire_t   wire_prior;         /**< the ramp boot's sensor                     */
    float       *hist_h, *hist_v;    /**< truth at every aircraft step               */
    int64_t      n_hist, cap_hist;

    /* ---- triggers by height or time ------------------------------------------------ */
    double power_at_ft;    int power_done;
    double blind_at_ft;    double blind_for_s;  int blind_done; double blind_until;
    double unplug_at_ft;   int unplug_done;
    double brownout_at_ft; int brownout_n;      double brownout_every_s; int brownouts_done; double next_brownout;

    /* ---- the truth tracker ---------------------------------------------------------- */
    int     armed;           /**< ladder armed (truth)                            */
    double  above_arm_since; /**< time h rose above ARM_FT with a live sensor     */
    double  ground_since;    /**< time the wheels met the surface (box running)   */
    int     rung_armed[AGL_FW_MAX_RUNGS];
    double  rearm_since[AGL_FW_MAX_RUNGS];
    double  t_acq_s;         /**< acquisition time a rung needs clean returns for */
    double  t_late_s;        /**< latest-start latency (T1's T_late)              */
    double  alert_slack_s;   /**< latest chirp after the mute time                */
    double  logic_tick_ms, i2s_buf_frames, i2s_dma_bufs;
    double  dark_since;      /**< first frame of the current dark run (-1: lit)   */
    int     dark_injected;
    agl_cross_t cross[AGL_MAX_CROSS];
    int         n_cross;
    agl_dark_t  dark[AGL_MAX_DARK];
    int         n_dark;

    /* ---- the box's own decisions, for its decide-to-DAC latency ------------------------ */
    /* Every "callout N ft (state=...)" console line (app_main.c logs it right after
     * audio_request_callout): when the box decided to speak a rung. A word started on an
     * idle voice then reaches the DAC a fixed pipeline later (logic tick, audio task, I2S
     * DMA); verdict.c measures that from these lines and the words heard.                */
    double      fire_t[AGL_J_MAX_HEARD];  /**< virtual time of each fired-callout line, s  */
    int         fire_ft[AGL_J_MAX_HEARD]; /**< the rung it fired, ft                      */
    int         n_fire;
    double      dac_lat_s;      /**< measured decide-to-DAC latency, smallest seen, s     */
    double      dac_lat_max_s;  /**< ... largest seen, s                                  */
    int         dac_lat_n;      /**< ... words it was measured on (0: not measured)       */
    agl_step_t *step_log;
    int64_t     cap_step;

    /* ---- the listener and the verdict ------------------------------------------------ */
    agl_judge_t judge;
    double      pitch_tol;   /**< tolerance on the tone's band edges, fraction   */
    int64_t     judged_at;   /**< steps at the last verdict (-1 never)           */
    double      metric_v[64];
    int         n_overflow;  /**< log entries that did not fit                   */
} tw_plant;

/* ---- verdict.c ------------------------------------------------------------------------------------------------- */

/** @brief Metric names, in tw_plant_metric order (verdict.c). */
extern const tw_plant_item agl_metric_items[];
/** @brief Number of metrics. */
extern const int agl_metric_count;

/** @brief Judge the run as it stands and fill pl->metric_v (and the summary beside the trace). */
void agl_verdict(tw_plant *pl);

/** @brief True wheel height at plant time t, ft (interpolated from the aircraft log). */
double agl_h_at(const tw_plant *pl, double t);
/** @brief True vertical speed at plant time t, ft/s. */
double agl_v_at(const tw_plant *pl, double t);

#ifdef __cplusplus
}
#endif

#endif /* AGL_PLANT_H */
