#ifndef TERRARIA_WORLDGEN_TERRAIN_RUNNERS_H
#define TERRARIA_WORLDGEN_TERRAIN_RUNNERS_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * Shared terrain-runner owner.
 *
 * tr_worldgen_tile_runner_early is the fail-closed registered-pass-4/5 slice.
 * Allowed calls:
 *   pass 4 Sand Patches: type 53, addTile false, overRide true, mudWall false
 *   pass 5 Tunnels: type 0, addTile true, speedX/speedY, mudWall false
 * Contract: (type == 53 || type == 0) && sim->mud_wall == false.
 * Every other type, or mudWall true, returns -1 before RNG or tile mutation.
 *
 * Full WorldGen.TileRunner is BLOCKED until tile core provides PlaceWall,
 * SquareWallFrame, and Framing.WallFrame (walls 15, 64, 178, 180, mudWall
 * neighbor guards, and wall-frame RNG).
 *
 * Returns 0 if the early slice ran. Returns -1 if fail-closed or sim/world
 * is invalid.
 *
 * tr_worldgen_mountinater is a separate complete owner.
 * Oracle: WorldGen.Mountinater:58821.
 */
int tr_worldgen_tile_runner_early(tr_worldgen_sim_t *sim,
                                  int32_t i,
                                  int32_t j,
                                  double strength,
                                  int32_t steps,
                                  int32_t type,
                                  bool add_tile,
                                  double speed_x,
                                  double speed_y,
                                  bool no_y_change,
                                  bool over_ride,
                                  int32_t ignore_tile_type);

void tr_worldgen_mountinater(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
