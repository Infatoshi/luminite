// Utils.RotatedBy / Utils.RotatedByRandom (Utils.cs 966-974, 988) shared by
// the NPC and projectile ports. One copy so every caller draws the RNG the
// same way: RotatedByRandom draws NextDouble twice, left operand first, and
// keeps the angle in double; RotatedBy rotates about the default zero
// centre, so the result is centre + (...) and a -0 becomes +0.

#ifndef TERRARIA_ROTATE_H
#define TERRARIA_ROTATE_H

#include <math.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tick_sim.h"

/* Utils.RotatedBy(spinningpoint, radians), center = default. */
static inline tr_tick_vec2_t tr_rotated_by(float x, float y, double radians)
{
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    float vx = x - 0.0f; /* spinningpoint - center */
    float vy = y - 0.0f;
    tr_tick_vec2_t r;

    r.x = 0.0f + (vx * c - vy * s);
    r.y = 0.0f + (vx * s + vy * c);
    return r;
}

/* Main.rand.NextDouble() * max - Main.rand.NextDouble() * max, in that order. */
static inline double tr_random_rotation(tr_tick_sim_t *sim, double max_radians, uint32_t site)
{
    double a = tr_rng_next_double(&sim->main_rand, site) * max_radians;
    double b = tr_rng_next_double(&sim->main_rand, site) * max_radians;

    return a - b;
}

/* Utils.RotatedByRandom(spinningpoint, maxRadians). */
static inline tr_tick_vec2_t tr_rotated_by_random(tr_tick_sim_t *sim, float x, float y,
                                                  double max_radians, uint32_t site)
{
    return tr_rotated_by(x, y, tr_random_rotation(sim, max_radians, site));
}

#endif
