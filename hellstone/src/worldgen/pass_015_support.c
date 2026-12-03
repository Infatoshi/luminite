#include "terraria/worldgen_pass_015_support.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_buried_chest.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

/* Tick incremental digest. Strong definition is tick_worldgen.c. */
__attribute__((weak))
void tr_tick_dirty_xy(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
}

/*
 * WorldGen.KillTile / SquareTileFrame / TileFrame / Liquid.AddWater
 * specialization reachable while WorldGen.gen is true under empty mods.
 * Pass 22 cleanup reuses KillTile on type 59 and type 70 with the default
 * fail/effectOnly/noItem vector. Type 70 fail-convert still writes type 59.
 * Runtime-only, modded, frame-important CheckX, TE, projectile, and wiring
 * branches return TR_WG_ERR_UNIMPLEMENTED.
 *
 * Main.tileStone / TileID.Sets.Ore queries stay local. This object must
 * compile without other worldgen translation units.
 */

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_GRASS = 2,
    TR_TILE_CLAY = 40,
    TR_TILE_SAND = 53,
    TR_TILE_MUD = 59,
    TR_TILE_POOP = 546,
    TR_TILE_ID_COUNT = 693,
    TR_LIQUID_BUFFER_SPILL_MAX = 49998
};

#define TR_STATE_TILE_COLOR_MASK         UINT32_C(0x000000f8)
#define TR_STATE_FRAME_NUMBER_SHIFT      13
#define TR_STATE_FRAME_NUMBER_MASK       UINT32_C(0x00006000)
#define TR_STATE_HALF_BLOCK              UINT32_C(0x01000000)
#define TR_STATE_SLOPE_MASK              UINT32_C(0x0e000000)

/* Main.tileBrick count=191 */
static const uint8_t k_tile_brick[693] = {
	0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1,
	0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0,
	0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1,
	1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
	0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1,
	0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1,
	0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1,
	0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1,
	0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};

/* Main.tileMergeDirt count=120 */
static const uint8_t k_tile_merge_dirt[693] = {
	0, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0,
	0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
	0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1,
	1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
	0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1,
	1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0,
	0, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1,
	0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0,
};

/* Main.tileSolid count=270 */
static const uint8_t k_tile_solid[693] = {
	1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1,
	0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
	1, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0,
	0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1,
	1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0,
	0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1,
	1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	1, 1, 0, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1,
	1, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1,
	1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1,
	1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1,
	0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1,
	0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};

/* Main.tileSolidTop count=78 */
static const uint8_t k_tile_solid_top[693] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
	0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 1,
	0, 1, 1, 1, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* Main.tileFrameImportant count=369 */
static const uint8_t k_tile_frame_important[693] = {
	0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
	1, 0, 1, 1, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
	0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	1, 1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1,
	1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0,
	0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1,
	1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
	0, 0, 1, 0, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
	0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1,
	1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 0,
	0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0,
	0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1,
	1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0,
	1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0,
	0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0,
	0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
	1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0,
	0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* Main.tileMoss count=11 */
static const uint8_t k_tile_moss[693] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* WorldGen statics used by TileFrame merge overlay. Per-call scratch (reset
 * by tr_worldgen_pass_015_reset_process_state), per thread. */
static _Thread_local bool g_merge_up;
static _Thread_local bool g_merge_down;
static _Thread_local bool g_merge_left;
static _Thread_local bool g_merge_right;
static _Thread_local int32_t g_tile_reframe_count;
static _Thread_local bool g_no_liquid_check;

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int skip_framing(const tr_worldgen_sim_t *sim)
{
    if (sim->generating_world)
        return sim->skip_framing_during_gen ? 1 : 0;
    return 0;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}


static int in_tbl(const uint8_t *t, int32_t type)
{
    if (type < 0 || type >= TR_TILE_ID_COUNT)
        return 0;
    return t[type] != 0;
}

/* Oracle Main.tileStone {63,64,65,66,67,68,130,131,566}. */
static int is_tile_stone(int32_t type)
{
    switch (type) {
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
    case 130:
    case 131:
    case 566:
        return 1;
    default:
        return 0;
    }
}

/* Oracle TileID.Sets.Ore. */
static int is_tile_ore(int32_t type)
{
    switch (type) {
    case 6:
    case 7:
    case 8:
    case 9:
    case 22:
    case 37:
    case 58:
    case 107:
    case 108:
    case 111:
    case 166:
    case 167:
    case 168:
    case 169:
    case 204:
    case 211:
    case 221:
    case 222:
    case 223:
        return 1;
    default:
        return 0;
    }
}

static int is_dirt_set(int32_t type)
{
    return type == 0 || type == 668;
}

static int is_mud(int32_t type)
{
    return type == 59;
}

static int is_snow(int32_t type)
{
    return type == 147;
}

static int is_ice(int32_t type)
{
    return type == 161 || type == 163 || type == 164 || type == 200;
}

static int is_grass(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492 || type == 633;
}

static int is_grass_special(int32_t type)
{
    return type == 70 || type == 60 || type == 661 || type == 662;
}

static int is_conversion_grass(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492;
}

static int is_merges_dirt_special(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492;
}

static int is_tile_brick(int32_t type)
{
    return in_tbl(k_tile_brick, type);
}

static int is_tile_merge_dirt(int32_t type)
{
    return in_tbl(k_tile_merge_dirt, type);
}

static int is_checks_for_merge(int32_t type)
{
    switch (type) {
    case 0:
    case 668:
    case 2:
    case 661:
    case 60:
    case 70:
    case 199:
    case 662:
    case 109:
    case 477:
    case 492:
    case 633:
    case 57:
    case 58:
    case 75:
    case 76:
    case 684:
    case 147:
    case 161:
    case 164:
    case 163:
    case 200:
    case 162:
    case 189:
    case 196:
    case 460:
    case 224:
    case 191:
    case 383:
    case 211:
    case 225:
    case 59:
    case 226:
    case 396:
    case 397:
    case 398:
    case 399:
    case 402:
    case 400:
    case 401:
    case 403:
    case 404:
    case 234:
    case 112:
    case 407:
        return 1;
    default:
        return 0;
    }
}

static int is_vine(int32_t type)
{
    return type == 52 || type == 382 || type == 62 || type == 115
        || type == 205 || type == 528 || type == 636 || type == 638;
}

static int is_falling(int32_t type)
{
    switch (type) {
    case 53:
    case 234:
    case 112:
    case 116:
    case 224:
    case 123:
    case 330:
    case 331:
    case 332:
    case 333:
    case 495:
        return 1;
    default:
        return 0;
    }
}

static int is_tree_trunk(int32_t type)
{
    switch (type) {
    case 5:
    case 72:
    case 583:
    case 584:
    case 585:
    case 586:
    case 587:
    case 588:
    case 589:
    case 596:
    case 616:
    case 634:
        return 1;
    default:
        return 0;
    }
}

static int is_prevents_removal(int32_t type)
{
    switch (type) {
    case 5:
    case 323:
    case 72:
    case 488:
    case 26:
    case 583:
    case 584:
    case 585:
    case 586:
    case 587:
    case 588:
    case 589:
    case 596:
    case 616:
    case 470:
    case 475:
    case 634:
        return 1;
    default:
        return 0;
    }
}

static int is_container(int32_t type)
{
    return type == 21 || type == 467 || type == 88 || type == 470
        || type == 475 || type == 441 || type == 468;
}

static int is_basic_chest_or_dresser(int32_t type)
{
    return type == 21 || type == 467 || type == 88;
}

/* Chest.cs 598-619 Chest.DestroyChest during worldgen: returns 1 if no chest
 * exists at (cx, cy) or the slot is empty (clearing it), 0 if it holds items. */
static int destroy_chest_gen(tr_worldgen_sim_t *sim, int32_t cx, int32_t cy)
{
    int32_t ci;
    int32_t it;

    if (sim->chests == NULL)
        return 1;
    for (ci = 0; ci < TR_WG_CHEST_CAP; ci++) {
        tr_worldgen_chest_slot_t *ch = &sim->chests->chests[ci];

        if (!ch->occupied || ch->x != cx || ch->y != cy)
            continue;
        for (it = 0; it < TR_WG_CHEST_ITEMS; it++) {
            if (ch->item[it].type > 0 && ch->item[it].stack > 0)
                return 0;
        }
        memset(ch, 0, sizeof(*ch));
        ch->occupied = 0;
        return 1;
    }
    return 1;
}

static int is_boulder(int32_t type)
{
    return type == 138 || type == 484 || type == 664 || type == 665;
}

static int is_blocks_water_draw(int32_t type)
{
    return type == 54 || type == 541 || type == 328 || type == 470
        || type == 459;
}

static int is_locked_door_tile(const tr_world_t *w, size_t id)
{
    int16_t fy;
    int16_t fx;

    if (w->tile_type[id] != 10u)
        return 0;
    fy = w->state[id].frame_y;
    fx = w->state[id].frame_x;
    return fy >= 594 && fy <= 646 && fx < 54;
}

static int is_kill_special_unimp(int32_t type)
{
    if (type == 484 || type == 138 || type == 165 || type == 664 || type == 665)
        return 0;
    switch (type) {
    case 334:
    case 419:
    case 423:
        return 1;
    default:
        return is_basic_chest_or_dresser(type);
    }
}

static int tile_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0)
        return 0;
    if (sim->tile_solid != NULL && sim->tile_solid_len > 0) {
        if (type >= sim->tile_solid_len)
            return -1;
        return sim->tile_solid[type] != 0;
    }
    return in_tbl(k_tile_solid, type);
}

static int tile_solid_top(const tr_worldgen_sim_t *sim, int32_t type)
{
    /* Liquid.AddWater / KillTile read Main.tileSolidTop, not a snapshot. */
    if (type < 0)
        return 0;
    if (sim != NULL && sim->tile_solid_top != NULL && sim->tile_solid_top_len > 0) {
        if (type >= sim->tile_solid_top_len)
            return -1;
        return sim->tile_solid_top[type] != 0;
    }
    return in_tbl(k_tile_solid_top, type);
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int actuated_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATED) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && !actuated_at(w, id);
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK) >> 25);
}

