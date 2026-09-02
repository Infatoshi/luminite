/* Registered pass 29: WorldGen "Underworld" lambda, WorldGen.cs 8002-8221.
 * Remix, drunk, and other secret seeds are unsupported. Tests may pass an
 * explicit Chest.CreateChest workspace (sim->chests after sim_init). */

#ifndef TERRARIA_WORLDGEN_PASS_029_UNDERWORLD_H
#define TERRARIA_WORLDGEN_PASS_029_UNDERWORLD_H

#include "terraria/worldgen_underworld_helpers.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_029_underworld(tr_worldgen_sim_t *sim,
                                    tr_worldgen_underworld_workspace_t *workspace);

#endif
