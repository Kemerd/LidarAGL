/**
 * @file    sf30_wire.h
 * @brief   The SF30/C and its serial line, as the box's UART1 sees them.
 *
 * @details The sensor streams "Distance over Serial": one 14-bit distance in
 *          cm per reading, sent as two bytes, high byte first with bit 7 set
 *          (0x80 | cm >> 7, then cm & 0x7F), at a fixed reading rate, 8N1 at
 *          the configured baud. Frame k starts at k / rate seconds after the
 *          sensor's power-on plus its start-up delay; its second byte follows
 *          one symbol later.
 *
 *          What a reading holds:
 *            - a return (range within the surface's reach): the true slant
 *              range, here mount height + wheel height, plus a uniform error
 *              within the rated accuracy, rounded to whole cm;
 *            - near the reach, a ragged band where returns thin out: the
 *              chance of no return rises linearly to 1 across the band;
 *            - no return: the first lost_confirm_n failed readings of a run of
 *              failures carry the pre-sentinel behaviour (pre_mode 1: an
 *              erroneous distance drawn uniformly in [err_lo, err_hi] cm;
 *              pre_mode 0: the last good reading repeated), every later one
 *              the lost-signal value.
 *
 *          Faults the plant injects on the line:
 *            - blind: the surface returns nothing (water, a dark wet patch);
 *            - garbage: plausible distance pairs inserted in the idle gap
 *              between frames, and real bytes corrupted (some with a framing
 *              error), as the v1.59 taxi phantom's wire showed;
 *            - stuck: every reading replaced by one fixed distance;
 *            - byte loss: each byte dropped with a probability;
 *            - unplugged / unpowered: no bytes at all; when power returns the
 *              sensor is silent for its start-up delay first.
 *
 *          The flight in three dimensions and the housing (cards SIM2, WHY1; all
 *          off unless a scenario sets them, so a run that does not set them is
 *          unchanged):
 *            - the beam's geometry: with a range callback set (the plant's 3-D
 *              flight, geometry.h) the reading is the slant range along the beam
 *              fixed to the banked, pitched airframe to the terrain under it, and
 *              the reach there is the rated reach x sqrt(reflectance x cos
 *              incidence) (Lambert); without it, the vertical beam over a flat
 *              surface: range = height + mount, reach = reach_ft;
 *            - window echo: light from the outgoing pulse scattered back into
 *              the receiver by the housing ([REF-001] p22: "a glass window ...
 *              will reflect some laser energy back toward the receiver,
 *              potentially resulting in false readings"; p19: a recess causes
 *              "false readings in short-range distances (side lobes)"). The flown
 *              housing tilts its acrylic window 7.0 deg to the beam (cad/
 *              lidaragl_housing: lens seat, gasket and compressor face normals
 *              (0.122, 0, -0.993) against the body axis), so the MIRROR reflection
 *              returns 14 deg off axis onto the unit's wall by design; what is
 *              left is diffuse scatter (dirt, scratches, water, insects on the
 *              acrylic, the wall that mirror light lands on). With a chance echo_p
 *              per reading the sensor reports that scatter, at echo_cm, instead
 *              of what it would otherwise send: in last-return mode only when the
 *              ground gives no return (the housing is then the farthest target),
 *              in first-return mode also when the ground is farther than the
 *              pulse separation the sensor resolves (about 5 m, [REF-001] p22:
 *              nearer targets merge into one return).
 *
 *          The host pulls bytes one at a time (fwhost_world_t.uart_rx_next)
 *          and has no way to be told "nothing yet, ask again": a "false" ends
 *          the wire for good. While the sensor is silent the line therefore
 *          carries filler at a baud the driver is not set to (one per frame
 *          slot); the host counts such bytes as unrouted and never delivers
 *          them. That is the line staying idle, expressed in the host's terms.
 */
#ifndef AGL_SF30_WIRE_H
#define AGL_SF30_WIRE_H

#include <stdint.h>

#include "fwhost.h"
#include "hil_twin/rng.h"

/** @brief Bytes the line can hold ahead of the host (two frames of garbage). */
#define AGL_WIRE_Q 256

/** @brief The truth the wire asks for: wheel height at plant time t (s). */
typedef double (*agl_height_fn)(void *ctx, double t_s);

