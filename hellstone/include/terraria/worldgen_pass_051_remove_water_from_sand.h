/* Registered pass 51: WorldGen "Remove Water From Sand" lambda,
 * WorldGen.cs 9734-9757. No WorldGen helper methods. Tile.active / type /
 * liquid are Tile.TML.VanillaRemapping.cs 26 / 16 / 143. liquid=0 writes
 * LiquidAmount only; liquidType (line 149) is not written. Remix, drunk,
 * and other secret seeds are unsupported. Not wired into the pass table. */

#ifndef TERRARIA_WORLDGEN_PASS_051_REMOVE_WATER_FROM_SAND_H
#define TERRARIA_WORLDGEN_PASS_051_REMOVE_WATER_FROM_SAND_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_051_remove_water_from_sand(tr_worldgen_sim_t *sim);

#endif
