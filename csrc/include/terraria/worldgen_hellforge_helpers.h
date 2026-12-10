/* PlaceTile type 77 (Hellforge) via Place3x2 + SquareTileFrame.
 * Oracle: WorldGen.cs 42857-43653 (case 77 at 43456-43460), Place3x2
 * 37033-37139 default SolidTile2 branch, Check3x2 34331-35053 default
 * SolidTileAllowBottomSlope branch, SquareTileFrame 59379-59390.
 *
 * INTEGRATE: replace with tr_worldgen_place_tile type 77 once
 * worldgen_tile_core.c place_tile_type_supported and
 * is_supported_frame_center include 77, and place_multitile.c
 * tr_worldgen_place_3x2 accepts type 77 (same default 3x2 write as
 * type 26, without the boulder test). */

#ifndef TERRARIA_WORLDGEN_HELLFORGE_HELPERS_H
#define TERRARIA_WORLDGEN_HELLFORGE_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum { TR_TILE_HELLFORGE = 77 };

/*
 * WorldGen.PlaceTile(i, j, 77) with mute/forced/plr/style defaults.
 * Returns 1 if the oracle bool is true, 0 if false, negative on error.
 */
int tr_worldgen_place_tile_77(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
