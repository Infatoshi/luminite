/* Statues pass helpers: PlaceStatueTrap (WorldGen.cs:1016-1031)
 * with WorldUtils.WireLine (WorldUtils.cs:70-87) and PlaceWire (41829-41837). */

#ifndef TERRARIA_WORLDGEN_STATUES_HELPERS_H
#define TERRARIA_WORLDGEN_STATUES_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_STATUES = 105,
    TR_TILE_STATUE_OF_KING = 349,
    TR_TILE_PRESSURE_PLATE = 135,
    TR_TILE_THIN_ICE = 162
};

/* WorldGen.PlaceStatueTrap(x, y). */
int tr_worldgen_statues_place_statue_trap(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y);

#endif
