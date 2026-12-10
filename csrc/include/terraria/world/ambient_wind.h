/* Main._ambientWindSys (GameContent/AmbientWindSystem.cs). Body in
 * src/tick/ambient_wind.c. */
#ifndef TERRARIA_WORLD_AMBIENT_WIND_H
#define TERRARIA_WORLD_AMBIENT_WIND_H

#include "terraria/tick_sim.h"

void tr_ambient_wind_start(tr_tick_sim_t *sim);
int tr_ambient_wind_update(tr_tick_sim_t *sim);

#endif
