/**
 * @file    aircraft.c
 * @brief   The phase program of aircraft.h, integrated at a fixed step.
 */
#include "aircraft.h"

#include <math.h>
#include <string.h>

/** @brief ft/min to ft/s. */
#define FPM_TO_FPS (1.0 / 60.0)

int agl_ac_init(agl_ac_t *ac, double h0, double v0, double accel, double td, double step)
{
    if (ac == NULL || !(h0 >= 0.0) || !isfinite(v0) || !(accel > 0.0) || !(td > 0.0) || !(step > 0.0)) {
        return -1;
    }
    memset(ac, 0, sizeof *ac);
    ac->accel_fps2 = accel;
    ac->td_fps     = td;
    ac->step_s     = step;
    ac->h          = h0;
    ac->v          = (h0 > 0.0) ? v0 : 0.0;
    /* Starting on the surface means parked: the ground clock runs from t = 0. */
    ac->on_ground  = (h0 <= 0.0);
    ac->t_ground   = 0.0;
    ac->t_air      = ac->on_ground ? -1.0 : 0.0;
    return 0;
}

int agl_ac_set_phase(agl_ac_t *ac, int i, int field, double value)
{
    if (ac == NULL || i < 0 || i >= AGL_AC_MAX_PHASES || field < 0 || field > 3 || !isfinite(value)) {
        return -1;
    }
    agl_phase_t *p = &ac->ph[i];
    switch (field) {
    case 0:
        /* A kind outside the table is refused rather than read as HOLD. */
        if (value != floor(value) || value < AGL_PH_NONE || value > AGL_PH_ROLL) {
            return -1;
        }
        p->kind = (int)value;
        break;
    case 1: p->a = value; break;
    case 2: p->b = value; break;
    default: p->c = value; break;
    }
    /* The program runs up to the highest phase written. */
    if (i + 1 > ac->n_ph) {
        ac->n_ph = i + 1;
    }
    return 0;
}

/** @brief Kind of phase i, NONE beyond the program. */
static int kind_at(const agl_ac_t *ac, int i)
{
    return (i >= 0 && i < ac->n_ph) ? ac->ph[i].kind : AGL_PH_NONE;
}

/** @brief Start the next phase now. */
static void next_phase(agl_ac_t *ac)
{
    ac->cur++;
    ac->ph_t0 = ac->t;
}

/**
 * @brief Close phases whose end condition holds, then return the vertical
 *        speed the running phase asks for (ft/s, + up).
 */
