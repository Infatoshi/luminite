/* NPC.MoonLordCountdown decrement and spawn, plus WorldGen.UpdateLunarApocalypse.
 * Oracle: Main.UpdateTime Main.cs 56387-56390, NPC.SpawnOnPlayer case 398
 * NPC.cs 65028-65037, WorldGen.UpdateLunarApocalypse WorldGen.cs 64987-65044. */

#ifndef TERRARIA_NPC_MOON_LORD_COUNTDOWN_H
#define TERRARIA_NPC_MOON_LORD_COUNTDOWN_H

#include "terraria/tick_sim.h"

int tr_npc_moon_lord_countdown(tr_tick_sim_t *sim);
int tr_world_update_lunar_apocalypse(tr_tick_sim_t *sim);

#endif
