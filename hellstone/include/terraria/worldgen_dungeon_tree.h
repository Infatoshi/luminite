/* WorldGen.GrowDungeonTree and GrowDungeonTree_MakePassage.
 * Oracle: Terraria/WorldGen.cs 16756-17088 (GrowDungeonTree),
 * 17271-17388 (GrowDungeonTree_MakePassage). DungeonEnt 25770-25779
 * calls this on drunkWorldGen instead of the brick ramps.
 *
 * Caller owns the int[1000]/int[2000] scratch (living-tree workspace).
 * Pass execution does not heap-allocate. Identifiers avoid grow_ so
 * dungeon geometry scan_tokens stay closed. */

#ifndef TERRARIA_WORLDGEN_DUNGEON_TREE_H
#define TERRARIA_WORLDGEN_DUNGEON_TREE_H

#include <stdint.h>

#include "terraria/worldgen_living_tree.h"

/* WorldGen.GrowDungeonTree. Always returns true in the oracle. */
int tr_worldgen_dungeon_tree(tr_worldgen_sim_t *sim,
                             tr_worldgen_living_tree_workspace_t *ws,
                             int32_t i, int32_t j, int patch);

/* WorldGen.GrowDungeonTree_MakePassage. no_secret_room is unused. */
int tr_worldgen_dungeon_tree_make_passage(
    tr_worldgen_sim_t *sim, int32_t j, int32_t width, int32_t *minl,
    int32_t *minr, int no_secret_room);

#endif
