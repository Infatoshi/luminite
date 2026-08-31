#ifndef TERRARIA_WORLDGEN_TILE_CLUMPS_H
#define TERRARIA_WORLDGEN_TILE_CLUMPS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * WorldGen.tileCounter, tileCounterNext, tileCounterKill, and
 * ScanTileColumnAndRemoveClumps. Bounds use identity.max_tiles_x/y
 * (Main.maxTilesX/Y). Tile stores use world width/height. tileCounterMax
 * is TR_WG_TILE_COUNTER_CAP (20). Source IndexOutOfRange is RANGE.
 * Null tileSolid after an active tile is INVAL. Kill of num > cap is
 * OVERFLOW after slots [0, cap).
 */

int tr_worldgen_tile_counter_next(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_tile_counter(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_tile_counter_kill(tr_worldgen_sim_t *sim);
int tr_worldgen_scan_tile_column_and_remove_clumps(tr_worldgen_sim_t *sim,
                                                   int32_t x);

#endif
