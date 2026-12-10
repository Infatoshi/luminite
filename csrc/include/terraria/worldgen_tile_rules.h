#ifndef TERRARIA_WORLDGEN_TILE_RULES_H
#define TERRARIA_WORLDGEN_TILE_RULES_H

#include <stdint.h>

/*
 * Shared immutable vanilla tile tables. Oracle snapshot:
 *   Main.tileStone {63,64,65,66,67,68,130,131,566}
 *   TileID.Sets.Ore {7,166,6,167,9,168,8,169,22,204,37,58,107,221,108,222,111,223,211}
 *   TileID.Sets.CanBeClearedDuringGeneration default true except
 *     396,400,401,397,398,399,404,368,367,226,237
 *   Main.tileMerge pass-20 rows for TileFrame query types
 *     0, 53, 396, 397, 404; each row is TileID.Count long
 *   TileID.Count = 693
 *
 * Out-of-range ids are false / not-cleared. An unobserved merge row is
 * false. Do not clone these tables in callers. Query through these
 * functions.
 */
enum { TR_TILE_ID_COUNT = 693 };

int tr_tile_is_stone(int32_t type);
int tr_tile_is_ore(int32_t type);
int tr_tile_can_be_cleared_during_generation(int32_t type);
int tr_tile_merges(int32_t type, int32_t other);

#endif
