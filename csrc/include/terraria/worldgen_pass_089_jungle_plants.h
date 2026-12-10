/* Registered pass 89: WorldGen "Jungle Plants" lambda, WorldGen.cs 12376-12394.
 * PlaceJunglePlant is WorldGen.cs 33078-33198. */

#ifndef TERRARIA_WORLDGEN_PASS_089_JUNGLE_PLANTS_H
#define TERRARIA_WORLDGEN_PASS_089_JUNGLE_PLANTS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

int tr_worldgen_place_jungle_plant(tr_worldgen_sim_t *sim, int32_t x2,
                                   int32_t y2, uint16_t type, int32_t style_x,
                                   int32_t style_y);
int tr_worldgen_pass_089_jungle_plants(tr_worldgen_sim_t *sim);

#endif /* TERRARIA_WORLDGEN_PASS_089_JUNGLE_PLANTS_H */
