#ifndef TERRARIA_WORLDGEN_CONVERT_H
#define TERRARIA_WORLDGEN_CONVERT_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * WorldGen.Convert. WorldGen.cs 39908-40604.
 * conversionType 0-4 (purity, corruption, hallow, mushroom, crimson) are
 * exact. Types 5-7 (sand, snow, dirt sprays) return UNIMPLEMENTED until a
 * caller names them. TileLoader/WallLoader hooks are empty-mod no-ops.
 * Runtime KillTile (WorldGen.gen false) of thorns or invalid trees is
 * fail-closed; worldgen gen=true uses KillTile basic.
 */

int tr_worldgen_convert(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int32_t conversion_type, int32_t size, int tiles,
                        int walls);

#endif