static int half_brick_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int invisible_block_at(const tr_world_t *w, size_t id)
{
    return (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
}

static void clear_block_paint_and_coating(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_TILE_COLOR_MASK;
    w->visibility[id] = (uint8_t)(w->visibility[id]
        & (uint8_t)~(TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE));
}

static void var3(int32_t n, int32_t *rx, int32_t *ry, int32_t x0, int32_t y0,
                 int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (n == 0) {
        *rx = x0;
        *ry = y0;
    } else if (n == 1) {
        *rx = x1;
        *ry = y1;
    } else {
        *rx = x2;
        *ry = y2;
    }
}

static void merge_lookfor_dirt(int32_t my_type, int32_t *v)
{
    if (*v > -1 && is_dirt_set(*v))
        *v = my_type;
}

typedef enum tr_brick_merge_exclude {
    TR_BRICK_EXCLUDE_NONE = 0,
    TR_BRICK_EXCLUDE_ICE,
    TR_BRICK_EXCLUDE_SNOW,
    TR_BRICK_EXCLUDE_ICES_SNOW,
    TR_BRICK_EXCLUDE_MUD,
    TR_BRICK_EXCLUDE_ASH
} tr_brick_merge_exclude_t;

static int is_ash(int32_t type)
{
    return type == 57;
}

static int brick_exclude_matches(tr_brick_merge_exclude_t exclude, int32_t type)
{
    switch (exclude) {
    case TR_BRICK_EXCLUDE_NONE:
        return 0;
    case TR_BRICK_EXCLUDE_ICE:
        return is_ice(type);
    case TR_BRICK_EXCLUDE_SNOW:
        return is_snow(type);
    case TR_BRICK_EXCLUDE_ICES_SNOW:
        return is_ice(type) || is_snow(type);
    case TR_BRICK_EXCLUDE_MUD:
        return is_mud(type);
    case TR_BRICK_EXCLUDE_ASH:
        return is_ash(type);
    default:
        return 0;
    }
}

/* TileMergeAttempt(myType, tileBrick, exclude): brick neighbors stay when
 * exclude matches. Grass-special keeps Mud; ash-grass keeps Ash. */
static void merge_lookfor_brick_exclude(int32_t my_type, int32_t *v,
                                        tr_brick_merge_exclude_t exclude)
{
    if (*v > -1 && is_tile_brick(*v) && !brick_exclude_matches(exclude, *v))
        *v = my_type;
}

static void merge_eight_dirt(int32_t my_type, int32_t *up, int32_t *down,
                             int32_t *left, int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    merge_lookfor_dirt(my_type, up);
    merge_lookfor_dirt(my_type, down);
    merge_lookfor_dirt(my_type, left);
    merge_lookfor_dirt(my_type, right);
    merge_lookfor_dirt(my_type, up_left);
    merge_lookfor_dirt(my_type, up_right);
    merge_lookfor_dirt(my_type, down_left);
    merge_lookfor_dirt(my_type, down_right);
}

static void merge_eight_brick_exclude(int32_t my_type,
                                      tr_brick_merge_exclude_t exclude,
                                      int32_t *up, int32_t *down, int32_t *left,
                                      int32_t *right, int32_t *up_left,
                                      int32_t *up_right, int32_t *down_left,
                                      int32_t *down_right)
{
    merge_lookfor_brick_exclude(my_type, up, exclude);
    merge_lookfor_brick_exclude(my_type, down, exclude);
    merge_lookfor_brick_exclude(my_type, left, exclude);
    merge_lookfor_brick_exclude(my_type, right, exclude);
    merge_lookfor_brick_exclude(my_type, up_left, exclude);
    merge_lookfor_brick_exclude(my_type, up_right, exclude);
    merge_lookfor_brick_exclude(my_type, down_left, exclude);
    merge_lookfor_brick_exclude(my_type, down_right, exclude);
}

static void merge_eight_brick(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_eight_brick_exclude(my_type, TR_BRICK_EXCLUDE_NONE, up, down, left,
                              right, up_left, up_right, down_left, down_right);
}

/* WorldGen.TileFrame brick merge switch after Dirt attempt. */
static void merge_brick_for_frame(int32_t num, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    if (num == 147) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ICE, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 161 || num == 163 || num == 164 || num == 200) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_SNOW, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 162) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ICES_SNOW, up, down,
                                  left, right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (!is_tile_brick(num))
        return;
    if (num == 60 || num == 70 || num == 661 || num == 662) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_MUD, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    if (num == 633) {
        merge_eight_brick_exclude(num, TR_BRICK_EXCLUDE_ASH, up, down, left,
                                  right, up_left, up_right, down_left,
                                  down_right);
        return;
    }
    merge_eight_brick(num, up, down, left, right, up_left, up_right, down_left,
                      down_right);
}

static void merge_weird_nonsolid(const tr_worldgen_sim_t *sim, int32_t my_type,
                                 int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tile_solid(sim, *v);
    if (solid < 0)
        return;
    if (!solid)
        *v = -1;
}

static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my_type,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(sim, my_type, up);
    merge_weird_nonsolid(sim, my_type, down);
    merge_weird_nonsolid(sim, my_type, left);
    merge_weird_nonsolid(sim, my_type, right);
    merge_weird_nonsolid(sim, my_type, up_left);
    merge_weird_nonsolid(sim, my_type, up_right);
    merge_weird_nonsolid(sim, my_type, down_left);
    merge_weird_nonsolid(sim, my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}


static int neighbor_id(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_world(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id)) {
        *out = -1;
        return TR_WG15_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (is_tile_stone(type))
        type = TR_TILE_STONE;
    *out = type;
    return TR_WG15_OK;
}

static void merge_lookfor(int32_t my_type, int32_t lookfor, int32_t *v)
{
    if (*v == lookfor)
        *v = my_type;
}

enum {
    MERGE_PRED_MUD = 1,
    MERGE_PRED_GRASS_SPECIAL = 2,
    MERGE_PRED_DIRT_SET = 3,
    MERGE_PRED_TILE_ORE = 4,
    MERGE_PRED_CONVERSION_GRASS = 5
};

static int merge_pred_match(int pred, int32_t type)
{
    switch (pred) {
    case MERGE_PRED_MUD:
        return is_mud(type);
    case MERGE_PRED_GRASS_SPECIAL:
        return is_grass_special(type);
    case MERGE_PRED_DIRT_SET:
        return is_dirt_set(type);
    case MERGE_PRED_TILE_ORE:
        return is_tile_ore(type);
    case MERGE_PRED_CONVERSION_GRASS:
        return is_conversion_grass(type);
    default:
        return 0;
    }
}

static void merge_lookfor_set(int32_t my_type, int pred, int32_t *v)
{
    if (*v > -1 && merge_pred_match(pred, *v))
        *v = my_type;
}

static void merge_eight_pred(int32_t my_type, int pred,
                             int32_t *up, int32_t *down, int32_t *left,
                             int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    merge_lookfor_set(my_type, pred, up);
    merge_lookfor_set(my_type, pred, down);
    merge_lookfor_set(my_type, pred, left);
    merge_lookfor_set(my_type, pred, right);
    merge_lookfor_set(my_type, pred, up_left);
    merge_lookfor_set(my_type, pred, up_right);
    merge_lookfor_set(my_type, pred, down_left);
    merge_lookfor_set(my_type, pred, down_right);
}

static void merge_eight_val(int32_t my_type, int32_t lookfor, int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor(my_type, lookfor, up);
    merge_lookfor(my_type, lookfor, down);
    merge_lookfor(my_type, lookfor, left);
    merge_lookfor(my_type, lookfor, right);
    merge_lookfor(my_type, lookfor, up_left);
    merge_lookfor(my_type, lookfor, up_right);
    merge_lookfor(my_type, lookfor, down_left);
    merge_lookfor(my_type, lookfor, down_right);
}

