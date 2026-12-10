#ifndef TERRARIA_WORLDGEN_PLACE_WALL_H
#define TERRARIA_WORLDGEN_PLACE_WALL_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * WorldGen.PlaceWall. Training oracle is dedicated-server.
 * mute=true is the TileRunner call. mute=false with dedicated_server is
 * presentation-only SoundEngine. mute=false without dedicated_server fails
 * closed before mutation.
 */
int tr_worldgen_place_wall(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, bool mute);

#endif
