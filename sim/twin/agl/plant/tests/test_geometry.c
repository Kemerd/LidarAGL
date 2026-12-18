/**
 * @file    test_geometry.c
 * @brief   Self-check of the 3-D beam geometry (geometry.h, card SIM2): slant range, spot position, incidence and the
 *          terrain lookup, against closed-form answers. Built beside the plant (plant.cmake) and run as
 *          .nihil/build/module/test_agl_geometry.exe; exit 0 when every check holds, 1 otherwise.
 */
#include "../geometry.h"

#include <math.h>
#include <stdio.h>

static int g_fail = 0;
static int g_n = 0;

/** @brief One check: |got - want| <= tol, printed either way. */
static void near(const char *what, double got, double want, double tol)
{
    ++g_n;
    int ok = fabs(got - want) <= tol;
    if (!ok) {
        ++g_fail;
    }
    printf("%s %-58s got %12.6f want %12.6f\n", ok ? "ok  " : "FAIL", what, got, want);
}

int main(void)
{
    const double D = 3.14159265358979323846 / 180.0;
    agl_terrain_t flat = { 0 };
    agl_hit_t hit;
    double fwd, down;

    /* ---- the beam: level and untilted points straight down ------------------------------------------------------ */
    agl_geo_beam(0.0, 0.0, 0.0, 0.0, &fwd, &down);
    near("level, untilted: forward component", fwd, 0.0, 1e-12);
    near("level, untilted: down component", down, 1.0, 1e-12);

    /* ---- slant = h / cos(bank) over flat ground ------------------------------------------------------------------- */
    agl_geo_beam(0.0, 30.0, 0.0, 0.0, &fwd, &down);
    near("bank 30: down = cos 30", down, cos(30.0 * D), 1e-12);
    agl_geo_cast(&flat, 0.0, 200.0, fwd, down, 400.0, 0, &hit);
    near("bank 30, 200 ft: slant = 200 / cos 30", hit.s_ft, 200.0 / cos(30.0 * D), 1e-3);
    near("bank 30, flat: cos incidence = cos 30", hit.cos_inc, cos(30.0 * D), 1e-9);

    /* ---- pitch: nose down puts the spot behind, nose up ahead (the belly turns with the nose) --------------------- */
    agl_geo_beam(-10.0, 0.0, 0.0, 0.0, &fwd, &down);
    agl_geo_cast(&flat, -1000.0, 150.0, fwd, down, 400.0, 0, &hit);
    near("pitch -10, 150 ft: slant = 150 / cos 10", hit.s_ft, 150.0 / cos(10.0 * D), 1e-3);
    near("pitch -10, 150 ft: spot 150 tan 10 behind", hit.x_ft, -1000.0 - 150.0 * tan(10.0 * D), 1e-3);
    agl_geo_beam(8.0, 0.0, 0.0, 0.0, &fwd, &down);
    agl_geo_cast(&flat, 0.0, 100.0, fwd, down, 400.0, 0, &hit);
    near("pitch +8, 100 ft: spot 100 tan 8 ahead", hit.x_ft, 100.0 * tan(8.0 * D), 1e-3);

    /* ---- the mount's tilt adds to the attitude in the same plane ----------------------------------------------------- */
    agl_geo_beam(-10.0, 0.0, 5.0, 0.0, &fwd, &down);
    near("pitch -10 + mount forward 5 = net -5: down = cos 5", down, cos(5.0 * D), 1e-12);
    near("pitch -10 + mount forward 5: forward = -sin 5", fwd, -sin(5.0 * D), 1e-12);
    /* A right bank turns the belly to the left; a beam tilted 20 deg to the airframe's right is vertical again. */
    agl_geo_beam(0.0, 20.0, 0.0, 20.0, &fwd, &down);
    near("bank 20 right, mount 20 right: straight down again", down, 1.0, 1e-12);
    agl_geo_beam(0.0, 20.0, 0.0, -20.0, &fwd, &down);
    near("bank 20 right, mount 20 left: 40 deg off the vertical", down, cos(40.0 * D), 1e-12);

    /* ---- terrain lookup ------------------------------------------------------------------------------------------- */
    agl_terrain_t t = { 0 };
    t.f[0] = (agl_feature_t){ AGL_TF_BLOCK, -1500.0, -1000.0, 50.0, 0.0, 0.0 };       /* a tree line, solid */
    t.f[1] = (agl_feature_t){ AGL_TF_STEP, -3000.0, -2000.0, -20.0, 0.0, 0.0 };       /* a cut 20 ft down   */
    t.f[2] = (agl_feature_t){ AGL_TF_ROLLING, -6000.0, -4000.0, 10.0, 1000.0, 0.0 };  /* rolling ground     */
    t.f[3] = (agl_feature_t){ AGL_TF_DARK, -500.0, 0.0, 0.0, 0.0, 0.25 };             /* dark asphalt       */
    double refl;
    near("block: inside it stands 50 ft", agl_terrain_h(&t, -1200.0, 0, NULL, NULL), 50.0, 0.0);
    near("block: past it the ground is level", agl_terrain_h(&t, -900.0, 0, NULL, NULL), 0.0, 0.0);
    near("step: 20 ft down inside it", agl_terrain_h(&t, -2500.0, 0, NULL, NULL), -20.0, 0.0);
    near("rolling: a quarter wavelength in is the crest", agl_terrain_h(&t, -6000.0 + 250.0, 0, NULL, NULL), 10.0, 1e-9);
    agl_terrain_h(&t, -100.0, 0, &refl, NULL);
    near("dark: the reflectance inside it", refl, 0.25, 0.0);

    /* ---- casting onto a feature --------------------------------------------------------------------------------------- */
    agl_geo_beam(0.0, 0.0, 0.0, 0.0, &fwd, &down);
    agl_geo_cast(&t, -1200.0, 200.0, fwd, down, 400.0, 0, &hit);
    near("straight down over the tree line at 200 ft: 150 ft", hit.s_ft, 150.0, 1e-3);
    agl_geo_cast(&t, -2500.0, 200.0, fwd, down, 400.0, 0, &hit);
    near("straight down over the cut at 200 ft: 220 ft", hit.s_ft, 220.0, 1e-3);
    /* A beam 45 deg forward from 40 ft, 1600 ft out, meets the tree line's front face at x = -1500. */
    agl_geo_beam(45.0, 0.0, 0.0, 0.0, &fwd, &down);
    agl_geo_cast(&t, -1600.0, 140.0, fwd, down, 400.0, 0, &hit);
    near("45 deg forward from 140 ft: the face at x = -1500", hit.x_ft, -1500.0, 1e-2);
    near("... 100 ft ahead and 100 ft down: slant 100 / sin 45", hit.s_ft, 100.0 / sin(45.0 * D), 1e-2);
    near("... incidence on the face = cos 45", hit.cos_inc, cos(45.0 * D), 1e-2);

    /* ---- canopy: its top, or the ground beneath when the pulse goes through a gap ----------------------------------- */
    agl_terrain_t c = { 0 };
    int cidx = -2;
    c.f[1] = (agl_feature_t){ AGL_TF_CANOPY, -800.0, -600.0, 40.0, 15.0, 0.3 };
    near("canopy: its top", agl_terrain_h(&c, -700.0, 0, NULL, &cidx), 40.0, 0.0);
    near("canopy: which feature", (double)cidx, 1.0, 0.0);
    near("canopy skipped: the ground beneath", agl_terrain_h(&c, -700.0, 1, NULL, NULL), 0.0, 0.0);

    /* ---- nothing within the search ---------------------------------------------------------------------------------- */
    agl_geo_beam(0.0, 0.0, 0.0, 0.0, &fwd, &down);
    ++g_n;
    if (agl_geo_cast(&flat, 0.0, 500.0, fwd, down, 400.0, 0, &hit) != 0) {
        ++g_fail;
        printf("FAIL beyond the search: a hit reported\n");
    } else {
        printf("ok   beyond the search: no hit\n");
    }

    printf("[geometry] %d/%d checks passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
