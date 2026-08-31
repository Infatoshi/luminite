/* WorldGen.Caverer:58467 and WorldGen.digTunnel:58544.
 * Pass-time, allocation-free. */
#ifndef TERRARIA_WORLDGEN_CAVE_TUNNELS_H
#define TERRARIA_WORLDGEN_CAVE_TUNNELS_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

int tr_worldgen_caverer(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

int tr_worldgen_dig_tunnel(tr_worldgen_sim_t *sim, double x, double y,
                           double x_dir, double y_dir, int32_t steps,
                           int32_t size, bool wet, tr_vec2d_t *out_pos);

#endif
