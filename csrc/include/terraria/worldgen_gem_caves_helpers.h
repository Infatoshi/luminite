/* WorldGen.gemCave / countTiles / Spread.Gem for pass 65.
 * Oracle: WorldGen.cs gemCave 5077-5091, countTiles 4943-4954,
 * nextCount 4956-5019, randGem 5093-5101, randGemTile 5103-5122,
 * Spread.Gem 292-360, Gemmable 490-496, PlaceTile 178 at 43153-43160,
 * TileFrame 178 at 60401-60449.
 *
 * CountedTiles and the Spread.Gem lists/hashset are caller-owned. No
 * allocation during execution.
 *
 * INTEGRATE: replace place/frame stand-ins with tr_worldgen_place_tile
 * type 178 and tr_worldgen_tile_frame once worldgen_tile_core.c adds
 * is_supported_frame_center 178 and PlaceTile case 178. */

#ifndef TERRARIA_WORLDGEN_GEM_CAVES_HELPERS_H
#define TERRARIA_WORLDGEN_GEM_CAVES_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_GEM_CAVES_GEM_COUNT = 6,
    TR_GEM_CAVES_COUNTED_CAP = 1024,
    TR_GEM_CAVES_SPREAD_HASH = 4096,
    TR_GEM_CAVES_LIST_CAP = 8192,
    TR_TILE_EXPOSED_GEM = 178,
    TR_WALL_GEM_BASE = 48
};

typedef struct tr_worldgen_gem_caves_workspace {
    uint8_t gem[TR_GEM_CAVES_GEM_COUNT];
    int32_t max_tile_count;
    int32_t num_tile_count;
    int32_t lava_count;
    int32_t ice_count;
    int32_t sand_count;
    int32_t rock_count;
    int32_t shroom_count;
    uint32_t counted_gen;
    uint32_t counted_stamp[TR_GEM_CAVES_COUNTED_CAP];
    int32_t counted_x[TR_GEM_CAVES_COUNTED_CAP];
    int32_t counted_y[TR_GEM_CAVES_COUNTED_CAP];
    uint32_t spread_gen;
    uint32_t spread_stamp[TR_GEM_CAVES_SPREAD_HASH];
    int32_t spread_x[TR_GEM_CAVES_SPREAD_HASH];
    int32_t spread_y[TR_GEM_CAVES_SPREAD_HASH];
    int32_t list_x[TR_GEM_CAVES_LIST_CAP];
    int32_t list_y[TR_GEM_CAVES_LIST_CAP];
    int32_t list2_x[TR_GEM_CAVES_LIST_CAP];
    int32_t list2_y[TR_GEM_CAVES_LIST_CAP];
} tr_worldgen_gem_caves_workspace_t;

int tr_worldgen_gem_caves_count_tiles(tr_worldgen_sim_t *sim,
                            tr_worldgen_gem_caves_workspace_t *workspace,
                            int32_t x, int32_t y, int jungle, int lava_ok,
                            int32_t *out_count);

int tr_worldgen_gem_cave(tr_worldgen_sim_t *sim,
                         tr_worldgen_gem_caves_workspace_t *workspace,
                         int32_t x, int32_t y);

#endif
