#ifndef TERRARIA_WORLDGEN_CHECK_3X2_H
#define TERRARIA_WORLDGEN_CHECK_3X2_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_LARGE_PILE = 186,
    TR_TILE_LARGE_PILE2 = 187,
    TR_TILE_SANDSTONE = 396,
    TR_TILE_HARDENED_SAND = 397,
    TR_TILE_DESERT_FOSSIL = 404
};

/* WorldGen.Check3x2. Pass-20 closure covers Large Pile 2 type 187 styles 29-34
 * on conversion sand, hardened sand, sandstone, and desert fossil 404. Other
 * types are fail-closed. */
int tr_worldgen_check_3x2(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t type);

#endif
