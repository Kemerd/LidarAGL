/**
 * @file    aircraft.h
 * @brief   Vertical truth of the aircraft: a program of flight phases.
 *
 * @details The box only ever sees the height under the belly, so the aircraft
 *          is modelled in one axis: wheel height above the surface h (ft) and
 *          vertical speed v (ft/s, + up), integrated at a fixed 1 ms step.
 *
 *          A flight is a list of phases, each one line of three numbers, run in
 *          order. A scenario writes the list once at t = 0, so a profile never
 *          depends on when an event happens to land on the step grid:
 *
 *            kind            a                 b                c
 *            1 HOLD          seconds           -                -
 *            2 CLIMB         rate, ft/min      level at, ft     -
 *                            (rate 0: the params' climb rate, ac.climb_fpm)
 *            3 DESCEND       rate, ft/min      down to, ft      flare from, ft
 *            4 ROLL          seconds           -                -
 *
 *          HOLD keeps the vertical speed at zero (level in the air, parked or
 *          taxiing on the ground). ROLL is HOLD on the ground and says so
 *          (a take-off roll, a roll-out, the roll of a touch-and-go). CLIMB
 *          leaves the ground if on it, climbs at its rate and levels off at
 *          its height (anticipating the level-off with the acceleration
 *          limit). DESCEND sinks at its rate and ends when the wheels pass its
 *          height; a height of 0 lands: the descent rounds out and flares to
 *          the touchdown sink, and the phase ends at touchdown. The phase that
 *          follows a DESCEND to a height decides what happens there (a HOLD
 *          levels off, a CLIMB is a go-around).
 *
 *          Flare law (DESCEND to 0):
 *            - c > 0: below c ft the commanded sink blends linearly from the
 *              phase rate at c to the touchdown sink at 0 (a pilot's flare
 *              from a chosen height);
 *            - c = 0: a constant-deceleration round-out at the acceleration
 *              limit, v = -sqrt(v_td^2 + 2 a h), which begins by itself where
 *              that law first asks for less sink than the phase rate.
 *          Every change of vertical speed is limited to the acceleration
 *          limit (the airframe cannot change its rate instantly).
 *
 *          After the last phase the aircraft holds.
 */
#ifndef AGL_AIRCRAFT_H
#define AGL_AIRCRAFT_H

#include <stdint.h>

/** @brief Longest phase program. */
#define AGL_AC_MAX_PHASES 32

/** @brief Phase kinds (the numbers a scenario writes). */
enum {
    AGL_PH_NONE    = 0,
    AGL_PH_HOLD    = 1,
    AGL_PH_CLIMB   = 2,
    AGL_PH_DESCEND = 3,
    AGL_PH_ROLL    = 4
};

/** @brief One phase: its kind and its three numbers (see the table above). */
typedef struct {
    int    kind;
    double a, b, c;
} agl_phase_t;

/** @brief The aircraft: parameters, its phase program and its state. */
typedef struct agl_ac_s {
    /* ---- parameters (params file) ---------------------------------------- */
    double accel_fps2;   /**< vertical acceleration limit, ft/s^2            */
    double td_fps;       /**< touchdown sink of a flared landing, ft/s       */
    double step_s;       /**< integration step, s                            */
    double climb_fps;    /**< climb rate of a CLIMB phase whose rate is 0, ft/s (params) */

    /* ---- the program -------------------------------------------------------- */
    agl_phase_t ph[AGL_AC_MAX_PHASES];
    int         n_ph;    /**< phases written (the highest index set, + 1)    */
    int         cur;     /**< phase running now (n_ph when the program ended)*/
    double      ph_t0;   /**< time the current phase began, s                */

    /* ---- state ---------------------------------------------------------------- */
    int64_t n_steps;     /**< integration steps taken (time = n_steps x step)*/
    double t;            /**< time, s                                        */
    double h;            /**< wheel height above the surface, ft             */
    double v;            /**< vertical speed, ft/s (+ up)                    */
    int    on_ground;    /**< 1 while the wheels are on the surface          */
    double t_ground;     /**< time the wheels last met the surface, s        */
    double t_air;        /**< time the wheels last left the surface, s       */
    int    touchdowns;   /**< landings so far                                */
    double td_sink_fps;  /**< sink at the last touchdown, ft/s               */

    /* ---- observer: called after every integration step ---------------------- */
    void (*on_step)(void *ctx, const struct agl_ac_s *ac, double h_prev);
    void  *ctx;
} agl_ac_t;

/**
 * @brief Set the aircraft up on the ground (h0 = 0) or in the air at h0.
 * @param ac     aircraft (zeroed and filled here)
 * @param h0     initial wheel height, ft (>= 0)
 * @param v0     initial vertical speed, ft/s
 * @param accel  acceleration limit, ft/s^2 (> 0)
 * @param td     touchdown sink, ft/s (> 0)
 * @param step   integration step, s (> 0)
 * @return 0 ok, -1 an argument is out of range
 */
int agl_ac_init(agl_ac_t *ac, double h0, double v0, double accel, double td, double step);

/**
 * @brief Write one field of phase i ("kind", "a", "b" or "c" by index 0..3).
 * @return 0 ok, -1 bad index, field or value
 */
int agl_ac_set_phase(agl_ac_t *ac, int i, int field, double value);

/** @brief Advance the aircraft to time t (whole steps; never backwards). */
void agl_ac_advance(agl_ac_t *ac, double t);

#endif /* AGL_AIRCRAFT_H */
