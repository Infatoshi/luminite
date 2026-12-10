#ifndef TERRARIA_WORLD_TILE_FALL_H
#define TERRARIA_WORLD_TILE_FALL_H

#include "terraria/tick_sim.h"
#include "terraria/worldgen_sim.h"

/*
 * TileID.Sets.Falling arm of WorldGen.TileFrame: SpawnFallingBlockProjectile,
 * BlockBelowMakesSandFall, AllowsSandfall, GetSandfallProjData, ClearTile,
 * Projectile.NewProjectile, SquareTileFrame. WorldGen.cs:64377-64475,
 * 64822-64923.
 *
 * This lane owns sand (53), silt (123), slush (224), and pearlsand (116).
 * Other Falling types stay fail-closed. Overlap: worldgen_tile_core.c has
 * static copies of BlockBelowMakesSandFall / AllowsSandfall used as the
 * pre-spawn gate; world-tile-frame's tile_frame.c also defines the
 * world.TileFrame / world.SquareTileFrame phase wrappers (weak here).
 */

enum {
    TR_WORLD_TILE_FALL_SLOT_LIMIT = 0x7fffffff
};

/* WorldGen.cs:64430. Returns TR_WG_OK on the oracle's false/true paths
 * (true after spawn). TR_WG_ERR_UNIMPLEMENTED for unported types/netMode. */
/* WorldGen.KillTile cracked-brick projectile (WorldGen.cs 46504-46514). */
int tr_worldgen_cracked_brick_projectile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                         int32_t proj_type);
int tr_worldgen_spawn_falling_block_projectile(tr_worldgen_sim_t *sim,
                                               int32_t i, int32_t j,
                                               int32_t type);

int tr_tick_phase_square_tile_frame(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_tile_frame(tr_tick_sim_t *sim, int32_t slot);

#endif
