/* WorldGen.Place3x2 for altar type 26.
 * Oracle: Terraria/WorldGen.cs:37033-37139.
 * Style 0 is the Corruption altar. Style 1 is the Crimson altar.
 * Other types are fail-closed. The type-187 Large Pile 2 path stays in
 * worldgen_tile_core.c and is not edited here. */

#ifndef TERRARIA_WORLDGEN_PLACE_3X2_H
#define TERRARIA_WORLDGEN_PLACE_3X2_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_ALTAR_3X2 = 26
};

/*
 * WorldGen.Place3x2(x, y, type, style). Only type 26 is supported.
 * Returns TR_WG_OK when the oracle would return, including the no-op
 * bounds and failed-fit cases. Unknown types are TR_WG_ERR_UNIMPLEMENTED.
 */
int tr_worldgen_place_3x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style);

#endif
