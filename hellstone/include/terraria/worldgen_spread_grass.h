#ifndef TERRARIA_WORLDGEN_SPREAD_GRASS_H
#define TERRARIA_WORLDGEN_SPREAD_GRASS_H

#include <stdint.h>

#include "terraria/tile_query.h"

/*
 * WorldGen.SpreadGrass. Pass 19 calls SpreadGrass(x, y, 59, 60) with
 * repeat true, default TileColorCache, and grassSpread reset to 0.
 * Source exceptions are swallowed. Native contract failures return
 * TR_WG_ERR_INVAL before mutation. NotTheBees is not implemented here.
 */
enum {
    TR_TILE_MUD = 59,
    TR_TILE_JUNGLE_GRASS = 60
};

int tr_worldgen_spread_grass(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t dirt, int32_t grass, int repeat,
                             tr_tile_color_cache_t color,
                             int32_t *grass_spread);

#endif