static void grass_special_frames(int32_t i, int32_t j, int32_t num, int32_t n,
                               int32_t num32, int32_t up, int32_t down,
                               int32_t left, int32_t right, int32_t up_left,
                               int32_t up_right, int32_t down_left,
                               int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up != num && up != num32 && (down == num || down == num32)) {
        if (left == num32 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
        }
        else if (left == num && right == num32) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
        }
    }
    else if (down != num && down != num32 && (up == num || up == num32)) {
        if (left == num32 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
        }
        else if (left == num && right == num32) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
        }
    }
    else if (left != num && left != num32 && (right == num || right == num32)) {
        if (up == num32 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
        }
        else if (down == num && up == num32) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
        }
    }
    else if (right != num && right != num32 && (left == num || left == num32)) {
        if (up == num32 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
        }
        else if (down == num && right == up) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
        }
    }
    else if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num && down_left != num && down_right != num) {
            if (down_right == num32) {
                var3(n, rx, ry, 108, 324, 126, 324, 144, 324);
            }
            else if (up_right == num32) {
                var3(n, rx, ry, 108, 342, 126, 342, 144, 342);
            }
            else if (down_left == num32) {
                var3(n, rx, ry, 108, 360, 126, 360, 144, 360);
            }
            else if (up_left == num32) {
                var3(n, rx, ry, 108, 378, 126, 378, 144, 378);
            }
            else {
                var3(n, rx, ry, 144, 234, 198, 234, 252, 234);
            }
        }
        else if (up_left != num && down_right != num) {
            var3(n, rx, ry, 36, 306, 54, 306, 72, 306);
        }
        else if (up_right != num && down_left != num) {
            var3(n, rx, ry, 90, 306, 108, 306, 126, 306);
        }
        else if (up_left != num && up_right == num && down_left == num && down_right == num) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_left == num && up_right != num && down_left == num && down_right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
        else if (up_left == num && up_right == num && down_left != num && down_right == num) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (up_left == num && up_right == num && down_left == num && down_right != num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }
    else if (up == num && down == num32 && left == num && right == num && up_left == -1 && up_right == -1) {
        var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
    }
    else if (up == num32 && down == num && left == num && right == num && down_left == -1 && down_right == -1) {
        var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
    }
    else if (up == num && down == num && left == num32 && right == num && up_right == -1 && down_right == -1) {
        var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
    }
    else if (up == num && down == num && left == num && right == num32 && up_left == -1 && down_left == -1) {
        var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
    }
    else if (up == num && down == num32 && left == num && right == num) {
        if (up_right != -1) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_left != -1) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
    }
    else if (up == num32 && down == num && left == num && right == num) {
        if (down_right != -1) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_left != -1) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }
    else if (up == num && down == num && left == num && right == num32) {
        if (up_left != -1) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_left != -1) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
    }
    else if (up == num && down == num && left == num32 && right == num) {
        if (up_right != -1) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
        else if (down_right != -1) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
    }
    else if ((up == num32 && down == num && left == num && right == num) || (up == num && down == num32 && left == num && right == num) || (up == num && down == num && left == num32 && right == num) || (up == num && down == num && left == num && right == num32)) {
        var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    }

    if ((up == num || up == num32) && (down == num || down == num32) && (left == num || left == num32) && (right == num || right == num32)) {
        if (up_left != num && up_left != num32 && (up_right == num || up_right == num32) && (down_left == num || down_left == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
        }
        else if (up_right != num && up_right != num32 && (up_left == num || up_left == num32) && (down_left == num || down_left == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
        }
        else if (down_left != num && down_left != num32 && (up_left == num || up_left == num32) && (up_right == num || up_right == num32) && (down_right == num || down_right == num32)) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
        }
        else if (down_right != num && down_right != num32 && (up_left == num || up_left == num32) && (down_left == num || down_left == num32) && (up_right == num || up_right == num32)) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
        }
    }

    if (up != num32 && up != num && down == num && left != num32 && left != num && right == num && down_right != num32 && down_right != num) {
        var3(n, rx, ry, 90, 270, 108, 270, 126, 270);
    }
    else if (up != num32 && up != num && down == num && left == num && right != num32 && right != num && down_left != num32 && down_left != num) {
        var3(n, rx, ry, 144, 270, 162, 270, 180, 270);
    }
    else if (down != num32 && down != num && up == num && left != num32 && left != num && right == num && up_right != num32 && up_right != num) {
        var3(n, rx, ry, 90, 288, 108, 288, 126, 288);
    }
    else if (down != num32 && down != num && up == num && left == num && right != num32 && right != num && up_left != num32 && up_left != num) {
        var3(n, rx, ry, 144, 288, 162, 288, 180, 288);
    }
    else if (up != num && up != num32 && down == num && left == num && right == num && down_left != num && down_left != num32 && down_right != num && down_right != num32) {
        var3(n, rx, ry, 144, 216, 198, 216, 252, 216);
    }
    else if (down != num && down != num32 && up == num && left == num && right == num && up_left != num && up_left != num32 && up_right != num && up_right != num32) {
        var3(n, rx, ry, 144, 252, 198, 252, 252, 252);
    }
    else if (left != num && left != num32 && down == num && up == num && right == num && up_right != num && up_right != num32 && down_right != num && down_right != num32) {
        var3(n, rx, ry, 126, 234, 180, 234, 234, 234);
    }
    else if (right != num && right != num32 && down == num && up == num && left == num && up_left != num && up_left != num32 && down_left != num && down_left != num32) {
        var3(n, rx, ry, 162, 234, 216, 234, 270, 234);
    }
    else if (up != num32 && up != num && (down == num32 || down == num) && left == num32 && right == num32) {
        var3(n, rx, ry, 36, 270, 54, 270, 72, 270);
    }
    else if (down != num32 && down != num && (up == num32 || up == num) && left == num32 && right == num32) {
        var3(n, rx, ry, 36, 288, 54, 288, 72, 288);
    }
    else if (left != num32 && left != num && (right == num32 || right == num) && up == num32 && down == num32) {
        var3(n, rx, ry, 0, 270, 0, 288, 0, 306);
    }
    else if (right != num32 && right != num && (left == num32 || left == num) && up == num32 && down == num32) {
        var3(n, rx, ry, 18, 270, 18, 288, 18, 306);
    }
    else if (up == num && down == num32 && left == num32 && right == num32) {
        var3(n, rx, ry, 198, 288, 216, 288, 234, 288);
    }
    else if (up == num32 && down == num && left == num32 && right == num32) {
        var3(n, rx, ry, 198, 270, 216, 270, 234, 270);
    }
    else if (up == num32 && down == num32 && left == num && right == num32) {
        var3(n, rx, ry, 198, 306, 216, 306, 234, 306);
    }
    else if (up == num32 && down == num32 && left == num32 && right == num) {
        var3(n, rx, ry, 144, 306, 162, 306, 180, 306);
    }

    if (up != num && up != num32 && down == num && left == num && right == num) {
        if ((down_left == num32 || down_left == num) && down_right != num32 && down_right != num) {
            var3(n, rx, ry, 0, 324, 18, 324, 36, 324);
        }
        else if ((down_right == num32 || down_right == num) && down_left != num32 && down_left != num) {
            var3(n, rx, ry, 54, 324, 72, 324, 90, 324);
        }
    }
    else if (down != num && down != num32 && up == num && left == num && right == num) {
        if ((up_left == num32 || up_left == num) && up_right != num32 && up_right != num) {
            var3(n, rx, ry, 0, 342, 18, 342, 36, 342);
        }
        else if ((up_right == num32 || up_right == num) && up_left != num32 && up_left != num) {
            var3(n, rx, ry, 54, 342, 72, 342, 90, 342);
        }
    }
    else if (left != num && left != num32 && up == num && down == num && right == num) {
        if ((up_right == num32 || up_right == num) && down_right != num32 && down_right != num) {
            var3(n, rx, ry, 54, 360, 72, 360, 90, 360);
        }
        else if ((down_right == num32 || down_right == num) && up_right != num32 && up_right != num) {
            var3(n, rx, ry, 0, 360, 18, 360, 36, 360);
        }
    }
    else if (right != num && right != num32 && up == num && down == num && left == num) {
        if ((up_left == num32 || up_left == num) && down_left != num32 && down_left != num) {
            var3(n, rx, ry, 0, 378, 18, 378, 36, 378);
        }
        else if ((down_left == num32 || down_left == num) && up_left != num32 && up_left != num) {
            var3(n, rx, ry, 54, 378, 72, 378, 90, 378);
        }
    }

    if ((up == num || up == num32) && (down == num || down == num32) && (left == num || left == num32) && (right == num || right == num32) && up_left != -1 && up_right != -1 && down_left != -1 && down_right != -1) {
        if ((i + j) % 2 == 1) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
        }
        else {
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
        }
    }
}

static int add_buffer(tr_worldgen_sim_t *sim, int32_t x, int32_t y, size_t id)
{
    tr_world_t *w = sim->world;

    if (sim->num_liquid_buffer < 0)
        return TR_WG_ERR_RANGE;
    if (sim->num_liquid_buffer < TR_LIQUID_BUFFER_SPILL_MAX
        && (w->liquid[id].flags & TR_LIQUID_CHECKING) == 0) {
        if (sim->liquid_buffer == NULL)
            return TR_WG_ERR_INVAL;
        if (sim->num_liquid_buffer >= sim->liquid_buffer_cap)
            return TR_WG_ERR_OVERFLOW;
        w->liquid[id].flags |= TR_LIQUID_CHECKING;
        tr_tick_dirty_xy(x, y);
        sim->liquid_buffer[sim->num_liquid_buffer].x = x;
        sim->liquid_buffer[sim->num_liquid_buffer].y = y;
        sim->num_liquid_buffer++;
    }
    return TR_WG15_OK;
}

int tr_worldgen_add_water(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t type;
    int solid;
    int rc;
    tr_worldgen_liquid_t *q;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_world(w, x, y))
        return TR_WG15_CS_EXCEPTION;

    id = tr_tile_id(w, x, y);
    if ((w->liquid[id].flags & TR_LIQUID_CHECKING) != 0)
        return TR_WG15_OK;
    /* Liquid.cs 911: x >= Main.maxTilesX - 5 / y >= Main.maxTilesY - 5. */
    {
        int32_t mx = (sim->identity.max_tiles_x > 0) ? sim->identity.max_tiles_x
                                                     : w->width;
        int32_t my = (sim->identity.max_tiles_y > 0) ? sim->identity.max_tiles_y
                                                     : w->height;

        if (x >= mx - 5 || y >= my - 5 || x < 5 || y < 5)
            return TR_WG15_OK;
    }
    if (w->liquid[id].amount == 0)
        return TR_WG15_OK;

    type = (int32_t)w->tile_type[id];
    if (nactive_at(w, id) && type != TR_TILE_POOP) {
        int stop;

        solid = tile_solid(sim, type);
        if (solid < 0)
            return TR_WG15_CS_EXCEPTION;
        stop = tile_solid_top(sim, type);
        if (stop < 0)
            return TR_WG15_CS_EXCEPTION;
        if (solid && !stop)
            return TR_WG15_OK;
    }

    if (sim->liquid.num_liquid < 0)
        return TR_WG_ERR_RANGE;
    if (sim->liquid.num_liquid >= sim->liquid.cur_max_liquid - 1)
        return add_buffer(sim, x, y, id);

    if (sim->liquids == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->liquid.num_liquid >= sim->liquid_cap)
        return TR_WG_ERR_OVERFLOW;

    w->liquid[id].flags |= TR_LIQUID_CHECKING;
    w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & (uint8_t)~TR_LIQUID_SKIP);
    tr_tick_dirty_xy(x, y);
    q = &sim->liquids[sim->liquid.num_liquid];
    q->kill = 0;
    q->x = x;
    q->y = y;
    q->delay = 0;
    sim->liquid.num_liquid++;

    /* WorldGen.gen true: exact early return after enqueue. */
    if (!active_at(w, id) || sim->gen)
        return TR_WG15_OK;
    /* Liquid.cs 932-945. Lava/water death KillTile after enqueue. */
    {
        int lava = ((w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)1);
        int32_t t = (int32_t)w->tile_type[id];
        int death = 0;

        if (lava && (t == 82 || t == 83 || t == 84)) {
            /* TileObjectData StyleAlch: LavaDeath except 82 style 5 (see
             * liquid.c check_lava_death). */
            death = !(t == 82 && w->state[id].frame_x / 18 == 5);
        } else if (lava) {
            if (sim->tile_lava_death == NULL || t < 0
                || t >= sim->tile_lava_death_len)
                return TR_WG_ERR_UNIMPLEMENTED;
            death = sim->tile_lava_death[t] != 0;
        } else {
            if (sim->tile_water_death == NULL || t < 0
                || t >= sim->tile_water_death_len)
                return TR_WG_ERR_UNIMPLEMENTED;
            death = sim->tile_water_death[t] != 0;
        }
        if (death)
            return tr_worldgen_kill_tile(sim, x, y); /* full KillTile when !gen */
    }
    return TR_WG15_OK;
}

