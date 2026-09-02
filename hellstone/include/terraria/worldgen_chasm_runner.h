/* Shared Corruption chasm helpers.
 * Oracle: Terraria/WorldGen.cs ChasmRunnerSideways:55523,
 * ChasmRunner:56005, AddShadowOrb:19975.
 * The overnight brief cited 55523-56179 for all three; AddShadowOrb is
 * at 19975. Place3x2 type 26 lives in worldgen_place_3x2.h. */

#ifndef TERRARIA_WORLDGEN_CHASM_RUNNER_H
#define TERRARIA_WORLDGEN_CHASM_RUNNER_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_EBONSTONE = 25,
    TR_TILE_DEMONITE = 22,
    TR_TILE_SHADOW_ORB = 31,
    TR_WALL_EBONSTONE_UNSAFE = 3,
    TR_WALL_DIRT_UNSAFE = 2
};

/* WorldGen.ChasmRunnerSideways. direction is typically -1 or 1. */
int tr_worldgen_chasm_runner_sideways(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j, int32_t direction,
                                      int32_t steps);

/* WorldGen.ChasmRunner. make_orb is the C# makeOrb argument. */
int tr_worldgen_chasm_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t steps, bool make_orb);

/* WorldGen.AddShadowOrb. crimson uses sim->crimson for the frame offset. */
int tr_worldgen_add_shadow_orb(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

#endif
