#ifndef TERRARIA_TILE_QUERY_H
#define TERRARIA_TILE_QUERY_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

/*
 * WorldGen.InWorld and the tile predicates SpreadGrass and Full Desert read.
 * Oracle: WorldGen.cs InWorld fluff compare against Main.maxTilesX/Y.
 * LiquidID.Lava = 1. Tile color occupies state bits 3-7.
 * Vanilla TileID.Count = 693.
 */
enum {
    TR_LIQUID_LAVA = 1,
    TR_LIQUID_SHIMMER = 3,
    TR_WORLDGEN_SPREAD_GRASS_FLUFF = 10,
    TR_WORLDGEN_GRASS_SPREAD_LIMIT = 1000,
    TR_WORLDGEN_BEACH_DISTANCE_QUERY = 380,
    TR_TILE_ID_COUNT_QUERY = 693
};

#define TR_STATE_TILE_COLOR_MASK  UINT32_C(0x000000f8)
#define TR_STATE_TILE_COLOR_SHIFT 3
#ifndef TR_STATE_FRAME_NUMBER_SHIFT
#define TR_STATE_FRAME_NUMBER_SHIFT 13
#define TR_STATE_FRAME_NUMBER_MASK  UINT32_C(0x00006000)
#endif
#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)
#endif

typedef struct {
    uint8_t color;
    int fullbright;
    int invisible;
} tr_tile_color_cache_t;

/* WorldGen.InWorld. 1 inside, 0 outside. max_tiles_* are Main.maxTilesX/Y. */
int tr_worldgen_in_world(int32_t x, int32_t y, int32_t fluff,
                         int32_t max_tiles_x, int32_t max_tiles_y);

/* InWorld using identity.max_tiles_x/y. 0 if sim or identity extents are 0. */
int tr_worldgen_in_world_sim(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int32_t fluff);

/* 1 if (x, y) indexes the five-array store. */
int tr_worldgen_tile_in_array(const tr_world_t *w, int32_t x, int32_t y);

/* LiquidType == LiquidID.Lava. */
int tr_worldgen_tile_lava(const tr_world_t *w, size_t id);

/* lava() && liquid > 0. */
int tr_worldgen_tile_lava_with_amount(const tr_world_t *w, size_t id);

/*
 * Main.tileSolid[type]. 1 solid, 0 not solid, -1 source IndexOutOfRange or
 * NullReference on the table.
 */
int tr_worldgen_tile_solid(const tr_worldgen_sim_t *sim, int32_t type);

/* Vanilla snapshot tables. Out of range is 0. */
int tr_worldgen_tbl_solid(int32_t type);
int tr_worldgen_tbl_solid_top(int32_t type);
int tr_worldgen_tbl_frame_important(int32_t type);
int tr_worldgen_tbl_brick(int32_t type);
int tr_worldgen_tbl_merge_dirt(int32_t type);
int tr_worldgen_tbl_moss(int32_t type);

/*
 * WorldGen.SolidTile(i, j, noDoors). Catch IndexOutOfRange/NullReference as 0.
 * Null sim or missing arrays: -1. no_doors true also rejects closed door 10.
 */
int tr_worldgen_solid_tile(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int no_doors);

/* WorldGen.SolidTile2(i, j). Same catch rule. Allows tileSolidTop.
 * Platforms with topSlope (not halfBrick) also count. WorldGen.cs 52131. */
int tr_worldgen_solid_tile2(const tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/*
 * WorldGen.SolidOrSlopedTile(x, y). No catch. OOB or missing table: -1.
 * Allows slope and half-block. Rejects actuated and solid-top.
 */
int tr_worldgen_solid_or_sloped_tile(const tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y);

/* WorldGen.TileEmpty. 1 if inactive or actuated. OOB is empty. */
int tr_worldgen_tile_empty(const tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.SolidTileAllowBottomSlope. Catch as 0. */
int tr_worldgen_solid_tile_allow_bottom_slope(const tr_worldgen_sim_t *sim,
                                              int32_t x, int32_t y);

/* Tile.UseBlockColors. Color packs to 5 bits. Default cache clears paint. */
void tr_worldgen_use_block_colors(tr_world_t *w, size_t id,
                                  tr_tile_color_cache_t color);

#endif
