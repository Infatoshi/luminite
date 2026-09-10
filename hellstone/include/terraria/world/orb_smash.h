#ifndef TERRARIA_WORLD_ORB_SMASH_H
#define TERRARIA_WORLD_ORB_SMASH_H

#include "terraria/tick_sim.h"
#include "terraria/worldgen_sim.h"

/* WorldGen.CheckOrb type 31 smash drops. WorldGen.cs 39019-39106.
 * Called from TileFrame after the 2x2 is broken. Types 12 and 639 stay
 * fail-closed. NewText / SoundEngine / AchievementsHelper are no-ops
 * under dedServ netMode 0. */
int tr_tick_orb_smash_drops(tr_tick_sim_t *sim, int32_t origin_x,
                            int32_t origin_y, int crimson);

/* KillTile_MakeTileDust for type 31. WorldGen.cs 50923-50924 plus
 * KillTile_GetTileDustAmount_Vanilla default 10 / fail 3 (49073).
 * Dust.NewDust culls off-screen before RNG (Dust.cs 144-165). */
int tr_tick_orb_kill_tile_dust(tr_tick_sim_t *sim, int32_t x, int32_t y,
                               int fail);

/* Strong in tick_worldgen.c; weak stub in worldgen_tile_core.c. */
int tr_worldgen_orb_smash_drops(tr_worldgen_sim_t *sim, int32_t origin_x,
                                int32_t origin_y, int crimson);

#endif
