/**
 * @file    geometry.h
 * @brief   The beam in three dimensions: the airframe's attitude, the sensor fixed to it, and the terrain under it.
 *
 * @details The plant's original sensor reads the wheel height plus the mount height: a vertical beam over one flat
 *          surface. Real flight is not that (card SIM2): the aircraft moves forward at its groundspeed, pitches with
 *          its flight path and angle of attack, banks in the turn to final, shakes in turbulence, and the beam, fixed
 *          to the airframe, sweeps terrain that is not flat (a tree line, a berm, a road, a fence, rolling ground,
 *          steps). This module holds that geometry. It is switched on by a scenario (geo.enable 1); off, the plant
 *          does not call it and every run reads exactly what it always read.
 *
 *          Frames and signs
 *            x       along-track position, ft, measured from the current approach's planned touchdown point
 *                    (negative before it: the final approach is x < 0, the runway and beyond x >= 0)
 *            height  above the runway's level (the datum the truth's wheel height uses), ft, up positive
 *            attitude  pitch theta (nose up +), roll phi (right wing down +), yaw along the track
 *            beam    in body axes (forward, right, down): straight down the housing axis, which is perpendicular to
 *                    the skin it clamps (cad/lidaragl_housing, nut faces flat to the body axis), tilted by the skin's
 *                    slope at the hole: mount_pitch (forward +) and mount_roll (right +)
 *          The body-to-earth rotation at zero heading (aerospace 3-2-1, yaw 0) takes the beam to earth axes; its
 *          forward and down components decide where it meets the terrain (the lateral component does not: the
 *          terrain varies along the track only, features are bands across the approach path).
 *
 *          Return strength
 *            A diffuse surface returns power in proportion to its reflectance and the cosine of the incidence, over
 *            the square of the range (Lambert's cosine law in the lidar range equation, P ~ rho cos(i) / R^2). The
 *            sensor's rated reach (100 m on a 70 % target, [REF-001] p8) is the range at which the head-on return
 *            from the runway's surface fades, so at incidence i over a surface of relative reflectance r the reach
 *            is reach x sqrt(r cos i).
 */
#ifndef AGL_GEOMETRY_H
#define AGL_GEOMETRY_H

#include <stdint.h>

/** @brief Most terrain features one scenario can place under the approach. */
#define AGL_GEO_MAX_FEAT 4

/** @brief Terrain feature kinds (the numbers a scenario writes as terrain.f<N>.kind). */
enum {
    AGL_TF_NONE    = 0,   /**< unused slot                                                                    */
    AGL_TF_BLOCK   = 1,   /**< a solid band x0..x1 standing h ft (a berm, a building row, a fence, a road bank) */
    AGL_TF_CANOPY  = 2,   /**< a tree canopy x0..x1, top h ft, a ft deep, a gap to the ground with chance p     */
    AGL_TF_ROLLING = 3,   /**< rolling ground over x0..x1: h ft amplitude, a ft wavelength                     */
    AGL_TF_STEP    = 4,   /**< the ground stands h ft (+ up, - down) from x0 to x1 (a bank, a cut, a river)    */
    AGL_TF_DARK    = 5    /**< a surface of relative reflectance p over x0..x1 (asphalt, water), no height     */
};

/** @brief One terrain feature (meaning of h, a and p by kind, above). */
typedef struct {
    int    kind;
    double x0, x1;   /**< along-track extent, ft (x0 < x1)  */
    double h, a, p;
} agl_feature_t;

/** @brief The terrain under the approach: flat runway-level ground plus up to AGL_GEO_MAX_FEAT features. */
typedef struct {
    agl_feature_t f[AGL_GEO_MAX_FEAT];
} agl_terrain_t;

/** @brief Where a beam met the terrain. */
typedef struct {
    double s_ft;      /**< slant range along the beam, ft                                    */
    double x_ft;      /**< along-track position of the spot, ft                              */
    double z_ft;      /**< height of the spot above the runway's level, ft                   */
    double cos_inc;   /**< cosine of the incidence on the surface (1 = head-on)              */
    double refl;      /**< relative reflectance of the surface there (1 = the runway's)      */
    int    canopy;    /**< index of the canopy feature hit, or -1                            */
} agl_hit_t;

/**
 * @brief Terrain height at x (solid surface; a canopy counts at its top unless skip_canopy).
 * @param refl  out (may be NULL): the relative reflectance there
 * @param canopy out (may be NULL): the canopy feature whose top this is, or -1
 */
double agl_terrain_h(const agl_terrain_t *t, double x, int skip_canopy, double *refl, int *canopy);

/**
 * @brief The beam's direction in earth axes for an attitude and a mount.
 * @param pitch_deg, roll_deg      the airframe's attitude
 * @param mpitch_deg, mroll_deg    the beam's tilt in the airframe (forward +, right +)
 * @param fwd, down                out: the beam's forward and down components (unit vector; the lateral one is
 *                                 not needed by a terrain that varies along the track only)
 */
void agl_geo_beam(double pitch_deg, double roll_deg, double mpitch_deg, double mroll_deg, double *fwd, double *down);

/**
 * @brief Cast the beam from a sensor at (x, H) to the terrain.
 * @param fwd, down    the beam's components (agl_geo_beam); down must be > 0 to meet the ground
 * @param s_max        farthest range searched, ft
 * @param skip_canopy  1: canopy features are not there (the pulse went through a gap)
 * @return 1 and @p hit filled when the beam meets the terrain within s_max, else 0
 */
int agl_geo_cast(const agl_terrain_t *t, double x, double H, double fwd, double down, double s_max, int skip_canopy,
                 agl_hit_t *hit);

#endif /* AGL_GEOMETRY_H */