static void dirt_merge_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                              int32_t left, int32_t right, int32_t up_left,
                              int32_t up_right, int32_t down_left,
                              int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up != -1 && down != -1 && left != -1 && right != -1) {
        if (up == -2 && down == num && left == num && right == num) {
            var3(n, rx, ry, 144, 108, 162, 108, 180, 108);
            g_merge_up = true;
        } else if (up == num && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 90, 162, 90, 180, 90);
            g_merge_down = true;
        } else if (up == num && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 162, 126, 162, 144, 162, 162);
            g_merge_left = true;
        } else if (up == num && down == num && left == num && right == -2) {
            var3(n, rx, ry, 144, 126, 144, 144, 144, 162);
            g_merge_right = true;
        } else if (up == -2 && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
            g_merge_up = true;
            g_merge_left = true;
        } else if (up == -2 && down == num && left == num && right == -2) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
            g_merge_up = true;
            g_merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
            g_merge_down = true;
            g_merge_left = true;
        } else if (up == num && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
            g_merge_down = true;
            g_merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 180, 126, 180, 144, 180, 162);
            g_merge_left = true;
            g_merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 180, 162, 180, 180, 180);
            g_merge_up = true;
            g_merge_down = true;
        } else if (up == -2 && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 90, 198, 108, 198, 126);
            g_merge_up = true;
            g_merge_left = true;
            g_merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 144, 198, 162, 198, 180);
            g_merge_down = true;
            g_merge_left = true;
            g_merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 216, 144, 216, 162, 216, 180);
            g_merge_up = true;
            g_merge_down = true;
            g_merge_right = true;
        } else if (up == -2 && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 216, 90, 216, 108, 216, 126);
            g_merge_up = true;
            g_merge_down = true;
            g_merge_left = true;
        } else if (up == -2 && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
            g_merge_up = true;
            g_merge_down = true;
            g_merge_left = true;
            g_merge_right = true;
        } else if (up == num && down == num && left == num && right == num) {
            if (up_left == -2)
                var3(n, rx, ry, 18, 108, 18, 144, 18, 180);
            if (up_right == -2)
                var3(n, rx, ry, 0, 108, 0, 144, 0, 180);
            if (down_left == -2)
                var3(n, rx, ry, 18, 90, 18, 126, 18, 162);
            if (down_right == -2)
                var3(n, rx, ry, 0, 90, 0, 126, 0, 162);
        }
        return;
    }

    if (!is_grass(num) && !is_grass_special(num)) {
        if (up == -1 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 234, 0, 252, 0, 270, 0);
            g_merge_down = true;
        } else if (up == -2 && down == -1 && left == num && right == num) {
            var3(n, rx, ry, 234, 18, 252, 18, 270, 18);
            g_merge_up = true;
        } else if (up == num && down == num && left == -1 && right == -2) {
            var3(n, rx, ry, 234, 36, 252, 36, 270, 36);
            g_merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -1) {
            var3(n, rx, ry, 234, 54, 252, 54, 270, 54);
            g_merge_left = true;
        }
    }

    if (up != -1 && down != -1 && left == -1 && right == num) {

        if (up == -2 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
            g_merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
            g_merge_down = true;
        }
    } else if (up != -1 && down != -1 && left == num && right == -1) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
            g_merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
            g_merge_down = true;
        }
    } else if (up == -1 && down == num && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
            g_merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
            g_merge_right = true;
        }
    } else if (up == num && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
            g_merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
            g_merge_right = true;
        }
    } else if (up != -1 && down != -1 && left == -1 && right == -1) {
        if (up == -2 && down == -2) {
            var3(n, rx, ry, 108, 216, 108, 234, 108, 252);
            g_merge_up = true;
            g_merge_down = true;
        } else if (up == -2) {
            var3(n, rx, ry, 126, 144, 126, 162, 126, 180);
            g_merge_up = true;
        } else if (down == -2) {
            var3(n, rx, ry, 126, 90, 126, 108, 126, 126);
            g_merge_down = true;
        }
    } else if (up == -1 && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == -2) {
            var3(n, rx, ry, 162, 198, 180, 198, 198, 198);
            g_merge_left = true;
            g_merge_right = true;
        } else if (left == -2) {
            var3(n, rx, ry, 0, 252, 18, 252, 36, 252);
            g_merge_left = true;
        } else if (right == -2) {
            var3(n, rx, ry, 54, 252, 72, 252, 90, 252);
            g_merge_right = true;
        }
    } else if (up == -2 && down == -1 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 144, 108, 162, 108, 180);
        g_merge_up = true;
    } else if (up == -1 && down == -2 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 90, 108, 108, 108, 126);
        g_merge_down = true;
    } else if (up == -1 && down == -1 && left == -2 && right == -1) {
        var3(n, rx, ry, 0, 234, 18, 234, 36, 234);
        g_merge_left = true;
    } else if (up == -1 && down == -1 && left == -1 && right == -2) {
        var3(n, rx, ry, 54, 234, 72, 234, 90, 234);
        g_merge_right = true;
    }
}

static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                           int32_t left, int32_t right, int32_t up_left,
                           int32_t up_right, int32_t down_left,
                           int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num)
            var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
        else if (down_left != num && down_right != num)
            var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
        else if (up_left != num && down_left != num)
            var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
        else if (up_right != num && down_right != num)
            var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
        else
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    } else if (up != num && down == num && left == num && right == num) {
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    } else if (up == num && down != num && left == num && right == num) {
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    } else if (up == num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    } else if (up == num && down == num && left == num && right != num) {
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    } else if (up != num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    } else if (up != num && down == num && left == num && right != num) {
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    } else if (up == num && down != num && left != num && right == num) {
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    } else if (up == num && down != num && left == num && right != num) {
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    } else if (up == num && down == num && left != num && right != num) {
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    } else if (up != num && down != num && left == num && right == num) {
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    } else if (up != num && down == num && left != num && right != num) {
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    } else if (up == num && down != num && left != num && right != num) {
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    } else if (up != num && down != num && left != num && right == num) {
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    } else if (up != num && down != num && left == num && right != num) {
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    } else if (up != num && down != num && left != num && right != num) {
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
    }
}


static int tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame);

static int maybe_reframe_cardinals(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                   int16_t old_x, int16_t old_y, int16_t new_x,
                                   int16_t new_y)
{
    int rc;

    if (!((new_x != old_x && new_y != old_y && old_x >= 0 && old_y >= 0)))
        return TR_WG15_OK;
    g_tile_reframe_count++;
    if (g_tile_reframe_count < 25) {
        bool mu = g_merge_up;
        bool md = g_merge_down;
        bool ml = g_merge_left;
        bool mr = g_merge_right;

        rc = tile_frame(sim, i - 1, j, 0);
        if (rc < 0)
            return rc;
        rc = tile_frame(sim, i + 1, j, 0);
        if (rc < 0)
            return rc;
        rc = tile_frame(sim, i, j - 1, 0);
        if (rc < 0)
            return rc;
        rc = tile_frame(sim, i, j + 1, 0);
        if (rc < 0)
            return rc;
        g_merge_up = mu;
        g_merge_down = md;
        g_merge_left = ml;
        g_merge_right = mr;
    }
    g_tile_reframe_count--;
    return TR_WG15_OK;
}

static int frame_dirt_cardinal(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int32_t *slot, bool *merge_flag)
{
    int rc;

    if (*slot <= -1 || (!is_tile_merge_dirt(*slot) && !is_snow(*slot)))
        return TR_WG15_OK;
    rc = tile_frame(sim, x, y, 0);
    if (rc < 0)
        return rc;
    if (*merge_flag)
        *slot = TR_TILE_DIRT;
    return TR_WG15_OK;
}


static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_world(w, x, y))
        return 0;
    return slope_at(w, tr_tile_id(w, x, y));
}

static int half_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_world(w, x, y))
        return 0;
    return half_brick_at(w, tr_tile_id(w, x, y));
}

static int invis_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_world(w, x, y))
        return 0;
    return invisible_block_at(w, tr_tile_id(w, x, y));
}

static int is_moss(int32_t type)
{
    return in_tbl(k_tile_moss, type);
}

static int is_moss_brick(int32_t type)
{
    switch (type) {
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 535:
    case 537:
    case 540:
    case 626:
    case 628:
        return 1;
    default:
        return 0;
    }
}

static int merge_frametest(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t my, int32_t look, int32_t *up, int32_t *down,
                           int32_t *left, int32_t *right, int32_t *up_left,
                           int32_t *up_right, int32_t *down_left,
                           int32_t *down_right)
{
    int rc;

    if (*up == look) {
        rc = tile_frame(sim, i, j - 1, 0);
        if (rc < 0)
            return rc;
        if (g_merge_down)
            *up = my;
    }
    if (*down == look) {
        rc = tile_frame(sim, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (g_merge_up)
            *down = my;
    }
    if (*left == look) {
        rc = tile_frame(sim, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (g_merge_right)
            *left = my;
    }
    if (*right == look) {
        rc = tile_frame(sim, i + 1, j, 0);
        if (rc < 0)
            return rc;
        if (g_merge_left)
            *right = my;
    }
    if (*up_left == look)
        *up_left = my;
    if (*up_right == look)
        *up_right = my;
    if (*down_left == look)
        *down_left = my;
    if (*down_right == look)
        *down_right = my;
    return TR_WG15_OK;
}

static int tile_frame_inner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int reset_frame);

static int tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame)
{
    tr_world_t *w;
    int rc;

    if (sim != NULL && sim->world != NULL) {
        w = sim->world;
        if (i >= 0 && j >= 0 && i < w->width && j < w->height) {
            size_t id = tr_tile_id(w, i, j);

            if (active_at(w, id) && (int32_t)w->tile_type[id] == 187)
                return tr_worldgen_check_3x2(sim, i, j, 187);
        }
    }
    rc = tile_frame_inner(sim, i, j, reset_frame);
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG15_OK;
    return rc;
}

