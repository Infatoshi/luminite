#ifndef TERRARIA_WORLDGEN_TERRAIN_RUNNERS_H
#define TERRARIA_WORLDGEN_TERRAIN_RUNNERS_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * Shared terrain-runner owner.
 *
 * tr_worldgen_tile_runner is WorldGen.TileRunner:56730.
 *
 * tr_worldgen_tile_runner_early is the fail-closed registered-pass-4/5 slice.
 * Allowed calls:
 *   pass 4 Sand Patches: type 53, addTile false, overRide true, mudWall false
 *   pass 5 Tunnels: type 0, addTile true, speedX/speedY, mudWall false
 * Contract: (type == 53 || type == 0) && sim->mud_wall == false.
 * Every other type, or mudWall true, returns -1 before RNG or tile mutation.
 *
 * Returns 0 if the runner ran. Returns TR_WG_ERR_INVAL if sim/world is
 * unavailable, or if type >= TileID.Count (693). Negative types are carve
 * requests and stay valid. ignore_tile_type is not range-checked. Legal
 * oracle start coordinates, including clamped borders and negative walk
 * vectors, return 0. RANGE is only for coordinates the oracle cannot index
 * safely; TileRunner itself clamps the inner box. PlaceWall helper errors
 * propagate; a wall helper failure is not reported as success.
 *
 * Pass 22 WorldGen.ShroomPatch calls this full owner twice per walk step
 * with type 59, addTile false, speedX 0, speedY 2, noYChange true,
 * overRide true, ignoreTileType -1. Do not fork a second TileRunner.
 *
 * tr_worldgen_mountinater is a separate complete owner.
 * Oracle: WorldGen.Mountinater:58821.
 */
int tr_worldgen_tile_runner(tr_worldgen_sim_t *sim,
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
