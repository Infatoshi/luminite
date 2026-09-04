/* Spider cave helpers for registered pass 64.
 * Oracle:
 *   WorldGen.countTiles          WorldGen.cs:4943-4954
 *   WorldGen.nextCount           WorldGen.cs:4956-5018
 *   WorldGen.Spread.Spider       WorldGen.cs:362-438
 *   WorldGen.PlaceTight spiders  WorldGen.cs:27943-27959, 27966-27976
 *   WorldGen.PlacePot            WorldGen.cs:38872-38912
 *   WorldGen.PlaceSmallPile      WorldGen.cs:32013-32059
 *   WorldGen.PlaceTile type 187  WorldGen.cs:43377-43385, 43617-43622
 *   WorldGen.AddBuriedChest      WorldGen.cs:25962
 *   WorldGen.SquareWallFrame     WorldGen.cs:59392
 *
 * countTiles / Spread.Spider / PlaceTight(spiders:true) / PlacePot /
 * PlaceSmallPile have no shared native owner. PlaceTile type 187 frames
 * 187 which worldgen_tile_core.c rejects in is_supported_frame_center.
 * INTEGRATE: replace stand-ins with the owner symbols named in comments. */

#ifndef TERRARIA_WORLDGEN_SPIDER_CAVES_HELPERS_H
#define TERRARIA_WORLDGEN_SPIDER_CAVES_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_SPIDER_WALL = 62,
    TR_SPIDER_MAX_TILE_COUNT = 3500,
    /* nextCount is recursive in WorldGen.cs 4956-5018 (depth = path
     * length, <= maxTileCount). Native is iterative and pushes the four
     * neighbors before walking any of them, so the LIFO leftover is up
     * to 4 * maxTileCount. 8192 overflowed at ntiles=3405 on medium. */
    TR_SPIDER_COUNT_STACK = 16384,
    TR_SPIDER_MAP_W = 8400,
    TR_SPIDER_MAP_H = 2400,
    TR_SPIDER_MAP_BITS = TR_SPIDER_MAP_W * TR_SPIDER_MAP_H,
    TR_SPIDER_MAP_BYTES = (TR_SPIDER_MAP_BITS + 7) / 8,
    TR_SPIDER_BFS_QCAP = 65536,
    TR_TILE_SPIDER_THIN_ICE = 162,
    TR_TILE_SPIDER_TIGHT = 165,
    TR_TILE_SPIDER_LARGE_PILE2 = 187,
    TR_TILE_SPIDER_SMALL_PILE = 185,
    TR_TILE_SPIDER_POT = 28,
    TR_TILE_SPIDER_CHEST = 21,
    TR_TILE_SPIDER_SHROOM = 70,
    TR_TILE_SPIDER_STONE = 1,
    TR_TILE_SPIDER_SNOW = 147,
    TR_TILE_SPIDER_ICE = 161,
    TR_TILE_SPIDER_SAND = 53,
    TR_TILE_SPIDER_SANDSTONE = 396,
    TR_TILE_SPIDER_HARD_SAND = 397,
    TR_WALL_SPIDER_LAVA = 244
};

_Static_assert(TR_SPIDER_WALL == 62, "Spread.Spider wall is 62");
_Static_assert(TR_SPIDER_MAX_TILE_COUNT == 3500,
               "Spider Caves maxTileCount is 3500");
_Static_assert((int)TR_SPIDER_MAX_TILE_COUNT == (int)TR_WG_COUNTED_TILES_CAP,
               "countTiles leftover cap matches WorldGen.maxTileCount 3500");
_Static_assert(TR_SPIDER_COUNT_STACK >= 4 * TR_SPIDER_MAX_TILE_COUNT,
               "iterative nextCount leftover is 4 neighbors per counted tile");

typedef struct tr_worldgen_spider_caves_workspace {
    int32_t count_sx[TR_SPIDER_COUNT_STACK];
    int32_t count_sy[TR_SPIDER_COUNT_STACK];
    uint8_t counted[TR_SPIDER_MAP_BYTES];
    int32_t list_x[TR_SPIDER_BFS_QCAP];
    int32_t list_y[TR_SPIDER_BFS_QCAP];
    int32_t list2_x[TR_SPIDER_BFS_QCAP];
    int32_t list2_y[TR_SPIDER_BFS_QCAP];
    uint8_t vis[TR_SPIDER_MAP_BYTES];
} tr_worldgen_spider_caves_workspace_t;

_Static_assert(sizeof(((tr_worldgen_spider_caves_workspace_t *)0)->list_x)
                   == (size_t)TR_SPIDER_BFS_QCAP * sizeof(int32_t),
               "Spread.Spider current list covers the BFS cap");

/* WorldGen.countTiles. jungle false, lavaOk true in the pass lambda. */
int tr_worldgen_count_tiles(tr_worldgen_sim_t *sim,
                            tr_worldgen_spider_caves_workspace_t *ws, int32_t x,
                            int32_t y, int jungle, int lava_ok, int32_t *count);

/* WorldGen.Spread.Spider. */
int tr_worldgen_spread_spider(tr_worldgen_sim_t *sim,
                              tr_worldgen_spider_caves_workspace_t *ws,
                              int32_t x, int32_t y);

#endif