static int tile_frame_inner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int reset_frame)
{
    tr_world_t *w;
    size_t id;
    int rc;
    int32_t num;
    int32_t n;
    int32_t up_left = -1, up = -1, up_right = -1, left = -1, right = -1;
    int32_t down_left = -1, down = -1, down_right = -1;
    int32_t rx = -1, ry = -1;
    int16_t old_x, old_y;
    int flag = 0;
    int32_t sl;
    int center_invis;

    w = sim->world;
    if (!(i > 5 && j > 5 && i < w->width - 5 && j < w->height - 5))
        return TR_WG15_OK;
    id = tr_tile_id(w, i, j);
    if (skip_framing(sim)) {
        if (!in_tbl(k_tile_frame_important, (int32_t)w->tile_type[id]))
            return TR_WG15_OK;
        return TR_WG_ERR_UNIMPLEMENTED;
    }

    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        clear_block_paint_and_coating(w, id);
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }

    if (w->liquid[id].amount > 0 && !g_no_liquid_check) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG15_OK;
        if (rc < 0)
            return rc;
    }

    if (!active_at(w, id))
        return TR_WG15_OK;

    num = (int32_t)w->tile_type[id];
    if (is_tile_stone(num))
        num = TR_TILE_STONE;
    if (num == 668)
        num = 0;
    if (in_tbl(k_tile_frame_important, num)) {
        if (sim->destroy_object)
            return TR_WG15_OK;
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (num >= 255 && num <= 268)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (num == 49 || num == 80 || num == 385 || num == 446 || num == 447
        || num == 448)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (is_vine(num))
        return TR_WG_ERR_UNIMPLEMENTED;

    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;

    rc = neighbor_id(w, i, j - 1, &up);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i, j + 1, &down);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j, &left);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j, &right);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j - 1, &up_left);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j - 1, &up_right);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j + 1, &down_left);
    if (rc != TR_WG15_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j + 1, &down_right);
    if (rc != TR_WG15_OK)
        return rc;

    sl = slope_xy(w, i - 1, j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, i + 1, j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, j - 1);
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, j + 1);
    if (sl == 1 || sl == 2)
        down = -1;

    sl = slope_at(w, id);
    if (sl == 2) {
        up = -1;
        left = -1;
    }
    if (sl == 1) {
        up = -1;
        right = -1;
    }
    if (sl == 4) {
        down = -1;
        left = -1;
    }
    if (sl == 3) {
        down = -1;
        right = -1;
    }

    if (half_xy(w, i, j - 1) && up > -1)
        up = num;
    if (half_xy(w, i - 1, j) && left > -1) {
        if (half_brick_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i - 1, j)] != num)
            left = -1;
    }
    if (half_xy(w, i + 1, j) && right > -1) {
        if (half_brick_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i + 1, j)] != num)
            right = -1;
    }
    if (half_brick_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, j + 1))
        down = -1;

    merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                     &down_left, &down_right);
    merge_brick_for_frame(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);

    {
        int solid = tile_solid(sim, num);

        if (solid < 0)
            return TR_WG_CS_EXCEPTION;
        (void)solid;
    }

    g_merge_up = false;
    g_merge_down = false;
    g_merge_left = false;
    g_merge_right = false;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, 0);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }

    if (is_dirt_set(num)) {
        rc = frame_dirt_cardinal(sim, i, j - 1, &up, &g_merge_down);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, i, j + 1, &down, &g_merge_up);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, i - 1, j, &left, &g_merge_right);
        if (rc < 0)
            return rc;
        rc = frame_dirt_cardinal(sim, i + 1, j, &right, &g_merge_left);
        if (rc < 0)
            return rc;
        if (up_left > -1 && (is_tile_merge_dirt(up_left)
                             || is_merges_dirt_special(up_left)))
            up_left = num;
        if (up_right > -1 && (is_tile_merge_dirt(up_right)
                              || is_merges_dirt_special(up_right)))
            up_right = num;
        if (down_left > -1 && (is_tile_merge_dirt(down_left)
                               || is_merges_dirt_special(down_left)))
            down_left = num;
        if (down_right > -1 && (is_tile_merge_dirt(down_right)
                                || is_merges_dirt_special(down_right)))
            down_right = num;
        if (up > -1 && is_merges_dirt_special(up))
            up = num;
        if (down > -1 && is_merges_dirt_special(down))
            down = num;
        if (left > -1 && is_merges_dirt_special(left))
            left = num;
        if (right > -1 && is_merges_dirt_special(right))
            right = num;
        merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
        merge_eight_pred(-2, MERGE_PRED_MUD, &up, &down, &left, &right, &up_left,
                         &up_right, &down_left, &down_right);
        merge_eight_val(0, 191, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
    } else if (num == TR_TILE_SAND) {
        rc = merge_frametest(sim, i, j, num, 397, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, i, j, num, 396, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (num == TR_TILE_STONE) {
        if ((double)j > sim->main_rock_layer) {
            rc = merge_frametest(sim, i, j, num, TR_TILE_MUD, &up, &down, &left,
                                 &right, &up_left, &up_right, &down_left,
                                 &down_right);
            if (rc < 0)
                return rc;
        }
        rc = merge_frametest(sim, i, j, num, 57, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
    } else if (is_mud(num)) {
        /* case 59: stone/-2, GrassSpecial, JungleSpecial frametest, then
         * Dirt frametest above rock or 4-neighbor Dirt merge at/below rock. */
        if ((double)j > sim->main_rock_layer)
            merge_eight_val(-2, TR_TILE_STONE, &up, &down, &left, &right,
                            &up_left, &up_right, &down_left, &down_right);
        merge_eight_pred(num, MERGE_PRED_GRASS_SPECIAL, &up, &down, &left, &right,
                         &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, i, j, num, 226, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, i, j, num, 225, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, i, j, num, 211, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        if (rc < 0)
            return rc;
        if ((double)j < sim->main_rock_layer) {
            rc = merge_frametest(sim, i, j, num, 0, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
            rc = merge_frametest(sim, i, j, num, 668, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
        } else {
            /* TileMergeAttempt(num, Dirt, ref up, down, left, right) — cardinals
             * only. Corners stay distinct so generic 108/126/144,18 can fire. */
            merge_lookfor_dirt(num, &up);
            merge_lookfor_dirt(num, &down);
            merge_lookfor_dirt(num, &left);
            merge_lookfor_dirt(num, &right);
        }
    } else if (num == 56 || num == 57) {
        /* WorldGen.TileFrame 56 obsidian / 57 ash. WorldGen.cs 61743-61766.
         * 56 uses tileMergeDirt[-2, Dirt] in the block below. 57 is the
         * HellSpecial / stone / ash-grass merge. */
        if (num == 57) {
            /* WorldGen.TileFrame case 57 ash. WorldGen.cs 61762-61766. */
            merge_eight_val(-2, 1, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
            merge_eight_val(num, 633, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
            rc = merge_frametest(sim, i, j, num, 58, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
            rc = merge_frametest(sim, i, j, num, 75, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
            rc = merge_frametest(sim, i, j, num, 76, &up, &down, &left, &right,
                                 &up_left, &up_right, &down_left, &down_right);
            if (rc < 0)
                return rc;
        }
    }

    if (is_tile_merge_dirt(num))
        merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);

    if (is_conversion_grass(num))
        merge_eight_pred(num, MERGE_PRED_TILE_ORE, &up, &down, &left, &right,
                         &up_left, &up_right, &down_left, &down_right);
    else if (is_tile_ore(num))
        merge_eight_pred(num, MERGE_PRED_CONVERSION_GRASS, &up, &down, &left,
                         &right, &up_left, &up_right, &down_left, &down_right);

    center_invis = invisible_block_at(w, id);
    if (up > -1 && invis_xy(w, i, j - 1) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, j + 1) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, i - 1, j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, i + 1, j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, i - 1, j - 1) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, i + 1, j - 1) != center_invis)
        up_right = -1;
    if (down_left > -1 && invis_xy(w, i - 1, j + 1) != center_invis)
        down_left = -1;
    if (down_right > -1 && invis_xy(w, i + 1, j + 1) != center_invis)
        down_right = -1;

    if (is_grass(num) || is_grass_special(num) || is_moss(num)
        || is_moss_brick(num)) {
        int32_t num32 = 0;

        flag = 1;
        merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                          &up_right, &down_left, &down_right);
        if (num == 633)
            num32 = 57;
        if (is_grass_special(num))
            num32 = 59;
        else if (is_moss(num))
            num32 = 1;
        else if (is_moss_brick(num))
            num32 = 38;
        else if (num == 2 || num == 477)
            merge_eight_val(num32, 23, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        else if (num == 23)
            merge_eight_val(num32, 2, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        grass_special_frames(i, j, num, n, num32, up, down, left, right,
                             up_left, up_right, down_left, down_right, &rx,
                             &ry);
        if (num32 >= 0 && is_dirt_set(num32))
            merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        else if (num32 >= 0 && is_mud(num32))
            merge_eight_pred(-2, MERGE_PRED_MUD, &up, &down, &left, &right,
                             &up_left, &up_right, &down_left, &down_right);
        else
            merge_eight_val(-2, num32, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
    }

    if (rx < 0 && ry < 0
        && (is_tile_merge_dirt(num) || is_checks_for_merge(num))) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        drop_non_num(num, &up);
        drop_non_num(num, &down);
        drop_non_num(num, &left);
        drop_non_num(num, &right);
        dirt_merge_frames(num, n, up, down, left, right, up_left, up_right,
                          down_left, down_right, &rx, &ry);
    }

    if (rx < 0 || ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        if (is_grass(num) || is_grass_special(num) || is_moss(num)
            || is_moss_brick(num))
            merge_eight_val(num, -2, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        generic_frames(num, n, up, down, left, right, up_left, up_right,
                       down_left, down_right, &rx, &ry);
    }

    if (rx <= -1 || ry <= -1) {
        if (n <= 0) {
            rx = 18;
            ry = 18;
        } else if (n == 1) {
            rx = 36;
            ry = 18;
        }
        if (n >= 2) {
            rx = 54;
            ry = 18;
        }
    }

    w->state[id].frame_x = (int16_t)rx;
    w->state[id].frame_y = (int16_t)ry;
    if (!sim->no_tile_actions && is_falling(num))
        return TR_WG_ERR_UNIMPLEMENTED;
    return maybe_reframe_cardinals(sim, i, j, old_x, old_y, (int16_t)rx,
                                   (int16_t)ry);
}

__attribute__((weak))
int tr_worldgen_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int reset_frame)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    return tile_frame(sim, i, j, reset_frame);
}

__attribute__((weak))
int tr_worldgen_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int reset_frame)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame(sim, i - 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i - 1, j, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i - 1, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i + 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame(sim, i + 1, j, 0);
    if (rc < 0)
        return rc;
    return tile_frame(sim, i + 1, j + 1, 0);
}

static int square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    return tr_worldgen_square_tile_frame(sim, i, j, 1);
}


static int check_breakability(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t *src)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t above;
    size_t below;
    int32_t type;
    int32_t above_type;
    int solid;
    int16_t fx;
    int16_t fy;

    *src = 0;
    id = tr_tile_id(w, x, y);
    below = tr_tile_id(w, x, y + 1);
    above = tr_tile_id(w, x, y - 1);
    if (active_at(w, below) && is_locked_door_tile(w, below)) {
        *src = 2;
        return TR_WG15_OK;
    }
    type = (int32_t)w->tile_type[id];
    solid = tile_solid(sim, type);
    if (solid < 0)
        return TR_WG_CS_EXCEPTION;
    {
        int stop = tile_solid_top(sim, type);

        if (stop < 0)
            return TR_WG_CS_EXCEPTION;
        if (!solid && !stop) {
            *src = 0;
            return TR_WG15_OK;
        }
    }
    if (active_at(w, above)) {
        above_type = (int32_t)w->tile_type[above];
        fx = w->state[above].frame_x;
        fy = w->state[above].frame_y;
        if ((is_prevents_removal(above_type) && above_type != type)
            || is_locked_door_tile(w, above)
            || (above_type == 77 && type != 77 && !sim->main_hard_mode)
            || (is_container(above_type) && !is_container(type))) {
            if (is_tree_trunk(above_type)) {
                if ((fx == 66 && fy >= 0 && fy <= 44)
                    || (fx == 88 && fy >= 66 && fy <= 110) || fy >= 198) {
                    *src = 0;
                    return TR_WG15_OK;
                }
                *src = 2;
                return TR_WG15_OK;
            }
            if (above_type == 323) {
                if (fx == 66 || fx == 220) {
                    *src = 2;
                    return TR_WG15_OK;
                }
                *src = 0;
                return TR_WG15_OK;
            }
            *src = 2;
            return TR_WG15_OK;
        }
        if (above_type == 80 && above_type != type) {
            int32_t n = fx / 18;

            if ((uint32_t)n <= 1u || (uint32_t)(n - 4) <= 1u) {
                *src = 2;
                return TR_WG15_OK;
            }
        }
        if (is_boulder(type) && !sim->gen) {
            /* CheckBoulderChest. WorldGen.cs 34033-34049 (critters lane). */
            int32_t num = (int32_t)w->state[id].frame_x / 18 * -1;
            int32_t num2 = (int32_t)w->state[id].frame_y;
            int32_t ay;
            if (num < -1)
                num += 2;
            num += x;
            while (num2 >= 36)
                num2 -= 36;
            num2 = y - num2 / 18;
            ay = num2 - 1;
            *src = 0;
            if (num >= 0 && num + 1 < w->width && ay >= 0 && ay < w->height) {
                size_t a = tr_tile_id(w, num, ay);
                size_t b = tr_tile_id(w, num + 1, ay);
                if (is_container((int32_t)w->tile_type[a]) || is_container((int32_t)w->tile_type[b]))
                    *src = 1;
            }
            return TR_WG15_OK;
        }
        if (type == 10 && is_locked_door_tile(w, id)) {
            *src = 1;
            return TR_WG15_OK;
        }
    }
    if (type == 235) {
        /* WorldGen.cs 45281-45290: a container on the teleporter keeps it. */
        int32_t num2 = x - w->state[id].frame_x % 54 / 18;
        int32_t k;
        for (k = 0; k < 3; k++) {
            size_t a;
            if (!in_world(w, num2 + k, y - 1))
                return TR_WG_CS_EXCEPTION;
            a = tr_tile_id(w, num2 + k, y - 1);
            if (active_at(w, a) && is_container((int32_t)w->tile_type[a])) {
                *src = 2;
                return TR_WG15_OK;
            }
        }
    }
    *src = 0;
    return TR_WG15_OK;
}

static void kill_common_clear(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].frame_x = (int16_t)-1;
    w->state[id].frame_y = (int16_t)-1;
    clear_block_paint_and_coating(w, id);
    set_frame_number(w, id, 0);
}

static int apply_fail_convert(tr_world_t *w, size_t id, int32_t type)
{
    if (type == 2 || type == 23 || type == 109 || type == 199 || type == 477
        || type == 492)
        w->tile_type[id] = 0;
    else if (type == 633)
        w->tile_type[id] = 57;
    else if (type == 60 || type == 661 || type == 662 || type == 70)
        w->tile_type[id] = 59;
    else if (is_moss(type))
        w->tile_type[id] = 1;
    else if (is_moss_brick(type))
        w->tile_type[id] = 38;
    return TR_WG15_OK;
}

/* WorldGen.KillTile_GetTileDustAmount_Vanilla WorldGen.cs 49081-49150 */
static int kill_tile_dust_amount(int32_t type, int16_t frame_x, int fail)
{
    switch (type) {
    case 654:
    case 630:
    case 631:
        return 0;
    case 231:
        return (!fail) ? 6 : 3;
    case 481:
    case 482:
    case 483:
        return 3;
    case 541:
        return 1;
    case 549:
        return 2;
    case 125:
    case 138:
    case 172:
    case 287:
    case 300:
    case 301:
    case 302:
    case 303:
    case 304:
    case 305:
    case 306:
    case 307:
    case 308:
    case 354:
    case 355:
    case 373:
    case 374:
    case 375:
    case 376:
    case 461:
    case 484:
    case 499:
    case 564:
    case 565:
    case 593:
    case 594:
    case 617:
    case 664:
    case 665:
        return 0;
    case 534:
    case 536:
    case 539:
    case 625:
    case 627:
        return (!fail) ? 5 : 3;
    case 184:
        if (frame_x / 22 >= 5)
            return 5;
        return (!fail) ? 10 : 3;
    default:
        return (!fail) ? 10 : 3;
    }
}

/* WorldGen.KillTile_GetTileDustAmount WorldGen.cs 49072-49079; TileLoader.NumDust is a no-op without mods. */
int tr_worldgen_kill_tile_dust_amount(int32_t type, int16_t frame_x, int fail)
{
    return kill_tile_dust_amount(type, frame_x, fail);
}

static void kill_tile_make_dust(tr_worldgen_sim_t *sim, int32_t type, int16_t frame_x, int16_t frame_y)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t num = 0;

    (void)frame_y;
    switch (type) {
    case 583:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 87;
        break;
    case 584:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 86;
        break;
    case 585:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 88;
        break;
    case 586:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 89;
        break;
    case 587:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 90;
        break;
    case 588:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 91;
        break;
    case 589:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 1 : 138;
        break;
    case 633:
        num = (tr_rng_next_max(rng, 6, 0) != 0) ? 237 : 36;
        break;
    case 634:
        num = (tr_rng_next_max(rng, 10, 0) != 0) ? 36 : 31;
        if (tr_rng_next_max(rng, 12, 0) == 0)
            num = 6;
        break;
    default:
        break;
    }

    if (type == 641)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 161 : 243;
    if (type == 370)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 23 : 6;
    if (type == 171)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? -1 : 196;

    /* WorldGen.cs 50289-50347: type 5 dust color from ground, no genRand. */
    if (type == 5)
        num = 7;

    if (type == 2 || type == 477)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 2 : 0;

    if (type == 204 || type == 478) {
        num = 117;
        if (tr_rng_next_max(rng, 2, 0) == 0)
            num = 1;
    }

    if (type == 243)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 13 : 7;
    if (type == 244)
        num = (tr_rng_next_max(rng, 2, 0) == 0) ? 1 : 13;

    if ((type >= 358 && type <= 364) || (type >= 275 && type <= 282)
        || type == 285 || type == 286 || (type >= 288 && type <= 297)
        || (type >= 316 && type <= 318) || type == 298 || type == 299
        || type == 309 || type == 310 || type == 339 || type == 538
        || type == 413 || type == 414 || type == 505 || type == 521
        || type == 522 || type == 523 || type == 524 || type == 525
        || type == 526 || type == 527 || type == 532 || type == 543
        || type == 544 || type == 550 || type == 551 || type == 533
        || type == 553 || type == 554 || type == 555 || type == 556
        || type == 558 || type == 559 || type == 542 || type == 391
        || type == 394 || type == 392 || type == 393 || type == 568
        || type == 569 || type == 570 || type == 582 || type == 580
        || type == 598 || type == 599 || type == 600 || type == 601
        || type == 602 || type == 603 || type == 604 || type == 605
        || type == 606 || type == 607 || type == 608 || type == 609
        || type == 610 || type == 611 || type == 612 || type == 619
        || type == 620 || type == 629 || type == 632 || type == 640
        || type == 643 || type == 644 || type == 645) {
        num = 13;
        if (tr_rng_next_max(rng, 3, 0) != 0)
            num = -1;
    }

    if (type == 231) {
        num = 153;
        if (tr_rng_next_max(rng, 3, 0) == 0)
            num = 26;
    }

    if (type == 238)
        num = (tr_rng_next_max(rng, 3, 0) != 0) ? 166 : 167;

    if (type == 109 || type == 492)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 47 : 0;

    if (type == 58 || type == 76 || type == 77 || type == 684)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 25 : 6;

    if (type == 37)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 23 : 6;

    if (type == 32)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 24 : 14;

    if (type == 352)
        num = (tr_rng_next_max(rng, 3, 0) != 0) ? 125 : 5;

    if (type == 23 || type == 24 || type == 661)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 17 : 14;

    if (type == 25 || type == 31) {
        if (type == 31 && frame_x >= 36)
            num = 5;
        else
            num = (tr_rng_next_max(rng, 2, 0) != 0) ? 1 : 14;
    }

    if (type == 27)
        num = (tr_rng_next_max(rng, 2, 0) != 0) ? 19 : 3;

    if (type == 385)
        num = tr_rng_next_range(rng, 68, 71, 0);

    if (type == 35) {
        num = 189;
        if (frame_x < 36 && tr_rng_next_max(rng, 2, 0) == 0)
            num = 6;
    }

    if ((type == 34 || type == 42) && tr_rng_next_max(rng, 2, 0) == 0)
        num = 6;

    if (type == 314) {
        (void)tr_rng_next_range(rng, -2, 3, 0);
        (void)tr_rng_next_range(rng, -2, 3, 0);
        (void)tr_rng_next_range(rng, 0, 51, 0);
    }
    (void)num;
}

