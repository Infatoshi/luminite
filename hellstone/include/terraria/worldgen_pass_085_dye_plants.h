/* Registered pass 85: WorldGen "Dye Plants" lambda, WorldGen.cs 12256-12264. */

#ifndef TERRARIA_WORLDGEN_PASS_085_DYE_PLANTS_H
#define TERRARIA_WORLDGEN_PASS_085_DYE_PLANTS_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_085_dye_plants(tr_worldgen_sim_t *sim);
int tr_worldgen_plant_dye(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          bool exotic_plant);

#endif /* TERRARIA_WORLDGEN_PASS_085_DYE_PLANTS_H */
