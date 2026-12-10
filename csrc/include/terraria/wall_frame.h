#ifndef TERRARIA_WALL_FRAME_H
#define TERRARIA_WALL_FRAME_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

/* Empty-mod WallID.Count. WallLoader.WallCount matches this with no mods. */
enum { TR_WALL_ID_COUNT = 347 };

/* TileID.Sets.WallsMergeWith is CreateBoolSet(Glass). Glass is TileID 54. */
enum { TR_TILE_GLASS = 54 };

/* WorldGen.SkipFramingBecauseOfGen: generatingWorld && skipFramingDuringGen. */
bool tr_worldgen_skip_framing_because_of_gen(const tr_worldgen_sim_t *sim);

/*
 * Framing.WallFrame. Dedicated-server worldgen: ShouldShowInvisibleWalls is
 * false. Empty-mod WallLoader.WallFrame returns true. UpdateMapTile is not
 * ported. reset_frame true draws genRand.Next(0, 3); wall 21 draws Next(2).
 */
int tr_worldgen_wall_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           bool reset_frame);

/*
 * WorldGen.SquareWallFrame. Frames the 3x3 in oracle order. Only the center
 * call receives reset_frame. Neighbors always pass false.
 */
int tr_worldgen_square_wall_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  bool reset_frame);

#endif