int tr_worldgen_kill_tile_basic(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* Set by the tick's KillTile when it already made this tile's dust ahead
 * of DropBait/DropItems (WorldGen.cs 46377 before 46521); consumed by the
 * next kill_tile_basic. */
static _Thread_local int g_kill_dust_done;

void tr_worldgen_kill_dust_done(void)
{
    g_kill_dust_done = 1;
}

/* One KillTile_MakeTileDust: the tick's full table and NewDust outside
 * worldgen, else the genRand-only roll. */
static int tile_dust_one(tr_worldgen_sim_t *sim, int32_t x, int32_t y, size_t id,
                         int32_t type)
{
    tr_world_t *w = sim->world;
    if (!sim->gen) {
        int r = tr_worldgen_tile_dust(sim, x, y, type, w->state[id].frame_x,
                                      w->state[id].frame_y, w->liquid[id].amount);
        if (r <= 0)
            return r;
    }
    kill_tile_make_dust(sim, type, w->state[id].frame_x, w->state[id].frame_y);
    return 0;
}

/* WorldGen.cs 46171-46194 AttemptFossilShattering. fossilBreak is a
 * reentrancy guard, not checkpoint leftover. */
static _Thread_local int g_fossil_break;

static int attempt_fossil_shattering(tr_worldgen_sim_t *sim, int32_t i,
                                    int32_t j, int fail)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t k;
    int32_t l;
    int32_t max_value;
    int st;
    int krc;

    if (!in_world(w, i, j))
        return TR_WG15_OK;
    id = tr_tile_id(w, i, j);
    if ((int32_t)w->tile_type[id] != 404 || g_fossil_break)
        return TR_WG15_OK;
    g_fossil_break = 1;
    for (k = i - 1; k <= i + 1; k++) {
        for (l = j - 1; l <= j + 1; l++) {
            max_value = 15;
            st = tr_worldgen_solid_tile(sim, k, l + 1, 0);
            if (st < 0) {
                g_fossil_break = 0;
                return st;
            }
            if (!st)
                max_value = 4;
            else if (k == i && l == j - 1 && !fail)
                max_value = 4;
            if ((k != i || l != j) && in_world(w, k, l)
                && active_at(w, tr_tile_id(w, k, l))
                && w->tile_type[tr_tile_id(w, k, l)] == (uint16_t)404
                && tr_rng_next_max(&sim->gen_rand, max_value, 46185u) == 0) {
                krc = tr_worldgen_kill_tile_basic(sim, k, l);
                if (krc < 0) {
                    g_fossil_break = 0;
                    return krc;
                }
            }
        }
    }
    g_fossil_break = 0;
    return TR_WG15_OK;
}

