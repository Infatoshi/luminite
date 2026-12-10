#ifndef TERRARIA_TILE_QUERY_FUZZ_H
#define TERRARIA_TILE_QUERY_FUZZ_H

#include <stdint.h>

#include "terraria/world.h"

/*
 * Type D tile_query extras that worldgen tile_query.c does not cover.
 * Oracle: WorldGen.SolidTile2(int,int) Platforms branch, WorldGen.PlayerLOS,
 * Framing.GetTileSafely. TileID.Sets.Platforms is generated from
 * dump_world/tile_sets.jsonl.
 *
 * NPC.sWidth = 1920, NPC.sHeight = 1080. TileID.ClosedDoor = 10.
 */
enum {
    TR_TILE_QUERY_FUZZ_SWIDTH = 1920,
    TR_TILE_QUERY_FUZZ_SHEIGHT = 1080,
    TR_TILE_QUERY_FUZZ_CLOSED_DOOR = 10
};

/* TileID.Sets.Platforms. Out of range is 0. */
int tr_tile_query_fuzz_is_platform(int32_t type);

/*
 * WorldGen.SolidTile2(i, j). Catch IndexOutOfRange/NullReference as 0.
 * Null tile returns 1 in C#; native tiles are never null.
 */
int tr_tile_query_fuzz_solid_tile2(const tr_world_t *w, int32_t x, int32_t y);

/*
 * WorldGen.PlayerLOS. b107 restore has no active players, so this is 0.
 * The loop still matches the oracle: i in [0, 255).
 */
int tr_tile_query_fuzz_player_los(int32_t x, int32_t y);

/*
 * Framing.GetTileSafely. !InWorld(x,y) returns TileId 0 (origin cell).
 * has_tile is HasTile. type and wall are the five-array fields.
 */
void tr_tile_query_fuzz_get_tile_safely(const tr_world_t *w, int32_t x, int32_t y,
                                        int32_t max_tiles_x, int32_t max_tiles_y,
                                        uint8_t *has_tile, uint16_t *type,
                                        uint16_t *wall);

#endif
