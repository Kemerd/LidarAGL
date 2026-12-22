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
 *                at a time or a height, a brown-out is a reset commanded at a time or a height (the ESP32-S3's
 *                brown-out detector interrupt: a software system reset with the BROWNOUT hint, RTC memory kept),
 *                and a power cut is a full loss of power for a set time (the chip's power-on reset when it
 *                returns: on v1.70 the USB-drive updater runs first). No rail waveform is modelled here (that
 *                needs the circuit engine).
 *     listener   the I2S output taken apart into words and tone (judge.h)
 *     verdict    every word, the tone, the alert and the flight recorder judged against the truth (verdict.c)
 *
 * What it does not model (stated, never filled in): the aircraft's attitude as a flown quantity (a beam tilt is a
 * number a scenario sets, sensor.tilt_deg, at a time; card WHY1), terrain other than one flat surface with a reach, the
 * sensor's commands from the box (bytes the box sends are counted and dropped, so the #S return-mode command lands
 * only as the scenario's window.echo_first says), the window's optics beyond a reflection of a set chance and
 * distance (window.echo_*), the supply's own waveform, the audio panel and headset after the DAC.
 */
#ifndef AGL_PLANT_H
#define AGL_PLANT_H

#include <stdint.h>
#include <stdio.h>

#include "agl_fw_api.h"
#include "aircraft.h"
#include "geometry.h"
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

/**
 * @brief The flight in three dimensions (card SIM2): kinematics, attitude, the beam on the airframe, the terrain.
 * @details Off (enable 0) the plant never reads it and every run is the vertical beam over a flat surface. On, the
 *          sensor's reading is the slant range along the beam to the terrain (geometry.h) and the truth's height
 *          carries the vertical gusts. Every parameter is in params/agl_common.txt with its source or as a NO SOURCE
 *          triple; a scenario may override any of them (geo.*, terrain.f<N>.*).
 */
typedef struct {
    int    enable;            /**< 1: the 3-D flight is flown (set before the first step)                    */
    /* ---- parameters ---------------------------------------------------------------------------------------- */
    double final_kt;          /**< airspeed on final, kt (PROFILE Pattern procedure, Final)                 */
    double pattern_kt;        /**< airspeed on the level legs, kt (PROFILE Downwind)                          */
    double climb_kt;          /**< airspeed in a climb, kt (PROFILE Vy)                                        */
    double wind_kt;           /**< headwind component on final and in the climb, kt (- tailwind)             */
    double aoa_deg;           /**< angle of attack on final, deg                                               */
    double mount_pitch_deg;   /**< the beam's tilt in the airframe, forward +, deg                             */
    double mount_roll_deg;    /**< ... to the right +, deg                                                     */
    double bank_deg;          /**< bank in the turn to final, deg                                              */
    double turn_end_ft;       /**< true height where the turn to final is rolled out, ft                       */
    double roll_dps;          /**< roll rate into and out of the turn, deg/s                                   */
    double turb_deg;          /**< attitude turbulence (pitch and roll), 1 sigma, deg                          */
    double turb_tau_s;        /**< its correlation time, s                                                     */
    double gust_ft;           /**< vertical gust displacement of the flight path, 1 sigma, ft                  */
    double gust_tau_s;        /**< its correlation time, s                                                     */
    agl_terrain_t terrain;    /**< what stands under the approach (x < 0 before the touchdown point)          */
    /* ---- state ---------------------------------------------------------------------------------------------- */
    double t;                 /**< time the state is at, s                                                     */
    double x_ft;              /**< along-track position from the current approach's touchdown point, ft      */
    int    phase;             /**< aircraft phase index last seen (a new DESCEND restarts x)                  */
    double bank;              /**< current bank, deg                                                           */
    double tp, tr;            /**< current pitch and roll turbulence, deg                                      */
    double gust, gust_raw;    /**< current vertical gust displacement, ft, and the unsmoothed process under it */
    double pitch, roll;       /**< attitude at the last reading, deg                                           */
    double spot_x, range_ft, reach_ft; /**< the last reading's spot, slant range and reach                    */
    int    hit;               /**< the last reading met the terrain within the search                         */
    tw_rng rng_turb, rng_gust, rng_canopy;
    FILE  *log;               /**< <stem>.geo.csv: the beam every 100 ms (not part of the trace or its hash) */
} agl_flight_t;