static double phase_target(agl_ac_t *ac)
{
    /* A phase may end the moment it starts (a zero-second HOLD): loop. */
    for (int guard = 0; guard < AGL_AC_MAX_PHASES + 1 && ac->cur < ac->n_ph; ++guard) {
        const agl_phase_t *p = &ac->ph[ac->cur];
        int ended = 0;
        switch (p->kind) {
        case AGL_PH_HOLD:
        case AGL_PH_ROLL:
            ended = (ac->t - ac->ph_t0) >= p->a;
            break;
        case AGL_PH_CLIMB:
            /* Ended once the anticipated level-off has brought the climb to
             * rest at (or just past) the level. */
            ended = (ac->h >= p->b - 1e-6 || ac->h + ac->v * ac->v / (2.0 * ac->accel_fps2) >= p->b)
                    && ac->v <= 0.0 && !ac->on_ground;
            break;
        case AGL_PH_DESCEND:
            if (p->b > 0.0) {
                /* Levelling off (next phase HOLD) ends when the sink is
                 * arrested; any other hand-over ends at the height itself. */
                if (kind_at(ac, ac->cur + 1) == AGL_PH_HOLD) {
                    ended = (ac->h - ac->v * ac->v / (2.0 * ac->accel_fps2) <= p->b) && ac->v >= 0.0;
                } else {
                    ended = ac->h <= p->b;
                }
            } else {
                ended = ac->on_ground && ac->t_ground >= ac->ph_t0;
            }
            break;
        default:
            ended = 1;   /* NONE: an unwritten gap in the program is skipped */
            break;
        }
        if (!ended) {
            break;
        }
        next_phase(ac);
    }
    if (ac->cur >= ac->n_ph) {
        return 0.0;      /* program over: hold */
    }

    const agl_phase_t *p = &ac->ph[ac->cur];
    double a = ac->accel_fps2;
    switch (p->kind) {
    case AGL_PH_CLIMB: {
        /* A rate of 0 asks for the aircraft's own climb rate (a seeded parameter: the POH gives the speed, Vy, not
         * the rate it climbs at). */
        double rate = (p->a != 0.0) ? fabs(p->a) * FPM_TO_FPS : ac->climb_fps;
        /* Begin the level-off where the acceleration limit just stops the
         * climb at the level. */
        if (!ac->on_ground && ac->v > 0.0 && ac->h + ac->v * ac->v / (2.0 * a) >= p->b) {
            return 0.0;
        }
        return rate;
    }
    case AGL_PH_DESCEND: {
        double rate = fabs(p->a) * FPM_TO_FPS;
        double tgt  = -rate;
        if (p->b > 0.0) {
            if (kind_at(ac, ac->cur + 1) == AGL_PH_HOLD && ac->v < 0.0 &&
                ac->h - ac->v * ac->v / (2.0 * a) <= p->b) {
                tgt = 0.0;                         /* anticipated level-off   */
            }
            return tgt;
        }
        /* Landing: the flare law. */
        if (p->c > 0.0) {
            if (ac->h < p->c) {
                double blend = ac->h / p->c;
                double sink  = ac->td_fps + (rate - ac->td_fps) * blend;
                tgt = -fmax(sink, ac->td_fps);
            }
        } else {
            double ro = -sqrt(ac->td_fps * ac->td_fps + 2.0 * a * ac->h);
            if (ro > tgt) {
                tgt = ro;                          /* constant-decel round-out */
            }
        }
        return tgt;
    }
    default:
        return 0.0;                                /* HOLD, ROLL */
    }
}

/** @brief One integration step. */
static void step_once(agl_ac_t *ac)
{
    double h_prev = ac->h;
    double tgt    = phase_target(ac);

    if (ac->on_ground && tgt <= 0.0) {
        /* Parked, taxiing or rolling: the wheels stay on the surface. */
        ac->h = 0.0;
        ac->v = 0.0;
    } else {
        if (ac->on_ground) {
            ac->on_ground = 0;                     /* rotation: wheels off    */
            ac->t_air     = ac->t;
        }
        /* The airframe changes its rate at the acceleration limit at most. */
        double dv_max = ac->accel_fps2 * ac->step_s;
        double dv     = tgt - ac->v;
        if (dv > dv_max) {
            dv = dv_max;
        } else if (dv < -dv_max) {
            dv = -dv_max;
        }
        ac->v += dv;
        ac->h += ac->v * ac->step_s;
        if (ac->h <= 0.0) {
            /* Touchdown: the sink is recorded, then the gear holds it. */
            ac->td_sink_fps = -ac->v;
            ac->h           = 0.0;
            ac->v           = 0.0;
            ac->on_ground   = 1;
            ac->t_ground    = (double)(ac->n_steps + 1) * ac->step_s;
            ac->touchdowns++;
        }
    }
    /* Time from the step count, so a long flight does not drift. */
    ac->n_steps++;
    ac->t = (double)ac->n_steps * ac->step_s;
    if (ac->on_step != NULL) {
        ac->on_step(ac->ctx, ac, h_prev);
    }
}

void agl_ac_advance(agl_ac_t *ac, double t)
{
    if (ac == NULL || !isfinite(t)) {
        return;
    }
    /* Whole steps only: the half-step tolerance keeps a target that equals a
     * step boundary from being missed to rounding. */
    while (ac->t + 0.5 * ac->step_s <= t) {
        step_once(ac);
    }
}
