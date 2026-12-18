/**
 * @file    geometry.c
 * @brief   The beam in three dimensions over the terrain (geometry.h).
 */
#include "geometry.h"

#include <math.h>
#include <stddef.h>

/** @brief Degrees to radians. */
#define G_DEG (3.14159265358979323846 / 180.0)
/** @brief Two pi. */
#define G_2PI (2.0 * 3.14159265358979323846)

/** @brief March step along the beam, ft: a 0.5 ft fence is still met by a beam within 60 deg of the vertical. */
#define G_MARCH_FT 0.25
/** @brief Bisection steps on the crossing found by the march (0.25 ft / 2^20: far below the 1 cm resolution). */
#define G_BISECT 20
/** @brief Half the span of the slope estimate at the spot, ft. */
#define G_SLOPE_FT 0.1
/** @brief Least cosine of incidence reported (a grazing hit returns as good as nothing). */
#define G_COS_MIN 0.02

double agl_terrain_h(const agl_terrain_t *t, double x, int skip_canopy, double *refl, int *canopy)
{
    /* The ground's shape first (steps and rolling ground add), then what stands on it (the tallest block or canopy
     * top), and the reflectance of what is there (dark patches multiply). */
    double ground = 0.0, stand = 0.0, r = 1.0;
    int cidx = -1;
    if (t != NULL) {
        for (int i = 0; i < AGL_GEO_MAX_FEAT; ++i) {
            const agl_feature_t *f = &t->f[i];
            if (f->kind == AGL_TF_NONE || x < f->x0 || x > f->x1) {
                continue;
            }
            switch (f->kind) {
            case AGL_TF_STEP:
                ground += f->h;
                break;
            case AGL_TF_ROLLING:
                if (f->a > 0.0) {
                    ground += f->h * sin(G_2PI * (x - f->x0) / f->a);
                }
                break;
            case AGL_TF_BLOCK:
                if (f->h > stand) {
                    stand = f->h;
                    cidx = -1;
                }
                break;
            case AGL_TF_CANOPY:
                if (!skip_canopy && f->h > stand) {
                    stand = f->h;
                    cidx = i;
                }
                break;
            case AGL_TF_DARK:
                if (f->p > 0.0) {
                    r *= f->p;
                }
                break;
            default:
                break;
            }
        }
    }
    if (refl != NULL) {
        *refl = r;
    }
    if (canopy != NULL) {
        *canopy = cidx;
    }
    return ground + stand;
}

void agl_geo_beam(double pitch_deg, double roll_deg, double mpitch_deg, double mroll_deg, double *fwd, double *down)
{
    /* The beam in body axes: down the housing axis, tilted by the skin's slope (forward +, right +). */
    double bx = tan(mpitch_deg * G_DEG), by = tan(mroll_deg * G_DEG), bz = 1.0;
    double n = sqrt(bx * bx + by * by + bz * bz);
    bx /= n; by /= n; bz /= n;
    /* Body to earth (north = along the track, east = right, down), yaw 0, roll then pitch:
     *   forward = c(th) bx + s(ph) s(th) by + c(ph) s(th) bz
     *   down    = -s(th) bx + s(ph) c(th) by + c(ph) c(th) bz
     * (a nose-up pitch turns the belly, and the beam with it, toward the front). */
    double th = pitch_deg * G_DEG, ph = roll_deg * G_DEG;
    double ct = cos(th), st = sin(th), cp = cos(ph), sp = sin(ph);
    if (fwd != NULL) {
        *fwd = ct * bx + sp * st * by + cp * st * bz;
    }
    if (down != NULL) {
        *down = -st * bx + sp * ct * by + cp * ct * bz;
    }
}

/** @brief Upper bound of the terrain's height anywhere (where a downward ray can first meet it). */
static double terrain_top(const agl_terrain_t *t)
{
    double up = 0.0, stand = 0.0;
    for (int i = 0; t != NULL && i < AGL_GEO_MAX_FEAT; ++i) {
        const agl_feature_t *f = &t->f[i];
        if (f->kind == AGL_TF_STEP || f->kind == AGL_TF_ROLLING) {
            up += fabs(f->h);
        } else if ((f->kind == AGL_TF_BLOCK || f->kind == AGL_TF_CANOPY) && f->h > stand) {
            stand = f->h;
        }
    }
    return up + stand;
}

int agl_geo_cast(const agl_terrain_t *t, double x, double H, double fwd, double down, double s_max, int skip_canopy,
                 agl_hit_t *hit)
{
    if (!(down > 0.0) || !(s_max > 0.0) || hit == NULL) {
        return 0;                              /* a beam level or upward never meets the ground */
    }
    /* ---- march from where the ray could first touch the tallest terrain ---------------------------------------- */
    double s0 = (H - terrain_top(t)) / down - G_MARCH_FT;
    if (s0 < 0.0) {
        s0 = 0.0;
    }
    double lo = -1.0, hi = -1.0;
    for (double s = s0; s <= s_max + G_MARCH_FT; s += G_MARCH_FT) {
        double z = H - s * down;
        if (z <= agl_terrain_h(t, x + s * fwd, skip_canopy, NULL, NULL)) {
            hi = s;
            lo = (s - G_MARCH_FT > 0.0) ? s - G_MARCH_FT : 0.0;
            break;
        }
    }
    if (hi < 0.0) {
        return 0;
    }
    /* ---- the crossing, by bisection --------------------------------------------------------------------------------- */
    for (int k = 0; k < G_BISECT; ++k) {
        double m = 0.5 * (lo + hi);
        if (H - m * down <= agl_terrain_h(t, x + m * fwd, skip_canopy, NULL, NULL)) {
            hi = m;
        } else {
            lo = m;
        }
    }
    if (hi > s_max) {
        return 0;
    }
    double xs = x + hi * fwd;
    double refl = 1.0;
    int cidx = -1;
    double zs = agl_terrain_h(t, xs, skip_canopy, &refl, &cidx);
    /* ---- incidence: the beam against the surface's upward normal (-T', 1) / |.| ------------------------------------
     * A front face met by a forward-looking beam has a large positive slope there and reads cos = fwd, as it should;
     * a face turned away reads negative and is clamped to a grazing nothing. */
    double slope = (agl_terrain_h(t, xs + G_SLOPE_FT, skip_canopy, NULL, NULL) -
                    agl_terrain_h(t, xs - G_SLOPE_FT, skip_canopy, NULL, NULL)) / (2.0 * G_SLOPE_FT);
    double c = (slope * fwd + down) / sqrt(1.0 + slope * slope);
    if (c < G_COS_MIN) {
        c = G_COS_MIN;
    } else if (c > 1.0) {
        c = 1.0;
    }
    hit->s_ft    = hi;
    hit->x_ft    = xs;
    hit->z_ft    = zs;
    hit->cos_inc = c;
    hit->refl    = refl;
    hit->canopy  = cidx;
    return 1;
}
