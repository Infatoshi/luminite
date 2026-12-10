#ifndef TERRARIA_WORLD_TILE_FRAME_H
#define TERRARIA_WORLD_TILE_FRAME_H

#include "terraria/tick_sim.h"

/*
 * Tick-time WorldGen.SquareTileFrame / TileFrame / WallFrame / SquareWallFrame.
 * WorldGen.cs:59379, 60252, 59392 and Framing.cs:320.
 *
 * Overlap with existing ports (this file is the tick-time owner; the
 * integrator can replace the other copies with these entry points):
 *   tr_tick_square_tile_frame       tick_worldgen.c (wraps worldgen core)
 *   tr_tick_tile_frame              tick_worldgen.c (resetFrame true only)
 *   tr_worldgen_square_tile_frame   worldgen_tile_core.c (genRand, worldgen)
 *   tr_worldgen_tile_frame          worldgen_tile_core.c (genRand, worldgen)
 *   tr_worldgen_wall_frame          wall_frame.c
 *   tr_worldgen_square_wall_frame   wall_frame.c
 *   weak stubs                      update_world.c
 *
 * Worldgen TileFrame is the merge-table body. It is not byte-exact with
 * tick-time TileFrame: worldgen KillTile is noItem (gen=true), tick KillTile
 * drops items when !gen, resetFrame/noBreak arms differ, and frame-number
 * draws are genRand.Next(0, 3) (not Main.rand). This wrapper attaches the
 * tick sim so KillTile takes the tick drop path.
 *
 * Slot packing for the named phases: slot = (x << 16) | (y & 0xffff).
 */

enum {
    TR_WORLD_FRAME_SLOT_LIMIT = 0x7fffffff
};

int tr_world_square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j);
int tr_world_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                        int reset_frame, int no_break);
int tr_world_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                        int reset_frame);
int tr_world_square_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j);

int tr_tick_phase_square_tile_frame(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_tile_frame(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_square_wall_frame(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_wall_frame(tr_tick_sim_t *sim, int32_t slot);

#endif
