/* WorldGen.dropMeteor / WorldGen.meteor and Main.HandleMeteorFall.
 * WorldGen.cs:2249-2468, Main.cs:56790-56811.
 * Overlap: world-time-events fail-closes dropMeteor inside
 * tr_tick_time_handle_meteor_fall. This file owns the drop. */

#ifndef TERRARIA_WORLD_METEOR_H
#define TERRARIA_WORLD_METEOR_H

#include "terraria/tick_sim.h"

int tr_tick_world_handle_meteor_fall(tr_tick_sim_t *sim);
int tr_tick_world_drop_meteor(tr_tick_sim_t *sim);
int tr_tick_world_meteor(tr_tick_sim_t *sim, int32_t i, int32_t j,
                         int ignore_players, int *placed);

#endif