/** @brief The sensor, its line and its fault state. */
typedef struct {
    /* ---- parameters (params file) ---------------------------------------- */
    double   rate_hz;         /**< readings per second                       */
    uint32_t baud;            /**< line baud                                  */
    double   mount_ft;        /**< range at zero wheel height, ft             */
    double   accuracy_cm;     /**< uniform reading error bound, cm            */
    int      max_cm;          /**< rated range, cm                            */
    int      lost_cm;         /**< the lost-signal value, cm                  */
    int      lost_confirm_n;  /**< failed readings before the lost value      */
    int      pre_mode;        /**< 1 erroneous distances, 0 repeat last good  */
    double   err_lo_cm;       /**< erroneous distance range, low, cm          */
    double   err_hi_cm;       /**< erroneous distance range, high, cm         */
    double   ragged_ft;       /**< width of the thinning band below the reach */
    double   startup_s;       /**< silence after power is applied, s          */
    double   garb_pairs_hz;   /**< inserted distance pairs per second         */
    double   garb_corrupt_p;  /**< chance a real byte is corrupted            */
    double   garb_frame_err_p;/**< chance a corrupted byte has a framing error*/
    double   garb_lo_cm;      /**< inserted distances, low, cm                */
    double   garb_hi_cm;      /**< inserted distances, high, cm               */
    double   sleep_corrupt_p; /**< chance a byte arriving in light sleep is corrupted */

    /* ---- the housing's window (card WHY1; 0 = absent) ------------------------ */
    double   echo_p;          /**< chance a reading reports the window's reflection */
    int      echo_cm;         /**< the distance that reflection reads as, cm   */
    int      echo_first;      /**< 1: first-return mode, 0: last-return mode   */

    /* ---- environment and faults (settable) -------------------------------- */
    double   reach_ft;        /**< range beyond which the surface returns nothing */
    int      blind;           /**< 1: no return at all                         */
    int      garbage;         /**< 1: garbage on the line                      */
    int      stuck_cm;        /**< > 0: every reading is this value            */
    double   byte_loss_p;     /**< chance each byte is lost                    */
    int      unplugged;       /**< 1: connector open (no power, no data)       */
    int      powered;         /**< 1: the 5 V rail is up                       */
    double   power_t;         /**< time the sensor last got power, s           */

    /* ---- generator state ------------------------------------------------------ */
    agl_height_fn height;
    void         *height_ctx;
    /** Card SIM2: the 3-D beam. When set, called (with height_ctx) instead of height for every reading: returns 1
     *  with the slant range to the terrain and the reach there, or 0 when the beam meets nothing within the search. */
    int (*range)(void *ctx, double t_s, double *range_ft, double *reach_ft);
    double        t_origin_ns;/**< plant ns of frame 0 (the last power-up)      */
    int64_t       k_next;     /**< next frame index from the origin            */
    int           fail_run;   /**< consecutive no-return readings               */
    int           last_good_cm;/**< last real return, cm                        */
    int           have_good;
    fwhost_uart_byte_t q[AGL_WIRE_Q];  /**< pending bytes, plant-time ns       */
    int           q_head, q_len;
    uint64_t      last_out_ns;/**< latest start handed out (plant ns)            */

    tw_rng rng_noise, rng_lost, rng_garb, rng_loss, rng_ragged, rng_sleep, rng_echo;

    /* ---- truth of what was put on the wire (for the judge) -------------------- */
    double t_last_return;     /**< plant time of the last real return frame, s  */
    double t_last_unclean;    /**< plant time of the last frame that was not a clean return */
    double t_dark_since;      /**< start of the current run without returns, s (-1: not dark) */
    int    dark_injected;     /**< the current dark run began under an injected fault */
    uint64_t frames, frames_return, frames_err, frames_lost, frames_silent;
    uint64_t garb_pairs, corrupted, dropped, filler, sleep_corrupted;
    uint64_t frames_echo;     /**< readings that carried the window's reflection */

    /** Called for every frame slot with the plant time and what it carried:
     *  1 return, 0 no return or silent; injected says a fault caused it. */
    void (*on_frame)(void *ctx, double t_s, int has_return, int clean, int injected);
} agl_wire_t;

/**
 * @brief Seed the noise streams and set the generator to frame 0 at t = 0.
 * @param seed  run seed (each noise source draws from its own stream)
 */
void agl_wire_reset(agl_wire_t *w, uint64_t seed);

/** @brief Power the sensor up (or down) at plant time t (s). */
void agl_wire_set_power(agl_wire_t *w, int on, double t_s);

/**
 * @brief The next byte at or after @p after_ns (plant ns). Always true: a
 *        silent line answers with an unrouted filler byte.
 */
int agl_wire_next(agl_wire_t *w, uint64_t after_ns, fwhost_uart_byte_t *out);

/** @brief Light-sleep hook: may corrupt a byte arriving while the chip sleeps. */
int agl_wire_sleep_filter(agl_wire_t *w, fwhost_uart_byte_t *b);

#endif /* AGL_SF30_WIRE_H */