int tr_worldgen_attempt_fossil_shattering(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                          int fail)
{
    return attempt_fossil_shattering(sim, i, j, fail);
}

void tr_worldgen_set_fossil_break(int on)
{
    g_fossil_break = on ? 1 : 0;
}

/* Process statics that mirror per-call C# statics (WorldGen.mergeUp/...,
 * tileReframeCount, noLiquidCheck, fossilBreak) or one-shot flags. A sim
 * load clears them so an error return in one run cannot leak into the next
 * run in the same process. */
void tr_worldgen_pass_015_reset_process_state(void)
{
    g_merge_up = false;
    g_merge_down = false;
    g_merge_left = false;
    g_merge_right = false;
    g_tile_reframe_count = 0;
    g_no_liquid_check = false;
    g_kill_dust_done = 0;
    g_fossil_break = 0;
}

/* CheckSign break side effects outside worldgen (Sign.KillSign, the item,
 * the tombstone Ghost roll). The tick supplies the strong body. */
__attribute__((weak)) int tr_worldgen_sign_broken(tr_worldgen_sim_t *sim, int32_t x,
                                                  int32_t y, int32_t sign_x, int32_t sign_y,
                                                  int32_t type, int32_t style)
{
    (void)sim; (void)x; (void)y; (void)sign_x; (void)sign_y; (void)type; (void)style;
    return TR_WG15_OK;
}

/* KillTile_MakeTileDust outside worldgen: the tick body
 * (tick_worldgen.c) does the full dust-type table and Dust.NewDust and
 * returns 0. This weak default returns 1 so callers keep the genRand-only
 * roll. */
__attribute__((weak)) int tr_worldgen_tile_dust(tr_worldgen_sim_t *sim, int32_t x,
                                                int32_t y, int32_t type, int32_t frame_x,
                                                int32_t frame_y, int32_t liquid)
{
    (void)sim; (void)x; (void)y; (void)type; (void)frame_x; (void)frame_y; (void)liquid;
    return 1;
}

__attribute__((weak)) int tr_worldgen_new_item_stack(tr_worldgen_sim_t *sim, int32_t x,
                                                     int32_t y, int32_t w, int32_t h,
                                                     int32_t type, int32_t stack)
{
    (void)sim; (void)x; (void)y; (void)w; (void)h; (void)type; (void)stack;
    return TR_WG15_OK;
}

/* WorldGen.DropDoorItem is Item.NewItem, a no-op during worldgen. The
 * tick (tick_worldgen.c) supplies the strong body. */
/* Check*Wall painting drops are Item.NewItem, no-op during worldgen. The
 * tick (tick_worldgen.c) supplies the strong body. */
__attribute__((weak)) int tr_worldgen_wall_multitile_drop(tr_worldgen_sim_t *sim,
                                                          int32_t x, int32_t y,
                                                          int32_t type, int32_t num,
                                                          int32_t num2, int32_t width,
                                                          int32_t height)
{
    (void)sim; (void)x; (void)y; (void)type; (void)num; (void)num2;
    (void)width; (void)height;
    return TR_WG15_OK;
}

__attribute__((weak)) int tr_worldgen_drop_door_item(tr_worldgen_sim_t *sim,
                                                     int32_t x, int32_t y,
                                                     int32_t door_style)
{
    (void)sim;
    (void)x;
    (void)y;
    (void)door_style;
    return TR_WG15_OK;
}

__attribute__((weak)) int tr_worldgen_kill_tile(tr_worldgen_sim_t *sim,
                                               int32_t x, int32_t y)
{
    return tr_worldgen_kill_tile_basic(sim, x, y);
}

/* Pot gores and SpawnThingsFromPot outside worldgen. The tick build
 * supplies the strong definition in tick_worldgen.c. */
__attribute__((weak))
int tr_worldgen_pot_break(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t x2,
                          int32_t y2, int32_t style, int32_t type)
{
    (void)sim; (void)i; (void)j; (void)x2; (void)y2; (void)style; (void)type;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/* Item.NewItem from a tile break (Check1xX and friends). Item.NewItem
 * is a no-op while WorldGen.gen; the tick build supplies the strong
 * definition in tick_worldgen.c. */
__attribute__((weak))
int tr_worldgen_tile_break_item(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int32_t width, int32_t height, int32_t type)
{
    (void)sim; (void)x; (void)y; (void)width; (void)height; (void)type;
    return TR_WG_OK;
}

/* Projectile.NewProjectile from a tile break (Check2x2 boulders,
 * WorldGen.cs 33916-33935). Skipped while gen; tick_worldgen.c is strong. */
__attribute__((weak))
int tr_worldgen_tile_break_projectile(tr_worldgen_sim_t *sim, float x, float y,
                                      int32_t type, int32_t damage, float knock_back)
{
    (void)x; (void)y; (void)type; (void)damage; (void)knock_back;
    return sim && sim->gen ? TR_WG_OK : TR_WG_ERR_UNIMPLEMENTED;
}

__attribute__((weak))
int tr_worldgen_food_platter_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int mode)
{
    (void)sim; (void)x; (void)y; (void)mode;
    return TR_WG_OK;
}

__attribute__((weak))
int tr_worldgen_te_held_drop(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    (void)sim; (void)x; (void)y;
    return 0;
}

__attribute__((weak))
int tr_worldgen_te_kill(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int kind)
{
    (void)sim; (void)x; (void)y; (void)kind;
    return TR_WG_OK;
}

/* Tile-entity held item for the mouse-over icons; the tick build supplies
 * the strong definition in tick_worldgen.c. */
__attribute__((weak))
int tr_tick_te_item_type_at(int32_t x, int32_t y, uint8_t te_type, int32_t *item_type)
{
    (void)x; (void)y; (void)te_type; (void)item_type;
    return 0;
}

/* WorldGen.SmashAltar returns at once while WorldGen.gen (WorldGen.cs 34130);
 * the tick build supplies the strong definition in tick_worldgen.c. */
__attribute__((weak))
int tr_worldgen_smash_altar(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    (void)i; (void)j;
    return sim && sim->gen ? TR_WG_OK : TR_WG_ERR_UNIMPLEMENTED;
}

/* TEWeaponsRack at (x, y) for CheckWeaponsRack: 0 when none. Worldgen has
 * no tile entities; the tick build supplies the strong definition in
 * tick_worldgen.c. */
__attribute__((weak))
int tr_worldgen_weapons_rack_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    (void)sim; (void)x; (void)y;
    return TR_WG_OK;
}

