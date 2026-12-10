/* Underworld pass helpers. Oracle citations live next to each function.
 *
 * Liquid.QuickWater            Liquid.cs 79-109
 * Liquid.SettleWaterAt         Liquid.cs 111-224
 * WorldGen.TryGrowingTreeByType(634) WorldGen.cs 18547
 *   owner: tr_worldgen_try_growing_tree_by_type
 * WorldGen.AddHellHouses       WorldGen.cs 20009-20491
 * WorldGen.HellFort            WorldGen.cs 20493-20869
 * Chest.CreateChest            owner: tr_worldgen_create_chest
 *
 * TileFrame types 56/57: worldgen_tile_core.c is_supported_frame_center
 * and the ash merge branch (WorldGen.cs 60252 / 61762). RangeFrame is
 * WorldGen.cs 59551. */

#ifndef TERRARIA_WORLDGEN_UNDERWORLD_HELPERS_H
#define TERRARIA_WORLDGEN_UNDERWORLD_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_sim.h"

typedef tr_worldgen_buried_chest_workspace_t
    tr_worldgen_underworld_workspace_t;

int tr_worldgen_underworld_quick_water(tr_worldgen_sim_t *sim, int32_t verbose,
                                       int32_t min_y, int32_t max_y);
int tr_worldgen_underworld_try_ash_tree(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y);
int tr_worldgen_underworld_add_hell_houses(
    tr_worldgen_sim_t *sim, tr_worldgen_underworld_workspace_t *workspace);
int tr_worldgen_underworld_liquid_check(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y, int this_type);
int tr_worldgen_underworld_lava_check(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y);
int tr_worldgen_underworld_honey_check(tr_worldgen_sim_t *sim, int32_t x,
                                       int32_t y);
int tr_worldgen_underworld_shimmer_check(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y);

#endif