/**
 * @brief Vibration on the audio path (card SIM2): an intermittent I2S clock or data line, as a two-state process.
 * @details kind 1: a clock fault: the PCM5102A forces its outputs to bipolar zero until it resynchronises
 *          ([REF-005] p15 9.3.2.1) and restarts from standby when the clocks return ([REF-005] p33 11.5.2), after
 *          recover_ms. kind 2: a data (DIN) fault: the samples it receives are garbled. 0: off.
 */
typedef struct {
    int    kind;              /**< 0 off, 1 clock fault (mute), 2 data fault (garble)                          */
    double good_mean_s;       /**< mean time the line is good, s                                               */
    double bad_mean_s;        /**< mean time it is broken, s                                                   */
    double recover_ms;        /**< the DAC's restart after its clocks return, ms                               */
    int    bad;               /**< the line is broken now                                                      */
    double mute_until;        /**< plant time the DAC stays muted until, s                                     */
    double t_next;            /**< plant time of the next state change, s                                      */
    int64_t buffers_hit;      /**< I2S buffers the fault touched                                               */
    tw_rng rng;
} agl_audio_fault_t;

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
    /* The pilot's saved settings, written into the NVS the ramp boot leaves (card WHY1; config.h NVS_KEY_*, the
     * same keys in v1.65 and this tree). -1: not set, the unit keeps the menu defaults (key absent). */
    int                  cfg_posrate;      /**< "posrate" u8: positive-rate callout 0/1              */
    int                  cfg_audio_mode;   /**< "audiocfg" u8: AUDIO_MODE_* 0..3 (3 = tone only)       */
    int                  cfg_start_alt_ft; /**< "startalt" u16: callout start-altitude cap, ft         */
    int                  cfg_gear_check_ft;/**< "gearchk" u16: gear-check altitude, ft (0 off)         */
    int                  in_prior;   /**< 1 while that ramp boot runs               */
    /* v1.70 (USB-drive updater, D-089): the updater in front of the flight program. Applied to every host the plant
     * creates when the firmware's partition table has the updater layout (has_updater); v1.65 as flown has none. */
    double               upd_poweron_s;   /**< chip power-on, no drive: reset to hand-over, s (fw.updater_poweron_s) */
    double               upd_select_s;    /**< a non-power-on reset routed to the updater: reset to hand-over, s     */
    double               upd_crash_look_s;/**< added after a panic or a watchdog, s                                  */
    int                  ota_state0;      /**< ota.state: ota_0's otadata state at the first power-up (-1: VALID)   */
    int                  ota_fail_ops;    /**< fault.otadata_fail_ops: the program's otadata writes that fail        */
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
    agl_flight_t fl;                 /**< the 3-D flight (card SIM2), off unless geo.enable          */
    agl_audio_fault_t afault;        /**< the audio path's fault (card SIM2), off unless audio.fault_kind */
    double       vib_brownout_hz;    /**< random brown-outs per second while airborne (card SIM2), 0 off */
    tw_rng       rng_vib;
    agl_wire_t   wire;
    agl_wire_t   wire_prior;         /**< the ramp boot's sensor                     */
    float       *hist_h, *hist_v;    /**< truth at every aircraft step               */
    int64_t      n_hist, cap_hist;

    /* ---- triggers by height or time ------------------------------------------------ */
    double power_at_ft;    int power_done;
    double blind_at_ft;    double blind_for_s;  int blind_done; double blind_until;
    double unplug_at_ft;   int unplug_done;
    double brownout_at_ft; int brownout_n;      double brownout_every_s; int brownouts_done; double next_brownout;
    double cut_at_ft;      double cut_s;        int cut_done;  int cut_active; double cut_until; /**< power cut */
    int    power_cuts;     /**< full power losses of the box (fault.power_cut_at_ft)                         */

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