/* Strong definition is tick_worldgen.c. Same-TU calls from tile_core
 * must not bind a local weak body. */
__attribute__((weak))
int tr_worldgen_orb_smash_drops(tr_worldgen_sim_t *sim, int32_t origin_x,
                                int32_t origin_y, int crimson)
{
    (void)sim;
    (void)origin_x;
    (void)origin_y;
    (void)crimson;
    return TR_WG_OK;
}

/* Strong definition is tick_worldgen.c. Worldgen-only links keep type 238
 * fail-closed (CheckJunglePlant does not call this while gen=true). */
__attribute__((weak))
int tr_worldgen_plantera_bulb_spawn(tr_worldgen_sim_t *sim, int32_t i,
                                    int32_t j)
{
    (void)sim;
    (void)i;
    (void)j;
    return TR_WG_ERR_UNIMPLEMENTED;
}

int tr_worldgen_kill_tile_dust_rolls(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                     int fail)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int n, d;

    if (!in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    n = kill_tile_dust_amount(type, w->state[id].frame_x, fail);
    for (d = 0; d < n; d++)
    {
        int r = tile_dust_one(sim, x, y, id, type);
        if (r < 0)
            return r;
    }
    return n;
}

int tr_worldgen_check_tile_breakability(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y, int32_t *out)
{
    return check_breakability(sim, x, y, out);
}

int tr_worldgen_kill_tile_basic(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t type;
    int32_t br = 0;
    int fail = 0;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_world(w, x, y))
        return TR_WG15_OK;

    /* Nested KillTile is not wrapped by tr_tick_kill_tile*. Mark here. */
    tr_tick_dirty_xy(x, y);
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return TR_WG15_OK;

    if (y >= 1 && y <= w->height - 1) {
        if (y == w->height - 1)
            return TR_WG_CS_EXCEPTION;
        rc = check_breakability(sim, x, y, &br);
        if (rc != TR_WG15_OK)
            return rc;
        if (br == 1)
            fail = 1;
        if (br == 2)
            return TR_WG15_OK;
    }

    type = (int32_t)w->tile_type[id];
    if (!fail && (type == 395 || type == 470 || type == 471 || type == 475)) {
        /* KillTile 46341-46363: an item frame / weapons rack still holding
         * an item drops it (DropItem, not ported) and survives; a doll or
         * hat rack holding items survives (CheckTileBreakability2,
         * IsBreakable). Empty ones break like any tile; Framing_CheckTile
         * / CheckSign on the rest drop the object and Kill the TE. */
        int16_t fx0 = w->state[id].frame_x;
        int16_t fy0 = w->state[id].frame_y;
        int32_t tx;
        int32_t ty;
        int kind;
        int held;
        if (type == 395) {
            tx = x - fx0 % 36 / 18; ty = y - fy0 % 36 / 18; kind = 3;
        } else if (type == 471) {
            tx = x - fx0 % 54 / 18; ty = y - fy0 % 54 / 18; kind = 2;
        } else if (type == 470) {
            tx = fx0 % 36 != 0 ? x - 1 : x; ty = y - fy0 / 18; kind = 0;
        } else {
            tx = x - fx0 % 54 / 18; ty = y - fy0 / 18; kind = 1;
        }
        held = tr_worldgen_te_kill(sim, tx, ty, kind | 0x100);
        if (held < 0)
            return held;
        if (held > 0) {
            if (kind >= 2) {
                /* Item frame / weapons rack: DropItem and return. */
                rc = tr_worldgen_te_held_drop(sim, x, y);
                if (rc < 0)
                    return rc;
                if (rc > 0)
                    return TR_WG15_OK;
            }
            /* Doll / hat rack holding items survive (46375).
             * TEDisplayDoll.IsBreakable GameContent/Tile_Entities/TEDisplayDoll.cs 528-541
             * TEHatRack.IsBreakable GameContent/Tile_Entities/TEHatRack.cs 450-461 */
            return TR_WG15_OK;
        }
    }
    /* WorldGen.cs 34005-34022 boulder projectiles are skipped when gen.
     * Check2x2 destroy therefore uses the common clear path. Pass 60
     * furniture Check* also kill while destroyObject is set. */
    /* Outside worldgen the tick's KillTile ran TELogicSensor.Kill in
     * KillTile_GetItemDrops (tile_drops.c, WorldGen.cs 47821); 423 then
     * clears like any tile. */
    if (is_kill_special_unimp(type) && !fail
        && !is_basic_chest_or_dresser(type)
        && !(!sim->gen && type == 423)
        && !(sim->gen && is_boulder(type))
        && !sim->destroy_object) {
        fprintf(stderr, "UNIMP KillTile type=%d x=%d y=%d\n", (int)type, (int)x,
                (int)y);
        fflush(stderr);
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    {
        int dust_count = kill_tile_dust_amount(type, w->state[id].frame_x, fail);
        int d;

        if (g_kill_dust_done)
            dust_count = 0; /* the tick ran it before the drops */
        g_kill_dust_done = 0;
        for (d = 0; d < dust_count; d++) {
            int r = tile_dust_one(sim, x, y, id, type);
            if (r < 0)
                return r;
        }
    }

    /* WorldGen.cs 46386 AttemptFossilShattering after effectOnly. */
    rc = attempt_fossil_shattering(sim, x, y, fail);
    if (rc < 0)
        return rc;

    /* WorldGen.cs 46410-46456: Main.getGoodWorld ash (57) neighbor cascade. */
    if (sim->identity.for_the_worthy && type == 57 && !fail) {
        int l;
        int krc;

        for (l = 0; l < 8; l++) {
            int32_t num17 = x;
            int32_t num18 = y;
            size_t nid;
            int st;

            switch (l) {
            case 0:
                num17--;
                break;
            case 1:
                num17++;
                break;
            case 2:
                num18--;
                break;
            case 3:
                num18++;
                break;
            case 4:
                num17--;
                num18--;
                break;
            case 5:
                num17++;
                num18--;
                break;
            case 6:
                num17--;
                num18++;
                break;
            default:
                num17++;
                num18++;
                break;
            }
            if (!in_world(w, num17, num18))
                continue;
            nid = tr_tile_id(w, num17, num18);
            if (!active_at(w, nid))
                continue;
            if (tr_rng_next_max(&sim->gen_rand, 2, 0) != 0)
                continue;
            if ((int32_t)w->tile_type[nid] != 57)
                continue;
            st = tr_worldgen_solid_tile(sim, num17, num18 + 1, 0);
            if (st < 0)
                return st;
            if (st)
                continue;
            krc = tr_worldgen_kill_tile_basic(sim, num17, num18);
            if (krc < 0)
                return krc;
        }
    }

    if (fail) {
        apply_fail_convert(w, id, type);
        return square_tile_frame(sim, x, y);
    }

    /* WorldGen.cs 46458-46514: cracked brick cascade and the falling brick,
     * after the fail return (a failed hit neither cascades nor rolls). */
    if (type >= 481 && type <= 483) {
        int m;

        for (m = 0; m < 8; m++) {
            int num20 = 6;
            int32_t num21 = x;
            int32_t num22 = y;
            size_t nid;
            int32_t roll;
            int32_t ntype;
            int krc;

            switch (m) {
            case 0:
                num21--;
                break;
            case 1:
                num21++;
                break;
            case 2:
                num22--;
                num20 /= 2;
                break;
            case 3:
                num22++;
                break;
            case 4:
                num21--;
                num22--;
                break;
            case 5:
                num21++;
                num22--;
                break;
            case 6:
                num21--;
                num22++;
                break;
            case 7:
                num21++;
                num22++;
                break;
            }
            if (!in_world(w, num21, num22))
                continue;
            nid = tr_tile_id(w, num21, num22);
            if (!active_at(w, nid))
                continue;
            roll = tr_rng_next_max(&sim->gen_rand, num20, 0);
            ntype = (int32_t)w->tile_type[nid];
            if (roll == 0 && ntype >= 481 && ntype <= 483) {
                w->state[id].bits &= ~TR_STATE_ACTIVE;
                krc = tr_worldgen_kill_tile_basic(sim, num21, num22);
                if (krc < 0)
                    return krc;
            }
        }
        /* WorldGen.cs 46504-46514: the brick falls as projectile 736-738. */
        {
            int prc = tr_worldgen_cracked_brick_projectile(sim, x, y, type - 481 + 736);
            if (prc < 0)
                return prc;
        }
    }


    if (type == 51 && w->wall_type[id] == 62u)
        (void)tr_rng_next_max(&sim->gen_rand, 4, 46519u); /* WorldGen.cs 46519 */

    /* WorldGen.cs 45703-45704 -> 44535-44563 CheckTileBreakability2_ShouldTileSurvive
     * + Chest.cs 598-619 Chest.DestroyChest */
    if (sim->gen && is_basic_chest_or_dresser(type)) {
        int32_t cx = (int32_t)(w->state[id].frame_x / 18);
        int32_t cy = y - (int32_t)(w->state[id].frame_y / 18);

        if (type == 88) {
            cx %= 3;
        } else {
            while (cx > 1)
                cx -= 2;
        }
        cx = x - cx;
        if (!destroy_chest_gen(sim, cx, cy))
            return TR_WG15_OK;
    }

    kill_common_clear(w, id);
    if (type == 58 && y > w->height - 200) {
        w->liquid[id].amount = 128;
        w->liquid[id].flags = (uint8_t)((w->liquid[id].flags
                                         & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                        | (uint8_t)1);
    } else if (type == 230 && sim->identity.for_the_worthy) {
        if (tr_rng_next_max(&sim->gen_rand, 2, 0) == 0) {
            w->liquid[id].amount = 128;
            w->liquid[id].flags = (uint8_t)((w->liquid[id].flags
                                             & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                            | (uint8_t)1);
        }
    }
    if (is_blocks_water_draw(type)) {
        /* WorldGen.cs 46555-46556: SquareWallFrame while the tile still
         * carries its type (now inactive). */
        rc = tr_worldgen_square_wall_frame(sim, x, y, true);
        if (rc < 0)
            return rc;
    }
    w->tile_type[id] = 0;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    return square_tile_frame(sim, x, y);
}
