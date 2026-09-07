/* Registered pass 32: WorldGen "Dungeon" lambda, WorldGen.cs 8771-8794,
 * composing MakeDungeon 22348-23282. Remix and other secret seeds except
 * drunk and tenth anniversary are unsupported. Tests pass an explicit
 * geometry workspace. The integrator wires sim->dungeon and registers the
 * driver wrapper. */

#ifndef TERRARIA_WORLDGEN_PASS_032_DUNGEON_H
#define TERRARIA_WORLDGEN_PASS_032_DUNGEON_H

#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_dungeon.h"
#include "terraria/worldgen_dungeon_furniture.h"
#include "terraria/worldgen_sim.h"

typedef struct tr_worldgen_pass_032_workspace {
    tr_worldgen_dungeon_workspace_t geometry;
    tr_worldgen_dungeon_furniture_workspace_t furniture;
} tr_worldgen_pass_032_workspace_t;

/*
 * INTEGRATE: replace with tr_worldgen_tile_frame / square_tile_frame once
 * is_supported_frame_center includes 41, 43, and 44. WorldGen.cs:60252 and
 * SquareTileFrame 59379. reset_frame false on neighbors; no genRand.
 */
int tr_worldgen_pass_032_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame);
int tr_worldgen_pass_032_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i,
                                           int32_t j, int reset_frame);

/* WorldGen.cs:8771. workspace is the caller-owned WallDungeon flood. */
int tr_worldgen_pass_032_dungeon(tr_worldgen_sim_t *sim,
                                 tr_worldgen_dungeon_workspace_t *workspace);

/* Driver entry: uses workspace->geometry. Chests use sim->chests. */
int tr_worldgen_pass_032_dungeon_run(
    tr_worldgen_sim_t *sim, tr_worldgen_pass_032_workspace_t *workspace);

#endif
